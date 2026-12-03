// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legion/FX/LegionBoltFX.h"

#include "Core/ERLog.h"
#include "Experimental/LegionBattle/LegionGameMode.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"

namespace LegionBoltFXConst
{
	/** 实例池槽数: 同时在飞子弹+收尾+曳光+闪光的上限, 超出截断 (视觉降级不影响模拟) */
	constexpr int32 PoolSlots = 512;
	/** 每帧最多生成的事件闪光数 */
	constexpr int32 MaxFlashesPerFrame = 64;
	/** 闪光同时存活上限 */
	constexpr int32 MaxLiveFlashes = 96;
}

void ULegionBoltFX::Initialize(ALegionGameMode* Owner)
{
	if (!Owner) { return; }
	UWorld* World = Owner->GetWorld();
	if (!World) { return; }

	UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	BoltMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/VFX/Legion/M_Legion_Bolt.M_Legion_Bolt"));
	if (!PlaneMesh)
	{
		UE_LOG(LogERLegion, Error, TEXT("[LegionBoltFX] /Engine/BasicShapes/Plane 加载失败"));
		return;
	}
	if (!BoltMaterial)
	{
		UE_LOG(LogERLegion, Warning, TEXT("[LegionBoltFX] /Game/VFX/Legion/M_Legion_Bolt 未找到, 光弹不渲染 (先跑 Scripts/legion_make_bolt_material.py)"));
	}

	InstComp = NewObject<UInstancedStaticMeshComponent>(Owner, TEXT("LegionBoltISM"));
	InstComp->SetStaticMesh(PlaneMesh);
	if (BoltMaterial) { InstComp->SetMaterial(0, BoltMaterial); }
	InstComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	InstComp->SetCastShadow(false);
	InstComp->bCastDynamicShadow = false;
	InstComp->bAffectDistanceFieldLighting = false;
	InstComp->bAffectDynamicIndirectLighting = false;
	InstComp->bReceivesDecals = false;
	InstComp->SetCanEverAffectNavigation(false);
	InstComp->SetGenerateOverlapEvents(false);
	InstComp->NumCustomDataFloats = 4;
	InstComp->Mobility = EComponentMobility::Movable;
	InstComp->SetUsingAbsoluteLocation(true);
	InstComp->SetUsingAbsoluteRotation(true);
	InstComp->RegisterComponentWithWorld(World);
	// 实例横跨整个战区: 组件包围盒放大到永不剔除 (逐实例剔除对零缩放隐藏槽无意义)
	InstComp->SetBoundsScale(4096.0f);

	// 预分配池: 全部零缩放隐藏
	TArray<FTransform> Init;
	Init.Init(FTransform(FRotator::ZeroRotator, FVector::ZeroVector, FVector(0.001f)), LegionBoltFXConst::PoolSlots);
	InstComp->AddInstances(Init, false, false, false);
	for (int32 i = 0; i < LegionBoltFXConst::PoolSlots; ++i)
	{
		InstComp->SetCustomDataValue(i, 0, 0.0f, false);
		InstComp->SetCustomDataValue(i, 1, 0.0f, false);
		InstComp->SetCustomDataValue(i, 2, 0.0f, false);
		InstComp->SetCustomDataValue(i, 3, 0.0f, false);
	}
	PoolSize = LegionBoltFXConst::PoolSlots;
	InstComp->MarkRenderStateDirty();
}

FTransform ULegionBoltFX::MakeBoltTransform(const FVector& HeadPos, const FVector& DirN, float LenCm,
	float WidthCm, const FVector& CamPos) const
{
	const FVector Center = HeadPos - DirN * (LenCm * 0.5f);

	// 面片法线 Z 取"指向相机方向在垂直于飞行轴平面上的投影", roll 免费且保证正对视线
	FVector ToCam = CamPos - Center;
	FVector Zf = ToCam - DirN * FVector::DotProduct(ToCam, DirN);
	if (Zf.SizeSquared() < 1.0f)
	{
		// 飞行方向与视线几乎共线: 任取垂直轴 (径向对称的辉光在此时本来就缩成一个点)
		Zf = FVector::CrossProduct(DirN, FVector::UpVector);
		if (Zf.SizeSquared() < 0.01f) { Zf = FVector::CrossProduct(DirN, FVector::RightVector); }
	}
	Zf.Normalize();

	const FQuat Rot(FRotationMatrix::MakeFromXZ(DirN, Zf));

	// 窄条在远处会缩到亚像素: 宽度随距离放大保住最小 1.5px, 上限 MaxWidthBoost 倍
	const float Dist = FVector::Dist(Center, CamPos);
	const float PixWorld = 2.0f * Dist / 1080.0f; // fov~90 时每像素世界宽度 (cm)
	const float W = FMath::Max(WidthCm, FMath::Min(1.5f * PixWorld, WidthCm * MaxWidthBoost));

	return FTransform(Rot, Center, FVector(LenCm / 100.0f, W / 100.0f, 1.0f));
}

