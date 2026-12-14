// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Legacy/DroneSystem/RecycleTypes.h"
#include "Environment/LegionWeather.h"
#include "RecycleGameMode.generated.h"

class ARecycleDepositZone;
class ARecycleDrone;
class ARecyclePoiActor;
class ARecycleValley;
class ARecycleEnemyDrone;
class ARecycleJunkActor;

UENUM(BlueprintType)
enum class ERecycleMissionPhase : uint8
{
	Scavenging,
	ExtractionHold,
	Finished
};

UENUM(BlueprintType)
enum class ERecycleStealthState : uint8
{
	Hidden,
	FlashlightExposed,
	SearchlightExposed,
	Locked
};

/**
 * Lvl_Recycle 搜打撤主循环：
 *  - 阶段 1 (Scavenging): 稀疏分级物资 + 主动声波扫描(Q, 暴露位置) + 巡逻/拦截机械敌机 + 风暴倒计时
 *  - 阶段 2 (ExtractionHold): 在撤离信标处按 E 激活信标，触发警报并坚守 10s 敌机围攻
 *  - 阶段 3 (Finished): 按安全撤离 / 紧急失联撤离结算写回跨关卡库存并返回大厅
 */
UCLASS()
class EBBINGRAINBOW_API ARecycleGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ARecycleGameMode();

	virtual void StartPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	bool CommandPickup(ARecycleJunkActor* Junk);
	bool TriggerScanPulse();
	bool TryStartExtractionHold();
	void FinishMissionEarly();
	void RequestReturnToHall();

	/** 加载屏确认附近草皮稳定后调用: 启动任务计时并解锁玩家输入 */
	void BeginMission();
	bool IsMissionStarted() const { return bMissionStarted; }

	void NotifyEnemyHit(bool bKilled);
	void NotifyEnemyDroneDestroyed(ARecycleEnemyDrone* EnemyDrone, int32 EnemyIndex);
	void NotifyPlayerGunshot(const FVector& ShotLocation);

	ERecycleMissionPhase GetMissionPhase() const { return Phase; }
	float GetTimeRemaining() const;
	float GetMissionDuration() const { return MissionDuration; }
	float GetExtractionHoldRemaining() const { return ExtractionHoldRemaining; }
	float GetExtractionHoldDuration() const { return ExtractionHoldDuration; }
	bool IsMissionFinished() const { return bMissionFinished; }
	const FRecycleMissionResult& GetMissionResult() const { return MissionResult; }

	ARecycleDepositZone* GetDepositZone() const { return DepositZone.Get(); }
	const TArray<TObjectPtr<ARecyclePoiActor>>& GetPoiActors() const { return PoiActors; }
	bool IsPointInsidePoiExclusion(const FVector& WorldPos, float ExtraMarginCm = 0.0f) const;
	const TArray<TObjectPtr<ARecycleJunkActor>>& GetJunkItems() const { return JunkItems; }
	const TArray<TObjectPtr<ARecycleDrone>>& GetDrones() const { return Drones; }
	const TArray<TObjectPtr<ARecycleEnemyDrone>>& GetEnemyDrones() const { return EnemyDrones; }
	const TArray<TWeakObjectPtr<ARecycleJunkActor>>& GetScannedJunkItems() const { return ScannedJunkItems; }
	bool IsJunkAssigned(const ARecycleJunkActor* Junk) const;
	bool IsPlayerInDepositZone() const;
	bool IsNearDepositBeacon() const;

	bool IsScanActive() const { return ScanActiveRemaining > 0.0f; }
	float GetScanCooldownRemaining() const { return ScanCooldownRemaining; }
	float GetScanPulseElapsed() const;
	bool IsPortalDiscovered() const { return bPortalDiscovered; }
	bool IsPortalTempPinged() const { return PortalPingRemaining > 0.0f; }
	ERecycleStealthState GetPlayerStealthState() const { return PlayerStealthState; }
	float GetDreadIntensity() const { return CurrentDreadIntensity; }

	int32 GetTotalJunkCount() const;
	int32 GetSecuredJunkCount() const;
	int32 GetCarriedJunkCount() const;
	int32 GetLooseJunkCount() const;
	int32 GetSecuredValuePreview() const;
	int32 GetEnemiesDestroyed() const { return EnemiesDestroyed; }

	FString GetCommandFeedback() const;
	float GetLastCommandTime() const { return LastCommandTime; }
	bool WasLastCommandAccepted() const { return bLastCommandAccepted; }
	float GetLastHitConfirmTime() const { return LastHitConfirmTime; }
	bool WasLastHitKill() const { return bLastHitWasKill; }
	FVector GetDepositCenter() const;
	ELegionWeatherPreset GetWeatherPreset() const { return ActiveWeatherPreset; }
	const FLegionWeatherSpec& GetWeatherSpec() const;

	// ---------------- 搜打撤参数 ----------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recycle")
	float MissionDuration = 180.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recycle")
	float ExtractionHoldDuration = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recycle")
	int32 DroneCount = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recycle")
	int32 JunkCount = 38;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recycle")
	int32 EnemyDroneCount = 3;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recycle")
	float DepositRadius = 900.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recycle")
	float ScatterMinRadius = 2200.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recycle")
	float ScatterMaxRadius = 11500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recycle|Scan")
	float ScanCooldownDuration = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recycle|Scan")
	float ScanActiveDuration = 8.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recycle|Scan")
	float ScanRadius = 8500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recycle|Scan")
	float ScanAlertRadius = 7500.0f;

