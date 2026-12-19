#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "InputCoreTypes.h"
#include "ERLayerGameModeBase.generated.h"

class ASanctumDrone;
class ASanctumEncounter;
class ASanctumRelicDrop;
class UInputMappingContext;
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
 * 统一管理 Enhanced Input 栈、藏品物理掉落与三选一流程、玩家受击/死亡结算、
 * 暂停控制、返回大厅以及向配乐子系统暴露的态势接口。
 */
UCLASS(Abstract)
class EBBINGRAINBOW_API AERLayerGameModeBase : public AGameModeBase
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

	void NotifyHitFeedback();
	void NotifyPlayerHurt();
	void ShowNotice(const FString& Text, float Duration = 3.8f);
	void PauseMovement(bool bPaused);
	void SetRewardInput(APlayerController* PC, bool bActive);
	void MountTransitScreen();
	void ReturnToHall();
	void RetryCurrentLayer(bool bNewSeed);

	ASanctumRelicDrop* SpawnRelicDrop(const FVector& Location);
	void DestroyAllRelicDrops();
	void DestroyRelicDropsFor(AActor* Frame);
	bool IsLocalDrop(const ASanctumRelicDrop* Drop) const;
	void DestroyAllDrones();
	ASanctumRelicDrop* FindNearestRelicDrop(const APawn* Pawn) const;
	bool NearRelicDrop(const APawn* Pawn) const;
	bool TryOpenRelicDrop(APlayerController* PC);
	void OpenRewardModal(APlayerController* PC);

	bool HasEngagedDrone() const;
	const TArray<TObjectPtr<ASanctumDrone>>& GetDrones() const { return Drones; }
	const TArray<TObjectPtr<ASanctumRelicDrop>>& GetRelicDrops() const { return RelicDrops; }

	bool IsEntered() const { return bEntered; }
	bool IsRewardOpen() const { return bRewardOpen; }
	bool IsLayerWon() const { return bLayerWon; }
	bool IsMapOpen() const { return bMapOpen; }
	bool IsPlayerDead() const;
	int32 GetHoveredReward() const { return HoveredReward; }
	const TArray<int32>& GetActiveRewardOptions() const { return ActiveRewardOptions; }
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

	static int32 HitTestRewardCard(float MouseX, float MouseY, float ViewW, float ViewH);

protected:
	void RegisterCombatInputs(APlayerController* PC);
	void UnregisterCombatInputs();
	void ConfigurePlayerCamera(APlayerController* PC);
	void BeginLayerEntry(APlayerController* PC, bool bWaitForGrass = false);
	bool ApplyRewardSelection(APlayerController* PC, int32 OptionIndex);

	virtual void TickAmbient(float DeltaSeconds) {}
	virtual void TickEntryScreen(APlayerController* PC, float DeltaSeconds);
	virtual void TickVictoryTransition(float DeltaSeconds) {}
	virtual void TickLayer(APlayerController* PC, float DeltaSeconds) {}
	virtual bool HandleLayerInteract(APlayerController* PC) { return false; }
	virtual void OnRewardModalOpened() {}
	virtual void OnRelicChosen(int32 OptionIndex) {}
	virtual void OnLayerRetryRequested(bool bNewSeed);
	virtual FName GetLayerRewardTag() const { return NAME_None; }
	virtual FString GetPostRewardNotice() const { return TEXT("强化已生效"); }
	virtual FString GetLayerVictoryTitle() const { return TEXT("终门已开"); }
	virtual FString GetLayerVictoryHint() const { return TEXT("正在前往下一层"); }

	UPROPERTY()
	TArray<TObjectPtr<ASanctumDrone>> Drones;

	UPROPERTY()
	TArray<TObjectPtr<ASanctumRelicDrop>> RelicDrops;

	UPROPERTY()
	TArray<TObjectPtr<UInputMappingContext>> RegisteredInputs;

	UPROPERTY()
	TObjectPtr<USanctumLoadingScreen> DeployScreen;

	TArray<int32> ActiveRewardOptions;
	int32 HoveredReward = INDEX_NONE;
	int32 LayerSeed = 1;

	bool bEntered = true;
	bool bRewardOpen = false;
	bool bLayerWon = false;
	bool bMapOpen = false;

	float HurtTime = 0.f;
	float FeedbackTime = 0.f;
	float HitMarkerTime = 0.f;
	float NoticeTime = 0.f;
	float NoticeDuration = 3.8f;
	FString NoticeText;
};
