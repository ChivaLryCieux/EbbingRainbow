// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RecycleStashDisplayActor.generated.h"

class UStaticMeshComponent;

/** 大厅回收品实体堆放展示: 从 URecycleStashSubsystem 读取库存并生成一小堆“捡回来的垃圾” */
UCLASS()
class EBBINGRAINBOW_API ARecycleStashDisplayActor : public AActor
{
	GENERATED_BODY()

public:
	ARecycleStashDisplayActor();
	virtual void BeginPlay() override;
	void Rebuild();

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(EditAnywhere, Category = "Recycle|Stash")
	int32 MaxVisualItems = 72;

private:
	TArray<TObjectPtr<UStaticMeshComponent>> VisualComponents;
};