private:
	void InitializeMission();
	void ApplyRecycleTwilightMood();
	void DiscoverPortal();
	void UpdatePortalDiscoveryAndDread(float DeltaSeconds);
	void SpawnDrones(const FVector& PlayerPos);
	void SpawnPoiStructures(const FVector& StartPos, const FVector& PortalGround);
	void ScatterJunk(const FVector& Center);
	void SpawnEnemyDrones(const FVector& Center);
	ARecycleEnemyDrone* SpawnSingleEnemyAtPerimeter(const FVector& Center, float MinR, float MaxR,
		int32 InIndex, bool bInterceptor, bool bStartAlerted);
	ERecycleJunkType PickNaturalJunkType(FRandomStream& Rng, float Dist01) const;
	bool TraceGroundLocation(const FVector& XYPos, FVector& OutGround) const;
	void UpdateSecuredItems();
	void FinishMission(bool bExtractedCleanly, bool bPlayerDowned);
	void TravelBackToHall();
	void SetCommandFeedback(const FString& Text);
	bool AutoCommandNearestJunk();
	void HandleUpgradesChanged();

	FDelegateHandle UpgradesChangedHandle;

	FRandomStream MissionRng;
	ERecycleMissionPhase Phase = ERecycleMissionPhase::Scavenging;
	float TimeRemaining = 180.0f;
	float ExtractionHoldRemaining = 10.0f;
	float MissionElapsed = 0.0f;
	float SecureScanTimer = 0.0f;
	float ReinforcementTimer = 65.0f;
	float ScanCooldownRemaining = 0.0f;
	float ScanActiveRemaining = 0.0f;
	float PortalPingRemaining = 0.0f;
	float LastScanTime = -10.0f;
	int32 NextEnemySpawnIndex = 0;
	int32 EnemiesDestroyed = 0;
	bool bPortalDiscovered = false;
	ERecycleStealthState PlayerStealthState = ERecycleStealthState::Hidden;
	float CurrentDreadIntensity = 0.0f;
	bool bMissionInitialized = false;
	bool bMissionStartRequested = false;
	bool bMissionStarted = false;
	bool bMissionFinished = false;
	bool bSmokeScanTriggered = false;
	FRecycleMissionResult MissionResult;
	FTimerHandle TravelTimer;
	FTimerHandle InitTimer;
	int32 InitAttempts = 0;

	TObjectPtr<ARecycleDepositZone> DepositZone;
	UPROPERTY(Transient)
	TObjectPtr<ARecycleValley> Valley;
	TArray<TObjectPtr<ARecyclePoiActor>> PoiActors;
	TArray<TObjectPtr<ARecycleDrone>> Drones;
	TArray<TObjectPtr<ARecycleJunkActor>> JunkItems;
	TArray<TObjectPtr<ARecycleEnemyDrone>> EnemyDrones;
	TArray<TWeakObjectPtr<ARecycleJunkActor>> ScannedJunkItems;

	FString CommandFeedback;
	float CommandFeedbackUntilTime = 0.0f;
	float LastCommandTime = -10.0f;
	bool bLastCommandAccepted = false;
	float LastHitConfirmTime = -10.0f;
	bool bLastHitWasKill = false;
	bool bSmokeTest = false;
	float SmokeCommandTimer = 0.0f;
	ELegionWeatherPreset ActiveWeatherPreset = ELegionWeatherPreset::DuskGold;
};
