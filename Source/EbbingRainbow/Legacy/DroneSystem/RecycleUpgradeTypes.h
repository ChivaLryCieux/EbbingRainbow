// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "RecycleUpgradeTypes.generated.h"

UENUM(BlueprintType)
enum class ERecycleUpgradeTree : uint8
{
	SoloNightGear  = 0 UMETA(DisplayName = "单兵暗夜装备"),
	DroneFleetWinch = 1 UMETA(DisplayName = "无人机编队与绞盘"),
	PulseScan      = 2 UMETA(DisplayName = "脉冲测向与侦察"),
	FinanceOps     = 3 UMETA(DisplayName = "经营与金融特权")
};

UENUM(BlueprintType)
enum class ERecycleCurrencyTrack : uint8
{
	CompanyCoins = 0 UMETA(DisplayName = "公司公账"),
	PrivateFunds = 1 UMETA(DisplayName = "董事长私房钱")
};

/**
 * 局外成长项目稳定序列化 ID。
 * 警告：不要重排或复用前 10 个数值；ER_RecycleUpgrades.sav 按底层 uint8 键值存盘。
 */
UENUM(BlueprintType)
enum class ERecycleUpgradeId : uint8
{
	TacticalFlashlight = 0 UMETA(DisplayName = "战术手电改装"),
	StealthSuit        = 1 UMETA(DisplayName = "寒夜潜行服"),
	SonicDecoy         = 2 UMETA(DisplayName = "便携声波诱饵"),
	DroneFleetCap      = 3 UMETA(DisplayName = "编队扩容"),
	GyroWinch          = 4 UMETA(DisplayName = "陀螺稳定绞盘"),
	SilentRotors       = 5 UMETA(DisplayName = "黑市消音旋翼"),
	NarrowBeamScan     = 6 UMETA(DisplayName = "静默窄波束测向"),
	HallEfficiency     = 7 UMETA(DisplayName = "大厅加工机增效"),
	HighLeverage       = 8 UMETA(DisplayName = "高倍信用仓位"),
	AuditPR            = 9 UMETA(DisplayName = "公关压审服务")
};

UENUM(BlueprintType)
enum class ERecycleFlashlightMode : uint8
{
	Off       = 0 UMETA(DisplayName = "关"),
	ColdWhite = 1 UMETA(DisplayName = "冷白"),
	LongBeam  = 2 UMETA(DisplayName = "聚光"),
	DarkRed   = 3 UMETA(DisplayName = "暗红")
};

/** 单项局外升级或一次性服务目录定义（唯一真相源，供子系统与 Day 3 终端界面共用）。 */
USTRUCT(BlueprintType)
struct FRecycleUpgradeDef
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Recycle|Upgrade")
	ERecycleUpgradeId Id = ERecycleUpgradeId::TacticalFlashlight;

	UPROPERTY(BlueprintReadOnly, Category = "Recycle|Upgrade")
	ERecycleUpgradeTree Tree = ERecycleUpgradeTree::SoloNightGear;

	UPROPERTY(BlueprintReadOnly, Category = "Recycle|Upgrade")
	ERecycleCurrencyTrack Currency = ERecycleCurrencyTrack::CompanyCoins;

	UPROPERTY(BlueprintReadOnly, Category = "Recycle|Upgrade")
	FString DisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "Recycle|Upgrade")
	FString Summary;

	UPROPERTY(BlueprintReadOnly, Category = "Recycle|Upgrade")
	int32 MaxLevel = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Recycle|Upgrade")
	bool bRepeatableService = false;

	UPROPERTY(BlueprintReadOnly, Category = "Recycle|Upgrade")
	TArray<int32> LevelCosts;

	UPROPERTY(BlueprintReadOnly, Category = "Recycle|Upgrade")
	TArray<FString> LevelDescriptions;

	int32 GetCostForNextLevel(int32 CurrentLevel) const
	{
		if (bRepeatableService)
		{
			return LevelCosts.Num() > 0 ? LevelCosts[0] : 0;
		}
		if (CurrentLevel < 0 || CurrentLevel >= MaxLevel || !LevelCosts.IsValidIndex(CurrentLevel))
		{
			return 0;
		}
		return LevelCosts[CurrentLevel];
	}

	FString GetLevelDescription(int32 Level) const
	{
		if (LevelDescriptions.IsValidIndex(Level))
		{
			return LevelDescriptions[Level];
		}
		return Summary;
	}
};

namespace ERecycleUpgradeCatalog
{
	constexpr int32 ExpectedUpgradeCount = 10;
	constexpr int32 ExpectedTreeCount = 4;

	const FRecycleUpgradeDef& GetInfo(ERecycleUpgradeId Id);
	bool IsValidId(ERecycleUpgradeId Id);
	TArray<ERecycleUpgradeId> GetAllIds();
	TArray<ERecycleUpgradeId> GetIdsInTree(ERecycleUpgradeTree Tree);
	FString GetTreeDisplayName(ERecycleUpgradeTree Tree);
	FString GetCurrencyDisplayName(ERecycleCurrencyTrack Currency);
	bool ValidateCatalog(FString& OutError);
}
