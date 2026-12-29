#pragma once

#include "CoreMinimal.h"
#include "Audio/ERSacredMusicSubsystem.h"
#include "GameFramework/GameModeBase.h"
#include "InputCoreTypes.h"
#include "ERLayerGameModeBase.generated.h"

class ASanctumEncounter;
class ASanctumRelicDrop;
class USanctumLoadingScreen;

UENUM(BlueprintType)
enum class EERLayerMusicTheme : uint8
{
	Sanctum,
	Nature,
	Orbital
};

/**
 * 三层主线平级 GameMode 基类（圣殿 / 山谷 / 轨道共用）：
 * 只负责关卡生命周期、加载屏、态势查询与事件响应；
 * 输入路由已下沉到 AERLayerPlayerController，掉落与三选一奖励已拆到 UERRewardSubsystem，
 * 零 Sanctum/ 或 Orbital/ 具体实现反向依赖。
 */
UCLASS(Abstract)
class EBBINGRAINBOW_API AERLayerGameModeBase : public AGameModeBase, public IERSacredMusicProvider
{
	GENERATED_BODY()

public:
	static const FKey InteractKey;

	AERLayerGameModeBase();

	virtual void StartPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	virtual ASanctumEncounter* GetSanctum() const { return nullptr; }
	virtual AActor* GetCombatFrame() const { return nullptr; }
	virtual bool IsCombatActive() const;
	virtual bool IsAutomatedSmoke() const;
	bool ShouldSkipLoadingScreen() const;
	virtual bool ShouldToggleMapWithTab() const { return true; }
	virtual bool ShouldDrawHUD() const { return bEntered; }

	virtual EERLayerMusicTheme GetMusicTheme() const { return EERLayerMusicTheme::Sanctum; }
	virtual float GetMusicThreatIntensity() const;
	virtual float GetMusicObjectiveIntensity() const { return 0.f; }

	//~ Begin IERSacredMusicProvider
	virtual EERSacredMusicScene GetSacredMusicScene() const override
	{
		switch (GetMusicTheme())
		{
		case EERLayerMusicTheme::Nature:  return EERSacredMusicScene::Nature;
		case EERLayerMusicTheme::Orbital: return EERSacredMusicScene::Orbital;
		default:                          return EERSacredMusicScene::Sanctum;
		}
	}
	virtual float GetSacredMusicThreatIntensity() const override { return GetMusicThreatIntensity(); }
	virtual float GetSacredMusicObjectiveIntensity() const override { return GetMusicObjectiveIntensity(); }
	virtual bool IsSacredMusicInSubSanctum() const override { return GetSanctum() != nullptr; }
	//~ End IERSacredMusicProvider

	// Enemy abstraction hooks (implemented by concrete layer GameModes)
	virtual void DestroyAllEnemies() {}
	virtual bool HasEngagedEnemy() const { return false; }
	virtual void GatherCombatEnemies(TArray<AActor*>& OutEnemies) const {}

	// Custom gravity / orbital host hooks (used by ERRelicDrop without Orbital/ includes)
	virtual bool HasCustomGravityEnvironment() const { return false; }
	virtual bool SampleCustomGravityAt(const FVector& WorldPoint, FVector& OutGravityDir, float& OutGravityScale, AActor*& OutAttachHost) const { return false; }
	virtual AActor* FindOrbitHostForLocation(const FVector& WorldPoint) const { return nullptr; }
	/** Select the struck body's frame and express the incoming velocity relative to it. */
	virtual AActor* ResolveImpactVFXFrame(const FHitResult& Hit, FVector& InOutVelocity) const { return nullptr; }

	// Projectile encounter hooks (used by ERProjectile without Sanctum/ includes)
	virtual bool TryHitEncounterProjectileTarget(AActor* CombatFrame, const FVector& Start, const FVector& End, float Damage) { return false; }
	virtual AActor* ResolveActorCombatFrame(const AActor* HitActor) const { return nullptr; }

	void NotifyHitFeedback();
	void NotifyPlayerHurt();
	void ShowNotice(const FString& Text, float Duration = 3.8f);
	void PauseMovement(bool bPaused, FName Token = TEXT("LayerPause"), bool bStopMovement = true);
	void SetRewardInput(APlayerController* PC, bool bActive);
	void SetWeaponStationInput(APlayerController* PC, bool bActive);
	void SetInventoryInput(APlayerController* PC, bool bActive);
	void SetDialogueInput(APlayerController* PC, bool bActive);
	void MountTransitScreen();
	void ReturnToHall();
	void RetryCurrentLayer(bool bNewSeed);
	void SetMapOpen(bool bInMapOpen) { bMapOpen = bInMapOpen; }
	void RequestRetryFromInput(bool bNewSeed) { OnLayerRetryRequested(bNewSeed); }
	bool DispatchLayerInteract(APlayerController* PC) { return HandleLayerInteract(PC); }