void ULegionBoltFX::WriteInstance(int32 Slot, const FTransform& T, float Faction, float Alpha, float Type, float Seed)
{
	InstComp->UpdateInstanceTransform(Slot, T, true, false, false);
	InstComp->SetCustomDataValue(Slot, 0, Faction, false);
	InstComp->SetCustomDataValue(Slot, 1, Alpha, false);
	InstComp->SetCustomDataValue(Slot, 2, Type, false);
	InstComp->SetCustomDataValue(Slot, 3, Seed, false);
}

void ULegionBoltFX::ConsumeEvents(ALegionGameMode* GM, const FVector& CamPos)
{
	// 程序化闪光兜底: 尺寸/寿命写死, 事件远处或密集时按距离丢弃/截断
	for (const FLegionBoltEvent& Ev : GM->GetBoltEvents())
	{
		if (Flashes.Num() >= LegionBoltFXConst::MaxLiveFlashes) { break; }
		const float DistSq = FVector::DistSquared(Ev.Pos, CamPos);
		int32 Priority = 0;
		float Size = 0.0f;
		float Life = 0.0f;
		switch (Ev.Type)
		{
		case ELegionBoltEventType::Muzzle:         Priority = 2; Size = 30.0f;  Life = 0.08f; break;
		case ELegionBoltEventType::ImpactSoldier:  Priority = 0; Size = 40.0f;  Life = 0.10f; break;
		case ELegionBoltEventType::ImpactTerrain:  Priority = 1; Size = 50.0f;  Life = 0.12f; break;
		}
		// 距离截断 (cm^2): 命中 150m / 枪口 100m
		const float MaxDist = (Priority == 2) ? 10000.0f : 15000.0f;
		if (DistSq > MaxDist * MaxDist) { continue; }

		FFlash F;
		F.Pos = Ev.Pos + Ev.NormalOrDir * 4.0f; // 沿法线/方向抬出表面, 防 z-fighting
		F.Life = Life;
		F.BaseSize = Size;
		F.Team = Ev.Team;
		F.Seed = (float)((++FrameSeedCounter) % 1000) / 1000.0f; // 确定性递增种子, 不碰随机数
		Flashes.Add(F);
	}
}

