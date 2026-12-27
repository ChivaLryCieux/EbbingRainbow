#pragma once

#include "CoreMinimal.h"
#include "Campaign/ERLayerGameModeBase.h"
#include "OrbitalGameMode.generated.h"

class AOrbitalStageActor;
class AOrbitalOasisHall;
class AOrbitalTargetCore;
class AOrbitalSkiff;
class AERNPCActor;
class ASanctumDrone;
class UERHallHUD;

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
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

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
	virtual bool TryHitCustomEnemyProjectileTarget(AActor* HitActor, float Damage, AActor* ShooterActor) override;

	virtual void DestroyAllEnemies() override { DestroyAllDrones(); }
	virtual bool HasEngagedEnemy() const override;
	virtual void GatherCombatEnemies(TArray<AActor*>& OutEnemies) const override;
	virtual bool HasCustomGravityEnvironment() const override;
	virtual bool SampleCustomGravityAt(const FVector& WorldPoint, FVector& OutGravityDir, float& OutGravityScale, AActor*& OutAttachHost) const override;
	virtual AActor* FindOrbitHostForLocation(const FVector& WorldPoint) const override;
	virtual AActor* ResolveImpactVFXFrame(const FHitResult& Hit, FVector& InOutVelocity) const override;
	virtual bool TryHitEncounterProjectileTarget(AActor* CombatFrame, const FVector& Start, const FVector& End, float Damage) override;
	virtual AActor* ResolveActorCombatFrame(const AActor* HitActor) const override;

	void DestroyAllDrones();
	bool HasEngagedDrone() const;
	const TArray<TObjectPtr<ASanctumDrone>>& GetDrones() const { return Drones; }
	ASanctumDrone* SpawnOasisStickDrone(const FVector& WorldPos, const FVector& RoomCenterWorld, float RoomHalf, int32 Seed, int32 Pressure);

	void NotifyTargetHit();
	void NotifyTargetShattered(AOrbitalTargetCore* Target);

	AOrbitalStageActor* GetStageActor() const { return StageActor.Get(); }
	AOrbitalSkiff* GetSkiff() const { return Skiff.Get(); }
	AERNPCActor* GetGuideNPC() const { return GuideNPC.Get(); }
	float GetHitMarkerTimer() const { return GetHitMarkerTime(); }
	bool IsCampaign() const { return bCampaign; }
	int32 GetOrbitalDroneKills() const { return DroneKills; }

	/** Cosmos 标题前端 (复用的 Hall WBP_HallHUD) 是否正在显示 / 是否处于 Esc 暂停态。 */
	bool IsFrontEndOpen() const { return bFrontEndOpen; }
	bool IsFrontEndPaused() const { return bFrontEndPaused; }
	UERHallHUD* GetFrontEndScreen() const { return FrontEndScreen; }
	/** Esc 请求：标题界面按 Esc 恢复，游玩中按 Esc 打开复用的 Hall 标题/暂停界面。 */
	void HandleEscapeRequest(class AOrbitalPlayerController* PC);

protected:
	friend class UERSmokeDriverSubsystem;
	/** 由 Cosmos 前端接管入口，基类的加载屏 tick 不再推进进入状态。 */
	virtual void TickEntryScreen(APlayerController* PC, float DeltaSeconds) override {}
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
	void SpawnGuideRobotNPC(AOrbitalOasisHall* Hall);
	bool ShouldSkipGuideNPCSpawn() const;
	void ShowFrontEnd(APlayerController* PC, bool bFromPause);
	void EnterOrbitalFromFrontEnd();

	UPROPERTY()
	TObjectPtr<AOrbitalStageActor> StageActor;

	UPROPERTY()
	TObjectPtr<AOrbitalSkiff> Skiff;

	UPROPERTY()
	TObjectPtr<AERNPCActor> GuideNPC;

	UPROPERTY()
	TArray<TObjectPtr<ASanctumDrone>> Drones;
	TSet<TWeakObjectPtr<ASanctumDrone>> OasisStickDrones;

	UPROPERTY(Transient)
	TObjectPtr<UERHallHUD> FrontEndScreen;

	UPROPERTY() TObjectPtr<ASanctumEncounter> Interior;
	bool bInReliquary = false;
	bool bCampaign = false;
	float ReturnDelay = 0.f;
	int32 DroneKills = 0;
	bool bFrontEndOpen = false;
	bool bFrontEndPaused = false;
};
