#include "Orbital/OrbitalHUD.h"
#include "Orbital/OrbitalCharacter.h"
#include "Orbital/OrbitalGameMode.h"
#include "Orbital/OrbitalGravitySubsystem.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "Orbital/OrbitalSkiff.h"
#include "Orbital/OrbitalSolarSystem.h"
#include "Camera/CameraComponent.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
	const FLinearColor OrbWhite(0.98f, 0.98f, 0.97f, 1.f);
	const FLinearColor OrbWhiteDim(0.88f, 0.90f, 0.92f, 0.68f);
	const FLinearColor OrbCyan(0.18f, 0.85f, 1.0f, 1.f);
	const FLinearColor OrbAmber(1.0f, 0.62f, 0.14f, 1.f);
	const FLinearColor OrbMint(0.24f, 0.94f, 0.72f, 1.f);
	const FLinearColor OrbPanelBg(0.015f, 0.020f, 0.028f, 0.76f);

	FLinearColor ResolveOrbitalAccent(const AOrbitalCharacter* Hero)
	{
		if (!Hero) return OrbCyan;
		const AOrbitalGravityZone* Zone = Hero->GetActiveZone();
		return Hero->IsInZeroG() ? OrbCyan : (Zone ? Zone->GetAccentColor() : OrbCyan);
	}

	FString FormatSpaceDistance(float DistCm)
	{
		const float Meters = DistCm * 0.01f;
		if (Meters >= 1000.f)
		{
			return FString::Printf(TEXT("%.2fkm"), Meters * 0.001f);
		}
		return FString::Printf(TEXT("%.0fm"), Meters);
	}

	void DrawCornerBrackets(
		AHUD* HUD,
		float CX,
		float CY,
		float HalfSize,
		float ArmLen,
		FLinearColor Col,
		float Thick)
	{
		if (!HUD) return;
		for (int32 SX : {-1, 1})
		{
			for (int32 SY : {-1, 1})
			{
				const float X = CX + SX * HalfSize;
				const float Y = CY + SY * HalfSize;
				HUD->DrawLine(X, Y, X - SX * ArmLen, Y, Col, Thick);
				HUD->DrawLine(X, Y, X, Y - SY * ArmLen, Col, Thick);
			}
		}
	}
}

bool AOrbitalHUD::ShouldDrawLayerHUD(const AERLayerGameModeBase* GM) const
{
	const AOrbitalGameMode* OrbGM = Cast<AOrbitalGameMode>(GM);
	return OrbGM != nullptr && OrbGM->IsEntered() && Cast<AOrbitalCharacter>(PlayerOwner ? PlayerOwner->GetPawn() : nullptr) != nullptr;
}

