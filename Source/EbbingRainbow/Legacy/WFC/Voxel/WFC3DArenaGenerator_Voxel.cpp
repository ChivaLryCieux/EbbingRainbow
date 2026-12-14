// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/WFC/Voxel/WFC3DArenaGenerator_Voxel.h"
#include "Legacy/WFC/Shared/ERArenaAtmosphere.h"
#include "Core/ERDebug.h"
#include "Core/ERLog.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/CollisionProfile.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#if !UE_BUILD_SHIPPING
static TAutoConsoleVariable<int32> CVarVoxelMotif(
	TEXT("ER.VoxelMotif"), -1,
	TEXT("体素竞技场母题覆盖: -1=按种子自动 0=Ziggurat 1=TwinCitadel 2=AxialTerrace 3=Courtyard 4=Archipelago 5=Spiral"),
	ECVF_Cheat);
#endif

namespace
{
	const int32 VDX[4] = { 0, 1, 0, -1 };
	const int32 VDY[4] = { 1, 0, -1, 0 };

	FORCEINLINE int32 VoxCell(int32 X, int32 Y) { return Y * 19 + X; }

	// 标签位: bit0 = Void, bit1..4 = L0..L3
	constexpr uint8 DomAll = 0x1F;

	FORCEINLINE bool LabelsCompatible(int32 A, int32 B)
	{
		return A == 0 || B == 0 || FMath::Abs(A - B) <= 1;
	}

	uint32 VoxHash(int32 X, int32 Y, int32 Z, int32 S)
	{
		uint32 H = static_cast<uint32>(X * 374761393) ^ static_cast<uint32>(Y * 668265263)
			^ static_cast<uint32>(Z * 2246822519) ^ static_cast<uint32>(S * 2654435761);
		H = (H ^ (H >> 13)) * 1274126177u;
		return H ^ (H >> 16);
	}

	int32 ResolveForcedMotif(int32 ExplicitOverride)
	{
		if (ExplicitOverride >= 0 && ExplicitOverride < 6)
		{
			return ExplicitOverride;
		}
#if !UE_BUILD_SHIPPING
		int32 CliMotif = -1;
		if (FParse::Value(FCommandLine::Get(), TEXT("VoxelMotif="), CliMotif)
			&& CliMotif >= 0 && CliMotif < 6)
		{
			return CliMotif;
		}
		const int32 CVarVal = CVarVoxelMotif.GetValueOnGameThread();
		if (CVarVal >= 0 && CVarVal < 6)
		{
			return CVarVal;
		}
#endif
		return -1;
	}

	/** 映射到 [-1, 1]^2 几何空间 (焦心偏移 + 90° 旋转 + 镜像 + 长宽比) */
	void TransformCoord(
		int32 Rot90, bool bFlipX, bool bFlipY,
		float Cx, float Cy, float AspectX, float AspectY,
		int32 X, int32 Y, float& OutUX, float& OutUY)
	{
		float DX = (X - Cx) / 9.0f;
		float DY = (Y - Cy) / 9.0f;
		if (bFlipX) { DX = -DX; }
		if (bFlipY) { DY = -DY; }
		float RX = DX;
		float RY = DY;
		switch (Rot90 & 3)
		{
		case 1: RX = -DY; RY = DX;  break;
		case 2: RX = -DX; RY = -DY; break;
		case 3: RX = DY;  RY = -DX; break;
		default: break;
		}
		OutUX = RX * AspectX;
		OutUY = RY * AspectY;
	}

	float MetricDist(int32 Metric, float UX, float UY)
	{
		const float AX = FMath::Abs(UX);
		const float AY = FMath::Abs(UY);
		const float LInf = FMath::Max(AX, AY);
		const float L1 = (AX + AY) * 0.78f;
		switch (Metric)
		{
		case 0: return LInf;                                   // 切比雪夫方阵
		case 1: return L1;                                     // 曼哈顿菱形
		case 2: return FMath::Lerp(LInf, L1, 0.42f);           // 八角几何切角
		default: return FMath::Max(AX * 1.15f, AY * 0.85f);    // 各向异性矩形
		}
	}
}

AWFC3DArenaGenerator_Voxel::AWFC3DArenaGenerator_Voxel()
{
	PrimaryActorTick.bCanEverTick = false;
}

void AWFC3DArenaGenerator_Voxel::ClearGenerated()
{
	Super::ClearGenerated();
	for (UInstancedStaticMeshComponent* Comp : MatComponents)
	{
		if (Comp)
		{
			Comp->ClearInstances();
		}
	}
	if (CollisionHISM)
	{
		CollisionHISM->ClearInstances();
	}
	DynMats.Reset();
	for (AActor* A : AtmoActors)
	{
		if (A)
		{
			A->Destroy();
		}
	}
	AtmoActors.Reset();
}

UMaterialInterface* AWFC3DArenaGenerator_Voxel::LoadMat(const TCHAR* Path)
{
	UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, Path);
	if (!M)
	{
		M = LoadObject<UMaterialInterface>(
			nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		UE_LOG(LogERWFC, Warning,
			TEXT("[Voxel] Missing material %s; falling back to BasicShapeMaterial "
				"(run Scripts/voxel_build_materials.py)."), Path);
	}
	return M;
}

// ---------------------------------------------------------------------------
// 高度场 (6 种几何建筑母题 + WFC 坍缩 + 细网格切角)
// ---------------------------------------------------------------------------

const TCHAR* AWFC3DArenaGenerator_Voxel::MotifName(EVoxMotif M)
{
	switch (M)
	{
	case EVoxMotif::SteppedZiggurat:      return TEXT("SteppedZiggurat");
	case EVoxMotif::TwinCitadel:          return TEXT("TwinCitadel");
	case EVoxMotif::AxialTerrace:         return TEXT("AxialTerrace");
	case EVoxMotif::CourtyardHollow:      return TEXT("CourtyardHollow");
	case EVoxMotif::FracturedArchipelago: return TEXT("FracturedArchipelago");
	case EVoxMotif::SpiralAscent:         return TEXT("SpiralAscent");
	default:                              return TEXT("Unknown");
	}
}

void AWFC3DArenaGenerator_Voxel::SampleFieldParams(
	FRandomStream& Rng, int32 ForcedMotif, FVoxFieldParams& OutParams) const
{
	const int32 Resolved = ResolveForcedMotif(ForcedMotif);
	OutParams.Motif = (Resolved >= 0)
		? static_cast<EVoxMotif>(Resolved)
		: static_cast<EVoxMotif>(Rng.RandRange(0, static_cast<int32>(EVoxMotif::Count) - 1));

	// 二面角对称群 D4 + 度量与纵横比变化 -> 即使同一母题也有极强随机几何变体
	OutParams.Metric = Rng.RandRange(0, 3);
	OutParams.Rot90 = Rng.RandRange(0, 3);
	OutParams.bFlipX = Rng.FRand() < 0.5f;
	OutParams.bFlipY = Rng.FRand() < 0.5f;
	OutParams.Cx = 9.0f + Rng.FRandRange(-2.5f, 2.5f);
	OutParams.Cy = 9.0f + Rng.FRandRange(-2.5f, 2.5f);
	OutParams.AspectX = Rng.FRandRange(0.78f, 1.28f);
	OutParams.AspectY = Rng.FRandRange(0.78f, 1.28f);
	OutParams.AngleRad = (Rng.RandRange(0, 1) == 0) ? 0.0f : (PI * 0.25f);
	OutParams.MaxL = (OutParams.Motif == EVoxMotif::SteppedZiggurat
		|| OutParams.Motif == EVoxMotif::SpiralAscent)
		? 3 : Rng.RandRange(2, 3);
	OutParams.CoherenceBias = Rng.FRandRange(2.2f, 3.6f);
	OutParams.EntropyTemp = Rng.FRandRange(0.82f, 1.38f);
	OutParams.SplitPos = Rng.RandRange(3, 6);
	OutParams.bClockwise = Rng.FRand() < 0.5f;
	OutParams.SlabStyle = Rng.RandRange(0, 3);
	OutParams.ShellYawDeg = (Rng.FRand() < 0.5f) ? 0.0f : 45.0f;
}

float AWFC3DArenaGenerator_Voxel::PriorWeight(
	const FVoxFieldParams& P, int32 X, int32 Y, int32 Label) const
{
	float UX = 0.0f;
	float UY = 0.0f;
	TransformCoord(P.Rot90, P.bFlipX, P.bFlipY, P.Cx, P.Cy, P.AspectX, P.AspectY, X, Y, UX, UY);

	const float AX = FMath::Abs(UX);
	const float AY = FMath::Abs(UY);
	const float LInf = FMath::Max(AX, AY);
	const float L1 = (AX + AY) * 0.78f;
	const float R = MetricDist(P.Metric, UX, UY);
	const int32 MaxL = P.MaxL;
	const bool bGridBorder = (X == 0 || Y == 0 || X == GridW - 1 || Y == GridH - 1);

	float VoidW = 0.0f;
	int32 TargetL = 0;

	switch (P.Motif)
	{
	case EVoxMotif::SteppedZiggurat:
	{
		// 正方/菱形/八角阶梯金字塔 + 四角几何缺口
		TargetL = (R < 0.34f) ? MaxL : (R < 0.62f) ? (MaxL - 1) : (R < 0.86f) ? (MaxL - 2) : 0;
		if ((LInf > 0.82f && L1 > 1.18f) || R > 1.02f)
		{
			VoidW = 0.72f;
		}
		else if (bGridBorder)
		{
			VoidW = 0.24f;
		}
		break;
	}
	case EVoxMotif::TwinCitadel:
	{
		// 双生错位堡垒 + 中央下沉海峡 + 仅外围两端楔形缺口 (禁止内部针孔)
		const float BastionA = FMath::Max(FMath::Abs(UX + 0.52f) * 1.35f, FMath::Abs(UY - 0.16f) * 0.95f);
		const float BastionB = FMath::Max(FMath::Abs(UX - 0.52f) * 1.35f, FMath::Abs(UY + 0.16f) * 0.95f);
		const float BastionD = FMath::Min(BastionA, BastionB);
		const bool bOuterBand = (X <= 3 || X >= GridW - 4 || Y <= 3 || Y >= GridH - 4);
		if (AX < 0.22f)
		{
			TargetL = 0;
			if (AY > 0.68f && bOuterBand)
			{
				VoidW = 0.78f;
			}
		}
		else
		{
			TargetL = (BastionD < 0.32f) ? MaxL : (BastionD < 0.58f) ? (MaxL - 1) : (BastionD < 0.85f) ? 1 : 0;
			if ((LInf > 0.92f && bOuterBand) || bGridBorder)
			{
				VoidW = 0.34f;
			}
		}
		break;
	}
	case EVoxMotif::AxialTerrace:
	{
		// 定向阶梯断层台地 + 侧翼几何剪切
		const float CosA = FMath::Cos(P.AngleRad);
		const float SinA = FMath::Sin(P.AngleRad);
		const float Along = UX * CosA + UY * SinA;
		const float Perp = -UX * SinA + UY * CosA;
		const float Fault = (Perp > 0.12f) ? 0.18f : -0.18f;
		const float T = Along + Fault;
		TargetL = (T < -0.38f) ? 0 : (T < 0.05f) ? 1 : (T < 0.48f) ? FMath::Min(2, MaxL) : MaxL;
		if (FMath::Abs(Perp) > 0.82f || FMath::Abs(Along) > 0.96f)
		{
			VoidW = 0.68f;
		}
		else if (bGridBorder)
		{
			VoidW = 0.22f;
		}
		break;
	}
	case EVoxMotif::CourtyardHollow:
	{
		// 下沉几何圣殿内庭 + 高台回廊翼 + 开放门阙
		const float CourtD = FMath::Max(AX * 1.08f, AY * 1.08f);
		const bool bGateway = (UX > 0.30f && AY < 0.34f);
		if (CourtD < 0.40f || bGateway)
		{
			TargetL = 0;
		}
		else if (CourtD < 0.68f)
		{
			TargetL = 1;
		}
		else
		{
			TargetL = (AX > 0.58f && AY > 0.58f) ? MaxL : FMath::Min(2, MaxL);
		}
		if (LInf > 0.88f && !bGateway)
		{
			VoidW = 0.62f;
		}
		else if (bGridBorder && !bGateway)
		{
			VoidW = 0.25f;
		}
		break;
	}
	case EVoxMotif::FracturedArchipelago:
	{
		// 正交虚空裂隙切割群岛 + 双确定性通道桥 (与锚点对齐)
		const float RiftU = (P.SplitPos - 4.5f) * 0.08f;
		const bool bBridgeBand = (FMath::Abs(UY + 0.48f) < 0.19f) || (FMath::Abs(UY - 0.48f) < 0.19f);
		const bool bInRift = FMath::Abs(UX - RiftU) < 0.18f && !bBridgeBand;
		const bool bBridge = bBridgeBand && FMath::Abs(UX - RiftU) < 0.24f;
		if (bInRift)
		{
			VoidW = 0.94f;
			TargetL = 0;
		}
		else if (bBridge)
		{
			VoidW = 0.0f;
			TargetL = (MaxL >= 3) ? 1 : 0;
		}
		else
		{
			const float ShardD = MetricDist(P.Metric, UX - (UX > RiftU ? 0.48f : -0.48f), UY);
			TargetL = (ShardD < 0.34f) ? MaxL : (ShardD < 0.62f) ? FMath::Min(2, MaxL) : 1;
			if (LInf > 0.88f || (AX > 0.76f && AY > 0.76f))
			{
				VoidW = 0.65f;
			}
			else if (bGridBorder)
			{
				VoidW = 0.24f;
			}
		}
		break;
	}
	case EVoxMotif::SpiralAscent:
	default:
	{
		// 四象限阶梯螺旋升台 + 单边虚空断层缝 (保证 |ΔL|<=1 无矛盾)
		const bool bVoidSeam = (UX > 0.20f && AY < 0.16f);
		if (bVoidSeam)
		{
			VoidW = 0.88f;
			TargetL = 0;
		}
		else if (LInf < 0.26f)
		{
			TargetL = 1;
		}
		else
		{
			int32 Q = 0;
			if (UX >= 0.0f && UY >= 0.0f)      { Q = 0; }
			else if (UX < 0.0f && UY >= 0.0f)  { Q = 1; }
			else if (UX < 0.0f && UY < 0.0f)   { Q = 2; }
			else                               { Q = 3; }
			if (!P.bClockwise)
			{
				Q = (4 - Q) & 3;
			}
			TargetL = FMath::Clamp(Q, 0, MaxL);
			if (LInf > 0.94f || (AX > 0.82f && AY > 0.82f))
			{
				VoidW = 0.44f;
			}
			else if (bGridBorder)
			{
				VoidW = 0.15f;
			}
		}
		break;
	}
	}

	if (Label == 0)
	{
		return VoidW;
	}

	const int32 L = FMath::Clamp(Label - 1, 0, 3);
	TargetL = FMath::Clamp(TargetL, 0, MaxL);
	const int32 D = FMath::Abs(L - TargetL);
	float W = (D == 0) ? 1.0f : (D == 1) ? 0.30f : (D == 2) ? 0.04f : 0.0f;
	if (L > MaxL)
	{
		W *= 0.15f;
	}
	return (W > 0.0f) ? FMath::Pow(W, P.EntropyTemp) : 0.0f;
}

