#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "OrbitalMovementComponent.generated.h"

enum class EOrbitalCustomMoveMode : uint8
{
	ZeroG = 0
};

/**
 * CharacterMovementComponent extended with an Outer Wilds-inspired 6DOF Zero-G
 * custom movement mode alongside UE 5.9's arbitrary directional gravity walking/falling.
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

	void SetZeroGThrustInput(const FVector& WorldAccel, bool bInBoosting, bool bInBraking);
	void AddZeroGImpulse(const FVector& DeltaVelocity);
	void SetInertialDampeners(bool bEnabled) { bInertialDampeners = bEnabled; }
	bool AreInertialDampenersEnabled() const { return bInertialDampeners; }

	virtual float GetMaxSpeed() const override;

protected:
	virtual void PhysCustom(float deltaTime, int32 Iterations) override;

private:
	FVector PendingZeroGAccel = FVector::ZeroVector;
	bool bBoosting = false;
	bool bBraking = false;
	bool bInertialDampeners = false;

	float MaxZeroGSpeed = 1450.f;
	float MaxZeroGBoostSpeed = 2200.f;
	float ZeroGBrakeDecel = 1500.f;
	float ZeroGDampenerRate = 1.65f;
};
