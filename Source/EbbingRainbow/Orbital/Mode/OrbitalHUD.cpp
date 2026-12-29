#include "Orbital/Mode/OrbitalHUD.h"
#include "Campaign/Progression/ERInventorySubsystem.h"
#include "Orbital/Caldera/OrbitalCalderaFracture.h"
#include "Orbital/Player/OrbitalCharacter.h"
#include "Orbital/Mode/OrbitalGameMode.h"
#include "Orbital/Framework/OrbitalGravitySubsystem.h"
#include "Orbital/Framework/OrbitalGravityZone.h"
#include "Orbital/Oasis/OrbitalHabitat.h"
#include "Orbital/Oasis/OrbitalMeadowStreamer.h"
#include "Orbital/Framework/OrbitalMovementComponent.h"
#include "Orbital/Oasis/OrbitalOasisGameplay.h"
#include "Orbital/Structures/OrbitalPillarLinks.h"
#include "Orbital/World/OrbitalSceneBuilder.h"
#include "Orbital/Combat/OrbitalSpiderBoss.h"
#include "Orbital/Player/OrbitalSkiff.h"
#include "Orbital/World/OrbitalSolarSystem.h"
#include "Camera/CameraComponent.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GlobalRenderResources.h"
#include "HAL/IConsoleManager.h"
#include "TextureResource.h"
#include "UI/Common/ERUIStatics.h"
#include "UI/Visor/ERVisor.h"

namespace
{
	// 全界面严格白/灰单色（仅保留星系图主角的金色朝向三角以防与其他白色星体混淆）。
	const FLinearColor OrbWhite(0.99f, 0.99f, 0.98f, 1.f);
	const FLinearColor OrbWhiteDim(0.84f, 0.84f, 0.82f, 0.62f);
	const FLinearColor OrbWhiteGhost(0.76f, 0.76f, 0.74f, 0.28f);
	const FLinearColor OrbSilver(0.80f, 0.80f, 0.78f, 0.92f);
	const FLinearColor OrbSilverGhost(0.74f, 0.74f, 0.72f, 0.28f);
	const FLinearColor OrbGold(0.96f, 0.56f, 0.04f, 1.f); // 仅限星系图主角标识
	const FLinearColor OrbInk(0.006f, 0.007f, 0.009f, 1.f);
	const FLinearColor OrbBarInk(0.f, 0.f, 0.f, 0.45f);
	const FLinearColor OrbBarShadow(0.f, 0.f, 0.f, 0.58f);

	/** 6DOF 满刻度：平移 25 m/s，转动 120°/s */
	constexpr float OrbLinearFullScaleCm = 2500.f;
	constexpr float OrbAngularFullScaleDeg = 120.f;

	FString FormatSpaceDistance(float DistCm)
	{
		const float Meters = DistCm * 0.01f;
		if (Meters >= 1000.f)
		{
			return FString::Printf(TEXT("%.2fkm"), Meters * 0.001f);
		}
		return FString::Printf(TEXT("%.0fm"), Meters);
	}

	/** 实心三角图元：星图上的金色玩家朝向符号（走当前 Painter，自动遵守 bypass 与抗锯齿）。 */
	void DrawFilledTriangleVisor(
		const FERVisorPainter& BasePainter,
		const FVector2D& A,
		const FVector2D& B,
		const FVector2D& C,
		const FLinearColor& Color)
	{
		FERVisorPainter P = BasePainter;
		if (!P.IsValid())
		{
			return;
		}
		P.Triangle(A, B, C, Color, true);
	}

	/** 面罩四角与两侧柔和暗角（三次缓出曲线，彻底消除生硬的线性竖带接缝）。 */
	void DrawSoftVisorVignette(UCanvas* Canvas, float W, float H, float S, TArray<FCanvasUVTri>& Tris)
	{
		if (!Canvas)
		{
			return;
		}
		constexpr int32 Stops = 8;
		const float SideW = FMath::Min(W * 0.15f, 210.f * S);
		const float MaxAlpha = 0.20f;

		Tris.Reset(Stops * 4);

		auto AddVignetteSide = [&](bool bRight)
		{
			for (int32 I = 0; I < Stops; ++I)
			{
				const float T0 = float(I) / float(Stops);
				const float T1 = float(I + 1) / float(Stops);
				const float E0 = (1.f - T0) * (1.f - T0) * (1.f - T0);
				const float E1 = (1.f - T1) * (1.f - T1) * (1.f - T1);
				const float X0 = bRight ? (W - T0 * SideW) : (T0 * SideW);
				const float X1 = bRight ? (W - T1 * SideW) : (T1 * SideW);
				const FLinearColor C0(0.f, 0.f, 0.f, MaxAlpha * E0);
				const FLinearColor C1(0.f, 0.f, 0.f, MaxAlpha * E1);

				FCanvasUVTri A;
				A.V0_Pos = FVector2D(X0, 0.f); A.V0_UV = FVector2D(0.5f, 0.5f); A.V0_Color = C0;
				A.V1_Pos = FVector2D(X1, 0.f); A.V1_UV = FVector2D(0.5f, 0.5f); A.V1_Color = C1;
				A.V2_Pos = FVector2D(X1, H);   A.V2_UV = FVector2D(0.5f, 0.5f); A.V2_Color = C1;
				FCanvasUVTri B;
				B.V0_Pos = FVector2D(X0, 0.f); B.V0_UV = FVector2D(0.5f, 0.5f); B.V0_Color = C0;
				B.V1_Pos = FVector2D(X1, H);   B.V1_UV = FVector2D(0.5f, 0.5f); B.V1_Color = C1;
				B.V2_Pos = FVector2D(X0, H);   B.V2_UV = FVector2D(0.5f, 0.5f); B.V2_Color = C0;
				Tris.Add(A);
				Tris.Add(B);
			}
		};

		AddVignetteSide(false);
		AddVignetteSide(true);

		FCanvasTriangleItem Item(Tris, GWhiteTexture);
		Item.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Item);
	}

	/** 柔和三次缓入缓出 */
	float SmoothRange(float Edge0, float Edge1, float X)
	{
		const float T = FMath::Clamp((X - Edge0) / FMath::Max(1e-4f, Edge1 - Edge0), 0.f, 1.f);
		return T * T * (3.f - 2.f * T);
	}

	float Hash2(int32 X, int32 Y)
	{
		uint32 H = uint32(X) * 374761393u + uint32(Y) * 668265263u;
		H = (H ^ (H >> 13)) * 1274126177u;
		return float((H ^ (H >> 16)) & 0xFFFFu) / 65535.f;
	}

	float ValueNoise(float X, float Y)
	{
		const int32 IX = FMath::FloorToInt(X);
		const int32 IY = FMath::FloorToInt(Y);
		const float FX = X - float(IX);
		const float FY = Y - float(IY);
		const float UX = FX * FX * (3.f - 2.f * FX);
		const float UY = FY * FY * (3.f - 2.f * FY);
		const float A = Hash2(IX, IY);
		const float B = Hash2(IX + 1, IY);
		const float C = Hash2(IX, IY + 1);
		const float D = Hash2(IX + 1, IY + 1);
		return FMath::Lerp(FMath::Lerp(A, B, UX), FMath::Lerp(C, D, UX), UY);
	}

#if !UE_BUILD_SHIPPING
	static TAutoConsoleVariable<float> CVarVisorIridescenceScale(
		TEXT("ER.VisorIridescence"),
		1.0f,
		TEXT("Scale for orbital visor light-driven iridescence (0 disables)."),
		ECVF_Cheat);
#endif

	float Fbm2(float X, float Y)
	{
		const float A = ValueNoise(X, Y);
		const float NX = X * 0.80f - Y * 0.60f;
		const float NY = X * 0.60f + Y * 0.80f;
		const float B = ValueNoise(NX * 2.03f + 2.7f, NY * 2.03f - 1.9f);
		return 0.64f * A + 0.36f * B;
	}
}

UTexture2D* AOrbitalHUD::GetOrCreateVisorIridescenceTexture()
{
	if (IsValid(VisorIridescenceTex))
	{
		return VisorIridescenceTex.Get();
	}
	constexpr int32 Width = 512;
	constexpr int32 Height = 256;
	UTexture2D* Tex = UTexture2D::CreateTransient(Width, Height, PF_B8G8R8A8);
	if (!Tex || !Tex->GetPlatformData() || Tex->GetPlatformData()->Mips.Num() == 0)
	{
		return nullptr;
	}
	Tex->Filter = TF_Bilinear;
	Tex->AddressX = TA_Clamp;
	Tex->AddressY = TA_Clamp;
	Tex->SRGB = true;
#if WITH_EDITORONLY_DATA
	Tex->MipGenSettings = TMGS_NoMipmaps;
#endif
	FTexture2DMipMap& Mip = Tex->GetPlatformData()->Mips[0];
	FColor* Pixels = static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
	for (int32 Y = 0; Y < Height; ++Y)
	{
		const float V = (float(Y) + 0.5f) / float(Height) * 2.f - 1.f;
		const float VBorder = 1.f - SmoothRange(0.58f, 0.98f, FMath::Abs(V));
		for (int32 X = 0; X < Width; ++X)
		{
			const float U = (float(X) + 0.5f) / float(Width) * 2.f - 1.f;
			const float Taper = 1.f - SmoothRange(0.04f, 0.94f, FMath::Abs(U - 0.05f));
			const float UEnv = FMath::Pow(Taper, 1.50f);
			const float BaseEnv = UEnv * VBorder;
			if (BaseEnv <= 1e-4f)
			{
				Pixels[Y * Width + X] = FColor(0, 0, 0, 255);
				continue;
			}

			// 沿头盔玻璃曲率自然内弯的月牙弧脊 + 极柔和低频力场涟漪（无高频杂点）
			const float Arch = V + 0.56f * U * U - 0.24f;
			const float W1 = Fbm2(U * 1.45f + 1.3f, V * 1.45f - 0.8f) - 0.5f;
			const float W2 = Fbm2(U * 2.60f - 3.1f + W1 * 0.9f, V * 2.60f + 1.7f) - 0.5f;
			const float D = Arch + W1 * 0.105f + W2 * 0.038f;
			const float WidthScale = 0.48f + 0.52f * Taper;

			auto Gauss = [](float Val, float Sigma) -> float
			{
				const float K = Val / FMath::Max(1e-4f, Sigma);
				return FMath::Exp(-(K * K));
			};

			// 1. 清透珠光玻璃高光脊（略带暖香槟光感，保住核心明亮度）
			const float Spine = Gauss(D + 0.015f * WidthScale - 0.02f * W2, 0.044f * WidthScale);

			// 2. 内侧极细次级力场折射光丝（隐形女力场式双层玻璃感）
			const float DFil = D + 0.145f * WidthScale + 0.032f * FMath::Sin(U * 3.6f + W1 * 3.0f);
			const float Filament = Gauss(DFil, 0.036f * WidthScale) * (0.52f * SmoothRange(0.12f, 0.72f, Taper));

			// 3. 干净的高明度红-黄-蓝三色棱镜色散（外淡珊瑚红 / 中亮浅黄 / 内清透冰蓝）
			const float Disp = (0.115f + 0.032f * W1) * WidthScale;
			const float UShift = 0.24f * FMath::Sin(U * 2.1f + 0.45f + W1 * 1.7f);
			const float BandRed  = Gauss(D - Disp * 1.32f, 0.132f * WidthScale) * (1.02f + 0.24f * UShift);
			const float BandYel  = Gauss(D - Disp * 0.18f, 0.115f * WidthScale) * (1.06f + 0.16f * FMath::Cos(U * 1.9f - 0.3f));
			const float BandBlue = Gauss(D + Disp * 1.18f, 0.155f * WidthScale) * (1.08f - 0.24f * UShift);

			// 4. 通透冰蓝与淡粉外围空气感薄纱（衰减到暗场时不产生浑浊橄榄绿/暗灰）
			const float VeilBlue = Gauss(D + 0.09f, 0.28f * WidthScale) * 0.24f;
			const float VeilRose = Gauss(D - 0.11f, 0.23f * WidthScale) * 0.17f;

			const float Shimmer = 0.80f + 0.20f * (0.5f + 0.5f * FMath::Sin(U * 4.2f + D * 7.5f + W1 * 3.8f));
			const float Env = BaseEnv * Shimmer;

			float R = (1.00f * BandRed * 0.64f
				+ 1.00f * BandYel * 0.64f
				+ 0.30f * BandBlue * 0.66f
				+ 1.00f * Spine * 0.56f
				+ 0.72f * Filament * 0.45f
				+ 0.38f * VeilBlue
				+ 1.00f * VeilRose) * Env;
			float G = (0.34f * BandRed * 0.64f
				+ 0.90f * BandYel * 0.64f
				+ 0.76f * BandBlue * 0.66f
				+ 0.97f * Spine * 0.56f
				+ 0.88f * Filament * 0.45f
				+ 0.78f * VeilBlue
				+ 0.46f * VeilRose) * Env;
			float B = (0.48f * BandRed * 0.64f
				+ 0.26f * BandYel * 0.64f
				+ 1.00f * BandBlue * 0.66f
				+ 0.86f * Spine * 0.56f
				+ 1.00f * Filament * 0.45f
				+ 1.00f * VeilBlue
				+ 0.64f * VeilRose) * Env;

			// 柔和光学肩部压缩，保持明亮清透且不过曝断层
			R = 1.f - FMath::Exp(-R * 1.15f);
			G = 1.f - FMath::Exp(-G * 1.15f);
			B = 1.f - FMath::Exp(-B * 1.15f);

			const FLinearColor Col(R, G, B, 1.f);
			Pixels[Y * Width + X] = Col.ToFColor(true);
		}
	}
	Mip.BulkData.Unlock();
	Tex->UpdateResource();
	VisorIridescenceTex = Tex;
	return Tex;
}

