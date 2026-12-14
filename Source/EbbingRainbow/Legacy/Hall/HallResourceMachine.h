// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Legacy/DroneSystem/RecycleTypes.h"
#include "HallResourceMachine.generated.h"

class UPointLightComponent;
class USphereComponent;
class UStaticMeshComponent;
class AHallPhysicsPickup;

UCLASS(Blueprintable, ClassGroup = "EbbingRainbow|Hall")
class EBBINGRAINBOW_API AHallResourceMachine : public AActor
{
	GENERATED_BODY()

public:
	AHallResourceMachine();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

	bool IsInteractionCandidate(const FVector& ViewLocation, const FVector& ViewForward, float& OutDistanceSq) const;
	FText GetInteractionPrompt(const AHallPhysicsPickup* Held) const;
	float AcceptItem(AHallPhysicsPickup* Item);

	ERecycleResourceKind GetResourceKind() const { return ResourceKind; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Machine")
	ERecycleResourceKind ResourceKind = ERecycleResourceKind::Oxygen;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Machine")
	FText MachineName = INVTEXT("资源转化仪");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Machine", meta = (ClampMin = "40.0", Units = "cm"))
	float InteractionRadius = 260.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Machine", meta = (ClampMin = "-1.0", ClampMax = "1.0"))
	float MinViewDot = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Machine", meta = (ClampMin = "0.0", Units = "cm"))
	float CloseRangeOverride = 130.0f;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> MachineMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USphereComponent> InteractionSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> MachineLight;

	float BaseLightIntensity = 220.0f;
	float FlashTimeRemaining = 0.0f;
};

UCLASS(Blueprintable, ClassGroup = "EbbingRainbow|Hall")
class EBBINGRAINBOW_API AHallOxygenGenerator : public AHallResourceMachine
{
	GENERATED_BODY()

public:
	AHallOxygenGenerator();
};

UCLASS(Blueprintable, ClassGroup = "EbbingRainbow|Hall")
class EBBINGRAINBOW_API AHallPowerGenerator : public AHallResourceMachine
{
	GENERATED_BODY()

public:
	AHallPowerGenerator();
};
