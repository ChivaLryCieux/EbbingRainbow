#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "OrbitalDetailGrid.generated.h"

class UPointLightComponent;

/** Regenerable, body-fixed content only. Gameplay state belongs outside the streamed actor. */
USTRUCT(BlueprintType)
struct FOrbitalDetailPlacement
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Orbital")
	TSubclassOf<AActor> ActorClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Orbital")
	FTransform LocalTransform = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Orbital")
	FLinearColor Tint = FLinearColor::White;
};

/** Optional authoring component on the placed planet or station. Distances are pivot-local cm. */
UCLASS(ClassGroup=(Orbital), meta=(BlueprintSpawnableComponent))
class EBBINGRAINBOW_API UOrbitalDetailSource : public UActorComponent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Orbital")
	TArray<FOrbitalDetailPlacement> Placements;
};

UCLASS()
class AOrbitalLocalLamp : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalLocalLamp();
	UPROPERTY()
	TObjectPtr<UPointLightComponent> Light;
};

/** A sparse grid per pivot. Never reindex placements as their planet moves through the world. */
UCLASS()
class EBBINGRAINBOW_API UOrbitalDetailGrid : public UActorComponent
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="Orbital")
	bool RegisterDetail(const FOrbitalDetailPlacement& Placement);

	void UpdateViewer(const FVector& LocalViewer, int32& RemainingOps);
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	int32 GetResidentCount() const { return ResidentCount; }

private:
	struct FResidentSlot
	{
		TWeakObjectPtr<AActor> Actor;
		bool bCounted = false;
	};

	struct FCell
	{
		TArray<int32> Indices;
		TArray<FResidentSlot> Residents;
	};

	UPROPERTY(Transient)
	TArray<FOrbitalDetailPlacement> Records;

	TMap<FIntVector, FCell> Cells;
	TSet<FIntVector> Loaded;
	TArray<FIntVector> Pending;
	TArray<FIntVector> Retiring;
	FBox Coverage = FBox(ForceInit);
	FIntVector LastCenter = FIntVector::ZeroValue;
	bool bDirty = true;
	bool bOutside = false;
	bool bUpdating = false;
	int32 ResidentCount = 0;
};