void ULegionBoltFX::UpdateVisuals(float DeltaSeconds)
{
	if (!InstComp || PoolSize == 0) { return; }
	ALegionGameMode* GM = Cast<ALegionGameMode>(InstComp->GetOwner());
	if (!GM) { return; }

	UWorld* World = GM->GetWorld();
	FVector CamPos = FVector::ZeroVector;
	if (World)
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			if (APlayerCameraManager* Cam = PC->PlayerCameraManager)
			{
				CamPos = Cam->GetCameraLocation();
			}
		}
	}

	ConsumeEvents(GM, CamPos);

	int32 Slot = 0;

	// 1. 在飞子弹
	for (const FLegionBullet& B : GM->GetBullets())
	{
		if (Slot >= PoolSize) { break; }
		FVector DirN = B.Vel;
		const float Speed = DirN.Size();
		if (Speed < 1.0f) { continue; }
		DirN /= Speed;
		const float Len = FMath::Min(BoltLengthCm, B.Traveled);
		if (Len < 1.0f) { continue; }
		const float Alpha = FMath::Clamp(B.Life / 0.2f, 0.0f, 1.0f);
		WriteInstance(Slot++, MakeBoltTransform(B.Pos, DirN, Len, BoltWidthCm, CamPos),
			(B.Team == ELegionTeam::Player) ? 0.0f : 1.0f, Alpha, 0.0f, 0.0f);
	}

	// 2. 命中收尾: 弹头冻结, 尾长按弹速缩短 (显示层可写回, 不回写模拟)
	TArray<FLegionBoltGhost>& Ghosts = GM->GetBoltGhosts();
	for (int32 i = Ghosts.Num() - 1; i >= 0; --i)
	{
		FLegionBoltGhost& G = Ghosts[i];
		G.TailLen -= G.ShrinkSpeed * DeltaSeconds;
		if (G.TailLen <= 0.0f)
		{
			Ghosts.RemoveAtSwap(i);
			continue;
		}
		if (Slot < PoolSize)
		{
			const float Alpha = FMath::Clamp(G.TailLen / BoltLengthCm, 0.0f, 1.0f);
			WriteInstance(Slot++, MakeBoltTransform(G.HeadPos, G.Dir, G.TailLen, BoltWidthCm, CamPos),
				(G.Team == ELegionTeam::Player) ? 0.0f : 1.0f, Alpha, 0.0f, 0.0f);
		}
	}

	// 3. 齐射曳光: 拉伸面片, 按剩余寿命淡出
	for (const FLegionTracerBeam& Beam : GM->GetTracerBeams())
	{
		if (Slot >= PoolSize) { break; }
		const FVector Span = Beam.End - Beam.Start;
		const float Len = Span.Size();
		if (Len < 1.0f) { continue; }
		const FVector DirN = Span / Len;
		const float Alpha = FMath::Clamp(Beam.Remaining / FMath::Max(Beam.Duration, 0.01f), 0.0f, 1.0f);
		// 曳光宽度比光弹细一点; 阵营由颜色主分量推断 (红暖=敌, 青蓝=我)
		const float Faction = (Beam.Color.R > Beam.Color.B) ? 1.0f : 0.0f;
		WriteInstance(Slot++, MakeBoltTransform(Beam.End, DirN, Len, BoltWidthCm * 0.45f, CamPos),
			Faction, Alpha * 0.55f, 0.0f, 0.0f);
	}

	// 4. 事件闪光: 球面朝向相机, 微膨胀 + 线性淡出
	for (int32 i = Flashes.Num() - 1; i >= 0; --i)
	{
		FFlash& F = Flashes[i];
		F.Age += DeltaSeconds;
		if (F.Age >= F.Life)
		{
			Flashes.RemoveAtSwap(i);
			continue;
		}
		if (Slot >= PoolSize) { continue; }
		const float T = F.Age / F.Life;
		const float Size = F.BaseSize * (1.0f + 0.4f * T);
		const float Alpha = 1.0f - T;
		FVector Zf = CamPos - F.Pos;
		if (!Zf.Normalize()) { continue; }
		FVector Xf = FVector::CrossProduct(FVector::UpVector, Zf);
		if (Xf.SizeSquared() < 0.01f) { Xf = FVector::RightVector; }
		Xf.Normalize();
		const FQuat Rot(FRotationMatrix::MakeFromXZ(Xf, Zf));
		WriteInstance(Slot++, FTransform(Rot, F.Pos, FVector(Size / 100.0f, Size / 100.0f, 1.0f)),
			(F.Team == ELegionTeam::Player) ? 0.0f : 1.0f, Alpha, 1.0f, F.Seed);
	}

	// 5. 余槽零缩放隐藏
	static const FTransform HiddenXf(FRotator::ZeroRotator, FVector::ZeroVector, FVector(0.001f));
	for (int32 i = Slot; i < PoolSize; ++i)
	{
		InstComp->UpdateInstanceTransform(i, HiddenXf, true, false, false);
		InstComp->SetCustomDataValue(i, 1, 0.0f, false);
	}

	// 一次性诊断: 写入路径是否执行 (定位 ISM 不可见用, 验证后可删)
	static bool bLoggedOnce = false;
	if (!bLoggedOnce && Slot > 0)
	{
		bLoggedOnce = true;
		UE_LOG(LogERLegion, Warning, TEXT("[LegionBoltFX] first-frame write: slots=%d bullets=%d ghosts=%d beams=%d mesh=%d mat=%d bounds=%.0f"),
			Slot, GM->GetBullets().Num(), GM->GetBoltGhosts().Num(), GM->GetTracerBeams().Num(),
			InstComp->GetStaticMesh() ? 1 : 0, InstComp->GetMaterial(0) ? 1 : 0, InstComp->Bounds.SphereRadius);
	}

	InstComp->MarkRenderStateDirty();
}
