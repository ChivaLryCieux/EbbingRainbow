#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ERProjectile.generated.h"

class USphereComponent;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

enum class ESanctumRound : uint8
{
	Standard,
	Pulse,
	Tracer,
	Crescent
};

/** A post-physics muzzle already includes the current frame's movement and view rotation. */
enum class EProjectileLaunch : uint8
{
	Immediate,
	PostPhysicsMuzzle
};

/**
 * 共通战斗弹丸 Actor（由 UERProjectilePoolSubsystem 复用托管）：
 * 从 SanctumEnemy 中独立出来，消除 Campaign/ 底座对具体敌人头文件的反向依赖。
 */
UCLASS()
class EBBINGRAINBOW_API ASanctumProjectile : public AActor
{
	GENERATED_BODY()

public:
	ASanctumProjectile();

	void InitProjectile(
		AActor* InShooter,
		bool bInFromPlayer,
		const FVector& InVelocity,
		float InDamage,
		float InRadius,
		const FLinearColor& Color,
		float EmissiveStrength,
		const FVector& VisualScale,
		float InLifeSeconds,
		ESanctumRound InRound = ESanctumRound::Standard,
		EProjectileLaunch Launch = EProjectileLaunch::Immediate);

	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	void Deactivate();
	bool IsPoolActive() const { return bActive; }
	bool IsFromPlayer() const { return bFromPlayer; }
	void SetLifeRemaining(float InLifeSeconds) { LifeRemaining = FMath::Max(0.2f, InLifeSeconds); }

private:
	friend class UERSmokeDriverSubsystem;
	bool TryHitPlayer(APawn* Player, const FVector& Start, const FVector& End, const FHitResult& Hit);
	void AdvancePulse(float Dt, APawn* Player);
	ESanctumRound Round = ESanctumRound::Standard;

	UPROPERTY()
	TObjectPtr<USphereComponent> Collision;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Visual;

	UPROPERTY()
	TObjectPtr<UStaticMesh> SphereMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CrescentMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> CrescentMaterial;

	float CrescentAge = 0.f;
	uint64 SkipMovementFrame = MAX_uint64;
	TWeakObjectPtr<AActor> Shooter;
	FVector Velocity = FVector::ZeroVector;
	bool bActive = false;
	bool bFromPlayer = false;
	float Damage = 10.f;
	float Radius = 14.f;
	float LifeRemaining = 4.f;
};
