#include "Orbital/OrbitalMovementComponent.h"
#include "Orbital/OrbitalAudio.h"
#include "Orbital/OrbitalCharacter.h"
#include "Orbital/OrbitalSkiff.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "GameFramework/Character.h"

UOrbitalMovementComponent::UOrbitalMovementComponent()
{
	bOrientRotationToMovement = false;
	bUseControllerDesiredRotation = false;
	bIgnoreBaseRotation = true;
	// Orbital bodies are carried manually in their co-rotating frame (AOrbitalCharacter::UpdateOrbitalReferenceFrame),
	// so Velocity is already station-relative. Imparting the movement base's world velocity on jump / edge-off would
	// inject the station's full orbital speed (~57 m/s) and fling the player backwards relative to the station.
	bImpartBaseVelocityX = false;
	bImpartBaseVelocityY = false;
	bImpartBaseVelocityZ = false;
	bImpartBaseAngularVelocity = false;
	AirControl = 0.55f;
	JumpZVelocity = 500.f;
	MaxStepHeight = 70.f;
	SetWalkableFloorAngle(60.f);
}

void UOrbitalMovementComponent::EnterZeroG()
{
	SeatCompression = FVector::ZeroVector;
	SkiffImpactAudioCooldown = 0.f;
	PendingZeroGAccel = FVector::ZeroVector;
	PendingZeroGGravityAccel = FVector::ZeroVector;
	bSkiffGrounded = false;
	bBoosting = false;
	bBraking = false;
	SetMovementMode(MOVE_Custom, static_cast<uint8>(EOrbitalCustomMoveMode::ZeroG));
}

void UOrbitalMovementComponent::ExitZeroG(const FVector& GravityDir, float NewGravityScale)
{
	PendingZeroGAccel = FVector::ZeroVector;
	PendingZeroGGravityAccel = FVector::ZeroVector;
	bSkiffGrounded = false;
	bBoosting = false;
	bBraking = false;
	ClearAtmosphereForce();
	GravityScale = NewGravityScale;
	SetGravityDirection(GravityDir);
	SetMovementMode(MOVE_Falling);
}

bool UOrbitalMovementComponent::IsInZeroG() const
{
	return MovementMode == MOVE_Custom
		&& CustomMovementMode == static_cast<uint8>(EOrbitalCustomMoveMode::ZeroG);
}

void UOrbitalMovementComponent::EnterZipline()
{
	PendingZeroGAccel = FVector::ZeroVector;
	PendingZeroGGravityAccel = FVector::ZeroVector;
	bSkiffGrounded = false;
	bBoosting = false;
	bBraking = false;
	ClearAtmosphereForce();
	SetMovementMode(MOVE_Custom, static_cast<uint8>(EOrbitalCustomMoveMode::Zipline));
}

bool UOrbitalMovementComponent::IsRidingZipline() const
{
	return MovementMode == MOVE_Custom
		&& CustomMovementMode == static_cast<uint8>(EOrbitalCustomMoveMode::Zipline);
}

void UOrbitalMovementComponent::SetZeroGThrustInput(
	const FVector& WorldAccel,
	bool bInBoosting,
	bool bInBraking,
	float InCruiseSpeedCap)
{
	PendingZeroGAccel = WorldAccel;
	bBoosting = bInBoosting;
	bBraking = bInBraking;
	ActiveZeroGCruiseCap = FMath::Max(MaxZeroGSpeed, InCruiseSpeedCap);
}

void UOrbitalMovementComponent::SetMatchTargetVelocity(bool bEnabled, const FVector& InTargetVelocity)
{
	bHasMatchTarget = bEnabled;
	MatchTargetVelocity = InTargetVelocity;
}

void UOrbitalMovementComponent::AddZeroGImpulse(const FVector& DeltaVelocity)
{
	if (IsInZeroG())
	{
		Velocity += DeltaVelocity;
	}
}

void UOrbitalMovementComponent::SetAtmosphereForce(float InDragRate, const FVector& InWindVelocityWorld)
{
	AtmoDragRate = FMath::Max(0.f, InDragRate);
	AtmoWindVelocity = InWindVelocityWorld;
}

void UOrbitalMovementComponent::ClearAtmosphereForce()
{
	AtmoDragRate = 0.f;
	AtmoWindVelocity = FVector::ZeroVector;
}

void UOrbitalMovementComponent::SyncSavedBaseTransform()
{
	SaveBaseLocation();
}

void UOrbitalMovementComponent::UpdateBasedMovement(float DeltaSeconds)
{
	if (bSuppressBuiltInBaseMovement)
	{
		SaveBaseLocation();
		return;
	}
	Super::UpdateBasedMovement(DeltaSeconds);
}

