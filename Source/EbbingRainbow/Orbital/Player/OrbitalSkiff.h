#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "OrbitalSkiff.generated.h"

class AOrbitalCharacter;
class AOrbitalGravityZone;
class AOrbitalStageActor;
class UArrowComponent;
class UPoseableMeshComponent;
class UStaticMeshComponent;
class UOrbitalSkiffTrail;

struct FSkiffContactResult
{
	bool bHit = false;
	bool bGrounded = false;
	float ImpactSpeed = 0.f;
	FVector GroundNormal = FVector::UpVector;
	FVector GroundPoint = FVector::ZeroVector;
	FVector SlideVelocity = FVector::ZeroVector;
	FVector AngularImpulse = FVector::ZeroVector; // body-space change in rad/s
	FVector ImpactNormal = FVector::UpVector;
	FVector ImpactPoint = FVector::ZeroVector;
};

/**
 * Independent physics component for an unpiloted Skiff so exiting in mid-air
 * or with residual velocity lets it fall, skid, experience atmospheric drag,
 * and settle onto walkable terrain without enabling AOrbitalSkiff's ActorTick
 * (which stays reserved strictly for canopy sliding).
 */
UCLASS(ClassGroup = (Orbital))
class EBBINGRAINBOW_API UOrbitalSkiffPhysicsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UOrbitalSkiffPhysicsComponent();

	void BeginFlight(AOrbitalStageActor* InStage, int32 InRefBodyIndex, bool bInCoRotating, const FVector& InVelocity, AOrbitalGravityZone* InZone);
	void StopFlight();

	bool IsSimulating() const { return bSimulating; }
	const FVector& GetVelocity() const { return Velocity; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	TWeakObjectPtr<AOrbitalStageActor> StageActor;
	TWeakObjectPtr<AOrbitalGravityZone> ActiveZone;
	int32 RefBodyIndex = INDEX_NONE;
	bool bRefCoRotating = false;
	FVector Velocity = FVector::ZeroVector;
	float SettledTime = 0.f;
	float ImpactAudioCooldown = 0.f;
	bool bSimulating = false;
};

/** Four swept wings around a single seat. +X points down the boarding lane.
 * In flight the pilot movement component
 * carries the hull and sweeps its full span in the existing orbital frame. */
UCLASS(Placeable)
class EBBINGRAINBOW_API AOrbitalSkiff : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalSkiff();
	virtual void PostRegisterAllComponents() override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
	virtual void PostEditUndo() override;
	UFUNCTION(CallInEditor, Category="Skiff|Effects", meta=(DisplayName="预览着陆火花和扬尘"))
	void PreviewSkid();
#endif

	/** Per lamp, in candela. Left and right share an intensity. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Skiff|Lighting", meta=(DisplayName="上翼探照灯强度 (cd)", ClampMin="0", UIMax="300", Delta="1"))
	float UpperSearchlightIntensity = 65.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Skiff|Lighting", meta=(DisplayName="下翼探照灯强度 (cd)", ClampMin="0", UIMax="300", Delta="1"))
	float LowerSearchlightIntensity = 24.f;

	virtual void Tick(float DeltaSeconds) override;

	void Park(AActor* Host);
	void SetHomeDock(AActor& Host);
	void RecallToDock();
	void Board(AOrbitalCharacter& Hero);
	FVector GetPilotEyeOffset() const;
	bool CanBoard(const AOrbitalCharacter& Hero) const;
	bool CanRepair(const AOrbitalCharacter& Hero) const;
	bool IsRepaired() const { return bRepaired; }
	void SetRepaired(bool bInRepaired);
	bool FindExit(const AOrbitalCharacter& Hero, FVector& OutPosition) const;
	bool AllowsAttitude(const FQuat& Rotation) const;
	void ApplyContact(const FSkiffContactResult& Contact, const FVector& Gravity, AActor* SurfaceFrame);
	FQuat AdvanceImpactSpin(const FQuat& Attitude, float Dt, bool bGrounded, bool bStabilize);
	bool IsSpinning() const { return !ImpactSpin.IsNearlyZero(.01); }
	void ResolveFlightTravel(
		FVector& Delta,
		FVector& Velocity,
		const FVector& GravityDir,
		float GravityMag,
		float DeltaSeconds,
		bool bThrusting,
		FSkiffContactResult& OutContact,
		bool bIgnorePawns = false) const;
	void LimitTravel(FVector& Delta, FVector& Velocity) const;
	void BeginUnpilotedFlight(AOrbitalStageActor* InStage, int32 InRefBodyIndex, bool bInCoRotating, const FVector& InVelocity, AOrbitalGravityZone* InZone);
	void StopUnpilotedFlight();
	FVector GetUnpilotedVelocity() const;
	bool IsSimulatingUnpiloted() const;
	void SetJets(const FVector& Thrust, bool bBoost);
	bool HasHull() const;

private:
	UOrbitalSkiffTrail* GetOrCreateTrail();
	TWeakObjectPtr<UOrbitalSkiffTrail> Trail;
	FVector ImpactSpin = FVector::ZeroVector;
	double NextSkidSound = 0.;
	double NextDebris = 0.;
	double NextStrike = 0.;
	void RefreshSearchlights();
	void SetCanopyOpen(bool bOpen, bool bImmediate = false);
	void UpdateCanopyPose();
	void SeatPilot(AOrbitalCharacter& Hero);

	float CanopyTravel = 1.f;
	bool bOpening = true;
	bool bRepaired = false;

	TWeakObjectPtr<AActor> HomeDock;
	FTransform DockPose = FTransform::Identity;

	UPROPERTY(VisibleAnywhere, Category="Skiff")
	TObjectPtr<UStaticMeshComponent> Hull;

	/** Seated eye position. The arrow points down the nose. */
	UPROPERTY(VisibleAnywhere, Category="Skiff")
	TObjectPtr<UArrowComponent> PilotEye;

	UPROPERTY(Transient)
	TObjectPtr<UPoseableMeshComponent> SeatedPilot;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Canopy;

	/** Constructor order matches ExhaustPorts. Never load a saved two-engine list from an older level. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> WingJets;

	UPROPERTY(VisibleAnywhere, Category="Skiff")
	TObjectPtr<UOrbitalSkiffPhysicsComponent> PhysicsComp;
};
