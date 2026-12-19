#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Orbital/OrbitalSolarSystem.h"
#include "Orbital/OrbitalReliquary.h"
#include "OrbitalSceneBuilder.generated.h"

class AOrbitalGravityZone;
struct FOrbitalGravitySample;
class AOrbitalSunActor;
class UMaterialInstanceDynamic;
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
 * Shootable floating orbital target core placed on orbiting planets and space stations.
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalTargetCore : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalTargetCore();

	void InitTarget(const FLinearColor& InColor, int32 InIndex);
	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(
		float DamageAmount,
		struct FDamageEvent const& DamageEvent,
		AController* EventInstigator,
		AActor* DamageCauser) override;

	bool IsShattered() const { return bShattered; }
	int32 GetTargetIndex() const { return TargetIndex; }
	float GetHitRadius() const;

private:
	UPROPERTY()
	TObjectPtr<USphereComponent> HitSphere;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> CoreMesh;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> FrameMesh;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> GlowLight;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> CoreMID;

	FLinearColor BaseColor = FLinearColor(0.25f, 0.90f, 1.0f);
	float HP = 48.f;
	float FlashTimer = 0.f;
	float SpinPhase = 0.f;
	int32 TargetIndex = 0;
	bool bShattered = false;
};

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

	void BuildStage(int32 Seed);

	void SetOrbitsPaused(bool bPaused) { bOrbitsPaused = bPaused; }
	bool AreOrbitsPaused() const { return bOrbitsPaused; }
	double GetSolarSimTime() const { return SolarSimTime; }

	AOrbitalSunActor* GetSunActor() const { return SunActor.Get(); }
	const USpotLightComponent* GetCanopySun() const { return CanopySun; }
	FVector GetSunLocation() const;
	float GetSunHeatAlpha(const FVector& WorldPoint) const;

	const TArray<FOrbitalBodyRuntime>& GetBodies() const { return Bodies; }
	const FOrbitalReliquary& GetReliquary() const { return Reliquary; }
	bool RequestReliquaryLayout(int32 Seed);
	const FOrbitalBodyRuntime* GetBody(int32 Index) const { return Bodies.IsValidIndex(Index) ? &Bodies[Index] : nullptr; }
	const FOrbitalBodyRuntime* FindBodyByKind(EOrbitalBodyKind Kind) const;
	const FOrbitalBodyRuntime* FindBodyForActor(const AActor* QueryActor) const;
	bool TryGetBodyTransformsForActor(const AActor* QueryActor, FTransform& OutPrev, FTransform& OutCurr) const;
	int32 FindReferenceBody(const FVector& WorldPoint, int32 CurrentBodyIndex, bool& bOutCoRotate,
		FOrbitalGravitySample* OutGravity = nullptr) const;
	FVector GetBodyVelocityAt(int32 BodyIndex, const FVector& WorldPoint, bool bIncludeSpin) const;
	FVector GetBodyVelocityForActor(const AActor* QueryActor) const;
	AActor* GetBodyHostActor(int32 BodyIndex) const;

	const TArray<TObjectPtr<AOrbitalGravityZone>>& GetZones() const { return Zones; }
	const TArray<TObjectPtr<AOrbitalTargetCore>>& GetTargets() const { return Targets; }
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

	TArray<FOrbitalBodyRuntime> Bodies;
	FOrbitalReliquary Reliquary;

	TWeakObjectPtr<UPointLightComponent> SolarKey;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> OasisWindows;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CanopyWindows;
	UPROPERTY(Transient)
	TObjectPtr<USpotLightComponent> CanopySun;
	void UpdateOasisSunlight();
	void StreamDetails();
	int32 FirstStreamBody = 0;
	double SolarSimTime = 0.0;
	bool bOrbitsPaused = false;
};
