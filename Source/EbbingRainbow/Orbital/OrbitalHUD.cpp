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
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
	// 与共通战斗 HUD 同一套《控制:共振》式排印：石膏白 + 黑色错位阴影，无底板。
	// 金色只留给玩家与关键强调，危险状态才使用红色。
	const FLinearColor OrbWhite(0.99f, 0.99f, 0.98f, 1.f);
	const FLinearColor OrbWhiteDim(0.92f, 0.92f, 0.90f, 0.62f);
	const FLinearColor OrbWhiteGhost(0.92f, 0.92f, 0.90f, 0.28f);
	const FLinearColor OrbGold(0.96f, 0.56f, 0.04f, 1.f);
	const FLinearColor OrbDanger(0.84f, 0.05f, 0.03f, 1.f);
	const FLinearColor OrbInk(0.006f, 0.007f, 0.009f, 1.f);
	const FLinearColor OrbBarInk(0.f, 0.f, 0.f, 0.45f);
	const FLinearColor OrbBarShadow(0.f, 0.f, 0.f, 0.58f);

	FString FormatSpaceDistance(float DistCm)
	{
		const float Meters = DistCm * 0.01f;
		if (Meters >= 1000.f)
		{
			return FString::Printf(TEXT("%.2fkm"), Meters * 0.001f);
		}
		return FString::Printf(TEXT("%.0fm"), Meters);
	}

	/** 实心三角图元：逐行填充并带黑色错位阴影，用作星图上的金色玩家朝向符号。 */
	void DrawFilledTriangle(
		AHUD* HUD,
		const FVector2D& A,
		const FVector2D& B,
		const FVector2D& C,
		float S,
		FLinearColor Color)
	{
		if (!HUD) return;
		const FVector2D V[3] = { A, B, C };
		const float MinY = FMath::Min(A.Y, FMath::Min(B.Y, C.Y));
		const float MaxY = FMath::Max(A.Y, FMath::Max(B.Y, C.Y));
		const float Step = FMath::Max(1.f, S);
		auto Fill = [&](float OffX, float OffY, const FLinearColor& Col)
		{
			for (float Y = MinY; Y <= MaxY; Y += Step)
			{
				float MinX = TNumericLimits<float>::Max();
				float MaxX = TNumericLimits<float>::Lowest();
				for (int32 I = 0; I < 3; ++I)
				{
					const FVector2D& P = V[I];
					const FVector2D& Q = V[(I + 1) % 3];
					const float PY = P.Y + OffY;
					const float QY = Q.Y + OffY;
					if (Y < FMath::Min(PY, QY) || Y > FMath::Max(PY, QY)) continue;
					const float Denom = QY - PY;
					const float T = FMath::IsNearlyZero(Denom) ? 0.f : (Y - PY) / Denom;
					const float X = FMath::Lerp(P.X + OffX, Q.X + OffX, T);
					MinX = FMath::Min(MinX, X);
					MaxX = FMath::Max(MaxX, X);
				}
				if (MaxX > MinX)
				{
					HUD->DrawRect(Col, MinX, Y, MaxX - MinX, Step + 0.5f);
				}
			}
		};
		FLinearColor Sh = Color;
		Sh.R = Sh.G = Sh.B = 0.f;
		Sh.A = FMath::Clamp(Color.A * 0.80f, 0.f, 0.92f);
		Fill(1.5f * S, 2.0f * S, Sh);
		Fill(0.f, 0.f, Color);
	}
}

bool AOrbitalHUD::ShouldDrawLayerHUD(const AERLayerGameModeBase* GM) const
{
	const AOrbitalGameMode* OrbGM = Cast<AOrbitalGameMode>(GM);
	return OrbGM != nullptr && OrbGM->IsEntered() && Cast<AOrbitalCharacter>(PlayerOwner ? PlayerOwner->GetPawn() : nullptr) != nullptr;
}

