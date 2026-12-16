#include "Orbital/OrbitalGameMode.h"
#include "Orbital/OrbitalCharacter.h"
#include "Orbital/OrbitalGravitySubsystem.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Orbital/OrbitalHUD.h"
#include "Orbital/OrbitalMovementComponent.h"
#include "Orbital/OrbitalPlayerController.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "Sanctum/SanctumRifle.h"
#include "Sanctum/SanctumPlan.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/CameraComponent.h"
#include "Core/ERLog.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

AOrbitalGameMode::AOrbitalGameMode()
{
	DefaultPawnClass = AOrbitalCharacter::StaticClass();
	PlayerControllerClass = AOrbitalPlayerController::StaticClass();
	HUDClass = AOrbitalHUD::StaticClass();

	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
}

void AOrbitalGameMode::StartPlay()
{
	if (UWorld* World = GetWorld())
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		StageActor = World->SpawnActor<AOrbitalStageActor>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
		if (StageActor)
		{
			StageActor->BuildOrbitalDemo();
		}
	}

	Super::StartPlay();

	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return;
	}

	if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
	{
		struct FInputSpec { const TCHAR* Path; int32 Priority; };
		const FInputSpec Specs[] = {
			{ TEXT("/Game/Input/IMC_Default.IMC_Default"), 0 },
			{ TEXT("/Game/Input/IMC_MouseLook.IMC_MouseLook"), 0 },
			{ TEXT("/Game/Variant_Shooter/Input/IMC_Weapons.IMC_Weapons"), 1 }
		};
		for (const FInputSpec& Spec : Specs)
		{
			if (UInputMappingContext* MC = LoadObject<UInputMappingContext>(nullptr, Spec.Path))
			{
				if (!Sub->HasMappingContext(MC))
				{
					Sub->AddMappingContext(MC, Spec.Priority);
					RegisteredInputs.Add(MC);
				}
			}
		}
	}

	PC->SetInputMode(FInputModeGameOnly());
	PC->bShowMouseCursor = false;

	if (AOrbitalCharacter* Hero = Cast<AOrbitalCharacter>(PC->GetPawn()))
	{
		Hero->SetSpawnHome(FVector(-550.f, 0.f, 112.f), FQuat::Identity);
		if (UCameraComponent* Cam = Hero->GetFirstPersonCameraComponent())
		{
			Cam->PostProcessSettings.bOverride_MotionBlurAmount = true;
			Cam->PostProcessSettings.MotionBlurAmount = 0.f;
			Cam->SetFieldOfView(94.f);
		}
	}

	bCampaign = UGameplayStatics::HasOption(OptionsString, TEXT("FromNature"));
	if (bCampaign)
	{
		const auto Run = ER::Sanctum::FRun::FromTravel(OptionsString);
		if (auto* Hero = Cast<AOrbitalCharacter>(PC->GetPawn()))
			if (auto* Rifle = Hero->GetSanctumRifle()) Rifle->SetTravelBonuses(Run.Power, Run.Haste);
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Campaign power=%d haste=%d hp=%d"), Run.Power, Run.Haste, Run.Vigor);
		ShowToast(TEXT("03   轨道   /   击碎全部信标核心"), 5.f);
	}
	else ShowToast(TEXT("已进入轨道测试站 · 离开舱门即进入 0G 太空飘浮"), 4.2f);

#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(), TEXT("ViewSmoke")) && FParse::Param(FCommandLine::Get(), TEXT("nullrhi")))
	{
		StartViewSmoke();
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("OrbitalSmoke")))
	{
		bSmokeActive = true;
		SmokePhase = 0;
		SmokePhaseTime = 0.f;
		SmokeFrames = 0;
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Smoke started"));
	}
#endif
}

void AOrbitalGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
			{
				for (UInputMappingContext* MC : RegisteredInputs)
				{
					if (MC)
					{
						Sub->RemoveMappingContext(MC);
					}
				}
			}
		}
	}
	RegisteredInputs.Reset();
	Super::EndPlay(Reason);
}

void AOrbitalGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (ReturnDelay > 0.f)
	{
		ReturnDelay -= DeltaSeconds;
		if (ReturnDelay <= 0.f)
		{
			UGameplayStatics::OpenLevel(this, TEXT("/Game/Battle/Maps/Lvl_Hall"), true, TEXT("DirectFP=1"));
			return;
		}
	}

	if (ToastRemaining > 0.f)
	{
		ToastRemaining = FMath::Max(0.f, ToastRemaining - DeltaSeconds);
	}
	if (HitMarkerTimer > 0.f)
	{
		HitMarkerTimer = FMath::Max(0.f, HitMarkerTimer - DeltaSeconds);
	}

#if !UE_BUILD_SHIPPING
	if (bSmokeActive)
	{
		TickOrbitalSmoke(DeltaSeconds);
	}
#endif
}

void AOrbitalGameMode::ShowToast(const FString& Text, float Duration)
{
	if (ReturnDelay > 0.f) return;
	ToastText = Text;
	ToastDuration = FMath::Max(0.5f, Duration);
	ToastRemaining = ToastDuration;
}

void AOrbitalGameMode::NotifyTargetHit()
{
	HitMarkerTimer = 0.16f;
}

void AOrbitalGameMode::NotifyTargetShattered(AOrbitalTargetCore* Target)
{
	if (StageActor)
	{
		const int32 Done = StageActor->GetShatteredCount();
		const int32 Total = StageActor->GetTotalTargetCount();
		if (bCampaign && Total > 0 && Done == Total)
		{
			ShowToast(TEXT("三层通关   /   正在返回大厅"), 4.f);
			ReturnDelay = ToastDuration;
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Campaign complete cores=%d"), Done);
			return;
		}
		ShowToast(FString::Printf(TEXT("轨道信标已击碎 (%d / %d)"), Done, Total), 2.5f);
	}
}

float AOrbitalGameMode::GetToastAlpha() const
{
	if (ToastRemaining <= 0.f)
	{
		return 0.f;
	}
	return FMath::Clamp(ToastRemaining / 0.45f, 0.f, 1.f);
}

