#include "Orbital/OrbitalMovementComponent.h"
#include "GameFramework/Character.h"

UOrbitalMovementComponent::UOrbitalMovementComponent()
{
	bOrientRotationToMovement = false;
	bUseControllerDesiredRotation = false;
	AirControl = 0.55f;
	JumpZVelocity = 500.f;
	MaxStepHeight = 70.f;
	SetWalkableFloorAngle(60.f);
}

void UOrbitalMovementComponent::EnterZeroG()
{
	PendingZeroGAccel = FVector::ZeroVector;
	bBoosting = false;
	bBraking = false;
	SetMovementMode(MOVE_Custom, static_cast<uint8>(EOrbitalCustomMoveMode::ZeroG));
}

void UOrbitalMovementComponent::ExitZeroG(const FVector& GravityDir, float NewGravityScale)
{
	PendingZeroGAccel = FVector::ZeroVector;
	bBoosting = false;
	bBraking = false;
	GravityScale = NewGravityScale;
	SetGravityDirection(GravityDir);
	SetMovementMode(MOVE_Falling);
}

bool UOrbitalMovementComponent::IsInZeroG() const
{
	return MovementMode == MOVE_Custom
		&& CustomMovementMode == static_cast<uint8>(EOrbitalCustomMoveMode::ZeroG);
}

void UOrbitalMovementComponent::SetZeroGThrustInput(const FVector& WorldAccel, bool bInBoosting, bool bInBraking)
{
	PendingZeroGAccel = WorldAccel;
	bBoosting = bInBoosting;
	bBraking = bInBraking;
}

void UOrbitalMovementComponent::AddZeroGImpulse(const FVector& DeltaVelocity)
{
	if (IsInZeroG())
	{
		Velocity += DeltaVelocity;
	}
}

float UOrbitalMovementComponent::GetMaxSpeed() const
{
	if (IsInZeroG())
	{
		return bBoosting ? MaxZeroGBoostSpeed : MaxZeroGSpeed;
	}
	return Super::GetMaxSpeed();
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

	Velocity += PendingZeroGAccel * deltaTime;

	if (bBraking)
	{
		const float Speed = Velocity.Size();
		if (Speed <= 8.f)
		{
			Velocity = FVector::ZeroVector;
		}
		else
		{
			const float NewSpeed = FMath::Max(0.f, Speed - ZeroGBrakeDecel * deltaTime);
			Velocity *= (NewSpeed / Speed);
		}
	}
	else if (bInertialDampeners && PendingZeroGAccel.IsNearlyZero())
	{
		Velocity = FMath::VInterpTo(Velocity, FVector::ZeroVector, deltaTime, ZeroGDampenerRate);
	}

	const float SpeedLimit = bBoosting ? MaxZeroGBoostSpeed : MaxZeroGSpeed;
	const float CurrentSpeedSq = Velocity.SizeSquared();
	if (CurrentSpeedSq > FMath::Square(SpeedLimit))
	{
		Velocity = Velocity.GetSafeNormal() * SpeedLimit;
	}

	ApplyRootMotionToVelocity(deltaTime);

	bJustTeleported = false;
	const FVector Adjusted = Velocity * deltaTime;
	FHitResult Hit(1.f);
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

	PendingZeroGAccel = FVector::ZeroVector;
}
