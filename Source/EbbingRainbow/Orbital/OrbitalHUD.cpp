#include "Orbital/OrbitalHUD.h"
#include "Orbital/OrbitalCharacter.h"
#include "Orbital/OrbitalGameMode.h"
#include "Orbital/OrbitalGravitySubsystem.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Orbital/OrbitalMovementComponent.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "Orbital/OrbitalSkiff.h"
#include "Orbital/OrbitalSolarSystem.h"
#include "Camera/CameraComponent.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GlobalRenderResources.h"
#include "TextureResource.h"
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
	void DrawSoftVisorVignette(UCanvas* Canvas, float W, float H, float S)
	{
		if (!Canvas)
		{
			return;
		}
		constexpr int32 Stops = 8;
		const float SideW = FMath::Min(W * 0.15f, 210.f * S);
		const float MaxAlpha = 0.20f;

		TArray<FCanvasUVTri> Tris;
		Tris.Reserve(Stops * 4);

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

	float Fbm4(float X, float Y)
	{
		float Sum = 0.f;
		float Amp = 0.5f;
		float Freq = 1.f;
		for (int32 Oct = 0; Oct < 4; ++Oct)
		{
			Sum += Amp * ValueNoise(X * Freq, Y * Freq);
			const float NX = X * 0.80f - Y * 0.60f;
			const float NY = X * 0.60f + Y * 0.80f;
			X = NX;
			Y = NY;
			Freq *= 2.04f;
			Amp *= 0.5f;
		}
		return Sum;
	}

	/**
	 * 程序化生成隐形女力场式薄膜干涉彩虹柔雾贴图（256x256，sRGB 编码防止暗场色带断层）。
	 * 采用域扭曲 (domain-warped) FBM 流体涟漪 + 物理三波长薄膜干涉 (630/532/465nm)，
	 * 中心与四周自然羽化至纯黑 (additive=0)，无硬边、无廉价霓虹感。
	 */
	UTexture2D* GetVisorIridescenceTexture()
	{
		static TWeakObjectPtr<UTexture2D> CachedTex;
		if (CachedTex.IsValid())
		{
			return CachedTex.Get();
		}
		constexpr int32 Size = 256;
		UTexture2D* Tex = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8);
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
		for (int32 Y = 0; Y < Size; ++Y)
		{
			const float V = (float(Y) + 0.5f) / float(Size) * 2.f - 1.f;
			for (int32 X = 0; X < Size; ++X)
			{
				const float U = (float(X) + 0.5f) / float(Size) * 2.f - 1.f;
				const float R = FMath::Sqrt(U * U + V * V);
				if (R >= 0.98f)
				{
					Pixels[Y * Size + X] = FColor(0, 0, 0, 255);
					continue;
				}

				// 域扭曲流体薄纱，模拟光学玻璃上的不规则力场涟漪
				const float QX = Fbm4(U * 1.9f + 1.7f, V * 1.9f - 0.8f);
				const float QY = Fbm4(U * 1.9f + 5.2f, V * 1.9f + 2.3f);
				const float Warp = Fbm4(U * 2.3f + 1.65f * QX, V * 2.3f + 1.65f * QY);
				const float Fine = Fbm4(U * 4.4f - 1.1f * QY + 3.1f, V * 4.4f + 1.1f * QX - 1.9f);

				// 中空圆环 + 非对称波弧，让虹彩呈流动的弧形薄雾而非死板圆饼
				const float InnerClear = SmoothRange(0.14f, 0.42f, R);
				const float OuterFade = 1.f - SmoothRange(0.56f, 0.97f, R);
				const float Angle = FMath::Atan2(V, U);
				const float ArcMod = 0.45f + 0.55f * FMath::Clamp(0.5f + 0.5f * FMath::Sin(Angle * 2.0f + Warp * 3.8f - 0.6f), 0.f, 1.f);
				const float Wisp = SmoothRange(0.32f, 0.84f, Warp * 0.72f + Fine * 0.28f);
				const float Ribbon = 0.30f + 0.70f * FMath::Pow(FMath::Abs(FMath::Sin((Warp * 3.2f + R * 1.4f) * UE_PI)), 0.75f);
				const float Density = InnerClear * OuterFade * ArcMod * Wisp * Ribbon;

				// 真实薄膜干涉光程差 (630nm R / 532nm G / 465nm B) + 轻度珠光混白
				const float FilmDist = 0.52f + 1.25f * Warp + 0.45f * Fine + 0.28f * (U * 0.7f - V * 0.5f);
				const float RawR = 0.5f + 0.5f * FMath::Cos(UE_TWO_PI * FilmDist / 0.630f);
				const float RawG = 0.5f + 0.5f * FMath::Cos(UE_TWO_PI * FilmDist / 0.532f);
				const float RawB = 0.5f + 0.5f * FMath::Cos(UE_TWO_PI * FilmDist / 0.465f);
				const float IR = FMath::Lerp(0.36f, RawR, 0.78f);
				const float IG = FMath::Lerp(0.38f, RawG, 0.78f);
				const float IB = FMath::Lerp(0.42f, RawB, 0.78f);

				// 柔和焦散高光丝：强化类似电影力场的细腻透光质感
				const float Caustic = FMath::Pow(FMath::Clamp(FMath::Sin(FilmDist * 9.5f), 0.f, 1.f), 4.f) * 0.45f;
				const float OutScale = Density * (0.78f + Caustic);
				const FLinearColor Col(IR * OutScale, IG * OutScale, IB * OutScale, 1.f);
				Pixels[Y * Size + X] = Col.ToFColor(true);
			}
		}
		Mip.BulkData.Unlock();
		Tex->UpdateResource();
		Tex->AddToRoot();
		CachedTex = Tex;
		return Tex;
	}
}