bool AWFC3DArenaGenerator_Voxel::CollapseHeightField(
	FRandomStream& Rng, const FVoxFieldParams& P, uint8* OutL)
{
	// 在 10x10 宏格 (2x2 子格, 末行/末列 1 宽) 上坍缩: 平台至少 800cm 厚,
	// 楼梯低格背后必有同层入口格, 细环结构性不可达的问题从根上消失。
	constexpr int32 MW = 10;
	constexpr int32 MH = 10;
	auto MIdx = [](int32 X, int32 Y) { return X + Y * MW; };

	uint8 Dom[MW * MH];
	FMemory::Memset(Dom, DomAll, sizeof(Dom));

	auto PopCount = [](uint8 M) { return FMath::CountBits(static_cast<uint32>(M)); };

	// 弧相容: 从 Cell 域裁剪出发, 把约束沿 4 邻传播
	auto Propagate = [&](int32 StartIdx) -> bool
	{
		TArray<int32> Queue;
		Queue.Add(StartIdx);
		TBitArray<> InQ;
		InQ.Init(false, MW * MH);
		InQ[StartIdx] = true;
		while (Queue.Num() > 0)
		{
			const int32 A = Queue.Pop();
			InQ[A] = false;
			const int32 AX = A % MW;
			const int32 AY = A / MW;
			for (int32 S = 0; S < 4; ++S)
			{
				const int32 BX = AX + VDX[S];
				const int32 BY = AY + VDY[S];
				if (BX < 0 || BY < 0 || BX >= MW || BY >= MH)
				{
					continue;
				}
				const int32 B = MIdx(BX, BY);
				uint8 NewDom = 0;
				for (int32 Lb = 0; Lb < 5; ++Lb)
				{
					if ((Dom[B] & (1 << Lb)) == 0)
					{
						continue;
					}
					for (int32 La = 0; La < 5; ++La)
					{
						if ((Dom[A] & (1 << La)) && LabelsCompatible(La, Lb))
						{
							NewDom |= (1 << Lb);
							break;
						}
					}
				}
				if (NewDom != Dom[B])
				{
					Dom[B] = NewDom;
					if (NewDom == 0)
					{
						return false;
					}
					if (!InQ[B])
					{
						InQ[B] = true;
						Queue.Add(B);
					}
				}
			}
		}
		return true;
	};

	// 母题几何锚点约束: 只施加不引发矛盾的可选锚点
	auto TryAnchor = [&](int32 MX, int32 MY, int32 Label)
	{
		if (MX < 0 || MY < 0 || MX >= MW || MY >= MH || Label < 0 || Label > 4)
		{
			return;
		}
		const int32 Idx = MIdx(MX, MY);
		if ((Dom[Idx] & (1 << Label)) == 0)
		{
			return;
		}
		uint8 Backup[MW * MH];
		FMemory::Memcpy(Backup, Dom, sizeof(Dom));
		Dom[Idx] = static_cast<uint8>(1 << Label);
		if (!Propagate(Idx))
		{
			FMemory::Memcpy(Dom, Backup, sizeof(Dom));
		}
	};

	auto MapMacro = [&](int32 UXM, int32 UYM, int32& OutMX, int32& OutMY)
	{
		int32 X = UXM;
		int32 Y = UYM;
		for (int32 R = 0; R < (P.Rot90 & 3); ++R)
		{
			const int32 NX = Y;
			const int32 NY = 9 - X;
			X = NX;
			Y = NY;
		}
		if (P.bFlipX) { X = 9 - X; }
		if (P.bFlipY) { Y = 9 - Y; }
		OutMX = X;
		OutMY = Y;
	};
	auto TryAnchorRot = [&](int32 UXM, int32 UYM, int32 Label)
	{
		int32 MX = 0, MY = 0;
		MapMacro(UXM, UYM, MX, MY);
		TryAnchor(MX, MY, Label);
	};

	const int32 CenterMX = FMath::Clamp(FMath::RoundToInt(P.Cx * 0.5f), 2, 7);
	const int32 CenterMY = FMath::Clamp(FMath::RoundToInt(P.Cy * 0.5f), 2, 7);
	const int32 HighLab = FMath::Clamp(P.MaxL + 1, 1, 4);

	switch (P.Motif)
	{
	case EVoxMotif::SteppedZiggurat:
		TryAnchor(CenterMX, CenterMY, HighLab);
		TryAnchor(0, 0, 0);
		TryAnchor(9, 0, 0);
		TryAnchor(0, 9, 0);
		TryAnchor(9, 9, 0);
		if (P.Metric == 1 || P.Metric == 2)
		{
			TryAnchor(1, 0, 0); TryAnchor(0, 1, 0);
			TryAnchor(8, 0, 0); TryAnchor(9, 1, 0);
			TryAnchor(0, 8, 0); TryAnchor(1, 9, 0);
			TryAnchor(9, 8, 0); TryAnchor(8, 9, 0);
		}
		break;
	case EVoxMotif::TwinCitadel:
		TryAnchorRot(2, 5, HighLab);
		TryAnchorRot(7, 4, FMath::Max(2, HighLab - 1));
		TryAnchorRot(4, 5, 1);
		TryAnchorRot(4, 0, 0); TryAnchorRot(5, 0, 0);
		TryAnchorRot(4, 1, 0); TryAnchorRot(5, 1, 0);
		TryAnchorRot(4, 9, 0); TryAnchorRot(5, 9, 0);
		TryAnchorRot(4, 8, 0); TryAnchorRot(5, 8, 0);
		TryAnchorRot(0, 0, 0); TryAnchorRot(9, 9, 0);
		break;
	case EVoxMotif::AxialTerrace:
		TryAnchorRot(0, 0, 0); TryAnchorRot(1, 0, 0); TryAnchorRot(0, 1, 0);
		TryAnchorRot(9, 9, 0); TryAnchorRot(8, 9, 0); TryAnchorRot(9, 8, 0);
		TryAnchorRot(1, 5, 1);
		TryAnchorRot(8, 4, HighLab);
		break;
	case EVoxMotif::CourtyardHollow:
		TryAnchor(CenterMX, CenterMY, 1);
		TryAnchor(CenterMX - 1, CenterMY, 1);
		TryAnchorRot(1, 1, HighLab);
		TryAnchorRot(8, 8, HighLab);
		TryAnchorRot(0, 0, 0);
		TryAnchorRot(0, 9, 0);
		TryAnchorRot(9, 4, 1);
		TryAnchorRot(9, 5, 1);
		break;
	case EVoxMotif::FracturedArchipelago:
	{
		// 双岛主峰 + 两端开放裂谷 + 双确认可通行窄桥 + 外角剪切
		TryAnchorRot(2, 4, HighLab);
		TryAnchorRot(7, 5, FMath::Max(2, HighLab - 1));
		TryAnchorRot(4, 2, 1); TryAnchorRot(5, 2, 1);
		TryAnchorRot(4, 7, 1); TryAnchorRot(5, 7, 1);
		TryAnchorRot(4, 0, 0); TryAnchorRot(4, 1, 0);
		TryAnchorRot(4, 4, 0); TryAnchorRot(4, 5, 0);
		TryAnchorRot(4, 8, 0); TryAnchorRot(4, 9, 0);
		TryAnchorRot(0, 0, 0); TryAnchorRot(9, 9, 0);
		break;
	}
	case EVoxMotif::SpiralAscent:
		TryAnchor(CenterMX, CenterMY, 2);
		TryAnchorRot(6, 4, 0); TryAnchorRot(7, 4, 0);
		TryAnchorRot(8, 4, 0); TryAnchorRot(9, 4, 0);
		TryAnchorRot(0, 0, 0); TryAnchorRot(9, 9, 0);
		break;
	default:
		break;
	}

	for (int32 Settled = 0; Settled < MW * MH; ++Settled)
	{
		// 最小熵未定格 + 小随机扰动
		int32 Best = INDEX_NONE;
		float BestScore = FLT_MAX;
		for (int32 I = 0; I < MW * MH; ++I)
		{
			const int32 C = PopCount(Dom[I]);
			if (C <= 1)
			{
				continue;
			}
			const float Score = C + Rng.FRand();
			if (Score < BestScore)
			{
				BestScore = Score;
				Best = I;
			}
		}
		if (Best == INDEX_NONE)
		{
			break;
		}

		const int32 X = Best % MW;
		const int32 Y = Best / MW;

		// 已坍缩同标签邻居数 -> 权重乘以 CoherenceBias^SameN, 促成整洁大平台
		int32 SameN[5] = { 0, 0, 0, 0, 0 };
		for (int32 S = 0; S < 4; ++S)
		{
			const int32 NX = X + VDX[S];
			const int32 NY = Y + VDY[S];
			if (NX < 0 || NY < 0 || NX >= MW || NY >= MH)
			{
				continue;
			}
			const uint8 ND = Dom[MIdx(NX, NY)];
			if (PopCount(ND) == 1)
			{
				const int32 NL = FMath::FloorLog2(ND);
				++SameN[NL];
			}
		}

		// 先验取宏格的代表子格坐标 (末列/末行只有 1 宽)
		const int32 RX = FMath::Min(X * 2, GridW - 1);
		const int32 RY = FMath::Min(Y * 2, GridH - 1);
		float Weights[5];
		float Total = 0.0f;
		for (int32 Lb = 0; Lb < 5; ++Lb)
		{
			Weights[Lb] = ((Dom[Best] & (1 << Lb)) == 0) ? 0.0f
				: PriorWeight(P, RX, RY, Lb) * FMath::Pow(P.CoherenceBias, SameN[Lb]);
			Total += Weights[Lb];
		}
		if (Total <= 0.0f)
		{
			// 若先验全 0 (强约束裁剪后), 退化为均匀分布避免无谓失败
			for (int32 Lb = 0; Lb < 5; ++Lb)
			{
				Weights[Lb] = ((Dom[Best] & (1 << Lb)) == 0) ? 0.0f : 1.0f;
				Total += Weights[Lb];
			}
		}
		if (Total <= 0.0f)
		{
			return false;
		}

		float Pick = Rng.FRand() * Total;
		int32 Chosen = 4;
		for (int32 Lb = 0; Lb < 5; ++Lb)
		{
			Pick -= Weights[Lb];
			if (Pick <= 0.0f)
			{
				Chosen = Lb;
				break;
			}
		}
		Dom[Best] = static_cast<uint8>(1 << Chosen);
		if (!Propagate(Best))
		{
			return false;
		}
	}

	// 宏格展开回 19x19: 末行/末列宏格只覆盖 1 个子格
	for (int32 Y = 0; Y < GridH; ++Y)
	{
		for (int32 X = 0; X < GridW; ++X)
		{
			const int32 Lb = FMath::FloorLog2(Dom[MIdx(X / 2, Y / 2)]);
			OutL[VoxCell(X, Y)] = (Lb == 0) ? LVoid : static_cast<uint8>(Lb - 1);
		}
	}
	return true;
}

void AWFC3DArenaGenerator_Voxel::ChiselGeometricEdges(
	FRandomStream& Rng, const FVoxFieldParams& P, uint8* L) const
{
	// 细网格几何切角: 对邻接 2 个及以上 Void 的外凸 1x1 宏格角进行台阶化倒角,
	// 打破纯 2x2 块感, 让轮廓呈现 45° 阶梯斜切与建筑台地感。
	TArray<int32> CornerCands;
	for (int32 Y = 0; Y < GridH; ++Y)
	{
		for (int32 X = 0; X < GridW; ++X)
		{
			const int32 Idx = VoxCell(X, Y);
			if (L[Idx] == LVoid)
			{
				continue;
			}
			int32 VoidAdj = 0;
			for (int32 S = 0; S < 4; ++S)
			{
				const int32 NX = X + VDX[S];
				const int32 NY = Y + VDY[S];
				if (NX < 0 || NY < 0 || NX >= GridW || NY >= GridH
					|| L[VoxCell(NX, NY)] == LVoid)
				{
					++VoidAdj;
				}
			}
			if (VoidAdj >= 2)
			{
				CornerCands.Add(Idx);
			}
		}
	}

	const float TrimChance = (P.Motif == EVoxMotif::SteppedZiggurat
		|| P.Motif == EVoxMotif::FracturedArchipelago) ? 0.55f : 0.40f;
	for (const int32 Idx : CornerCands)
	{
		const int32 X = Idx % GridW;
		const int32 Y = Idx / GridW;
		if (Rng.FRand() > TrimChance)
		{
			continue;
		}
		// 统计西/东出生侧余量, 避免削光出生格
		int32 West = 0, East = 0;
		for (int32 CY = 0; CY < GridH; ++CY)
		{
			for (int32 CX = 0; CX < GridW; ++CX)
			{
				if (L[VoxCell(CX, CY)] == LVoid) { continue; }
				if (CX <= 4) { ++West; }
				if (CX >= 14) { ++East; }
			}
		}
		if ((X <= 4 && West <= 14) || (X >= 14 && East <= 14))
		{
			continue;
		}
		// 一半概率切为 Void (斜切轮廓), 一半概率降一层 (建筑退台)
		if (L[Idx] > 0 && Rng.FRand() < 0.5f)
		{
			bool bDropOk = true;
			const uint8 NewL = L[Idx] - 1;
			for (int32 S = 0; S < 4; ++S)
			{
				const int32 NX = X + VDX[S];
				const int32 NY = Y + VDY[S];
				if (NX >= 0 && NY >= 0 && NX < GridW && NY < GridH)
				{
					const uint8 NL = L[VoxCell(NX, NY)];
					if (NL != LVoid && FMath::Abs(static_cast<int32>(NL) - static_cast<int32>(NewL)) > 1)
					{
						bDropOk = false;
						break;
					}
				}
			}
			if (bDropOk)
			{
				L[Idx] = NewL;
			}
		}
		else
		{
			L[Idx] = LVoid;
		}
	}
}

