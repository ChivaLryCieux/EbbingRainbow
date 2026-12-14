// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Legacy/DroneSystem/RecycleTypes.h"
#include "HallStockpileActor.generated.h"

class UBoxComponent;
class USceneComponent;
class UStaticMeshComponent;

UCLASS(Blueprintable, ClassGroup = "EbbingRainbow|Hall")
class EBBINGRAINBOW_API AHallStockpileActor : public AActor
{
	GENERATED_BODY()

public:
	AHallStockpileActor();

	virtual void BeginPlay() override;

	bool IsSpawnComplete() const { return bSpawnComplete; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Stockpile", meta = (ClampMin = "0.01", Units = "s"))
	float SpawnInterval = 0.15f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Stockpile", meta = (ClampMin = "1"))
	int32 MaxSpawnedItems = 150;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Stockpile", meta = (ClampMin = "0.0", Units = "cm/s"))
	float SpawnJitterSpeed = 120.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Stockpile", meta = (ClampMin = "0"))
	int32 DemoItemCount = 0;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> RootScene;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> SpawnVolume;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> ContainerMesh;

private:
	void SpawnNextItem();

	struct FPendingSpawn
	{
		ERecycleJunkType Type;
		bool bFromStash;
	};

	TArray<FPendingSpawn> PendingItems;
	FTimerHandle SpawnTimer;
	FRandomStream RandomStream;
	int32 SpawnedCount = 0;
	int32 SpawnRetryCount = 0;
	bool bSpawnComplete = false;
};
