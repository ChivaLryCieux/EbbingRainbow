#pragma once

#include "CoreMinimal.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Sanctum/SanctumCharacter.h"
#include "OrbitalCharacter.generated.h"

class AOrbitalStageActor;
class AOrbitalHabitat;
class AOrbitalSkiff;
class AOrbitalSeismicBomb;
class UOrbitalJetpackComponent;
class UOrbitalMovementComponent;
class UOrbitalPillarLinks;
class UOrbitalReferenceFrameComponent;
class UOrbitalTargetingComponent;
enum class EOrbitalZiplineMode : uint8;
struct FOrbitalZiplineHit;
struct FOrbitalZiplineTuning;

/**
 * First-person shooter character for Lvl_Cosmos.
 * Coordinates UOrbitalReferenceFrameComponent, UOrbitalJetpackComponent, and
 * UOrbitalTargetingComponent while handling input forwarding and Skiff seating.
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
	virtual AActor* GetMuzzleVFXFrame() const override;

	void BindStageActor(AOrbitalStageActor* InStage);
	void ApplyLookDelta(float YawDeg, float PitchDeg, float RollDeg);
	void SetSpawnHome(const FVector& InLocation, const FQuat& InRotation);
	void SetSpawnHost(AActor* InHost, const FVector& InLocalLocation, const FQuat& InLocalRotation);
	void RecallToStartBay();
	bool TogglePilot(AOrbitalSkiff& Skiff);
	bool IsPiloting() const { return PilotedSkiff.IsValid(); }
	AOrbitalSkiff* GetPilotedSkiff() const;
	bool BoardZipline(const FOrbitalZiplineHit& Hit);
	void DismountZipline(bool bApplyExitMomentum = true);
	bool IsRidingZipline() const { return ZiplinePhase != EZiplinePhase::None; }
	bool IsZiplineLatching() const { return ZiplinePhase == EZiplinePhase::Latching; }
	int32 GetZiplineEdgeIndex() const { return ZiplineEdgeIndex; }
	int32 GetZiplineTravelSign() const { return ZiplineTravelSign; }
	float GetZiplineReboardCooldown() const { return ZiplineReboardCooldown; }
	bool IsInRadialArrivalGlide() const { return RadialArrivalGlideTimer > 0.f; }
	void ToggleInertialDampeners();
	void ToggleTargetLock();
	void SetLockedTargetIndex(int32 InTargetIndex);
	AOrbitalSeismicBomb* ThrowSeismicBomb(bool bBypassInputLock = false);
	void RefreshOrbitalFrameAfterTeleport();
	void PreMovementOrbitalStep(float DeltaSeconds);

	bool IsInZeroG() const;
	const FQuat& GetViewQuat() const;
	const FQuat& GetBodyQuat() const;
	const FVector& GetActiveGravityDir() const;
	float GetActiveGravityScale() const;
	float GetActiveSurfaceAltitude() const;
	EOrbitalGravityShape GetActiveGravityShape() const;
	AOrbitalGravityZone* GetActiveZone() const;
	float GetJetpackFuel() const;
	const FVector& GetLocalThrustAxes() const;
	bool IsThrusterActive() const;
	bool IsBoostActive() const;
	bool IsRetroBrakeActive() const;
	bool AreDampenersEnabled() const;

	int32 GetReferenceBodyIndex() const;
	bool IsReferenceCoRotating() const;
	uint32 GetGravityCaptureSerial() const;
	int32 GetLastCapturedBodyKey() const;
	const FString& GetLastCapturedBodyLabel() const;
	int32 GetLockedTargetIndex() const;
	float GetSunHeatAlpha() const;
	FVector GetLockedTargetWorldLocation() const;
	FVector GetLockedTargetVelocity() const;
	FLinearColor GetLockedTargetAccent() const;
	FString GetLockedTargetLabel() const;
	float GetDisplaySpeedCmPerSec() const;

	UOrbitalMovementComponent* GetOrbitalMovement() const;
	UOrbitalReferenceFrameComponent* GetReferenceFrameComponent() const { return ReferenceFrame.Get(); }
	UOrbitalJetpackComponent* GetJetpackComponent() const { return Jetpack.Get(); }
	UOrbitalTargetingComponent* GetTargetingComponent() const { return Targeting.Get(); }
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
	enum class EZiplinePhase : uint8 { None = 0, Latching, Riding };

	void OnThrowBombPressed();
	void LeaveSeat(AOrbitalSkiff& Skiff);
	void TickZipline(float DeltaSeconds);
	FVector ComputeZiplineRailUpLocal(const FVector& RailPointLocal, const FVector& TravelDirLocal, EOrbitalZiplineMode Mode) const;
	FVector ComputeZiplineHangPosLocal(const FVector& RailPointLocal, const FVector& TravelDirLocal, bool bIsStem, EOrbitalZiplineMode Mode) const;
	const FOrbitalZiplineTuning& GetActiveZiplineTuning() const;
	void EnsureStageBinding();
	void SyncCameraAndBodyTransform(bool bTeleport = false);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UOrbitalReferenceFrameComponent> ReferenceFrame;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UOrbitalJetpackComponent> Jetpack;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UOrbitalTargetingComponent> Targeting;

	TWeakObjectPtr<AOrbitalSkiff> PilotedSkiff;
	bool bSuitDampeners = false;
	EZiplinePhase ZiplinePhase = EZiplinePhase::None;
	TWeakObjectPtr<UOrbitalPillarLinks> ZiplineNetwork;
	int32 ZiplineEdgeIndex = INDEX_NONE;
	double ZiplineSegmentT = 0.0;
	int32 ZiplineTravelSign = 1;
	float ZiplineSpeed = 0.f;
	float ZiplineLatchSpeed = 9000.f;
	float ZiplineHangOffset = 145.f;
	float ZiplineReboardCooldown = 0.f;
	float ZiplineDismountDragTimer = 0.f;
	float RadialArrivalGlideTimer = 0.f;
	float ZiplineViewAlignTimer = 0.f;
	FVector ZiplineRiderLocalPos = FVector::ZeroVector;
	FVector ZiplineLastTravelDirLocal = FVector::ForwardVector;
	FVector StandingCameraOffset = FVector::ZeroVector;
	TWeakObjectPtr<AOrbitalStageActor> StageActor;
	mutable TWeakObjectPtr<AOrbitalHabitat> CachedOasisHabitat;

	float PendingMoveForward = 0.f;
	float PendingMoveRight = 0.f;
	float BombCooldown = 0.f;
	bool bJumpHeld = false;
	/** GFrameCounter of the last PreMovementOrbitalStep so the co-rotating carry runs exactly once per frame. */
	uint64 LastOrbitalStepFrame = TNumericLimits<uint64>::Max();

	TWeakObjectPtr<AActor> SpawnHostActor;
	FVector SpawnHomeLocation = FVector(-550.f, 0.f, 112.f);
	FQuat SpawnHomeRotation = FQuat::Identity;
};
