#pragma once

#include "CoreMinimal.h"
#include "Campaign/Combat/ERCombatInterfaces.h"
#include "GameFramework/Actor.h"
#include "Math/RandomStream.h"
#include "OrbitalOasisGameplay.generated.h"

class AOrbitalCharacter;
class AOrbitalGameMode;
class AOrbitalHabitat;
class AOrbitalOasisHall;
class AOrbitalOrbitPivot;
class AOrbitalStageActor;
class ASanctumDrone;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class USceneComponent;
class USphereComponent;
class UStaticMeshComponent;
struct FOrbitalZiplineHit;

UENUM(BlueprintType)
enum class EOasisPillarState : uint8
{
	Inactive,
	Activating,
	Active,
	BossDeactivated
};

UENUM(BlueprintType)
enum class EOasisBossState : uint8
{
	Dormant,
	Awakening,
	Active,
	Defeated
};

UENUM(BlueprintType)
enum class EOasisTrialPhase : uint8
{
	Pillars,
	Boss,
	Complete
};

struct FOasisPillarSite
{
	int32 Strip = 0;
	double XMeters = 0.0;
	double YMeters = 0.0;
};

struct FOasisMaterials
{
	UMaterialInterface* Ivory = nullptr;
	UMaterialInterface* Basalt = nullptr;
	UMaterialInterface* Gold = nullptr;
	UMaterialInterface* GlowBase = nullptr;
};

namespace OrbitalOasisLayout
{
	inline constexpr int32 NumStrips = 3;
	inline constexpr int32 PillarsPerStrip = 4;
	inline constexpr int32 PillarCount = NumStrips * PillarsPerStrip; // 12
	inline constexpr int32 BossDeactivatedPerStrip = 2;               // 6 total
	inline constexpr int32 DoorPetalCount = 6;
	inline constexpr double DoorLocalX = -99700.0;
	inline constexpr double DoorClearRadius = 8100.0;
	inline constexpr double DoorOuterRadius = 9600.0;
	inline constexpr double DoorThickness = 460.0;
	// Greenway naming (standing at Hall facing the -X cylinder gate):
	//   Strip 0      : Main Greenway (主绿道), forward = -X
	//   Strip 1 (-Y) : Right Greenway (右绿道)
	//   Strip 2 (+Y) : Left Greenway (左绿道)
	inline constexpr double OrreryLocalX = -60000.0;
	inline constexpr double OrreryLocalZ = -28000.0;
	inline constexpr double OrreryRingRadiusM = 91.0;
	inline constexpr double HallDefaultLocalX = 60000.0;
	inline constexpr double HallDefaultLocalY = 0.0;
	inline constexpr double HallDefaultLocalZ = -44350.0;
	inline constexpr double HallDefaultLocalYaw = 180.0;
	inline constexpr double LandingPadLocalX = 0.0;
	inline constexpr double LandingPadLocalY = 0.0;
	inline constexpr double LandingPadDeckLocalZ = -44440.0;
	inline constexpr double LandingPadCoreHalfM = 14.0;
	inline constexpr double SkiffDefaultLocalZ = LandingPadDeckLocalZ + 142.0 * 1.2 + 4.0; // -44265.6 cm
	inline constexpr double SkiffDefaultLocalYaw = 180.0; // Nose facing -X toward Boss & Oasis Gate
	inline constexpr double PadSpawnLocalX = 1250.0; // 12.5 m behind Skiff on flat rear apron
	inline constexpr double BossLiftCm = 4500.0;
	inline constexpr float PillarHoldDuration = 15.0f;
	inline constexpr float PillarMaxIntegrity = 400.0f;
	inline constexpr float PillarInteractRadius = 720.0f;
	inline constexpr float BossDefaultMaxHP = 1800.0f;
	inline constexpr int32 RepairPartsRequired = 10;
	inline constexpr float PartDropChance = 0.20f;
	inline constexpr const TCHAR* MechanicalPartItemId = TEXT("MechanicalPart");
	inline constexpr int32 DefaultPillarLayoutSeed = 0x0A515B01;