bool AOrbitalHUD::ShouldDrawLayerHUD(const AERLayerGameModeBase* GM) const
{
	const AOrbitalGameMode* OrbGM = Cast<AOrbitalGameMode>(GM);
	return OrbGM != nullptr && OrbGM->IsEntered() && Cast<AOrbitalCharacter>(PlayerOwner ? PlayerOwner->GetPawn() : nullptr) != nullptr;
}

bool AOrbitalHUD::IsInSanctumCached() const
{
	if (CachedSanctumFrame != GFrameCounter)
	{
		CachedSanctumFrame = GFrameCounter;
		const AERLayerGameModeBase* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AERLayerGameModeBase>() : nullptr;
		bCachedInSanctum = (GM && GM->GetSanctum() != nullptr);
	}
	return bCachedInSanctum;
}

float AOrbitalHUD::GetChromeScale() const
{
	return IsInSanctumCached() ? 1.0f : 1.5f;
}

float AOrbitalHUD::GetInteractPromptY(float H, float S) const
{
	return IsInSanctumCached() ? (H - 96.f * S) : (H - 188.f * S);
}

bool AOrbitalHUD::IsMonochromeHUD() const
{
	return !IsInSanctumCached();
}

void AOrbitalHUD::EnsureOrbitSamplesCached(const AOrbitalStageActor* Stage, const FVector& SunLoc)
{
	if (!Stage)
	{
		return;
	}
	const TArray<FOrbitalBodyRuntime>& Bodies = Stage->GetBodies();
	const double FirstSemiMajor = Bodies.IsEmpty() ? -1.0 : Bodies[0].Orbit.SemiMajorAxis;
	if (CachedOrbitStage.Get() == Stage
		&& CachedOrbitPaths.Num() == Bodies.Num()
		&& CachedOrbitSunLoc.Equals(SunLoc, 1.0)
		&& FMath::IsNearlyEqual(CachedFirstSemiMajorAxis, FirstSemiMajor, 1.0))
	{
		return;
	}
	CachedOrbitStage = Stage;
	CachedOrbitSunLoc = SunLoc;
	CachedFirstSemiMajorAxis = FirstSemiMajor;
	CachedOrbitPaths.SetNum(Bodies.Num());
	for (int32 I = 0; I < Bodies.Num(); ++I)
	{
		Bodies[I].Orbit.SampleOrbitPath(SunLoc, 88, CachedOrbitPaths[I].MiniPoints);
		Bodies[I].Orbit.SampleOrbitPath(SunLoc, 128, CachedOrbitPaths[I].FullPoints);
	}
}

void AOrbitalHUD::DrawCrosshair(AERLayerGameModeBase* GM, float CX, float CY, float S)
{
	if (GM->GetSanctum()) return Super::DrawCrosshair(GM, CX, CY, S);
	const float U = S * GetChromeScale();
	FERVisorPainter VP = MakeVisorPainter();
	const auto* Pilot = PlayerOwner ? Cast<AOrbitalCharacter>(PlayerOwner->GetPawn()) : nullptr;
	if (Pilot && Pilot->IsPiloting())
	{
		for (float Side : {-1.f, 1.f})
		{
			ScratchPolyPts.Reset(3);
			ScratchPolyPts.Emplace(CX + Side * 6.f * U, CY + 4.f * U);
			ScratchPolyPts.Emplace(CX + Side * 16.f * U, CY - 3.f * U);
			ScratchPolyPts.Emplace(CX + Side * 34.f * U, CY - 3.f * U);
			VP.Polyline(ScratchPolyPts, OrbWhite, 1.5f * U, false, true);
		}
		VP.Diamond(FVector2D(CX, CY), 2.f * U, OrbWhite, U, true, true);
		return;
	}
	const float Gap = 6.f * U;
	const float Arm = 10.f * U;
	const float Thick = FMath::Max(1.2f, 1.5f * U);
	VP.Line(FVector2D(CX - Gap - Arm, CY), FVector2D(CX - Gap, CY), OrbWhite, Thick, true);
	VP.Line(FVector2D(CX + Gap, CY), FVector2D(CX + Gap + Arm, CY), OrbWhite, Thick, true);
	VP.Line(FVector2D(CX, CY - Gap - Arm), FVector2D(CX, CY - Gap), OrbWhite, Thick, true);
	VP.Line(FVector2D(CX, CY + Gap), FVector2D(CX, CY + Gap + Arm), OrbWhite, Thick, true);
	VP.Diamond(FVector2D(CX, CY), 1.3f * U, OrbWhite, 1.f, true, true);

	if (GM->GetHitMarkerTime() > 0.f)
	{
		const float HM = 9.f * U;
		const float HG = 4.f * U;
		VP.Line(FVector2D(CX - HG - HM, CY - HG - HM), FVector2D(CX - HG, CY - HG), OrbWhite, Thick * 1.25f, true);
		VP.Line(FVector2D(CX + HG, CY - HG), FVector2D(CX + HG + HM, CY - HG - HM), OrbWhite, Thick * 1.25f, true);
		VP.Line(FVector2D(CX - HG - HM, CY + HG + HM), FVector2D(CX - HG, CY + HG), OrbWhite, Thick * 1.25f, true);
		VP.Line(FVector2D(CX + HG, CY + HG), FVector2D(CX + HG + HM, CY + HG + HM), OrbWhite, Thick * 1.25f, true);
	}
}

void AOrbitalHUD::DrawSolarOrrery(
	const AOrbitalStageActor* Stage,
	const AOrbitalCharacter* Hero,
	float CenterX,
	float CenterY,
	float RadiusPx,
	float S,
	bool bFullMap)
{
	if (!Stage || !Hero) return;

	const bool bPiloting = Hero->IsPiloting();
	const FVector SunLoc = Stage->GetSunLocation();
	const TArray<FOrbitalBodyRuntime>& Bodies = Stage->GetBodies();

	double MaxRange = 3600000.0;
	for (const FOrbitalBodyRuntime& Body : Bodies)
	{
		MaxRange = FMath::Max(MaxRange, Body.Orbit.SemiMajorAxis * (1.0 + Body.Orbit.Eccentricity) + 40000.0);
	}
	const double Scale = double(RadiusPx) / MaxRange;

	auto WorldToMap = [&](const FVector& WorldPos) -> FVector2D
	{
		const FVector Rel = WorldPos - SunLoc;
		return FVector2D(CenterX + float(Rel.X * Scale), CenterY + float(Rel.Y * Scale));
	};

	FERVisorPainter VP = MakeVisorPainter();
	if (!bFullMap)
	{
		// 球面面罩正透视：右上外缘略大（更近），左下内缘略小（更远）
		VP.SetLocalDiscWarp(FVector2D(CenterX, CenterY), RadiusPx, 1.0f, 0.075f);
	}

	auto DrawBrackets = [&](float X, float Y, float HalfSize, float ArmLen, float Thick)
	{
		for (int32 SX : {-1, 1})
		{
			for (int32 SY : {-1, 1})
			{
				const float PX = X + SX * HalfSize;
				const float PY = Y + SY * HalfSize;
				ScratchPolyPts.Reset(3);
				ScratchPolyPts.Emplace(PX - SX * ArmLen, PY);
				ScratchPolyPts.Emplace(PX, PY);
				ScratchPolyPts.Emplace(PX, PY - SY * ArmLen);
				VP.Polyline(ScratchPolyPts, OrbWhite, Thick, false, true);
			}
		}
	};

	// 0. 极淡外圈星图瞄准环与四向微刻度（锚定在面罩玻璃上，简洁自解释）
	if (!bFullMap)
	{
		VP.Arc(FVector2D(CenterX, CenterY), RadiusPx, 0.f, 360.f, FLinearColor(OrbWhite.R, OrbWhite.G, OrbWhite.B, 0.18f), 1.0f * S, 96, false);
		for (int32 K = 0; K < 4; ++K)
		{
			const float Ang = float(K) * HALF_PI;
			const FVector2D Dir(FMath::Cos(Ang), FMath::Sin(Ang));
			VP.Line(FVector2D(CenterX, CenterY) + Dir * (RadiusPx - 3.5f * S),
				FVector2D(CenterX, CenterY) + Dir * (RadiusPx + 3.5f * S),
				FLinearColor(OrbWhite.R, OrbWhite.G, OrbWhite.B, 0.30f), 1.0f * S, false);
		}
	}

	// 1. 高清连续闭合轨道曲线：复用建图期缓存的静态开普勒采样点（零每帧三角函数/四元数开销）。
	EnsureOrbitSamplesCached(Stage, SunLoc);
	const float PathAlpha = bFullMap ? 0.56f : 0.44f;
	const FLinearColor PathCol(OrbWhite.R, OrbWhite.G, OrbWhite.B, PathAlpha);
	const float PathThick = bFullMap ? 1.4f * S : 1.0f * S;
	for (int32 I = 0; I < Bodies.Num(); ++I)
	{
		const TArray<FVector>& PathPts = bFullMap ? CachedOrbitPaths[I].FullPoints : CachedOrbitPaths[I].MiniPoints;
		ScratchOrbitLoop.Reset(PathPts.Num());
		for (const FVector& WP : PathPts)
		{
			ScratchOrbitLoop.Add(WorldToMap(WP));
		}
		VP.Polyline(ScratchOrbitLoop, PathCol, PathThick, true, true);
	}

	// 2. Central Sun
	const double SunRadius = Stage->GetSunActor() ? Stage->GetSunActor()->SunRadius : 0.0;
	const float SunR = FMath::Max(bFullMap ? 9.f * S : 4.5f * S, float(SunRadius * Scale));
	VP.Diamond(FVector2D(CenterX, CenterY), SunR, OrbWhite, 1.4f * S, true, true);
	if (bPiloting && Hero->GetLockedTargetIndex() == Bodies.Num())
	{
		DrawBrackets(CenterX, CenterY, SunR + 5.f * S, 4.f * S, 1.5f * S);
	}

	// 3. Orbiting bodies with distinct white graphic silhouettes
	for (int32 I = 0; I < Bodies.Num(); ++I)
	{
		const FOrbitalBodyRuntime& Body = Bodies[I];
		const FVector2D Pos = WorldToMap(Body.CurrTransform.GetLocation());
		const float IconR = bFullMap ? 7.5f * S : 4.2f * S;

		if (Body.BodyKind == EOrbitalBodyKind::Planet)
		{
			VP.Diamond(Pos, IconR, OrbWhite, 1.4f * S, true, true);
			if (Body.Orbit.OrbitIndex == 3)
			{
				// Glacier dust ring line across the planet icon
				VP.Line(FVector2D(Pos.X - IconR * 1.65f, Pos.Y - IconR * 0.55f),
					FVector2D(Pos.X + IconR * 1.65f, Pos.Y + IconR * 0.55f), OrbWhiteDim, 1.3f * S, true);
			}
		}
		else if (Body.BodyKind == EOrbitalBodyKind::Reliquary)
		{
			for (float R : {IconR, IconR * .42f})
				VP.BoxOutline(FVector2D(Pos.X - R, Pos.Y - R), FVector2D(R * 2.f, R * 2.f), OrbWhite, 1.4f * S, true);
		}
		else if (Body.BodyKind == EOrbitalBodyKind::BarrelStation)
		{
			// Barrel silhouette aligned to cylinder X axis
			const FVector Axis = Body.CurrTransform.GetUnitAxis(EAxis::X);
			FVector2D Dir(Axis.X, Axis.Y);
			if (!Dir.Normalize()) Dir = FVector2D(1.f, 0.f);
			const FVector2D Perp(-Dir.Y, Dir.X);
			const float HalfL = IconR * 1.35f;
			const float HalfW = IconR * 0.55f;
			const FVector2D P1 = Pos - Dir * HalfL - Perp * HalfW;
			const FVector2D P2 = Pos + Dir * HalfL - Perp * HalfW;
			const FVector2D P3 = Pos + Dir * HalfL + Perp * HalfW;
			const FVector2D P4 = Pos - Dir * HalfL + Perp * HalfW;
			ScratchPolyPts.Reset(4);
			ScratchPolyPts.Add(P1);
			ScratchPolyPts.Add(P2);
			ScratchPolyPts.Add(P3);
			ScratchPolyPts.Add(P4);
			VP.Polyline(ScratchPolyPts, OrbWhite, 1.5f * S, true, true);
		}
		else
		{
			// Wheel station double-diamond + axle ticks
			VP.Diamond(Pos, IconR * 1.2f, OrbWhite, 1.5f * S, false, true);
			VP.Diamond(Pos, IconR * 0.45f, OrbWhite, 1.2f * S, true, true);
		}

		if (bPiloting && Hero->GetLockedTargetIndex() == I)
		{
			DrawBrackets(Pos.X, Pos.Y, IconR + 5.f * S, 4.f * S, 1.5f * S);
		}

		if (bFullMap)
		{
			// Count unshattered target cores anchored on this body
			int32 ActiveCores = 0;
			for (const TObjectPtr<AOrbitalTargetCore>& Core : Stage->GetTargets())
			{
				if (!Core || Core->IsShattered()) continue;
				const AActor* Root = Core;
				while (Root->GetAttachParentActor()) Root = Root->GetAttachParentActor();
				if (Root == Body.Pivot.Get())
				{
					++ActiveCores;
				}
			}
			for (int32 C = 0; C < ActiveCores; ++C)
			{
				const float CX = Pos.X + (C - (ActiveCores - 1) * 0.5f) * 9.f * S;
				VP.Diamond(FVector2D(CX, Pos.Y - IconR - 8.f * S), 3.2f * S, OrbWhite, 1.2f * S, true, true);
			}
			if (bPiloting)
			{
				DrawResonantText(FormatSpaceDistance(FVector::Dist(Hero->GetActorLocation(), Body.CurrTransform.GetLocation())),
					Pos.X, Pos.Y + IconR + 5.f * S, 11.f, S, OrbWhite, true, true);
			}
		}
	}

	// 4. 玩家位置与朝向：星图上唯一的金色图元，带黑色错位阴影，避免被白色星体淹没。
	const FVector2D HeroPos = WorldToMap(Hero->GetActorLocation());
	const FVector Fwd = Hero->GetViewQuat().GetForwardVector();
	FVector2D Fwd2D(Fwd.X, Fwd.Y);
	if (!Fwd2D.Normalize()) Fwd2D = FVector2D(1.f, 0.f);
	const FVector2D Right2D(-Fwd2D.Y, Fwd2D.X);
	const float Chevron = bFullMap ? 10.f * S : 6.5f * S;
	const FVector2D Tip = HeroPos + Fwd2D * Chevron;
	const FVector2D LeftW = HeroPos - Fwd2D * (Chevron * 0.62f) - Right2D * (Chevron * 0.62f);
	const FVector2D RightW = HeroPos - Fwd2D * (Chevron * 0.62f) + Right2D * (Chevron * 0.62f);
	DrawFilledTriangleVisor(VP, Tip, LeftW, RightW, OrbGold);
}

