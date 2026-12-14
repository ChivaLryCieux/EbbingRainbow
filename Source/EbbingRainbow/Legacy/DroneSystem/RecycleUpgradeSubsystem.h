// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Legacy/DroneSystem/RecycleUpgradeTypes.h"
#include "GameFramework/SaveGame.h"
#include "HAL/IConsoleManager.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "RecycleUpgradeSubsystem.generated.h"

class URecycleStashSubsystem;
class UStockMarketSubsystem;

/** 局外成长等级存档（独立于银河战役检查点；稳定键为 ERecycleUpgradeId）。 */
UCLASS()
class EBBINGRAINBOW_API URecycleUpgradeSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TMap<ERecycleUpgradeId, int32> Levels;

	UPROPERTY()
	int32 AuditPRCount = 0;

	UPROPERTY()
	int64 SavedAtUnixTime = 0;
};

/**
 * 回收搜打撤局外成长子系统：
 *  - 维护 4 条升级树（10 项升级/服务）的等级与存盘；
 *  - 统一协调公司公账 (URecycleStashSubsystem::Coins) 与私房钱 (UStockMarketSubsystem::PrivateFunds) 双轨扣费；
 *  - 作为全部局内/大厅数值加成的唯一真相源；
 *  - PIE / 自动化测试 / 烟测保持内存沙盘不写本地存档，独立 -game 写入 ER_RecycleUpgrades.sav。
 */
UCLASS()
class EBBINGRAINBOW_API URecycleUpgradeSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	static URecycleUpgradeSubsystem* Get(const UObject* WorldContextObject);

	int32 GetLevel(ERecycleUpgradeId Id) const;
	int32 GetMaxLevel(ERecycleUpgradeId Id) const;
	bool IsMaxLevel(ERecycleUpgradeId Id) const;
	int32 GetNextCost(ERecycleUpgradeId Id) const;
	int32 GetAuditPRCount() const { return AuditPRCount; }

	bool CanPurchaseUpgrade(ERecycleUpgradeId Id, FString* OutReason = nullptr) const;
	bool TryPurchaseUpgrade(ERecycleUpgradeId Id, FString* OutReason = nullptr);

	/** 显式传入双轨子系统，供无世界上下文纯逻辑测试及内部统一路径复用。 */
	bool CanPurchaseUpgradeWithProviders(
		ERecycleUpgradeId Id,
		const URecycleStashSubsystem* Stash,
		const UStockMarketSubsystem* Market,
		FString* OutReason = nullptr) const;

	bool TryPurchaseUpgradeWithProviders(
		ERecycleUpgradeId Id,
		URecycleStashSubsystem* Stash,
		UStockMarketSubsystem* Market,
		FString* OutReason = nullptr);

	bool SetLevelForDebug(ERecycleUpgradeId Id, int32 NewLevel);
	void ResetAllUpgrades();

	UFUNCTION(BlueprintCallable, Category = "Recycle|Upgrade")
	bool SaveUpgrades();

	bool IsVolatile() const { return bVolatile; }

	// ---- 1. 单兵暗夜装备派生数值 ----
	int32 GetFlashlightLevel() const { return GetLevel(ERecycleUpgradeId::TacticalFlashlight); }
	float GetCrouchMoveSpeed() const;
	float GetArmorDamageReduction() const;
	float GetStealthDetectionMultiplier() const;
	bool IsSonicDecoyUnlocked() const { return GetLevel(ERecycleUpgradeId::SonicDecoy) > 0; }
	int32 GetSonicDecoyMaxCharges() const;
	float GetSonicDecoyDurationSec() const;
	float GetSonicDecoyAttractRadius() const;

	// ---- 2. 无人机编队与绞盘派生数值 ----
	int32 GetDroneFleetCap() const;
	float GetWinchWindScale() const;
	float GetWinchDampingScale() const;
	float GetWinchImpactThresholdScale() const;
	float GetWinchFragileDamageScale() const;
	float GetDroneNoiseDetectMultiplier() const;

	// ---- 3. 脉冲测向与侦察派生数值 ----
	float GetScanCooldownDuration() const;
	float GetScanAlertRadius() const;
	float GetScanRadius() const;

	// ---- 4. 经营与金融特权派生数值 ----
	float GetHallMachineEfficiencyMultiplier() const;
	int32 GetStockPositionStakeCap() const;
	float GetStockLeverage() const;
	static constexpr float GetAuditPRReductionAmount() { return 35.0f; }

	FSimpleMulticastDelegate OnUpgradesChanged;

private:
	void LoadUpgrades();
	void ResolveProviders(URecycleStashSubsystem*& OutStash, UStockMarketSubsystem*& OutMarket) const;
	static FString GetSlotName() { return TEXT("ER_RecycleUpgrades"); }

#if !UE_BUILD_SHIPPING
	void RegisterConsoleCommands();
	void UnregisterConsoleCommands();
	TArray<IConsoleObject*> ConsoleCommands;
#endif

	TMap<ERecycleUpgradeId, int32> Levels;
	int32 AuditPRCount = 0;
	bool bVolatile = true;
};