	const TArray<FOasisPillarSite>& GetPillarSites();
	bool IsClearOfOasisBuildings(
		int32 Strip,
		double XMeters,
		double YMeters,
		double ExtraMarginMeters = 0.0,
		const AOrbitalOasisHall* HallOverride = nullptr);
	TArray<FOasisPillarSite> GeneratePillarSites(
		int32 Seed,
		const AOrbitalOasisHall* HallOverride = nullptr);
	FOasisMaterials LoadMaterials(UObject* Outer);
	FTransform ComputePillarFrame(int32 Strip, double XMeters, double YMeters, const FVector& HullScale);
	bool ProjectLocalPosToStripMeters(const FVector& LocalPosCm, int32& OutStrip, double& OutXMeters, double& OutYMeters);
	void ComputeOrreryPose(const FVector& HullScale, FTransform& OutEyeTransform, FVector& OutInwardDir);
	FQuat GetOrreryCoreSpin();
	void GetOrreryTetraCorners(TArray<FVector>& OutCorners);

	UStaticMeshComponent* SpawnOasisMeshPart(
		AActor* Owner,
		USceneComponent* Parent,
		UStaticMesh* Mesh,
		UMaterialInterface* Material,
		const FVector& LocalPos,
		const FVector& Scale3D,
		const FQuat& LocalRot,
		bool bSolidCollision,
		bool bCastShadow,
		bool bEditorPreview,
		bool bBlockBattleLOS = false);

	void BuildDoorPetals(
		AActor* Owner,
		USceneComponent* Parent,
		const FOasisMaterials& Mats,
		bool bEditorPreview,
		TArray<USceneComponent*>& OutPetalPivots,
		TArray<UStaticMeshComponent*>& OutGlowMeshes,
		UMaterialInstanceDynamic* GlowMID);

	void BuildPillarVisuals(
		AActor* Owner,
		USceneComponent* Parent,
		int32 PillarIndex,
		const FOasisMaterials& Mats,
		bool bEditorPreview,
		UStaticMeshComponent*& OutTetraMesh,
		UStaticMeshComponent*& OutChargeRing,
		TArray<UStaticMeshComponent*>& OutGlowMeshes,
		UMaterialInstanceDynamic* GlowMID,
		TArray<USceneComponent*>* OutAllComponents = nullptr);

	void BuildOrreryVisuals(
		AActor* Owner,
		USceneComponent* Parent,
		const FOasisMaterials& Mats,
		bool bEditorPreview,
		UStaticMeshComponent*& OutCoreMesh,
		TArray<UStaticMeshComponent*>& OutTetraMeshes,
		TArray<UStaticMeshComponent*>& OutGlowMeshes,
		UMaterialInstanceDynamic* GlowMID);

	void BuildOrreryRingPreview(
		AActor* Owner,
		USceneComponent* Parent,
		const FOasisMaterials& Mats,
		UMaterialInstanceDynamic* GlowMID,
		TArray<TObjectPtr<USceneComponent>>& OutComponents);

	/** Editor-only transient preview matching BuildOasisRuins (Ruined Landing Pad + Main Greenway monuments). */
	void BuildOasisRuinsPreview(
		AActor* Owner,
		USceneComponent* Parent,
		const FOasisMaterials& Mats,
		UMaterialInstanceDynamic* GlowMID,
		TArray<TObjectPtr<USceneComponent>>& OutComponents);

	/** Returns true if a Strip-0 meadow point (in meters) lies under the solid core slab or ramps of the Ruined Landing Pad. */
	bool IsInsideLandingPadSolidMeters(double XMeters, double YMeters);
}