void UOrbitalMovementComponent::TickComponent(
	float DeltaTime,
	enum ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	if (DeltaTime > 0.f && HasValidData() && !ShouldSkipUpdate(DeltaTime))
	{
		if (AOrbitalCharacter* OrbitalChar = Cast<AOrbitalCharacter>(GetCharacterOwner()))
		{
			OrbitalChar->PreMovementOrbitalStep(DeltaTime);
			// A tilting wall transitions from walkable to a slide. Air braking
			// cancels the tangential gravity every frame if applied at contact.
			// Scope the override to this movement step, leaving free flight alone.
			if (IsFalling() && OrbitalChar->IsInRadialArrivalGlide())
			{
				TGuardValue<float> Slide(BrakingDecelerationFalling, 0.f);
				TGuardValue<float> Friction(FallingLateralFriction, 0.f);
				Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
				return;
			}
			if (IsFalling() && OrbitalChar->GetActiveSurfaceAltitude() < 170.f)
			{
				const auto* Stage = OrbitalChar->GetStageActor();
				const auto* Body = Stage ? Stage->GetBody(OrbitalChar->GetReferenceBodyIndex()) : nullptr;
				if (Body && Body->BodyKind == EOrbitalBodyKind::Satellite)
				{
					TGuardValue<float> Slide(BrakingDecelerationFalling,0.f);
					Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
					return;
				}
			}
		}
	}
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
}

float UOrbitalMovementComponent::GetMaxSpeed() const
{
	if (IsInZeroG())
	{
		if (const auto* Hero = Cast<AOrbitalCharacter>(GetCharacterOwner()); Hero && Hero->IsPiloting())
		{
			return bBoosting ? ActiveZeroGCruiseCap : 6400.f;
		}
		return bBoosting ? FMath::Min(MaxZeroGBoostSpeed, ActiveZeroGCruiseCap) : MaxZeroGSpeed;
	}
	return Super::GetMaxSpeed();
}

FVector UOrbitalMovementComponent::GetSkiffSeatOffset() const
{
	// Critically damped displacement in seat space, without rotating aim.
	const float T = SeatImpactTime / .045f;
	return T < 10.f ? SeatCompression * (T * FMath::Exp(1.f - T)) : FVector::ZeroVector;
}