bool AOrbitalHUD::ShouldDrawLayerHUD(const AERLayerGameModeBase* GM) const
{
	const AOrbitalGameMode* OrbGM = Cast<AOrbitalGameMode>(GM);
	return OrbGM != nullptr && OrbGM->IsEntered() && Cast<AOrbitalCharacter>(PlayerOwner ? PlayerOwner->GetPawn() : nullptr) != nullptr;
}

float AOrbitalHUD::GetChromeScale() const
{
	const AERLayerGameModeBase* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AERLayerGameModeBase>() : nullptr;
	return (GM && GM->GetSanctum()) ? 1.0f : 1.5f;
}

float AOrbitalHUD::GetInteractPromptY(float H, float S) const
{
	const AERLayerGameModeBase* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AERLayerGameModeBase>() : nullptr;
	return (GM && GM->GetSanctum()) ? (H - 96.f * S) : (H - 188.f * S);
}

bool AOrbitalHUD::IsMonochromeHUD() const
{
	const AERLayerGameModeBase* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AERLayerGameModeBase>() : nullptr;
	return !(GM && GM->GetSanctum());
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
			const TArray<FVector2D> Wing = {
				FVector2D(CX + Side * 6.f * U, CY + 4.f * U),
				FVector2D(CX + Side * 16.f * U, CY - 3.f * U),
				FVector2D(CX + Side * 34.f * U, CY - 3.f * U)
			};
			VP.Polyline(Wing, OrbWhite, 1.5f * U, false, true);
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
				const TArray<FVector2D> Corner = {
					FVector2D(PX - SX * ArmLen, PY),
					FVector2D(PX, PY),
					FVector2D(PX, PY - SY * ArmLen)
				};
				VP.Polyline(Corner, OrbWhite, Thick, false, true);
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

	// 1. 高清连续闭合轨道曲线：斜接抗锯齿丝带，彻底消除分段折角与半透明接头重叠。
	TArray<FVector> PathPts;
	TArray<FVector2D> OrbitLoop;
	const int32 PathSteps = bFullMap ? 128 : 88;
	const float PathAlpha = bFullMap ? 0.56f : 0.44f;
	const FLinearColor PathCol(OrbWhite.R, OrbWhite.G, OrbWhite.B, PathAlpha);
	const float PathThick = bFullMap ? 1.4f * S : 1.0f * S;
	for (const FOrbitalBodyRuntime& Body : Bodies)
	{
		Body.Orbit.SampleOrbitPath(SunLoc, PathSteps, PathPts);
		OrbitLoop.Reset(PathPts.Num());
		for (const FVector& WP : PathPts)
		{
			OrbitLoop.Add(WorldToMap(WP));
		}
		VP.Polyline(OrbitLoop, PathCol, PathThick, true, true);
	}

	// 2. Central Sun
	const double SunRadius = Stage->GetSunActor() ? Stage->GetSunActor()->SunRadius : 0.0;
	const float SunR = FMath::Max(bFullMap ? 9.f * S : 4.5f * S, float(SunRadius * Scale));
	VP.Diamond(FVector2D(CenterX, CenterY), SunR, OrbWhite, 1.4f * S, true, true);
	if (Hero->GetLockedTargetIndex() == Bodies.Num())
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
			const TArray<FVector2D> BarrelLoop = { P1, P2, P3, P4 };
			VP.Polyline(BarrelLoop, OrbWhite, 1.5f * S, true, true);
		}
		else
		{
			// Wheel station double-diamond + axle ticks
			VP.Diamond(Pos, IconR * 1.2f, OrbWhite, 1.5f * S, false, true);
			VP.Diamond(Pos, IconR * 0.45f, OrbWhite, 1.2f * S, true, true);
		}

		if (Hero->GetLockedTargetIndex() == I)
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
			DrawResonantText(FormatSpaceDistance(FVector::Dist(Hero->GetActorLocation(), Body.CurrTransform.GetLocation())),
				Pos.X, Pos.Y + IconR + 5.f * S, 11.f, S, OrbWhite, true, true);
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