void AWFC3DArenaGenerator_Voxel::FixupSmallRegions(uint8* L)
{
	// 清理偶发的内部小型虚空针孔 (不碰触地图边界且面积 <4 格的 Void 块直接填平)
	{
		uint8 VSeen[GridW * GridH];
		FMemory::Memzero(VSeen, sizeof(VSeen));
		for (int32 I = 0; I < GridW * GridH; ++I)
		{
			if (L[I] != LVoid || VSeen[I])
			{
				continue;
			}
			TArray<int32> Comp;
			TArray<int32> Stack;
			Stack.Add(I);
			VSeen[I] = 1;
			bool bTouchesBorder = false;
			uint8 MinNeighborL = 255;
			while (Stack.Num() > 0)
			{
				const int32 A = Stack.Pop();
				Comp.Add(A);
				const int32 AX = A % GridW;
				const int32 AY = A / GridW;
				if (AX == 0 || AY == 0 || AX == GridW - 1 || AY == GridH - 1)
				{
					bTouchesBorder = true;
				}
				for (int32 S = 0; S < 4; ++S)
				{
					const int32 BX = AX + VDX[S];
					const int32 BY = AY + VDY[S];
					if (BX < 0 || BY < 0 || BX >= GridW || BY >= GridH)
					{
						continue;
					}
					const int32 B = VoxCell(BX, BY);
					if (L[B] == LVoid)
					{
						if (!VSeen[B])
						{
							VSeen[B] = 1;
							Stack.Add(B);
						}
					}
					else
					{
						MinNeighborL = FMath::Min(MinNeighborL, L[B]);
					}
				}
			}
			if (!bTouchesBorder && Comp.Num() < 4 && MinNeighborL != 255)
			{
				for (const int32 Cell : Comp)
				{
					L[Cell] = MinNeighborL;
				}
			}
		}
	}

	// <14 格的同高连通块并入接壤最多的邻层 (平票取最低);
	// 只向下并会留下被高层包围的孤岛, 区域数一多楼梯邻接必断。
	bool bChanged = true;
	for (int32 Guard = 0; Guard < 12 && bChanged; ++Guard)
	{
		bChanged = false;
		int32 Region[GridW * GridH];
		FMemory::Memset(Region, 0xFF, sizeof(Region));
		TArray<int32> RegionSize;
		for (int32 I = 0; I < GridW * GridH; ++I)
		{
			if (L[I] == LVoid || Region[I] != -1)
			{
				continue;
			}
			const int32 Rid = RegionSize.Num();
			RegionSize.Add(0);
			TArray<int32> Stack;
			Stack.Add(I);
			Region[I] = Rid;
			while (Stack.Num() > 0)
			{
				const int32 A = Stack.Pop();
				++RegionSize[Rid];
				const int32 AX = A % GridW;
				const int32 AY = A / GridW;
				for (int32 S = 0; S < 4; ++S)
				{
					const int32 BX = AX + VDX[S];
					const int32 BY = AY + VDY[S];
					if (BX < 0 || BY < 0 || BX >= GridW || BY >= GridH)
					{
						continue;
					}
					const int32 B = VoxCell(BX, BY);
					if (Region[B] == -1 && L[B] == L[A])
					{
						Region[B] = Rid;
						Stack.Add(B);
					}
				}
			}
		}

		for (int32 I = 0; I < GridW * GridH; ++I)
		{
			if (L[I] == LVoid || RegionSize[Region[I]] >= 14)
			{
				continue;
			}
			// 并入接壤边数最多的非 Void 层 (平票取最低层)
			const int32 AX = I % GridW;
			const int32 AY = I / GridW;
			int32 Touch[4] = { 0, 0, 0, 0 };
			for (int32 S = 0; S < 4; ++S)
			{
				const int32 BX = AX + VDX[S];
				const int32 BY = AY + VDY[S];
				if (BX < 0 || BY < 0 || BX >= GridW || BY >= GridH)
				{
					continue;
				}
				const uint8 NL = L[VoxCell(BX, BY)];
				if (NL != LVoid)
				{
					++Touch[NL];
				}
			}
			int32 BestL = -1;
			int32 BestT = 0;
			for (int32 T = 0; T <= 3; ++T)
			{
				if (Touch[T] > BestT)
				{
					BestT = Touch[T];
					BestL = T;
				}
			}
			if (BestL >= 0 && BestL != L[I])
			{
				L[I] = static_cast<uint8>(BestL);
				bChanged = true;
			}
		}
	}

	// 兜底: 松弛 |ΔL|<=1 (并入可能制造新的落差)
	for (int32 Guard = 0; Guard < 64; ++Guard)
	{
		bool bAny = false;
		for (int32 Y = 0; Y < GridH; ++Y)
		{
			for (int32 X = 0; X < GridW; ++X)
			{
				const int32 A = VoxCell(X, Y);
				if (L[A] == LVoid)
				{
					continue;
				}
				for (int32 S = 1; S <= 2; ++S)
				{
					const int32 BX = X + VDX[S];
					const int32 BY = Y + VDY[S];
					if (BX < 0 || BY < 0 || BX >= GridW || BY >= GridH)
					{
						continue;
					}
					const int32 B = VoxCell(BX, BY);
					if (L[B] == LVoid)
					{
						continue;
					}
					if (L[A] > L[B] + 1) { L[A] = L[B] + 1; bAny = true; }
					else if (L[B] > L[A] + 1) { L[B] = L[A] + 1; bAny = true; }
				}
			}
		}
		if (!bAny)
		{
			break;
		}
	}

	// 删除孤岛区域: 全部邻居都是 Void 或 |ΔL|>1 的同高块永远放不了
	// 楼梯, 留着必然连通失败 (外圈漂浮碎壳靠 Void 缺口表现, 不靠孤岛)。
	for (int32 Guard = 0; Guard < 8; ++Guard)
	{
		int32 Region[GridW * GridH];
		FMemory::Memset(Region, 0xFF, sizeof(Region));
		TArray<int32> RegionSize;
		for (int32 I = 0; I < GridW * GridH; ++I)
		{
			if (L[I] == LVoid || Region[I] != -1)
			{
				continue;
			}
			const int32 Rid = RegionSize.Num();
			RegionSize.Add(0);
			TArray<int32> Stack;
			Stack.Add(I);
			Region[I] = Rid;
			while (Stack.Num() > 0)
			{
				const int32 A = Stack.Pop();
				++RegionSize[Rid];
				const int32 AX = A % GridW;
				const int32 AY = A / GridW;
				for (int32 S = 0; S < 4; ++S)
				{
					const int32 BX = AX + VDX[S];
					const int32 BY = AY + VDY[S];
					if (BX < 0 || BY < 0 || BX >= GridW || BY >= GridH)
					{
						continue;
					}
					const int32 B = VoxCell(BX, BY);
					if (Region[B] == -1 && L[B] == L[A])
					{
						Region[B] = Rid;
						Stack.Add(B);
					}
				}
			}
		}
		TArray<bool> bIsland;
		bIsland.Init(true, RegionSize.Num());
		for (int32 I = 0; I < GridW * GridH; ++I)
		{
			if (L[I] == LVoid) { continue; }
			const int32 AX = I % GridW;
			const int32 AY = I / GridW;
			for (int32 S = 0; S < 4; ++S)
			{
				const int32 BX = AX + VDX[S];
				const int32 BY = AY + VDY[S];
				if (BX < 0 || BY < 0 || BX >= GridW || BY >= GridH)
				{
					continue;
				}
				const int32 B = VoxCell(BX, BY);
				if (L[B] == LVoid || Region[B] == Region[I])
				{
					continue;
				}
				const int32 D = FMath::Abs(
					static_cast<int32>(L[B]) - static_cast<int32>(L[I]));
				if (D <= 1 && Region[I] < bIsland.Num())
				{
					bIsland[Region[I]] = false;
				}
			}
		}
		bool bAny = false;
		for (int32 I = 0; I < GridW * GridH; ++I)
		{
			if (Region[I] >= 0 && Region[I] < bIsland.Num() && bIsland[Region[I]])
			{
				L[I] = LVoid;
				bAny = true;
			}
		}
		if (!bAny)
		{
			break;
		}
	}
}

