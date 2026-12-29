#pragma once

#include "CoreMinimal.h"
#include "Campaign/Combat/ERCombatInterfaces.h"
#include "GameFramework/Actor.h"
#include "QueenBoss.generated.h"

class AArenaMarkerRing;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class USceneComponent;
class USphereComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EQueenState : uint8
{
	Dormant,
	Intro,
	Chase,
	StompWindup,
	StompRecover,
	MissileWindup,
	MissileLaunch,
	LaserWindup,
	LaserSweep,
	Recover,
	Stagger,
	Dead
};

UENUM(BlueprintType)
enum class EQueenAction : uint8
{
	None,
	Stomp,
	Missile,
	Laser
};

/**
 * Original Queen-class spider mech boss for the Arena proving ground.
 *
 * Design pillars:
 *  - Stomp: close-range area slam with a painted ground telegraph; move out.
 *  - Sky-fire missiles: dorsal silos launch a ballistic salvo above the open
 *    roof; red target rings mark each landing zone; keep moving.
 *  - Laser sweep: a low radial beam traverses the arena; jump over it.
 *
 * The three attacks rotate rather than repeating: phase 2 (<=65% HP) adds the
 * laser, phase 3 (<=32% HP) shortens every telegraph and cooldown. The exposed
 * cyclops eye is a real 2x weak point on the collision sphere.
 */
UCLASS()
class EBBINGRAINBOW_API AQueenBoss : public AActor, public IERCombatEnemy, public IERBossHUDProvider
{
	GENERATED_BODY()

public:
	AQueenBoss();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	void InitializeQueen(float InFloorZ);
	void StartIntro();

	//~ IERCombatEnemy
	virtual bool IsEnemyDead() const override { return State == EQueenState::Dead; }
	virtual bool IsEnemyEngaged() const override { return State != EQueenState::Dormant && State != EQueenState::Dead; }
	virtual bool IsEnemyHealthBarVisible() const override { return false; }
	virtual float GetEnemyHealthBarAlpha() const override { return 0.f; }
	virtual float GetEnemyHP() const override { return HP; }
	virtual float GetEnemyMaxHP() const override { return MaxHP; }
	virtual float GetEnemyBodyRadius() const override { return 330.f; }

	//~ IERBossHUDProvider
	virtual FString GetBossDisplayName() const override { return TEXT("QUEEN // 蛛形女王"); }
	virtual bool IsBossBarVisible() const override { return State != EQueenState::Dormant && State != EQueenState::Dead; }
	virtual float GetBossHP() const override { return HP; }
	virtual float GetBossMaxHP() const override { return MaxHP; }
	virtual int32 GetBossPhase() const override { return Phase; }
	virtual void GetBossPhaseThresholds(TArray<float>& OutFractions) const override
	{
		OutFractions = { 0.65f, 0.32f };
	}

	float GetHP() const { return HP; }
	float GetMaxHP() const { return MaxHP; }
	int32 GetPhase() const { return Phase; }
	EQueenState GetQueenState() const { return State; }
	EQueenAction GetLastAction() const { return LastAction; }
	bool IsAwake() const { return State != EQueenState::Dormant; }
	bool IsBossRevealed() const { return State != EQueenState::Dormant; }
	bool IsBossDead() const { return State == EQueenState::Dead; }
	float GetStateTime() const { return StateTime; }
	float GetStompRadius() const { return 820.f; }
	FVector GetStompCenter() const { return StompCenter; }
	bool IsStompTelegraphing() const { return State == EQueenState::StompWindup; }
	bool IsLaserTelegraphing() const { return State == EQueenState::LaserWindup; }
	bool IsLaserSweeping() const { return State == EQueenState::LaserSweep; }
	bool IsLaserVisible() const { return bLaserVisible; }
	float GetLaserProgress() const;
	float GetLaserYawRadians() const { return LaserCurrentYawRad; }
	FVector GetCoreWorldLocation() const;
	FVector GetLaserStartWorld() const { return LaserStartWorld; }
	FVector GetLaserEndWorld() const { return LaserEndWorld; }
	float GetCritFlashTime() const { return CritFlash; }
	int32 GetLaunchedMissileCount() const { return LaunchedMissileCount; }
	FString GetStateLabel() const;
	int32 GetAssembledPartCount() const { return PartMeshes.Num(); }
	AArenaMarkerRing* GetStompMarker() const { return StompMarker; }
	float GetMissileRackOpen() const { return HatchOpen; }
	bool HasOpenedMissileRack() const { return HatchOpen > 0.6f; }
	USphereComponent* GetWeakPointComponent() const { return WeakPoint; }

private:
	struct FLeg
	{
		FName PivotName;
		int32 Role = 0;
		float LiftSign = 1.f;
		float GaitOffset = 0.f;
	};

