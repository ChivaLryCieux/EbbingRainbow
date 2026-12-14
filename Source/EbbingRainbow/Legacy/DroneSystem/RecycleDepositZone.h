// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RecycleDepositZone.generated.h"

class UAudioComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

/** 回收撤离折跃传送门: 9m 高黑色巨构门柱 + 寒冰裂隙帷幕 + 极细冲天光缝 + 3D 低频圣咏共鸣 */
UCLASS()
class EBBINGRAINBOW_API ARecycleDepositZone : public AActor
{
	GENERATED_BODY()

public:
	ARecycleDepositZone();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void InitializeZone(float InRadiusCm);
	void SetExtractionHoldActive(bool bActive);
	bool IsExtractionHoldActive() const { return bExtractionHoldActive; }
	bool ContainsLocation(const FVector& WorldPos) const;
	float GetRadius() const { return RadiusCm; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> PedestalMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> LeftPillarMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> RightPillarMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> LintelMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> RiftVeilMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> SignalColumnMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> BeaconLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UAudioComponent> BeaconAudioComp;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> PerimeterPylons;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> RiftVeilMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SignalSlitMID;

private:
	void RebuildPerimeterPylons();
	void EnsureAudioInitialized();

	float RadiusCm = 900.0f;
	float PulsePhase = 0.0f;
	bool bExtractionHoldActive = false;
	bool bAudioInitialized = false;
	bool bVisualsBuilt = false;
};