/**
 * Six-petal brutalist iris blast door sealing the -X axial mouth of Oasis until the Orrery Boss falls.
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalOasisDoor : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalOasisDoor();
	virtual void Tick(float DeltaSeconds) override;

	void InitializeDoor(AOrbitalOrbitPivot& HostPivot, const FVector& HullScale, const FOasisMaterials& Mats);
	void SetDoorOpen(bool bShouldOpen, bool bImmediate = false);

	bool IsDoorOpen() const { return bOpen; }
	bool IsFullyOpen() const { return bOpen && OpenAlpha >= 0.99f; }
	float GetOpenAlpha() const { return OpenAlpha; }

private:
	void ApplyDoorPose();
	void UpdateDoorEmissive();

	UPROPERTY()
	TObjectPtr<USceneComponent> DoorRoot;

	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> PetalPivots;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> GlowMeshes;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> GlowMID;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> LeafColliders;
	float OpenAlpha = 0.f;
	bool bOpen = false;
	bool bCollisionDisabled = false;
};

/**
 * Fractal brutalist energy pillar crowned with a gently spinning regular tetrahedron.
 * Cool white when dormant, warm gold when activated.
 * Placed directly in Lvl_Cosmos under AOrbitalHabitat so positions are baked & manually editable.
 */
UCLASS(Placeable)
class EBBINGRAINBOW_API AOrbitalEnergyPillar : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalEnergyPillar();
	virtual void BeginPlay() override;
	virtual void PostRegisterAllComponents() override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(
		float DamageAmount,
		const FDamageEvent& DamageEvent,
		AController* EventInstigator,
		AActor* DamageCauser) override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
	virtual void PostEditMove(bool bFinished) override;

	/** 将当前能量柱吸附回奥尼尔生态筒曲面上（自动计算所属绿道与径向法线），并刷新激光连接预览。 */
	UFUNCTION(CallInEditor, BlueprintCallable, Category="Oasis|Pillar")
	void SnapToOasisSurface();

	void EnsureEditorPreview();
#endif

	UFUNCTION(BlueprintCallable, Category="Oasis|Pillar")
	static FTransform GetDefaultPillarLocalTransform(int32 InPillarIndex, int32& OutStripIndex, int32& OutSlotIndex);

	void InitializePillar(
		AOrbitalOrbitPivot& HostPivot,
		int32 InPillarIndex,
		int32 InStripIndex,
		int32 InSlotIndex,
		const FTransform& LocalPose,
		const FOasisMaterials& Mats);

	void InitializePlacedPillar(
		AOrbitalOrbitPivot& HostPivot,
		int32 InPillarIndex,
		const FOasisMaterials& Mats);

	bool CanInteract(const AOrbitalCharacter& Hero) const;
	bool BeginActivation();
	void ForceCompleteActivation();
	void ForceActiveImmediate();
	void DeactivateForBoss(float InitialLaserDelay);
	void ClearBossStateToActive();
	void ApplyEnemyProjectileDamage(float Damage);

	EOasisPillarState GetPillarState() const { return State; }
	int32 GetPillarIndex() const { return PillarIndex; }
	int32 GetStripIndex() const { return StripIndex; }
	int32 GetSlotIndex() const { return SlotIndex; }
	float GetHoldElapsed() const { return HoldElapsed; }
	float GetHoldProgress() const { return FMath::Clamp(HoldElapsed / OrbitalOasisLayout::PillarHoldDuration, 0.f, 1.f); }
	float GetIntegrity() const { return Integrity; }
	float GetMaxIntegrity() const { return OrbitalOasisLayout::PillarMaxIntegrity; }
	float GetIntegrityRatio() const { return FMath::Clamp(Integrity / OrbitalOasisLayout::PillarMaxIntegrity, 0.f, 1.f); }
	FVector GetApexWorldLocation() const;
	UStaticMeshComponent* GetEmitterTetra() const { return TetraMesh.Get(); }
	bool IsTelegraphingLaser() const { return bLaserTelegraph; }
	bool IsFiringLaser() const { return bLaserFiring; }
	int32 GetFiredLaserCount() const { return FiredLaserCount; }

	DECLARE_DELEGATE_OneParam(FOnPillarActivated, AOrbitalEnergyPillar*);
	DECLARE_DELEGATE_OneParam(FOnPillarDefenseFailed, AOrbitalEnergyPillar*);
	FOnPillarActivated OnActivated;
	FOnPillarDefenseFailed OnDefenseFailed;

private:
	void ClearVisuals();
	void RebuildEditorPreview();
	void NotifyHabitatPreviewChanged() const;
#if WITH_EDITOR
	void AlignToCylinderTangent(bool bUpdateStrip);