#if !UE_BUILD_SHIPPING
void AOrbitalGameMode::TickOrbitalSmoke(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	AOrbitalCharacter* Hero = PC ? Cast<AOrbitalCharacter>(PC->GetPawn()) : nullptr;
	UOrbitalMovementComponent* Move = Hero ? Hero->GetOrbitalMovement() : nullptr;
	if (!World || !PC || !Hero || !Move)
	{
		return;
	}

	++SmokeFrames;
	SmokePhaseTime += DeltaSeconds;

	auto Fail = [&](const FString& Reason)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Smoke FAIL phase=%d: %s"), SmokePhase, *Reason);
		bSmokeActive = false;
		UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, true);
	};

	if (SmokeFrames > 2600)
	{
		Fail(TEXT("Timeout"));
		return;
	}

	switch (SmokePhase)
	{
	case 0: // Verify Segment A spawn (-Z gravity), rifle exists, fire shots & check ammo decrement
	{
		if (SmokePhaseTime < 0.2f)
		{
			break;
		}
		if (Hero->IsInZeroG() || !Hero->GetActiveGravityDir().Equals(FVector(0.f, 0.f, -1.f), 0.05f))
		{
			Fail(FString::Printf(TEXT("Expected Segment A gravity (0,0,-1), got ZeroG=%d Dir=%s"),
				Hero->IsInZeroG() ? 1 : 0, *Hero->GetActiveGravityDir().ToCompactString()));
			return;
		}
		ASanctumRifle* Rifle = Hero->GetSanctumRifle();
		if (!Rifle)
		{
			Fail(TEXT("Missing SanctumRifle"));
			return;
		}
		SmokeInitialAmmo = Rifle->GetBulletCount();
		Hero->DoStartFiring();
		SmokePhase = 1;
		SmokePhaseTime = 0.f;
		break;
	}
	case 1: // Wait a couple shots then stop firing & move out breach into Zero-G
	{
		if (SmokePhaseTime < 0.30f)
		{
			break;
		}
		Hero->DoStopFiring();
		if (Hero->GetSanctumRifle()->GetBulletCount() >= SmokeInitialAmmo)
		{
			Fail(TEXT("Rifle ammo did not decrement"));
			return;
		}
		// Teleport just past Segment A breach into Zero-G
		Hero->SetActorLocation(FVector(1150.f, 0.f, 270.f), false, nullptr, ETeleportType::TeleportPhysics);
		SmokePhase = 2;
		SmokePhaseTime = 0.f;
		break;
	}
	case 2: // Verify Zero-G entry + 6DOF pitch past 105 deg & roll + thrust acceleration
	{
		if (!Hero->IsInZeroG())
		{
			if (SmokePhaseTime > 0.25f)
			{
				Fail(TEXT("Did not transition to Zero-G outside Segment A"));
			}
			break;
		}
		if (SmokePhaseTime < 0.65f)
		{
			Hero->ApplyLookDelta(0.f, 200.f * DeltaSeconds, 0.f);
			Hero->SetSmokeControlOverride(true, FVector(1.f, 0.f, 0.f), true, false, 0.f);
		}
		else
		{
			Hero->SetSmokeControlOverride(true, FVector(1.f, 0.f, 0.f), true, false, 1.f);
		}
		SmokePeakPitchCos = FMath::Min(SmokePeakPitchCos, FVector::DotProduct(Hero->GetViewQuat().GetForwardVector(), FVector::ForwardVector));
		if (!FMath::IsNearlyZero(Hero->GetViewQuat().Rotator().Roll, 5.f))
		{
			bSmokeSawRoll = true;
		}
		if (SmokePhaseTime >= 1.05f)
		{
			if (SmokePeakPitchCos > -0.25f || !bSmokeSawRoll)
			{
				Fail(FString::Printf(TEXT("6DOF rotation check failed: peakCos=%.2f sawRoll=%d"), SmokePeakPitchCos, bSmokeSawRoll ? 1 : 0));
				return;
			}
			if (Move->Velocity.Size() < 300.f)
			{
				Fail(FString::Printf(TEXT("Zero-G thrust velocity too low: %.1f"), Move->Velocity.Size()));
				return;
			}
			Hero->SetSmokeControlOverride(true, FVector::ZeroVector, false, true, 0.f);
			SmokePhase = 3;
			SmokePhaseTime = 0.f;
		}
		break;
	}
	case 3: // Verify retro-brake slows velocity near zero
	{
		if (Move->Velocity.Size() < 60.f)
		{
			bSmokeSawBrake = true;
		}
		if (SmokePhaseTime >= 1.4f)
		{
			Hero->SetSmokeControlOverride(false, FVector::ZeroVector, false, false, 0.f);
			if (!bSmokeSawBrake)
			{
				Fail(FString::Printf(TEXT("Retro-brake failed, residual speed=%.1f"), Move->Velocity.Size()));
				return;
			}
			// Enter Segment B (90-deg sideways gravity +Y)
			Hero->SetActorLocation(FVector(3600.f, 1100.f, 520.f), false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			SmokePhase = 4;
			SmokePhaseTime = 0.f;
		}
		break;
	}
	case 4: // Verify Segment B (+Y gravity) & alignment
	{
		if (SmokePhaseTime < 0.7f)
		{
			break;
		}
		if (Hero->IsInZeroG() || !Hero->GetActiveGravityDir().Equals(FVector(0.f, 1.f, 0.f), 0.05f))
		{
			Fail(FString::Printf(TEXT("Segment B gravity mismatch: ZeroG=%d Dir=%s"),
				Hero->IsInZeroG() ? 1 : 0, *Hero->GetActiveGravityDir().ToCompactString()));
			return;
		}
		if (FVector::DotProduct(Hero->GetBodyQuat().GetUpVector(), FVector(0.f, -1.f, 0.f)) < 0.92f)
		{
			Fail(TEXT("Character Up did not align to Segment B (-Y)"));
			return;
		}
		// Enter Segment C (180-deg inverted gravity +Z)
		Hero->SetActorLocation(FVector(2000.f, -1000.f, 1750.f), false, nullptr, ETeleportType::TeleportPhysics);
		Move->StopMovementImmediately();
		SmokePhase = 5;
		SmokePhaseTime = 0.f;
		break;
	}
	case 5: // Verify Segment C (+Z gravity) & upside-down alignment, then shoot a target core
	{
		if (SmokePhaseTime < 0.8f)
		{
			break;
		}
		if (Hero->IsInZeroG() || !Hero->GetActiveGravityDir().Equals(FVector(0.f, 0.f, 1.f), 0.05f))
		{
			Fail(FString::Printf(TEXT("Segment C gravity mismatch: ZeroG=%d Dir=%s"),
				Hero->IsInZeroG() ? 1 : 0, *Hero->GetActiveGravityDir().ToCompactString()));
			return;
		}
		if (FVector::DotProduct(Hero->GetBodyQuat().GetUpVector(), FVector(0.f, 0.f, -1.f)) < 0.92f)
		{
			Fail(TEXT("Character Up did not align to Segment C (-Z)"));
			return;
		}
		if (StageActor && StageActor->GetTargets().Num() > 0 && StageActor->GetTargets()[0])
		{
			AOrbitalTargetCore* Target = StageActor->GetTargets()[0];
			const FVector AimPos = Target->GetActorLocation() - FVector(240.f, 0.f, 60.f);
			Hero->SetActorLocation(AimPos, false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			const FVector Dir = (Target->GetActorLocation() - Hero->GetFirstPersonCameraComponent()->GetComponentLocation()).GetSafeNormal();
			Hero->SetSmokeViewDirection(Dir);
			Hero->DoStartFiring();
		}
		SmokePhase = 6;
		SmokePhaseTime = 0.f;
		break;
	}
	case 6: // Wait for target shatter
	{
		if (StageActor && StageActor->GetTargets().Num() > 0 && StageActor->GetTargets()[0] && !StageActor->GetTargets()[0]->IsShattered())
		{
			const FVector Dir = (StageActor->GetTargets()[0]->GetActorLocation() - Hero->GetFirstPersonCameraComponent()->GetComponentLocation()).GetSafeNormal();
			Hero->SetSmokeViewDirection(Dir);
		}
		if (StageActor && StageActor->GetShatteredCount() >= 1)
		{
			Hero->DoStopFiring();
			Hero->SetActorLocation(FVector(5200.f, -3400.f, 2200.f + 1880.f), false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			SmokePhase = 7;
			SmokePhaseTime = 0.f;
			return;
		}
		if (SmokePhaseTime > 1.5f)
		{
			Hero->DoStopFiring();
			Fail(TEXT("Target core did not shatter when shot"));
		}
		break;
	}
	case 7: // Verify Mini-Planet 1 North Pole landing & altitude falloff, then move to South Pole
	{
		if (SmokePhaseTime < 0.9f)
		{
			break;
		}
		if (Hero->IsInZeroG()
			|| Hero->GetActiveGravityShape() != EOrbitalGravityShape::SphericalPoint
			|| !Hero->GetActiveGravityDir().Equals(FVector(0.f, 0.f, -1.f), 0.12f))
		{
			Fail(FString::Printf(TEXT("Planet 1 North Pole gravity mismatch: ZeroG=%d Shape=%d Dir=%s"),
				Hero->IsInZeroG() ? 1 : 0, int32(Hero->GetActiveGravityShape()), *Hero->GetActiveGravityDir().ToCompactString()));
			return;
		}
		if (!Move->IsMovingOnGround())
		{
			Fail(FString::Printf(TEXT("Did not land on Mini-Planet 1 North Pole Cube-Sphere mesh (pos=%s)"),
				*Hero->GetActorLocation().ToCompactString()));
			return;
		}
		if (const UOrbitalGravitySubsystem* GravSub = UOrbitalGravitySubsystem::Get(World))
		{
			FOrbitalGravitySample HighSample;
			if (!GravSub->SampleGravity(FVector(5200.f, -3400.f, 2200.f + 2800.f), HighSample)
				|| HighSample.GravityScale >= 1.10f)
			{
				Fail(FString::Printf(TEXT("Spherical altitude falloff check failed: scale=%.2f"), HighSample.GravityScale));
				return;
			}
		}

		// Move to Mini-Planet 1 South Pole (inverted point-source gravity pulling +Z)
		Hero->SetActorLocation(FVector(5200.f, -3400.f, 2200.f - 1880.f), false, nullptr, ETeleportType::TeleportPhysics);
		Move->StopMovementImmediately();
		SmokePhase = 8;
		SmokePhaseTime = 0.f;
		break;
	}
	case 8: // Verify Mini-Planet 1 South Pole upside-down landing + Mini-Planet 2 + CentrifugalRing math
	{
		if (SmokePhaseTime < 0.95f)
		{
			break;
		}
		if (Hero->IsInZeroG()
			|| Hero->GetActiveGravityShape() != EOrbitalGravityShape::SphericalPoint
			|| !Hero->GetActiveGravityDir().Equals(FVector(0.f, 0.f, 1.f), 0.12f))
		{
			Fail(FString::Printf(TEXT("Planet 1 South Pole gravity mismatch: ZeroG=%d Dir=%s"),
				Hero->IsInZeroG() ? 1 : 0, *Hero->GetActiveGravityDir().ToCompactString()));
			return;
		}
		if (FVector::DotProduct(Hero->GetBodyQuat().GetUpVector(), FVector(0.f, 0.f, -1.f)) < 0.90f)
		{
			Fail(TEXT("Character Up did not align to Planet 1 South Pole (-Z)"));
			return;
		}
		if (!Move->IsMovingOnGround())
		{
			Fail(TEXT("Did not land on Mini-Planet 1 South Pole Cube-Sphere mesh"));
			return;
		}

		const UOrbitalGravitySubsystem* GravSub = UOrbitalGravitySubsystem::Get(World);
		if (!GravSub)
		{
			Fail(TEXT("Missing UOrbitalGravitySubsystem"));
			return;
		}
		FOrbitalGravitySample LowGSample;
		if (!GravSub->SampleGravity(FVector(6600.f, 2600.f, 2900.f + 1000.f), LowGSample)
			|| LowGSample.Shape != EOrbitalGravityShape::SphericalPoint
			|| LowGSample.GravityScale > 0.55f)
		{
			Fail(FString::Printf(TEXT("Mini-Planet 2 low-G check failed: has=%d scale=%.2f"),
				LowGSample.bHasGravity ? 1 : 0, LowGSample.GravityScale));
			return;
		}

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AOrbitalGravityZone* RingZone = World->SpawnActor<AOrbitalGravityZone>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
		if (!RingZone)
		{
			Fail(TEXT("Failed to spawn transient CentrifugalRing zone"));
			return;
		}
		RingZone->ConfigureRingZone(1000.f, 1600.f, 400.f, 1.0f, 10, TEXT("TestRing"), FLinearColor::White);
		const FVector ProbePts[] = {
			FVector(0.f, 1250.f, 0.f),
			FVector(0.f, -1250.f, 0.f),
			FVector(0.f, 0.f, 1250.f),
			FVector(0.f, 0.f, -1250.f)
		};
		const FVector ExpectedDirs[] = {
			FVector(0.f, 1.f, 0.f),
			FVector(0.f, -1.f, 0.f),
			FVector(0.f, 0.f, 1.f),
			FVector(0.f, 0.f, -1.f)
		};
		for (int32 I = 0; I < 4; ++I)
		{
			FOrbitalGravitySample RingSample;
			if (!RingZone->SampleGravityAtPoint(ProbePts[I], RingSample)
				|| !RingSample.GravityDir.Equals(ExpectedDirs[I], 0.02f))
			{
				RingZone->Destroy();
				Fail(FString::Printf(TEXT("CentrifugalRing probe %d failed"), I));
				return;
			}
		}
		RingZone->Destroy();

		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Smoke PASS (Zones=%d Shattered=%d)"),
			StageActor->GetZones().Num(), StageActor->GetShatteredCount());
		bSmokeActive = false;
		UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, false);
		return;
	}
	default:
		break;
	}
}
#endif
