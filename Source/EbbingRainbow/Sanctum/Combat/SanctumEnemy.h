#pragma once

#include "CoreMinimal.h"
#include "Campaign/Combat/ERCombatInterfaces.h"
#include "Campaign/Combat/ERProjectile.h"
#include "GameFramework/Actor.h"
#include "SanctumEnemy.generated.h"

class UPhysicalMaterial;
class USanctumDroneExhaust;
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
class EBBINGRAINBOW_API ASanctumDrone : public AActor, public IERCombatEnemy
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
	void SetObjectiveTarget(AActor* InTarget, float InDamagePerShot = 2.0f);
	AActor* GetObjectiveTarget() const { return ObjectiveTarget.Get(); }

	void ApplyDroneDamage(float Amount, const FVector& HitDir, const FHitResult* Hit = nullptr);

	float GetHP() const { return HP; }
	float GetMaxHP() const { return MaxHP; }
	EDroneKind GetKind() const { return Kind; }
	bool IsEngaged() const { return bEngaged; }
	bool IsDead() const { return bDead; }
	void SetRoomAwake(bool bAwake);
	int32 GetRoomIndex() const { return RoomIndex; }
	float GetBodyRadius() const;

	/** 敌人血条：仅在受击后的一段时间内可见，随后淡出。 */
	bool IsHealthBarVisible() const { return !bDead && HP > 0.f && HealthBarTimer > 0.f; }
	float GetHealthBarAlpha() const { return HealthBarAlpha; }

	//~ Begin IERCombatEnemy
	virtual bool IsEnemyDead() const override { return IsDead(); }
	virtual bool IsEnemyEngaged() const override { return IsEngaged(); }
	virtual bool IsEnemyHealthBarVisible() const override { return IsHealthBarVisible(); }
	virtual float GetEnemyHealthBarAlpha() const override { return GetHealthBarAlpha(); }
	virtual float GetEnemyHP() const override { return GetHP(); }
	virtual float GetEnemyMaxHP() const override { return GetMaxHP(); }
	virtual float GetEnemyBodyRadius() const override { return GetBodyRadius(); }
	//~ End IERCombatEnemy

private:
	friend class UERSmokeDriverSubsystem;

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
	void SpawnOrb(const FVector& Dir, float Speed, float ProjRadius, float ProjDamage,
		ESanctumRound Round = ESanctumRound::Standard);
	void TickRoomAttack(float Dt, const FVector& PlayerAim, bool bCanAim);
	void InitRoomWeapons();
	void UpdateLaser();
	void HideWeaponEffects();
	bool TickPulseCharge(float Dt);
	void LoadWreckMeshes();
	void BreakApart();
	void TickBurst(float Dt);
	FVector GetGunOrigin() const;
	void EnterRagdoll(const FVector& HitDir);
	void SetFlightActive(bool bActive);
	void FlyWithThrust(float Dt, FVector DesiredVelocity, float Yaw, float FloorZ, float CeilingZ);
	void DamageFlight(float Amount, const FVector& Direction, const FHitResult* Hit);
	void CancelVolley();
	void UpdateExhaust(float Dt);
	float GetFlightDamage() const;

	// Only the room-based Sanctum encounter uses gravity and paired thrusters.
	bool bRoomFlight = false;
	FVector LastSighting = FVector::ZeroVector;
	FVector LockedAim = FVector::ZeroVector;
	FRandomStream WeaponRandom;
	float RoomShotDamage = 4.f;
	float RoomCadence = 2.3f;
	float BurstElapsed = -1.f;
	int32 BurstShots = 0;
	float SweepSign = 1.f;
	FVector HoverAnchor = FVector::ZeroVector;
	bool bBraking = false;
	bool bLaserLocked = false;
	bool bBreakupPending = false;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> AimBeams;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> ChargingBall;

	UPROPERTY(Transient)
	TArray<TObjectPtr<class UStaticMesh>> WreckMeshes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> WreckPieces;

	FVector VentOffset = FVector::ZeroVector;
	float LeftDamage = 0.f;
	float RightDamage = 0.f;
	float Shock = 0.f;
	float ImpactRelease = 0.f;
	float RecoveryTime = 0.f;
	float AvoidCooldown = 0.f;

	UPROPERTY(Transient)
	TObjectPtr<USanctumDroneExhaust> Exhaust;

	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInterface> ExhaustMaterial;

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
	bool bJustWokenFromSleep = false;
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
	TWeakObjectPtr<AActor> ObjectiveTarget;
	float ObjectiveShotDamage = 2.0f;
	FVector LastHostLocation = FVector::ZeroVector;
	FVector HostLinearVelocity = FVector::ZeroVector;
	bool bRagdollDetached = false;
	float DeathTimer = 0.f;
	FVector RagdollInitialScale = FVector::OneVector;

	// 性能与脏检查缓存（零每帧重复脏写灯光与同辈数组堆分配）
	int32 CachedGlowMode = -1; // 0=base, 1=telegraph, 2=flash
	uint8 CushionAxisCursor = 0;
	FVector CachedCushionPush = FVector::ZeroVector;
	TArray<AActor*> ScratchSiblingActors;
};