bool AWFC3DArenaGenerator_Voxel::PlaceStairs(FRandomStream& Rng, FVoxPlan& Plan)
{
	const int32 N = GridW * GridH;
	Plan.Stairs.Reset();
	Plan.RegionOf.Init(-1, N);
	if (Plan.RegionOf.Num() != N)
	{
		return false;
	}

	// 同高连通区域编号
	TArray<int32> RegionSize;
	for (int32 I = 0; I < N; ++I)
	{
		if (Plan.L[I] == LVoid || Plan.RegionOf[I] != -1)
		{
			continue;
		}
		const int32 Rid = RegionSize.Num();
		RegionSize.Add(0);
		TArray<int32> Stack;
		Stack.Add(I);
		Plan.RegionOf[I] = Rid;
		while (Stack.Num() > 0)
		{
			const int32 A = Stack.Pop();
			++RegionSize[Rid];
			const int32 AX = A % GridW;
			const int32 AY = A / GridW;
			for (int32 S = 0; S < 4; ++S)
			{
				const int32 BX = AX + VDX[S];
				const int32 BY = AY + VDY[S];
				if (BX < 0 || BY < 0 || BX >= GridW || BY >= GridH)
				{
					continue;
				}
				const int32 B = VoxCell(BX, BY);
				if (Plan.RegionOf[B] == -1 && Plan.L[B] == Plan.L[A])
				{
					Plan.RegionOf[B] = Rid;
					Stack.Add(B);
				}
			}
		}
	}


	// 区域间 ΔL=1 的邻接: (Ra,Rb) -> 共享边列表 (低侧格, 方向)
	struct FAdj
	{
		int32 Ra = 0;
		int32 Rb = 0;
		TArray<FVoxStair> Edges;
	};
	TArray<FAdj> Adjs;
	for (int32 Y = 0; Y < GridH; ++Y)
	{
		for (int32 X = 0; X < GridW; ++X)
		{
			for (int32 S = 1; S <= 2; ++S)
			{
				const int32 BX = X + VDX[S];
				const int32 BY = Y + VDY[S];
				if (BX < 0 || BY < 0 || BX >= GridW || BY >= GridH)
				{
					continue;
				}
				const int32 A = VoxCell(X, Y);
				const int32 B = VoxCell(BX, BY);
				if (Plan.L[A] == LVoid || Plan.L[B] == LVoid
					|| Plan.RegionOf[A] < 0 || Plan.RegionOf[B] < 0)
				{
					continue;
				}
				const int32 La = Plan.L[A];
				const int32 Lb = Plan.L[B];
				if (FMath::Abs(La - Lb) != 1 || Plan.RegionOf[A] == Plan.RegionOf[B])
				{
					continue;
				}
				const int32 Ra = FMath::Min(Plan.RegionOf[A], Plan.RegionOf[B]);
				const int32 Rb = FMath::Max(Plan.RegionOf[A], Plan.RegionOf[B]);
				FAdj* Found = nullptr;
				for (FAdj& E : Adjs)
				{
					if (E.Ra == Ra && E.Rb == Rb)
					{
						Found = &E;
						break;
					}
				}
				if (!Found)
				{
					FAdj NewAdj;
					NewAdj.Ra = Ra;
					NewAdj.Rb = Rb;
					Found = &Adjs[Adjs.Add(NewAdj)];
				}
				FVoxStair St;
				if (La < Lb) { St.LowX = X; St.LowY = Y; St.Dir = S; }
				else { St.LowX = BX; St.LowY = BY; St.Dir = (S + 2) % 4; }
				Found->Edges.Add(St);
			}
		}
	}


	// 丢弃过小区域参与的邻接: <4 格的落点在 nav 上烘不出可靠可站面
	// (实测 1~2 格孤岛落点探针必 UNREACHABLE)。小区域此后必然不可达,
	// 由连通修复环把它并进邻层, 比放一个注定走不通的楼梯干净。
	for (int32 I = Adjs.Num() - 1; I >= 0; --I)
	{
		if (FMath::Min(RegionSize[Adjs[I].Ra], RegionSize[Adjs[I].Rb]) < 4)
		{
			Adjs.RemoveAt(I);
		}
	}

	// Kruskal: 先保证全连通 (生成树), 再额外加 ~30% 环路
	TArray<int32> Edges;
	for (int32 I = 0; I < Adjs.Num(); ++I)
	{
		Edges.Add(I);
	}
	for (int32 I = Edges.Num() - 1; I > 0; --I)
	{
		Edges.Swap(I, Rng.RandRange(0, I));
	}

	TArray<int32> Parent;
	Parent.Init(-1, RegionSize.Num());
	auto Find = [&Parent](int32 R) -> int32
	{
		while (Parent[R] >= 0) { R = Parent[R]; }
		return R;
	};

	TArray<int32> Chosen;
	TArray<int32> Leftover;
	for (int32 E : Edges)
	{
		const int32 Pa = Find(Adjs[E].Ra);
		const int32 Pb = Find(Adjs[E].Rb);
		if (Pa != Pb)
		{
			Parent[Pa] = Pb;
			Chosen.Add(E);
		}
		else
		{
			Leftover.Add(E);
		}
	}
	const int32 Extra = FMath::Min(Leftover.Num(),
		FMath::CeilToInt(Leftover.Num() * 0.3f));
	for (int32 I = 0; I < Extra; ++I)
	{
		Chosen.Add(Leftover[I]);
	}


	// 每个邻接在共享边中随机选一条; 楼梯角色格(入口/低/高)互斥, 入口必须同层
	Plan.RoleCells.Reset();
	Plan.LowEntry.Reset();
	Plan.LowHigh.Reset();
	for (int32 E : Chosen)
	{
		TArray<FVoxStair> Cands = Adjs[E].Edges;
		for (int32 I = Cands.Num() - 1; I > 0; --I)
		{
			Cands.Swap(I, Rng.RandRange(0, I));
		}
		bool bPlaced = false;
		int32 SkipNoApp = 0, SkipRole = 0;
		for (const FVoxStair& St : Cands)
		{
			const int32 LowIdx = VoxCell(St.LowX, St.LowY);
			const int32 HighIdx = VoxCell(St.LowX + VDX[St.Dir],
				St.LowY + VDY[St.Dir]);
			const uint8 LowL = Plan.L[LowIdx];
			// 实测: 侧向登梯 nav 烘不出 (台阶侧边 25cm 唇沿不被当成可跨步),
			// 只认正对入口 (低格反方向同层格)。同层侧邻居仍打角色格,
			// 防止掩体把梯脚围死。
			const int32 EX = St.LowX - VDX[St.Dir];
			const int32 EY = St.LowY - VDY[St.Dir];
			if (EX < 0 || EY < 0 || EX >= GridW || EY >= GridH)
			{
				++SkipNoApp;
				continue;
			}
			const int32 EntryIdx = VoxCell(EX, EY);
			if (Plan.L[EntryIdx] != LowL || Plan.RoleCells.Contains(EntryIdx))
			{
				++SkipNoApp;
				continue;
			}
			// 一格一角
			if (Plan.RoleCells.Contains(LowIdx) || Plan.RoleCells.Contains(HighIdx))
			{
				++SkipRole;
				continue;
			}
			Plan.RoleCells.Add(LowIdx);
			Plan.RoleCells.Add(HighIdx);
			Plan.RoleCells.Add(EntryIdx);
			for (int32 S2 = 0; S2 < 4; ++S2)
			{
				if (S2 == St.Dir) { continue; }
				const int32 NX = St.LowX + VDX[S2];
				const int32 NY = St.LowY + VDY[S2];
				if (NX < 0 || NY < 0 || NX >= GridW || NY >= GridH)
				{
					continue;
				}
				const int32 NI = VoxCell(NX, NY);
				if (Plan.L[NI] == LowL)
				{
					Plan.RoleCells.Add(NI);
				}
			}
			Plan.LowEntry.Add(LowIdx, EntryIdx);
			Plan.LowHigh.Add(LowIdx, HighIdx);
			Plan.Stairs.Add(St);
			bPlaced = true;
			break;
		}
		// 修复兜底: 全候选失败时, 找能把正对入口格整平为 LowL 的边放
		// 楼梯。入口格必须非角色格, 且整平后与自身其他非 Void 邻居
		// |ΔL|<=1; 入口已在网格外 (低格贴图边) 则该邻接确实无救。
		if (!bPlaced)
		{
			for (const FVoxStair& St : Cands)
			{
				const int32 LowIdx = VoxCell(St.LowX, St.LowY);
				const int32 EX = St.LowX - VDX[St.Dir];
				const int32 EY = St.LowY - VDY[St.Dir];
				if (EX < 0 || EY < 0 || EX >= GridW || EY >= GridH)
				{
					continue;
				}
				const int32 EntryIdx = VoxCell(EX, EY);
				const int32 HighIdx = VoxCell(St.LowX + VDX[St.Dir],
					St.LowY + VDY[St.Dir]);
				if (Plan.RoleCells.Contains(LowIdx) || Plan.RoleCells.Contains(EntryIdx)
					|| Plan.RoleCells.Contains(HighIdx))
				{
					continue;
				}
				const uint8 LowL = Plan.L[LowIdx];
				bool bFlatOk = true;
				for (int32 S2 = 0; S2 < 4 && bFlatOk; ++S2)
				{
					const int32 NX = EX + VDX[S2];
					const int32 NY = EY + VDY[S2];
					if (NX < 0 || NY < 0 || NX >= GridW || NY >= GridH)
					{
						continue;
					}
					const int32 NI = VoxCell(NX, NY);
					if (NI == LowIdx)
					{
						continue;
					}
					const uint8 NL = Plan.L[NI];
					if (NL != LVoid
						&& FMath::Abs(static_cast<int32>(NL) - static_cast<int32>(LowL)) > 1)
					{
						bFlatOk = false;
					}
				}
				if (!bFlatOk)
				{
					continue;
				}
				Plan.L[EntryIdx] = LowL;
				Plan.RoleCells.Add(LowIdx);
				Plan.RoleCells.Add(EntryIdx);
				Plan.RoleCells.Add(HighIdx);
				Plan.LowEntry.Add(LowIdx, EntryIdx);
				Plan.LowHigh.Add(LowIdx, HighIdx);
				Plan.Stairs.Add(St);
				bPlaced = true;
				break;
			}
		}
		// 找不到合法边也修不了才跳过: BFS 校验兜住连通性
		if (!bPlaced)
		{
			UE_LOG(LogERWFC, Warning,
				TEXT("[VoxDiag] adj r%d<->r%d SKIPPED cands=%d noapp=%d role=%d"),
				Adjs[E].Ra, Adjs[E].Rb, Cands.Num(), SkipNoApp, SkipRole);
		}
	}
	return Plan.Stairs.Num() > 0;
}

bool AWFC3DArenaGenerator_Voxel::CheckConnectivity(
	const FVoxPlan& Plan, int32* OutReached) const
{
	const int32 N = GridW * GridH;
	TArray<uint8> Visited;
	Visited.Init(0, N);

	// 楼梯低格只与入口/高格相连 (侧向登梯 nav 烘不出, 实测);
	// 其他格与低格之间仅允许 "入口->低格"

	int32 Start = INDEX_NONE;
	int32 NonVoid = 0;
	for (int32 I = 0; I < N; ++I)
	{
		if (Plan.L[I] != LVoid)
		{
			++NonVoid;
			if (Start == INDEX_NONE) { Start = I; }
		}
	}
	if (Start == INDEX_NONE)
	{
		return false;
	}

	TArray<int32> Stack;
	Stack.Add(Start);
	Visited[Start] = 1;
	int32 Count = 0;
	while (Stack.Num() > 0)
	{
		const int32 A = Stack.Pop();
		++Count;
		const int32 AX = A % GridW;
		const int32 AY = A / GridW;
		for (int32 S = 0; S < 4; ++S)
		{
			const int32 BX = AX + VDX[S];
			const int32 BY = AY + VDY[S];
			if (BX < 0 || BY < 0 || BX >= GridW || BY >= GridH)
			{
				continue;
			}
			const int32 B = VoxCell(BX, BY);
			if (Visited[B] || Plan.L[B] == LVoid)
			{
				continue;
			}
			const int32* ALow = Plan.LowEntry.Find(A);
			const int32* BLow = Plan.LowEntry.Find(B);
			if (ALow)
			{
				// A 是低格: 只允许去入口或高格
				if (B != *ALow && B != Plan.LowHigh[A])
				{
					continue;
				}
			}
			else if (BLow)
			{
				// B 是低格: 只有它的入口(或高格)能进
				if (A != *BLow && A != Plan.LowHigh[B])
				{
					continue;
				}
			}
			else if (Plan.L[A] != Plan.L[B])
			{
				continue;
			}
			Visited[B] = 1;
			Stack.Add(B);
		}
	}
	if (OutReached) { *OutReached = Count; }
	return Count == NonVoid;
}

bool AWFC3DArenaGenerator_Voxel::MergeSmallestUnreached(FVoxPlan& Plan) const
{
	const int32 N = GridW * GridH;
	TArray<uint8> Visited;
	Visited.Init(0, N);
	int32 Start = INDEX_NONE;
	for (int32 I = 0; I < N; ++I)
	{
		if (Plan.L[I] != LVoid) { Start = I; break; }
	}
	if (Start == INDEX_NONE)
	{
		return false;
	}
	TArray<int32> Stack;
	Stack.Add(Start);
	Visited[Start] = 1;
	while (Stack.Num() > 0)
	{
		const int32 A = Stack.Pop();
		const int32 AX = A % GridW;
		const int32 AY = A / GridW;
		for (int32 S = 0; S < 4; ++S)
		{
			const int32 BX = AX + VDX[S];
			const int32 BY = AY + VDY[S];
			if (BX < 0 || BY < 0 || BX >= GridW || BY >= GridH)
			{
				continue;
			}
			const int32 B = VoxCell(BX, BY);
			if (Visited[B] || Plan.L[B] == LVoid)
			{
				continue;
			}
			const int32* ALow = Plan.LowEntry.Find(A);
			const int32* BLow = Plan.LowEntry.Find(B);
			if (ALow)
			{
				if (B != *ALow && B != Plan.LowHigh[A]) { continue; }
			}
			else if (BLow)
			{
				if (A != *BLow && A != Plan.LowHigh[B]) { continue; }
			}
			else if (Plan.L[A] != Plan.L[B])
			{
				continue;
			}
			Visited[B] = 1;
			Stack.Add(B);
		}
	}

	// 不可达格分成连通小组 (按 BFS 规则分组, 不按区域号——
	// 挂在楼梯低格非入口侧的同层格和主区同号但不可达)。
	// 取最小一组: 有异层邻居则并入接壤最多的层; 全是同层/虚空邻居
	// (被楼梯拓扑困死) 则整组变 Void——反正本来就到不了。
	TArray<int32> Unreached;
	for (int32 I = 0; I < N; ++I)
	{
		if (Plan.L[I] != LVoid && !Visited[I])
		{
			Unreached.Add(I);
		}
	}
	if (Unreached.Num() == 0)
	{
		return false;
	}
	TSet<int32> InComp;
	TArray<int32> BestComp;
	for (const int32 SeedI : Unreached)
	{
		if (InComp.Contains(SeedI))
		{
			continue;
		}
		TArray<int32> Comp;
		TArray<int32> S;
		S.Add(SeedI);
		InComp.Add(SeedI);
		while (S.Num() > 0)
		{
			const int32 A = S.Pop();
			Comp.Add(A);
			const int32 AX = A % GridW;
			const int32 AY = A / GridW;
			for (int32 D = 0; D < 4; ++D)
			{
				const int32 BX = AX + VDX[D];
				const int32 BY = AY + VDY[D];
				if (BX < 0 || BY < 0 || BX >= GridW || BY >= GridH)
				{
					continue;
				}
				const int32 B = VoxCell(BX, BY);
				if (!InComp.Contains(B) && Plan.L[B] != LVoid && !Visited[B])
				{
					InComp.Add(B);
					S.Add(B);
				}
			}
		}
		if (BestComp.Num() == 0 || Comp.Num() < BestComp.Num())
		{
			BestComp = Comp;
		}
	}
	TSet<int32> CompSet(BestComp);
	int32 Touch[4] = { 0, 0, 0, 0 };
	for (const int32 I : BestComp)
	{
		const int32 AX = I % GridW;
		const int32 AY = I / GridW;
		for (int32 D = 0; D < 4; ++D)
		{
			const int32 BX = AX + VDX[D];
			const int32 BY = AY + VDY[D];
			if (BX < 0 || BY < 0 || BX >= GridW || BY >= GridH)
			{
				continue;
			}
			const int32 B = VoxCell(BX, BY);
			if (Plan.L[B] != LVoid && !CompSet.Contains(B))
			{
				++Touch[Plan.L[B]];
			}
		}
	}
	const uint8 OwnL = Plan.L[BestComp[0]];
	int32 BestL = -1, BestT = 0;
	for (int32 T = 0; T <= 3; ++T)
	{
		if (T != OwnL && Touch[T] > BestT) { BestT = Touch[T]; BestL = T; }
	}
	const uint8 NewL = (BestL >= 0) ? static_cast<uint8>(BestL) : LVoid;
	for (const int32 I : BestComp)
	{
		Plan.L[I] = NewL;
	}
	return true;
}

void AWFC3DArenaGenerator_Voxel::DumpPlanAscii(const FVoxPlan& Plan, int32 Seed) const
{
	UE_LOG(LogERWFC, Log, TEXT("[VoxelDump] seed=%d motif=%s stairs=%d maxL=%d"),
		Seed, MotifName(Plan.Motif), Plan.Stairs.Num(), Plan.MaxPresentLev);
	for (int32 Y = 0; Y < GridH; ++Y)
	{
		FString Row;
		for (int32 X = 0; X < GridW; ++X)
		{
			const int32 I = VoxCell(X, Y);
			if (Plan.L[I] == LVoid) { Row += TEXT("~"); }
			else if (Plan.LowEntry.Contains(I)) { Row += TEXT("S"); }
			else if (Plan.CoverCells.Contains(I)) { Row += TEXT("C"); }
			else { Row += FString::Printf(TEXT("%d"), Plan.L[I]); }
		}
		UE_LOG(LogERWFC, Log, TEXT("[VoxelDump] %s"), *Row);
	}
}

