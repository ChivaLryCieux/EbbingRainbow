// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RecycleDrone.generated.h"

class USphereComponent;
class USkeletalMeshComponent;
class UPointLightComponent;
class UStaticMeshComponent;
class UPhysicsConstraintComponent;
class UCableComponent;
class UAudioComponent;
class ARecycleJunkActor;

UENUM(BlueprintType)
enum class ERecycleDroneState : uint8
{
	FollowPlayer,
	MovingToJunk,
	DescendingToJunk,
	LiftingCargo,
	EscortingCargo,
	Delivering,
	DescendingToDeposit,
	ReleasingCargo,
	Stunned
};

/** 回收无人机: 高空接近, 绞盘放绳磁吸吊装, Chaos 绳索约束悬吊与风摆双向反馈。 */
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
	void RedirectToPortal(const FVector& InDepositCenter);
	bool IsAvailableForPickupCommand() const;
	bool IsTransporting() const;
	bool IsCarryingCargo() const { return CargoJunk.IsValid(); }
	ARecycleJunkActor* GetCargo() const { return CargoJunk.Get(); }
	ARecycleJunkActor* GetTaskJunk() const;

	/** 敌方干扰: 释放绳索约束并短暂失控。 */
	void DamageDrone(float Damage, const FVector& HitDirection);

	ERecycleDroneState GetState() const { return State; }
	FString GetStateLabel() const;
	float GetSwingAngleDegrees() const { return CurrentSwingAngle; }
	float GetCargoSpeed() const;
	float GetCableTension() const { return CurrentTension; }
	float GetCurrentWinchLength() const { return CurrentWinchLength; }
	float GetCargoIntegrity() const;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USphereComponent> CollisionSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USkeletalMeshComponent> DroneMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> DroneLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USphereComponent> WinchAnchor;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPhysicsConstraintComponent> TetherConstraint;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UCableComponent> TetherCable;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> HookMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> HookLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UAudioComponent> RotorAudioComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UAudioComponent> WinchAudioComp;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float CruiseSpeed = 680.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float LightCargoSpeed = 480.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float HeavyCargoSpeed = 300.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float VerticalSpeed = 240.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float MinGroundClearance = 105.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float TransportCruiseAltitude = 760.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float HoverPickupHeight = 330.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float TransportCableLength = 250.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float MinWinchLength = 35.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float MaxWinchLength = 460.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float WinchLowerSpeed = 280.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float WinchReelSpeedLight = 210.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float WinchReelSpeedHeavy = 105.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float HookOffset = 30.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float ApproachArrivalRadius = 140.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float MaxCargoSpeed = 1400.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Drone")
	float MaxCargoAngularSpeed = 5.5f;

private:
	FVector ComputeFollowTarget() const;
	FVector ComputeSlotOffset(int32 Slot) const;
	FVector ComputeHookLocation() const;
	FVector ComputeJunkApproachPoint(const ARecycleJunkActor& Junk) const;
	FVector ComputeDepositDropPoint() const;
	FVector ComputeDepositApproachPoint() const;
	void UpdateState(float DeltaSeconds);
	void MoveTowards(const FVector& TargetPos, float DeltaSeconds, float MaxSpeed, float MinClearance, float CustomResponse = -1.0f);
	void MoveVertically(const FVector& TargetPos, float DeltaSeconds, float MaxSpeed);
	void EnterState(ERecycleDroneState NewState);
	void AttachCargo(ARecycleJunkActor* Junk);
	void ReleaseCargoAtDeposit();
	void ForceDropCargo();
	void ApplyWinchLimit(float NewLength);
	void HideWinchVisuals();
	void ShowWinchVisuals(const FLinearColor& LightColor);
	void UpdateCargoPhysics(float DeltaSeconds);
	void ApplyPeerSeparation(float DeltaSeconds);
	void EnsureAudioInitialized();
	void UpdateAudio(float DeltaSeconds);
	void UpdateSwingTelemetry(float DeltaSeconds);
	bool TraceGround(const FVector& XYPos, float& OutGroundZ) const;

	ERecycleDroneState State = ERecycleDroneState::FollowPlayer;
	TWeakObjectPtr<ARecycleJunkActor> TargetJunk;
	TWeakObjectPtr<ARecycleJunkActor> CargoJunk;
	FVector DepositCenter = FVector::ZeroVector;
	FVector DepositDropPoint = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	FVector LastVelocity = FVector::ZeroVector;
	FVector CargoPullDir = FVector::ZeroVector;
	int32 FollowSlot = 0;
	float StunTimer = 0.0f;
	float DamageCooldown = 0.0f;
	float HoverPhase = 0.0f;
	float StateTimer = 0.0f;
	float WinchDeployTimer = 0.0f;
	float LatchTimer = 0.0f;
	float TouchdownSlackTimer = 0.0f;
	float SlackTargetLength = 0.0f;
	float StateLogTimer = 0.0f;
	float CurrentWinchLength = 35.0f;
	float CurrentTension = 0.0f;
	float CurrentSwingAngle = 0.0f;
	float MaxSwingAngle = 0.0f;
	float SwingLogTimer = 0.0f;
	bool bWinchDeploying = false;
	bool bTouchdownSlackStarted = false;
	bool bAudioInitialized = false;
};