void UOrbitalMovementComponent::PhysCustom(float deltaTime, int32 Iterations)
{
	if (CustomMovementMode == static_cast<uint8>(EOrbitalCustomMoveMode::Zipline))
	{
		return;
	}
	if (CustomMovementMode != static_cast<uint8>(EOrbitalCustomMoveMode::ZeroG))
	{
		Super::PhysCustom(deltaTime, Iterations);
		return;
	}

	if (deltaTime < MIN_TICK_TIME || !HasValidData())
	{
		return;
	}

	RestorePreAdditiveRootMotionVelocity();

	SkiffImpactAudioCooldown = FMath::Max(0.f, SkiffImpactAudioCooldown - deltaTime);

	const auto* Hero = Cast<AOrbitalCharacter>(GetCharacterOwner());
	auto* Ship = Hero ? Hero->GetPilotedSkiff() : nullptr;
	const float EffectiveLimit = GetMaxSpeed();

	const FVector GravityAccel = PendingZeroGGravityAccel;
	const bool bHasGravity = !GravityAccel.IsNearlyZero(0.1f);
	if (bHasGravity)
	{
		Velocity += GravityAccel * deltaTime;
	}

	if (!PendingZeroGAccel.IsNearlyZero())
	{
		const FVector CandidateVel = Velocity + PendingZeroGAccel * deltaTime;
		const float PrevSpeed = Velocity.Size();
		const float CandSpeed = CandidateVel.Size();
		if (CandSpeed <= EffectiveLimit)
		{
			Velocity = CandidateVel;
		}
		else if (CandSpeed < PrevSpeed)
		{
			// Allow thrusters to slow down / redirect even while above cruise cap.
			Velocity = CandidateVel;
		}
		else
		{
			// Preserve inherited orbital momentum instead of snapping velocity; only cap thruster growth.
			const FVector VelDir = CandidateVel / FMath::Max(1.f, CandSpeed);
			const float TargetSpeed = FMath::Max(PrevSpeed, EffectiveLimit);
			Velocity = VelDir * FMath::Min(CandSpeed, TargetSpeed);
		}
	}

	if (bBraking)
	{
		const FVector TargetVel = bHasMatchTarget ? MatchTargetVelocity : FVector::ZeroVector;
		const FVector RelVel = Velocity - TargetVel;
		const float RelSpeed = RelVel.Size();
		if (RelSpeed <= 12.f)
		{
			Velocity = TargetVel;
		}
		else
		{
			const float BrakeRate = Ship ? FMath::Max(12500.f, RelSpeed * 1.25f) : ZeroGBrakeDecel;
			const float DecelStep = BrakeRate * deltaTime;
			const float NewRelSpeed = FMath::Max(0.f, RelSpeed - DecelStep);
			Velocity = TargetVel + RelVel * (NewRelSpeed / RelSpeed);
		}
	}
	else if (bInertialDampeners && PendingZeroGAccel.IsNearlyZero())
	{
		if (Ship && bHasGravity)
		{
			Velocity -= GravityAccel.GetClampedToMaxSize(2750.f) * deltaTime;
		}
		const FVector TargetVel = bHasMatchTarget ? MatchTargetVelocity : FVector::ZeroVector;
		Velocity = FMath::VInterpTo(Velocity, TargetVel, deltaTime, ZeroGDampenerRate);
	}

	const float HardSafetySpeed = Ship ? 100000.f : 24000.f;
	if (Velocity.SizeSquared() > FMath::Square(HardSafetySpeed))
	{
		Velocity = Velocity.GetSafeNormal() * HardSafetySpeed;
	}

	// Atmospheric drag and wind act only on the piloted Skiff relative to local air.
	if (Ship && AtmoDragRate > 0.f)
	{
		const FVector RelAir = Velocity - AtmoWindVelocity;
		const float AirSpeed = RelAir.Size();
		const float HighSpeedBoost = 1.f + FMath::Max(0.f, AirSpeed - 4000.f) / 4000.f;
		const float Factor = FMath::Clamp(AtmoDragRate * HighSpeedBoost * deltaTime, 0.f, 0.85f);
		Velocity -= RelAir * Factor;
	}

	ApplyRootMotionToVelocity(deltaTime);

	bJustTeleported = false;
	FVector Adjusted = Velocity * deltaTime;
	FHitResult Hit(1.f);
	if (Ship)
	{
		FSkiffContactResult Contact;
		const FVector GravityDir = bHasGravity ? GravityAccel.GetSafeNormal() : FVector::ZeroVector;
		const float GravityMag = bHasGravity ? GravityAccel.Size() : 0.f;
		Ship->ResolveFlightTravel(
			Adjusted, Velocity, GravityDir, GravityMag, deltaTime,
			!PendingZeroGAccel.IsNearlyZero(), Contact, false);
		bSkiffGrounded = Contact.bGrounded;
		const AOrbitalStageActor* Stage = Hero->GetStageActor();
		Ship->ApplyContact(Contact, GravityAccel, Stage && Hero->IsReferenceCoRotating()
			? Stage->GetBodyHostActor(Hero->GetReferenceBodyIndex()) : nullptr);
		if (Contact.bGrounded)
		{
			SkiffGroundNormal = Contact.GroundNormal;
		}
		SeatImpactTime += deltaTime;
		if (Contact.bHit && Contact.ImpactSpeed > 220.f && SkiffImpactAudioCooldown <= 0.f)
		{
			if (Contact.ImpactSpeed > 400.f)
			{
				const float Stroke = FMath::Min(2.8f, (Contact.ImpactSpeed - 400.f) * .002f);
				SeatCompression = Ship->GetActorQuat().UnrotateVector(-Contact.ImpactNormal) * Stroke;
				SeatImpactTime = 0.f;
			}
			if (UOrbitalAudioSubsystem* Audio = UOrbitalAudioSubsystem::Get(GetCharacterOwner()))
			{
				Audio->PlayHullImpact(FMath::Clamp(Contact.ImpactSpeed / 1800.f, 0.25f, 1.f));
			}
			SkiffImpactAudioCooldown = 0.22f;
		}
		SafeMoveUpdatedComponent(Adjusted, UpdatedComponent->GetComponentQuat(), true, Hit);
	}
	else
	{
		bSkiffGrounded = false;
		SafeMoveUpdatedComponent(Adjusted, UpdatedComponent->GetComponentQuat(), true, Hit);

		if (Hit.Time < 1.f)
		{
			HandleImpact(Hit, deltaTime, Adjusted);
			SlideAlongSurface(Adjusted, 1.f - Hit.Time, Hit.Normal, Hit, true);

			const float IntoWall = FVector::DotProduct(Velocity, Hit.Normal);
			if (IntoWall < 0.f)
			{
				Velocity -= Hit.Normal * (IntoWall * 1.08f);
			}
		}
	}

	PendingZeroGAccel = FVector::ZeroVector;
	ClearAtmosphereForce();
}