#endif
	void UpdateVisuals(float DeltaSeconds, bool bForce);
	void TickBossLaser(float DeltaSeconds);
	void SetLaserBeamVisual(const FVector& WorldStart, const FVector& WorldEnd, float WidthCm, float Emissive, const FLinearColor& Color);
	void HideLaserBeam();

	UPROPERTY()
	TObjectPtr<USceneComponent> PillarRoot;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> HitColumn;

	UPROPERTY(Transient, DuplicateTransient)
	TArray<TObjectPtr<USceneComponent>> VisualComponents;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UStaticMeshComponent> TetraMesh;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UStaticMeshComponent> ChargeRing;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UStaticMeshComponent> LaserBeam;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> BeaconLight;

	UPROPERTY(Transient, DuplicateTransient)
	TArray<TObjectPtr<UStaticMeshComponent>> GlowMeshes;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UMaterialInstanceDynamic> GlowMID;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UMaterialInstanceDynamic> BeamMID;

	TWeakObjectPtr<AOrbitalOrbitPivot> Pivot;
	FRandomStream LaserRng;
	bool bRuntimeInitialized = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Oasis|Pillar", meta=(AllowPrivateAccess="true", ClampMin="0", ClampMax="11"))
	int32 PillarIndex = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Oasis|Pillar", meta=(AllowPrivateAccess="true", ClampMin="0", ClampMax="2"))
	int32 StripIndex = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Oasis|Pillar", meta=(AllowPrivateAccess="true", ClampMin="0", ClampMax="3"))
	int32 SlotIndex = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Oasis|Pillar", meta=(AllowPrivateAccess="true", DisplayName="移动时自动垂直于圆面"))
	bool bAutoAlignToCylinder = true;
	EOasisPillarState State = EOasisPillarState::Inactive;
	float HoldElapsed = 0.f;
	float Integrity = OrbitalOasisLayout::PillarMaxIntegrity;
	float SpinAngle = 0.f;
	float BobPhase = 0.f;
	float HitFlashTimer = 0.f;

	float LaserCooldown = 6.0f;
	float LaserPhaseTimer = 0.f;
	bool bLaserTelegraph = false;
	bool bLaserFiring = false;
	bool bLaserAppliedHit = false;
	FVector LaserAimLocal = FVector::ZeroVector;
	int32 FiredLaserCount = 0;

	EOasisPillarState CachedVisualState = EOasisPillarState::Active;
	float CachedGlowAlpha = -1.f;
};