void AOrbitalHUD::DrawVisorIridescence(const AOrbitalStageActor* Stage, const FOrbitalBodyRuntime* OasisBody, const AOrbitalCharacter* Hero, float W, float H, float S)
{
	UWorld* World = GetWorld();
	if (!Canvas || !World || !PlayerOwner)
	{
		return;
	}
#if !UE_BUILD_SHIPPING
	const float UserScale = FMath::Max(0.f, CVarVisorIridescenceScale.GetValueOnGameThread());
	if (UserScale <= 1e-3f)
	{
		return;
	}
#else
	constexpr float UserScale = 1.0f;
#endif
	UTexture2D* FilmTex = GetOrCreateVisorIridescenceTexture();
	if (!FilmTex || !FilmTex->GetResource())
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	const float Dt = FMath::Max(0.f, World->GetDeltaSeconds());
	FVector CamLoc = FVector::ZeroVector;
	FRotator CamRot = FRotator::ZeroRotator;
	PlayerOwner->GetPlayerViewPoint(CamLoc, CamRot);
	const FRotationMatrix CamBasis(CamRot);
	const FVector CamFwd = CamBasis.GetScaledAxis(EAxis::X);
	const FVector CamRight = CamBasis.GetScaledAxis(EAxis::Y);
	const FVector CamUp = CamBasis.GetScaledAxis(EAxis::Z);

	// 评估玩家是否身处 Oasis 滚筒内部（其单一舱壳网格含采光窗，需用解析窗带判断是否透光）
	const AOrbitalHabitat* Oasis = nullptr;
	bool bInsideOasis = false;
	FVector CamOasisMeters = FVector::ZeroVector;
	if (OasisBody)
	{
		Oasis = Cast<AOrbitalHabitat>(OasisBody->PrimaryActor.Get());
		if (Oasis)
		{
			CamOasisMeters = Oasis->GetActorTransform().InverseTransformPosition(CamLoc) * 0.01;
			bInsideOasis = (FMath::Abs(CamOasisMeters.X) < 1090.0)
				&& ((CamOasisMeters.Y * CamOasisMeters.Y + CamOasisMeters.Z * CamOasisMeters.Z) < (460.0 * 460.0));
		}
	}

	auto EvalIlluminanceStrength = [](float Lux) -> float
	{
		// 光照过暗时严格归零，强光区域随物理照度平滑拉升
		const float Threshold = SmoothRange(0.55f, 1.80f, Lux);
		const float ToneMapped = (Lux / (Lux + 5.2f)) / (35.f / 40.2f);
		return FMath::Clamp(Threshold * ToneMapped, 0.f, 1.12f);
	};

	auto EvalGazeFactor = [](float CosAngle) -> float
	{
		// 背光与大侧角完全不显示；光源进入视野并接近直视时清晰显现
		return FMath::Pow(SmoothRange(0.35f, 0.97f, CosAngle), 1.85f);
	};

	float BestEnergy = 0.f;
	FVector2D BestLightProj = FVector2D::ZeroVector;
	FVector BestLightWorldDir = FVector::ForwardVector;

	// 1. 主光源：恒星（阑宿五）——物理平方反比照度 + 真实遮挡检测 + 视角直视响应
	if (Stage && Stage->GetSunActor())
	{
		const AOrbitalSunActor* Sun = Stage->GetSunActor();
		const FVector SunLoc = Sun->GetActorLocation();
		const FVector ToSunRaw = SunLoc - CamLoc;
		const float DistToSun = float(ToSunRaw.Size());
		if (DistToSun > 10.f)
		{
			const FVector ToSun = ToSunRaw / DistToSun;
			const float SunCos = float(FVector::DotProduct(CamFwd, ToSun));

			if (Now >= NextSunTraceTime)
			{
				NextSunTraceTime = Now + 0.08;
				float SunVis = 0.f;
				bool bDoTrace = true;
				float WindowFactor = 1.f;
				bool bIgnoreOasisHull = false;

				if (bInsideOasis && Oasis)
				{
					const FVector SunLocalM = Oasis->GetActorTransform().InverseTransformPosition(SunLoc) * 0.01;
					const FVector D = (SunLocalM - CamOasisMeters).GetSafeNormal();
					const double A = FMath::Max(1.e-7, D.Y * D.Y + D.Z * D.Z);
					const double B = CamOasisMeters.Y * D.Y + CamOasisMeters.Z * D.Z;
					const double Disc = FMath::Max(0.0, B * B + A * (450.0 * 450.0 - CamOasisMeters.Y * CamOasisMeters.Y - CamOasisMeters.Z * CamOasisMeters.Z));
					const double T = (FMath::Sqrt(Disc) - B) / A;
					const FVector Hit = CamOasisMeters + T * D;
					const double C = FMath::Clamp(-Hit.Z / 450.0, -1.0, 1.0);
					const double Pane = (1.0 - FMath::SmoothStep(-0.98, 0.98, C * (4.0 * C * C - 3.0)))
						* (1.0 - FMath::SmoothStep(690.0, 1070.0, FMath::Abs(Hit.X)));
					if (Pane <= 0.02)
					{
						bDoTrace = false;
						SunVis = 0.f;
					}
					else
					{
						WindowFactor = float(Pane) * FMath::Clamp(Oasis->WindowTransmission * Oasis->SunlitGain, 0.f, 1.f);
						bIgnoreOasisHull = true;
					}
				}

				if (bDoTrace)
				{
					FCollisionQueryParams Params(SCENE_QUERY_STAT(VisorSunLOS), false);
					if (Hero)
					{
						Params.AddIgnoredActor(Hero);
						if (const AOrbitalSkiff* Ship = Hero->GetPilotedSkiff())
						{
							Params.AddIgnoredActor(Ship);
						}
					}
					if (bIgnoreOasisHull && Oasis)
					{
						Params.AddIgnoredActor(Oasis);
					}
					const float TraceLen = FMath::Min(FMath::Max(100.f, DistToSun - Sun->SunRadius * 1.05f), 5000000.f);
					const bool bOccluded = World->LineTraceTestByChannel(CamLoc + ToSun * 40.f, CamLoc + ToSun * TraceLen, ECC_Visibility, Params);
					SunVis = bOccluded ? 0.f : WindowFactor;
				}
				CachedSunLit = SunVis;
			}

			SmoothedSunLit = FMath::FInterpTo(SmoothedSunLit, CachedSunLit, Dt, CachedSunLit > SmoothedSunLit ? 6.0f : 4.5f);

			const float DistMeters = FMath::Max(1.f, DistToSun * 0.01f);
			const float SunLux = (OrbitalLighting::SolarKeyCandelas / (DistMeters * DistMeters)) * SmoothedSunLit;
			const float SunEnergy = EvalIlluminanceStrength(SunLux) * EvalGazeFactor(SunCos);
			if (SunEnergy > BestEnergy)
			{
				BestEnergy = SunEnergy;
				BestLightProj = FVector2D(float(FVector::DotProduct(ToSun, CamRight)), -float(FVector::DotProduct(ToSun, CamUp)));
				BestLightWorldDir = ToSun;
			}
		}
	}
	else
	{
		CachedSunLit = 0.f;
		SmoothedSunLit = FMath::FInterpTo(SmoothedSunLit, 0.f, Dt, 5.f);
	}

	// 2. 次级强光源：近距离直视 Oasis 轴心强光灯管时（地面远距照度低于阈值不触发）
	if (bInsideOasis && Oasis && Oasis->AxialStripBrightness > 0.05f)
	{
		const FTransform& OasisT = Oasis->GetActorTransform();
		const float AxialCd = OrbitalLighting::HabitatAxialCandelas * Oasis->AxialStripBrightness;
		float BestAxialCandidate = 0.f;
		FVector BestAxialPos = FVector::ZeroVector;
		FVector BestAxialDir = FVector::ForwardVector;

		for (int32 I = -2; I <= 2; ++I)
		{
			const FVector LightPos = OasisT.TransformPosition(FVector(34000.0 * double(I), 0.0, 0.0));
			const FVector ToL = LightPos - CamLoc;
			const float DistCm = float(ToL.Size());
			if (DistCm < 100.f || DistCm > OrbitalLighting::HabitatAxialAttenuationRadius)
			{
				continue;
			}
			const FVector DirL = ToL / DistCm;
			const float DistM = DistCm * 0.01f;
			const float Lux = AxialCd / (DistM * DistM);
			const float E = EvalIlluminanceStrength(Lux) * EvalGazeFactor(float(FVector::DotProduct(CamFwd, DirL))) * 0.80f;
			if (E > BestAxialCandidate)
			{
				BestAxialCandidate = E;
				BestAxialPos = LightPos;
				BestAxialDir = DirL;
			}
		}

		if (BestAxialCandidate > BestEnergy && BestAxialCandidate > 0.01f)
		{
			// 与太阳遮挡射线一致：80ms 节流缓存轴灯 LOS，避免在生态筒内每帧 DrawHUD 触发同步射线。
			if (Now >= NextAxialTraceTime)
			{
				NextAxialTraceTime = Now + 0.08;
				FCollisionQueryParams Params(SCENE_QUERY_STAT(VisorAxialLOS), false);
				if (Hero)
				{
					Params.AddIgnoredActor(Hero);
					if (const AOrbitalSkiff* Ship = Hero->GetPilotedSkiff())
					{
						Params.AddIgnoredActor(Ship);
					}
				}
				Params.AddIgnoredActor(Oasis);
				bCachedAxialClear = !World->LineTraceTestByChannel(CamLoc + BestAxialDir * 40.f, BestAxialPos, ECC_Visibility, Params);
			}
			if (bCachedAxialClear)
			{
				BestEnergy = BestAxialCandidate;
				BestLightProj = FVector2D(float(FVector::DotProduct(BestAxialDir, CamRight)), -float(FVector::DotProduct(BestAxialDir, CamUp)));
				BestLightWorldDir = BestAxialDir;
			}
		}
	}

	// 3. 长时间注视强光的视觉/面罩自适应变淡：初见强光清晰绽放，持续盯着看后平滑淡化至仅剩一点点余色，移开视线或换看新光源后恢复
	FVisorAdaptState& Adapt = VisorAdaptState;
	if (BestEnergy > 0.08f && Adapt.bHasPrevLightDir)
	{
		const float DirAlign = float(FVector::DotProduct(Adapt.PrevLightWorldDir, BestLightWorldDir));
		if (DirAlign < 0.70f)
		{
			Adapt.ExposureSec *= FMath::Clamp((DirAlign + 1.f) / 1.70f, 0.f, 1.f);
		}
	}
	if (BestEnergy > 0.08f)
	{
		Adapt.PrevLightWorldDir = BestLightWorldDir;
		Adapt.bHasPrevLightDir = true;
	}

	constexpr float AdaptHoldSec = 0.85f;
	constexpr float AdaptFadeSpanSec = 3.2f;
	constexpr float AdaptMaxSec = AdaptHoldSec + AdaptFadeSpanSec;
	constexpr float AdaptResidualFloor = 0.17f;

	if (BestEnergy > 0.10f)
	{
		const float AccumRate = FMath::Lerp(0.45f, 1.15f, FMath::Clamp(BestEnergy, 0.f, 1.f));
		Adapt.ExposureSec = FMath::Min(AdaptMaxSec, Adapt.ExposureSec + Dt * AccumRate);
	}
	else
	{
		Adapt.ExposureSec = FMath::Max(0.f, Adapt.ExposureSec - Dt * 1.9f);
		if (Adapt.ExposureSec <= 0.01f)
		{
			Adapt.bHasPrevLightDir = false;
		}
	}

	const float AdaptFadeT = SmoothRange(AdaptHoldSec, AdaptMaxSec, Adapt.ExposureSec);
	const float TargetAdaptMul = FMath::Lerp(1.0f, AdaptResidualFloor, AdaptFadeT);
	Adapt.SmoothedMul = FMath::FInterpTo(Adapt.SmoothedMul, TargetAdaptMul, Dt, 2.8f);

	const float TargetEnergy = BestEnergy * Adapt.SmoothedMul * UserScale;
	SmoothedIridescence = FMath::FInterpTo(SmoothedIridescence, TargetEnergy, Dt, TargetEnergy > SmoothedIridescence ? 5.5f : 3.5f);
	if (SmoothedIridescence <= 0.004f)
	{
		return;
	}

	// 单块局部玻璃弧光方向：跟随强光方位在面罩弧面上滑动；直视光源时稳稳停在空旷的左上方玻璃曲面上，避免在准星周围旋转抖动
	const FVector2D DefaultDomeDir(-0.78f, -0.62f);
	FVector2D TargetDir = BestLightProj + DefaultDomeDir * 0.28f;
	if (!TargetDir.Normalize())
	{
		TargetDir = DefaultDomeDir.GetSafeNormal();
	}
	SmoothedIridescenceDir = FMath::Vector2DInterpTo(SmoothedIridescenceDir, TargetDir, Dt, 7.5f);
	if (!SmoothedIridescenceDir.Normalize())
	{
		SmoothedIridescenceDir = DefaultDomeDir.GetSafeNormal();
	}

	const float TimeF = float(Now);
	const float CX = W * 0.5f;
	const float CY = H * 0.5f;
	const FVector2D RadDir = SmoothedIridescenceDir;
	// 极轻微的光学呼吸摆动，让玻璃折射有生命力而不僵硬
	const float BreathAng = FMath::Sin(TimeF * 0.45f) * 0.028f;
	const float Cb = FMath::Cos(BreathAng);
	const float Sb = FMath::Sin(BreathAng);
	const FVector2D RotRad(RadDir.X * Cb - RadDir.Y * Sb, RadDir.X * Sb + RadDir.Y * Cb);
	const FVector2D RotTan(-RotRad.Y, RotRad.X);

	// 仅在屏幕外侧弧面上的单一局部区域出现，远离中心准星与速度球
	const FVector2D PatchCenter(CX + RotRad.X * (W * 0.33f), CY + RotRad.Y * (H * 0.29f));
	const float HalfLen = FMath::Min(W * 0.25f, H * 0.42f);
	const float HalfThick = H * 0.155f * (1.f + 0.03f * FMath::Cos(TimeF * 0.62f));
	const float BaseGain = 0.68f * SmoothedIridescence;

	// 右上角雷达避让几何（与 DrawLayerPlayingHUD 中一致）
	const float U = S * GetChromeScale();
	const float RadarR = 72.f * U;
	const FVector2D RadarCenter(W - 64.f * S - RadarR, 64.f * S + RadarR);
	const float CrossInnerClear = FMath::Max(160.f * S, H * 0.23f);
	const float CrossOuterClear = FMath::Max(250.f * S, H * 0.36f);

	constexpr int32 GridU = 18;
	constexpr int32 GridV = 10;
	const bool bWarp = Visor.IsActive();

	ScratchIridescenceTris.Reset(GridU * GridV * 2);

	auto SampleVert = [&](float U01, float V01, FVector2D& OutPos, FLinearColor& OutCol)
	{
		const float LU = (U01 * 2.f - 1.f) * HalfLen;
		const float LV = (V01 * 2.f - 1.f) * HalfThick;
		const FVector2D Raw = PatchCenter + RotTan * LU + RotRad * LV;
		OutPos = bWarp ? Visor.Map(Raw) : Raw;

		// 1. 严格远离鼠标准星与中心速度球（中心大片区域完全归零）
		const float DistToCross = float(FVector2D::Distance(OutPos, FVector2D(CX, CY)));
		const float CrossClear = SmoothRange(CrossInnerClear, CrossOuterClear, DistToCross);

		// 2. 柔和避让屏幕最边缘、底部 HUD 栏（血条/6DOF/弹匣）与右上角星图雷达
		const float NX = float(OutPos.X / FMath::Max(1.f, W));
		const float NY = float(OutPos.Y / FMath::Max(1.f, H));
		const float EdgeSafe = SmoothRange(0.015f, 0.075f, NX) * SmoothRange(0.015f, 0.075f, 1.f - NX)
			* SmoothRange(0.015f, 0.085f, NY) * (1.f - SmoothRange(0.70f, 0.86f, NY));
		const float DistToRadar = float(FVector2D::Distance(OutPos, RadarCenter));
		const float RadarSafe = SmoothRange(RadarR * 1.05f, RadarR * 1.48f, DistToRadar);

		// SE_BLEND_Additive 不乘 Alpha，强度直接写入 RGB
		const float Weight = BaseGain * CrossClear * EdgeSafe * RadarSafe;
		OutCol = FLinearColor(Weight, Weight, Weight, 1.f);
	};

	// 预计算 (GridU+1)x(GridV+1) = 209 个共享网格顶点，替代原先 4x18x10 = 720 次重复求值（3.44x 提速）
	constexpr int32 VertW = GridU + 1;
	constexpr int32 VertH = GridV + 1;
	FVector2D GridPos[VertW * VertH];
	FLinearColor GridCol[VertW * VertH];
	for (int32 IV = 0; IV < VertH; ++IV)
	{
		const float V01 = float(IV) / float(GridV);
		for (int32 IU = 0; IU < VertW; ++IU)
		{
			const float U01 = float(IU) / float(GridU);
			const int32 Idx = IV * VertW + IU;
			SampleVert(U01, V01, GridPos[Idx], GridCol[Idx]);
		}
	}

	for (int32 IV = 0; IV < GridV; ++IV)
	{
		const float V0 = float(IV) / float(GridV);
		const float V1 = float(IV + 1) / float(GridV);
		for (int32 IU = 0; IU < GridU; ++IU)
		{
			const float U0 = float(IU) / float(GridU);
			const float U1 = float(IU + 1) / float(GridU);
			const int32 I00 = IV * VertW + IU;
			const int32 I10 = I00 + 1;
			const int32 I01 = (IV + 1) * VertW + IU;
			const int32 I11 = I01 + 1;

			FCanvasUVTri T0;
			T0.V0_Pos = GridPos[I00]; T0.V0_UV = FVector2D(U0, V0); T0.V0_Color = GridCol[I00];
			T0.V1_Pos = GridPos[I10]; T0.V1_UV = FVector2D(U1, V0); T0.V1_Color = GridCol[I10];
			T0.V2_Pos = GridPos[I11]; T0.V2_UV = FVector2D(U1, V1); T0.V2_Color = GridCol[I11];
			FCanvasUVTri T1;
			T1.V0_Pos = GridPos[I00]; T1.V0_UV = FVector2D(U0, V0); T1.V0_Color = GridCol[I00];
			T1.V1_Pos = GridPos[I11]; T1.V1_UV = FVector2D(U1, V1); T1.V1_Color = GridCol[I11];
			T1.V2_Pos = GridPos[I01]; T1.V2_UV = FVector2D(U0, V1); T1.V2_Color = GridCol[I01];
			ScratchIridescenceTris.Add(T0);
			ScratchIridescenceTris.Add(T1);
		}
	}

	FlushVisorBatch();
	FCanvasTriangleItem Item(ScratchIridescenceTris, FilmTex->GetResource());
	Item.BlendMode = SE_BLEND_Additive;
	Canvas->DrawItem(Item);
}