bool AWFC3DArenaGenerator_Voxel::BuildPlan(
	int32 Seed, FRandomStream& Rng, FVoxPlan& OutPlan, int32 ForcedMotif)
{
	SampleFieldParams(Rng, ForcedMotif, OutPlan.Params);
	OutPlan.Motif = OutPlan.Params.Motif;
	OutPlan.CoverCells.Reset();

	if (!CollapseHeightField(Rng, OutPlan.Params, OutPlan.L))
	{
		UE_LOG(LogERWFC, Warning, TEXT("[VoxDiag] motif=%s fail: collapse"),
			MotifName(OutPlan.Motif));
		return false;
	}
	ChiselGeometricEdges(Rng, OutPlan.Params, OutPlan.L);
	FixupSmallRegions(OutPlan.L);

	// 最大同层连通区域 >= 非 Void 格数 18% (保证主要平地尺寸)
	int32 NonVoid = 0;
	int32 Region[GridW * GridH];
	FMemory::Memset(Region, 0xFF, sizeof(Region));
	int32 BestRegion = 0;
	for (int32 I = 0; I < GridW * GridH; ++I)
	{
		if (OutPlan.L[I] == LVoid)
		{
			continue;
		}
		++NonVoid;
		if (Region[I] != -1)
		{
			continue;
		}
		int32 Size = 0;
		TArray<int32> Stack;
		Stack.Add(I);
		Region[I] = 1;
		while (Stack.Num() > 0)
		{
			const int32 A = Stack.Pop();
			++Size;
			const int32 AX = A % GridW;
			const int32 AY = A / GridW;
			for (int32 S = 0; S < 4; ++S)
			{
				const int32 BX = AX + VDX[S];
				const int32 BY = AY + VDY[S];
				if (BX < 0 || BY < 0 || BX >= GridW || BY >= GridH)
				{
					continue;
				}
				const int32 B = VoxCell(BX, BY);
				if (Region[B] == -1 && OutPlan.L[B] == OutPlan.L[A])
				{
					Region[B] = 1;
					Stack.Add(B);
				}
			}
		}
		BestRegion = FMath::Max(BestRegion, Size);
	}
	if (NonVoid == 0 || BestRegion * 6 < NonVoid)
	{
		UE_LOG(LogERWFC, Warning,
			TEXT("[VoxDiag] motif=%s fail: region nonvoid=%d best=%d"),
			MotifName(OutPlan.Motif), NonVoid, BestRegion);
		return false;
	}

	// 出生侧: x<=4 与 x>=14 各 >=12 个非 Void 格
	int32 West = 0;
	int32 East = 0;
	for (int32 Y = 0; Y < GridH; ++Y)
	{
		for (int32 X = 0; X < GridW; ++X)
		{
			if (OutPlan.L[VoxCell(X, Y)] == LVoid)
			{
				continue;
			}
			if (X <= 4) { ++West; }
			if (X >= 14) { ++East; }
		}
	}
	if (West < 12 || East < 12)
	{
		UE_LOG(LogERWFC, Warning,
			TEXT("[VoxDiag] motif=%s fail: spawn west=%d east=%d"),
			MotifName(OutPlan.Motif), West, East);
		return false;
	}

	// 连通修复环: 摆楼梯 -> BFS -> 把不可达的最小区域并入接壤最多的
	// 邻层 -> 重摆。最多 6 轮收敛。
	int32 Reached = 0;
	for (int32 Rep = 0; Rep < 6; ++Rep)
	{
		if (!PlaceStairs(Rng, OutPlan))
		{
			UE_LOG(LogERWFC, Warning, TEXT("[VoxDiag] motif=%s fail: stairs"),
				MotifName(OutPlan.Motif));
			return false;
		}
		if (CheckConnectivity(OutPlan, &Reached))
		{
			OutPlan.MaxPresentLev = 0;
			for (int32 I = 0; I < GridW * GridH; ++I)
			{
				if (OutPlan.L[I] != LVoid)
				{
					OutPlan.MaxPresentLev = FMath::Max(OutPlan.MaxPresentLev, OutPlan.L[I]);
				}
			}
			return true;
		}
		if (Rep == 5)
		{
			break;
		}
		if (!MergeSmallestUnreached(OutPlan))
		{
			break;
		}
		FixupSmallRegions(OutPlan.L);
	}

	{
		int32 NumRegions = 0;
		for (int32 I = 0; I < GridW * GridH; ++I)
		{
			NumRegions = FMath::Max(NumRegions, OutPlan.RegionOf[I] + 1);
		}
		UE_LOG(LogERWFC, Warning,
			TEXT("[VoxDiag] motif=%s fail: conn stairs=%d regions=%d reached=%d"),
			MotifName(OutPlan.Motif), OutPlan.Stairs.Num(), NumRegions, Reached);
		return false;
	}
}

bool AWFC3DArenaGenerator_Voxel::BuildPlanForTest(
	int32 Seed, int32 ForcedMotif,
	int32& OutMotif, int32& OutNonVoid, int32& OutStairs,
	int32& OutWest, int32& OutEast, float& OutMaxAdj, uint32& OutHash)
{
	FRandomStream Rng(Seed);
	FVoxPlan Plan;
	Plan.ShellR = Rng.FRandRange(7000.0f, 9000.0f);
	bool bOk = false;
	for (int32 Try = 0; Try < 30; ++Try)
	{
		Plan.Stairs.Reset();
		if (BuildPlan(Seed, Rng, Plan, ForcedMotif))
		{
			bOk = true;
			break;
		}
	}
	if (!bOk)
	{
		return false;
	}

	PartitionBlocks(Plan, Seed, INDEX_NONE);

	OutMotif = static_cast<int32>(Plan.Motif);
	OutNonVoid = 0;
	OutWest = 0;
	OutEast = 0;
	OutHash = 2166136261u;
	for (int32 Y = 0; Y < GridH; ++Y)
	{
		for (int32 X = 0; X < GridW; ++X)
		{
			const uint8 LVal = Plan.L[VoxCell(X, Y)];
			OutHash = (OutHash ^ static_cast<uint32>(LVal + 1)) * 16777619u;
			if (LVal != LVoid)
			{
				++OutNonVoid;
				if (X <= 4) { ++OutWest; }
				if (X >= 14) { ++OutEast; }
			}
		}
	}
	OutStairs = Plan.Stairs.Num();
	OutMaxAdj = 0.0f;
	for (int32 Y = 0; Y < GridH; ++Y)
	{
		for (int32 X = 0; X < GridW; ++X)
		{
			const int32 A = Plan.BlockOf[VoxCell(X, Y)];
			if (A < 0) { continue; }
			for (int32 S = 1; S <= 2; ++S)
			{
				const int32 BX = X + VDX[S];
				const int32 BY = Y + VDY[S];
				if (BX < 0 || BY < 0 || BX >= GridW || BY >= GridH) { continue; }
				const int32 B = Plan.BlockOf[VoxCell(BX, BY)];
				if (B >= 0 && B != A && Plan.Blocks[A].Lev == Plan.Blocks[B].Lev)
				{
					OutMaxAdj = FMath::Max(OutMaxAdj,
						FMath::Abs(Plan.Blocks[A].TopOff - Plan.Blocks[B].TopOff));
				}
			}
		}
	}
	return true;
}

// ---------------------------------------------------------------------------
// 实例化
// ---------------------------------------------------------------------------

UInstancedStaticMeshComponent* AWFC3DArenaGenerator_Voxel::GetMatComponent(EVoxMat Slot)
{
	const int32 Idx = static_cast<int32>(Slot);
	while (MatComponents.Num() <= Idx)
	{
		MatComponents.Add(nullptr);
	}
	if (MatComponents[Idx] && IsValid(MatComponents[Idx]))
	{
		return MatComponents[Idx];
	}

	UInstancedStaticMeshComponent* Comp = NewObject<UInstancedStaticMeshComponent>(
		this, *FString::Printf(TEXT("Vox_%d"), Idx));
	Comp->SetupAttachment(GetRootComponent());
	Comp->SetStaticMesh(CubeMesh);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->SetCanEverAffectNavigation(false);
	Comp->SetMobility(EComponentMobility::Movable);

	switch (Slot)
	{
	case EVoxMat::Concrete: Comp->SetMaterial(0, MatConcrete); break;
	case EVoxMat::Marble: Comp->SetMaterial(0, MatMarble); break;
	case EVoxMat::Glow: if (DynMats.Num() > 0) { Comp->SetMaterial(0, DynMats[0]); } break;
	case EVoxMat::Glass: if (DynMats.Num() > 1) { Comp->SetMaterial(0, DynMats[1]); } break;
	default: break;
	}
	Comp->RegisterComponent();
	MatComponents[Idx] = Comp;
	return Comp;
}

void AWFC3DArenaGenerator_Voxel::AddBox(EVoxMat Slot, const FVector& Center, const FVector& Size)
{
	if (UInstancedStaticMeshComponent* Comp = GetMatComponent(Slot))
	{
		Comp->AddInstance(FTransform(FRotator::ZeroRotator, Center, Size / 100.0f), false);
	}
}

float AWFC3DArenaGenerator_Voxel::ValueNoise3(float X, float Y, float Z) const
{
	const int32 X0 = FMath::FloorToInt(X);
	const int32 Y0 = FMath::FloorToInt(Y);
	const int32 Z0 = FMath::FloorToInt(Z);
	const float Fx = X - X0;
	const float Fy = Y - Y0;
	const float Fz = Z - Z0;
	auto Smooth = [](float T) { return T * T * (3.0f - 2.0f * T); };
	const float U = Smooth(Fx);
	const float V = Smooth(Fy);
	const float W = Smooth(Fz);
	auto Lat = [&](int32 A, int32 B, int32 C)
	{
		return (VoxHash(A, B, C, 613) & 0xFFFF) / 65535.0f;
	};
	const float C00 = FMath::Lerp(Lat(X0, Y0, Z0), Lat(X0 + 1, Y0, Z0), U);
	const float C10 = FMath::Lerp(Lat(X0, Y0 + 1, Z0), Lat(X0 + 1, Y0 + 1, Z0), U);
	const float C01 = FMath::Lerp(Lat(X0, Y0, Z0 + 1), Lat(X0 + 1, Y0, Z0 + 1), U);
	const float C11 = FMath::Lerp(Lat(X0, Y0 + 1, Z0 + 1), Lat(X0 + 1, Y0 + 1, Z0 + 1), U);
	return FMath::Lerp(FMath::Lerp(C00, C10, V), FMath::Lerp(C01, C11, V), W);
}

