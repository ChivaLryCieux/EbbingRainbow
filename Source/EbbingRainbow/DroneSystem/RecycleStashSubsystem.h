// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GameFramework/SaveGame.h"
#include "DroneSystem/RecycleTypes.h"
#include "RecycleStashSubsystem.generated.h"

/** 回收仓库原生存档 (独立于银河战役检查点, 原型期单槽即可) */
UCLASS()
class EBBINGRAINBOW_API URecycleStashSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TArray<FRecycleJunkStock> Items;

	UPROPERTY()
	int32 CompletedMissions = 0;

	UPROPERTY()
	int64 SavedAtUnixTime = 0;

	UPROPERTY()
	float OxygenDays = 3.0f;

	UPROPERTY()
	float PowerDays = 3.0f;

	UPROPERTY()
	int32 Coins = 0;
};

/**
 * 跨关卡回收仓库:
 *  - Lvl_Recycle 结算时写入本次送达物资;
 *  - Lvl_Hall 读取它并把库存堆成实体场景道具;
 *  - PIE/命令行自动化保持内存沙盘, 不污染本地存档; 独立 -game 会写 ER_RecycleStash.sav。
 */
UCLASS()
class EBBINGRAINBOW_API URecycleStashSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	static URecycleStashSubsystem* Get(const UObject* WorldContextObject);

	/** 写入一次任务回收物; 自动保存并记录最近结算 */
	void AddRecoveredItems(const FRecycleMissionResult& Result);

	int32 GetCount(ERecycleJunkType Type) const;
	int32 GetTotalCount() const;
	int32 GetTotalValue() const;
	int32 GetCompletedMissions() const { return CompletedMissions; }
	TArray<FRecycleJunkStock> GetStocks() const;

	float GetResourceDays(ERecycleResourceKind Kind) const;
	int32 GetCoins() const { return Coins; }
	void AddResourceDays(ERecycleResourceKind Kind, float Days);
	bool ConsumeStashItem(ERecycleJunkType Type);
	float InsertItemForResource(ERecycleJunkType Type, ERecycleResourceKind Kind, bool bFromStash);
	void AddCoins(int32 Delta) { Coins = FMath::Max(0, Coins + Delta); }
	void ConsumeMissionUpkeep(float OxygenCost = 0.8f, float PowerCost = 0.8f);
	bool HasResourceShortage() const { return OxygenDays <= 0.1f || PowerDays <= 0.1f; }
	void DebugSeedForSmoke();

	const FRecycleMissionResult& GetLastMissionResult() const { return LastMissionResult; }

	UFUNCTION(BlueprintCallable, Category = "Recycle")
	bool SaveStash();

	bool IsVolatile() const { return bVolatile; }

private:
	void LoadStash();
	static FString GetSlotName() { return TEXT("ER_RecycleStash"); }

	TMap<ERecycleJunkType, FRecycleJunkStock> Stocks;
	FRecycleMissionResult LastMissionResult;
	int32 CompletedMissions = 0;
	float OxygenDays = 3.0f;
	float PowerDays = 3.0f;
	int32 Coins = 0;
	bool bVolatile = true;
};