/**
 * The Oasis Orrery landmark turned Boss: four large tetrahedra orbiting a fractal core.
 * Lifts slightly inward (zero lateral shift), intensifies glow, accelerates spin, and fires
 * telegraphed laser beams from the core. Locked at 50% HP while any Boss-deactivated pillar remains.
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalOasisBoss : public AActor, public IERCombatEnemy, public IERBossHUDProvider
{
	GENERATED_BODY()

public:
	AOrbitalOasisBoss();
	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(
		float DamageAmount,
		const FDamageEvent& DamageEvent,
		AController* EventInstigator,
		AActor* DamageCauser) override;

	void InitializeBoss(
		AOrbitalOrbitPivot& HostPivot,
		const FVector& HullScale,
		const FOasisMaterials& Mats);

	void ActivateBoss();
	void ForceResetToDormant();
	void ForceDefeat();
	void SetShieldPillarCount(int32 RemainingCount);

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
	virtual bool IsEnemyDead() const override { return State == EOasisBossState::Defeated; }
	virtual bool IsEnemyEngaged() const override { return State == EOasisBossState::Awakening || State == EOasisBossState::Active; }
	virtual bool IsEnemyHealthBarVisible() const override { return IsEnemyEngaged(); }
	virtual float GetEnemyHealthBarAlpha() const override { return IsEnemyEngaged() ? 1.f : 0.f; }
	virtual float GetEnemyHP() const override { return HP; }
	virtual float GetEnemyMaxHP() const override { return MaxHP; }
	virtual float GetEnemyBodyRadius() const override { return 2200.f; }

	//~ IERBossHUDProvider
	virtual FString GetBossDisplayName() const override { return TEXT("ORRERY CORE // 天球核心"); }
	virtual bool IsBossBarVisible() const override { return IsEnemyEngaged(); }
	virtual float GetBossHP() const override { return HP; }
	virtual float GetBossMaxHP() const override { return MaxHP; }
	virtual int32 GetBossPhase() const override { return ShieldedPillarCount > 0 ? 1 : 2; }
	virtual void GetBossPhaseThresholds(TArray<float>& OutFractions) const override { OutFractions = { 0.5f }; }

	EOasisBossState GetBossState() const { return State; }
	bool IsShieldLocked() const { return ShieldedPillarCount > 0; }
	int32 GetShieldedPillarCount() const { return ShieldedPillarCount; }
	float GetLiftAmountCm() const { return CurrentLiftCm; }
	float GetSpinSpeedDegPerSec() const { return CurrentSpinSpeed; }
	bool IsTelegraphingLaser() const { return bLaserTelegraph; }
	bool IsFiringLaser() const { return bLaserFiring; }
	int32 GetFiredLaserCount() const { return FiredLaserCount; }
	FVector GetCoreWorldLocation() const;
	FVector GetBaseLocalLocation() const { return BaseEyeTransform.GetLocation(); }
	FVector GetCurrentLocalLocation() const;
	int32 GetTetraCount() const { return TetraMeshes.Num(); }

	DECLARE_DELEGATE(FOnOasisBossDefeated);
	FOnOasisBossDefeated OnDefeated;

private:
	void ApplyDamageInternal(float Amount, bool bCrit, const FVector& HitWorldLoc);
	void UpdateLaser(float DeltaSeconds);
	void SetLaserBeamVisual(const FVector& WorldStart, const FVector& WorldEnd, float WidthCm, float Emissive, const FLinearColor& Color);
	void HideLaserBeam();
	void UpdateEmissives(float DeltaSeconds);

	UPROPERTY()
	TObjectPtr<USceneComponent> AssemblyRoot;

	UPROPERTY()
	TObjectPtr<USceneComponent> SpinRoot;

	UPROPERTY()
	TObjectPtr<USphereComponent> CoreHitSphere;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> CoreMesh;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> TetraMeshes;

	UPROPERTY()
	TArray<TObjectPtr<USphereComponent>> TetraHitSpheres;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> GlowMeshes;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> LaserBeam;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> CoreLight;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> GlowMID;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> BeamMID;

	TWeakObjectPtr<AOrbitalOrbitPivot> Pivot;
	FRandomStream LaserRng;
	FTransform BaseEyeTransform = FTransform::Identity;
	FVector LiftDirLocal = FVector::UpVector;

	EOasisBossState State = EOasisBossState::Dormant;
	float HP = OrbitalOasisLayout::BossDefaultMaxHP;
	float MaxHP = OrbitalOasisLayout::BossDefaultMaxHP;
	int32 ShieldedPillarCount = 0;

	float StateTimer = 0.f;
	float CurrentLiftCm = 0.f;
	float CurrentSpinSpeed = 4.f;
	float SpinAngleDeg = 0.f;
	float HitFlashTimer = 0.f;
	float ShieldFlashTimer = 0.f;

	float LaserCooldown = 3.2f;
	float LaserPhaseTimer = 0.f;
	bool bLaserTelegraph = false;
	bool bLaserFiring = false;
	bool bLaserAppliedHit = false;
	FVector LaserAimLocal = FVector::ZeroVector;
	int32 FiredLaserCount = 0;

	EOasisBossState CachedEmissiveState = EOasisBossState::Defeated;
	FLinearColor CachedEmissiveColA = FLinearColor::Transparent;
	float CachedEmissiveStrength = -1.f;
	float CachedLightCd = -1.f;
};

/**
 * Coordinates Oasis cylinder gameplay: closed exit door, 12 energy pillars,
 * random stick-drone spawning + 20% MechanicalPart drops, pillar defense waves,
 * Orrery Boss phase (including 6 deactivated pillars and 50% HP lock), and victory unlocking.
 */
