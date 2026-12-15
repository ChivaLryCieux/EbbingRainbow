#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "Sanctum/SanctumPlan.h"
#include "SanctumGameMode.generated.h"

class ASanctumDrone;
class ASanctumProjectile;
class UInputMappingContext;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class USanctumLoadingScreen;
class UStaticMeshComponent;

UCLASS()
class EBBINGRAINBOW_API ASanctumGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	struct FMonolithAnim
	{
		FVector BaseLoc = FVector::ZeroVector;
		float BaseYaw = 0.f;
		float BobAmp = 48.f;
		float BobSpeed = 0.72f;
		float YawSpeed = 4.0f;
		float TiltAmp = 1.6f;
		float Phase = 0.f;
	};

	ASanctumGameMode();
	virtual void StartPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	bool IsCombatActive() const;
	bool IsAutomatedSmoke() const;
	void ApplyPlayerDamage(int32 Amount);
	void NotifyHitFeedback();
	bool TryHitTrialCore(const FVector& SegmentStart, const FVector& SegmentEnd, int32 Damage);
	ASanctumProjectile* AcquireProjectile(const FVector& Location, const FRotator& Rotation);
	void ReleaseProjectile(ASanctumProjectile* Projectile);
	UMaterialInstanceDynamic* GetSharedProjectileMaterial(const FLinearColor& Color, float EmissiveStrength);
	int32 GetPowerBonus() const { return Run.Power; }
	int32 GetHasteBonus() const { return Run.Haste; }
	int32 GetPressure() const { return Run.Pressure; }
	bool IsTrialActive() const { return Active != INDEX_NONE; }
	bool IsFinalTrialActive() const { return Active != INDEX_NONE && Active == Floor.Exit; }
	bool HasEngagedDrone() const;
	const TArray<TObjectPtr<ASanctumDrone>>& GetDrones() const { return Drones; }
	const TArray<TObjectPtr<UStaticMeshComponent>>& GetMonoliths() const { return Monoliths; }

private:
	friend class ASanctumHUD;
	ER::Sanctum::FFloor Floor;
	ER::Sanctum::FRun Run;
	UPROPERTY() TObjectPtr<AActor> Stage;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Door;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Cores;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Warning;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Relics;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> TrialKeys;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> TrialKeyLights;
	TArray<FVector> TrialKeyBaseLocs;
	UPROPERTY() TArray<TObjectPtr<ASanctumDrone>> Drones;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Monoliths;
	struct FCoreCombatState
	{
		float AttackCooldown = 1.5f;
		float TelegraphTimer = 0.f;
		bool bTelegraphing = false;
		int32 PatternToggle = 0;
		float HitFlashTimer = 0.f;
	};
	struct FCorePendingShot
	{
		float Delay = 0.f;
		int32 CoreIndex = INDEX_NONE;
		FVector Dir = FVector::ForwardVector;
		float Speed = 1350.f;
		float Radius = 22.f;
		float Damage = 9.f;
	};
	TArray<FCoreCombatState> CoreStates;
	TArray<FCorePendingShot> CorePendingShots;
	TArray<FMonolithAnim> MonolithAnims;
	UPROPERTY() TArray<TObjectPtr<UInputMappingContext>> Inputs;
	UPROPERTY() TObjectPtr<USanctumLoadingScreen> DeployScreen;
	static constexpr int32 MaxPooledProjectiles = 192;
	UPROPERTY(Transient) TArray<TObjectPtr<ASanctumProjectile>> AllProjectiles;
	TArray<TObjectPtr<ASanctumProjectile>> FreeProjectiles;
	UPROPERTY(Transient) TMap<uint32, TObjectPtr<UMaterialInstanceDynamic>> SharedProjectileMaterials;

	int32 Current = INDEX_NONE, Active = INDEX_NONE, Focus = INDEX_NONE, HoveredReward = INDEX_NONE;
	float Clock = 0, RingTime = 0, Hurt = 0, Feedback = 0, NoticeTime = 0, AmbientClock = 0, HitMarkerTime = 0;
	FVector Impact = FVector::ZeroVector;
	FString Notice;
	bool bMap = false;
	bool bEntered = false;
	TArray<int32> Integrity;
	void Build();
	void DeactivateAllProjectiles();
	void DestroyAllProjectiles();
	void SetDoor();
	void Encounter(int32 Id);
	void UpdateTrial(APlayerController* PC, float Dt);
	void FireCoreBarrage(int32 CoreIdx, const FVector& AimDir);
	void SpawnCoreOrb(const FVector& Origin, const FVector& Dir, float Speed, float Radius, float Damage);
	void CompleteTrial(APlayerController* PC);
	void Message(const FString& Text);
	void PauseMovement(bool bPaused);
	void SetRewardInput(APlayerController* PC, bool bActive);
	static int32 HitTestRewardCard(float MouseX, float MouseY, float ViewW, float ViewH);
	void MountTransitScreen();
	void ReturnToHall();
	bool NearRelic(const APawn* Pawn) const;
	bool TakeRelic(const APawn* Pawn);
	bool NearTrialKey(const APawn* Pawn) const;
	bool TryTakeTrialKey(const APawn* Pawn);
#if !UE_BUILD_SHIPPING
	void Smoke();
	void InputSmoke(int32 Step,int32 Frames);
#endif
};

UCLASS()
class EBBINGRAINBOW_API ASanctumHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
private:
	UPROPERTY() TObjectPtr<UFont> Typeface;
};