void AWFC3DArenaGenerator_Voxel::PartitionBlocks(
	FVoxPlan& Plan, int32 Seed, int32 ProbeCell) const
{
	// 几何条板切分: 支持 3x1 / 1x3 / 2x2 / 2x1 / 1x2 / 1x1 拼合,
	// 权重由 SlabStyle 决定, 形成方向感强烈的粗野主义建筑板缝。
	FRandomStream BR(Seed + 7919);
	Plan.Blocks.Reset();
	FMemory::Memset(Plan.BlockOf, 0xFF, sizeof(Plan.BlockOf));

	auto Fits = [&](int32 X, int32 Y, int32 W, int32 H, uint8 Lev) -> bool
	{
		if (X + W > GridW || Y + H > GridH)
		{
			return false;
		}
		for (int32 DY_ = 0; DY_ < H; ++DY_)
		{
			for (int32 DX_ = 0; DX_ < W; ++DX_)
			{
				const int32 I = VoxCell(X + DX_, Y + DY_);
				if (Plan.BlockOf[I] != -1 || Plan.L[I] != Lev)
				{
					return false;
				}
			}
		}
		return true;
	};

	const int32 SlabStyle = Plan.Params.SlabStyle;
	static const float QuantSteps[5] = { -24.0f, -12.0f, 0.0f, 12.0f, 24.0f };
	static const float BottomSteps[4] = { 0.0f, 180.0f, 360.0f, 540.0f };

	for (int32 Y = 0; Y < GridH; ++Y)
	{
		for (int32 X = 0; X < GridW; ++X)
		{
			const int32 Idx = VoxCell(X, Y);
			const uint8 Lev = Plan.L[Idx];
			if (Lev == LVoid || Plan.BlockOf[Idx] != -1)
			{
				continue;
			}
			const float R = BR.FRand();
			int32 W = 1;
			int32 H = 1;

			if (SlabStyle == 1)
			{
				// X-Striated: 长条横板主导
				if (R < 0.40f && Fits(X, Y, 3, 1, Lev)) { W = 3; H = 1; }
				else if (R < 0.80f && Fits(X, Y, 2, 1, Lev)) { W = 2; H = 1; }
				else if (Fits(X, Y, 2, 2, Lev)) { W = 2; H = 2; }
			}
			else if (SlabStyle == 2)
			{
				// Y-Striated: 纵条板主导
				if (R < 0.40f && Fits(X, Y, 1, 3, Lev)) { W = 1; H = 3; }
				else if (R < 0.80f && Fits(X, Y, 1, 2, Lev)) { W = 1; H = 2; }
				else if (Fits(X, Y, 2, 2, Lev)) { W = 2; H = 2; }
			}
			else if (SlabStyle == 3)
			{
				// MonolithGrid: 方整巨块主导
				if (R < 0.65f && Fits(X, Y, 2, 2, Lev)) { W = 2; H = 2; }
				else if (Fits(X, Y, 2, 1, Lev)) { W = 2; H = 1; }
				else if (Fits(X, Y, 1, 2, Lev)) { W = 1; H = 2; }
			}
			else
			{
				// Mixed: 3x1 / 1x3 / 2x2 / 2x1 / 1x2 混合
				const bool bAlt = BR.FRand() < 0.5f;
				if (R < 0.22f)
				{
					if (bAlt && Fits(X, Y, 3, 1, Lev)) { W = 3; H = 1; }
					else if (!bAlt && Fits(X, Y, 1, 3, Lev)) { W = 1; H = 3; }
					else if (Fits(X, Y, 2, 2, Lev)) { W = 2; H = 2; }
				}
				else if (R < 0.58f)
				{
					if (Fits(X, Y, 2, 2, Lev)) { W = 2; H = 2; }
					else if (bAlt && Fits(X, Y, 2, 1, Lev)) { W = 2; H = 1; }
					else if (Fits(X, Y, 1, 2, Lev)) { W = 1; H = 2; }
				}
				else if (R < 0.86f)
				{
					const int32 AW = bAlt ? 2 : 1;
					const int32 AH = bAlt ? 1 : 2;
					const int32 BW = bAlt ? 1 : 2;
					const int32 BH = bAlt ? 2 : 1;
					if (Fits(X, Y, AW, AH, Lev)) { W = AW; H = AH; }
					else if (Fits(X, Y, BW, BH, Lev)) { W = BW; H = BH; }
				}
			}

			FVoxBlock Bl;
			Bl.X = X;
			Bl.Y = Y;
			Bl.W = W;
			Bl.H = H;
			Bl.Lev = Lev;

			bool bRole = (ProbeCell == Idx);
			for (int32 DY_ = 0; DY_ < H && !bRole; ++DY_)
			{
				for (int32 DX_ = 0; DX_ < W && !bRole; ++DX_)
				{
					const int32 I = VoxCell(X + DX_, Y + DY_);
					if (Plan.RoleCells.Contains(I) || I == ProbeCell)
					{
						bRole = true;
					}
				}
			}
			Bl.bPinned = bRole ? 1 : 0;

			// 量化几何台阶起伏 (代替有机 Perlin 波动), pinned 块锁 0
			const int32 StepHash = static_cast<int32>(
				VoxHash(X / 2, Y / 2, Lev + Plan.Params.Rot90, Seed) % 5);
			Bl.TopOff = bRole ? 0.0f : QuantSteps[StepHash];
			Bl.Bottom = -140.0f - BottomSteps[BR.RandRange(0, 3)];

			// 高台焦点区 (MaxPresentLev >= 2) 成片铺设白大理石顶板
			const bool bHighSanctum = (Lev == Plan.MaxPresentLev && Plan.MaxPresentLev >= 2)
				|| (Lev == 3);
			const uint32 MarbleHash = VoxHash(X / 2, Y / 2, 31, Seed);
			Bl.Mat = (bHighSanctum && (MarbleHash % 100) < 65)
				? EVoxMat::Marble
				: EVoxMat::Concrete;

			const int32 BIdx = Plan.Blocks.Add(Bl);
			for (int32 DY_ = 0; DY_ < H; ++DY_)
			{
				for (int32 DX_ = 0; DX_ < W; ++DX_)
				{
					Plan.BlockOf[VoxCell(X + DX_, Y + DY_)] =
						static_cast<int16>(BIdx);
				}
			}
		}
	}

	// 自检修复: 任何非空格必须落在合法块里 (异常值补 1x1 兜底块 + 诊断日志)
	for (int32 I = 0; I < GridW * GridH; ++I)
	{
		if (Plan.L[I] == LVoid)
		{
			continue;
		}
		const int32 B = Plan.BlockOf[I];
		if (B >= 0 && B < Plan.Blocks.Num())
		{
			continue;
		}
		UE_LOG(LogERWFC, Warning,
			TEXT("[Voxel] bad BlockOf[%d]=%d (L=%d, blocks=%d) -> 1x1 fallback block"),
			I, B, Plan.L[I], Plan.Blocks.Num());
		FVoxBlock Bl;
		Bl.X = I % GridW; Bl.Y = I / GridW; Bl.W = 1; Bl.H = 1;
		Bl.Lev = Plan.L[I]; Bl.Bottom = -140.0f; Bl.Mat = EVoxMat::Concrete;
		Plan.BlockOf[I] = static_cast<int16>(Plan.Blocks.Add(Bl));
	}

	// ---- nav 安全松弛: 同层相邻块 |Δh|<=24 (step 35 留充足余量) ----
	TSet<uint32> AdjPairs;
	for (int32 Y = 0; Y < GridH; ++Y)
	{
		for (int32 X = 0; X < GridW; ++X)
		{
			const int32 A = Plan.BlockOf[VoxCell(X, Y)];
			if (A < 0 || A >= Plan.Blocks.Num())
			{
				continue;
			}
			for (int32 S = 1; S <= 2; ++S)
			{
				const int32 BX = X + VDX[S];
				const int32 BY = Y + VDY[S];
				if (BX < 0 || BY < 0 || BX >= GridW || BY >= GridH)
				{
					continue;
				}
				const int32 B = Plan.BlockOf[VoxCell(BX, BY)];
				if (B < 0 || B >= Plan.Blocks.Num() || B == A
					|| Plan.Blocks[B].Lev != Plan.Blocks[A].Lev)
				{
					continue;
				}
				AdjPairs.Add((A < B) ? ((A << 16) | B) : ((B << 16) | A));
			}
		}
	}
	TArray<TPair<int32, int32>> Adj;
	for (uint32 P : AdjPairs)
	{
		Adj.Add(TPair<int32, int32>(P >> 16, P & 0xFFFF));
	}
	for (int32 Pass = 0; Pass < 64; ++Pass)
	{
		bool bAny = false;
		for (TPair<int32, int32>& P : Adj)
		{
			for (int32 T = 0; T < 2; ++T)
			{
				FVoxBlock& B0 = Plan.Blocks[T ? P.Value : P.Key];
				const FVoxBlock& B1 = Plan.Blocks[T ? P.Key : P.Value];
				if (B0.bPinned)
				{
					continue;
				}
				const float NewH = FMath::Clamp(B0.TopOff,
					B1.TopOff - 24.0f, B1.TopOff + 24.0f);
				if (FMath::Abs(NewH - B0.TopOff) > 0.01f)
				{
					B0.TopOff = NewH;
					bAny = true;
				}
			}
		}
		if (!bAny)
		{
			break;
		}
	}
	float HMin = FLT_MAX;
	float HMax = -FLT_MAX;
	float MaxAdj = 0.0f;
	int32 Pinned = 0;
	for (FVoxBlock& B : Plan.Blocks)
	{
		B.TopOff = FMath::RoundToFloat(B.TopOff);
		HMin = FMath::Min(HMin, B.TopOff);
		HMax = FMath::Max(HMax, B.TopOff);
		Pinned += B.bPinned;
	}
	for (TPair<int32, int32>& P : Adj)
	{
		MaxAdj = FMath::Max(MaxAdj,
			FMath::Abs(Plan.Blocks[P.Key].TopOff - Plan.Blocks[P.Value].TopOff));
	}
	if (Plan.Blocks.Num() > 0)
	{
		if (MaxAdj > 30.0f)
		{
			UE_LOG(LogERWFC, Warning,
				TEXT("[Voxel] Relief: maxAdj %.0f exceeds nav-safe 30"), MaxAdj);
		}
		UE_LOG(LogERWFC, Log,
			TEXT("[Voxel] Relief: min=%.0f max=%.0f maxAdj=%.0f pinned=%d blocks=%d"),
			HMin, HMax, MaxAdj, Pinned, Plan.Blocks.Num());
	}
}

void AWFC3DArenaGenerator_Voxel::BuildCollision(
	FVoxPlan& Plan, FRandomStream& Rng, int32 ProbeCell)
{
	if (!CollisionHISM)
	{
		CollisionHISM = NewObject<UHierarchicalInstancedStaticMeshComponent>(
			this, TEXT("VoxCollision"));
		CollisionHISM->SetupAttachment(GetRootComponent());
		CollisionHISM->SetStaticMesh(CubeMesh);
		CollisionHISM->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		CollisionHISM->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		CollisionHISM->SetCanEverAffectNavigation(true);
		CollisionHISM->SetVisibility(false);
		CollisionHISM->RegisterComponent();
	}
	CollisionHISM->ClearInstances();

	auto AddCol = [&](const FVector& Center, const FVector& Size)
	{
		CollisionHISM->AddInstance(FTransform(FRotator::ZeroRotator, Center, Size / 100.0f), false);
	};

	// 平台实心柱: -140 .. L*200 + TopOff
	for (int32 Y = 0; Y < GridH; ++Y)
	{
		for (int32 X = 0; X < GridW; ++X)
		{
			const uint8 L = Plan.L[VoxCell(X, Y)];
			if (L == LVoid)
			{
				continue;
			}
			const float Top = L * LayerH
				+ Plan.Blocks[Plan.BlockOf[VoxCell(X, Y)]].TopOff;
			AddCol(FVector(X * CellSize + 200.0f, Y * CellSize + 200.0f,
				(Top - 140.0f) * 0.5f),
				FVector(400.0f, 400.0f, Top + 140.0f));
		}
	}

	// 楼梯碰撞: 8 级轴对齐台阶盒 (与可见台阶同足迹同顶面)
	for (const FVoxStair& St : Plan.Stairs)
	{
		const float LowTop = Plan.L[VoxCell(St.LowX, St.LowY)] * LayerH;
		const float LX = St.LowX * CellSize + 200.0f;
		const float LY = St.LowY * CellSize + 200.0f;
		const float DxF = VDX[St.Dir];
		const float DyF = VDY[St.Dir];
		for (int32 I = 0; I < 8; ++I)
		{
			const float Along = -200.0f + (I + 0.5f) * 50.0f;
			const float Top = LowTop + (I + 1) * 25.0f;
			const FVector C(LX + DxF * Along, LY + DyF * Along, (Top - 140.0f) * 0.5f);
			const FVector Size = (St.Dir == 1 || St.Dir == 3)
				? FVector(50.0f, 400.0f, Top + 140.0f)
				: FVector(400.0f, 50.0f, Top + 140.0f);
			AddCol(C, Size);
		}
	}

	// 几何掩体: 只放在开阔位 (>=3 个同层非 Void 邻居, 且互不相邻), 不堵窄道
	Plan.CoverCells.Reset();
	TArray<int32> CoverCand;
	for (int32 Y = 0; Y < GridH; ++Y)
	{
		for (int32 X = 0; X < GridW; ++X)
		{
			const int32 Idx = VoxCell(X, Y);
			const uint8 L = Plan.L[Idx];
			if (L == LVoid || Plan.RoleCells.Contains(Idx) || Idx == ProbeCell)
			{
				continue;
			}
			int32 SameNeighbors = 0;
			for (int32 S = 0; S < 4; ++S)
			{
				const int32 NX = X + VDX[S];
				const int32 NY = Y + VDY[S];
				if (NX >= 0 && NY >= 0 && NX < GridW && NY < GridH
					&& Plan.L[VoxCell(NX, NY)] == L)
				{
					++SameNeighbors;
				}
			}
			if (SameNeighbors >= 3)
			{
				CoverCand.Add(Idx);
			}
		}
	}
	const int32 WantCover = FMath::Clamp(CoverCand.Num() / 11, 6, 18);
	for (int32 I = CoverCand.Num() - 1; I > 0; --I)
	{
		CoverCand.Swap(I, Rng.RandRange(0, I));
	}
	for (int32 I = 0; I < CoverCand.Num() && Plan.CoverCells.Num() < WantCover; ++I)
	{
		const int32 Idx = CoverCand[I];
		const int32 X = Idx % GridW;
		const int32 Y = Idx / GridW;

		bool bTooClose = false;
		for (int32 S = 0; S < 4; ++S)
		{
			const int32 NX = X + VDX[S];
			const int32 NY = Y + VDY[S];
			if (NX >= 0 && NY >= 0 && NX < GridW && NY < GridH
				&& Plan.CoverCells.Contains(VoxCell(NX, NY)))
			{
				bTooClose = true;
				break;
			}
		}
		if (bTooClose)
		{
			continue;
		}
		Plan.CoverCells.Add(Idx);

		const float Top = Plan.L[Idx] * LayerH + Plan.Blocks[Plan.BlockOf[Idx]].TopOff;
		const bool bXLong = Rng.FRand() < 0.5f;
		const bool bHalfCover = Rng.FRand() < 0.60f;
		const float Half = (Rng.FRand() < 0.5f) ? -100.0f : 100.0f;

		if (bHalfCover)
		{
			// 半掩体矮墙: 340x70x108 + 顶部白大理石压顶帽 (阻挡低/中射线 -> Half Cover)
			const float BodyH = 108.0f;
			const FVector C(
				X * CellSize + 200.0f + (bXLong ? 0.0f : Half),
				Y * CellSize + 200.0f + (bXLong ? Half : 0.0f),
				Top + BodyH * 0.5f);
			const FVector Size = bXLong ? FVector(340.0f, 70.0f, BodyH)
				: FVector(70.0f, 340.0f, BodyH);
			AddCol(C, Size);
			AddBox(EVoxMat::Concrete, C, Size);
			const FVector CapSize = bXLong ? FVector(352.0f, 82.0f, 14.0f)
				: FVector(82.0f, 352.0f, 14.0f);
			AddBox(EVoxMat::Marble, FVector(C.X, C.Y, Top + BodyH + 7.0f), CapSize);
		}
		else
		{
			// 全掩体粗野方碑 / 屏墙: 阻挡全高视线 -> Full Cover
			const bool bSquarePillar = Rng.FRand() < 0.35f;
			const float H = bSquarePillar ? 225.0f : 205.0f;
			const FVector C(
				X * CellSize + 200.0f + (bSquarePillar ? 0.0f : (bXLong ? 0.0f : Half * 0.7f)),
				Y * CellSize + 200.0f + (bSquarePillar ? 0.0f : (bXLong ? Half * 0.7f : 0.0f)),
				Top + H * 0.5f);
			const FVector Size = bSquarePillar ? FVector(125.0f, 125.0f, H)
				: (bXLong ? FVector(220.0f, 75.0f, H) : FVector(75.0f, 220.0f, H));
			AddCol(C, Size);
			AddBox(EVoxMat::Concrete, C, Size);
			if (Rng.FRand() < 0.40f)
			{
				const FVector SlitSize = bSquarePillar ? FVector(16.0f, 130.0f, 160.0f)
					: (bXLong ? FVector(14.0f, 82.0f, 150.0f) : FVector(82.0f, 14.0f, 150.0f));
				AddBox(EVoxMat::Glow, C, SlitSize);
			}
		}
	}
}

