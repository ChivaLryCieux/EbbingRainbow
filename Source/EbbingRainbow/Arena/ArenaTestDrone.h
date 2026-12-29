#pragma once

#include "CoreMinimal.h"
#include "Campaign/Combat/ERCombatInterfaces.h"
#include "GameFramework/Actor.h"
#include "ArenaTestDrone.generated.h"

class UPointLightComponent;
class USphereComponent;
class UStaticMeshComponent;

/**
 * Lightweight target drone used only by the Arena proving ground.
 * Keeps the Sanctum encounter untouched while reusing the shared projectile
 * pool and IERCombatEnemy contract.
 */
UCLASS()
class EBBINGRAINBOW_API AArenaTestDrone : public AActor, public IERCombatEnemy
{
	GENERATED_BODY()

public:
	AArenaTestDrone();

	void InitDrone(int32 InIndex, const FVector& InHome, float InHP, float InDamage, float InFireInterval, bool bInHeavy);
	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	float GetHP() const { return HP; }
	float GetMaxHP() const { return MaxHP; }
	bool IsDroneDead() const { return bDead; }
	bool IsHeavy() const { return bHeavy; }

	//~ IERCombatEnemy
	virtual bool IsEnemyDead() const override { return bDead; }
	virtual bool IsEnemyEngaged() const override { return !bDead; }
	virtual bool IsEnemyHealthBarVisible() const override { return !bDead && HealthBarTimer > 0.f; }
	virtual float GetEnemyHealthBarAlpha() const override { return FMath::Clamp(HealthBarTimer / 0.5f, 0.f, 1.f); }
	virtual float GetEnemyHP() const override { return HP; }
	virtual float GetEnemyMaxHP() const override { return MaxHP; }
	virtual float GetEnemyBodyRadius() const override { return 126.f; }

private:
	void Die();

	UPROPERTY()
	TObjectPtr<USphereComponent> BodySphere;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> DroneMesh;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> GlowLight;

	FVector Home = FVector::ZeroVector;
	FVector VisualMeshRestLocation = FVector::ZeroVector;
	FVector VisualScale = FVector(1.f);
	int32 Index = 0;
	bool bHeavy = false;
	bool bDead = false;

	float HP = 140.f;
	float MaxHP = 140.f;
	float Damage = 6.f;
	float FireInterval = 2.0f;
	float FireTimer = 1.2f;
	float HealthBarTimer = 0.f;
	float Age = 0.f;
	float OrbitAngle = 0.f;
	float HoverPhase = 0.f;
	float OrbitSpeed = 0.55f;
	float OrbitRadiusX = 145.f;
	float OrbitRadiusY = 235.f;
	float HoverHeight = 390.f;
	float DeathTime = 0.f;
	float HitFlash = 0.f;
};