struct FOrbitalOasisTrial
{
	void Initialize(AOrbitalStageActor& Stage, AOrbitalOrbitPivot& Host, AOrbitalHabitat* Habitat, int32 Seed);
	void Reset();
	void Tick(float DeltaSeconds, AOrbitalGameMode& GM, AOrbitalCharacter* Hero);

	AOrbitalEnergyPillar* FindInteractablePillar(const AOrbitalCharacter& Hero) const;
	bool TryInteractPillar(AOrbitalCharacter& Hero, AOrbitalGameMode& GM);
	bool FindAimedZipline(const AOrbitalCharacter& Hero, FOrbitalZiplineHit& OutHit) const;
	bool TryBoardZipline(AOrbitalCharacter& Hero) const;
	bool TryRepairSkiff(AOrbitalCharacter& Hero, class AOrbitalSkiff& Skiff) const;
	void TriggerBossPhase(AOrbitalGameMode* GM = nullptr);
	void ForceSummonBoss(AOrbitalGameMode* GM = nullptr);
	void ForceCompleteTrial(AOrbitalGameMode* GM = nullptr);
	void NotifyPillarActivated(AOrbitalEnergyPillar* Pillar);
	void NotifyPillarDefenseFailed(AOrbitalEnergyPillar* Pillar);
	void NotifyBossDefeated();
	void HandleOasisDroneKilled(const FVector& WorldLocation, AOrbitalGameMode& GM);

	bool ShouldSpawnRandomDrones() const { return Phase == EOasisTrialPhase::Pillars; }
	bool RollMechanicalPartDrop();

	EOasisTrialPhase GetPhase() const { return Phase; }
	int32 GetActivatedPillarCount() const;
	int32 GetBossDeactivatedPillarCount() const;
	int32 GetTotalPillarCount() const { return Pillars.Num(); }
	bool IsDoorOpen() const;
	bool IsComplete() const { return Phase == EOasisTrialPhase::Complete; }
	bool HasStoppedSpawning() const { return Phase == EOasisTrialPhase::Complete; }
	bool IsUsingPlacedPillars() const { return bUsingPlacedPillars; }

	AOrbitalOasisDoor* GetDoor() const { return Door.Get(); }
	AOrbitalOasisBoss* GetBoss() const { return Boss.Get(); }
	AOrbitalEnergyPillar* GetActiveDefensePillar() const { return ActiveDefensePillar.Get(); }
	const TArray<TWeakObjectPtr<AOrbitalEnergyPillar>>& GetPillars() const { return Pillars; }
	const TArray<FOasisPillarSite>& GetActivePillarSites() const { return ActivePillarSites; }

private:
	void ClearTreesAroundPillars(AOrbitalHabitat& Habitat) const;
	void SpawnDefenseWave(AOrbitalEnergyPillar& Pillar, int32 Count, int32 Salt);
	void SpawnAmbientStickDrone(AOrbitalCharacter& Hero, int32 Salt);
	void ReleaseDefenseDroneTargets(AOrbitalEnergyPillar* Pillar);

	TWeakObjectPtr<AOrbitalStageActor> StageActor;
	TWeakObjectPtr<AOrbitalOrbitPivot> Pivot;
	TWeakObjectPtr<AOrbitalGameMode> CachedGM;
	TWeakObjectPtr<AOrbitalOasisDoor> Door;
	TWeakObjectPtr<AOrbitalOasisBoss> Boss;
	TArray<TWeakObjectPtr<AOrbitalEnergyPillar>> Pillars;
	TArray<FOasisPillarSite> ActivePillarSites;
	TArray<TWeakObjectPtr<class UOrbitalPillarLinks>> PillarLinks;
	TWeakObjectPtr<AOrbitalEnergyPillar> ActiveDefensePillar;

	EOasisTrialPhase Phase = EOasisTrialPhase::Pillars;
	FRandomStream GameplayRng;
	int32 BaseSeed = 1;
	int32 SpawnCounter = 0;

	bool bSpawnedSecondWave = false;
	bool bSpawnedInitialAmbient = false;
	bool bUsingPlacedPillars = false;
	float AmbientSpawnTimer = 4.0f;
};
