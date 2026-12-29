#pragma once

#include "CoreMinimal.h"
#include "Campaign/Combat/ERCombatInterfaces.h"
#include "GameFramework/Actor.h"
#include "OrbitalSpiderBoss.generated.h"

class AOrbitalOrbitPivot;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class USceneComponent;
class USphereComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EOrbitalSpiderState : uint8
{
	Dormant,
	Waking,
	Active,
	TelegraphOptic,
	TelegraphDorsal,
	Dead
};

/**
 * First Reliquary Boss: a colossal 6-legged brutalist mechanical spider that
 * clings motionless to the Reliquary's -X face like an architectural ornament
 * until awakened by pressing [F] at the entrance cube. Once awake, it crawls
 * across all six outer faces of the cube with 2-bone analytical leg IK and
 * fires telegraphed orb barrages until defeated, unlocking the sanctum entrance.
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalSpiderBoss : public AActor, public IERCombatEnemy, public IERBossHUDProvider
{
	GENERATED_BODY()

public:
	static constexpr int32 LegCount = 6;
	static constexpr float DefaultMaxHP = 2400.f;
	static constexpr float BodyHeightCm = 1050.f;
	static constexpr float FemurLenCm = 2700.f;
	static constexpr float TibiaLenCm = 3600.f;

	struct FMaterials
	{
		UMaterialInterface* Ivory = nullptr;
		UMaterialInterface* Basalt = nullptr;
		UMaterialInterface* Gold = nullptr;
		UMaterialInterface* Cyan = nullptr;
		UMaterialInterface* Violet = nullptr;
		UMaterialInterface* Amber = nullptr;
	};

	AOrbitalSpiderBoss();

	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	void InitializeBoss(AOrbitalOrbitPivot& HostPivot, const FMaterials& InMaterials);
	bool WakeUp();

	// Rest-frame projectile hit query so orbital translation never misses moving targets.
	bool TryHitInRestFrame(
		const FTransform& PrevPivotT,
		const FTransform& CurrPivotT,
		const FVector& Start,
		const FVector& End,
		float Radius,
		float Damage,
		AActor* ShooterActor,
		AActor* ProjectileActor,
		float MaxFraction);

	//~ IERCombatEnemy
	virtual bool IsEnemyDead() const override { return State == EOrbitalSpiderState::Dead; }
	virtual bool IsEnemyEngaged() const override { return State != EOrbitalSpiderState::Dormant && State != EOrbitalSpiderState::Dead; }
	virtual bool IsEnemyHealthBarVisible() const override { return IsEnemyEngaged(); }
	virtual float GetEnemyHealthBarAlpha() const override { return IsEnemyEngaged() ? 1.f : 0.f; }
	virtual float GetEnemyHP() const override { return HP; }
	virtual float GetEnemyMaxHP() const override { return MaxHP; }
	virtual float GetEnemyBodyRadius() const override { return 1450.f; }

	//~ IERBossHUDProvider
	virtual FString GetBossDisplayName() const override { return TEXT("RELIQUARY WARDEN // 圣匣守卫"); }
	virtual bool IsBossBarVisible() const override { return IsEnemyEngaged(); }
	virtual float GetBossHP() const override { return HP; }
	virtual float GetBossMaxHP() const override { return MaxHP; }
	virtual int32 GetBossPhase() const override { return Phase; }
	virtual void GetBossPhaseThresholds(TArray<float>& OutFractions) const override
	{
		OutFractions = { 0.55f };
	}

	EOrbitalSpiderState GetSpiderState() const { return State; }
	bool IsDormant() const { return State == EOrbitalSpiderState::Dormant; }
	bool IsAwake() const { return State != EOrbitalSpiderState::Dormant; }
	bool IsDefeated() const { return State == EOrbitalSpiderState::Dead; }
	float GetHP() const { return HP; }
	float GetMaxHP() const { return MaxHP; }
	int32 GetPhase() const { return Phase; }
	int32 GetLegCount() const { return Legs.Num(); }
	int32 GetFiredVolleyCount() const { return FiredVolleys; }
	FVector GetFaceNormal() const { return FaceNormal; }
	FVector GetOpticWorldLocation() const;
	FVector GetReactorWorldLocation() const;
	FVector GetBodyWorldLocation() const;
	FVector GetLocalBodyLocation() const { return LocalPos; }
	FVector GetLegFootLocal(int32 Index) const { return Legs.IsValidIndex(Index) ? Legs[Index].FootLocal : FVector::ZeroVector; }

	DECLARE_DELEGATE(FOnSpiderDefeated);
	FOnSpiderDefeated OnDefeated;

private:
	struct FLegRig
	{
		FVector HipLocal = FVector::ZeroVector;
		FVector RestFootBody = FVector::ZeroVector;
		FVector FootLocal = FVector::ZeroVector;
		FVector StepStart = FVector::ZeroVector;
		FVector StepTarget = FVector::ZeroVector;
		float StepAlpha = 1.f;
		int32 TripodGroup = 0;

		TObjectPtr<USceneComponent> FemurPivot;
		TObjectPtr<USceneComponent> KneePivot;
		TObjectPtr<USceneComponent> FootPad;
	};

	void AssembleMesh(const FMaterials& InMaterials);
	UStaticMeshComponent* AddPart(USceneComponent* Parent, UStaticMesh* Mesh, UMaterialInterface* Mat,
		const FVector& Loc, const FVector& SizeCm, const FRotator& Rot = FRotator::ZeroRotator, bool bShadow = true);
	void UpdateMovement(float DeltaSeconds, const FVector& PlayerLocal);
	void UpdateLegs(float DeltaSeconds, bool bSnapImmediate);
	void UpdateAttacks(float DeltaSeconds, const FVector& PlayerWorld, bool bHasLOS);
	void FireVolley(bool bDorsal, const FVector& PlayerWorld);
	void UpdateEmissives(float DeltaSeconds);
	void ApplyDamageInternal(float Amount, bool bCrit, const FVector& HitWorldLoc);
	FVector ComputeDesiredFootLocal(int32 LegIdx, const FVector& BodyP, const FQuat& BodyQ, const FVector& Normal) const;
	static FVector DominantFaceNormal(const FVector& LocalPoint);
	static FVector ClampToFaceSurface(const FVector& Pos, const FVector& Normal, float Clearance);
	void SetFaceOrientation(const FVector& TargetForwardInPivot, const FVector& Normal, float DeltaSeconds, bool bImmediate);

	UPROPERTY() TObjectPtr<USceneComponent> BodyRoot;
	UPROPERTY() TObjectPtr<USphereComponent> BodyHitSphere;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> OpticMesh;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> ReactorMesh;
	UPROPERTY() TObjectPtr<UPointLightComponent> OpticLight;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CoreGlowMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> TrimGlowMID;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> LegPivotRefs;

	TWeakObjectPtr<AOrbitalOrbitPivot> Pivot;
	TArray<FLegRig> Legs;

	EOrbitalSpiderState State = EOrbitalSpiderState::Dormant;
	float HP = DefaultMaxHP;
	float MaxHP = DefaultMaxHP;
	int32 Phase = 1;
	float StateTimer = 0.f;
	float AttackCooldown = 2.0f;
	float HitFlashTimer = 0.f;
	float CollapseAlpha = 0.f;
	int32 ActiveTripod = 0;
	int32 VolleyToggle = 0;
	int32 FiredVolleys = 0;

	FVector LocalPos = FVector(-41050., 0., 13200.);
	FVector FaceNormal = FVector(-1., 0., 0.);
	FQuat BodyLocalQuat = FQuat::Identity;

	// 发光脏检查缓存，静态阶段零 MID/Light 重复脏写
	FLinearColor CachedCoreCol = FLinearColor(-1.f, -1.f, -1.f, -1.f);
	float CachedCoreStrength = -1.f;
	float CachedLightIntensity = -1.f;
};
