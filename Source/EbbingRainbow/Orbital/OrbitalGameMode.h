#pragma once

#include "CoreMinimal.h"
#include "Campaign/ERLayerGameModeBase.h"
#include "OrbitalGameMode.generated.h"

class AOrbitalStageActor;
class AOrbitalTargetCore;
class AOrbitalSkiff;
class ASanctumDrone;

/**
 * 第三层（轨道失重区 /Game/Battle/Maps/Lvl_Cosmos）GameMode：
 * 平级继承 AERLayerGameModeBase，完整接入血量、藏品、无人机、弹丸池与 F 键交互。
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalGameMode : public AERLayerGameModeBase
{
	GENERATED_BODY()

public:
	AOrbitalGameMode();

	virtual void StartPlay() override;

	virtual ASanctumEncounter* GetSanctum() const override { return bInReliquary ? Interior.Get() : nullptr; }
	virtual AActor* GetCombatFrame() const override;
	virtual bool IsCombatActive() const override;
	virtual bool ShouldToggleMapWithTab() const override { return true; }
	virtual bool ShouldDrawHUD() const override { return bEntered && StageActor != nullptr; }
	virtual EERLayerMusicTheme GetMusicTheme() const override { return EERLayerMusicTheme::Orbital; }
	virtual float GetMusicThreatIntensity() const override;
	virtual float GetMusicObjectiveIntensity() const override;
	virtual void OnProjectileActivated(AActor* Projectile) override;
	virtual bool TryHitCustomProjectileTarget(
		const FVector& Start,
		const FVector& End,
		float Radius,
		float Damage,
		AActor* ShooterActor,
		AActor* ProjectileActor,
		float MaxFraction) override;

	virtual void DestroyAllEnemies() override { DestroyAllDrones(); }
	virtual bool HasEngagedEnemy() const override { return HasEngagedDrone(); }
	virtual void GatherCombatEnemies(TArray<AActor*>& OutEnemies) const override;
	virtual bool HasCustomGravityEnvironment() const override;
	virtual bool SampleCustomGravityAt(const FVector& WorldPoint, FVector& OutGravityDir, float& OutGravityScale, AActor*& OutAttachHost) const override;
	virtual AActor* FindOrbitHostForLocation(const FVector& WorldPoint) const override;
	virtual bool TryHitEncounterProjectileTarget(AActor* CombatFrame, const FVector& Start, const FVector& End, float Damage) override;
	virtual AActor* ResolveActorCombatFrame(const AActor* HitActor) const override;

	void DestroyAllDrones();
	bool HasEngagedDrone() const;
	const TArray<TObjectPtr<ASanctumDrone>>& GetDrones() const { return Drones; }

	void NotifyTargetHit();
	void NotifyTargetShattered(AOrbitalTargetCore* Target);

	AOrbitalStageActor* GetStageActor() const { return StageActor.Get(); }
	AOrbitalSkiff* GetSkiff() const { return Skiff.Get(); }
	float GetHitMarkerTimer() const { return GetHitMarkerTime(); }
	bool IsCampaign() const { return bCampaign; }
	int32 GetOrbitalDroneKills() const { return DroneKills; }

protected:
	friend class UERSmokeDriverSubsystem;
	virtual void TickAmbient(float Dt) override;
	virtual void OnRewardModalOpened() override;
	virtual void OnRelicChosen(int32 OptionIndex) override;
	virtual void TickLayer(APlayerController* PC, float Dt) override;
	virtual bool HandleLayerInteract(APlayerController* PC) override;
	virtual void TickVictoryTransition(float DeltaSeconds) override;
	virtual FName GetLayerRewardTag() const override { return bInReliquary ? TEXT("Sanctum") : TEXT("Orbital"); }
	virtual FString GetPostRewardNotice() const override { return FString(); }
	virtual FString GetLayerVictoryTitle() const override { return TEXT("三层通关"); }
	virtual FString GetLayerVictoryHint() const override { return TEXT("正在返回大厅"); }

private:
	void SpawnOrbitalDrones(int32 Seed);

	UPROPERTY()
	TObjectPtr<AOrbitalStageActor> StageActor;

	UPROPERTY()
	TObjectPtr<AOrbitalSkiff> Skiff;

	UPROPERTY()
	TArray<TObjectPtr<ASanctumDrone>> Drones;

	UPROPERTY() TObjectPtr<ASanctumEncounter> Interior;
	bool bInReliquary = false;
	bool bCampaign = false;
	float ReturnDelay = 0.f;
	int32 DroneKills = 0;
};