void AOrbitalHUD::DrawVisorFrame(const AOrbitalStageActor* Stage, const FOrbitalBodyRuntime* OasisBody, const AOrbitalCharacter* Hero, float W, float H, float S)
{
	FlushVisorBatch();
	// 柔和三次缓出面罩边缘暗角（无生硬竖带接缝，不走曲面映射）
	DrawSoftVisorVignette(Canvas, W, H, S, ScratchVignetteTris);

	// 受光照驱动的薄膜彩虹干涉（隐形女力场式极克制透明色散，不遮挡中央视野）
	DrawVisorIridescence(Stage, OasisBody, Hero, W, H, S);

	// 极克制的曲面侧缘微光发丝（中段完全透明，仅在四个弯曲角处隐约勾勒出头盔面罩玻璃弧面）
	FERVisorPainter VP = MakeVisorPainter();
	const FLinearColor EdgeZero(OrbWhite.R, OrbWhite.G, OrbWhite.B, 0.f);
	const FLinearColor EdgeHint(OrbWhite.R, OrbWhite.G, OrbWhite.B, 0.14f);
	const float RimX = 22.f * S;
	const float RimY0 = 88.f * S;
	const float RimY1 = H - 88.f * S;
	const float MidY = H * 0.5f;
	ScratchFrameCols.Reset(5);
	ScratchFrameCols.Add(EdgeZero);
	ScratchFrameCols.Add(EdgeHint);
	ScratchFrameCols.Add(EdgeZero);
	ScratchFrameCols.Add(EdgeHint);
	ScratchFrameCols.Add(EdgeZero);
	for (float SideX : { RimX, W - RimX })
	{
		ScratchFramePts.Reset(5);
		ScratchFramePts.Emplace(SideX, RimY0);
		ScratchFramePts.Emplace(SideX, FMath::Lerp(RimY0, MidY, 0.55f));
		ScratchFramePts.Emplace(SideX, MidY);
		ScratchFramePts.Emplace(SideX, FMath::Lerp(MidY, RimY1, 0.45f));
		ScratchFramePts.Emplace(SideX, RimY1);
		VP.PolylineGradient(ScratchFramePts, ScratchFrameCols, 1.0f * S, false, false);
	}
}

void AOrbitalHUD::UpdateAngularVelocity(const AOrbitalCharacter* Hero, float DeltaSeconds)
{
	UWorld* World = GetWorld();
	if (!Hero || !World)
	{
		return;
	}
	const FQuat Q = Hero->GetViewQuat();
	const double Now = World->GetTimeSeconds();
	if (!bHasPrevView)
	{
		SmoothedAngVel = FVector::ZeroVector;
	}
	else if (Now > PrevViewTime)
	{
		FQuat Delta = (Q * PrevViewQuat.Inverse()).GetNormalized();
		FVector Axis = FVector::ForwardVector;
		float Angle = 0.f;
		Delta.ToAxisAndAngle(Axis, Angle);
		if (Angle > PI)
		{
			Angle -= 2.f * PI;
		}
		const double Dt = FMath::Max(Now - PrevViewTime, 1e-4);
		const FVector WorldRate = Axis * (FMath::RadiansToDegrees(Angle) / float(Dt));
		const FVector LocalRate = Q.UnrotateVector(WorldRate);
		SmoothedAngVel = FMath::VInterpTo(SmoothedAngVel, LocalRate, FMath::Max(DeltaSeconds, 0.f), 10.f);
	}
	PrevViewQuat = Q;
	PrevViewTime = Now;
	bHasPrevView = true;
}

void AOrbitalHUD::DrawDriftBall(const FVector& LocalVelocity, float CX, float CY, float S)
{
	const float U = S * GetChromeScale();
	FERVisorPainter VP = MakeVisorPainter();
	const float R = 46.f * U;

	// 高清抗锯齿速度球外环 + 四向极细内刻度（自解释横向漂移象限）
	VP.Arc(FVector2D(CX, CY), R, 0.f, 360.f, FLinearColor(OrbWhite.R, OrbWhite.G, OrbWhite.B, 0.20f), 1.0f * U, 84, false);
	for (int32 K = 0; K < 4; ++K)
	{
		const float Ang = float(K) * HALF_PI;
		const FVector2D Dir(FMath::Cos(Ang), FMath::Sin(Ang));
		VP.Line(FVector2D(CX, CY) + Dir * (R - 3.5f * U), FVector2D(CX, CY) + Dir * R,
			FLinearColor(OrbWhite.R, OrbWhite.G, OrbWhite.B, 0.30f), 1.0f * U, false);
	}

	// 横向漂移点：机体系 右(Y)/上(Z) 分量，落在环内
	FVector2D Off(LocalVelocity.Y / OrbLinearFullScaleCm, -LocalVelocity.Z / OrbLinearFullScaleCm);
	const float Mag = Off.Size();
	if (Mag > 1.f)
	{
		Off /= Mag;
	}
	const FVector2D Dot = FVector2D(CX, CY) + Off * R;
	const FLinearColor DotCol = (Mag > 0.02f) ? OrbWhite : OrbWhiteGhost;
	if (Mag > 0.02f)
	{
		VP.Line(FVector2D(CX, CY), Dot, FLinearColor(OrbWhite.R, OrbWhite.G, OrbWhite.B, 0.44f), 1.1f * U, false);
	}
	VP.Diamond(Dot, 4.2f * U, DotCol, 1.f, true, true);
}

