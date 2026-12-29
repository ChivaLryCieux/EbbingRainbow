#pragma once

#include "CoreMinimal.h"
#include "Campaign/Host/ERLayerGameModeBase.h"
#include "Sanctum/Architecture/SanctumPlan.h"
#include "SanctumGameMode.generated.h"

class ASanctumDrone;
class ASanctumEncounter;

/**
 * Standalone Reliquary test scene (legacy map name Lvl_Sanctum).
 * It hosts the same ASanctumEncounter as the orbital Reliquary; winning the
 * final trial has no layer consequence and leaves the scene playable.
 */
UCLASS()
class EBBINGRAINBOW_API ASanctumGameMode : public AERLayerGameModeBase
{
	GENERATED_BODY()

public:
	ASanctumGameMode();
	virtual void StartPlay() override;

	virtual bool IsCombatActive() const override;
	virtual bool ShouldDrawHUD() const override { return bEntered && Stage != nullptr; }
	virtual EERLayerMusicTheme GetMusicTheme() const override { return EERLayerMusicTheme::Sanctum; }
	virtual float GetMusicThreatIntensity() const override;
	virtual float GetMusicObjectiveIntensity() const override;

	virtual ASanctumEncounter* GetSanctum() const override { return Stage.Get(); }

	virtual void DestroyAllEnemies() override { DestroyAllDrones(); }
	virtual bool HasEngagedEnemy() const override { return HasEngagedDrone(); }
	virtual void GatherCombatEnemies(TArray<AActor*>& OutEnemies) const override;
	virtual bool TryHitEncounterProjectileTarget(AActor* CombatFrame, const FVector& Start, const FVector& End, float Damage) override;
	virtual AActor* ResolveActorCombatFrame(const AActor* HitActor) const override;

	void DestroyAllDrones();
	bool HasEngagedDrone() const;
	const TArray<TObjectPtr<ASanctumDrone>>& GetDrones() const { return Drones; }

protected:
	friend class UERSmokeDriverSubsystem;
	UPROPERTY() TObjectPtr<ASanctumEncounter> Stage;
	UPROPERTY() TArray<TObjectPtr<ASanctumDrone>> Drones;

	void BuildFloor(int32 Seed);
	virtual void TickAmbient(float DeltaSeconds) override;
	virtual void TickLayer(APlayerController* PC, float Dt) override;
	virtual bool HandleLayerInteract(APlayerController* PC) override;
	virtual void OnRewardModalOpened() override;
	virtual void OnRelicChosen(int32 OptionIndex) override;
	virtual void OnLayerRetryRequested(bool bNewSeed) override;
	virtual FName GetLayerRewardTag() const override { return TEXT("Sanctum"); }
	virtual FString GetPostRewardNotice() const override;

private:
	ER::Sanctum::FRun EntryRun;
};
