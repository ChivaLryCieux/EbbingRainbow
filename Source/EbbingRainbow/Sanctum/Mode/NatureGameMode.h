#pragma once

#include "CoreMinimal.h"
#include "Campaign/Host/ERLayerGameModeBase.h"
#include "NatureGameMode.generated.h"

class ASanctumDrone;
class UStaticMeshComponent;

UCLASS()
class EBBINGRAINBOW_API ANatureGameMode : public AERLayerGameModeBase
{
	GENERATED_BODY()

public:
	ANatureGameMode();

	virtual void StartPlay() override;
	virtual bool IsCombatActive() const override;
	virtual bool ShouldDrawHUD() const override { return bEntered && PortalRoot != nullptr; }
	virtual EERLayerMusicTheme GetMusicTheme() const override { return EERLayerMusicTheme::Nature; }
	virtual float GetMusicThreatIntensity() const override;
	virtual float GetMusicObjectiveIntensity() const override;

	static constexpr int32 RequiredKills = 8;
	virtual void DestroyAllEnemies() override { DestroyAllDrones(); }
	virtual bool HasEngagedEnemy() const override { return HasEngagedDrone(); }
	virtual void GatherCombatEnemies(TArray<AActor*>& OutEnemies) const override;
	void DestroyAllDrones();
	bool HasEngagedDrone() const;
	const TArray<TObjectPtr<ASanctumDrone>>& GetDrones() const { return Drones; }

	int32 GetKills() const { return Kills; }
	bool IsPortalOpen() const { return Kills >= RequiredKills; }
	bool IsNearPortal(const APawn* Pawn) const;
	FVector GetPortalLocation() const { return Portal; }
	bool IsDusk() const { return bDusk; }
	int32 GetSeed() const { return LayerSeed; }

protected:
	friend class UERSmokeDriverSubsystem;
	UPROPERTY() TArray<TObjectPtr<ASanctumDrone>> Drones;
	virtual void TickLayer(APlayerController* PC, float Dt) override;
	virtual bool HandleLayerInteract(APlayerController* PC) override;
	virtual FName GetLayerRewardTag() const override { return TEXT("Nature"); }
	virtual FString GetPostRewardNotice() const override { return TEXT("强化已生效   /   继续清理无人机"); }

private:
	void BuildNatureStage(int32 Seed);
	bool TrySpawnDrone(APawn* Pawn);
	void BuildPortal();
	void UpdatePortal();

	FRandomStream EnemyRandom;
	FVector Spawn = FVector::ZeroVector;
	FVector Portal = FVector::ZeroVector;
	UPROPERTY() TObjectPtr<AActor> PortalRoot;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Segments;
	int32 Kills = 0;
	int32 Rewards = 0;
	float NextSpawn = 2.f;
	bool bDusk = false;
};