void AWFC3DArenaGenerator_Voxel::BuildVisual(const FVoxPlan& Plan, FRandomStream& Rng)
{
	// ---- 1) 共享条板: 主柱体混凝土封严接缝 + 顶层 16cm 倒角盖板 (Concrete/Marble) ----
	for (const FVoxBlock& Bl : Plan.Blocks)
	{
		const float Top = Bl.Lev * LayerH + Bl.TopOff;
		const float CapH = 16.0f;
		const float ShaftTop = FMath::Max(Bl.Bottom + 20.0f, Top - CapH);
		const FVector ShaftCenter((Bl.X + Bl.W * 0.5f) * CellSize,
			(Bl.Y + Bl.H * 0.5f) * CellSize,
			(Bl.Bottom + ShaftTop) * 0.5f);
		AddBox(EVoxMat::Concrete, ShaftCenter,
			FVector(Bl.W * CellSize - 2.0f, Bl.H * CellSize - 2.0f, ShaftTop - Bl.Bottom));

		const FVector CapCenter((Bl.X + Bl.W * 0.5f) * CellSize,
			(Bl.Y + Bl.H * 0.5f) * CellSize,
			Top - CapH * 0.5f);
		AddBox(Bl.Mat, CapCenter,
			FVector(Bl.W * CellSize - 10.0f, Bl.H * CellSize - 10.0f, CapH));
	}

	// ---- 2) 崖面建筑檐口、竖向肋柱与克制内凹光缝 ----
	for (int32 Y = 0; Y < GridH; ++Y)
	{
		for (int32 X = 0; X < GridW; ++X)
		{
			const uint8 L = Plan.L[VoxCell(X, Y)];
			if (L == LVoid)
			{
				continue;
			}
			const float Top = L * LayerH
				+ Plan.Blocks[Plan.BlockOf[VoxCell(X, Y)]].TopOff;
			for (int32 S = 0; S < 4; ++S)
			{
				const int32 NX = X + VDX[S];
				const int32 NY = Y + VDY[S];
				float LoTop = -140.0f;
				bool bFace = false;
				bool bOuterVoid = false;
				if (NX < 0 || NY < 0 || NX >= GridW || NY >= GridH)
				{
					bFace = true;
					bOuterVoid = true;
				}
				else
				{
					const uint8 NL = Plan.L[VoxCell(NX, NY)];
					if (NL == LVoid)
					{
						bFace = true;
						bOuterVoid = true;
					}
					else if (NL < L)
					{
						bFace = true;
						LoTop = NL * LayerH
							+ Plan.Blocks[Plan.BlockOf[VoxCell(NX, NY)]].TopOff;
					}
				}
				if (!bFace || Top <= LoTop + 30.0f)
				{
					continue;
				}

				const float EdgeX = X * CellSize + 200.0f + VDX[S] * 204.0f;
				const float EdgeY = Y * CellSize + 200.0f + VDY[S] * 204.0f;

				// 水平悬挑檐口条 (外崖与高层陡崖)
				if (bOuterVoid || L >= 2)
				{
					const FVector CorniceSize = (S == 1 || S == 3)
						? FVector(34.0f, 392.0f, 24.0f)
						: FVector(392.0f, 34.0f, 24.0f);
					AddBox(EVoxMat::Concrete, FVector(EdgeX, EdgeY, Top - 20.0f), CorniceSize);
				}

				// 交替竖向结构肋柱
				if (((X + Y) & 1) == 0 && (Top - LoTop) >= 120.0f)
				{
					const float RibH = FMath::Min(Top - LoTop, 420.0f);
					const FVector RibSize = (S == 1 || S == 3)
						? FVector(56.0f, 64.0f, RibH)
						: FVector(64.0f, 56.0f, RibH);
					AddBox(EVoxMat::Concrete,
						FVector(EdgeX + VDX[S] * 12.0f, EdgeY + VDY[S] * 12.0f,
							Top - RibH * 0.5f),
						RibSize);
				}

				// 克制内凹光缝: 仅在部分 L2/L3 内部落差崖面檐下 (~14%)
				if (!bOuterVoid && L >= 2 && (VoxHash(X, Y, S, 911) % 7) == 0)
				{
					const FVector GlowSize = (S == 1 || S == 3)
						? FVector(12.0f, 280.0f, 12.0f)
						: FVector(280.0f, 12.0f, 12.0f);
					AddBox(EVoxMat::Glow, FVector(EdgeX, EdgeY, Top - 42.0f), GlowSize);
				}
			}
		}
	}

	// ---- 3) 阶梯倒金字塔沉箱底座 (正交居中收束, 无随机偏移噪点) ----
	for (int32 Y = 0; Y < GridH; ++Y)
	{
		for (int32 X = 0; X < GridW; ++X)
		{
			const uint8 L = Plan.L[VoxCell(X, Y)];
			if (L == LVoid)
			{
				continue;
			}
			bool bEdge = (X <= 1 || Y <= 1 || X >= GridW - 2 || Y >= GridH - 2);
			if (!bEdge)
			{
				for (int32 S = 0; S < 4 && !bEdge; ++S)
				{
					const int32 NX = X + VDX[S];
					const int32 NY = Y + VDY[S];
					if (NX < 0 || NY < 0 || NX >= GridW || NY >= GridH
						|| Plan.L[VoxCell(NX, NY)] == LVoid)
					{
						bEdge = true;
					}
				}
			}
			if (!bEdge && (((X + Y) & 1) != 0 || L < 2))
			{
				continue;
			}

			const float R = FMath::Sqrt(FMath::Square(X - 9.0f) + FMath::Square(Y - 9.0f)) / 9.0f;
			const float DepthScale = 0.55f + 0.45f * FMath::Clamp(1.0f - R, 0.0f, 1.0f)
				+ (L >= 2 ? 0.35f : 0.0f);
			float Z = Plan.Blocks[Plan.BlockOf[VoxCell(X, Y)]].Bottom;
			const float OX = X * CellSize + 200.0f;
			const float OY = Y * CellSize + 200.0f;

			static const float CaissonW[3] = { 340.0f, 220.0f, 110.0f };
			static const float CaissonH[3] = { 220.0f, 280.0f, 360.0f };
			const int32 Tiers = bEdge ? 2 : 3;
			for (int32 T = 0; T < Tiers; ++T)
			{
				const float H = CaissonH[T] * DepthScale;
				AddBox(EVoxMat::Concrete, FVector(OX, OY, Z - H * 0.5f),
					FVector(CaissonW[T], CaissonW[T], H));
				Z -= H;
			}
			// 稀疏垂向深渊悬柱 (高台核心处)
			if (!bEdge && L >= Plan.MaxPresentLev && (VoxHash(X, Y, 7, 13) % 5) == 0)
			{
				const float PierH = 900.0f + (VoxHash(X, Y, 17, 29) % 7) * 120.0f;
				AddBox(EVoxMat::Concrete, FVector(OX, OY, Z - PierH * 0.5f),
					FVector(96.0f, 96.0f, PierH));
			}
		}
	}

	// ---- 4) 楼梯视觉: 8 级混凝土台阶 + 侧缘大理石护边 + 顶步微弱光带 ----
	for (int32 StIdx = 0; StIdx < Plan.Stairs.Num(); ++StIdx)
	{
		const FVoxStair& St = Plan.Stairs[StIdx];
		const float LowTop = Plan.L[VoxCell(St.LowX, St.LowY)] * LayerH;
		const float LX = St.LowX * CellSize + 200.0f;
		const float LY = St.LowY * CellSize + 200.0f;
		const bool bXDir = (St.Dir == 1 || St.Dir == 3);
		for (int32 I = 0; I < 8; ++I)
		{
			const float Along = -200.0f + (I + 0.5f) * 50.0f;
			const float TopZ = LowTop + (I + 1) * 25.0f;
			const FVector C(
				LX + VDX[St.Dir] * Along, LY + VDY[St.Dir] * Along,
				(LowTop - 140.0f + TopZ) * 0.5f);
			const FVector Size = bXDir
				? FVector(50.0f, 400.0f, TopZ - LowTop + 140.0f)
				: FVector(400.0f, 50.0f, TopZ - LowTop + 140.0f);
			AddBox(EVoxMat::Concrete, C, Size);
		}
		// 两侧大理石斜梁护边 (视觉装饰, 不参与碰撞/导航)
		const int32 Perp = (St.Dir + 1) % 4;
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			const float CurbX = LX + VDX[Perp] * (Side * 188.0f);
			const float CurbY = LY + VDY[Perp] * (Side * 188.0f);
			const FVector CurbSize = bXDir ? FVector(396.0f, 22.0f, 224.0f)
				: FVector(22.0f, 396.0f, 224.0f);
			AddBox(EVoxMat::Marble, FVector(CurbX, CurbY, LowTop + 112.0f), CurbSize);
		}
		// 一半楼梯顶端加一条微弱水平光带提升路径可读性
		if ((StIdx & 1) == 0)
		{
			const float AlongTop = 186.0f;
			const FVector GlowPos(
				LX + VDX[St.Dir] * AlongTop, LY + VDY[St.Dir] * AlongTop,
				LowTop + 194.0f);
			const FVector GlowSize = bXDir ? FVector(12.0f, 340.0f, 10.0f)
				: FVector(340.0f, 12.0f, 10.0f);
			AddBox(EVoxMat::Glow, GlowPos, GlowSize);
		}
	}

	// ---- 5) 纪念性高空跨门横梁 (仅视觉, 净高 >=380cm, 不影响地面导航) ----
	int32 LintelsPlaced = 0;
	for (int32 StIdx = 0; StIdx < Plan.Stairs.Num() && LintelsPlaced < 3; ++StIdx)
	{
		const FVoxStair& St = Plan.Stairs[StIdx];
		if ((StIdx % 2) != 0 && LintelsPlaced > 0)
		{
			continue;
		}
		const float HighTop = (Plan.L[VoxCell(St.LowX, St.LowY)] + 1) * LayerH;
		const float LX = St.LowX * CellSize + 200.0f;
		const float LY = St.LowY * CellSize + 200.0f;
		const bool bXDir = (St.Dir == 1 || St.Dir == 3);
		const int32 Perp = (St.Dir + 1) % 4;

		const float Span = 460.0f;
		const float BeamZ = HighTop + 380.0f;
		const float PillarBot = HighTop - 200.0f;
		const float PillarH = BeamZ - PillarBot;

		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			const FVector PierPos(
				LX + VDX[Perp] * (Side * 224.0f),
				LY + VDY[Perp] * (Side * 224.0f),
				PillarBot + PillarH * 0.5f);
			AddBox(EVoxMat::Concrete, PierPos, FVector(56.0f, 56.0f, PillarH));
		}
		const FVector BeamSize = bXDir ? FVector(92.0f, Span, 104.0f)
			: FVector(Span, 92.0f, 104.0f);
		AddBox(EVoxMat::Concrete, FVector(LX, LY, BeamZ + 52.0f), BeamSize);
		const FVector SoffitSize = bXDir ? FVector(98.0f, Span - 20.0f, 14.0f)
			: FVector(Span - 20.0f, 98.0f, 14.0f);
		AddBox(EVoxMat::Marble, FVector(LX, LY, BeamZ - 7.0f), SoffitSize);
		++LintelsPlaced;
	}
}