void AOrbitalHUD::DrawVisorIridescence(const AOrbitalStageActor* Stage, const AOrbitalCharacter* Hero, float W, float H, float S)
{
	UWorld* World = GetWorld();
	if (!Canvas || !World || !PlayerOwner)
	{
		return;
	}
	UTexture2D* FilmTex = GetVisorIridescenceTexture();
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

	// 实时太阳方向与遮挡驱动：正对/侧掠太阳时最明显，进入阴影时收敛为柔和微光
	FVector2D SunOffsetN(0.f, 0.f);
	float DirectGlare = 0.65f;
	if (Stage && Stage->GetSunActor())
	{
		const AOrbitalSunActor* Sun = Stage->GetSunActor();
		const FVector ToSunRaw = Sun->GetActorLocation() - CamLoc;
		const float DistToSun = float(ToSunRaw.Size());
		if (DistToSun > 10.f)
		{
			const FVector ToSun = ToSunRaw / DistToSun;
			const float SunDot = float(FVector::DotProduct(CamFwd, ToSun));
			DirectGlare = FMath::Clamp((SunDot + 0.45f) / 1.45f, 0.f, 1.f);

			const FVector2D Proj(float(FVector::DotProduct(ToSun, CamRight)), -float(FVector::DotProduct(ToSun, CamUp)));
			SunOffsetN = Proj.GetClampedToMaxSize(1.f);

			if (Now >= NextSunTraceTime)
			{
				NextSunTraceTime = Now + 0.10;
				FCollisionQueryParams Params(SCENE_QUERY_STAT(VisorSunLOS), false);
				if (Hero)
				{
					Params.AddIgnoredActor(Hero);
					if (const AOrbitalSkiff* Ship = Hero->GetPilotedSkiff())
					{
						Params.AddIgnoredActor(Ship);
					}
				}
				const float TraceLen = FMath::Min(FMath::Max(100.f, DistToSun - Sun->SunRadius * 1.1f), 300000.f);
				const bool bOccluded = World->LineTraceTestByChannel(CamLoc + ToSun * 40.f, CamLoc + ToSun * TraceLen, ECC_Visibility, Params);
				CachedSunLit = bOccluded ? 0.15f : 1.0f;
			}
		}
	}
	else
	{
		CachedSunLit = 0.35f;
	}
	SmoothedSunLit = FMath::FInterpTo(SmoothedSunLit, CachedSunLit, Dt, 3.2f);

	const float LightEnergy = SmoothedSunLit * (0.30f + 0.70f * DirectGlare);
	if (LightEnergy <= 0.01f)
	{
		return;
	}

	const float TimeF = float(Now);
	const float CX = W * 0.5f;
	const float CY = H * 0.5f;
	// 跟随视角产生极轻微视差滑动，让虹彩像真正贴在弧形光学镜片内
	const FVector2D Parallax(FMath::Fmod(CamRot.Yaw, 360.f) * 0.16f, FMath::Fmod(CamRot.Pitch, 360.f) * 0.16f);

	auto EmitFilmDisc = [&](const FVector2D& FlatCenter, float HalfW, float HalfH, float AngleRad,
		float Gain, const FLinearColor& Tint, TArray<FCanvasUVTri>& OutTris)
	{
		constexpr int32 Grid = 14;
		const float Ca = FMath::Cos(AngleRad);
		const float Sa = FMath::Sin(AngleRad);
		const bool bWarp = Visor.IsActive();

		auto SampleVert = [&](float U01, float V01, FVector2D& OutPos, FLinearColor& OutCol)
		{
			const float LU = (U01 * 2.f - 1.f) * HalfW;
			const float LV = (V01 * 2.f - 1.f) * HalfH;
			const FVector2D Raw(FlatCenter.X + LU * Ca - LV * Sa, FlatCenter.Y + LU * Sa + LV * Ca);
			OutPos = bWarp ? Visor.Map(Raw) : Raw;

			// 严格避开四周 HUD 区域（左下血条、右下弹匣/遥测、底部 6DOF、右上星图）
			const float NX = float(OutPos.X / FMath::Max(1.f, W));
			const float NY = float(OutPos.Y / FMath::Max(1.f, H));
			const float SafeX = SmoothRange(0.18f, 0.30f, NX) * SmoothRange(0.18f, 0.30f, 1.f - NX);
			const float SafeY = SmoothRange(0.08f, 0.22f, NY) * SmoothRange(0.24f, 0.38f, 1.f - NY);
			// 准星正中心极小区域微弱让位，确保瞄准丝毫不浑浊
			const float DistToCross = float(FVector2D::Distance(OutPos, FVector2D(CX, CY)));
			const float CrossClear = 0.28f + 0.72f * SmoothRange(36.f * S, 118.f * S, DistToCross);

			const float Weight = Gain * LightEnergy * SafeX * SafeY * CrossClear;
			OutCol = FLinearColor(Tint.R * Weight, Tint.G * Weight, Tint.B * Weight, 1.f);
		};

		for (int32 IY = 0; IY < Grid; ++IY)
		{
			const float V0 = float(IY) / float(Grid);
			const float V1 = float(IY + 1) / float(Grid);
			for (int32 IX = 0; IX < Grid; ++IX)
			{
				const float U0 = float(IX) / float(Grid);
				const float U1 = float(IX + 1) / float(Grid);
				FVector2D P00, P10, P11, P01;
				FLinearColor C00, C10, C11, C01;
				SampleVert(U0, V0, P00, C00);
				SampleVert(U1, V0, P10, C10);
				SampleVert(U1, V1, P11, C11);
				SampleVert(U0, V1, P01, C01);

				FCanvasUVTri T0;
				T0.V0_Pos = P00; T0.V0_UV = FVector2D(U0, V0); T0.V0_Color = C00;
				T0.V1_Pos = P10; T0.V1_UV = FVector2D(U1, V0); T0.V1_Color = C10;
				T0.V2_Pos = P11; T0.V2_UV = FVector2D(U1, V1); T0.V2_Color = C11;
				FCanvasUVTri T1;
				T1.V0_Pos = P00; T1.V0_UV = FVector2D(U0, V0); T1.V0_Color = C00;
				T1.V1_Pos = P11; T1.V1_UV = FVector2D(U1, V1); T1.V1_Color = C11;
				T1.V2_Pos = P01; T1.V2_UV = FVector2D(U0, V1); T1.V2_Color = C01;
				OutTris.Add(T0);
				OutTris.Add(T1);
			}
		}
	};

	// 双层反向缓慢漂移的内部空旷区薄膜虹彩（围绕准星四周柔和绽放，不触碰任何边缘 HUD）
	TArray<FCanvasUVTri> Tris;
	Tris.Reserve(14 * 14 * 2 * 2);
	const float ShiftPxX = SunOffsetN.X * FMath::Min(W * 0.08f, 110.f * S);
	const float ShiftPxY = SunOffsetN.Y * FMath::Min(H * 0.07f, 70.f * S);
	const float BaseHalfW = FMath::Min(W * 0.25f, H * 0.48f);
	const float BaseHalfH = H * 0.35f;

	EmitFilmDisc(
		FVector2D(CX + ShiftPxX, CY + ShiftPxY - H * 0.03f),
		BaseHalfW, BaseHalfH,
		TimeF * 0.045f + (Parallax.X - Parallax.Y) * 0.02f,
		0.42f, FLinearColor(1.00f, 0.96f, 0.94f, 1.f), Tris);

	EmitFilmDisc(
		FVector2D(CX - ShiftPxX * 0.55f, CY - ShiftPxY * 0.45f - H * 0.02f),
		BaseHalfW * 0.80f, BaseHalfH * 0.82f,
		-TimeF * 0.060f + 1.85f + Parallax.Y * 0.025f,
		0.30f, FLinearColor(0.88f, 0.98f, 1.06f, 1.f), Tris);

	FCanvasTriangleItem Item(Tris, FilmTex->GetResource());
	Item.BlendMode = SE_BLEND_Additive;
	Canvas->DrawItem(Item);
}

