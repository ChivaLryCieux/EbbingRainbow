#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Orbital/Framework/OrbitalFrameTypes.h"
#include "Orbital/Framework/OrbitalGravityZone.h"
#include "OrbitalReferenceFrameComponent.generated.h"

class ACharacter;
class UOrbitalMovementComponent;

/**
 * Reusable orbital reference-frame & arbitrary-gravity orientation component:
 * handles body co-orbital carry, velocity-conserving frame switching, gravity-zone sampling
 * with hysteresis, and smooth 6DOF / gravity-aligned pose transitions.
 *
 * Game-specific reactions (audio, targeting clear, jetpack hooks, moving slabs, vehicle settling)
 * attach via delegates and lightweight callbacks without coupling this component to game classes.
 */
UCLASS(ClassGroup = (Orbital), meta = (BlueprintSpawnableComponent))
class EBBINGRAINBOW_API UOrbitalReferenceFrameComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnReferenceBodyChanged, int32 /*OldBodyIndex*/, int32 /*NewBodyIndex*/, bool /*bNewCoRotating*/);
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnGravityFieldTransition, bool /*bEntered*/, AOrbitalGravityZone* /*Zone*/);
	DECLARE_MULTICAST_DELEGATE(FOnBipedGravityCaptured);

	UOrbitalReferenceFrameComponent();

	FOnReferenceBodyChanged OnReferenceBodyChanged;
	FOnGravityFieldTransition OnGravityFieldTransition;
	FOnBipedGravityCaptured OnBipedGravityCaptured;

	void SetMovingFloorQuery(FOrbitalMovingFloorQuery InQuery) { MovingFloorQuery = MoveTemp(InQuery); }
	void SetAttitudeValidator(TFunction<bool(const FQuat&)> InValidator) { AttitudeValidator = MoveTemp(InValidator); }

	void ResetPose(const FQuat& WorldRot);
	void EnterSkiffAttitude(const FQuat& SkiffQuat);
	void RestoreViewAfterDisembark(const FQuat& OldViewQuat);
	void OverrideZeroGAttitude(const FQuat& NewViewQuat);
	void ClearRollVelocity() { RollAngularVel = 0.f; }
	void AddGravityPitch(float Recoil) { GravityLocalPitch = FMath::Clamp(GravityLocalPitch + Recoil, -85.f, 85.f); }

	void RefreshAfterTeleport(
		ACharacter& Owner,
		const IOrbitalFrameProvider* Provider,
		UOrbitalMovementComponent& Move,
		bool bUpdateGravityZone,
		const FOrbitalFrameStepOptions& Options = FOrbitalFrameStepOptions());

	void UpdateReferenceFrame(
		ACharacter& Owner,
		const IOrbitalFrameProvider* Provider,
		UOrbitalMovementComponent& Move,
		float DeltaSeconds,
		FOrbitalGravitySample& OutSample,
		const FOrbitalFrameStepOptions& Options = FOrbitalFrameStepOptions());

	void UpdateGravityZone(
		ACharacter& Owner,
		const IOrbitalFrameProvider* Provider,
		UOrbitalMovementComponent& Move,
		const FOrbitalGravitySample& Sample,
		bool bInitialSnap,
		const FOrbitalFrameStepOptions& Options = FOrbitalFrameStepOptions());

	void UpdateOrientation(
		ACharacter& Owner,
		const UOrbitalMovementComponent* Move,
		float DeltaSeconds,
		const FOrbitalFrameStepOptions& Options = FOrbitalFrameStepOptions());

	void ApplyZiplineViewAlignment(
		const FVector& RailUpWorld,
		const FVector& TravelDirWorld,
		bool bAlignPitchYaw,
		float DeltaSeconds);

	void ApplyLookDelta(float YawDeg, float PitchDeg, float RollDeg, bool bSnapBodyToViewInZeroG = false);

#if !UE_BUILD_SHIPPING
	void SetSmokeViewDirection(const FVector& WorldDir);
#endif

	bool IsInZeroG() const { return bInZeroG; }
	bool IsViewAlignedToGravity() const { return bViewAlignedToGravity; }
	const FQuat& GetViewQuat() const { return ViewQuat; }
	const FQuat& GetBodyQuat() const { return BodyQuat; }
	const FVector& GetActiveGravityDir() const { return ActiveGravityDir; }
	float GetActiveGravityScale() const { return ActiveGravityScale; }
	float GetActiveSurfaceAltitude() const { return ActiveSurfaceAltitude; }
	EOrbitalGravityShape GetActiveGravityShape() const { return ActiveGravityShape; }
	AOrbitalGravityZone* GetActiveZone() const { return ActiveZone.Get(); }
	int32 GetReferenceBodyIndex() const { return ReferenceBodyIndex; }
	bool IsReferenceCoRotating() const { return bRefCoRotating; }
	uint32 GetGravityCaptureSerial() const { return GravityCaptureSerial; }
	int32 GetLastCapturedBodyKey() const { return LastCapturedBodyKey; }
	const FString& GetLastCapturedBodyLabel() const { return LastCapturedBodyLabel; }
	float GetRollAngularVel() const { return RollAngularVel; }
	float GetRecentLookInputTime() const { return RecentLookInputTime; }
	float GetLastRollInput() const { return LastRollInput; }

	static constexpr int32 SunCaptureKey = -2;
	static constexpr int32 StandaloneCaptureKey = -3;

private:
	bool AllowsAttitude(const FQuat& Candidate) const
	{
		return !AttitudeValidator || AttitudeValidator(Candidate);
	}

	FOrbitalMovingFloorQuery MovingFloorQuery;
	TFunction<bool(const FQuat&)> AttitudeValidator;

	int32 ReferenceBodyIndex = INDEX_NONE;
	bool bRefCoRotating = false;

	FQuat BodyQuat = FQuat::Identity;
	FQuat ViewQuat = FQuat::Identity;
	float GravityLocalPitch = 0.f;
	float RollAngularVel = 0.f;
	float LastRollInput = 0.f;

	FVector ActiveGravityDir = FVector(0.f, 0.f, -1.f);
	float ActiveGravityScale = 1.25f;
	float ActiveSurfaceAltitude = 0.f;
	EOrbitalGravityShape ActiveGravityShape = EOrbitalGravityShape::DirectionalBox;
	TWeakObjectPtr<AOrbitalGravityZone> ActiveZone;
	bool bInZeroG = false;
	bool bViewAlignedToGravity = true;
	bool bHadGravityField = false;
	float GravityAudioCooldown = 0.f;
	float RecentLookInputTime = 0.f;
	bool bStandingOnMovingSlab = false;
	FVector LastMovingSlabVelWorld = FVector::ZeroVector;

	int32 LastCapturedBodyKey = INDEX_NONE;
	TWeakObjectPtr<const AOrbitalGravityZone> LastCapturedFallbackZone;
	FString LastCapturedBodyLabel;
	uint32 GravityCaptureSerial = 0;
	double LastGravityExitTime = -100.0;
	bool bPendingGravityExitReset = false;
};
