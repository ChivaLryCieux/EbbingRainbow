// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "RecycleTypes.generated.h"

UENUM(BlueprintType)
enum class ERecycleResourceKind : uint8
{
	Oxygen UMETA(DisplayName = "氧气"),
	Power  UMETA(DisplayName = "电量")
};

/**
 * 回收物稳定序列化 ID。
 * 警告：不要重排或复用前 7 个数值；旧 ER_RecycleStash.sav 按底层 uint8 存储它们。
 * MachinePart 保留旧 ID，内容含义由“损坏机械件”升级为“受损散热器”。
 */
UENUM(BlueprintType)
enum class ERecycleJunkType : uint8
{
	ScrapTin             = 0  UMETA(DisplayName = "废旧金属罐"),
	CardboardBox         = 1  UMETA(DisplayName = "受潮物资箱"),
	Barrel               = 2  UMETA(DisplayName = "密封化工桶"),
	FishingGear          = 3  UMETA(DisplayName = "旧渔具组件"),
	MachinePart          = 4  UMETA(DisplayName = "受损散热器"),
	ClockworkRelic       = 5  UMETA(DisplayName = "精密齿轮遗珍"),
	DroneCore            = 6  UMETA(DisplayName = "军用无人机核心"),
	IndustrialBattery    = 7  UMETA(DisplayName = "工业蓄电池"),
	TurretServo          = 8  UMETA(DisplayName = "失效炮台伺服"),
	EncryptedBlackBox    = 9  UMETA(DisplayName = "加密黑匣子"),
	OpticalPrismPod      = 10 UMETA(DisplayName = "光学棱镜舱"),
	IrisObeliskFragment  = 11 UMETA(DisplayName = "虹膜校准石碑残片"),
	StasisRefractionCore = 12 UMETA(DisplayName = "凝滞折射核心"),
	UnknownWarpSample    = 13 UMETA(DisplayName = "未知折跃样本")
};

UENUM(BlueprintType)
enum class ERecycleJunkTier : uint8
{
	T1Scrap       UMETA(DisplayName = "T1 废料"),
	T2Industrial  UMETA(DisplayName = "T2 工业"),
	T3Precision   UMETA(DisplayName = "T3 禁区精密"),
	T4Anomaly     UMETA(DisplayName = "T4 异象圣物")
};

UENUM(BlueprintType)
enum class ERecycleJunkRegion : uint8
{
	Outskirts,
	IndustrialReach,
	ForbiddenGround
};

enum class ERecycleJunkTrait : uint8
{
	None                  = 0,
	ExtremelyHeavy        = 1 << 0,
	ExtremelyFragile      = 1 << 1,
	LowFrequencyRadiation = 1 << 2,
	Anomaly               = 1 << 3
};
ENUM_CLASS_FLAGS(ERecycleJunkTrait);

/** 单一物资目录条目：自然散布、估值、运输、库存转化与实体声光共用。 */
USTRUCT(BlueprintType)
struct FRecycleJunkTypeInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Recycle")
	ERecycleJunkType Type = ERecycleJunkType::ScrapTin;

	UPROPERTY(BlueprintReadOnly, Category = "Recycle")
	FString DisplayName;

	/** 完好基础估值；实际结算按 GetValueAtIntegrity 的完整度曲线折损。 */
	UPROPERTY(BlueprintReadOnly, Category = "Recycle")
	int32 BaseValue = 1;

	/** 运行时软加载网格路径 (/Game/...Asset.Asset 或引擎内置基础几何体)。 */
	FString MeshPath;

	/** 可选材质覆盖；留空保留模型原材质。 */
	FString MaterialPath;

	/** 视觉缩放修正（资产包比例不统一）。 */
	float MeshScale = 1.0f;

	/** 非等比原型造型修正，不影响拾取逻辑。 */
	FVector MeshProportion = FVector::OneVector;

	FVector GetEffectiveMeshScale() const { return FVector(MeshScale) * MeshProportion; }

	/** 粗略拾取半径 (cm)。 */
	float PickupRadius = 55.0f;

	float OxygenDays = 0.0f;
	float PowerDays = 0.0f;
	float MassKg = 1.0f;
	float Fragility = 0.0f;
	float ImpactThresholdSpeed = 260.0f;

	ERecycleJunkTier Tier = ERecycleJunkTier::T1Scrap;
	uint8 RegionMask = 0x07;
	float NaturalSpawnWeight = 1.0f;
	ERecycleJunkTrait Traits = ERecycleJunkTrait::None;

	/** 未粉碎但完整度归零时的保留价比例；粉碎统一剩 10%。 */
	float DamagedValueFloor = 0.25f;
	float DamageValueExponent = 1.0f;

	/** 实体细光缝参数；强度为 0 时不创建可见发光细节。 */
	FLinearColor GlowColor = FLinearColor(0.10f, 0.62f, 0.82f, 1.0f);
	float GlowStrength = 0.0f;
	float GlowScale = 1.0f;

	/** 复用原创折跃低鸣的 3D 辐射参数；音量为 0 时静默。 */
	float RadiationVolume = 0.0f;
	float RadiationPitch = 0.65f;

	float GetResourceDays(ERecycleResourceKind Kind) const
	{
		return Kind == ERecycleResourceKind::Oxygen ? OxygenDays : PowerDays;
	}

	bool HasTrait(ERecycleJunkTrait Trait) const { return EnumHasAnyFlags(Traits, Trait); }
	bool IsExtremelyHeavy() const { return HasTrait(ERecycleJunkTrait::ExtremelyHeavy); }
	bool IsExtremelyFragile() const { return HasTrait(ERecycleJunkTrait::ExtremelyFragile); }

	/** 对数归一化避免 20kg 以上货物共享同一种手感；同时驱动真实 Chaos 负载。 */
	float GetWinchLoadFactor() const
	{
		return FMath::Clamp(FMath::Loge(1.0f + FMath::Max(0.0f, MassKg)) / FMath::Loge(121.0f), 0.0f, 1.0f);
	}

	float GetSpawnWeight(float Distance01) const;
	int32 GetValueAtIntegrity(float Integrity, bool bShattered) const;
};

namespace ERecycleJunkCatalog
{
	constexpr int32 ExpectedTypeCount = 14;
	constexpr int32 LegacyTypeCount = 7;

	const FRecycleJunkTypeInfo& GetInfo(ERecycleJunkType Type);
	bool IsValidType(ERecycleJunkType Type);
	TArray<ERecycleJunkType> GetAllTypes();
	int32 GetTotalValue(const TMap<ERecycleJunkType, int32>& Counts);
	ERecycleJunkRegion GetRegion(float Distance01);
	ERecycleJunkType PickNaturalType(FRandomStream& Rng, float Distance01);
	const TCHAR* GetTierShortLabel(ERecycleJunkTier Tier);
	bool ValidateCatalog(FString& OutError);
}

/** 一件成功带回大厅的库存记录 (数量与累计估值分开, 方便以后做鉴定/价格波动)。 */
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

/** 单次回收任务结算记录。 */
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
