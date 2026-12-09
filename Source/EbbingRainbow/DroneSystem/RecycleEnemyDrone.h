// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "RecycleEnemyDrone.generated.h"

class UAudioComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class USpotLightComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class ERecycleEnemyRole : uint8
{
	Scout,
	Interceptor
};

UENUM(BlueprintType)
enum class ERecycleEnemyState : uint8
{
	Patrol,
	Investigate,
	Locking,
	Attacking
};

/** 敌方机械掠夺单位: 侦察型(冷白色真实探照灯巡逻扫描) / 拦截型(高速劫货), 含 1.1s 激光锁定预警与实弹/射线打击 */
UCLASS()
class EBBINGRAINBOW_API ARecycleEnemyDrone : public ACharacter
{
	GENERATED_BODY()

public:
	ARecycleEnemyDrone();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float Damage, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	void InitializeEnemy(int32 InEnemyIndex, ERecycleEnemyRole InRole = ERecycleEnemyRole::Scout, bool bStartAlerted = false);
	void AlertToLocation(const FVector& NoiseLocation);
	void SetExtractionAlert(const FVector& DepositLocation);
	void StopCombatOnMissionEnd();

	ERecycleEnemyRole GetRole() const { return Role; }
	ERecycleEnemyState GetEnemyState() const { return EnemyState; }
	bool IsLockingTarget() const { return EnemyState == ERecycleEnemyState::Locking; }
	bool IsPlayerInSearchlight() const { return bPlayerInSearchlight; }
	AActor* GetCurrentTarget() const { return CurrentTarget.Get(); }
	float GetLockProgress() const { return FMath::Clamp(LockTimer / FMath::Max(0.1f, LockDuration), 0.0f, 1.0f); }
	float GetCurrentHP() const { return CurrentHP; }
	float GetMaxHP() const { return MaxHP; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> HostileLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USpotLightComponent> SearchLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> LaserBeamMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UAudioComponent> PatrolAudioComp;

	UPROPERTY(EditAnywhere, Category = "Recycle|Enemy")
	float MaxHP = 70.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Enemy")
	float CruiseSpeed = 370.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Enemy")
	float AttackRange = 1850.0f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Enemy")
	float AttackCooldown = 2.4f;

	UPROPERTY(EditAnywhere, Category = "Recycle|Enemy")
	float LockDuration = 1.9f;

private:
	AActor* SelectTarget();
	bool IsPlayerInSearchlightCone(const APawn* Player, float& OutDist) const;
	bool EvaluatePlayerSpotted(const APawn* Player, bool& bOutInSearchlight) const;
	void EnsureAudioInitialized();
	void UpdateMovementAndCombat(float DeltaSeconds);
	void UpdateBeamVisual(const FVector& Start, const FVector& End, float RadiusScale, float EmissiveStrength);
	bool HasLineOfSightTo(const AActor* Target) const;
	bool TraceGroundZ(const FVector& XYPos, float& OutGroundZ) const;
	void Die(AActor* DamageCauser);

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LaserBeamMID;

	ERecycleEnemyRole Role = ERecycleEnemyRole::Scout;
	ERecycleEnemyState EnemyState = ERecycleEnemyState::Patrol;

	float CurrentHP = 70.0f;
	float Cooldown = 0.0f;
	float RetargetTimer = 0.0f;
	float LockTimer = 0.0f;
	float EvadeProgress = 0.0f;
	float PostEscapeGraceTimer = 0.0f;
	float FireBeamTimer = 0.0f;
	float HitSparkTimer = 0.0f;
	float InvestigateTimer = 0.0f;
	float PatrolPhase = 0.0f;
	int32 EnemyIndex = 0;

	bool bExtractionAlert = false;
	bool bAudioInitialized = false;
	bool bPlayerInSearchlight = false;
	bool bHadSpottedPlayer = false;
	FVector HomeLocation = FVector::ZeroVector;
	FVector LastKnownPlayerLoc = FVector::ZeroVector;
	FVector InvestigateLocation = FVector::ZeroVector;
	FVector ExtractionLocation = FVector::ZeroVector;
	FVector LastBeamEnd = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	TWeakObjectPtr<AActor> CurrentTarget;
};
