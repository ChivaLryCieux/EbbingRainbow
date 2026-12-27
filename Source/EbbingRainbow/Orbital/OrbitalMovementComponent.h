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
 * CharacterMovementComponent extended with an Outer Wilds-inspired 6DOF Zero-G
 * custom movement mode, Newtonian momentum preservation, Match-Velocity braking,
 * and coordinated orbital reference-frame handling alongside UE 5.9 arbitrary gravity.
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
	void EnterZipline();
	bool IsRidingZipline() const;

	void SetZeroGThrustInput(
		const FVector& WorldAccel,
		bool bInBoosting,
		bool bInBraking,
		float InCruiseSpeedCap = 16000.f);
	void SetZeroGGravityAccel(const FVector& InGravityAccel) { PendingZeroGGravityAccel = InGravityAccel; }
	void ClearZeroGGravityAccel() { PendingZeroGGravityAccel = FVector::ZeroVector; bSkiffGrounded = false; }
	bool IsSkiffGrounded() const { return bSkiffGrounded; }
	const FVector& GetSkiffGroundNormal() const { return SkiffGroundNormal; }
	FVector GetSkiffSeatOffset() const;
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

private:
	FVector PendingZeroGAccel = FVector::ZeroVector;
	FVector PendingZeroGGravityAccel = FVector::ZeroVector;
	bool bSkiffGrounded = false;
	FVector SkiffGroundNormal = FVector::UpVector;
	float SkiffImpactAudioCooldown = 0.f;
	FVector SeatCompression = FVector::ZeroVector;
	float SeatImpactTime = 0.f;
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
