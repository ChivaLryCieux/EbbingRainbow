#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "OrbitalMovementComponent.generated.h"

enum class EOrbitalCustomMoveMode : uint8
{
	ZeroG = 0,
	Zipline = 1
};

/**
 * Reusable CharacterMovementComponent extended with a 6DOF Zero-G custom movement mode,
 * Newtonian momentum preservation, Match-Velocity braking, inertial dampeners,
 * optional atmospheric drag, and coordinated orbital reference-frame base suppression
 * alongside UE 5.9 arbitrary gravity.
 *
 * Game-specific behaviors (vehicles, ziplines, audio feedback) extend this class via
 * its virtual hooks (see UOrbitalPlayerMovementComponent).
 */
UCLASS()
class EBBINGRAINBOW_API UOrbitalMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UOrbitalMovementComponent();

	void EnterZeroG();
	void ExitZeroG(const FVector& GravityDir, float NewGravityScale);
	bool IsInZeroG() const;

	void SetZeroGThrustInput(
		const FVector& WorldAccel,
		bool bInBoosting,
		bool bInBraking,
		float InCruiseSpeedCap = 16000.f);
	void SetZeroGGravityAccel(const FVector& InGravityAccel) { PendingZeroGGravityAccel = InGravityAccel; }
	void ClearZeroGGravityAccel();
	void SetMatchTargetVelocity(bool bEnabled, const FVector& InTargetVelocity);
	void AddZeroGImpulse(const FVector& DeltaVelocity);
	void SetAtmosphereForce(float InDragRate, const FVector& InWindVelocityWorld);
	void ClearAtmosphereForce();
	void SetInertialDampeners(bool bEnabled) { bInertialDampeners = bEnabled; }
	bool AreInertialDampenersEnabled() const { return bInertialDampeners; }

	void SetSuppressBuiltInBaseMovement(bool bSuppress) { bSuppressBuiltInBaseMovement = bSuppress; }
	void SyncSavedBaseTransform();

	virtual float GetMaxSpeed() const override;
	virtual void UpdateBasedMovement(float DeltaSeconds) override;
	virtual void TickComponent(float DeltaTime, enum ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void PhysCustom(float deltaTime, int32 Iterations) override;

	/** Extension hooks for game-layer subclasses. */
	virtual void OnEnterZeroG() {}
	virtual void OnExitZeroG() {}
	virtual void OnClearZeroGGravityAccel() {}
	virtual void OnPreMovementStep(float DeltaTime) {}
	virtual bool ShouldDisableFallingBraking(bool& bOutDisableLateralFriction) const
	{
		bOutDisableLateralFriction = false;
		return false;
	}
	virtual float GetZeroGCruiseSpeedCap() const;
	virtual float GetZeroGBrakeDecelRate(float RelSpeed) const { return ZeroGBrakeDecel; }
	virtual float GetZeroGHardSafetySpeed() const { return 24000.f; }
	virtual bool ShouldCancelGravityInDampeners(float& OutMaxCancelAccel) const
	{
		OutMaxCancelAccel = 0.f;
		return false;
	}
	virtual bool ShouldApplyAtmosphereForce() const { return AtmoDragRate > 0.f; }
	virtual void MoveCustomZeroG(FVector& InOutDelta, const FVector& GravityAccel, float DeltaTime, bool bHasThrust);

	FVector PendingZeroGAccel = FVector::ZeroVector;
	FVector PendingZeroGGravityAccel = FVector::ZeroVector;
	bool bBoosting = false;
	bool bBraking = false;
	bool bInertialDampeners = false;
	bool bHasMatchTarget = false;
	FVector MatchTargetVelocity = FVector::ZeroVector;
	bool bSuppressBuiltInBaseMovement = false;

	float MaxZeroGSpeed = 2400.f;
	float MaxZeroGBoostSpeed = 16000.f;
	float ActiveZeroGCruiseCap = 16000.f;
	float ZeroGBrakeDecel = 4500.f;
	float ZeroGDampenerRate = 1.65f;
	float AtmoDragRate = 0.f;
	FVector AtmoWindVelocity = FVector::ZeroVector;
};
