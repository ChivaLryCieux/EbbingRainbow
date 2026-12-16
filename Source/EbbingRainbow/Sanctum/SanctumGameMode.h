#pragma once

#include "CoreMinimal.h"
#include "Campaign/ERLayerGameModeBase.h"
#include "Sanctum/SanctumPlan.h"
#include "SanctumGameMode.generated.h"

class ASanctumProjectile;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class USanctumLoadingScreen;
class UStaticMeshComponent;

UCLASS()
class EBBINGRAINBOW_API ASanctumGameMode : public AERLayerGameModeBase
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

	virtual bool IsCombatActive() const override;
	virtual bool ShouldDrawHUD() const override { return bEntered && Stage != nullptr; }
	virtual EERLayerMusicTheme GetMusicTheme() const override { return EERLayerMusicTheme::Sanctum; }
	virtual float GetMusicThreatIntensity() const override;
	virtual float GetMusicObjectiveIntensity() const override;

	void ApplyPlayerDamage(int32 Amount);
	bool TryHitTrialCore(const FVector& SegmentStart, const FVector& SegmentEnd, int32 Damage);
	int32 GetPowerBonus() const { return Run.Power; }
	int32 GetHasteBonus() const { return Run.Haste; }
	int32 GetPressure() const { return Run.Pressure; }
	bool IsTrialActive() const { return Active != INDEX_NONE; }
	bool IsFinalTrialActive() const { return Active != INDEX_NONE && Active == Floor.Exit; }
	const TArray<TObjectPtr<UStaticMeshComponent>>& GetMonoliths() const { return Monoliths; }

protected:
	friend class ASanctumHUD;
	friend class UERSmokeDriverSubsystem;
	ER::Sanctum::FFloor Floor;
	ER::Sanctum::FRun Run;
	UPROPERTY() TObjectPtr<AActor> Stage;

	void BuildFloor(int32 Seed);
	virtual void TickAmbient(float DeltaSeconds) override;
	virtual void TickEntryScreen(APlayerController* PC, float DeltaSeconds) override;
	virtual void TickVictoryTransition(float DeltaSeconds) override;
	virtual void TickLayer(APlayerController* PC, float Dt) override;
	virtual bool HandleLayerInteract(APlayerController* PC) override;
	virtual void OnRewardModalOpened() override { Run.bReward = true; }
	virtual void OnRelicChosen(int32 OptionIndex) override;
	virtual void OnLayerRetryRequested(bool bNewSeed) override;
	virtual FName GetLayerRewardTag() const override { return TEXT("Sanctum"); }
	virtual FString GetPostRewardNotice() const override;
	virtual FString GetLayerVictoryTitle() const override { return TEXT("终门已开"); }
	virtual FString GetLayerVictoryHint() const override { return TEXT("正在前往第二层   /   山谷"); }

private:
	ER::Sanctum::FRun EntryRun;
	float TravelDelay = 1.6f;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Door;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Cores;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Warning;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Relics;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> TrialKeys;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> TrialKeyLights;
	TArray<FVector> TrialKeyBaseLocs;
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

	UPROPERTY() TObjectPtr<USanctumLoadingScreen> DeployScreen;

	int32 Current = INDEX_NONE, Active = INDEX_NONE, Focus = INDEX_NONE;
	float Clock = 0.f, RingTime = 0.f, AmbientClock = 0.f;
	FVector Impact = FVector::ZeroVector;
	TArray<int32> Integrity;

	void Build();
	void SyncRunFromSubsystem();
	void SetDoor();
	void Encounter(int32 Id);
	void UpdateTrial(APlayerController* PC, float Dt);
	void FireCoreBarrage(int32 CoreIdx, const FVector& AimDir);
	void SpawnCoreOrb(const FVector& Origin, const FVector& Dir, float Speed, float Radius, float Damage);
	void CompleteTrial(APlayerController* PC, const FVector& LastCoreLoc);
	bool NearRelic(const APawn* Pawn) const;
	bool TakeRelic(const APawn* Pawn);
	bool NearTrialKey(const APawn* Pawn) const;
	bool TryTakeTrialKey(const APawn* Pawn);
};
