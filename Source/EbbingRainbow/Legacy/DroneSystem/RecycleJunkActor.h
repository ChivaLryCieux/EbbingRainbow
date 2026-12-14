// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Legacy/DroneSystem/RecycleTypes.h"
#include "RecycleJunkActor.generated.h"

class UAudioComponent;
class UBoxComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class USoundAttenuation;
class USphereComponent;
class UStaticMeshComponent;

/** 一件可被无人机回收的废料实体; 未吊起时保持轻量, 吊起后切换为真实刚体。 */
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
	int32 GetEstimatedValue() const;
	float GetWinchLoadFactor() const { return TypeInfo.GetWinchLoadFactor(); }
	bool UsesCatalogMesh() const { return bUsesCatalogMesh; }
	FString GetDisplayName() const { return TypeInfo.DisplayName; }
	float GetIntegrity() const { return Integrity; }
	bool IsFragile() const { return TypeInfo.Fragility >= 0.6f; }
	bool IsShattered() const { return bShattered; }
	float GetMassKg() const { return TypeInfo.MassKg; }
	FVector GetGrabLocalOffset() const { return FVector(0.0f, 0.0f, BodyHalfHeight * 0.85f); }

	bool IsCarried() const { return bCarried; }
	bool IsSecured() const { return bSecured; }
	bool IsAvailableForPickup() const { return !bCarried && !bSecured; }

	void BeginCarry(AActor* Carrier);
	void EndCarry();
	void DropAt(const FVector& GroundLocation);
	void ForceDrop();

	void SetSecured(bool bInSecured) { bSecured = bInSecured; }

	/** 把 actor 根点放到地面上的正确高度 (root 中心 = 地面 + 刚体半高)。 */
	void PlaceOnGround(const FVector& GroundLocation);

	UBoxComponent* GetPhysicsBody() const { return PhysicsBody; }
	FVector GetGrabPoint() const;
	float GetBodyHalfHeight() const { return BodyHalfHeight; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> PhysicsBody;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USphereComponent> PickupSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> SignalMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> SignalLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UAudioComponent> RadiationAudioComp;

private:
	void EnablePhysics();
	void InitializeSignalEffects();

	UFUNCTION()
	void HandlePhysicsHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		FVector NormalImpulse, const FHitResult& Hit);

	ERecycleJunkType JunkType = ERecycleJunkType::ScrapTin;
	FRecycleJunkTypeInfo TypeInfo;
	bool bCarried = false;
	bool bSecured = false;
	bool bShattered = false;
	bool bUsesCatalogMesh = false;
	bool bHasBeenLiftedOnce = false;
	float Integrity = 1.0f;
	float LastImpactDamageTime = -10.0f;
	float BodyHalfHeight = 55.0f;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SignalMaterial;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> RadiationAttenuation;

	TWeakObjectPtr<AActor> CarryingActor;
};