	// Reward / drop convenience delegates into UERRewardSubsystem
	ASanctumRelicDrop* SpawnRelicDrop(const FVector& Location);
	void DestroyAllRelicDrops();
	void DestroyRelicDropsFor(AActor* Frame);
	bool IsLocalDrop(const ASanctumRelicDrop* Drop) const;
	ASanctumRelicDrop* FindNearestRelicDrop(const APawn* Pawn) const;
	bool NearRelicDrop(const APawn* Pawn) const;
	bool TryOpenRelicDrop(APlayerController* PC);
	void OpenRewardModal(APlayerController* PC);

	// Weapon station convenience delegates into UERWeaponSubsystem
	bool NearWeaponStation(const APawn* Pawn) const;
	bool TryOpenWeaponStation(APlayerController* PC);
	bool IsWeaponStationOpen() const;
	int32 GetHoveredWeaponSlot() const;

	// Inventory convenience delegates into UERInventorySubsystem
	bool IsInventoryOpen() const;
	int32 GetHoveredInventorySlot() const;

	// NPC dialogue convenience delegates into UERDialogueSubsystem
	bool NearNPC(const APawn* Pawn) const;
	bool TryStartDialogue(APlayerController* PC);
	bool IsDialogueOpen() const;

	const TArray<TObjectPtr<ASanctumRelicDrop>>& GetRelicDrops() const;
	bool IsEntered() const { return bEntered; }
	bool IsRewardOpen() const;
	bool IsLayerWon() const { return bLayerWon; }
	bool IsMapOpen() const { return bMapOpen; }
	bool IsPlayerDead() const;
	int32 GetLayerSeed() const { return LayerSeed; }
	int32 GetHoveredReward() const;
	const TArray<int32>& GetActiveRewardOptions() const;
	float GetHitMarkerTime() const { return HitMarkerTime; }
	float GetHitFeedbackTime() const { return FeedbackTime; }
	float GetHurtTime() const { return HurtTime; }
	const FString& GetNoticeText() const { return NoticeText; }
	float GetNoticeTime() const { return NoticeTime; }
	float GetNoticeAlpha() const;

	virtual void OnProjectileActivated(AActor* Projectile) {}
	virtual bool TryHitCustomProjectileTarget(
		const FVector& Start,
		const FVector& End,
		float Radius,
		float Damage,
		AActor* ShooterActor,
		AActor* ProjectileActor,
		float MaxFraction) { return false; }
	virtual bool TryHitCustomEnemyProjectileTarget(AActor* HitActor, float Damage, AActor* ShooterActor) { return false; }

	virtual FName GetLayerRewardTag() const { return NAME_None; }

	static int32 HitTestRewardCard(float MouseX, float MouseY, float ViewW, float ViewH);

protected:
	friend class UERRewardSubsystem;

	void ConfigurePlayerCamera(APlayerController* PC);
	void BeginLayerEntry(APlayerController* PC, bool bWaitForGrass = false);
	bool ApplyRewardSelection(APlayerController* PC, int32 OptionIndex);

	void OnRewardModalOpenedInternal() { OnRewardModalOpened(); }
	void OnRelicChosenInternal(int32 OptionIndex) { OnRelicChosen(OptionIndex); }
	FString GetPostRewardNoticeInternal() const { return GetPostRewardNotice(); }

	virtual void TickAmbient(float DeltaSeconds) {}
	virtual void TickEntryScreen(APlayerController* PC, float DeltaSeconds);
	virtual void TickVictoryTransition(float DeltaSeconds) {}
	virtual void TickLayer(APlayerController* PC, float DeltaSeconds) {}
	virtual bool HandleLayerInteract(APlayerController* PC) { return false; }
	virtual void OnRewardModalOpened() {}
	virtual void OnRelicChosen(int32 OptionIndex) {}
	virtual void OnLayerRetryRequested(bool bNewSeed);
	virtual FString GetPostRewardNotice() const { return TEXT("强化已生效"); }
	virtual FString GetLayerVictoryTitle() const { return TEXT("终门已开"); }
	virtual FString GetLayerVictoryHint() const { return TEXT("正在前往下一层"); }

	UPROPERTY()
	TObjectPtr<USanctumLoadingScreen> DeployScreen;

	int32 LayerSeed = 1;
	bool bEntered = true;
	bool bLayerWon = false;
	bool bMapOpen = false;

	float HurtTime = 0.f;
	float FeedbackTime = 0.f;
	float HitMarkerTime = 0.f;
	float NoticeTime = 0.f;
	float NoticeDuration = 3.8f;
	FString NoticeText;

private:
	void HandleRunPlayerDamaged(int32 DamageDelta);
	void HandleRunPlayerDied();

	FDelegateHandle PlayerDamagedHandle;
	FDelegateHandle PlayerDiedHandle;
};
