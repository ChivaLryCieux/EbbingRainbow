#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Orbital/OrbitalGravityZone.h"
#include "OrbitalReferenceFrameComponent.generated.h"

class AOrbitalCharacter;
class AOrbitalStageActor;
class UOrbitalJetpackComponent;
class UOrbitalMovementComponent;
class UOrbitalTargetingComponent;

/**
 * 轨道参考系与任意方向重力组件：
 * 承载星体随动、参考系切换速度守恒、重力区采样与 6DOF/重力姿态对齐。
 */
UCLASS(ClassGroup = (Orbital), meta = (BlueprintSpawnableComponent))
class EBBINGRAINBOW_API UOrbitalReferenceFrameComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UOrbitalReferenceFrameComponent();

	void ResetPose(const FQuat& WorldRot);
	void EnterSkiffAttitude(const FQuat& SkiffQuat);
	void RestoreViewAfterDisembark(const FQuat& OldViewQuat);
	void ClearRollVelocity() { RollAngularVel = 0.f; }
	void AddGravityPitch(float Recoil) { GravityLocalPitch = FMath::Clamp(GravityLocalPitch + Recoil, -85.f, 85.f); }

	void RefreshAfterTeleport(
		AOrbitalCharacter& Owner,
		AOrbitalStageActor* Stage,
		UOrbitalMovementComponent& Move,
		bool bUpdateGravityZone);

	void UpdateReferenceFrame(
		AOrbitalCharacter& Owner,
		AOrbitalStageActor* Stage,
		UOrbitalMovementComponent& Move,
		UOrbitalTargetingComponent* Targeting,
		float DeltaSeconds,
		FOrbitalGravitySample& OutSample);

	void UpdateGravityZone(
		AOrbitalCharacter& Owner,
		UOrbitalMovementComponent& Move,
		const FOrbitalGravitySample& Sample,
		bool bInitialSnap);

	void UpdateOrientation(
		AOrbitalCharacter& Owner,
		const UOrbitalJetpackComponent* Jetpack,
		float DeltaSeconds);

	void ApplyZiplineViewAlignment(
		const FVector& RailUpWorld,
		const FVector& TravelDirWorld,
		bool bAlignPitchYaw,
		float DeltaSeconds);

	void ApplyLookDelta(AOrbitalCharacter& Owner, float YawDeg, float PitchDeg, float RollDeg);

#if !UE_BUILD_SHIPPING
	void SetSmokeViewDirection(AOrbitalCharacter& Owner, const FVector& WorldDir);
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

	static constexpr int32 SunCaptureKey = -2;
	static constexpr int32 StandaloneCaptureKey = -3;

private:
	int32 ReferenceBodyIndex = INDEX_NONE;
	bool bRefCoRotating = false;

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
