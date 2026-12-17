#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrbitalSceneBuilder.generated.h"

class AOrbitalGravityZone;
class UMaterialInstanceDynamic;
class UPointLightComponent;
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
 * Shootable floating orbital target core placed inside gravity segments and Zero-G space.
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

/** Owns the playable gravity fields and the nine campaign objectives. */
UCLASS()
class EBBINGRAINBOW_API AOrbitalStageActor : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalStageActor();

	void BuildStage(int32 Seed);

	const TArray<TObjectPtr<AOrbitalGravityZone>>& GetZones() const { return Zones; }
	const TArray<TObjectPtr<AOrbitalTargetCore>>& GetTargets() const { return Targets; }
	int32 GetShatteredCount() const;
	int32 GetTotalTargetCount() const { return Targets.Num(); }

private:
	friend class FOrbitalBuilder;

	UPROPERTY() TArray<TObjectPtr<AOrbitalGravityZone>> Zones;
	UPROPERTY() TArray<TObjectPtr<AOrbitalTargetCore>> Targets;
};