void AOrbitalHUD::DrawSixDofCluster(const AOrbitalCharacter* Hero, const FVector& LocalVelocity, float W, float H, float S)
{
	// 底部中央 6DOF 簇缩小 25%（1.5 * 0.75 = 1.125），去掉速度数字与 [T]/[V] 按键标识
	const float U = S * GetChromeScale() * 0.75f;
	FERVisorPainter VP = MakeVisorPainter();
	const float CX = W * 0.5f;

	const float GaugeW = 104.f * U;
	const float Gap = 26.f * U;
	const float FuelY  = H - 64.f * S;
	const float RowLin = FuelY - 26.f * U;
	const float RowAng = RowLin - 32.f * U;

	const FVector Thrust = Hero->GetLocalThrustAxes();
	const bool bBrake = Hero->IsRetroBrakeActive();
	const bool bBurn = Hero->IsBoostActive() || Hero->IsThrusterActive();

	// ---- 转动三轴（银灰弧）：俯仰 / 偏航 / 滚转 + 极简几何轴标 ----
	{
		const float ArcR = 88.f * U;
		const float HalfSweep = 22.f;
		const float Angles[3] = { SmoothedAngVel.Y, SmoothedAngVel.Z, SmoothedAngVel.X };
		for (int32 K = 0; K < 3; ++K)
		{
			const float GX = CX + float(K - 1) * (GaugeW + Gap);
			const FVector2D C(GX, RowAng + ArcR);
			VP.Arc(C, ArcR, -90.f - HalfSweep, -90.f + HalfSweep, OrbSilverGhost, 1.2f * U, 28, false);
			VP.Line(C + FVector2D(0.f, -ArcR - 3.5f * U), C + FVector2D(0.f, -ArcR + 3.5f * U), OrbSilverGhost, 1.1f * U, false);
			const float V = FMath::Clamp(Angles[K] / OrbAngularFullScaleDeg, -1.f, 1.f);
			if (FMath::Abs(V) > 0.03f)
			{
				VP.Arc(C, ArcR, -90.f, -90.f + V * HalfSweep, OrbSilver, 2.8f * U, 24, true);
			}

			// 纯图形轴向微标（零文字，直观区分俯仰 / 偏航 / 滚转）
			const FVector2D GlyphC(GX, RowAng - 10.f * U);
			const FLinearColor GCol(OrbSilver.R, OrbSilver.G, OrbSilver.B, 0.56f);
			if (K == 0)
			{
				VP.Line(GlyphC + FVector2D(0.f, -3.5f * U), GlyphC + FVector2D(0.f, 3.5f * U), GCol, 1.1f * U, false);
			}
			else if (K == 1)
			{
				VP.Line(GlyphC + FVector2D(-4.f * U, 0.f), GlyphC + FVector2D(4.f * U, 0.f), GCol, 1.1f * U, false);
			}
			else
			{
				VP.Arc(GlyphC, 3.8f * U, -140.f, 110.f, GCol, 1.1f * U, 14, false);
			}
		}
	}

	// ---- 平移三轴（白/灰刻度）：前后 / 左右 / 上下 ----
	{
		const float AxisVals[3] = { LocalVelocity.X, LocalVelocity.Y, LocalVelocity.Z };
		for (int32 K = 0; K < 3; ++K)
		{
			const float GX = CX + float(K - 1) * (GaugeW + Gap);
			const float HalfW = GaugeW * 0.5f;
			VP.Line(FVector2D(GX - HalfW, RowLin), FVector2D(GX + HalfW, RowLin),
				FLinearColor(OrbWhite.R, OrbWhite.G, OrbWhite.B, 0.28f), 1.1f * U, false);
			VP.Line(FVector2D(GX, RowLin - 4.5f * U), FVector2D(GX, RowLin + 4.5f * U), OrbWhiteDim, 1.1f * U, false);

			const float V = FMath::Clamp(AxisVals[K] / OrbLinearFullScaleCm, -1.f, 1.f);
			if (FMath::Abs(V) > 0.02f)
			{
				const float FillW = FMath::Abs(V) * HalfW;
				const float FillX = (V > 0.f) ? GX : (GX - FillW);
				const bool bAxisBurn = bBurn && FMath::Abs(Thrust[K]) > 0.15f;
				const FLinearColor FillCol = (bBrake || bAxisBurn) ? OrbWhite : OrbSilver;
				VP.Rect(FVector2D(FillX, RowLin - 1.5f * U), FVector2D(FillW, 3.0f * U), FillCol, true);
				const float CapX = (V > 0.f) ? (GX + FillW) : (GX - FillW);
				VP.Rect(FVector2D(CapX - 1.1f * U, RowLin - 4.8f * U), FVector2D(2.2f * U, 9.6f * U), FillCol, true);
			}
		}
	}

	// ---- 燃料发丝条（纯图形，无 [T]/[V] 键帽） ----
	{
		const float FuelHalf = 148.f * U;
		const float FuelH = 3.2f * U;
		const float Fuel = Hero->IsPiloting()
			? (Hero->IsBoostActive() || Hero->IsRetroBrakeActive() ? 1.f
				: .5f * Hero->GetLocalThrustAxes().GetClampedToMaxSize(1.).Size())
			: FMath::Clamp(Hero->GetJetpackFuel(), 0.f, 1.f);

		const float LowFuelPulse = (Fuel < 0.25f) ? (0.58f + 0.42f * FMath::Sin(GetWorld()->GetTimeSeconds() * 8.f)) : 1.f;
		const FLinearColor FuelCol(OrbWhite.R, OrbWhite.G, OrbWhite.B, LowFuelPulse);
		VP.Rect(FVector2D(CX - FuelHalf, FuelY - FuelH * 0.5f), FVector2D(FuelHalf * 2.f, FuelH), OrbBarInk, true);
		if (Fuel > 0.002f)
		{
			VP.Rect(FVector2D(CX - FuelHalf, FuelY - FuelH * 0.5f), FVector2D(FuelHalf * 2.f * Fuel, FuelH), FuelCol, false);
		}
		VP.BoxOutline(FVector2D(CX - FuelHalf, FuelY - FuelH * 0.5f), FVector2D(FuelHalf * 2.f, FuelH), FLinearColor(OrbWhite.R, OrbWhite.G, OrbWhite.B, 0.22f), 1.0f * U, false);
		VP.Diamond(FVector2D(CX - FuelHalf - 10.f * U, FuelY), 3.8f * U, FuelCol, 1.2f * U, true, true);
	}
}

void AOrbitalHUD::DrawGravityCaptureTitle(const AOrbitalCharacter* Hero, float W, float H, float S)
{
	UWorld* World = GetWorld();
	if (!Canvas || !World || !Hero)
	{
		return;
	}

	if (ObservedCaptureHero.Get() != Hero)
	{
		ObservedCaptureHero = Hero;
		SeenGravityCaptureSerial = Hero->GetGravityCaptureSerial();
		ActiveGravityTitle.Reset();
		GravityTitleStartTime = -100.0;
	}

	const uint32 CurrSerial = Hero->GetGravityCaptureSerial();
	if (CurrSerial != SeenGravityCaptureSerial)
	{
		SeenGravityCaptureSerial = CurrSerial;
		const FString& NewLabel = Hero->GetLastCapturedBodyLabel();
		if (!NewLabel.IsEmpty())
		{
			ActiveGravityTitle = NewLabel;
			GravityTitleStartTime = World->GetTimeSeconds();
		}
	}

	if (ActiveGravityTitle.IsEmpty())
	{
		return;
	}

	constexpr float FadeInSec = 0.35f;
	constexpr float HoldEndSec = 2.40f;
	constexpr float TotalSec = 4.20f;
	const float Elapsed = float(World->GetTimeSeconds() - GravityTitleStartTime);
	if (Elapsed < 0.f || Elapsed >= TotalSec)
	{
		ActiveGravityTitle.Reset();
		return;
	}

	float Alpha = 1.f;
	if (Elapsed < FadeInSec)
	{
		const float T = Elapsed / FadeInSec;
		const float Inv = 1.f - T;
		Alpha = 1.f - Inv * Inv * Inv;
	}
	else if (Elapsed >= HoldEndSec)
	{
		Alpha = 1.f - SmoothRange(HoldEndSec, TotalSec, Elapsed);
	}
	if (Alpha <= 0.002f)
	{
		return;
	}

	FlushVisorBatch();
	FVisorBypassScope Scope(this);

	const float CX = W * 0.5f;
	const float TitleCenterY = H * 0.31f;
	const float MaxTitleW = W * 0.90f;

	constexpr int32 Tracking = 160;
	// Render glyphs at up to 160pt to stay friendly to Slate's font atlas, then scale smoothly via Item.Scale.
	float TargetFontPt = FMath::Max(56.f, 236.f * S * 0.75f);
	const int32 AtlasFontPt = FMath::Clamp(FMath::RoundToInt(TargetFontPt), 28, 160);
	FSlateFontInfo FontInfo = ERUI::FontBold(AtlasFontPt, Tracking);
	const FVector2D BaseTextSize = MeasureTextSize(ActiveGravityTitle, FontInfo);
	float RenderScale = TargetFontPt / float(AtlasFontPt);
	if (BaseTextSize.X * RenderScale > MaxTitleW && BaseTextSize.X > 1.f)
	{
		RenderScale = MaxTitleW / float(BaseTextSize.X);
		TargetFontPt = float(AtlasFontPt) * RenderScale;
	}
	const FVector2D TextSize = BaseTextSize * RenderScale;

	const FVector2D DrawPos(
		FMath::RoundToFloat(CX - TextSize.X * 0.5f),
		FMath::RoundToFloat(TitleCenterY - TextSize.Y * 0.5f));
	const FLinearColor TextColor(OrbWhite.R, OrbWhite.G, OrbWhite.B, Alpha);
	const FLinearColor ShadowColor(0.f, 0.f, 0.f, 0.90f * Alpha);
	const FVector2D ShadowOff(
		FMath::Clamp(TargetFontPt * 0.055f, 4.0f, 16.0f),
		FMath::Clamp(TargetFontPt * 0.075f, 5.0f, 22.0f));

	FCanvasTextItem Item(DrawPos, FText::FromString(ActiveGravityTitle), FontInfo, TextColor);
	Item.Scale = FVector2D(RenderScale, RenderScale);
	Item.EnableShadow(ShadowColor, ShadowOff);
	Canvas->DrawItem(Item);
}

