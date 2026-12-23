#include "Orbital/OrbitalJetpackComponent.h"
#include "Campaign/ERRunSubsystem.h"
#include "Engine/DamageEvents.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Orbital/OrbitalAudio.h"
#include "Orbital/OrbitalCalderaRift.h"
#include "Orbital/OrbitalCharacter.h"
#include "Orbital/OrbitalEditableActors.h"
#include "Orbital/OrbitalGlacierAtmosphere.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Orbital/OrbitalMovementComponent.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "Orbital/OrbitalSkiff.h"

UOrbitalJetpackComponent::UOrbitalJetpackComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UOrbitalJetpackComponent::UpdateSolarHazard(AOrbitalCharacter& Owner, AOrbitalStageActor* Stage, float DeltaSeconds)
{
	SunScorchCooldown = FMath::Max(0.f, SunScorchCooldown - DeltaSeconds);
	if (!Stage)
	{
		SunHeatAlpha = 0.f;
		return;
	}
	const AOrbitalSunActor* Sun = Stage->GetSunActor();
	if (!Sun)
	{
		SunHeatAlpha = 0.f;
		return;
	}

	const FVector SunLoc = Sun->GetActorLocation();
	SunHeatAlpha = Sun->GetHeatAlphaAtLocation(Owner.GetActorLocation());

	const float Dist = FVector::Dist(Owner.GetActorLocation(), SunLoc);
	const float SafeMinDist = Sun->SunRadius + 2400.f;
	if (Dist < SafeMinDist)
	{
		const FVector OutDir = (Owner.GetActorLocation() - SunLoc).GetSafeNormal(1e-4f, FVector::UpVector);
		Owner.SetActorLocation(SunLoc + OutDir * SafeMinDist, false, nullptr, ETeleportType::TeleportPhysics);
		if (UOrbitalMovementComponent* Move = Owner.GetOrbitalMovement())
		{
			Move->Velocity = OutDir * 2400.f;
		}
		if (SunScorchCooldown <= 0.f)
		{
			SunScorchCooldown = 0.65f;
			FPointDamageEvent Dmg(12.f, FHitResult(), -OutDir, nullptr);
			Owner.TakeDamage(12.f, Dmg, nullptr, const_cast<AOrbitalSunActor*>(Sun));
		}
	}
}