void AOrbitalHUD::DrawCrosshair(AERLayerGameModeBase* GM, float CX, float CY, float S)
{
	const auto* Pilot = PlayerOwner ? Cast<AOrbitalCharacter>(PlayerOwner->GetPawn()) : nullptr;
	if (Pilot && Pilot->IsPiloting())
	{
		for (float Side : {-1.f, 1.f})
		{
			DrawLine(CX+Side*6*S, CY+4*S, CX+Side*16*S, CY-3*S, OrbWhite, 1.5f*S);
			DrawLine(CX+Side*16*S, CY-3*S, CX+Side*34*S, CY-3*S, OrbWhite, 1.5f*S);
		}
		DrawDiamond(CX, CY, 2.f*S, S, OrbMint, S, true, false);
		return;
	}
	const float Gap = 6.f * S;
	const float Arm = 10.f * S;
	const float Thick = FMath::Max(1.2f, 1.8f * S);
	DrawLine(CX - Gap - Arm, CY, CX - Gap, CY, OrbWhite, Thick);
	DrawLine(CX + Gap, CY, CX + Gap + Arm, CY, OrbWhite, Thick);
	DrawLine(CX, CY - Gap - Arm, CX, CY - Gap, OrbWhite, Thick);
	DrawLine(CX, CY + Gap, CX, CY + Gap + Arm, OrbWhite, Thick);

	if (GM->GetHitMarkerTime() > 0.f)
	{
		const float HM = 9.f * S;
		const float HG = 4.f * S;
		DrawLine(CX - HG - HM, CY - HG - HM, CX - HG, CY - HG, OrbAmber, Thick * 1.2f);
		DrawLine(CX + HG, CY - HG, CX + HG + HM, CY - HG - HM, OrbAmber, Thick * 1.2f);
		DrawLine(CX - HG - HM, CY + HG + HM, CX - HG, CY + HG, OrbAmber, Thick * 1.2f);
		DrawLine(CX + HG, CY + HG, CX + HG + HM, CY + HG + HM, OrbAmber, Thick * 1.2f);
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

	const float Pad = bFullMap ? 26.f * S : 10.f * S;
	DrawRect(OrbPanelBg, CenterX - RadiusPx - Pad, CenterY - RadiusPx - Pad,
		(RadiusPx + Pad) * 2.f, (RadiusPx + Pad) * 2.f);
	DrawBoxOutline(CenterX - RadiusPx - Pad, CenterY - RadiusPx - Pad,
		(RadiusPx + Pad) * 2.f, (RadiusPx + Pad) * 2.f, S,
		FLinearColor(OrbCyan.R, OrbCyan.G, OrbCyan.B, 0.35f), 1.f, false);

	// 1. Four elliptical orbital paths
	TArray<FVector> PathPts;
	const int32 PathSteps = bFullMap ? 96 : 56;
	for (const FOrbitalBodyRuntime& Body : Bodies)
	{
		Body.Orbit.SampleOrbitPath(SunLoc, PathSteps, PathPts);
		const FLinearColor PathCol(
			Body.AccentColor.R, Body.AccentColor.G, Body.AccentColor.B,
			bFullMap ? 0.42f : 0.28f);
		const float PathThick = bFullMap ? 1.5f * S : 1.0f * S;
		for (int32 I = 0; I < PathPts.Num(); ++I)
		{
			const FVector2D A = WorldToMap(PathPts[I]);
			const FVector2D B = WorldToMap(PathPts[(I + 1) % PathPts.Num()]);
			DrawLine(A.X, A.Y, B.X, B.Y, PathCol, PathThick);
		}
	}

	// 2. Central Sun
	const FLinearColor SunCol = Stage->GetSunActor() ? Stage->GetSunActor()->SunColor : OrbAmber;
	const double SunRadius = Stage->GetSunActor() ? Stage->GetSunActor()->SunRadius : 0.0;
	const float SunR = FMath::Max(bFullMap ? 9.f * S : 4.5f * S, float(SunRadius * Scale));
	DrawDiamond(CenterX, CenterY, SunR, S, SunCol, 1.4f * S, true, false);
	if (Hero->GetLockedTargetIndex() == Bodies.Num())
	{
		DrawCornerBrackets(this, CenterX, CenterY, SunR + 5.f * S, 4.f * S, SunCol, 1.5f * S);
	}

	// 3. Four orbiting bodies with distinct graphic silhouettes
	for (int32 I = 0; I < Bodies.Num(); ++I)
	{
		const FOrbitalBodyRuntime& Body = Bodies[I];
		const FVector2D Pos = WorldToMap(Body.CurrTransform.GetLocation());
		const float IconR = bFullMap ? 7.5f * S : 4.2f * S;

		if (Body.BodyKind == EOrbitalBodyKind::Planet)
		{
			DrawDiamond(Pos.X, Pos.Y, IconR, S, Body.AccentColor, 1.4f * S, true, false);
			if (Body.Orbit.OrbitIndex == 3)
			{
				// Glacier dust ring line across the planet icon
				DrawLine(Pos.X - IconR * 1.65f, Pos.Y - IconR * 0.55f,
					Pos.X + IconR * 1.65f, Pos.Y + IconR * 0.55f, OrbWhiteDim, 1.3f * S);
			}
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
			DrawLine(P1.X, P1.Y, P2.X, P2.Y, Body.AccentColor, 1.6f * S);
			DrawLine(P2.X, P2.Y, P3.X, P3.Y, Body.AccentColor, 1.6f * S);
			DrawLine(P3.X, P3.Y, P4.X, P4.Y, Body.AccentColor, 1.6f * S);
			DrawLine(P4.X, P4.Y, P1.X, P1.Y, Body.AccentColor, 1.6f * S);
		}
		else
		{
			// Wheel station double-diamond + axle ticks
			DrawDiamond(Pos.X, Pos.Y, IconR * 1.2f, S, Body.AccentColor, 1.5f * S, false, false);
			DrawDiamond(Pos.X, Pos.Y, IconR * 0.45f, S, Body.AccentColor, 1.2f * S, true, false);
		}

		if (Hero->GetLockedTargetIndex() == I)
		{
			DrawCornerBrackets(this, Pos.X, Pos.Y, IconR + 5.f * S, 4.f * S, Body.AccentColor, 1.5f * S);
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
				DrawDiamond(CX, Pos.Y - IconR - 8.f * S, 3.2f * S, S, OrbAmber, 1.2f * S, true, false);
			}
			DrawResonantText(FormatSpaceDistance(FVector::Dist(Hero->GetActorLocation(), Body.CurrTransform.GetLocation())),
				Pos.X, Pos.Y + IconR + 5.f * S, 11.f, S, Body.AccentColor, true, false);
		}
	}

	// 4. Player position & heading chevron
	const FVector2D HeroPos = WorldToMap(Hero->GetActorLocation());
	const FVector Fwd = Hero->GetViewQuat().GetForwardVector();
	FVector2D Fwd2D(Fwd.X, Fwd.Y);
	if (!Fwd2D.Normalize()) Fwd2D = FVector2D(1.f, 0.f);
	const FVector2D Right2D(-Fwd2D.Y, Fwd2D.X);
	const float Chevron = bFullMap ? 8.5f * S : 5.5f * S;
	const FVector2D Tip = HeroPos + Fwd2D * Chevron;
	const FVector2D LeftW = HeroPos - Fwd2D * (Chevron * 0.6f) - Right2D * (Chevron * 0.65f);
	const FVector2D RightW = HeroPos - Fwd2D * (Chevron * 0.6f) + Right2D * (Chevron * 0.65f);
	DrawLine(Tip.X, Tip.Y, LeftW.X, LeftW.Y, OrbWhite, 1.8f * S);
	DrawLine(Tip.X, Tip.Y, RightW.X, RightW.Y, OrbWhite, 1.8f * S);
	DrawLine(LeftW.X, LeftW.Y, RightW.X, RightW.Y, OrbWhite, 1.2f * S);
}