	USceneComponent* CreatePartPivot(FName PivotName, const FVector& PivotUE);
	void AttachVisualPart(FName PartName, USceneComponent* Parent, const FVector& PivotUE, bool bUsePivot);
	void AssembleVisuals();

	APawn* FindPlayer() const;
	FVector GetPlayerLocation() const;
	float GetPlayerDistance2D() const;
	void EnterChase(float InAttackTimer);
	void BeginAction(EQueenAction Action);
	EQueenAction ChooseAction(float DistanceToPlayer) const;
	void TriggerStagger();
	void CleanupAction();
	void EnterDead();
	void TickChase(APawn* Player, float DeltaSeconds, float Distance);
	void TickStomp(float DeltaSeconds);
	void TickMissileLaunch(APawn* Player, float DeltaSeconds, float Distance);
	void TickLaser(APawn* Player, float DeltaSeconds, float Distance);
	void LaunchMissilePair(APawn* Player, float Distance);
	void ApplyStompImpact(APawn* Player);
	void ApplyLaserDamage(APawn* Player, float DeltaSeconds, float Distance);
	void UpdateBodyAnimation(float DeltaSeconds);
	void UpdateLaserVisual(float YawRad, bool bTelegraph, float Alpha);
	void HideLaser();
	void UpdateLights();

	float GetWindupScale() const;
	float GetAttackCooldown() const;
	int32 GetMissileCount() const;
	float GetLaserSweepDuration() const;
	float GetLaserRange() const { return 6500.f; }
	float GetChaseMoveSpeed() const;

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	UPROPERTY()
	TObjectPtr<USceneComponent> BodyPivot;

	UPROPERTY()
	TObjectPtr<USphereComponent> BodyBlocker;

	UPROPERTY()
	TObjectPtr<USphereComponent> WeakPoint;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<USceneComponent>> PartPivots;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> PartMeshes;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> LaserCoreMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> LaserGlowMesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LaserCoreMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LaserGlowMID;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> CoreLight;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> SiloLight;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> LaserLight;

	UPROPERTY()
	TObjectPtr<AArenaMarkerRing> StompMarker;

	TArray<FLeg> Legs;
	bool bVisualsAssembled = false;
	bool bInitialized = false;

	EQueenState State = EQueenState::Dormant;
	EQueenAction LastAction = EQueenAction::None;
	int32 Phase = 1;
	float HP = 9000.f;
	float MaxHP = 9000.f;
	float FloorZ = 0.f;
	float StateTime = 0.f;
	float GlobalTime = 0.f;
	float AttackTimer = 0.f;
	float RecoverDuration = 0.5f;
	float WalkPhase = 0.f;
	float MoveAlpha = 0.f;
	float StompLift = 0.f;
	float SlamPulse = 0.f;
	float HatchOpen = 0.f;
	float StaggerWobble = 0.f;
	float CritFlash = 0.f;
	float HitFlash = 0.f;
	float DeathAlpha = 0.f;
	float PhaseFlash = 0.f;
	bool bWalking = false;
	bool bDefeatBroadcast = false;
	bool bDeathBurstDone = false;

	FVector StompCenter = FVector::ZeroVector;
	float StompDamage = 44.f;

	int32 SalvoCount = 8;
	int32 MissilesSpawned = 0;
	int32 LaunchedMissileCount = 0;
	float NextMissileTime = 0.f;

	float LaserBaseYawRad = 0.f;
	float LaserCurrentYawRad = 0.f;
	float LaserDamageBank = 0.f;
	float LaserHitCooldown = 0.f;
	bool bLaserVisible = false;
	FVector LaserStartWorld = FVector::ZeroVector;
	FVector LaserEndWorld = FVector::ZeroVector;

	FRotator HeadCurrentRotation = FRotator::ZeroRotator;
	FVector HeadPivotLocation = FVector(200.f, 0.f, 275.f);
	FVector AbdomenPivotLocation = FVector(-135.f, 0.f, 370.f);
	FVector HatchLPivotLocation = FVector(-253.f, -103.5f, 473.5f);
	FVector HatchRPivotLocation = FVector(-253.f, 103.5f, 473.5f);
};
