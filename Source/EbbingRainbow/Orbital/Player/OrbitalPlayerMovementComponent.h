#pragma once

#include "CoreMinimal.h"
#include "Orbital/Framework/OrbitalMovementComponent.h"
#include "OrbitalPlayerMovementComponent.generated.h"

/**
 * Game-layer extension of UOrbitalMovementComponent for Lvl_Cosmos:
 * adds Zipline custom movement mode, piloted Skiff contact/seat shock response,
 * hull impact audio, and satellite/zipline falling-braking overrides.
 */
UCLASS()
class EBBINGRAINBOW_API UOrbitalPlayerMovementComponent : public UOrbitalMovementComponent
{
	GENERATED_BODY()

public:
	void EnterZipline();
	bool IsRidingZipline() const;

	bool IsSkiffGrounded() const { return bSkiffGrounded; }
	const FVector& GetSkiffGroundNormal() const { return SkiffGroundNormal; }
	FVector GetSkiffSeatOffset() const;

protected:
	virtual void PhysCustom(float deltaTime, int32 Iterations) override;
	virtual void OnEnterZeroG() override;
	virtual void OnExitZeroG() override;
	virtual void OnClearZeroGGravityAccel() override;
	virtual void OnPreMovementStep(float DeltaTime) override;
	virtual bool ShouldDisableFallingBraking(bool& bOutDisableLateralFriction) const override;
	virtual float GetZeroGCruiseSpeedCap() const override;
	virtual float GetZeroGBrakeDecelRate(float RelSpeed) const override;
	virtual float GetZeroGHardSafetySpeed() const override;
	virtual bool ShouldCancelGravityInDampeners(float& OutMaxCancelAccel) const override;
	virtual bool ShouldApplyAtmosphereForce() const override;
	virtual void MoveCustomZeroG(FVector& InOutDelta, const FVector& GravityAccel, float DeltaTime, bool bHasThrust) override;

private:
	bool IsPilotingSkiff() const;

	bool bSkiffGrounded = false;
	FVector SkiffGroundNormal = FVector::UpVector;
	float SkiffImpactAudioCooldown = 0.f;
	FVector SeatCompression = FVector::ZeroVector;
	float SeatImpactTime = 0.f;
};