void AOrbitalHUD::DrawLayerPlayingHUD(AERLayerGameModeBase* GM, float W, float H, float S)
{
	if (GM->GetSanctum())
	{
		Super::DrawLayerPlayingHUD(GM, W, H, S);
		if (const AOrbitalCharacter* Hero = PlayerOwner ? Cast<AOrbitalCharacter>(PlayerOwner->GetPawn()) : nullptr)
		{
			DrawGravityCaptureTitle(Hero, W, H, S);
		}
		return;
	}
	UWorld* World = GetWorld();
	AOrbitalGameMode* OrbGM = Cast<AOrbitalGameMode>(GM);
	AOrbitalCharacter* Hero = PlayerOwner ? Cast<AOrbitalCharacter>(PlayerOwner->GetPawn()) : nullptr;
	if (!World || !OrbGM || !Hero) return;

	const float CX = W * 0.5f;
	const float CY = H * 0.5f;
	const bool bZeroG = Hero->IsInZeroG();
	const AOrbitalStageActor* Stage = OrbGM->GetStageActor();
	const FOrbitalBodyRuntime* OasisBody = Stage ? Stage->FindBodyByKind(EOrbitalBodyKind::BarrelStation) : nullptr;

	// 0. 面罩边框（柔和边缘暗角 + 受光照薄膜彩虹 + 侧缘微光）
	DrawVisorFrame(Stage, OasisBody, Hero, W, H, S);

	// 6DOF 遥测数据：相对锁定目标（深空）或当前参考系的速度
	const FVector RawVel = Hero->GetVelocity();
	const bool bTargetRelVel = bZeroG && Hero->GetReferenceBodyIndex() == INDEX_NONE && Hero->GetLockedTargetIndex() != INDEX_NONE;
	const FVector Vel = bTargetRelVel ? (RawVel - Hero->GetLockedTargetVelocity()) : RawVel;
	const float SpeedCm = Vel.Size();
	const FVector LocalVel = Hero->GetViewQuat().UnrotateVector(Vel);
	UpdateAngularVelocity(Hero, World->GetDeltaSeconds());

	// 1. 世界空间标记：必须 bypass 面罩映射，否则会与真实世界位置错位
	{
		FVisorBypassScope Scope(this);

		// Minimalist geometric beacon + [G] bomb keycap for Caldera's intact borehole (zero prose).
		if (Stage)
		{
			if (const UOrbitalCalderaFractureComponent* Frac = Stage->GetCalderaFracture())
			{
				const ECalderaFractureState FState = Frac->GetState();
				if (FState == ECalderaFractureState::Intact || FState == ECalderaFractureState::Detonating)
				{
					const FVector VentWorld = Frac->GetVentMouthWorldLocation();
					const float DistToVent = FVector::Dist(Hero->GetActorLocation(), VentWorld);
					if (DistToVent <= 120000.f || Hero->GetReferenceBodyIndex() == 0)
					{
						const FVector VentProj = Canvas->Project(VentWorld);
						if (VentProj.Z > 0.f && VentProj.X > 16.f && VentProj.X < W - 16.f && VentProj.Y > 16.f && VentProj.Y < H - 16.f)
						{
							const float Pulse = (FState == ECalderaFractureState::Detonating)
								? (1.0f + 0.45f * FMath::Sin(Frac->GetStateProgress() * UE_TWO_PI * 6.0f))
								: 1.0f;
							const FLinearColor VCol(1.0f, 0.50f, 0.08f, 0.92f);
							DrawDiamond(VentProj.X, VentProj.Y, 10.f * S * Pulse, S, VCol, 1.5f * S, false);
							DrawDiamond(VentProj.X, VentProj.Y, 5.f * S, S, VCol, 1.2f * S, FState == ECalderaFractureState::Detonating);
							// Downward chevron pointing into the borehole
							DrawShadowLine(VentProj.X - 6.f * S, VentProj.Y - 16.f * S, VentProj.X, VentProj.Y - 10.f * S, S, VCol, 1.4f * S);
							DrawShadowLine(VentProj.X + 6.f * S, VentProj.Y - 16.f * S, VentProj.X, VentProj.Y - 10.f * S, S, VCol, 1.4f * S);
						}
					}

					if (FState == ECalderaFractureState::Intact && !Hero->IsPiloting() && Frac->IsNearVentForPrompt(Hero->GetActorLocation()))
					{
						const float Y = CY + 60.f * S;
						const FLinearColor BombCol(1.0f, 0.50f, 0.08f, 1.0f);
						// Minimalist bomb diamond + downward drop chevron
						DrawDiamond(CX, Y - 14.f * S, 6.5f * S, S, BombCol, 1.6f * S, false);
						DrawShadowLine(CX, Y - 5.f * S, CX, Y + 5.f * S, S, BombCol, 1.5f * S);
						DrawShadowLine(CX - 4.5f * S, Y + 1.f * S, CX, Y + 5.5f * S, S, BombCol, 1.5f * S);
						DrawShadowLine(CX + 4.5f * S, Y + 1.f * S, CX, Y + 5.5f * S, S, BombCol, 1.5f * S);
						DrawBoxOutline(CX - 12.f * S, Y + 11.f * S, 24.f * S, 24.f * S, S, OrbWhite, 1.4f * S);
						DrawResonantText(TEXT("G"), CX, Y + 13.f * S, 15.f, S, OrbWhite, true);
					}
				}
			}
		}

		// Minimalist [F] keycap + diamond spider emblem when beside the Reliquary entrance wake cube.
		bool bDrewCenterInteractF = false;
		if (Stage && !Hero->IsPiloting() && Stage->CanWakeReliquaryBoss())
		{
			bDrewCenterInteractF = true;
			const float Y = CY + 60.f * S;
			DrawDiamond(CX, Y - 6.f * S, 8.f * S, S, FLinearColor(1.f, .52f, .10f), 1.6f * S, false);
			for (float Side : {-1.f, 1.f})
			{
				for (float Off : {-5.f, 0.f, 5.f})
				{
					DrawShadowLine(CX + Side * 7.f * S, Y - 6.f * S + Off * S * .55f,
						CX + Side * 18.f * S, Y - 6.f * S + Off * S * 1.45f, S, OrbWhite, 1.5f * S);
				}
			}
			DrawBoxOutline(CX - 12.f * S, Y + 11.f * S, 24.f * S, 24.f * S, S, OrbWhite, 1.4f * S);
			DrawResonantText(TEXT("F"), CX, Y + 13.f * S, 15.f, S, OrbWhite, true);
		}

		// Minimalist [F] keycap + diamond pillar emblem when beside an interactable Oasis Energy Pillar.
		if (Stage && !Hero->IsPiloting() && !bDrewCenterInteractF)
		{
			if (const AOrbitalEnergyPillar* Pillar = Stage->GetOasisTrial().FindInteractablePillar(*Hero))
			{
				bDrewCenterInteractF = true;
				const bool bBossReactivate = (Pillar->GetPillarState() == EOasisPillarState::BossDeactivated);
				const FLinearColor PCol = bBossReactivate
					? FLinearColor(1.f, 0.80f, 0.24f)
					: FLinearColor(0.92f, 0.97f, 1.0f);
				const float Y = CY + 60.f * S;
				DrawShadowLine(CX, Y - 15.f * S, CX, Y + 1.f * S, S, PCol, 3.0f * S);
				DrawShadowLine(CX - 5.f * S, Y + 1.f * S, CX + 5.f * S, Y + 1.f * S, S, PCol, 2.0f * S);
				DrawDiamond(CX, Y - 21.f * S, 5.5f * S, S, PCol, 1.5f * S, bBossReactivate);
				DrawBoxOutline(CX - 12.f * S, Y + 11.f * S, 24.f * S, 24.f * S, S, OrbWhite, 1.4f * S);
				DrawResonantText(TEXT("F"), CX, Y + 13.f * S, 15.f, S, OrbWhite, true);
			}
		}

		// Minimalist top-center progress bar for an active 15s Oasis pillar defense.
		if (Stage)
		{
			if (const AOrbitalEnergyPillar* DefPillar = Stage->GetOasisTrial().GetActiveDefensePillar())
			{
				const float HoldRatio = DefPillar->GetHoldProgress();
				const float HpRatio = DefPillar->GetIntegrityRatio();
				const float BarW = 280.f * S;
				const float BarH = 6.f * S;
				const float BarX = CX - BarW * 0.5f;
				const float BarY = 48.f * S;
				const FLinearColor HoldCol = FMath::Lerp(FLinearColor(0.90f, 0.96f, 1.0f), FLinearColor(1.0f, 0.80f, 0.24f), HoldRatio);
				const FLinearColor HpCol = (HpRatio < 0.35f) ? FLinearColor(1.f, 0.28f, 0.16f) : OrbWhite;
				DrawVisorRect(FLinearColor(0.f, 0.f, 0.f, 0.58f), BarX - 2.f * S, BarY - 2.f * S, BarW + 4.f * S, BarH + 12.f * S);
				DrawVisorRect(HoldCol, BarX, BarY, BarW * HoldRatio, BarH);
				DrawVisorRect(HpCol, BarX, BarY + BarH + 3.f * S, BarW * HpRatio, 3.f * S);
				DrawBoxOutline(BarX - 2.f * S, BarY - 2.f * S, BarW + 4.f * S, BarH + 12.f * S, S, OrbWhite, 1.1f * S);
				const float RemainSec = FMath::Max(0.f, OrbitalOasisLayout::PillarHoldDuration - DefPillar->GetHoldElapsed());
				DrawResonantText(FString::Printf(TEXT("%.1f"), RemainSec), CX, BarY - 20.f * S, 13.f, S, HoldCol, true);
			}
		}

		// Minimalist top-center geometric HP bar + 6 shield-pillar pips for the Oasis Orrery Boss.
		if (Stage)
		{
			if (const AOrbitalOasisBoss* OasisBoss = Stage->GetOasisTrial().GetBoss(); OasisBoss && OasisBoss->IsEnemyEngaged())
			{
				const float Ratio = FMath::Clamp(OasisBoss->GetBossHP() / FMath::Max(1.f, OasisBoss->GetBossMaxHP()), 0.f, 1.f);
				const bool bLocked = OasisBoss->IsShieldLocked();
				const int32 ShieldLeft = OasisBoss->GetShieldedPillarCount();
				const float BarW = 360.f * S;
				const float BarH = 7.f * S;
				const float BarX = CX - BarW * 0.5f;
				const float BarY = 48.f * S;
				const FLinearColor BarCol = (bLocked && Ratio <= 0.505f)
					? FLinearColor(0.88f, 0.95f, 1.0f)
					: FLinearColor(1.0f, 0.72f, 0.22f);
				DrawVisorRect(FLinearColor(0.f, 0.f, 0.f, 0.58f), BarX - 2.f * S, BarY - 2.f * S, BarW + 4.f * S, BarH + 4.f * S);
				DrawVisorRect(BarCol, BarX, BarY, BarW * Ratio, BarH);
				DrawBoxOutline(BarX - 2.f * S, BarY - 2.f * S, BarW + 4.f * S, BarH + 4.f * S, S, OrbWhite, 1.2f * S);
				// 50% shield lock threshold notch
				DrawShadowLine(CX, BarY - 3.f * S, CX, BarY + BarH + 3.f * S, S, OrbWhite, 1.6f * S);
				// 6 pillar lock diamond pips (hollow white = still deactivated & shielding, filled gold = reactivated)
				constexpr int32 TotalBossPillars = OrbitalOasisLayout::NumStrips * OrbitalOasisLayout::BossDeactivatedPerStrip;
				for (int32 I = 0; I < TotalBossPillars; ++I)
				{
					const float PipX = CX + (float(I) - 2.5f) * 18.f * S;
					const float PipY = BarY + BarH + 14.f * S;
					const bool bRestored = I < (TotalBossPillars - ShieldLeft);
					const FLinearColor PipCol = bRestored ? FLinearColor(1.f, 0.80f, 0.24f) : FLinearColor(0.92f, 0.97f, 1.0f);
					DrawDiamond(PipX, PipY, 4.6f * S, S, PipCol, 1.3f * S, bRestored);
				}

				const FVector BossProj = Canvas->Project(OasisBoss->GetCoreWorldLocation());
				if (BossProj.Z > 0.f && BossProj.X > 16.f && BossProj.X < W - 16.f && BossProj.Y > 16.f && BossProj.Y < H - 16.f)
				{
					DrawDiamond(BossProj.X, BossProj.Y, 13.f * S, S, BarCol, 1.6f * S, false);
				}
			}
		}

		// World-space beacons for inactive/corrupted Oasis pillars while inside the cylinder.
		if (Stage && OasisBody && Stage->GetOasisTrial().GetPhase() != EOasisTrialPhase::Complete)
		{
			{
				const FVector LocalHero = OasisBody->CurrTransform.InverseTransformPosition(Hero->GetActorLocation());
				const double RadialM = FMath::Sqrt(LocalHero.Y * LocalHero.Y + LocalHero.Z * LocalHero.Z) * 0.01;
				if (FMath::Abs(LocalHero.X) * 0.01 <= UOrbitalMeadowStreamer::ViewerInsideHalfLengthMeters
					&& RadialM <= UOrbitalMeadowStreamer::ViewerInsideRadiusMeters)
				{
					const float Pulse = 0.55f + 0.45f * FMath::Sin(World->GetTimeSeconds() * 6.5f);
					for (const TWeakObjectPtr<AOrbitalEnergyPillar>& WeakPillar : Stage->GetOasisTrial().GetPillars())
					{
						const AOrbitalEnergyPillar* Pillar = WeakPillar.Get();
						if (!IsValid(Pillar)) continue;
						const EOasisPillarState PState = Pillar->GetPillarState();
						if (PState == EOasisPillarState::Active) continue;
						const FVector Apex = Pillar->GetApexWorldLocation();
						const float Dist = FVector::Dist(Apex, Hero->GetActorLocation());
						if (Dist < 1200.f) continue;
						const FVector Proj = Canvas->Project(Apex);
						if (Proj.Z <= 0.f || Proj.X < 24.f || Proj.X > W - 24.f || Proj.Y < 24.f || Proj.Y > H - 24.f) continue;
						const FLinearColor MarkCol = (PState == EOasisPillarState::BossDeactivated)
							? FLinearColor(1.f, 0.42f + 0.40f * Pulse, 0.25f + 0.55f * Pulse, 0.92f)
							: (PState == EOasisPillarState::Activating)
								? FLinearColor(1.f, 0.80f, 0.24f, 0.95f)
								: FLinearColor(0.90f, 0.96f, 1.0f, 0.65f);
						DrawDiamond(Proj.X, Proj.Y, PState == EOasisPillarState::BossDeactivated ? 7.f * S : 4.5f * S, S, MarkCol, 1.3f * S, PState == EOasisPillarState::Activating);
					}
				}
			}
		}

		// Minimalist top-center geometric HP bar + marker while the Reliquary Spider Boss is engaged.
		if (Stage)
		{
			if (const AOrbitalSpiderBoss* Boss = Stage->GetReliquary().GetSpiderBoss(); Boss && Boss->IsEnemyEngaged())
			{
				const float Ratio = FMath::Clamp(Boss->GetHP() / FMath::Max(1.f, Boss->GetMaxHP()), 0.f, 1.f);
				const float BarW = 360.f * S;
				const float BarH = 7.f * S;
				const float BarX = CX - BarW * 0.5f;
				const float BarY = 48.f * S;
				const FLinearColor BarCol = (Boss->GetPhase() >= 2)
					? FLinearColor(1.f, .24f, .16f)
					: FLinearColor(1.f, .56f, .14f);
				DrawVisorRect(FLinearColor(0.f, 0.f, 0.f, 0.58f), BarX - 2.f * S, BarY - 2.f * S, BarW + 4.f * S, BarH + 4.f * S);
				DrawVisorRect(BarCol, BarX, BarY, BarW * Ratio, BarH);
				DrawBoxOutline(BarX - 2.f * S, BarY - 2.f * S, BarW + 4.f * S, BarH + 4.f * S, S, OrbWhite, 1.2f * S);
				DrawDiamond(CX, BarY - 12.f * S, 5.5f * S, S, BarCol, 1.4f * S, true);

				const FVector BossProj = Canvas->Project(Boss->GetOpticWorldLocation());
				if (BossProj.Z > 0.f && BossProj.X > 16.f && BossProj.X < W - 16.f && BossProj.Y > 16.f && BossProj.Y < H - 16.f)
				{
					DrawDiamond(BossProj.X, BossProj.Y, 10.f * S, S, BarCol, 1.5f * S, false);
				}
			}
		}

		// A wing glyph marks the parked seat. Show gear + N/10 before repair, and [F] when ready.
		if (const auto* Ship = OrbGM->GetSkiff(); Ship && !Hero->IsPiloting())
		{
			const bool bRepaired = Ship->IsRepaired();
			const bool bCanBoard = bRepaired && Ship->CanBoard(*Hero);
			const bool bCanRepair = !bRepaired && Ship->CanRepair(*Hero);
			const int32 HaveParts = (!bRepaired && UERInventorySubsystem::Get(this))
				? UERInventorySubsystem::Get(this)->GetItemCount(OrbitalOasisLayout::MechanicalPartItemId)
				: 0;
			const bool bHasEnough = HaveParts >= OrbitalOasisLayout::RepairPartsRequired;
			const bool bReady = bCanBoard || bCanRepair;
			const FVector P = Canvas->Project(Ship->GetActorTransform().TransformPosition(FVector(0,0,201)));
			const float Range = FVector::Distance(Ship->GetActorLocation(), Hero->GetActorLocation());
			if (bReady || (P.Z > 0 && Range < 8500 && Range > 220))
			{
				const float X = bReady ? CX : P.X;
				const float Y = bReady ? CY+60*S : P.Y;
				const FLinearColor WingCol = bRepaired ? OrbWhite : (bHasEnough ? FLinearColor(1.f, 0.80f, 0.24f) : OrbWhiteDim);
				for (float Side : {-1.f,1.f})
				{
					DrawShadowLine(X, Y-6*S, X+Side*19*S, Y+5*S, S, WingCol, 2*S);
					DrawShadowLine(X+Side*19*S, Y+5*S, X+Side*6*S, Y+2*S, S, WingCol, 2*S);
				}
				if (!bRepaired)
				{
					DrawItemIcon(TEXT("Gear"), X - 20.f * S, Y + 22.f * S, 6.5f * S, S, WingCol, true);
					DrawResonantText(FString::Printf(TEXT("%d/%d"), HaveParts, OrbitalOasisLayout::RepairPartsRequired),
						X + 10.f * S, Y + 14.f * S, 13.f, S, WingCol, true);
					if (bCanRepair && bHasEnough)
					{
						bDrewCenterInteractF = true;
						DrawBoxOutline(X - 12 * S, Y + 36 * S, 24 * S, 24 * S, S, FLinearColor(1.f, 0.80f, 0.24f), 1.4f * S);
						DrawResonantText(TEXT("F"), X, Y + 38 * S, 15.f, S, FLinearColor(1.f, 0.80f, 0.24f), true);
					}
				}
				else if (bCanBoard)
				{
					bDrewCenterInteractF = true;
					DrawBoxOutline(X-12*S,Y+11*S,24*S,24*S,S,OrbWhite,1.4f*S);
					DrawResonantText(TEXT("F"), X,Y+13*S,15.f,S,OrbWhite,true);
				}
			}
		}

		// Minimalist [F] keycap for Deadlock-style Oasis laser zipline boarding & drop-off.
		if (Hero->IsRidingZipline())
		{
			const FLinearColor ZipCol(0.88f, 0.96f, 1.0f);
			const float Y = CY + 60.f * S;
			DrawShadowLine(CX - 9.f * S, Y - 12.f * S, CX, Y - 3.f * S, S, ZipCol, 1.8f * S);
			DrawShadowLine(CX + 9.f * S, Y - 12.f * S, CX, Y - 3.f * S, S, ZipCol, 1.8f * S);
			DrawBoxOutline(CX - 12.f * S, Y + 11.f * S, 24.f * S, 24.f * S, S, ZipCol, 1.4f * S);
			DrawResonantText(TEXT("F"), CX, Y + 13.f * S, 15.f, S, ZipCol, true);
		}
		else if (Stage && !Hero->IsPiloting() && !bDrewCenterInteractF)
		{
			FOrbitalZiplineHit ZipHit;
			if (Stage->FindAimedZipline(*Hero, ZipHit))
			{
				const FLinearColor ZipCol(0.86f, 0.96f, 1.0f);
				const FVector Proj = Canvas->Project(ZipHit.WorldPoint);
				if (Proj.Z > 0.f && Proj.X > 16.f && Proj.X < W - 16.f && Proj.Y > 16.f && Proj.Y < H - 16.f)
				{
					DrawDiamond(Proj.X, Proj.Y, 9.f * S, S, ZipCol, 1.5f * S, false);
					if (const UOrbitalPillarLinks* Net = ZipHit.Network.Get())
					{
						const FVector WorldDir = Net->GetComponentTransform().TransformVectorNoScale(ZipHit.ChosenTravelDirLocal).GetSafeNormal();
						const FVector AheadProj = Canvas->Project(ZipHit.WorldPoint + WorldDir * 550.f);
						if (AheadProj.Z > 0.f)
						{
							const FVector2D Delta(AheadProj.X - Proj.X, AheadProj.Y - Proj.Y);
							const float Len = Delta.Size();
							if (Len > 4.f)
							{
								const FVector2D Dir = Delta / Len;
								const FVector2D Perp(-Dir.Y, Dir.X);
								const FVector2D Tip(Proj.X + Dir.X * 26.f * S, Proj.Y + Dir.Y * 26.f * S);
								DrawShadowLine(Proj.X + Dir.X * 10.f * S, Proj.Y + Dir.Y * 10.f * S, Tip.X, Tip.Y, S, ZipCol, 1.6f * S);
								DrawShadowLine(Tip.X, Tip.Y, Tip.X - Dir.X * 6.f * S + Perp.X * 4.5f * S, Tip.Y - Dir.Y * 6.f * S + Perp.Y * 4.5f * S, S, ZipCol, 1.5f * S);
								DrawShadowLine(Tip.X, Tip.Y, Tip.X - Dir.X * 6.f * S - Perp.X * 4.5f * S, Tip.Y - Dir.Y * 6.f * S - Perp.Y * 4.5f * S, S, ZipCol, 1.5f * S);
							}
						}
					}
				}
				const float Y = CY + 60.f * S;
				DrawShadowLine(CX - 14.f * S, Y - 7.f * S, CX + 14.f * S, Y - 7.f * S, S, ZipCol, 1.8f * S);
				DrawShadowLine(CX - 4.f * S, Y - 12.f * S, CX + 4.f * S, Y - 7.f * S, S, ZipCol, 1.5f * S);
				DrawShadowLine(CX - 4.f * S, Y - 2.f * S, CX + 4.f * S, Y - 7.f * S, S, ZipCol, 1.5f * S);
				DrawBoxOutline(CX - 12.f * S, Y + 11.f * S, 24.f * S, 24.f * S, S, ZipCol, 1.4f * S);
				DrawResonantText(TEXT("F"), CX, Y + 13.f * S, 15.f, S, ZipCol, true);
			}
		}

		// Zero-G Prograde (O) & Retrograde (X) velocity vector markers
		const UOrbitalMovementComponent* MoveComp = Hero->GetOrbitalMovement();
		const bool bShowVelMarkers = (bZeroG && SpeedCm > 35.f) || (!bZeroG && MoveComp && MoveComp->IsFalling() && SpeedCm > 250.f);
		if (bShowVelMarkers)
		{
			if (const UCameraComponent* Cam = Hero->GetFirstPersonCameraComponent())
			{
				const FVector CamLoc = Cam->GetComponentLocation();
				const FVector VelDir = Vel / SpeedCm;

				auto TryDrawMarker = [&](const FVector& WorldDir, bool bPrograde)
				{
					const FVector Proj = Canvas->Project(CamLoc + WorldDir * 5000.f);
					if (Proj.Z <= 0.f || Proj.X < 20.f || Proj.X > W - 20.f || Proj.Y < 20.f || Proj.Y > H - 20.f)
					{
						return;
					}
					const FLinearColor Col = bPrograde ? OrbWhite : OrbWhiteDim;
					const float R = 10.f * S;
					DrawBoxOutline(Proj.X - R, Proj.Y - R, R * 2.f, R * 2.f, S, Col, 1.5f * S);
					if (!bPrograde)
					{
						DrawShadowLine(Proj.X - R, Proj.Y - R, Proj.X + R, Proj.Y + R, S, Col, 1.5f * S);
						DrawShadowLine(Proj.X + R, Proj.Y - R, Proj.X - R, Proj.Y + R, S, Col, 1.5f * S);
					}
				};

				TryDrawMarker(VelDir, true);
				TryDrawMarker(-VelDir, false);
			}
		}

		// Flight navigation only. A suit in zero G can still have a locked target.
		if (Hero->IsPiloting() && Stage && Hero->GetFirstPersonCameraComponent())
		{
			const FVector HeroLoc = Hero->GetActorLocation();
			const FTransform CamView = Hero->GetFirstPersonCameraComponent()->GetComponentTransform();
			const int32 LockedIdx = Hero->GetLockedTargetIndex();

			auto DrawBrackets = [&](float X, float Y, float HalfSize, float ArmLen, float Thick)
			{
				for (int32 SX : {-1, 1})
				{
					for (int32 SY : {-1, 1})
					{
						const float PX = X + SX * HalfSize;
						const float PY = Y + SY * HalfSize;
						DrawShadowLine(PX, PY, PX - SX * ArmLen, PY, S, OrbWhite, Thick);
						DrawShadowLine(PX, PY, PX, PY - SY * ArmLen, S, OrbWhite, Thick);
					}
				}
			};

			auto DrawCelestialWaypoint = [&](int32 BodyIdx, const FVector& BodyPos, const FVector& BodyVel, const FLinearColor& Col, float MinHideDist)
			{
				const float DistCm = FVector::Dist(HeroLoc, BodyPos);
				const bool bIsLocked = (LockedIdx == BodyIdx);
				if (!bIsLocked && Hero->GetReferenceBodyIndex() == BodyIdx && MinHideDist > 0.f) return;
				if (!bIsLocked && !bZeroG && DistCm < MinHideDist) return;

				const FVector Local = CamView.InverseTransformPositionNoScale(BodyPos);
				const FVector Proj = Canvas->Project(BodyPos);

				if (Proj.Z > 0.f && Local.X > 0.f && Proj.X > 36.f && Proj.X < W - 36.f && Proj.Y > 36.f && Proj.Y < H - 36.f)
				{
					const float D = bIsLocked ? 14.f * S : 6.f * S;
					if (bIsLocked)
					{
						DrawBrackets(Proj.X, Proj.Y, D, 6.f * S, 1.8f * S);
						const FVector ToTarget = (BodyPos - HeroLoc).GetSafeNormal();
						const float ClosingSpeedCm = FVector::DotProduct(Hero->GetProjectileInertialVelocity() + RawVel - BodyVel, ToTarget);
						const FString DistStr = FormatSpaceDistance(DistCm);
						const FString SpeedStr = FString::Printf(TEXT("%+.1f m/s"), -ClosingSpeedCm * 0.01f);
						DrawResonantText(DistStr, Proj.X, Proj.Y + D + 4.f * S, 12.f, S, Col, true);
						DrawResonantText(SpeedStr, Proj.X, Proj.Y + D + 19.f * S, 11.f, S,
							ClosingSpeedCm > 80.f ? OrbWhite : OrbWhiteDim, true);
					}
					else
					{
						DrawDiamond(Proj.X, Proj.Y, D, S, Col, 1.4f * S, false, true);
						DrawResonantText(FormatSpaceDistance(DistCm), Proj.X, Proj.Y + D + 3.f * S, 11.f, S, Col, true);
					}
				}
				else if (bIsLocked)
				{
					FVector2D Dir(Local.Y, -Local.Z);
					if (!Dir.Normalize()) Dir = FVector2D(1.f, 0.f);
					const FVector2D Tip = FVector2D(CX, CY) + Dir * (H * 0.34f);
					const FVector2D Tail = Tip - Dir * (14.f * S);
					const FVector2D Wing = FVector2D(-Dir.Y, Dir.X) * (8.f * S);
					DrawShadowLine(Tip.X, Tip.Y, Tail.X + Wing.X, Tail.Y + Wing.Y, S, Col, 2.5f * S);
					DrawShadowLine(Tip.X, Tip.Y, Tail.X - Wing.X, Tail.Y - Wing.Y, S, Col, 2.5f * S);
					DrawResonantText(FormatSpaceDistance(DistCm), Tip.X, Tip.Y + 14.f * S, 12.f, S, Col, true);
				}
			};

			const TArray<FOrbitalBodyRuntime>& Bodies = Stage->GetBodies();
			for (int32 I = 0; I < Bodies.Num(); ++I)
			{
				const FOrbitalBodyRuntime& Body = Bodies[I];
				if (Body.BodyKind == EOrbitalBodyKind::Reliquary)
				{
					const FVector P = Body.CurrTransform.InverseTransformPosition(HeroLoc);
					if (FOrbitalReliquary::IsInsideCore(P)) continue;
					const bool bInRing = P.GetAbsMax() < FOrbitalReliquary::Half;
					// Inside the ring trench outside the entrance bay, guide straight back to the entrance threshold.
					// Outside the cube, mark the approach until the pilot faces the open side.
					FVector Port = FOrbitalReliquary::Approach();
					if (bInRing)
					{
						if (P.X < FOrbitalReliquary::BulkheadX && FMath::Abs(P.Y) < FOrbitalReliquary::BayHalf) continue;
						Port = FOrbitalReliquary::EntranceThreshold();
					}
					else if (P.X >= Port.X) Port.X -= 16000.;
					DrawCelestialWaypoint(I, Body.CurrTransform.TransformPosition(Port), Body.LinearVelocity, OrbWhite, 0.f);
					continue;
				}
				DrawCelestialWaypoint(I, Body.CurrTransform.GetLocation(), Body.LinearVelocity, OrbWhite, 2400.f);
			}
			if (const AOrbitalSunActor* Sun = Stage->GetSunActor())
			{
				DrawCelestialWaypoint(Bodies.Num(), Sun->GetActorLocation(), FVector::ZeroVector, OrbWhite, Sun->GravityOuterRadius);
			}
		}

		// Track nearest remaining target core
		if (OrbGM->IsCampaign() && Stage && Hero->GetFirstPersonCameraComponent())
		{
			const FTransform View = Hero->GetFirstPersonCameraComponent()->GetComponentTransform();
			const AOrbitalTargetCore* Nearest = nullptr;
			double Best = TNumericLimits<double>::Max();
			for (const auto& Core : Stage->GetTargets())
			{
				if (!Core || Core->IsShattered()) continue;
				const double Distance = FVector::Dist(Core->GetActorLocation(), View.GetLocation());
				if (Distance < Best)
				{
					Nearest = Core;
					Best = Distance;
				}
			}
			if (Nearest)
			{
				const FVector P = Nearest->GetActorLocation();
				const FVector Local = View.InverseTransformPositionNoScale(P);
				const FVector Screen = Canvas->Project(P);
				float TX = Screen.X, TY = Screen.Y;
				if (Local.X > 0 && FMath::Abs(TX - CX) < W * 0.4f && FMath::Abs(TY - CY) < H * 0.34f)
				{
					DrawBoxOutline(TX - 13 * S, TY - 13 * S, 26 * S, 26 * S, S, OrbWhite, 1.5f * S);
				}
				else
				{
					FVector2D Dir(Local.Y, -Local.Z);
					if (!Dir.Normalize()) Dir = FVector2D(1, 0);
					const FVector2D Tip = FVector2D(CX, CY) + Dir * (H * 0.30f);
					const FVector2D Tail = Tip - Dir * (14 * S);
					const FVector2D Wing = FVector2D(-Dir.Y, Dir.X) * (8 * S);
					TX = Tip.X;
					TY = Tip.Y;
					DrawShadowLine(TX, TY, Tail.X + Wing.X, Tail.Y + Wing.Y, S, OrbWhite, 3 * S);
					DrawShadowLine(TX, TY, Tail.X - Wing.X, Tail.Y - Wing.Y, S, OrbWhite, 3 * S);
				}
				DrawResonantText(FormatSpaceDistance(float(Best)), TX, TY + 20 * S, 13.f, S, OrbWhite, true);
			}
		}
	}

	// 2. 屏幕 chrome：走面罩曲面
	// 2a. 准星外的速度球（中心区域映射恒等，不会偏移）
	DrawDriftBall(LocalVel, CX, CY, S);

	// 2b. 右上角实时星图雷达（整体放大 50%，球面面罩正透视：右上略大、左下略小）
	const float U = S * GetChromeScale();
	if (Stage)
	{
		const float RadarR = 72.f * U;
		const float RadarX = W - 64.f * S - RadarR;
		const float RadarY = 64.f * S + RadarR;
		DrawSolarOrrery(Stage, Hero, RadarX, RadarY, RadarR, U, false);

		// Compact Oasis pillar counter right beneath the radar when inside Oasis (pure icon + X/12).
		const FOrbitalOasisTrial& Trial = Stage->GetOasisTrial();
		if (OasisBody && Trial.GetTotalPillarCount() > 0 && Trial.GetPhase() != EOasisTrialPhase::Complete)
		{
			{
				const FVector LocalHero = OasisBody->CurrTransform.InverseTransformPosition(Hero->GetActorLocation());
				const double RadialM = FMath::Sqrt(LocalHero.Y * LocalHero.Y + LocalHero.Z * LocalHero.Z) * 0.01;
				if (FMath::Abs(LocalHero.X) * 0.01 <= UOrbitalMeadowStreamer::ViewerInsideHalfLengthMeters
					&& RadialM <= UOrbitalMeadowStreamer::ViewerInsideRadiusMeters)
				{
					const float CYCounter = RadarY + RadarR + 20.f * U;
					const bool bInBoss = (Trial.GetPhase() == EOasisTrialPhase::Boss);
					const int32 Done = bInBoss
						? (OrbitalOasisLayout::NumStrips * OrbitalOasisLayout::BossDeactivatedPerStrip - Trial.GetBossDeactivatedPillarCount())
						: Trial.GetActivatedPillarCount();
					const int32 Total = bInBoss
						? (OrbitalOasisLayout::NumStrips * OrbitalOasisLayout::BossDeactivatedPerStrip)
						: Trial.GetTotalPillarCount();
					const FLinearColor CCol = (Done >= Total) ? FLinearColor(1.f, 0.80f, 0.24f) : OrbWhite;
					FERVisorPainter VP = MakeVisorPainter();
					VP.Diamond(FVector2D(RadarX - 24.f * U, CYCounter), 5.f * U, CCol, 1.3f * U, bInBoss && Done >= Total, true);
					DrawResonantTextAligned(FString::Printf(TEXT("%d/%d"), Done, Total),
						RadarX - 12.f * U, CYCounter - 8.f * U, 14.f, U, CCol, EERVisorAlign::Left);
				}
			}
		}
	}

	// 2c. 底部中央 6DOF 运动仪（缩小 25%，纯图形无速度数字与 [T]/[V] 键帽）
	DrawSixDofCluster(Hero, LocalVel, W, H, S);

	// 2d. 右下角速度 + 重力遥测行（取代旧版 9 枚碎片计数与顶部 HUD/距离元素，严格右对齐于弹匣上方）
	{
		FERVisorPainter VP = MakeVisorPainter();
		const float RightX = W - 58.f * S;
		const float TeleY = H - 178.f * S;

		const float Heat = FMath::Clamp(Hero->GetSunHeatAlpha(), 0.f, 1.f);
		const float HeatPulse = (Heat > 0.05f) ? (0.62f + 0.38f * FMath::Sin(World->GetTimeSeconds() * (5.f + 6.f * Heat))) : 1.f;
		const FLinearColor GCol = (Heat > 0.05f) ? FLinearColor(OrbWhite.R, OrbWhite.G, OrbWhite.B, HeatPulse) : OrbWhite;
		const bool bHasGravity = Hero->GetActiveGravityScale() > 0.01f;
		const float GVal = bHasGravity ? Hero->GetActiveGravityScale() : 0.f;
		const FString GText = FString::Printf(TEXT("%.2fG"), GVal);

		const float SpeedMs = Hero->GetDisplaySpeedCmPerSec() * 0.01f;
		const FString SpeedText = FString::Printf(TEXT("%.1f m/s"), SpeedMs);
		const bool bBrake = Hero->IsRetroBrakeActive();
		const bool bBurn = Hero->IsBoostActive() || Hero->IsThrusterActive();
		const FLinearColor ThrustCol = (bBrake || bBurn) ? OrbWhite : OrbWhiteGhost;

		const FSlateFontInfo TeleFont = MakeScaledFont(14.f, U);
		const FVector2D GSz = MeasureTextSize(GText, TeleFont);
		const FVector2D SpeedSz = MeasureTextSize(SpeedText, TeleFont);
		const float TextTopY = TeleY - GSz.Y * 0.5f;

		// 右端：G 读数 + 重力形态符号
		DrawResonantTextAligned(GText, RightX, TextTopY, 14.f, U, GCol, EERVisorAlign::Right);
		const float GGlyphX = RightX - GSz.X - 13.f * U;
		if (!bHasGravity)
		{
			VP.Diamond(FVector2D(GGlyphX, TeleY), 6.2f * U, GCol, 1.2f * U, false, true);
			VP.Diamond(FVector2D(GGlyphX, TeleY), 2.6f * U, GCol, 1.0f * U, false, true);
		}
		else if (Hero->GetActiveGravityShape() == EOrbitalGravityShape::CentrifugalRing)
		{
			for (int32 I = 0; I < 4; ++I)
			{
				const float StartDeg = float(I) * 90.f + 16.f;
				VP.Arc(FVector2D(GGlyphX, TeleY), 6.6f * U, StartDeg, StartDeg + 58.f, GCol, 1.3f * U, 12, true);
			}
			VP.Diamond(FVector2D(GGlyphX, TeleY), 2.0f * U, GCol, 1.f, true, true);
		}
		else if (Hero->GetActiveGravityShape() == EOrbitalGravityShape::SphericalPoint)
		{
			VP.Diamond(FVector2D(GGlyphX, TeleY), 6.4f * U, GCol, 1.2f * U, false, true);
			VP.Diamond(FVector2D(GGlyphX, TeleY), 2.8f * U, GCol, 1.0f * U, true, true);
		}
		else
		{
			VP.Line(FVector2D(GGlyphX, TeleY - 5.5f * U), FVector2D(GGlyphX, TeleY + 5.5f * U), GCol, 1.3f * U, true);
			ScratchPolyPts.Reset(3);
			ScratchPolyPts.Emplace(GGlyphX - 4.0f * U, TeleY + 1.5f * U);
			ScratchPolyPts.Emplace(GGlyphX, TeleY + 5.5f * U);
			ScratchPolyPts.Emplace(GGlyphX + 4.0f * U, TeleY + 1.5f * U);
			VP.Polyline(ScratchPolyPts, GCol, 1.3f * U, false, true);
		}

		// 极细竖向分隔符
		const float SepX = GGlyphX - 15.f * U;
		VP.Line(FVector2D(SepX, TeleY - 5.5f * U), FVector2D(SepX, TeleY + 5.5f * U),
			FLinearColor(OrbWhite.R, OrbWhite.G, OrbWhite.B, 0.32f), 1.0f * U, false);

		// 左侧：速度读数 + 推进状态菱形
		const float SpeedRightX = SepX - 11.f * U;
		DrawResonantTextAligned(SpeedText, SpeedRightX, TeleY - SpeedSz.Y * 0.5f, 14.f, U, OrbWhite, EERVisorAlign::Right);
		const float ThrustX = SpeedRightX - SpeedSz.X - 12.f * U;
		VP.Diamond(FVector2D(ThrustX, TeleY), 4.6f * U, ThrustCol, 1.3f * U, bBrake || bBurn, true);
	}

	// 3. 被天体引力捕获时的巨型地名标题（Bypass 面罩曲面，保持锐利平直）
	DrawGravityCaptureTitle(Hero, W, H, S);
}

void AOrbitalHUD::DrawLayerMapOverlay(AERLayerGameModeBase* GM, float W, float H, float S)
{
	if (GM->GetSanctum()) return Super::DrawLayerMapOverlay(GM, W, H, S);
	const AOrbitalGameMode* OrbGM = Cast<AOrbitalGameMode>(GM);
	const AOrbitalCharacter* Hero = PlayerOwner ? Cast<AOrbitalCharacter>(PlayerOwner->GetPawn()) : nullptr;
	const AOrbitalStageActor* Stage = OrbGM ? OrbGM->GetStageActor() : nullptr;
	if (!Stage || !Hero) return;

	FVisorBypassScope Scope(this);
	DrawVisorRect(FLinearColor(OrbInk.R, OrbInk.G, OrbInk.B, 0.84f), 0.f, 0.f, W, H);
	const float MapR = FMath::Min(W, H) * 0.36f;
	DrawSolarOrrery(Stage, Hero, W * 0.5f, H * 0.48f, MapR, S, true);

	float SymX = 0.f;
	DrawKeycapPrompt(W * 0.5f, H - 56.f * S, S, TEXT("H"), SymX);
	DrawGateIcon(SymX, H - 56.f * S, 10.f * S, S, OrbWhite, true);
}
