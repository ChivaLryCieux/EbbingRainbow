#include "Orbital/OrbitalHUD.h"
#include "Orbital/OrbitalCharacter.h"
#include "Orbital/OrbitalGameMode.h"
#include "Orbital/OrbitalGravitySubsystem.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Orbital/OrbitalMovementComponent.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "Sanctum/SanctumRifle.h"
#include "Camera/CameraComponent.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "UI/Common/ERUIStatics.h"

void AOrbitalHUD::DrawHUD()
{
	Super::DrawHUD();

	UWorld* World = GetWorld();
	AOrbitalGameMode* GM = World ? World->GetAuthGameMode<AOrbitalGameMode>() : nullptr;
	AOrbitalCharacter* Hero = PlayerOwner ? Cast<AOrbitalCharacter>(PlayerOwner->GetPawn()) : nullptr;
	if (!Canvas || !GM || !Hero)
	{
		return;
	}

	const float W = Canvas->SizeX;
	const float H = Canvas->SizeY;
	const float S = FMath::Min(W / 1520.f, H / 870.f);
	const float CX = W * 0.5f;
	const float CY = H * 0.5f;

	const FLinearColor White(0.98f, 0.98f, 0.97f, 1.f);
	const FLinearColor WhiteDim(0.88f, 0.90f, 0.92f, 0.68f);
	const FLinearColor Cyan(0.18f, 0.85f, 1.0f, 1.f);
	const FLinearColor Amber(1.0f, 0.62f, 0.14f, 1.f);
	const FLinearColor PanelBg(0.015f, 0.020f, 0.028f, 0.72f);

	const AOrbitalGravityZone* Zone = Hero->GetActiveZone();
	const bool bZeroG = Hero->IsInZeroG();
	const FLinearColor Accent = bZeroG ? Cyan : (Zone ? Zone->GetAccentColor() : Cyan);

	auto MakeFont = [&](float Px)
	{
		return ERUI::FontBold(FMath::Max(9, FMath::RoundToInt(Px * S * 0.76f)));
	};

	auto Measure = [&](const FString& Text, const FSlateFontInfo& Font) -> FVector2D
	{
		if (Text.IsEmpty())
		{
			return FVector2D::ZeroVector;
		}
		if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
		{
			return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font);
		}
		return FVector2D(float(Text.Len()) * float(Font.Size), float(Font.Size));
	};

	auto DrawLabel = [&](const FString& Text, float X, float Y, float Size, const FLinearColor& Col, bool bCentered = false)
	{
		if (Text.IsEmpty())
		{
			return;
		}
		const FSlateFontInfo Font = MakeFont(Size);
		if (bCentered)
		{
			X -= Measure(Text, Font).X * 0.5f;
		}
		FCanvasTextItem Item(FVector2D(FMath::RoundToFloat(X), FMath::RoundToFloat(Y)), FText::FromString(Text), Font, Col);
		Item.EnableShadow(FLinearColor(0.f, 0.f, 0.f, 0.85f), FVector2D(1.5f * S, 2.0f * S));
		Canvas->DrawItem(Item);
	};

	auto DrawOutline = [&](float X, float Y, float BW, float BH, const FLinearColor& Col, float Thick)
	{
		DrawLine(X, Y, X + BW, Y, Col, Thick);
		DrawLine(X + BW, Y, X + BW, Y + BH, Col, Thick);
		DrawLine(X + BW, Y + BH, X, Y + BH, Col, Thick);
		DrawLine(X, Y + BH, X, Y, Col, Thick);
	};

	// 1. Center FPS Crosshair & Hitmarker
	{
		const float Gap = 6.f * S;
		const float Arm = 10.f * S;
		const float Thick = FMath::Max(1.2f, 1.8f * S);
		DrawLine(CX - Gap - Arm, CY, CX - Gap, CY, White, Thick);
		DrawLine(CX + Gap, CY, CX + Gap + Arm, CY, White, Thick);
		DrawLine(CX, CY - Gap - Arm, CX, CY - Gap, White, Thick);
		DrawLine(CX, CY + Gap, CX, CY + Gap + Arm, White, Thick);

		if (GM->GetHitMarkerTimer() > 0.f)
		{
			const float HM = 9.f * S;
			const float HG = 4.f * S;
			DrawLine(CX - HG - HM, CY - HG - HM, CX - HG, CY - HG, Amber, Thick * 1.2f);
			DrawLine(CX + HG, CY - HG, CX + HG + HM, CY - HG - HM, Amber, Thick * 1.2f);
			DrawLine(CX - HG - HM, CY + HG + HM, CX - HG, CY + HG, Amber, Thick * 1.2f);
			DrawLine(CX + HG, CY + HG, CX + HG + HM, CY + HG + HM, Amber, Thick * 1.2f);
		}
	}

	// 2. Zero-G Prograde (O) & Retrograde (X) Velocity Vector Indicators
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
				DrawOutline(Proj.X - R, Proj.Y - R, R * 2.f, R * 2.f, Col, 1.5f * S);
				if (!bPrograde)
				{
					DrawLine(Proj.X - R, Proj.Y - R, Proj.X + R, Proj.Y + R, Col, 1.5f * S);
					DrawLine(Proj.X + R, Proj.Y - R, Proj.X - R, Proj.Y + R, Col, 1.5f * S);
				}
				DrawLabel(bPrograde ? TEXT("PRO") : TEXT("RET"), Proj.X, Proj.Y + R + 3.f * S, 11.f, Col, true);
			};

			TryDrawMarker(VelDir, true);
			TryDrawMarker(-VelDir, false);
		}
	}

	// 2b. 3D Orbital Waypoints for distant stations & mini-planets
	if (const UOrbitalGravitySubsystem* GravSub = UOrbitalGravitySubsystem::Get(World))
	{
		const FVector HeroLoc = Hero->GetActorLocation();
		for (const TWeakObjectPtr<AOrbitalGravityZone>& WeakZone : GravSub->GetRegisteredZones())
		{
			const AOrbitalGravityZone* TargetZone = WeakZone.Get();
			if (!TargetZone || TargetZone == Zone)
			{
				continue;
			}
			const float DistCm = FVector::Dist(HeroLoc, TargetZone->GetActorLocation());
			if (!bZeroG && DistCm < 2400.f)
			{
				continue;
			}
			const FVector Proj = Canvas->Project(TargetZone->GetActorLocation());
			if (Proj.Z <= 0.f || Proj.X < 40.f || Proj.X > W - 40.f || Proj.Y < 40.f || Proj.Y > H - 40.f)
			{
				continue;
			}
			const FLinearColor ZCol = TargetZone->GetAccentColor();
			const float D = 6.f * S;
			DrawLine(Proj.X, Proj.Y - D, Proj.X + D, Proj.Y, ZCol, 1.5f * S);
			DrawLine(Proj.X + D, Proj.Y, Proj.X, Proj.Y + D, ZCol, 1.5f * S);
			DrawLine(Proj.X, Proj.Y + D, Proj.X - D, Proj.Y, ZCol, 1.5f * S);
			DrawLine(Proj.X - D, Proj.Y, Proj.X, Proj.Y - D, ZCol, 1.5f * S);

			const FString ShortLabel = FString::Printf(TEXT("%s  %.0fm"),
				*TargetZone->GetZoneLabel().Left(6), DistCm * 0.01f);
			DrawLabel(ShortLabel, Proj.X, Proj.Y + D + 3.f * S, 11.f, ZCol, true);
		}
	}

	// Track one remaining core even across a pole or a full 6DOF roll.
	if (GM->IsCampaign() && GM->GetStageActor() && Hero->GetFirstPersonCameraComponent())
	{
		const FTransform View = Hero->GetFirstPersonCameraComponent()->GetComponentTransform();
		const AOrbitalTargetCore* Nearest = nullptr;
		double Best = TNumericLimits<double>::Max();
		for (const auto& Core : GM->GetStageActor()->GetTargets())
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
			float X = Screen.X, Y = Screen.Y;
			if (Local.X > 0 && FMath::Abs(X - CX) < W * .4f && FMath::Abs(Y - CY) < H * .34f)
			{
				DrawOutline(X - 13*S, Y - 13*S, 26*S, 26*S, Amber, 1.5f*S);
			}
			else
			{
				FVector2D Dir(Local.Y, -Local.Z);
				if (!Dir.Normalize()) Dir = FVector2D(1, 0);
				const FVector2D Tip = FVector2D(CX, CY) + Dir * (H * .30f);
				const FVector2D Tail = Tip - Dir * (14*S);
				const FVector2D Wing = FVector2D(-Dir.Y, Dir.X) * (8*S);
				X = Tip.X;
				Y = Tip.Y;
				DrawLine(X, Y, Tail.X + Wing.X, Tail.Y + Wing.Y, Amber, 3*S);
				DrawLine(X, Y, Tail.X - Wing.X, Tail.Y - Wing.Y, Amber, 3*S);
			}
			DrawLabel(FString::Printf(TEXT("信标  %.0f m"), Best * .01), X, Y + 20*S, 14.f, Amber, true);
		}
	}

	// 3. Top-Center Gravity & Zone Banner
	{
		const float BW = 460.f * S;
		const float BH = 60.f * S;
		const float BX = CX - BW * 0.5f;
		const float BY = 20.f * S;
		DrawRect(PanelBg, BX, BY, BW, BH);
		DrawRect(Accent, BX, BY, BW, 3.f * S);
		DrawOutline(BX, BY, BW, BH, FLinearColor(Accent.R, Accent.G, Accent.B, 0.45f), 1.f);

		const FString ModeText = bZeroG
			? TEXT("0.00 G  ·  ZERO-G EVA 太空飘浮")
			: (Zone ? Zone->GetZoneLabel() : TEXT("人工重力"));
		DrawLabel(ModeText, CX, BY + 9.f * S, 18.f, Accent, true);

		const FVector GDir = Hero->GetActiveGravityDir();
		FString SubText;
		if (bZeroG)
		{
			SubText = TEXT("6DOF 喷气推进自由姿态  |  RMB / X 反向制动");
		}
		else if (Hero->GetActiveGravityShape() == EOrbitalGravityShape::SphericalPoint)
		{
			SubText = FString::Printf(TEXT("%.2f G 球面点源重力  |  高度 %.1fm  |  矢量 (%.2f, %.2f, %.2f)"),
				Hero->GetActiveGravityScale(), Hero->GetActiveSurfaceAltitude() * 0.01f, GDir.X, GDir.Y, GDir.Z);
		}
		else if (Hero->GetActiveGravityShape() == EOrbitalGravityShape::CentrifugalRing)
		{
			SubText = FString::Printf(TEXT("%.2f G 离心环重力  |  矢量 (%.2f, %.2f, %.2f)"),
				Hero->GetActiveGravityScale(), GDir.X, GDir.Y, GDir.Z);
		}
		else
		{
			SubText = FString::Printf(TEXT("%.2f G 定向重力  |  矢量 (%.2f, %.2f, %.2f)  |  按住 Space 喷气"),
				Hero->GetActiveGravityScale(), GDir.X, GDir.Y, GDir.Z);
		}
		DrawLabel(SubText, CX, BY + 35.f * S, 12.f, WhiteDim, true);

		const float ToastAlpha = GM->GetToastAlpha();
		if (ToastAlpha > 0.01f && !GM->GetToastText().IsEmpty())
		{
			FLinearColor ToastCol = Accent;
			ToastCol.A = ToastAlpha;
			DrawLabel(GM->GetToastText(), CX, BY + BH + 14.f * S, 18.f, ToastCol, true);
		}
	}

	// 4. Bottom-Left Suit Telemetry (Fuel, Speed, Thrusters, Dampeners)
	{
		const float PW = 330.f * S;
		const float PH = 124.f * S;
		const float PX = 24.f * S;
		const float PY = H - PH - 24.f * S;
		DrawRect(PanelBg, PX, PY, PW, PH);
		DrawOutline(PX, PY, PW, PH, FLinearColor(Accent.R, Accent.G, Accent.B, 0.4f), 1.f);

		const float SpeedMs = SpeedCm * 0.01f;
		DrawLabel(FString::Printf(TEXT("VELOCITY   %.1f m/s"), SpeedMs), PX + 14.f * S, PY + 10.f * S, 15.f, White);

		const FString StateTag = Hero->IsRetroBrakeActive() ? TEXT("[BRAKE]")
			: (Hero->IsBoostActive() ? TEXT("[BOOST]")
			: (Hero->IsThrusterActive() ? TEXT("[THRUST]") : TEXT("[DRIFT]")));
		DrawLabel(StateTag, PX + PW - 92.f * S, PY + 10.f * S, 14.f, Hero->IsRetroBrakeActive() ? Amber : Accent);

		// Fuel bar
		const float BarX = PX + 14.f * S;
		const float BarY = PY + 40.f * S;
		const float BarW = PW - 28.f * S;
		const float BarH = 12.f * S;
		const float Fuel = FMath::Clamp(Hero->GetJetpackFuel(), 0.f, 1.f);
		DrawRect(FLinearColor(0.08f, 0.10f, 0.14f, 0.9f), BarX, BarY, BarW, BarH);
		const FLinearColor FuelCol = (Fuel < 0.25f) ? Amber : Accent;
		DrawRect(FuelCol, BarX, BarY, BarW * Fuel, BarH);
		DrawLabel(FString::Printf(TEXT("JETPACK FUEL  %d%%"), FMath::RoundToInt(Fuel * 100.f)), BarX, BarY + 16.f * S, 12.f, WhiteDim);

		// 3-Axis thrust readout + Dampeners toggle
		const FVector Axes = Hero->GetLocalThrustAxes();
		DrawLabel(FString::Printf(TEXT("RCS  F/B:%+.0f  L/R:%+.0f  U/D:%+.0f"), Axes.X, Axes.Y, Axes.Z),
			BarX, PY + 78.f * S, 12.f, WhiteDim);
		DrawLabel(Hero->AreDampenersEnabled() ? TEXT("[V] 惯性阻尼: ON") : TEXT("[V] 惯性阻尼: OFF (纯牛顿漂浮)"),
			BarX, PY + 98.f * S, 12.f, Hero->AreDampenersEnabled() ? FLinearColor(0.35f, 0.95f, 0.65f, 1.f) : WhiteDim);
	}

	// 5. Bottom-Right Weapon & Target Core Counter
	{
		const float PW = 260.f * S;
		const float PH = 96.f * S;
		const float PX = W - PW - 24.f * S;
		const float PY = H - PH - 24.f * S;
		DrawRect(PanelBg, PX, PY, PW, PH);
		DrawOutline(PX, PY, PW, PH, FLinearColor(Accent.R, Accent.G, Accent.B, 0.4f), 1.f);

		if (const ASanctumRifle* Rifle = Hero->GetSanctumRifle())
		{
			if (Rifle->IsReloading())
			{
				DrawLabel(TEXT("RELOADING..."), PX + 16.f * S, PY + 14.f * S, 18.f, Amber);
				DrawRect(Accent, PX + 16.f * S, PY + 42.f * S, (PW - 32.f * S) * Rifle->GetReloadProgress(), 6.f * S);
			}
			else
			{
				DrawLabel(FString::Printf(TEXT("AMMO  %02d / %02d"), Rifle->GetBulletCount(), Rifle->GetMagazineSize()),
					PX + 16.f * S, PY + 14.f * S, 18.f, White);
			}
		}

		if (const AOrbitalStageActor* Stage = GM->GetStageActor())
		{
			const int32 Done = Stage->GetShatteredCount();
			const int32 Total = Stage->GetTotalTargetCount();
			DrawLabel(FString::Printf(TEXT("TARGET CORES  %d / %d"), Done, Total),
				PX + 16.f * S, PY + 56.f * S, 15.f, Done >= Total ? FLinearColor(0.35f, 0.95f, 0.65f, 1.f) : Accent);
		}
	}

	// 6. Top-Left Controls Guide
	if (GM->ShouldShowControlsHelp())
	{
		const float PX = 24.f * S;
		const float PY = 20.f * S;
		const float PW = 305.f * S;
		const float PH = 186.f * S;
		DrawRect(PanelBg, PX, PY, PW, PH);
		DrawOutline(PX, PY, PW, PH, FLinearColor(1.f, 1.f, 1.f, 0.18f), 1.f);

		DrawLabel(TEXT("ORBITAL 6DOF CONTROLS  [H 隐藏]"), PX + 12.f * S, PY + 10.f * S, 13.f, Accent);
		DrawLabel(TEXT("WASD          平移 / 0G 前后左右喷气"), PX + 12.f * S, PY + 34.f * S, 12.f, WhiteDim);
		DrawLabel(TEXT("Space / Ctrl  跳跃(重力) / 上升下降(0G)"), PX + 12.f * S, PY + 54.f * S, 12.f, WhiteDim);
		DrawLabel(TEXT("Q / E         0G 顺逆时针滚转 (360° 无锁)"), PX + 12.f * S, PY + 74.f * S, 12.f, WhiteDim);
		DrawLabel(TEXT("Shift         冲刺 / 0G 强力推进"), PX + 12.f * S, PY + 94.f * S, 12.f, WhiteDim);
		DrawLabel(TEXT("RMB / X       0G 反向制动（消速度）"), PX + 12.f * S, PY + 114.f * S, 12.f, WhiteDim);
		DrawLabel(TEXT("LMB / R       射击目标核心 / 换弹"), PX + 12.f * S, PY + 134.f * S, 12.f, WhiteDim);
		DrawLabel(TEXT("V / F         切换惯性阻尼 / 召回主舱"), PX + 12.f * S, PY + 154.f * S, 12.f, WhiteDim);
	}
}
