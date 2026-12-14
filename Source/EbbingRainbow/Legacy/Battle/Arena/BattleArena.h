// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Legacy/WFC/WFCGenerationTypes.h"
#include "BattleArena.generated.h"

class AWFC3DArenaHost;
class UWFC3DStyleTable;
class UNavigationSystemV1;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnArenaGenerated, bool, bSuccess);

/**
 * 回合制战斗竞技场。
 * 流程: 用 AWFC3DArenaHost 按 {Style, Scale, Seed} 生成地形 -> 重建 NavMesh -> 基于 NavMesh 校验连通性 -> 选出双方出生点。
 * 校验失败会换种子重试。关卡中需要放置一个覆盖竞技场的 NavMeshBoundsVolume,并将导航 Runtime Generation 设为 Dynamic。
 */
UCLASS(Blueprintable)
class EBBINGRAINBOW_API ABattleArena : public AActor
{
	GENERATED_BODY()

public:
	ABattleArena();

	// ---------- 配置 ----------

	/** WFC 网格尺寸 (X, Y, Z 层数)。Arch Atrium 使用 4m 格、19x19、两层（十字中庭 + 夹层） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arena")
	FIntVector GridCells = FIntVector(19, 19, 2);

	/** 单个 WFC 单元格的世界尺寸 (cm)。生成前作为包围盒兜底值，生成后以生成器返回的 CellWorldSize 为准 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arena", meta = (ClampMin = "50"))
	float CellWorldSize = 400.0f;

	/** 当前进度对应的建筑风格。后续由 RunState / Act 映射写入 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arena|WFC")
	EWFCBuildingStyle Style = EWFCBuildingStyle::Style0;

	/** 生成器覆盖: -1=按地图/CVar; 0=Voxel 1=Atrium 2=Nature 3=Temple。
	 *  航线图节点类型 (Battle/BattleNature) 由 BattleGameMode 写入。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arena")
	int32 GeneratorChoice = -1;

	/** 可选的风格表；为空时回退到 SciFi01 生成器 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arena|WFC")
	TObjectPtr<UWFC3DStyleTable> StyleTable = nullptr;

	/** 基础种子。0 = 每次随机 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arena")
	int32 BaseSeed = 0;

	/** BeginPlay 时自动生成 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arena")
	bool bAutoGenerateOnBeginPlay = true;

	/** 校验失败时的最大重试次数 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arena", meta = (ClampMin = "1"))
	int32 MaxGenerationAttempts = 10;

	// ---------- 校验与出生 ----------

	/** 每方单位数 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arena|Spawn", meta = (ClampMin = "1"))
	int32 UnitsPerTeam = 4;

	/** 出生点之间最小间距 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arena|Spawn")
	float MinSpawnSpacing = 250.0f;

	/** 出生区占可达区域 X 方向跨度的比例 (左侧=我方,右侧=敌方) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arena|Spawn", meta = (ClampMin = "0.1", ClampMax = "0.5"))
	float SpawnZoneFraction = 0.35f;

	/** 可达采样点去重 (按实际格子尺寸) 后至少需要的格数,用于判定地图是否够大。4m 格下 10x10 房间内部约 64 格 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arena|Validation")
	int32 MinReachableCells = 40;

	/** 可达区域在 X 方向的跨度至少占竞技场宽度的比例（随机有机布局用 0.35，避免团状布局被误杀） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arena|Validation", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float MinReachableSpanFraction = 0.35f;

	/** 用于连通性估计的随机可达点采样数 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arena|Validation")
	int32 ReachabilitySamples = 600;

	/** 绘制调试出生点 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arena|Debug")
	bool bDrawDebugSpawns = false;

	// ---------- 事件 ----------

	UPROPERTY(BlueprintAssignable, Category = "Arena")
	FOnArenaGenerated OnArenaGenerated;

	// ---------- 接口 ----------

	/** 生成竞技场 (含重试)。成功返回 true */
	UFUNCTION(BlueprintCallable, Category = "Arena")
	bool GenerateArena();

	UFUNCTION(BlueprintPure, Category = "Arena")
	bool IsArenaReady() const { return bArenaReady; }

	UFUNCTION(BlueprintPure, Category = "Arena")
	const TArray<FVector>& GetPlayerSpawnPoints() const { return PlayerSpawnPoints; }

	UFUNCTION(BlueprintPure, Category = "Arena")
	const TArray<FVector>& GetEnemySpawnPoints() const { return EnemySpawnPoints; }

	/** 实际使用的种子 (用于复现) */
	UFUNCTION(BlueprintPure, Category = "Arena")
	int32 GetUsedSeed() const { return UsedSeed; }

	/** 竞技场包围盒 (生成后使用实际格子尺寸; 生成前使用 CellWorldSize 兜底) */
	UFUNCTION(BlueprintPure, Category = "Arena")
	FBox GetArenaBounds() const;

	UFUNCTION(BlueprintPure, Category = "Arena")
	FVector GetArenaCenter() const { return GetArenaBounds().GetCenter(); }

protected:
	virtual void BeginPlay() override;

private:
#if !UE_BUILD_SHIPPING
	// Exercise a single generation attempt without re-broadcasting battle start.
	friend class UBattleDebugSubsystem;
#endif
	AWFC3DArenaHost* EnsureHost();
	bool TryBuildAndValidate(UNavigationSystemV1* NavSys, int32 Seed);
	bool ValidatePlannedRoutes(UNavigationSystemV1* NavSys, const FWFCGenerationResult& Result);

	UPROPERTY(Transient)
	TObjectPtr<AWFC3DArenaHost> ArenaHost = nullptr;

	TArray<FVector> PlayerSpawnPoints;
	TArray<FVector> EnemySpawnPoints;
	int32 UsedSeed = 0;

	// 编辑器里 nav tile 烘焙滞后于生成,夹层可达性用 FTicker 轮询重试
	int32 MezzProbeTries = 0;

	/** 生成器实际使用的格子世界尺寸；用于包围盒、出生区与采样去重 */
	FVector UsedCellWorldSize = FVector::ZeroVector;

	/** 生成器实际使用的网格尺寸；风格可能忽略请求的 GridCells（例如 Atrium 固定 19x19） */
	FIntVector UsedGridCells = FIntVector::ZeroValue;

	bool bArenaReady = false;
};
