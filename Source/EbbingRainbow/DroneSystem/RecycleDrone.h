// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RecycleDrone.generated.h"

class USphereComponent;
class USkeletalMeshComponent;
class UPointLightComponent;
class ARecycleJunkActor;

UENUM(BlueprintType)
enum class ERecycleDroneState : uint8
{
	FollowPlayer,
	MovingToJunk,
	Delivering,
	Stunned
};

/** 回收无人机: 跟随玩家, 接到指令后飞去搬运废料并送回交付区 */
UCLASS()
class EBBINGRAINBOW_API ARecycleDrone : public AActor
{
	GENERATED_BODY()

public:
	ARecycleDrone();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void SetFollowSlot(int32 InSlot) { FollowSlot = InSlot; }
	int32 GetFollowSlot() const { return FollowSlot; }
	bool AssignPickup(ARecycleJunkActor* Junk, const FVector& InDepositCenter);
	bool IsAvailableForPickupCommand() const;
	bool IsTransporting() const { return State == ERecycleDroneState::MovingToJunk || State == ERecycleDroneState::Delivering; }
	bool IsCarryingCargo() const { return CargoJunk.IsValid(); }
	ARecycleJunkActor* GetCargo() const { return CargoJunk.Get(); }
	ARecycleJunkActor* GetTaskJunk() const;

	/** 敌方干扰: 掉落货物并短暂失控 */
	void DamageDrone(float Damage, const FVector& HitDirection);

	ERecycleDroneState GetState() const { return State; }
	FString GetStateLabel() const;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USphereComponent> CollisionSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USkeletalMeshComponent> DroneMesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> DroneLight;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float CruiseSpeed = 680.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float CargoSpeed = 500.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float MinGroundClearance = 105.0f;

private:
	FVector ComputeFollowTarget() const;
	FVector ComputeSlotOffset(int32 Slot) const;
	void UpdateState(float DeltaSeconds);
	void MoveTowards(const FVector& TargetPos, float DeltaSeconds, float MaxSpeed);
	void AttachCargo(ARecycleJunkActor* Junk);
	void DropCargoAtDeposit();
	void ForceDropCargo();
	bool TraceGround(const FVector& XYPos, float& OutGroundZ) const;

	ERecycleDroneState State = ERecycleDroneState::FollowPlayer;
	TWeakObjectPtr<ARecycleJunkActor> TargetJunk;
	TWeakObjectPtr<ARecycleJunkActor> CargoJunk;
	FVector DepositCenter = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	int32 FollowSlot = 0;
	float StunTimer = 0.0f;
	float DamageCooldown = 0.0f;
	float HoverPhase = 0.0f;
};