void AWFC3DArenaGenerator_Voxel::BuildShell(
	const FVoxPlan& Plan, FRandomStream& Rng,
	TArray<FTransform>& OutConcrete, TArray<FTransform>& OutMarble,
	TArray<FTransform>& OutGlow, TArray<FTransform>& OutGlass)
{
	const FVector Center(3800.0f, 3800.0f, 0.0f);
	const float R = Plan.ShellR;
	const FRotator ShellRot(0.0f, Plan.Params.ShellYawDeg, 0.0f);

	auto PushBox = [&](EVoxMat M, const FVector& C, const FVector& Size, const FRotator& Rot)
	{
		const FTransform T(Rot, C, Size / 100.0f);
		switch (M)
		{
		case EVoxMat::Concrete: OutConcrete.Add(T); break;
		case EVoxMat::Marble:   OutMarble.Add(T); break;
		case EVoxMat::Glow:     OutGlow.Add(T); break;
		case EVoxMat::Glass:    OutGlass.Add(T); break;
		default: break;
		}
	};

	// 可玩包围盒外推保护: 保持 XY 0..7600 留 >=1400cm 边距
	auto PushOutside = [&Center](FVector& P)
	{
		if (P.Z <= -700.0f)
		{
			return;
		}
		const float DX_ = P.X - Center.X;
		const float DY_ = P.Y - Center.Y;
		const float M = FMath::Max(FMath::Abs(DX_), FMath::Abs(DY_));
		if (M <= 1.0f)
		{
			return;
		}
		if (FMath::Abs(DX_) < 5200.0f && FMath::Abs(DY_) < 5200.0f)
		{
			const float T = 6200.0f / M;
			P.X = Center.X + DX_ * T;
			P.Y = Center.Y + DY_ * T;
		}
	};

	const int32 ShellStart = OutConcrete.Num() + OutMarble.Num() + OutGlass.Num();

	// 1) 漂浮建筑阶梯卫星台地 (统一正交/45°对齐, 无杂乱小碎石)
	const int32 TerraceCount = Rng.RandRange(12, 18);
	for (int32 I = 0; I < TerraceCount; ++I)
	{
		// 围绕外环取离散正交或八分角方向, 增强构图纪律感
		const int32 Sector = I % 8;
		const float Ang = (Sector * 45.0f + Rng.FRandRange(-12.0f, 12.0f)) * (PI / 180.0f);
		const float Dist = R * Rng.FRandRange(0.95f, 1.32f);
		FVector P(
			Center.X + FMath::Cos(Ang) * Dist,
			Center.Y + FMath::Sin(Ang) * Dist,
			Rng.FRandRange(-950.0f, 350.0f));
		PushOutside(P);

		const bool bSwap = (I & 1) != 0;
		const float L0 = Rng.FRandRange(600.0f, 1450.0f);
		const float W0 = Rng.FRandRange(380.0f, 820.0f);
		const float H0 = Rng.FRandRange(180.0f, 420.0f);
		const FVector S0 = bSwap ? FVector(W0, L0, H0) : FVector(L0, W0, H0);
		PushBox(EVoxMat::Concrete, P, S0, ShellRot);

		// 上层缩进平台 (偶带大理石面)
		const FVector S1(S0.X * 0.62f, S0.Y * 0.62f, Rng.FRandRange(90.0f, 180.0f));
		const EVoxMat TopMat = ((I % 4) == 0) ? EVoxMat::Marble : EVoxMat::Concrete;
		PushBox(TopMat, P + FVector(0.0f, 0.0f, (S0.Z + S1.Z) * 0.5f), S1, ShellRot);

		// 下层倒阶沉箱
		const FVector S2(S0.X * 0.50f, S0.Y * 0.50f, Rng.FRandRange(220.0f, 480.0f));
		PushBox(EVoxMat::Concrete, P - FVector(0.0f, 0.0f, (S0.Z + S2.Z) * 0.5f), S2, ShellRot);

		// 极简棱镜玻璃片翼 (仅部分卫星平台伴生)
		if ((I % 3) == 0)
		{
			const float FinH = Rng.FRandRange(520.0f, 920.0f);
			const FVector FinOffset = ShellRot.RotateVector(FVector(S0.X * 0.58f, 0.0f, FinH * 0.25f));
			PushBox(EVoxMat::Glass, P + FinOffset, FVector(36.0f, S0.Y * 0.72f, FinH), ShellRot);
		}
	}

	// 2) 远景粗野巨柱与悬浮中空门框 (Control / Blackshard 式标志剪影)
	const int32 Pillars = Rng.RandRange(6, 10);
	for (int32 I = 0; I < Pillars; ++I)
	{
		const float Ang = Rng.FRandRange(0.0f, 2.0f * PI);
		const float Dist = R * Rng.FRandRange(1.18f, 1.55f);
		FVector P(
			Center.X + FMath::Cos(Ang) * Dist,
			Center.Y + FMath::Sin(Ang) * Dist,
			Rng.FRandRange(-2200.0f, -600.0f));
		PushOutside(P);
		const float W = Rng.FRandRange(340.0f, 660.0f);
		const float H = Rng.FRandRange(2800.0f, 5200.0f);
		PushBox(EVoxMat::Concrete, FVector(P.X, P.Y, P.Z + H * 0.5f), FVector(W, W, H), ShellRot);
	}

	const int32 FrameCount = Rng.RandRange(2, 3);
	for (int32 I = 0; I < FrameCount; ++I)
	{
		const float Ang = (I * 120.0f + Rng.FRandRange(15.0f, 65.0f)) * (PI / 180.0f);
		const float Dist = R * Rng.FRandRange(1.22f, 1.48f);
		FVector P(
			Center.X + FMath::Cos(Ang) * Dist,
			Center.Y + FMath::Sin(Ang) * Dist,
			Rng.FRandRange(-200.0f, 600.0f));
		PushOutside(P);
		const float FW = Rng.FRandRange(1400.0f, 2200.0f);
		const float FH = Rng.FRandRange(1600.0f, 2400.0f);
		const float Thick = Rng.FRandRange(140.0f, 210.0f);
		const FRotator FrameRot(0.0f, Plan.Params.ShellYawDeg + (I % 2) * 90.0f, 0.0f);
		const FVector RightV = FrameRot.RotateVector(FVector(0.0f, 1.0f, 0.0f));

		// 左右柱 + 顶底梁构成干净的悬浮几何框
		PushBox(EVoxMat::Concrete, P - RightV * (FW * 0.5f), FVector(Thick, Thick, FH), FrameRot);
		PushBox(EVoxMat::Concrete, P + RightV * (FW * 0.5f), FVector(Thick, Thick, FH), FrameRot);
		PushBox(EVoxMat::Concrete, P + FVector(0.0f, 0.0f, FH * 0.5f), FVector(Thick, FW + Thick, Thick), FrameRot);
		PushBox(EVoxMat::Concrete, P - FVector(0.0f, 0.0f, FH * 0.5f), FVector(Thick, FW + Thick, Thick), FrameRot);
	}

	UE_LOG(LogERWFC, Log, TEXT("[Voxel] Shell instances: %d"),
		OutConcrete.Num() + OutMarble.Num() + OutGlass.Num() - ShellStart);
}

bool AWFC3DArenaGenerator_Voxel::Generate(const FWFCGenerationRequest& Request)
{
	LastResult = FWFCGenerationResult();
	ClearGenerated();
	DynMats.Reset();

	if (Request.Scale.X != GridW || Request.Scale.Y != GridH)
	{
		UE_LOG(LogERWFC, Warning,
			TEXT("[Voxel] Expects Scale 19x19, got %dx%dx%d; using 19x19."),
			Request.Scale.X, Request.Scale.Y, Request.Scale.Z);
	}

	const int32 Seed = (Request.Seed != 0) ? Request.Seed : FMath::Rand();
	const double StartTime = FPlatformTime::Seconds();

	// ---- 资产 ----
	CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!CubeMesh)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Voxel] No engine cube mesh."));
		return false;
	}
	MatConcrete = LoadMat(TEXT("/Game/Materials/Architecture/MI_Concrete_1.MI_Concrete_1"));
	MatMarble = LoadMat(TEXT("/Game/Materials/Architecture/MI_Marble_1.MI_Marble_1"));
	MatGlowBase = LoadMat(TEXT("/Game/Voxel/Materials/M_Voxel_Glow.M_Voxel_Glow"));
	MatGlassBase = LoadMat(TEXT("/Game/Voxel/Materials/M_Voxel_Glass.M_Voxel_Glass"));

	FRandomStream Rng(Seed);

	// 彩虹渐变: 7 色取两种不同色
	static const FLinearColor Rainbow[7] =
	{
		FLinearColor(1.0f, 0.1f, 0.1f), FLinearColor(1.0f, 0.45f, 0.05f),
		FLinearColor(1.0f, 0.9f, 0.1f), FLinearColor(0.1f, 1.0f, 0.3f),
		FLinearColor(0.1f, 0.9f, 1.0f), FLinearColor(0.15f, 0.3f, 1.0f),
		FLinearColor(0.6f, 0.15f, 1.0f)
	};
	const int32 CI0 = Rng.RandRange(0, 6);
	int32 CI1 = Rng.RandRange(0, 5);
	if (CI1 >= CI0) { ++CI1; }
	for (UMaterialInterface* Base : { MatGlowBase, MatGlassBase })
	{
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base, this);
		MID->SetVectorParameterValue(TEXT("ColorA"), Rainbow[CI0]);
		MID->SetVectorParameterValue(TEXT("ColorB"), Rainbow[CI1]);
		DynMats.Add(MID);
	}

	// ---- 高度场 + 楼梯 (带重试) ----
	FVoxPlan Plan;
	Plan.ShellR = Rng.FRandRange(7000.0f, 9000.0f);
	int32 Tries = 0;
	bool bOk = false;
	for (; Tries < 30; ++Tries)
	{
		Plan.Stairs.Reset();
		if (BuildPlan(Seed, Rng, Plan))
		{
			bOk = true;
			break;
		}
	}
	if (!bOk)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Voxel] Plan failed after %d tries (seed=%d)."), Tries, Seed);
		return false;
	}
	++Tries;

	// ---- 探针 ----
	int32 MaxHighL = -1;
	for (const FVoxStair& St : Plan.Stairs)
	{
		const int32 HX = St.LowX + VDX[St.Dir];
		const int32 HY = St.LowY + VDY[St.Dir];
		const int32 HighL = Plan.L[VoxCell(HX, HY)];
		const FVector Landing(HX * CellSize + 200.0f, HY * CellSize + 200.0f,
			HighL * LayerH + 20.0f);
		LastResult.LandingProbes.Add(Landing);
		if (HighL > MaxHighL)
		{
			MaxHighL = HighL;
			LastResult.UpperNavProbe = Landing;
		}
	}
	if (Plan.Stairs.Num() > 0)
	{
		const FVoxStair& St = Plan.Stairs[0];
		const float LowTop = Plan.L[VoxCell(St.LowX, St.LowY)] * LayerH;
		LastResult.StairMidProbe = FVector(
			(St.LowX + 0.5f + VDX[St.Dir] * 0.5f) * CellSize,
			(St.LowY + 0.5f + VDY[St.Dir] * 0.5f) * CellSize,
			LowTop + 100.0f);
	}
	// 地面探针: 取场内最低非 Void 层 MinLev 的非角色格, 4 邻同层优先, 离楼梯最远
	uint8 MinLev = LVoid;
	for (int32 I = 0; I < GridW * GridH; ++I)
	{
		if (Plan.L[I] != LVoid && Plan.L[I] < MinLev)
		{
			MinLev = Plan.L[I];
		}
	}
	int32 ProbeCell = INDEX_NONE;
	auto PickProbe = [&](bool bRequireFlatNeighbors) -> int32
	{
		int32 BestI = INDEX_NONE;
		float BestD = -1.0f;
		for (int32 Y = 0; Y < GridH; ++Y)
		{
			for (int32 X = 0; X < GridW; ++X)
			{
				const int32 I = VoxCell(X, Y);
				if (Plan.L[I] != MinLev || Plan.RoleCells.Contains(I))
				{
					continue;
				}
				if (bRequireFlatNeighbors)
				{
					bool bFlatOk = true;
					for (int32 S = 0; S < 4 && bFlatOk; ++S)
					{
						const int32 NX = X + VDX[S];
						const int32 NY = Y + VDY[S];
						const int32 NI = (NX >= 0 && NY >= 0 && NX < GridW && NY < GridH)
							? VoxCell(NX, NY) : INDEX_NONE;
						if (NI == INDEX_NONE || Plan.L[NI] != MinLev
							|| Plan.RoleCells.Contains(NI))
						{
							bFlatOk = false;
						}
					}
					if (!bFlatOk)
					{
						continue;
					}
				}
				float MinD = FLT_MAX;
				for (const FVoxStair& St : Plan.Stairs)
				{
					const float D = FMath::Square(X - St.LowX) + FMath::Square(Y - St.LowY);
					MinD = FMath::Min(MinD, D);
				}
				if (MinD > BestD)
				{
					BestD = MinD;
					BestI = I;
				}
			}
		}
		return BestI;
	};
	if (MinLev != LVoid)
	{
		ProbeCell = PickProbe(true);
		if (ProbeCell == INDEX_NONE)
		{
			ProbeCell = PickProbe(false);
		}
		if (ProbeCell != INDEX_NONE)
		{
			LastResult.GroundNavProbe = FVector(
				(ProbeCell % GridW) * CellSize + 200.0f,
				(ProbeCell / GridW) * CellSize + 200.0f,
				MinLev * LayerH + 20.0f);
		}
	}

	// ---- 碰撞 + 可见实例 (共享块切分先行) ----
	PartitionBlocks(Plan, Seed, ProbeCell);
	BuildCollision(Plan, Rng, ProbeCell);
	if (ER::Debug::IsArchDump())
	{
		DumpPlanAscii(Plan, Seed);
	}
	BuildVisual(Plan, Rng);
	SpawnLighting(Rng);

	TArray<FTransform> ShConcrete, ShMarble, ShGlow, ShGlass;
	BuildShell(Plan, Rng, ShConcrete, ShMarble, ShGlow, ShGlass);
	if (UInstancedStaticMeshComponent* C = GetMatComponent(EVoxMat::Concrete))
	{
		C->AddInstances(ShConcrete, false);
	}
	if (UInstancedStaticMeshComponent* C = GetMatComponent(EVoxMat::Marble))
	{
		C->AddInstances(ShMarble, false);
	}
	if (UInstancedStaticMeshComponent* C = GetMatComponent(EVoxMat::Glow))
	{
		C->AddInstances(ShGlow, false);
	}
	if (UInstancedStaticMeshComponent* C = GetMatComponent(EVoxMat::Glass))
	{
		C->AddInstances(ShGlass, false);
	}

	const double DurationMs = (FPlatformTime::Seconds() - StartTime) * 1000.0;
	int32 Counts[4] = { 0, 0, 0, 0 };
	for (int32 I = 0; I < MatComponents.Num(); ++I)
	{
		if (MatComponents[I])
		{
			Counts[I] = MatComponents[I]->GetInstanceCount();
		}
	}

	LastResult.bSuccess = true;
	LastResult.UsedSeed = Seed;
	LastResult.UsedScale = FIntVector(GridW, GridH, 2);
	LastResult.CellWorldSize = GetCellWorldSize();
	LastResult.ModuleCount = 1;
	LastResult.CellCount = GridW * GridH * 2;
	LastResult.DurationMs = DurationMs;

	UE_LOG(LogERWFC, Log,
		TEXT("[Voxel] Generated seed=%d motif=%s metric=%d rot=%d slab=%d tries=%d stairs=%d shellR=%.0f "
			"instances: concrete=%d marble=%d glow=%d glass=%d in %.2f ms."),
		Seed, MotifName(Plan.Motif), Plan.Params.Metric, Plan.Params.Rot90, Plan.Params.SlabStyle,
		Tries, Plan.Stairs.Num(), Plan.ShellR,
		Counts[0], Counts[1], Counts[2], Counts[3], DurationMs);
	return true;
}

// ---------------------------------------------------------------------------
// 氛围: 单一主光 + 微弱冷补光 + 下方雾池 (参考"漂浮沙盘"目标)
// ---------------------------------------------------------------------------

void AWFC3DArenaGenerator_Voxel::SpawnLighting(FRandomStream& Rng)
{
	// 与 Nature 共用一份氛围实现 (三点光+虚空雾, -Atmo 开启)
	ER::Atmosphere::SpawnVoidAtmosphere(this, Rng, AtmoActors);
}