void UOrbitalJetpackComponent::UpdateThrustersAndFuel(
	AOrbitalCharacter& Owner,
	UOrbitalMovementComponent& Move,
	const APlayerController* PC,
	float PendingMoveForward,
	float PendingMoveRight,
	bool bJumpHeld,
	float DeltaSeconds)
{
	const bool bWasRidingWell = bRidingCalderaWell;
	bRidingCalderaWell = false;

	const bool bInputBlocked = PC && (PC->bShowMouseCursor || PC->IsMoveInputIgnored());
	const bool bDeepSpace = (Owner.GetReferenceBodyIndex() == INDEX_NONE);
	const FQuat& ViewQuat = Owner.GetViewQuat();

	if (Owner.IsInZeroG())
	{
		AirborneHoldTime = 0.f;
		float Fwd = PendingMoveForward;
		float Right = PendingMoveRight;
		float Up = 0.f;
		bool bBoost = false;
		bool bBrake = false;

		if (PC && !bInputBlocked)
		{
			if (FMath::IsNearlyZero(Fwd) && FMath::IsNearlyZero(Right))
			{
				if (PC->IsInputKeyDown(EKeys::W)) { Fwd += 1.f; }
				if (PC->IsInputKeyDown(EKeys::S)) { Fwd -= 1.f; }
				if (PC->IsInputKeyDown(EKeys::D)) { Right += 1.f; }
				if (PC->IsInputKeyDown(EKeys::A)) { Right -= 1.f; }
			}
			if (PC->IsInputKeyDown(EKeys::SpaceBar)) { Up += 1.f; }
			if (PC->IsInputKeyDown(EKeys::LeftControl) || PC->IsInputKeyDown(EKeys::C)) { Up -= 1.f; }
			bBoost = PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift);
			bBrake = PC->IsInputKeyDown(EKeys::RightMouseButton) || PC->IsInputKeyDown(EKeys::X);
		}

#if !UE_BUILD_SHIPPING
		if (bSmokeOverride)
		{
			Fwd = SmokeLocalThrust.X;
			Right = SmokeLocalThrust.Y;
			Up = SmokeLocalThrust.Z;
			bBoost = bSmokeBoost;
			bBrake = bSmokeBrake;
		}
#endif

		LocalThrustAxes = FVector(
			FMath::Clamp(Fwd, -1.f, 1.f),
			FMath::Clamp(Right, -1.f, 1.f),
			FMath::Clamp(Up, -1.f, 1.f));

		FVector ThrustDir =
			ViewQuat.GetForwardVector() * LocalThrustAxes.X +
			ViewQuat.GetRightVector() * LocalThrustAxes.Y +
			ViewQuat.GetUpVector() * LocalThrustAxes.Z;
		if (ThrustDir.SizeSquared() > 1.f)
		{
			ThrustDir.Normalize();
		}

		const bool bMatchMode = bDeepSpace && Owner.GetLockedTargetIndex() != INDEX_NONE;
		const FVector MatchVel = bMatchMode ? Owner.GetLockedTargetVelocity() : FVector::ZeroVector;
		Move.SetMatchTargetVelocity(bMatchMode, MatchVel);

		const bool bHasThrust = !ThrustDir.IsNearlyZero(0.01f);
		const bool bHasFuel = Owner.IsPiloting() || JetpackFuel > 0.005f;
		const bool bApplyThrust = bHasThrust && bHasFuel;
		const bool bApplyBrake = bBrake && bHasFuel && (Move.Velocity - MatchVel).SizeSquared() > 144.f;

		bThrusterActive = bApplyThrust;
		bBoostActive = bApplyThrust && bBoost;
		bRetroBrakeActive = bApplyBrake;

		if (auto* Ship = Owner.GetPilotedSkiff())
		{
			Move.ClearAtmosphereForce();
			float CruiseCap = bDeepSpace ? 100000.f : 13000.f;
			if (!bDeepSpace)
			{
				const AOrbitalStageActor* Stage = Owner.GetStageActor();
				const AOrbitalGlacierAtmosphere* GlacierAtmo = Stage ? Stage->GetGlacierAtmosphere() : nullptr;
				const FOrbitalBodyRuntime* Glacier = (Stage && GlacierAtmo) ? Stage->FindBodyForActor(GlacierAtmo) : nullptr;
				if (Glacier && Glacier->BodyIndex == Owner.GetReferenceBodyIndex())
				{
					const auto Sample = GlacierAtmo->SampleAtWorld(Owner.GetActorLocation(), Stage->GetSolarSimTime());
					if (Sample.bInAtmosphere)
					{
						const float AtmoCap = bBoostActive ? 6000.f : 3500.f;
						CruiseCap = FMath::Lerp(13000.f, AtmoCap, Sample.DensityAlpha);
						const FVector WindWorld = Glacier->CurrTransform.TransformVectorNoScale(Sample.WindVelocityLocalCm);
						Move.SetAtmosphereForce(Sample.DragRate, WindWorld);
					}
				}
			}
			const float Accel = bBoostActive ? (bDeepSpace ? 18000.f : 5500.f) : 2750.f;
			Move.SetZeroGThrustInput(ThrustDir * Accel, bBoostActive, bApplyBrake, CruiseCap);
			Ship->SetJets(LocalThrustAxes, bBoostActive);
			if (bApplyThrust || bApplyBrake)
			{
				if (auto* Audio = UOrbitalAudioSubsystem::Get(&Owner))
				{
					Audio->PlayThrusterPulse(bBoostActive ? 1.f : .82f, bBoostActive, bApplyBrake);
				}
			}
			return;
		}
		const float CruiseCap = bDeepSpace ? 16000.f : 4800.f;
		const float AccelMag = bBoostActive ? (bDeepSpace ? 3800.f : 1850.f) : (bDeepSpace ? 1400.f : 940.f);
		const FVector WorldAccel = bApplyThrust ? (ThrustDir * AccelMag) : FVector::ZeroVector;
		Move.SetZeroGThrustInput(WorldAccel, bBoostActive, bApplyBrake, CruiseCap);

		const UERRunSubsystem* RunSub = UERRunSubsystem::Get(&Owner);
		const float FuelMult = RunSub ? FMath::Max(0.5f, RunSub->GetStats().JetpackFuelMult) : 1.0f;

		if (bApplyThrust || bApplyBrake)
		{
			const float BaseDrain = bBoostActive ? (bDeepSpace ? 0.075f : 0.12f) : (bApplyThrust ? 0.045f : 0.035f);
			const float DrainRate = BaseDrain / FuelMult;
			JetpackFuel = FMath::Max(0.f, JetpackFuel - DrainRate * DeltaSeconds);
			FuelRegenDelay = 0.75f;

			if (UOrbitalAudioSubsystem* Audio = UOrbitalAudioSubsystem::Get(&Owner))
			{
				Audio->PlayThrusterPulse(bBoostActive ? 1.0f : 0.65f, bBoostActive, bApplyBrake);
			}
		}
		else
		{
			FuelRegenDelay = FMath::Max(0.f, FuelRegenDelay - DeltaSeconds);
			if (FuelRegenDelay <= 0.f)
			{
				JetpackFuel = FMath::Min(1.0f, JetpackFuel + 0.25f * FuelMult * DeltaSeconds);
			}
		}
	}
	else
	{
		Move.SetMatchTargetVelocity(false, FVector::ZeroVector);
		LocalThrustAxes = FVector::ZeroVector;
		bRetroBrakeActive = false;
		bBoostActive = false;
		bThrusterActive = false;

		const UERRunSubsystem* RunSub = UERRunSubsystem::Get(&Owner);
		const float FuelMult = RunSub ? FMath::Max(0.5f, RunSub->GetStats().JetpackFuelMult) : 1.0f;

		const bool bSpaceHeld = PC && !bInputBlocked && PC->IsInputKeyDown(EKeys::SpaceBar);
		const bool bBrakeHeld = PC && !bInputBlocked
			&& (PC->IsInputKeyDown(EKeys::RightMouseButton) || PC->IsInputKeyDown(EKeys::X));
		if (Move.IsFalling() && (bJumpHeld || bSpaceHeld || bBrakeHeld))
		{
			if ((bJumpHeld || bSpaceHeld) && !bInputBlocked)
			{
				if (AOrbitalGravityZone* Zone = Owner.GetActiveZone(); Zone && Zone->GetTerrain().HasRift())
				{
					const FTransform Site = OrbitalCalderaRift::Frame(Zone->GetSurfaceRadius()) * Zone->GetActorTransform();
					const FVector P = Site.InverseTransformPosition(Owner.GetActorLocation());
					// Only transfer a rider to the landing. Jumping on the landing itself
					// must not pull the character back towards the shaft.
					if ((bWasRidingWell || P.Z < OrbitalCalderaRift::Vault.Z - 2.)
						&& OrbitalCalderaRift::RideWell(P, Site, Move.Velocity, DeltaSeconds))
					{
						bRidingCalderaWell = true;
						AirborneHoldTime = 0.f;
						return;
					}
				}
			}

			bool bUsedFuel = false;
			if (bBrakeHeld && JetpackFuel > 0.02f && Move.Velocity.SizeSquared() > 900.f)
			{
				const float Speed = Move.Velocity.Size();
				const float NewSpeed = FMath::Max(0.f, Speed - 2400.f * DeltaSeconds);
				Move.Velocity *= (NewSpeed / Speed);
				JetpackFuel = FMath::Max(0.f, JetpackFuel - (0.18f / FuelMult) * DeltaSeconds);
				FuelRegenDelay = 0.5f;
				bRetroBrakeActive = true;
				bUsedFuel = true;
				if (UOrbitalAudioSubsystem* Audio = UOrbitalAudioSubsystem::Get(&Owner))
				{
					Audio->PlayThrusterPulse(0.7f, false, true);
				}
			}

			if (bJumpHeld || bSpaceHeld)
			{
				AirborneHoldTime += DeltaSeconds;
				if (AirborneHoldTime > 0.22f && JetpackFuel > 0.04f)
				{
					const FVector UpVec = -Owner.GetActiveGravityDir().GetSafeNormal();
					Move.Velocity += UpVec * 1450.f * DeltaSeconds;
					JetpackFuel = FMath::Max(0.f, JetpackFuel - (0.24f / FuelMult) * DeltaSeconds);
					FuelRegenDelay = 0.5f;
					bThrusterActive = true;
					LocalThrustAxes.Z = 1.f;
					bUsedFuel = true;
					if (UOrbitalAudioSubsystem* Audio = UOrbitalAudioSubsystem::Get(&Owner))
					{
						Audio->PlayThrusterPulse(0.6f, false, false);
					}
				}
			}
			else
			{
				AirborneHoldTime = 0.f;
			}

			if (!bUsedFuel)
			{
				FuelRegenDelay = FMath::Max(0.f, FuelRegenDelay - DeltaSeconds);
				if (FuelRegenDelay <= 0.f)
				{
					JetpackFuel = FMath::Min(1.0f, JetpackFuel + 0.45f * FuelMult * DeltaSeconds);
				}
			}
		}
		else
		{
			AirborneHoldTime = 0.f;
			FuelRegenDelay = FMath::Max(0.f, FuelRegenDelay - DeltaSeconds);
			if (FuelRegenDelay <= 0.f)
			{
				JetpackFuel = FMath::Min(1.0f, JetpackFuel + 0.45f * FuelMult * DeltaSeconds);
			}
		}
	}
}

#if !UE_BUILD_SHIPPING
void UOrbitalJetpackComponent::SetSmokeControlOverride(
	bool bEnable, const FVector& InLocalThrust, bool bInBoost, bool bInBrake, float InRollInput)
{
	bSmokeOverride = bEnable;
	SmokeLocalThrust = InLocalThrust;
	bSmokeBoost = bInBoost;
	bSmokeBrake = bInBrake;
	SmokeRollInput = InRollInput;
}

float UOrbitalJetpackComponent::GetSmokeRollInput(bool& bOutActive) const
{
	bOutActive = bSmokeOverride;
	return SmokeRollInput;
}
#endif