void AOrbitalHUD::DrawCrosshair(AERLayerGameModeBase* GM, float CX, float CY, float S)
{
	if (GM->GetSanctum()) return Super::DrawCrosshair(GM, CX, CY, S);
	const auto* Pilot = PlayerOwner ? Cast<AOrbitalCharacter>(PlayerOwner->GetPawn()) : nullptr;
	if (Pilot && Pilot->IsPiloting())
	{
		for (float Side : {-1.f, 1.f})
		{
			DrawShadowLine(CX+Side*6*S, CY+4*S, CX+Side*16*S, CY-3*S, S, OrbWhite, 1.5f*S);
			DrawShadowLine(CX+Side*16*S, CY-3*S, CX+Side*34*S, CY-3*S, S, OrbWhite, 1.5f*S);
		}
		DrawDiamond(CX, CY, 2.f*S, S, OrbGold, S, true, true);
		return;
	}
	const float Gap = 6.f * S;
	const float Arm = 10.f * S;
	const float Thick = FMath::Max(1.2f, 1.8f * S);
	DrawShadowLine(CX - Gap - Arm, CY, CX - Gap, CY, S, OrbWhite, Thick);
	DrawShadowLine(CX + Gap, CY, CX + Gap + Arm, CY, S, OrbWhite, Thick);
	DrawShadowLine(CX, CY - Gap - Arm, CX, CY - Gap, S, OrbWhite, Thick);
	DrawShadowLine(CX, CY + Gap, CX, CY + Gap + Arm, S, OrbWhite, Thick);

	if (GM->GetHitMarkerTime() > 0.f)
	{
		const float HM = 9.f * S;
		const float HG = 4.f * S;
		DrawShadowLine(CX - HG - HM, CY - HG - HM, CX - HG, CY - HG, S, OrbGold, Thick * 1.2f);
		DrawShadowLine(CX + HG, CY - HG, CX + HG + HM, CY - HG - HM, S, OrbGold, Thick * 1.2f);
		DrawShadowLine(CX - HG - HM, CY + HG + HM, CX - HG, CY + HG, S, OrbGold, Thick * 1.2f);
		DrawShadowLine(CX + HG, CY + HG, CX + HG + HM, CY + HG + HM, S, OrbGold, Thick * 1.2f);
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

	// 1. 纯白轨道曲线：无底板、无彩色强调，黑色错位阴影保证亮背景上的可读性。
	TArray<FVector> PathPts;
	const int32 PathSteps = bFullMap ? 96 : 56;
	const float PathAlpha = bFullMap ? 0.62f : 0.50f;
	const FLinearColor PathCol(OrbWhite.R, OrbWhite.G, OrbWhite.B, PathAlpha);
	const float PathThick = bFullMap ? 1.5f * S : 1.0f * S;
	for (const FOrbitalBodyRuntime& Body : Bodies)
	{
		Body.Orbit.SampleOrbitPath(SunLoc, PathSteps, PathPts);
		for (int32 I = 0; I < PathPts.Num(); ++I)
		{
			const FVector2D A = WorldToMap(PathPts[I]);
			const FVector2D B = WorldToMap(PathPts[(I + 1) % PathPts.Num()]);
			DrawShadowLine(A.X, A.Y, B.X, B.Y, S, PathCol, PathThick);
		}
	}

	// 2. Central Sun
	const double SunRadius = Stage->GetSunActor() ? Stage->GetSunActor()->SunRadius : 0.0;
	const float SunR = FMath::Max(bFullMap ? 9.f * S : 4.5f * S, float(SunRadius * Scale));
	DrawDiamond(CenterX, CenterY, SunR, S, OrbWhite, 1.4f * S, true, true);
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
			DrawDiamond(Pos.X, Pos.Y, IconR, S, OrbWhite, 1.4f * S, true, true);
			if (Body.Orbit.OrbitIndex == 3)
			{
				// Glacier dust ring line across the planet icon
				DrawShadowLine(Pos.X - IconR * 1.65f, Pos.Y - IconR * 0.55f,
					Pos.X + IconR * 1.65f, Pos.Y + IconR * 0.55f, S, OrbWhiteDim, 1.3f * S);
			}
		}
		else if (Body.BodyKind == EOrbitalBodyKind::Reliquary)
		{
			for (float R : {IconR, IconR * .42f})
				DrawBoxOutline(Pos.X - R, Pos.Y - R, R * 2.f, R * 2.f, S, OrbWhite, 1.4f * S);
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
			DrawShadowLine(P1.X, P1.Y, P2.X, P2.Y, S, OrbWhite, 1.6f * S);
			DrawShadowLine(P2.X, P2.Y, P3.X, P3.Y, S, OrbWhite, 1.6f * S);
			DrawShadowLine(P3.X, P3.Y, P4.X, P4.Y, S, OrbWhite, 1.6f * S);
			DrawShadowLine(P4.X, P4.Y, P1.X, P1.Y, S, OrbWhite, 1.6f * S);
		}
		else
		{
			// Wheel station double-diamond + axle ticks
			DrawDiamond(Pos.X, Pos.Y, IconR * 1.2f, S, OrbWhite, 1.5f * S, false, true);
			DrawDiamond(Pos.X, Pos.Y, IconR * 0.45f, S, OrbWhite, 1.2f * S, true, true);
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
				DrawDiamond(CX, Pos.Y - IconR - 8.f * S, 3.2f * S, S, OrbWhite, 1.2f * S, true, true);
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
	DrawFilledTriangle(this, Tip, LeftW, RightW, S, OrbGold);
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

	// 1. Zero-G Prograde (O) & Retrograde (X) Velocity Vector Indicators (relative to locked target in deep space, or active frame)
	const FVector RawVel = Hero->GetVelocity();
	const bool bTargetRelVel = bZeroG && Hero->GetReferenceBodyIndex() == INDEX_NONE && Hero->GetLockedTargetIndex() != INDEX_NONE;
	const FVector Vel = bTargetRelVel ? (RawVel - Hero->GetLockedTargetVelocity()) : RawVel;
	const float SpeedCm = Vel.Size();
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
				const FLinearColor Col = bPrograde ? OrbWhite : OrbDanger;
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

	// 2. 3D Orbital Waypoints & Outer Wilds Target Lock-On Telemetry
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
						ClosingSpeedCm > 80.f ? OrbDanger : OrbWhite, true);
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

	// 3. Top-Center Graphic Gravity Gauge + Solar Thermal Proximity Pulse
	{
		const float Heat = Hero->GetSunHeatAlpha();
		const FLinearColor GaugeCol = (Heat > 0.05f) ? FMath::Lerp(OrbWhite, OrbDanger, Heat) : OrbWhite;
		const bool bHasGravity = Hero->GetActiveGravityScale() > 0.01f;
		const float GVal = bHasGravity ? Hero->GetActiveGravityScale() : 0.f;
		const FString GText = (bHasGravity && Hero->GetActiveGravityShape() != EOrbitalGravityShape::DirectionalBox)
			? FString::Printf(TEXT("%.2fG  |  %.0fm"), GVal, Hero->GetActiveSurfaceAltitude() * 0.01f)
			: FString::Printf(TEXT("%.2fG"), GVal);

		// 无底板：图标 + 读数 + 细线，整体居中，白字叠黑色错位阴影。
		const FVector2D TextSize = MeasureTextSize(GText, MakeScaledFont(14.f, S));
		const float GroupW = 28.f * S + TextSize.X;
		const float StartX = CX - GroupW * 0.5f;
		const float GlyphX = StartX + 9.f * S;
		const float GlyphY = 32.f * S;
		const float TextX = StartX + 28.f * S;
		const float TextY = GlyphY - TextSize.Y * 0.5f;
		if (!bHasGravity)
		{
			DrawDiamond(GlyphX, GlyphY, 8.f * S, S, GaugeCol, 1.5f * S, false, true);
			DrawDiamond(GlyphX, GlyphY, 3.5f * S, S, GaugeCol, 1.2f * S, false, true);
		}
		else if (Hero->GetActiveGravityShape() == EOrbitalGravityShape::CentrifugalRing)
		{
			for (int32 I = 0; I < 16; ++I)
			{
				if (I % 4 == 0) continue;
				const float A = I * PI / 8.f, B = A + PI / 8.f;
				DrawShadowLine(GlyphX + 9*S*FMath::Cos(A), GlyphY + 9*S*FMath::Sin(A),
					GlyphX + 9*S*FMath::Cos(B), GlyphY + 9*S*FMath::Sin(B), S, GaugeCol, 2*S);
			}
			DrawDiamond(GlyphX, GlyphY, 2.5f*S, S, GaugeCol, S, true, true);
		}
		else if (Hero->GetActiveGravityShape() == EOrbitalGravityShape::SphericalPoint)
		{
			DrawDiamond(GlyphX, GlyphY, 8.5f * S, S, GaugeCol, 1.5f * S, false, true);
			DrawDiamond(GlyphX, GlyphY, 4.f * S, S, GaugeCol, 1.2f * S, true, true);
		}
		else
		{
			DrawShadowLine(GlyphX, GlyphY - 7.f * S, GlyphX, GlyphY + 7.f * S, S, GaugeCol, 1.8f * S);
			DrawShadowLine(GlyphX - 5.f * S, GlyphY + 2.f * S, GlyphX, GlyphY + 7.f * S, S, GaugeCol, 1.8f * S);
			DrawShadowLine(GlyphX + 5.f * S, GlyphY + 2.f * S, GlyphX, GlyphY + 7.f * S, S, GaugeCol, 1.8f * S);
		}

		DrawResonantText(GText, TextX, TextY, 14.f, S, GaugeCol);
		DrawShadowLine(StartX, GlyphY + 12.f * S, StartX + GroupW, GlyphY + 12.f * S, S,
			FLinearColor(OrbWhite.R, OrbWhite.G, OrbWhite.B, 0.42f), 1.2f * S);
	}

	// 3b. Top-Right Compact Live Solar Orrery Radar
	if (Stage)
	{
		const float RadarR = 78.f * S;
		const float RadarX = W - 48.f * S - RadarR;
		const float RadarY = 24.f * S + RadarR;
		DrawSolarOrrery(Stage, Hero, RadarX, RadarY, RadarR, S, false);
	}

	// 4. Bottom-Left Suit Telemetry (numeric velocity, fuel bar, 3-axis RCS bars, [V] dampener & [T] lock keycaps)
	{
		const float PW = 232.f * S;
		const float PH = 78.f * S;
		const float PX = 48.f * S;
		const float PY = H - PH - 138.f * S;

		const float SpeedMs = Hero->GetDisplaySpeedCmPerSec() * 0.01f;
		DrawResonantText(FString::Printf(TEXT("%.1f m/s"), SpeedMs), PX + 12.f * S, PY + 8.f * S, 15.f, S, OrbWhite);

		const FLinearColor ThrusterCol = Hero->IsRetroBrakeActive() ? OrbDanger
			: ((Hero->IsBoostActive() || Hero->IsThrusterActive()) ? OrbGold : OrbWhiteGhost);
		DrawDiamond(PX + PW - 84.f * S, PY + 17.f * S, 5.f * S, S, ThrusterCol, 1.5f * S,
			Hero->IsRetroBrakeActive() || Hero->IsBoostActive() || Hero->IsThrusterActive(), true);

		const float KeySz = 18.f * S;
		const float VY = PY + 8.f * S;
		const float TX = PX + PW - 70.f * S;
		const bool bLocked = Hero->GetLockedTargetIndex() != INDEX_NONE;
		const FLinearColor LockCol = bLocked ? OrbGold : OrbWhiteDim;
		DrawBoxOutline(TX, VY, KeySz, KeySz, S, LockCol, 1.2f * S);
		DrawResonantText(TEXT("T"), TX + KeySz * 0.5f, VY + 2.f * S, 11.f, S, LockCol, true);

		const float VX = PX + PW - 44.f * S;
		const bool bDamp = Hero->AreDampenersEnabled();
		const FLinearColor DampCol = bDamp ? OrbWhite : OrbWhiteDim;
		DrawBoxOutline(VX, VY, KeySz, KeySz, S, DampCol, 1.2f * S);
		DrawResonantText(TEXT("V"), VX + KeySz * 0.5f, VY + 2.f * S, 11.f, S, DampCol, true);
		DrawDiamond(VX + KeySz + 10.f * S, VY + KeySz * 0.5f, 4.2f * S, S, DampCol, 1.4f * S, bDamp, true);

		const float BarX = PX + 12.f * S;
		const float BarY = PY + 34.f * S;
		const float BarW = PW - 62.f * S;
		const float BarH = 8.f * S;
		const float Fuel = Hero->IsPiloting() ? (Hero->IsBoostActive() || Hero->IsRetroBrakeActive() ? 1.f :
			.5f * Hero->GetLocalThrustAxes().GetClampedToMaxSize(1.).Size()) : FMath::Clamp(Hero->GetJetpackFuel(), 0.f, 1.f);
		// 与生命条同款：黑色底衬 + 纯白当前值，空槽保持透出场景。
		DrawRect(OrbBarShadow, BarX + 1.5f * S, BarY + 2.f * S, BarW, BarH);
		DrawRect(OrbBarInk, BarX, BarY, BarW, BarH);
		const FLinearColor FuelCol = (Fuel < 0.25f) ? OrbDanger : OrbWhite;
		DrawRect(FuelCol, BarX, BarY, BarW * Fuel, BarH);
		DrawResonantText(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Fuel * 100.f)), BarX + BarW + 8.f * S, BarY - 4.f * S, 12.f, S, OrbWhite);

		const FVector Axes = Hero->GetLocalThrustAxes();
		const float AxisVals[3] = { Axes.X, Axes.Y, Axes.Z };
		const float AxisW = (PW - 36.f * S) / 3.f;
		const float AxisY = PY + 54.f * S;
		for (int32 K = 0; K < 3; ++K)
		{
			const float AX = BarX + K * (AxisW + 6.f * S);
			DrawRect(OrbBarShadow, AX + 1.5f * S, AxisY + 2.f * S, AxisW, 6.f * S);
			DrawRect(OrbBarInk, AX, AxisY, AxisW, 6.f * S);
			const float V = FMath::Clamp(AxisVals[K], -1.f, 1.f);
			if (!FMath::IsNearlyZero(V, 0.05f))
			{
				const float HalfW = AxisW * 0.5f;
				const float FillW = FMath::Abs(V) * HalfW;
				const float FillX = (V > 0.f) ? (AX + HalfW) : (AX + HalfW - FillW);
				DrawRect(OrbWhite, FillX, AxisY, FillW, 6.f * S);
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
				DrawDiamond(DX, PipY, 5.f * S, S, OrbWhiteGhost, 1.2f * S, false);
			}
			else
			{
				DrawDiamond(DX, PipY, 6.5f * S, S, OrbWhite, 1.5f * S, true);
			}
		}
		DrawResonantText(FString::Printf(TEXT("%d/%d"), Done, Total),
			RightX - 38.f * S, PipY - 10.f * S, 15.f, S, OrbWhite);
	}
}

void AOrbitalHUD::DrawLayerMapOverlay(AERLayerGameModeBase* GM, float W, float H, float S)
{
	if (GM->GetSanctum()) return Super::DrawLayerMapOverlay(GM, W, H, S);
	const AOrbitalGameMode* OrbGM = Cast<AOrbitalGameMode>(GM);
	const AOrbitalCharacter* Hero = PlayerOwner ? Cast<AOrbitalCharacter>(PlayerOwner->GetPawn()) : nullptr;
	const AOrbitalStageActor* Stage = OrbGM ? OrbGM->GetStageActor() : nullptr;
	if (!Stage || !Hero) return;

	DrawRect(FLinearColor(OrbInk.R, OrbInk.G, OrbInk.B, 0.84f), 0.f, 0.f, W, H);
	const float MapR = FMath::Min(W, H) * 0.36f;
	DrawSolarOrrery(Stage, Hero, W * 0.5f, H * 0.48f, MapR, S, true);

	float SymX = 0.f;
	DrawKeycapPrompt(W * 0.5f, H - 56.f * S, S, TEXT("H"), SymX);
	DrawGateIcon(SymX, H - 56.f * S, 10.f * S, S, OrbWhite, true);
}
