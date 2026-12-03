// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RecycleDrone.generated.h"

class USphereComponent;
class USkeletalMeshComponent;
class UPointLightComponent;
class UStaticMeshComponent;
class UPhysicsHandleComponent;
class ARecycleJunkActor;

UENUM(BlueprintType)
enum class ERecycleDroneState : uint8
{
	FollowPlayer,
	MovingToJunk,
	DescendingToJunk,
	LiftingCargo,
	Delivering,
	DescendingToDeposit,
	ReleasingCargo,
	Stunned
};

/** 回收无人机: 高空接近, 垂直下放吊钩, 用弹簧物理悬挂货物运输。 */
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
	bool IsTransporting() const;
	bool IsCarryingCargo() const { return CargoJunk.IsValid(); }
	ARecycleJunkActor* GetCargo() const { return CargoJunk.Get(); }
	ARecycleJunkActor* GetTaskJunk() const;

	/** 敌方干扰: 释放物理悬挂并短暂失控。 */
	void DamageDrone(float Damage, const FVector& HitDirection);

	ERecycleDroneState GetState() const { return State; }
	FString GetStateLabel() const;
	float GetSwingAngleDegrees() const { return CurrentSwingAngle; }
	float GetCargoSpeed() const;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USphereComponent> CollisionSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USkeletalMeshComponent> DroneMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> DroneLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPhysicsHandleComponent> PhysicsHandle;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> CableMesh;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float CruiseSpeed = 680.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float CargoSpeed = 420.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float VerticalSpeed = 240.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float MinGroundClearance = 105.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float TransportCruiseAltitude = 900.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float CableLength = 320.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float HookOffset = 30.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float ApproachArrivalRadius = 140.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float DescentArrivalRadius = 32.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float HandleLinearStiffness = 700.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float HandleLinearDamping = 140.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float HandleAngularStiffness = 4000.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float HandleAngularDamping = 1200.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float MaxCargoSpeed = 1200.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float MaxCargoAngularSpeed = 6.0f;

private:
	FVector ComputeFollowTarget() const;
	FVector ComputeSlotOffset(int32 Slot) const;
	FVector ComputeHookLocation() const;
	FVector ComputeJunkApproachPoint(const ARecycleJunkActor& Junk) const;
	FVector ComputeDepositDropPoint() const;
	FVector ComputeDepositApproachPoint() const;
	FVector ComputeDroneTargetForCargoCenter(const FVector& CargoCenter) const;
	void UpdateState(float DeltaSeconds);
	void MoveTowards(const FVector& TargetPos, float DeltaSeconds, float MaxSpeed, float MinClearance);
	void MoveVertically(const FVector& TargetPos, float DeltaSeconds, float MaxSpeed);
	void EnterState(ERecycleDroneState NewState);
	void AttachCargo(ARecycleJunkActor* Junk);
	void ReleaseCargoAtDeposit();
	void ForceDropCargo();
	void UpdateCargoHandle();
	void UpdateCable();
	void UpdateSwingTelemetry(float DeltaSeconds);
	bool TraceGround(const FVector& XYPos, float& OutGroundZ) const;

	ERecycleDroneState State = ERecycleDroneState::FollowPlayer;
	TWeakObjectPtr<ARecycleJunkActor> TargetJunk;
	TWeakObjectPtr<ARecycleJunkActor> CargoJunk;
	FVector DepositCenter = FVector::ZeroVector;
	FVector DepositDropPoint = FVector::ZeroVector;
	FVector HandleStartLocation = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	FVector LastVelocity = FVector::ZeroVector;
	int32 FollowSlot = 0;
	float StunTimer = 0.0f;
	float DamageCooldown = 0.0f;
	float HoverPhase = 0.0f;
	float StateTimer = 0.0f;
	float StateLogTimer = 0.0f;
	float CurrentSwingAngle = 0.0f;
	float MaxSwingAngle = 0.0f;
	float SwingLogTimer = 0.0f;
};
