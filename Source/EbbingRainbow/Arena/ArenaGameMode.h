#pragma once

#include "CoreMinimal.h"
#include "Campaign/Host/ERLayerGameModeBase.h"
#include "ArenaGameMode.generated.h"

class AArenaChamber;
class AArenaTestDrone;
class AERWeaponStation;
class AQueenBoss;

/**
 * Dedicated Arena proving-ground host (Lvl_Arena).
 * Owns the runtime chamber, the Queen boss and the optional drone wave, and
 * exposes the existing weapon registry + weapon station for loadout testing.
 */
UCLASS()
class EBBINGRAINBOW_API AArenaGameMode : public AERLayerGameModeBase
{
	GENERATED_BODY()

public:
	AArenaGameMode();

	virtual void StartPlay() override;
	virtual bool IsCombatActive() const override;
	virtual bool IsAutomatedSmoke() const override;
	virtual bool ShouldToggleMapWithTab() const override { return false; }

	virtual void DestroyAllEnemies() override;
	virtual bool HasEngagedEnemy() const override;
	virtual void GatherCombatEnemies(TArray<AActor*>& OutEnemies) const override;
	virtual float GetMusicThreatIntensity() const override;

	void SpawnTestDrones();
	void OnQueenDefeated(AQueenBoss* Boss);
	void NotifyTestDroneDestroyed(AArenaTestDrone* Drone);
	bool IsNearDroneConsole(const APawn* Pawn) const;
	void RetryArena();

	AQueenBoss* GetQueenBoss() const { return Queen; }
	AArenaChamber* GetChamber() const { return Chamber; }
	AERWeaponStation* GetTestWeaponStation() const { return WeaponStation; }
	const TArray<TObjectPtr<AArenaTestDrone>>& GetTestDrones() const { return Drones; }
	int32 GetWaveIndex() const { return WaveIndex; }
	int32 GetDronesDefeated() const { return DronesDefeated; }
	double GetFightDurationSeconds() const;
	int32 GetActiveMissileCount() const;

protected:
	virtual void TickVictoryTransition(float DeltaSeconds) override;
	virtual bool HandleLayerInteract(APlayerController* PC) override;
	virtual void OnLayerRetryRequested(bool bNewSeed) override;

private:
	UPROPERTY()
	TObjectPtr<AArenaChamber> Chamber;

	UPROPERTY()
	TObjectPtr<AQueenBoss> Queen;

	UPROPERTY()
	TObjectPtr<AERWeaponStation> WeaponStation;

	UPROPERTY()
	TArray<TObjectPtr<AArenaTestDrone>> Drones;

	int32 WaveIndex = 0;
	int32 DronesDefeated = 0;
	bool bQueenDefeatRecorded = false;
	double FightStartSeconds = 0.0;
	double DefeatSeconds = 0.0;
};
