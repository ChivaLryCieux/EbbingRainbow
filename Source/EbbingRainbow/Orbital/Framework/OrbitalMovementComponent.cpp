#include "Orbital/Framework/OrbitalMovementComponent.h"
#include "GameFramework/Character.h"

UOrbitalMovementComponent::UOrbitalMovementComponent()
{
	bOrientRotationToMovement = false;
	bUseControllerDesiredRotation = false;
	bIgnoreBaseRotation = true;
	// Orbital bodies are carried manually in their co-rotating frame, so Velocity is already
	// frame-relative. Suppress built-in base velocity imparting on jump / edge-off.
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
	PendingZeroGAccel = FVector::ZeroVector;
	PendingZeroGGravityAccel = FVector::ZeroVector;
	bBoosting = false;
	bBraking = false;
	OnEnterZeroG();
	SetMovementMode(MOVE_Custom, static_cast<uint8>(EOrbitalCustomMoveMode::ZeroG));
}

void UOrbitalMovementComponent::ExitZeroG(const FVector& GravityDir, float NewGravityScale)
{
	PendingZeroGAccel = FVector::ZeroVector;
	PendingZeroGGravityAccel = FVector::ZeroVector;
	bBoosting = false;
	bBraking = false;
	ClearAtmosphereForce();
	OnExitZeroG();
	GravityScale = NewGravityScale;
	SetGravityDirection(GravityDir);
	SetMovementMode(MOVE_Falling);
}

bool UOrbitalMovementComponent::IsInZeroG() const
{
	return MovementMode == MOVE_Custom
		&& CustomMovementMode == static_cast<uint8>(EOrbitalCustomMoveMode::ZeroG);
}

void UOrbitalMovementComponent::ClearZeroGGravityAccel()
{
	PendingZeroGGravityAccel = FVector::ZeroVector;
	OnClearZeroGGravityAccel();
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
		OnPreMovementStep(DeltaTime);
		bool bDisableLateralFriction = false;
		if (IsFalling() && ShouldDisableFallingBraking(bDisableLateralFriction))
		{
			TGuardValue<float> Slide(BrakingDecelerationFalling, 0.f);
			if (bDisableLateralFriction)
			{
				TGuardValue<float> Friction(FallingLateralFriction, 0.f);
				Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
				return;
			}
			Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
			return;
		}
	}
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
}

float UOrbitalMovementComponent::GetZeroGCruiseSpeedCap() const
{
	return bBoosting ? FMath::Min(MaxZeroGBoostSpeed, ActiveZeroGCruiseCap) : MaxZeroGSpeed;
}

float UOrbitalMovementComponent::GetMaxSpeed() const
{
	if (IsInZeroG())
	{
		return GetZeroGCruiseSpeedCap();
	}
	return Super::GetMaxSpeed();
}

void UOrbitalMovementComponent::MoveCustomZeroG(
	FVector& InOutDelta,
	const FVector& GravityAccel,
	float DeltaTime,
	bool bHasThrust)
{
	FHitResult Hit(1.f);
	SafeMoveUpdatedComponent(InOutDelta, UpdatedComponent->GetComponentQuat(), true, Hit);

	if (Hit.Time < 1.f)
	{
		HandleImpact(Hit, DeltaTime, InOutDelta);
		SlideAlongSurface(InOutDelta, 1.f - Hit.Time, Hit.Normal, Hit, true);

		const float IntoWall = FVector::DotProduct(Velocity, Hit.Normal);
		if (IntoWall < 0.f)
		{
			Velocity -= Hit.Normal * (IntoWall * 1.08f);
		}
	}
}

void UOrbitalMovementComponent::PhysCustom(float deltaTime, int32 Iterations)
{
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

	const float EffectiveLimit = GetMaxSpeed();

	const FVector GravityAccel = PendingZeroGGravityAccel;
	const bool bHasGravity = !GravityAccel.IsNearlyZero(0.1f);
	if (bHasGravity)
	{
		Velocity += GravityAccel * deltaTime;
	}

	const bool bHasThrust = !PendingZeroGAccel.IsNearlyZero();
	if (bHasThrust)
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
			const float BrakeRate = GetZeroGBrakeDecelRate(RelSpeed);
			const float DecelStep = BrakeRate * deltaTime;
			const float NewRelSpeed = FMath::Max(0.f, RelSpeed - DecelStep);
			Velocity = TargetVel + RelVel * (NewRelSpeed / RelSpeed);
		}
	}
	else if (bInertialDampeners && !bHasThrust)
	{
		float MaxCancelAccel = 0.f;
		if (bHasGravity && ShouldCancelGravityInDampeners(MaxCancelAccel) && MaxCancelAccel > 0.f)
		{
			Velocity -= GravityAccel.GetClampedToMaxSize(MaxCancelAccel) * deltaTime;
		}
		const FVector TargetVel = bHasMatchTarget ? MatchTargetVelocity : FVector::ZeroVector;
		Velocity = FMath::VInterpTo(Velocity, TargetVel, deltaTime, ZeroGDampenerRate);
	}

	const float HardSafetySpeed = GetZeroGHardSafetySpeed();
	if (Velocity.SizeSquared() > FMath::Square(HardSafetySpeed))
	{
		Velocity = Velocity.GetSafeNormal() * HardSafetySpeed;
	}

	if (ShouldApplyAtmosphereForce() && AtmoDragRate > 0.f)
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
	MoveCustomZeroG(Adjusted, GravityAccel, deltaTime, bHasThrust);

	PendingZeroGAccel = FVector::ZeroVector;
	ClearAtmosphereForce();
}