void AOrbitalHUD::DrawLayerPlayingHUD(AERLayerGameModeBase* GM, float W, float H, float S)
{
	UWorld* World = GetWorld();
	AOrbitalGameMode* OrbGM = Cast<AOrbitalGameMode>(GM);
	AOrbitalCharacter* Hero = PlayerOwner ? Cast<AOrbitalCharacter>(PlayerOwner->GetPawn()) : nullptr;
	if (!World || !OrbGM || !Hero) return;

	const float CX = W * 0.5f;
	const float CY = H * 0.5f;
	const AOrbitalGravityZone* Zone = Hero->GetActiveZone();
	const bool bZeroG = Hero->IsInZeroG();
	const FLinearColor Accent = ResolveOrbitalAccent(Hero);
	const AOrbitalStageActor* Stage = OrbGM->GetStageActor();

	// A wing glyph marks the parked seat. Show the key only when it will work.
	if (const auto* Ship = OrbGM->GetSkiff(); Ship && !Hero->IsPiloting())
	{
		const bool bReady = Ship->CanBoard(*Hero);
		const FVector P = Canvas->Project(Ship->GetActorLocation()+Ship->GetActorUpVector()*201.);
		const float Range = FVector::Distance(Ship->GetActorLocation(), Hero->GetActorLocation());
		if (bReady || (P.Z > 0 && Range < 8500 && Range > 220))
		{
			const float X = bReady ? CX : P.X;
			const float Y = bReady ? CY+60*S : P.Y;
			for (float Side : {-1.f,1.f})
			{
				DrawLine(X, Y-6*S, X+Side*19*S, Y+5*S, OrbMint, 2*S);
				DrawLine(X+Side*19*S, Y+5*S, X+Side*6*S, Y+2*S, OrbMint, 2*S);
			}
			if (bReady)
			{
				DrawRect(OrbPanelBg, X-12*S,Y+11*S,24*S,24*S);
				DrawBoxOutline(X-12*S,Y+11*S,24*S,24*S,S,OrbMint,1.4f*S,false);
				DrawResonantText(TEXT("F"), X,Y+13*S,15.f,S,OrbWhite,true);
			}
		}
	}

	// 1. Zero-G Prograde (O) & Retrograde (X) Velocity Vector Indicators (relative to locked target in deep space, or active frame)
	const FVector RawVel = Hero->GetVelocity();
	const bool bTargetRelVel = bZeroG && Hero->GetReferenceBodyIndex() == INDEX_NONE && Hero->GetLockedTargetIndex() != INDEX_NONE;
	const FVector Vel = bTargetRelVel ? (RawVel - Hero->GetLockedTargetVelocity()) : RawVel;
	const float SpeedCm = Vel.Size();
	if (bZeroG && SpeedCm > 35.f)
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
				const FLinearColor Col = bPrograde ? OrbMint : FLinearColor(1.0f, 0.42f, 0.20f, 0.9f);
				const float R = 10.f * S;
				DrawBoxOutline(Proj.X - R, Proj.Y - R, R * 2.f, R * 2.f, S, Col, 1.5f * S, false);
				if (!bPrograde)
				{
					DrawLine(Proj.X - R, Proj.Y - R, Proj.X + R, Proj.Y + R, Col, 1.5f * S);
					DrawLine(Proj.X + R, Proj.Y - R, Proj.X - R, Proj.Y + R, Col, 1.5f * S);
				}
			};

			TryDrawMarker(VelDir, true);
			TryDrawMarker(-VelDir, false);
		}
	}

	// 2. 3D Orbital Waypoints & Outer Wilds Target Lock-On Telemetry
	if (Stage && Hero->GetFirstPersonCameraComponent())
	{
		const FVector HeroLoc = Hero->GetActorLocation();
		const FTransform CamView = Hero->GetFirstPersonCameraComponent()->GetComponentTransform();
		const int32 LockedIdx = Hero->GetLockedTargetIndex();

		auto DrawCelestialWaypoint = [&](int32 BodyIdx, const FVector& BodyPos, const FVector& BodyVel, const FLinearColor& Col, float MinHideDist)
		{
			const float DistCm = FVector::Dist(HeroLoc, BodyPos);
			const bool bIsLocked = (LockedIdx == BodyIdx);
			if (!bIsLocked && Hero->GetReferenceBodyIndex() == BodyIdx) return;
			if (!bIsLocked && !bZeroG && DistCm < MinHideDist) return;

			const FVector Local = CamView.InverseTransformPositionNoScale(BodyPos);
			const FVector Proj = Canvas->Project(BodyPos);

			if (Proj.Z > 0.f && Local.X > 0.f && Proj.X > 36.f && Proj.X < W - 36.f && Proj.Y > 36.f && Proj.Y < H - 36.f)
			{
				const float D = bIsLocked ? 14.f * S : 6.f * S;
				if (bIsLocked)
				{
					DrawCornerBrackets(this, Proj.X, Proj.Y, D, 6.f * S, Col, 1.8f * S);
					const FVector ToTarget = (BodyPos - HeroLoc).GetSafeNormal();
					const float ClosingSpeedCm = FVector::DotProduct(Hero->GetProjectileInertialVelocity() + RawVel - BodyVel, ToTarget);
					const FString DistStr = FormatSpaceDistance(DistCm);
					const FString SpeedStr = FString::Printf(TEXT("%+.1f m/s"), -ClosingSpeedCm * 0.01f);
					DrawResonantText(DistStr, Proj.X, Proj.Y + D + 4.f * S, 12.f, S, Col, true);
					DrawResonantText(SpeedStr, Proj.X, Proj.Y + D + 19.f * S, 11.f, S,
						ClosingSpeedCm > 80.f ? OrbMint : OrbAmber, true);
				}
				else
				{
					DrawDiamond(Proj.X, Proj.Y, D, S, Col, 1.4f * S, false, false);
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
				DrawLine(Tip.X, Tip.Y, Tail.X + Wing.X, Tail.Y + Wing.Y, Col, 2.5f * S);
				DrawLine(Tip.X, Tip.Y, Tail.X - Wing.X, Tail.Y - Wing.Y, Col, 2.5f * S);
				DrawResonantText(FormatSpaceDistance(DistCm), Tip.X, Tip.Y + 14.f * S, 12.f, S, Col, true);
			}
		};

		const TArray<FOrbitalBodyRuntime>& Bodies = Stage->GetBodies();
		for (int32 I = 0; I < Bodies.Num(); ++I)
		{
			DrawCelestialWaypoint(I, Bodies[I].CurrTransform.GetLocation(), Bodies[I].LinearVelocity, Bodies[I].AccentColor, 2400.f);
		}
		if (const AOrbitalSunActor* Sun = Stage->GetSunActor())
		{
			DrawCelestialWaypoint(Bodies.Num(), Sun->GetActorLocation(), FVector::ZeroVector, Sun->SunColor, Sun->GravityOuterRadius);
		}
	}

	// 2b. Track nearest remaining target core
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
				DrawBoxOutline(TX - 13 * S, TY - 13 * S, 26 * S, 26 * S, S, OrbAmber, 1.5f * S, false);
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
				DrawLine(TX, TY, Tail.X + Wing.X, Tail.Y + Wing.Y, OrbAmber, 3 * S);
				DrawLine(TX, TY, Tail.X - Wing.X, Tail.Y - Wing.Y, OrbAmber, 3 * S);
			}
			DrawResonantText(FormatSpaceDistance(float(Best)), TX, TY + 20 * S, 13.f, S, OrbAmber, true);
		}
	}

	// 3. Top-Center Graphic Gravity Gauge + Solar Thermal Proximity Pulse
	{
		const float Heat = Hero->GetSunHeatAlpha();
		const FLinearColor GaugeAccent = (Heat > 0.05f) ? FMath::Lerp(Accent, FLinearColor(1.f, 0.25f, 0.05f, 1.f), Heat) : Accent;
		const float BW = 186.f * S;
		const float BH = 36.f * S;
		const float BX = CX - BW * 0.5f;
		const float BY = 20.f * S;
		DrawRect(OrbPanelBg, BX, BY, BW, BH);
		DrawRect(GaugeAccent, BX, BY, BW, (2.5f + Heat * 2.5f) * S);
		DrawBoxOutline(BX, BY, BW, BH, S, FLinearColor(GaugeAccent.R, GaugeAccent.G, GaugeAccent.B, 0.45f + Heat * 0.45f), 1.f, false);

		const float GlyphX = BX + 24.f * S;
		const float GlyphY = BY + 19.f * S;
		if (bZeroG)
		{
			DrawDiamond(GlyphX, GlyphY, 8.f * S, S, GaugeAccent, 1.5f * S, false, false);
			DrawDiamond(GlyphX, GlyphY, 3.5f * S, S, GaugeAccent, 1.2f * S, false, false);
		}
		else if (Hero->GetActiveGravityShape() == EOrbitalGravityShape::CentrifugalRing)
		{
			for (int32 I = 0; I < 16; ++I)
			{
				if (I % 4 == 0) continue;
				const float A = I * PI / 8.f, B = A + PI / 8.f;
				DrawLine(GlyphX + 9*S*FMath::Cos(A), GlyphY + 9*S*FMath::Sin(A),
					GlyphX + 9*S*FMath::Cos(B), GlyphY + 9*S*FMath::Sin(B), GaugeAccent, 2*S);
			}
			DrawDiamond(GlyphX, GlyphY, 2.5f*S, S, GaugeAccent, S, true, false);
		}
		else if (Hero->GetActiveGravityShape() == EOrbitalGravityShape::SphericalPoint)
		{
			DrawDiamond(GlyphX, GlyphY, 8.5f * S, S, GaugeAccent, 1.5f * S, false, false);
			DrawDiamond(GlyphX, GlyphY, 4.f * S, S, GaugeAccent, 1.2f * S, true, false);
		}
		else
		{
			DrawLine(GlyphX, GlyphY - 7.f * S, GlyphX, GlyphY + 7.f * S, GaugeAccent, 1.8f * S);
			DrawLine(GlyphX - 5.f * S, GlyphY + 2.f * S, GlyphX, GlyphY + 7.f * S, GaugeAccent, 1.8f * S);
			DrawLine(GlyphX + 5.f * S, GlyphY + 2.f * S, GlyphX, GlyphY + 7.f * S, GaugeAccent, 1.8f * S);
		}

		const float GVal = bZeroG ? 0.f : Hero->GetActiveGravityScale();
		const FString GText = (!bZeroG && Hero->GetActiveGravityShape() != EOrbitalGravityShape::DirectionalBox)
			? FString::Printf(TEXT("%.2fG  |  %.0fm"), GVal, Hero->GetActiveSurfaceAltitude() * 0.01f)
			: FString::Printf(TEXT("%.2fG"), GVal);
		DrawResonantText(GText, BX + 44.f * S, BY + 10.f * S, 14.f, S, GaugeAccent);
	}

	// 3b. Top-Right Compact Live Solar Orrery Radar
	if (Stage)
	{
		const float RadarR = 76.f * S;
		const float RadarX = W - 48.f * S - RadarR - 10.f * S;
		const float RadarY = 20.f * S + RadarR + 10.f * S;
		DrawSolarOrrery(Stage, Hero, RadarX, RadarY, RadarR, S, false);
	}

	// 4. Bottom-Left Suit Telemetry (numeric velocity, fuel bar, 3-axis RCS bars, [V] dampener & [T] lock keycaps)
	{
		const float PW = 232.f * S;
		const float PH = 78.f * S;
		const float PX = 48.f * S;
		const float PY = H - PH - 138.f * S;
		DrawRect(OrbPanelBg, PX, PY, PW, PH);
		DrawBoxOutline(PX, PY, PW, PH, S, FLinearColor(Accent.R, Accent.G, Accent.B, 0.4f), 1.f, false);

		const float SpeedMs = Hero->GetDisplaySpeedCmPerSec() * 0.01f;
		DrawResonantText(FString::Printf(TEXT("%.1f m/s"), SpeedMs), PX + 12.f * S, PY + 8.f * S, 15.f, S, OrbWhite);

		const FLinearColor ThrusterCol = Hero->IsRetroBrakeActive() ? OrbAmber
			: ((Hero->IsBoostActive() || Hero->IsThrusterActive()) ? Accent : FLinearColor(0.32f, 0.36f, 0.42f, 0.8f));
		DrawDiamond(PX + PW - 84.f * S, PY + 17.f * S, 5.f * S, S, ThrusterCol, 1.5f * S,
			Hero->IsRetroBrakeActive() || Hero->IsBoostActive() || Hero->IsThrusterActive(), false);

		const float KeySz = 18.f * S;
		const float VY = PY + 8.f * S;
		const float TX = PX + PW - 70.f * S;
		const bool bLocked = Hero->GetLockedTargetIndex() != INDEX_NONE;
		const FLinearColor LockCol = bLocked ? Hero->GetLockedTargetAccent() : OrbWhiteDim;
		DrawBoxOutline(TX, VY, KeySz, KeySz, S, LockCol, 1.2f * S, false);
		DrawResonantText(TEXT("T"), TX + KeySz * 0.5f, VY + 2.f * S, 11.f, S, LockCol, true);

		const float VX = PX + PW - 44.f * S;
		const bool bDamp = Hero->AreDampenersEnabled();
		const FLinearColor DampCol = bDamp ? FLinearColor(0.35f, 0.95f, 0.65f, 1.f) : OrbWhiteDim;
		DrawBoxOutline(VX, VY, KeySz, KeySz, S, DampCol, 1.2f * S, false);
		DrawResonantText(TEXT("V"), VX + KeySz * 0.5f, VY + 2.f * S, 11.f, S, DampCol, true);
		DrawDiamond(VX + KeySz + 10.f * S, VY + KeySz * 0.5f, 4.2f * S, S, DampCol, 1.4f * S, bDamp, false);

		const float BarX = PX + 12.f * S;
		const float BarY = PY + 34.f * S;
		const float BarW = PW - 62.f * S;
		const float BarH = 8.f * S;
		const float Fuel = Hero->IsPiloting() ? (Hero->IsBoostActive() || Hero->IsRetroBrakeActive() ? 1.f :
			.5f * Hero->GetLocalThrustAxes().GetClampedToMaxSize(1.).Size()) : FMath::Clamp(Hero->GetJetpackFuel(), 0.f, 1.f);
		DrawRect(FLinearColor(0.08f, 0.10f, 0.14f, 0.9f), BarX, BarY, BarW, BarH);
		const FLinearColor FuelCol = Hero->IsPiloting() ? OrbMint : ((Fuel < 0.25f) ? OrbAmber : Accent);
		DrawRect(FuelCol, BarX, BarY, BarW * Fuel, BarH);
		DrawResonantText(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Fuel * 100.f)), BarX + BarW + 8.f * S, BarY - 4.f * S, 12.f, S, OrbWhiteDim);

		const FVector Axes = Hero->GetLocalThrustAxes();
		const float AxisVals[3] = { Axes.X, Axes.Y, Axes.Z };
		const float AxisW = (PW - 36.f * S) / 3.f;
		const float AxisY = PY + 54.f * S;
		for (int32 K = 0; K < 3; ++K)
		{
			const float AX = BarX + K * (AxisW + 6.f * S);
			DrawRect(FLinearColor(0.10f, 0.12f, 0.16f, 0.85f), AX, AxisY, AxisW, 6.f * S);
			const float V = FMath::Clamp(AxisVals[K], -1.f, 1.f);
			if (!FMath::IsNearlyZero(V, 0.05f))
			{
				const float HalfW = AxisW * 0.5f;
				const float FillW = FMath::Abs(V) * HalfW;
				const float FillX = (V > 0.f) ? (AX + HalfW) : (AX + HalfW - FillW);
				DrawRect(Accent, FillX, AxisY, FillW, 6.f * S);
			}
			DrawRect(OrbWhiteDim, AX + AxisW * 0.5f - 0.5f * S, AxisY - 1.f * S, 1.f * S, 8.f * S);
		}
	}

	// 5. Bottom-Right Target Core Pips (pure graphic diamond pips + numeric ratio)
	if (Stage)
	{
		const int32 Done = Stage->GetShatteredCount();
		const int32 Total = Stage->GetTotalTargetCount();
		const float RightX = W - 48.f * S;
		const float PipY = H - 154.f * S;
		const float Spacing = 18.f * S;
		const float StartX = RightX - FMath::Max(0, Total - 1) * Spacing - 56.f * S;
		for (int32 K = 0; K < Total; ++K)
		{
			const bool bShattered = K < Done;
			const float DX = StartX + K * Spacing;
			if (bShattered)
			{
				DrawDiamond(DX, PipY, 5.f * S, S, OrbWhiteDim, 1.2f * S, false);
			}
			else
			{
				DrawDiamond(DX, PipY, 6.5f * S, S, OrbAmber, 1.5f * S, true);
			}
		}
		DrawResonantText(FString::Printf(TEXT("%d/%d"), Done, Total),
			RightX - 38.f * S, PipY - 10.f * S, 15.f, S, Done >= Total ? FLinearColor(0.35f, 0.95f, 0.65f, 1.f) : OrbAmber);
	}
}

void AOrbitalHUD::DrawLayerMapOverlay(AERLayerGameModeBase* GM, float W, float H, float S)
{
	const AOrbitalGameMode* OrbGM = Cast<AOrbitalGameMode>(GM);
	const AOrbitalCharacter* Hero = PlayerOwner ? Cast<AOrbitalCharacter>(PlayerOwner->GetPawn()) : nullptr;
	const AOrbitalStageActor* Stage = OrbGM ? OrbGM->GetStageActor() : nullptr;
	if (!Stage || !Hero) return;

	DrawRect(FLinearColor(0.006f, 0.008f, 0.014f, 0.84f), 0.f, 0.f, W, H);
	const float MapR = FMath::Min(W, H) * 0.36f;
	DrawSolarOrrery(Stage, Hero, W * 0.5f, H * 0.48f, MapR, S, true);

	float SymX = 0.f;
	DrawKeycapPrompt(W * 0.5f, H - 56.f * S, S, TEXT("H"), SymX);
	DrawGateIcon(SymX, H - 56.f * S, 10.f * S, S, OrbWhite, true);
}
