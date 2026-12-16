#pragma once

#include "CoreMinimal.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Sanctum/SanctumCharacter.h"
#include "OrbitalCharacter.generated.h"

class UOrbitalMovementComponent;

/**
 * First-person shooter character for the Lvl_Orbital demo.
 * Supports arbitrary directional gravity inside station segments and
 * Outer Wilds-style 6DOF Zero-G thrusters + full quaternion orientation outside.
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalCharacter : public ASanctumCharacter
{
	GENERATED_BODY()

public:
	AOrbitalCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void AddWeaponRecoil(float Recoil) override;

	void ApplyLookDelta(float YawDeg, float PitchDeg, float RollDeg);
	void SetSpawnHome(const FVector& InLocation, const FQuat& InRotation);
	void RecallToStartBay();
	void ToggleInertialDampeners();
	void ToggleControlsHelp();

	bool IsInZeroG() const { return bInZeroG; }
	const FQuat& GetViewQuat() const { return ViewQuat; }
	const FQuat& GetBodyQuat() const { return BodyQuat; }
	const FVector& GetActiveGravityDir() const { return ActiveGravityDir; }
	float GetActiveGravityScale() const { return ActiveGravityScale; }
	float GetActiveSurfaceAltitude() const { return ActiveSurfaceAltitude; }
	EOrbitalGravityShape GetActiveGravityShape() const { return ActiveGravityShape; }
	AOrbitalGravityZone* GetActiveZone() const { return ActiveZone.Get(); }
	float GetJetpackFuel() const { return JetpackFuel; }
	const FVector& GetLocalThrustAxes() const { return LocalThrustAxes; }
	bool IsThrusterActive() const { return bThrusterActive; }
	bool IsBoostActive() const { return bBoostActive; }
	bool IsRetroBrakeActive() const { return bRetroBrakeActive; }
	bool AreDampenersEnabled() const;
	UOrbitalMovementComponent* GetOrbitalMovement() const;

#if !UE_BUILD_SHIPPING
	void SetSmokeControlOverride(bool bEnable, const FVector& InLocalThrust, bool bInBoost, bool bInBrake, float InRollInput);
	void SetSmokeViewDirection(const FVector& WorldDir);
#endif

protected:
	virtual void DoAim(float Yaw, float Pitch) override;
	virtual void DoMove(float Right, float Forward) override;
	virtual void DoJumpStart() override;
	virtual void DoJumpEnd() override;
	virtual void UpdateMovementFeedback(float DeltaSeconds) override;

private:
	void UpdateGravityZone(float DeltaSeconds, bool bInitialSnap);
	void UpdateOrientation(float DeltaSeconds);
	void UpdateThrustersAndFuel(float DeltaSeconds);
	void SyncCameraAndBodyTransform();

	FQuat BodyQuat = FQuat::Identity;
	FQuat ViewQuat = FQuat::Identity;
	float GravityLocalPitch = 0.f;
	float RollAngularVel = 0.f;

	FVector ActiveGravityDir = FVector(0.f, 0.f, -1.f);
	float ActiveGravityScale = 1.25f;
	float ActiveSurfaceAltitude = 0.f;
	EOrbitalGravityShape ActiveGravityShape = EOrbitalGravityShape::DirectionalBox;
	TWeakObjectPtr<AOrbitalGravityZone> ActiveZone;
	bool bInZeroG = false;

	float PendingMoveForward = 0.f;
	float PendingMoveRight = 0.f;
	bool bJumpHeld = false;
	float AirborneHoldTime = 0.f;

	float JetpackFuel = 1.0f;
	float FuelRegenDelay = 0.f;
	FVector LocalThrustAxes = FVector::ZeroVector;
	bool bThrusterActive = false;
	bool bBoostActive = false;
	bool bRetroBrakeActive = false;

	FVector SpawnHomeLocation = FVector(-550.f, 0.f, 112.f);
	FQuat SpawnHomeRotation = FQuat::Identity;

#if !UE_BUILD_SHIPPING
	bool bSmokeOverride = false;
	FVector SmokeLocalThrust = FVector::ZeroVector;
	bool bSmokeBoost = false;
	bool bSmokeBrake = false;
	float SmokeRollInput = 0.f;
#endif
};
