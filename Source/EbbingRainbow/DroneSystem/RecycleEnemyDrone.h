// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "RecycleEnemyDrone.generated.h"

class UPointLightComponent;
class ARecycleDrone;

/** 敌方掠夺无人机: 优先袭击正在搬货的回收无人机, 也会骚扰玩家 */
UCLASS()
class EBBINGRAINBOW_API ARecycleEnemyDrone : public ACharacter
{
	GENERATED_BODY()

public:
	ARecycleEnemyDrone();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float Damage, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	void InitializeEnemy(int32 InEnemyIndex);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> HostileLight;

	UPROPERTY(EditAnywhere, Category = "Recycle|Enemy")
	float MaxHP = 70.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Enemy")
	float CruiseSpeed = 430.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Enemy")
	float AttackRange = 1250.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Enemy")
	float AttackCooldown = 1.45f;

private:
	AActor* SelectTarget();
	void MoveAndAttack(float DeltaSeconds);
	bool HasLineOfSightTo(const AActor* Target) const;
	bool TraceGroundZ(const FVector& XYPos, float& OutGroundZ) const;
	void Die(AActor* DamageCauser);

	float CurrentHP = 70.0f;
	float Cooldown = 0.0f;
	float RetargetTimer = 0.0f;
	float PatrolPhase = 0.0f;
	int32 EnemyIndex = 0;
	FVector HomeLocation = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	TWeakObjectPtr<AActor> CurrentTarget;
};
