#include "Campaign/Tests/ERSmokeDriverSubsystem.h"

#if !UE_BUILD_SHIPPING
#include "Campaign/ERHealthComponent.h"
#include "Campaign/ERRunSubsystem.h"
#include "Camera/CameraComponent.h"
#include "Core/ERLog.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Orbital/OrbitalCharacter.h"
#include "Orbital/OrbitalGameMode.h"
#include "Orbital/OrbitalGravitySubsystem.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Orbital/OrbitalMovementComponent.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "Sanctum/SanctumEnemy.h"
#include "Sanctum/SanctumRelicDrop.h"
#include "Sanctum/SanctumRifle.h"

void UERSmokeDriverSubsystem::TickOrbitalSmoke(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	AOrbitalGameMode* GM = World ? World->GetAuthGameMode<AOrbitalGameMode>() : nullptr;
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	AOrbitalCharacter* Hero = PC ? Cast<AOrbitalCharacter>(PC->GetPawn()) : nullptr;
	UOrbitalMovementComponent* Move = Hero ? Hero->GetOrbitalMovement() : nullptr;
	AOrbitalStageActor* StageActor = GM ? GM->GetStageActor() : nullptr;
	if (!World || !GM || !PC || !Hero || !Move)
	{
		return;
	}

	++SmokeFrames;
	SmokePhaseTime += DeltaSeconds;

	auto Fail = [&](const FString& Reason)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Smoke FAIL phase=%d: %s"), SmokePhase, *Reason);
		bOrbitalSmokeActive = false;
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

		Hero->SetActorLocation(FVector(5200.f, -3400.f, 2200.f - 1880.f), false, nullptr, ETeleportType::TeleportPhysics);
		Move->StopMovementImmediately();
		SmokePhase = 8;
		SmokePhaseTime = 0.f;
		break;
	}
	case 8: // Verify Mini-Planet 1 South Pole + Mini-Planet 2 + CentrifugalRing + Drones + Health + Relics
	{
		if (SmokePhaseTime < 0.95f || (!Move->IsMovingOnGround() && SmokePhaseTime < 1.35f))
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
			Fail(FString::Printf(TEXT("Did not land on Mini-Planet 1 South Pole Cube-Sphere mesh (pos=%s vel=%s mode=%d)"),
				*Hero->GetActorLocation().ToCompactString(), *Move->Velocity.ToCompactString(), int32(Move->MovementMode)));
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

		// Verify orbital patrol drones, player HealthComponent, and Zero-G relic drop + selection
		if (GM->GetDrones().Num() < 4 || !GM->GetDrones()[0] || !GM->GetDrones()[0]->IsZeroGMode())
		{
			Fail(FString::Printf(TEXT("Expected >= 4 Zero-G orbital drones, got %d"), GM->GetDrones().Num()));
			return;
		}
		UERHealthComponent* HealthComp = Hero->GetHealthComponent();
		if (!HealthComp || HealthComp->GetHealth() <= 20)
		{
			Fail(TEXT("Missing or invalid HealthComponent on OrbitalCharacter"));
			return;
		}
		const int32 BeforeHP = HealthComp->GetHealth();
		HealthComp->ApplyDamage(20, nullptr);
		if (HealthComp->GetHealth() != BeforeHP - 20)
		{
			Fail(TEXT("HealthComponent damage check failed in Orbital"));
			return;
		}
		HealthComp->HealToFull();

		const FVector DropLoc = Hero->GetActorLocation() + Hero->GetActorForwardVector() * 90.f;
		ASanctumRelicDrop* Drop = GM->SpawnRelicDrop(DropLoc);
		if (!Drop || !GM->NearRelicDrop(Hero) || !GM->TryOpenRelicDrop(PC) || !GM->IsRewardOpen())
		{
			Fail(TEXT("Orbital relic drop or reward modal check failed"));
			return;
		}
		if (!GM->ApplyRewardSelection(PC, 1) || GM->IsRewardOpen())
		{
			Fail(TEXT("Orbital reward selection failed"));
			return;
		}
		const UERRunSubsystem* RunSub = UERRunSubsystem::Get(World);
		if (!RunSub || RunSub->GetPower() < 1)
		{
			Fail(TEXT("Orbital relic stat bonus not applied to UERRunSubsystem"));
			return;
		}

		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Smoke PASS (Zones=%d Shattered=%d Drones=%d Power=%d)"),
			StageActor ? StageActor->GetZones().Num() : 0,
			StageActor ? StageActor->GetShatteredCount() : 0,
			GM->GetDrones().Num(),
			RunSub->GetPower());
		bOrbitalSmokeActive = false;
		UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, false);
		return;
	}
	default:
		break;
	}
}
#endif
