#include "Orbital/OrbitalHUD.h"
#include "Orbital/OrbitalCharacter.h"
#include "Orbital/OrbitalGameMode.h"
#include "Orbital/OrbitalGravitySubsystem.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Orbital/OrbitalSceneBuilder.h"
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
	const FLinearColor OrbPanelBg(0.015f, 0.020f, 0.028f, 0.72f);

	FLinearColor ResolveOrbitalAccent(const AOrbitalCharacter* Hero)
	{
		if (!Hero) return OrbCyan;
		const AOrbitalGravityZone* Zone = Hero->GetActiveZone();
		return Hero->IsInZeroG() ? OrbCyan : (Zone ? Zone->GetAccentColor() : OrbCyan);
	}
}

bool AOrbitalHUD::ShouldDrawLayerHUD(const AERLayerGameModeBase* GM) const
{
	const AOrbitalGameMode* OrbGM = Cast<AOrbitalGameMode>(GM);
	return OrbGM != nullptr && OrbGM->IsEntered() && Cast<AOrbitalCharacter>(PlayerOwner ? PlayerOwner->GetPawn() : nullptr) != nullptr;
}

void AOrbitalHUD::DrawCrosshair(AERLayerGameModeBase* GM, float CX, float CY, float S)
{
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

	// 1. Zero-G Prograde (O) & Retrograde (X) Velocity Vector Indicators
	const FVector Vel = Hero->GetVelocity();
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
				const FLinearColor Col = bPrograde ? FLinearColor(0.24f, 0.94f, 0.72f, 0.9f) : FLinearColor(1.0f, 0.42f, 0.20f, 0.9f);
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

	// 2. 3D Orbital Waypoints for distant stations & mini-planets
	if (const UOrbitalGravitySubsystem* GravSub = UOrbitalGravitySubsystem::Get(World))
	{
		const FVector HeroLoc = Hero->GetActorLocation();
		for (const TWeakObjectPtr<AOrbitalGravityZone>& WeakZone : GravSub->GetRegisteredZones())
		{
			const AOrbitalGravityZone* TargetZone = WeakZone.Get();
			if (!TargetZone || TargetZone == Zone) continue;
			const float DistCm = FVector::Dist(HeroLoc, TargetZone->GetActorLocation());
			if (!bZeroG && DistCm < 2400.f) continue;
			const FVector Proj = Canvas->Project(TargetZone->GetActorLocation());
			if (Proj.Z <= 0.f || Proj.X < 40.f || Proj.X > W - 40.f || Proj.Y < 40.f || Proj.Y > H - 40.f) continue;

			const FLinearColor ZCol = TargetZone->GetAccentColor();
			const float D = 6.f * S;
			DrawDiamond(Proj.X, Proj.Y, D, S, ZCol, 1.5f * S, false, false);
			DrawResonantText(FString::Printf(TEXT("%.0fm"), DistCm * 0.01f), Proj.X, Proj.Y + D + 3.f * S, 11.f, S, ZCol, true);
		}
	}

	// 2b. Track nearest remaining target core
	if (OrbGM->IsCampaign() && OrbGM->GetStageActor() && Hero->GetFirstPersonCameraComponent())
	{
		const FTransform View = Hero->GetFirstPersonCameraComponent()->GetComponentTransform();
		const AOrbitalTargetCore* Nearest = nullptr;
		double Best = TNumericLimits<double>::Max();
		for (const auto& Core : OrbGM->GetStageActor()->GetTargets())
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
			DrawResonantText(FString::Printf(TEXT("%.0fm"), Best * 0.01), TX, TY + 20 * S, 13.f, S, OrbAmber, true);
		}
	}

	// 3. Top-Center Graphic Gravity Gauge (glyph + G / altitude numeric only)
	{
		const float BW = 176.f * S;
		const float BH = 36.f * S;
		const float BX = CX - BW * 0.5f;
		const float BY = 20.f * S;
		DrawRect(OrbPanelBg, BX, BY, BW, BH);
		DrawRect(Accent, BX, BY, BW, 2.5f * S);
		DrawBoxOutline(BX, BY, BW, BH, S, FLinearColor(Accent.R, Accent.G, Accent.B, 0.45f), 1.f, false);

		const float GlyphX = BX + 24.f * S;
		const float GlyphY = BY + 19.f * S;
		if (bZeroG)
		{
			DrawDiamond(GlyphX, GlyphY, 8.f * S, S, Accent, 1.5f * S, false, false);
			DrawDiamond(GlyphX, GlyphY, 3.5f * S, S, Accent, 1.2f * S, false, false);
		}
		else if (Hero->GetActiveGravityShape() == EOrbitalGravityShape::CentrifugalRing)
		{
			for (int32 I = 0; I < 16; ++I)
			{
				if (I % 4 == 0) continue;
				const float A = I * PI / 8.f, B = A + PI / 8.f;
				DrawLine(GlyphX + 9*S*FMath::Cos(A), GlyphY + 9*S*FMath::Sin(A),
					GlyphX + 9*S*FMath::Cos(B), GlyphY + 9*S*FMath::Sin(B), Accent, 2*S);
			}
			DrawDiamond(GlyphX, GlyphY, 2.5f*S, S, Accent, S, true, false);
		}
		else if (Hero->GetActiveGravityShape() == EOrbitalGravityShape::SphericalPoint)
		{
			DrawDiamond(GlyphX, GlyphY, 8.5f * S, S, Accent, 1.5f * S, false, false);
			DrawDiamond(GlyphX, GlyphY, 4.f * S, S, Accent, 1.2f * S, true, false);
		}
		else
		{
			DrawLine(GlyphX, GlyphY - 7.f * S, GlyphX, GlyphY + 7.f * S, Accent, 1.8f * S);
			DrawLine(GlyphX - 5.f * S, GlyphY + 2.f * S, GlyphX, GlyphY + 7.f * S, Accent, 1.8f * S);
			DrawLine(GlyphX + 5.f * S, GlyphY + 2.f * S, GlyphX, GlyphY + 7.f * S, Accent, 1.8f * S);
		}

		const float GVal = bZeroG ? 0.f : Hero->GetActiveGravityScale();
		const FString GText = (!bZeroG && Hero->GetActiveGravityShape() != EOrbitalGravityShape::DirectionalBox)
			? FString::Printf(TEXT("%.2fG  |  %.0fm"), GVal, Hero->GetActiveSurfaceAltitude() * 0.01f)
			: FString::Printf(TEXT("%.2fG"), GVal);
		DrawResonantText(GText, BX + 44.f * S, BY + 10.f * S, 14.f, S, Accent);
	}

	// 4. Bottom-Left Suit Telemetry (numeric velocity, fuel bar, 3-axis RCS bars, [V] dampener dot)
	{
		const float PW = 232.f * S;
		const float PH = 78.f * S;
		const float PX = 48.f * S;
		const float PY = H - PH - 138.f * S;
		DrawRect(OrbPanelBg, PX, PY, PW, PH);
		DrawBoxOutline(PX, PY, PW, PH, S, FLinearColor(Accent.R, Accent.G, Accent.B, 0.4f), 1.f, false);

		const float SpeedMs = SpeedCm * 0.01f;
		DrawResonantText(FString::Printf(TEXT("%.1f m/s"), SpeedMs), PX + 12.f * S, PY + 8.f * S, 15.f, S, OrbWhite);

		const FLinearColor ThrusterCol = Hero->IsRetroBrakeActive() ? OrbAmber
			: ((Hero->IsBoostActive() || Hero->IsThrusterActive()) ? Accent : FLinearColor(0.32f, 0.36f, 0.42f, 0.8f));
		DrawDiamond(PX + PW - 64.f * S, PY + 17.f * S, 5.f * S, S, ThrusterCol, 1.5f * S,
			Hero->IsRetroBrakeActive() || Hero->IsBoostActive() || Hero->IsThrusterActive(), false);

		const float KeySz = 18.f * S;
		const float VX = PX + PW - 48.f * S;
		const float VY = PY + 8.f * S;
		const bool bDamp = Hero->AreDampenersEnabled();
		const FLinearColor DampCol = bDamp ? FLinearColor(0.35f, 0.95f, 0.65f, 1.f) : OrbWhiteDim;
		DrawBoxOutline(VX, VY, KeySz, KeySz, S, DampCol, 1.2f * S, false);
		DrawResonantText(TEXT("V"), VX + KeySz * 0.5f, VY + 2.f * S, 11.f, S, DampCol, true);
		DrawDiamond(VX + KeySz + 11.f * S, VY + KeySz * 0.5f, 4.5f * S, S, DampCol, 1.4f * S, bDamp, false);

		const float BarX = PX + 12.f * S;
		const float BarY = PY + 34.f * S;
		const float BarW = PW - 62.f * S;
		const float BarH = 8.f * S;
		const float Fuel = FMath::Clamp(Hero->GetJetpackFuel(), 0.f, 1.f);
		DrawRect(FLinearColor(0.08f, 0.10f, 0.14f, 0.9f), BarX, BarY, BarW, BarH);
		const FLinearColor FuelCol = (Fuel < 0.25f) ? OrbAmber : Accent;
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
	if (const AOrbitalStageActor* Stage = OrbGM->GetStageActor())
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
