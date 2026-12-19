#pragma once

#include "CoreMinimal.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Sanctum/SanctumCharacter.h"
#include "OrbitalCharacter.generated.h"

class AOrbitalStageActor;
class AOrbitalSkiff;
class UOrbitalMovementComponent;

/**
 * First-person shooter character for Lvl_Orbital.
 * Supports arbitrary directional gravity inside orbiting stations/planets,
 * Outer Wilds-style orbital reference frames (with velocity conservation),
 * target lock-on + Match Velocity, and 6DOF Zero-G thrusters outside.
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
	virtual FVector GetProjectileInertialVelocity() const override;

	void BindStageActor(AOrbitalStageActor* InStage);
	void ApplyLookDelta(float YawDeg, float PitchDeg, float RollDeg);
	void SetSpawnHome(const FVector& InLocation, const FQuat& InRotation);
	void SetSpawnHost(AActor* InHost, const FVector& InLocalLocation, const FQuat& InLocalRotation);
	void RecallToStartBay();
	bool TogglePilot(AOrbitalSkiff& Skiff);
	bool IsPiloting() const { return PilotedSkiff.IsValid(); }
	AOrbitalSkiff* GetPilotedSkiff() const;
	void ToggleInertialDampeners();
	void ToggleTargetLock();
	void SetLockedTargetIndex(int32 InTargetIndex);
	void RefreshOrbitalFrameAfterTeleport();
	void PreMovementOrbitalStep(float DeltaSeconds);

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

	int32 GetReferenceBodyIndex() const { return ReferenceBodyIndex; }
	bool IsReferenceCoRotating() const { return bRefCoRotating; }
	int32 GetLockedTargetIndex() const { return LockedTargetIndex; }
	float GetSunHeatAlpha() const { return SunHeatAlpha; }
	FVector GetLockedTargetWorldLocation() const;
	FVector GetLockedTargetVelocity() const;
	FLinearColor GetLockedTargetAccent() const;
	FString GetLockedTargetLabel() const;
	float GetDisplaySpeedCmPerSec() const;

	UOrbitalMovementComponent* GetOrbitalMovement() const;
	AOrbitalStageActor* GetStageActor() const { return StageActor.Get(); }

#if !UE_BUILD_SHIPPING
	void SetSmokeControlOverride(bool bEnable, const FVector& InLocalThrust, bool bInBoost, bool bInBrake, float InRollInput);
	void SetSmokeViewDirection(const FVector& WorldDir);
	void SetSmokeJumpHeld(bool bHeld);
#endif

protected:
	virtual bool CanFireWeapon() const override;
	virtual void DoAim(float Yaw, float Pitch) override;
	virtual void DoMove(float Right, float Forward) override;
	virtual void DoJumpStart() override;
	virtual void DoJumpEnd() override;
	virtual void UpdateMovementFeedback(float DeltaSeconds) override;

private:
	void LeaveSeat(AOrbitalSkiff& Skiff);
	TWeakObjectPtr<AOrbitalSkiff> PilotedSkiff;
	bool bSuitDampeners = false;
	FVector StandingCameraOffset = FVector::ZeroVector;
	void EnsureStageBinding();
	void UpdateOrbitalReferenceFrame(float DeltaSeconds, FOrbitalGravitySample& Sample);
	void UpdateSolarHazard(float DeltaSeconds);
	void UpdateGravityZone(const FOrbitalGravitySample& Sample, bool bInitialSnap);
	void UpdateOrientation(float DeltaSeconds);
	void UpdateThrustersAndFuel(float DeltaSeconds);
	void SyncCameraAndBodyTransform(bool bTeleport = false);

	TWeakObjectPtr<AOrbitalStageActor> StageActor;
	int32 ReferenceBodyIndex = INDEX_NONE;
	bool bRefCoRotating = false;
	int32 LockedTargetIndex = INDEX_NONE; // Body index, or Bodies.Num() for Sol
	float SunHeatAlpha = 0.f;
	float SunScorchCooldown = 0.f;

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
	/** GFrameCounter of the last PreMovementOrbitalStep so the co-rotating carry runs exactly once per frame. */
	uint64 LastOrbitalStepFrame = TNumericLimits<uint64>::Max();

	TWeakObjectPtr<AActor> SpawnHostActor;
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
