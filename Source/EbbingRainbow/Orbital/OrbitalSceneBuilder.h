#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Orbital/OrbitalSolarSystem.h"
#include "Orbital/OrbitalSatellite.h"
#include "Orbital/OrbitalOasisGameplay.h"
#include "Orbital/OrbitalReliquary.h"
#include "Orbital/OrbitalTargetCore.h"
#include "OrbitalSceneBuilder.generated.h"

class AOrbitalGlacierAtmosphere;
class AOrbitalGravityZone;
class AOrbitalMonolithCube;
struct FOrbitalGravitySample;
class AOrbitalSunActor;
class UMaterialInstanceDynamic;
class UOrbitalCalderaFractureComponent;
class UOrbitalCalderaShiftComponent;
class UPointLightComponent;
class USpotLightComponent;
class UProceduralMeshComponent;
class USceneComponent;
class USphereComponent;
class UStaticMeshComponent;

EBBINGRAINBOW_API UProceduralMeshComponent* CreateOrbitalDustRingMesh(
	AActor* Owner,
	USceneComponent* Parent,
	const FVector& LocalPos,
	const FRotator& LocalRot,
	float InnerRadius,
	float OuterRadius,
	int32 Segments = 192,
	bool bTransientPreview = false);

/**
 * Owns the central Sun, five orbiting bodies (Caldera, Oasis, Glacier, Meridian, Reliquary),
 * their gravity fields, and the 9 campaign target objectives.
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalStageActor : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalStageActor();

	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void BuildStage(int32 Seed);

	void SetOrbitsPaused(bool bPaused) { bOrbitsPaused = bPaused; }
	bool AreOrbitsPaused() const { return bOrbitsPaused; }
	double GetSolarSimTime() const { return SolarSimTime; }

	AOrbitalSunActor* GetSunActor() const { return SunActor.Get(); }
	AOrbitalGravityZone* GetSunGravityZone() const { return SunGravityZone.Get(); }
	const USpotLightComponent* GetCanopySun() const { return CanopySun; }
	UOrbitalCalderaFractureComponent* GetCalderaFracture() const { return CalderaFracture.Get(); }
	UOrbitalCalderaShiftComponent* GetCalderaShifter() const { return CalderaShifter.Get(); }
	AOrbitalGlacierAtmosphere* GetGlacierAtmosphere() const { return GlacierAtmosphere.Get(); }
#if !UE_BUILD_SHIPPING
	void SetSmokeSolarSimTime(double NewTime);
#endif
	FVector GetSunLocation() const;
	float GetSunHeatAlpha(const FVector& WorldPoint) const;

	const TArray<FOrbitalBodyRuntime>& GetBodies() const { return Bodies; }
	const FOrbitalReliquary& GetReliquary() const { return Reliquary; }
	const FOrbitalOasisTrial& GetOasisTrial() const { return OasisTrial; }
	FOrbitalOasisTrial& GetOasisTrialMutable() { return OasisTrial; }
	bool RequestReliquaryLayout(int32 Seed);
	void SetReliquaryExitOpen(bool bShouldOpen);
	bool CanWakeReliquaryBoss() const;
	bool TryWakeReliquaryBoss();
	const FOrbitalBodyRuntime* GetBody(int32 Index) const
	{
		if (Index != INDEX_NONE && Index == Satellite.Frame.BodyIndex) return &Satellite.Frame;
		return Bodies.IsValidIndex(Index) ? &Bodies[Index] : nullptr;
	}
	const FOrbitalBodyRuntime* FindBodyByKind(EOrbitalBodyKind Kind) const;
	const FOrbitalBodyRuntime* FindBodyForActor(const AActor* QueryActor) const;
	bool TryGetBodyTransformsForActor(const AActor* QueryActor, FTransform& OutPrev, FTransform& OutCurr) const;
	int32 FindReferenceBody(const FVector& WorldPoint, int32 CurrentBodyIndex, bool& bOutCoRotate,
		FOrbitalGravitySample* OutGravity = nullptr, const AOrbitalGravityZone* CurrentZone = nullptr) const;
	FVector GetBodyVelocityAt(int32 BodyIndex, const FVector& WorldPoint, bool bIncludeSpin) const;
	FVector GetBodyVelocityForActor(const AActor* QueryActor) const;
	AActor* GetBodyHostActor(int32 BodyIndex) const;

	const TArray<TObjectPtr<AOrbitalGravityZone>>& GetZones() const { return Zones; }
	const TArray<TObjectPtr<AOrbitalTargetCore>>& GetTargets() const { return Targets; }
	const TArray<TObjectPtr<AOrbitalMonolithCube>>& GetMonolithCubes() const { return MonolithCubes; }
	bool TryHitTargetCoreInRestFrame(
		const FVector& Start,
		const FVector& End,
		float Radius,
		float Damage,
		AActor* ShooterActor,
		AActor* ProjectileActor,
		float MaxFraction);
	int32 GetShatteredCount() const;
	int32 GetTotalTargetCount() const { return Targets.Num(); }

private:
	friend class FOrbitalBuilder;

	UPROPERTY()
	TObjectPtr<AOrbitalSunActor> SunActor;

	UPROPERTY()
	TObjectPtr<AOrbitalGravityZone> SunGravityZone;

	UPROPERTY()
	TArray<TObjectPtr<AOrbitalGravityZone>> Zones;

	UPROPERTY()
	TArray<TObjectPtr<AOrbitalTargetCore>> Targets;

	UPROPERTY()
	TArray<TObjectPtr<AOrbitalMonolithCube>> MonolithCubes;

	TArray<FOrbitalBodyRuntime> Bodies;
	FOrbitalSatellite Satellite;
	FOrbitalReliquary Reliquary;
	FOrbitalOasisTrial OasisTrial;

	TWeakObjectPtr<UPointLightComponent> SolarKey;
	TWeakObjectPtr<UOrbitalCalderaFractureComponent> CalderaFracture;
	TWeakObjectPtr<UOrbitalCalderaShiftComponent> CalderaShifter;
	TWeakObjectPtr<AOrbitalGlacierAtmosphere> GlacierAtmosphere;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> OasisWindows;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CanopyWindows;
	UPROPERTY(Transient)
	TObjectPtr<USpotLightComponent> CanopySun;
	void InitOasisSunlight();
	void UpdateOasisSunlight();
	void StreamDetails();
	int32 FirstStreamBody = 0;
	double SolarSimTime = 0.0;
	bool bOrbitsPaused = false;
};
