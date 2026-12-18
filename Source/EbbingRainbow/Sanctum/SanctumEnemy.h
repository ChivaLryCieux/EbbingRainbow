#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SanctumEnemy.generated.h"

class UPhysicalMaterial;
class UPointLightComponent;
class USkeletalMeshComponent;
class USphereComponent;
class UStaticMeshComponent;

UENUM()
enum class EDroneKind : uint8
{
	Concept,
	SciFi
};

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
		float InLifeSeconds);

	virtual void Tick(float DeltaSeconds) override;
	void Deactivate();
	bool IsPoolActive() const { return bActive; }

private:
	UPROPERTY()
	TObjectPtr<USphereComponent> Collision;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Visual;

	TWeakObjectPtr<AActor> Shooter;
	FVector Velocity = FVector::ZeroVector;
	bool bActive = false;
	bool bFromPlayer = false;
	float Damage = 10.f;
	float Radius = 14.f;
	float LifeRemaining = 4.f;
};

UCLASS()
class EBBINGRAINBOW_API ASanctumDrone : public AActor
{
	GENERATED_BODY()

public:
	ASanctumDrone();

	void InitDrone(
		EDroneKind InKind,
		const FVector& InRoomCenter,
		float InRoomHalf,
		float InRoomHeight,
		int32 InRoomIndex,
		int32 InSeed,
		int32 InPressure);

	virtual void Tick(float DeltaSeconds) override;

	virtual float TakeDamage(
		float DamageAmount,
		struct FDamageEvent const& DamageEvent,
		AController* EventInstigator,
		AActor* DamageCauser) override;

	void SetZeroGMode(bool bInZeroG);
	bool IsZeroGMode() const { return bZeroGMode; }
	void SetOrbitHost(AActor* InHost);

	void ApplyDroneDamage(float Amount, const FVector& HitDir);

	float GetHP() const { return HP; }
	float GetMaxHP() const { return MaxHP; }
	EDroneKind GetKind() const { return Kind; }
	bool IsEngaged() const { return bEngaged; }
	bool IsDead() const { return bDead; }
	int32 GetRoomIndex() const { return RoomIndex; }
	float GetBodyRadius() const;

	/** 敌人血条：仅在受击后的一段时间内可见，随后淡出。 */
	bool IsHealthBarVisible() const { return !bDead && HP > 0.f && HealthBarTimer > 0.f; }
	float GetHealthBarAlpha() const { return HealthBarAlpha; }

private:
	struct FPendingShot
	{
		float Delay = 0.f;
		FVector Dir = FVector::ForwardVector;
		float Speed = 1400.f;
		float ProjRadius = 20.f;
		float ProjDamage = 8.f;
	};

	void QueryFloorCeiling(const FVector& Pos, float& OutFloorZ, float& OutCeilZ) const;
	bool IsPointClear(const FVector& Point, float ExtraMargin) const;
	void PickRoamTarget();
	void FireBarrage(const FVector& AimDir);
	void SpawnOrb(const FVector& Dir, float Speed, float ProjRadius, float ProjDamage);
	void EnterRagdoll(const FVector& HitDir);

	UPROPERTY()
	TObjectPtr<USphereComponent> BodySphere;

	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> ConceptMesh;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> SciFiMesh;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> GlowLight;

	UPROPERTY()
	TObjectPtr<UPhysicalMaterial> BouncePhysMat;

	EDroneKind Kind = EDroneKind::Concept;
	FVector RoomCenter = FVector::ZeroVector;
	float RoomHalf = 3400.f;
	float RoomHeight = 3200.f;
	int32 RoomIndex = INDEX_NONE;
	FRandomStream Rng;

	float HP = 100.f;
	float MaxHP = 100.f;

	// 血条显示状态（受击才出现，数秒后淡出）
	float HealthBarTimer = 0.f;
	float HealthBarAlpha = 0.f;

	FVector Velocity = FVector::ZeroVector;
	FVector RoamTarget = FVector::ZeroVector;
	float RoamTimer = 0.f;

	bool bEngaged = false;
	bool bTelegraphing = false;
	float LostSightTimer = 0.f;
	float AttackCooldown = 1.5f;
	float TelegraphTimer = 0.f;
	float StrafeSign = 1.f;
	float StrafeFlipTimer = 3.f;
	int32 PatternToggle = 0;

	float HoverPhase = 0.f;
	float HitFlashTimer = 0.f;
	float BaseLightIntensity = 3.2f;
	FLinearColor BaseGlowColor = FLinearColor(1.f, 0.35f, 0.08f);
	FVector KnockbackVel = FVector::ZeroVector;
	TArray<FPendingShot> PendingShots;

	bool bDead = false;
	bool bZeroGMode = false;
	TWeakObjectPtr<AActor> OrbitHost;
	FVector LastHostLocation = FVector::ZeroVector;
	FVector HostLinearVelocity = FVector::ZeroVector;
	bool bRagdollDetached = false;
	float DeathTimer = 0.f;
	FVector RagdollInitialScale = FVector::OneVector;
};
