// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Legacy/DroneSystem/RecycleTypes.h"
#include "HallPhysicsPickup.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UStaticMesh;

UCLASS(Blueprintable, ClassGroup = "EbbingRainbow|Hall")
class EBBINGRAINBOW_API AHallPhysicsPickup : public AActor
{
	GENERATED_BODY()

public:
	AHallPhysicsPickup();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	void InitializeFromType(ERecycleJunkType InType, bool bInFromStash);

	UFUNCTION(BlueprintPure, Category = "Hall|Pickup")
	ERecycleJunkType GetJunkType() const { return JunkType; }

	UFUNCTION(BlueprintPure, Category = "Hall|Pickup")
	FText GetDisplayName() const;

	bool IsFromStash() const { return bFromStash; }
	bool UsesCatalogMesh() const { return bUsesCatalogMesh; }
	bool IsHeld() const { return bHeld; }
	void SetHeld(bool bInHeld);

	UBoxComponent* GetPhysicsBox() const { return PhysicsBox; }
	int32 GetHitEventCount() const { return HitEventCount; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Pickup")
	ERecycleJunkType JunkType = ERecycleJunkType::ScrapTin;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Pickup")
	TObjectPtr<UStaticMesh> OverrideMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Pickup", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Restitution = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Pickup", meta = (ClampMin = "0.0"))
	float Friction = 0.55f;

protected:
	UFUNCTION()
	void HandlePhysicsBoxHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> PhysicsBox;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Mesh;

private:
	void InitializeVisuals();

	bool bFromStash = false;
	bool bUsesCatalogMesh = false;
	bool bHeld = false;
	int32 HitEventCount = 0;
};
