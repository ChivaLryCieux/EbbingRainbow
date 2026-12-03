// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RecycleDepositZone.generated.h"

class UStaticMeshComponent;

/** 回收交付区: 无光效 Cube 占位, 范围内的废料在倒计时结束时全部传送回大厅仓库 */
UCLASS()
class EBBINGRAINBOW_API ARecycleDepositZone : public AActor
{
	GENERATED_BODY()

public:
	ARecycleDepositZone();

	virtual void BeginPlay() override;

	void InitializeZone(float InRadiusCm);
	bool ContainsLocation(const FVector& WorldPos) const;
	float GetRadius() const { return RadiusCm; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> PlaceholderCube;

private:
	float RadiusCm = 900.0f;
};