void AOrbitalHUD::DrawVisorFrame(const AOrbitalStageActor* Stage, const AOrbitalCharacter* Hero, float W, float H, float S)
{
	// 柔和三次缓出面罩边缘暗角（无生硬竖带接缝，不走曲面映射）
	DrawSoftVisorVignette(Canvas, W, H, S);

	// 受光照驱动的薄膜彩虹干涉（隐形女力场式极克制透明色散，不遮挡中央视野）
	DrawVisorIridescence(Stage, Hero, W, H, S);

	// 极克制的曲面侧缘微光发丝（中段完全透明，仅在四个弯曲角处隐约勾勒出头盔面罩玻璃弧面）
	FERVisorPainter VP = MakeVisorPainter();
	const FLinearColor EdgeZero(OrbWhite.R, OrbWhite.G, OrbWhite.B, 0.f);
	const FLinearColor EdgeHint(OrbWhite.R, OrbWhite.G, OrbWhite.B, 0.14f);
	const float RimX = 22.f * S;
	const float RimY0 = 88.f * S;
	const float RimY1 = H - 88.f * S;
	const float MidY = H * 0.5f;
	for (float SideX : { RimX, W - RimX })
	{
		const TArray<FVector2D> Pts = {
			FVector2D(SideX, RimY0),
			FVector2D(SideX, FMath::Lerp(RimY0, MidY, 0.55f)),
			FVector2D(SideX, MidY),
			FVector2D(SideX, FMath::Lerp(MidY, RimY1, 0.45f)),
			FVector2D(SideX, RimY1)
		};
		const TArray<FLinearColor> Cols = { EdgeZero, EdgeHint, EdgeZero, EdgeHint, EdgeZero };
		VP.PolylineGradient(Pts, Cols, 1.0f * S, false, false);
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
	if (bHasPrevView && Now > PrevViewTime)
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
	else
	{
		SmoothedAngVel = FVector::ZeroVector;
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

void AOrbitalHUD::DrawLayerPlayingHUD(AERLayerGameModeBase* GM, float W, float H, float S)
{
	if (GM->GetSanctum()) return Super::DrawLayerPlayingHUD(GM, W, H, S);
	UWorld* World = GetWorld();
	AOrbitalGameMode* OrbGM = Cast<AOrbitalGameMode>(GM);
	AOrbitalCharacter* Hero = PlayerOwner ? Cast<AOrbitalCharacter>(PlayerOwner->GetPawn()) : nullptr;
	if (!World || !OrbGM || !Hero) return;

	const float CX = W * 0.5f;
	const float CY = H * 0.5f;
	const bool bZeroG = Hero->IsInZeroG();
	const AOrbitalStageActor* Stage = OrbGM->GetStageActor();

	// 0. 面罩边框（柔和边缘暗角 + 受光照薄膜彩虹 + 侧缘微光）
	DrawVisorFrame(Stage, Hero, W, H, S);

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

		// A wing glyph marks the parked seat. Show the key only when it will work.
		if (const auto* Ship = OrbGM->GetSkiff(); Ship && !Hero->IsPiloting())
		{
			const bool bReady = Ship->CanBoard(*Hero);
			const FVector P = Canvas->Project(Ship->GetActorTransform().TransformPosition(FVector(0,0,201)));
			const float Range = FVector::Distance(Ship->GetActorLocation(), Hero->GetActorLocation());
			if (bReady || (P.Z > 0 && Range < 8500 && Range > 220))
			{
				const float X = bReady ? CX : P.X;
				const float Y = bReady ? CY+60*S : P.Y;
				for (float Side : {-1.f,1.f})
				{
					DrawShadowLine(X, Y-6*S, X+Side*19*S, Y+5*S, S, OrbWhite, 2*S);
					DrawShadowLine(X+Side*19*S, Y+5*S, X+Side*6*S, Y+2*S, S, OrbWhite, 2*S);
				}
				if (bReady)
				{
					DrawBoxOutline(X-12*S,Y+11*S,24*S,24*S,S,OrbWhite,1.4f*S);
					DrawResonantText(TEXT("F"), X,Y+13*S,15.f,S,OrbWhite,true);
				}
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

		// 3D Orbital Waypoints & Target Lock-On Telemetry
		if (Stage && Hero->GetFirstPersonCameraComponent())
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
					if (P.GetAbsMax() < FOrbitalReliquary::Half) continue;
					// Mark the approach outside the hull until the pilot faces the open side.
					FVector Port = FOrbitalReliquary::Approach();
					if (P.X >= Port.X) Port.X -= 16000.;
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
			const TArray<FVector2D> Arrow = {
				FVector2D(GGlyphX - 4.0f * U, TeleY + 1.5f * U),
				FVector2D(GGlyphX, TeleY + 5.5f * U),
				FVector2D(GGlyphX + 4.0f * U, TeleY + 1.5f * U)
			};
			VP.Polyline(Arrow, GCol, 1.3f * U, false, true);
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
}

void AOrbitalHUD::DrawLayerMapOverlay(AERLayerGameModeBase* GM, float W, float H, float S)
{
	if (GM->GetSanctum()) return Super::DrawLayerMapOverlay(GM, W, H, S);
	const AOrbitalGameMode* OrbGM = Cast<AOrbitalGameMode>(GM);
	const AOrbitalCharacter* Hero = PlayerOwner ? Cast<AOrbitalCharacter>(PlayerOwner->GetPawn()) : nullptr;
	const AOrbitalStageActor* Stage = OrbGM ? OrbGM->GetStageActor() : nullptr;
	if (!Stage || !Hero) return;

	FVisorBypassScope Scope(this);
	DrawRect(FLinearColor(OrbInk.R, OrbInk.G, OrbInk.B, 0.84f), 0.f, 0.f, W, H);
	const float MapR = FMath::Min(W, H) * 0.36f;
	DrawSolarOrrery(Stage, Hero, W * 0.5f, H * 0.48f, MapR, S, true);

	float SymX = 0.f;
	DrawKeycapPrompt(W * 0.5f, H - 56.f * S, S, TEXT("H"), SymX);
	DrawGateIcon(SymX, H - 56.f * S, 10.f * S, S, OrbWhite, true);
}
