#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Orbital/Framework/OrbitalFrameTypes.h"
#include "Orbital/World/OrbitalSolarSystem.h"
#include "Orbital/World/OrbitalProjectileTargets.h"
#include "Orbital/Structures/OrbitalSatellite.h"
#include "Orbital/Oasis/OrbitalOasisGameplay.h"
#include "Orbital/Structures/OrbitalReliquary.h"
#include "Orbital/Combat/OrbitalTargetCore.h"
#include "OrbitalSceneBuilder.generated.h"

class AOrbitalCharacter;
class AOrbitalGlacierAtmosphere;
class AOrbitalGravityZone;
class AOrbitalMonolithCube;
struct FOrbitalGravitySample;
struct FOrbitalZiplineHit;
class AOrbitalSunActor;
class UDirectionalLightComponent;
class UMaterialInstanceDynamic;
class UOrbitalCalderaFractureComponent;
class UOrbitalCalderaShiftComponent;
class UOrbitalPillarLinks;
class UOrbitalSolarSyncComponent;
class UPointLightComponent;
class USpotLightComponent;
class UProceduralMeshComponent;
class USceneComponent;
class USphereComponent;
class UStaticMeshComponent;

UCLASS()
class UOrbitalSolarSyncComponent final : public UActorComponent
{
	GENERATED_BODY()

public:
	UOrbitalSolarSyncComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
};

EBBINGRAINBOW_API UProceduralMeshComponent* CreateOrbitalDustRingMesh(
	AActor* Owner,
	USceneComponent* Parent,
	const FVector& LocalPos,
	const FRotator& LocalRot,
	float InnerRadius,
	float OuterRadius,
	float SurfaceRadius,
	int32 Segments = 192,
	bool bTransientPreview = false);

/**
 * Owns the central Sun, five orbiting bodies (Caldera, Oasis, Glacier, Meridian, Reliquary),
 * their gravity fields, and the 9 campaign target objectives.
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalStageActor : public AActor, public IOrbitalFrameProvider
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
	const USpotLightComponent* GetCanopySun() const;
	const UDirectionalLightComponent* GetLocalSolarSun() const;
	void SyncLocalSolarLight();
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
	UOrbitalPillarLinks* GetMeridianZiplines() const { return MeridianZiplines.Get(); }
	bool FindAimedZipline(const AOrbitalCharacter& Hero, FOrbitalZiplineHit& OutHit) const;
	bool TryBoardZipline(AOrbitalCharacter& Hero) const;
	bool RequestReliquaryLayout(int32 Seed);
	void SetReliquaryExitOpen(bool bShouldOpen);
	bool CanWakeReliquaryBoss() const;
	bool TryWakeReliquaryBoss();
	virtual const FOrbitalBodyRuntime* GetBody(int32 Index) const override
	{
		if (Index != INDEX_NONE && Index == Satellite.Frame.BodyIndex) return &Satellite.Frame;
		return Bodies.IsValidIndex(Index) ? &Bodies[Index] : nullptr;
	}
	const FOrbitalBodyRuntime* FindBodyByKind(EOrbitalBodyKind Kind) const;
	virtual const FOrbitalBodyRuntime* FindBodyForActor(const AActor* QueryActor) const override;
	virtual int32 FindReferenceBody(const FVector& WorldPoint, int32 CurrentBodyIndex, bool& bOutCoRotate,
		FOrbitalGravitySample* OutGravity = nullptr, const AOrbitalGravityZone* CurrentZone = nullptr) const override;
	virtual FVector GetBodyVelocityAt(int32 BodyIndex, const FVector& WorldPoint, bool bIncludeSpin) const override;
	FVector GetBodyVelocityForActor(const AActor* QueryActor) const;
	virtual AActor* GetBodyHostActor(int32 BodyIndex) const override;
	virtual bool ResolveGravityCaptureInfo(const AOrbitalGravityZone* Zone, int32& OutKey, FString& OutLabel) const override;

	const TArray<TObjectPtr<AOrbitalGravityZone>>& GetZones() const { return Zones; }
	const TArray<TObjectPtr<AOrbitalTargetCore>>& GetTargets() const { return Targets; }
	const TArray<TObjectPtr<AOrbitalMonolithCube>>& GetMonolithCubes() const { return MonolithCubes; }
	const FOrbitalProjectileTargets& GetProjectileTargets() const { return ProjectileTargets; }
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

	void RegisterRootedMaterial(UMaterialInterface* Mat) { if (Mat) RootedMaterials.AddUnique(Mat); }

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

	FOrbitalProjectileTargets ProjectileTargets;

	/** GC 强引用池：确保由栈临时构造器创建的运行时 MID（如 Reliquary Mats.Mint）在整局内不被回收。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInterface>> RootedMaterials;

	TArray<FOrbitalBodyRuntime> Bodies;
	FOrbitalSatellite Satellite;
	FOrbitalReliquary Reliquary;
	FOrbitalOasisTrial OasisTrial;

	TWeakObjectPtr<UPointLightComponent> SolarKey;
	TWeakObjectPtr<UOrbitalCalderaFractureComponent> CalderaFracture;
	TWeakObjectPtr<UOrbitalCalderaShiftComponent> CalderaShifter;
	TWeakObjectPtr<AOrbitalGlacierAtmosphere> GlacierAtmosphere;
	TWeakObjectPtr<UOrbitalPillarLinks> MeridianZiplines;
	void StreamDetails();
	void DestroySpawnedStageActors();
	int32 FirstStreamBody = 0;
	double SolarSimTime = 0.0;
	bool bOrbitsPaused = false;
};
