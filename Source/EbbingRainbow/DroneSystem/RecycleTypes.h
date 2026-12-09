// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "RecycleTypes.generated.h"

/** 回收废料类型 (原型先复用 Fishermans_Cabin/无人机资产, 后续再换科幻专属模型) */
UENUM(BlueprintType)
enum class ERecycleResourceKind : uint8
{
	Oxygen UMETA(DisplayName = "氧气"),
	Power  UMETA(DisplayName = "电量")
};

UENUM(BlueprintType)
enum class ERecycleJunkType : uint8
{
	ScrapTin        UMETA(DisplayName = "废旧金属罐"),
	CardboardBox    UMETA(DisplayName = "受潮纸箱"),
	Barrel          UMETA(DisplayName = "密封废料桶"),
	FishingGear     UMETA(DisplayName = "旧渔具组件"),
	MachinePart     UMETA(DisplayName = "损坏机械件"),
	ClockworkRelic  UMETA(DisplayName = "齿轮遗珍"),
	DroneCore       UMETA(DisplayName = "无人机核心")
};

USTRUCT(BlueprintType)
struct FRecycleJunkTypeInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Recycle")
	ERecycleJunkType Type = ERecycleJunkType::ScrapTin;

	UPROPERTY(BlueprintReadOnly, Category = "Recycle")
	FString DisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "Recycle")
	int32 BaseValue = 1;

	/** 运行时软加载网格路径 (/Game/...Asset.Asset) */
	FString MeshPath;

	/** 视觉缩放修正 (资产包比例不统一, 原型阶段手工粗调) */
	float MeshScale = 1.0f;

	/** 粗略拾取半径 (cm) */
	float PickupRadius = 55.0f;

	float OxygenDays = 0.0f;
	float PowerDays = 0.0f;
	float MassKg = 1.0f;
	float Fragility = 0.0f;
	float ImpactThresholdSpeed = 260.0f;

	float GetResourceDays(ERecycleResourceKind Kind) const
	{
		return Kind == ERecycleResourceKind::Oxygen ? OxygenDays : PowerDays;
	}
};

namespace ERecycleJunkCatalog
{
	const FRecycleJunkTypeInfo& GetInfo(ERecycleJunkType Type);
	TArray<ERecycleJunkType> GetAllTypes();
	int32 GetTotalValue(const TMap<ERecycleJunkType, int32>& Counts);
}

/** 一件成功带回大厅的库存记录 (数量与累计估值分开, 方便以后做鉴定/价格波动) */
USTRUCT(BlueprintType)
struct FRecycleJunkStock
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Recycle")
	ERecycleJunkType Type = ERecycleJunkType::ScrapTin;

	UPROPERTY(BlueprintReadOnly, Category = "Recycle")
	int32 Count = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Recycle")
	int32 TotalValue = 0;
};

/** 单次回收任务结算记录 */
USTRUCT(BlueprintType)
struct FRecycleMissionResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Recycle")
	bool bValid = false;

	UPROPERTY(BlueprintReadOnly, Category = "Recycle")
	int32 RecoveredCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Recycle")
	int32 RecoveredValue = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Recycle")
	int32 LooseCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Recycle")
	int32 SecondsUsed = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Recycle")
	bool bExtractedCleanly = true;

	UPROPERTY(BlueprintReadOnly, Category = "Recycle")
	bool bPlayerDowned = false;

	UPROPERTY(BlueprintReadOnly, Category = "Recycle")
	int32 EnemiesDestroyed = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Recycle")
	int32 DamagedItemsCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Recycle")
	TArray<FRecycleJunkStock> Items;
};
