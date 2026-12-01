// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DroneSystem/RecycleTypes.h"
#include "RecycleJunkActor.generated.h"

class USphereComponent;
class UStaticMeshComponent;

/** 一件可被无人机回收的废料实体 (原型: 无复杂物理, 保证拾取/运输链路稳定) */
UCLASS()
class EBBINGRAINBOW_API ARecycleJunkActor : public AActor
{
	GENERATED_BODY()

public:
	ARecycleJunkActor();

	void InitializeJunk(ERecycleJunkType InType);

	static ARecycleJunkActor* SpawnJunk(UWorld* World, ERecycleJunkType Type, const FVector& GroundLocation, float YawDeg = 0.0f);

	ERecycleJunkType GetJunkType() const { return JunkType; }
	const FRecycleJunkTypeInfo& GetTypeInfo() const { return TypeInfo; }
	int32 GetEstimatedValue() const { return TypeInfo.BaseValue; }
	FString GetDisplayName() const { return TypeInfo.DisplayName; }

	bool IsCarried() const { return bCarried; }
	bool IsSecured() const { return bSecured; }
	bool IsAvailableForPickup() const { return !bCarried && !bSecured; }

	void BeginCarry(AActor* Carrier);
	void DropAt(const FVector& GroundLocation);
	void ForceDrop();

	void SetSecured(bool bInSecured) { bSecured = bInSecured; }

	/** 把 actor 根点放到地面上的正确高度 (root 中心 = 地面 + PickupRadius) */
	void PlaceOnGround(const FVector& GroundLocation);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USphereComponent> PickupSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Mesh;

private:
	ERecycleJunkType JunkType = ERecycleJunkType::ScrapTin;
	FRecycleJunkTypeInfo TypeInfo;
	bool bCarried = false;
	bool bSecured = false;

	TWeakObjectPtr<AActor> CarryingActor;
};
