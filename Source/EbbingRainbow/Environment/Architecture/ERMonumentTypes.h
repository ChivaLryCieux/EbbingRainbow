// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ERMonumentTypes.generated.h"

class UDynamicMesh;
class UMaterialInterface;
class UStaticMesh;

/** 巨构几何生成质量档位：编辑期调参用 Preview 保持流畅，烘焙 StaticMesh 用 Bake 拉满《沙丘》级曲面与倒角精度。 */
UENUM(BlueprintType)
enum class EERMonumentQualityTier : uint8
{
	/** 编辑期实时调形：适度降低细分、跳过极细微倒角，保证 Details 拖动丝滑。 */
	Preview = 0 UMETA(DisplayName = "编辑预览 (Preview)"),
	/** 正式烘焙档：全细分曲面、完整倒角与模板凹缝，配合 Nanite 渲染。 */
	Bake = 1 UMETA(DisplayName = "正式烘焙 (Bake / Nanite)")
};

/** 单个巨构子部件的 Chaos 碰撞策略。 */
UENUM(BlueprintType)
enum class EERMonumentCollisionMode : uint8
{
	/** Chaos 凸包分解：适合纪念碑塔尖、飞扶壁、柱石、独立雕塑块。 */
	AutoConvexHulls = 0 UMETA(DisplayName = "Chaos 凸包分解"),
	/** 复杂网格作简单碰撞：适合带曲面坡道、阶梯、拱门与室内的可行走建筑壳体。 */
	ComplexAsSimple = 1 UMETA(DisplayName = "复杂精确碰撞 (可行走)"),
	/** 使用生成器显式提供的低面数专用碰撞体，视觉与物理彻底解耦。 */
	CustomCollisionMesh = 2 UMETA(DisplayName = "独立低模碰撞体"),
	/** 无碰撞：适合高空玻璃、悬空光环等纯表现件。 */
	NoCollision = 3 UMETA(DisplayName = "无碰撞")
};

/** 巨构 Actor 视口显示模式。 */
UENUM(BlueprintType)
enum class EERMonumentDisplayMode : uint8
{
	/** 自动：已有烘焙 StaticMesh 时优先显示烘焙资产（Nanite+Lumen），否则显示实时动态网格预览。 */
	Auto = 0 UMETA(DisplayName = "自动 (优先烘焙 Nanite)"),
	/** 编辑期强制使用实时动态网格预览（PIE / 运行时若已有烘焙资产仍自动切回 StaticMesh）。 */
	LiveDynamicPreview = 1 UMETA(DisplayName = "实时参数化预览"),
	/** 强制显示烘焙后的 Nanite StaticMesh。 */
	BakedStaticMesh = 2 UMETA(DisplayName = "烘焙静态网格 (Nanite/Lumen)")
};

/** 巨构标准材质槽位（按 MaterialID 0..N 对应）。 */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FERMonumentMaterialSlot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Material")
	FName SlotName = TEXT("Concrete");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Material")
	TObjectPtr<UMaterialInterface> Material = nullptr;
};

/**
 * 巨构生成管线的单个逻辑子部件规格。
 *
 * 工程约定：百米级巨构应按逻辑拆分为 2-6 个子部件（如 MainShell / Portal / Buttresses / Glass / Sanctuary），
 * 避免单个百米网格摊薄 Lumen Surface Cache 与 Mesh Distance Field 精度，
 * 且透明玻璃件必须单独分件并关闭 Nanite（bEnableNanite = false）。
 */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FERMonumentPartSpec
{
	GENERATED_BODY()

	/** 子部件逻辑名（烘焙后资产名为 SM_<AssetPrefix>_<PartName>）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Part")
	FName PartName = TEXT("Shell");

	/** 视觉动态网格（仅瞬态生成，不写入 .umap）。 */
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Monument|Part")
	TObjectPtr<UDynamicMesh> VisualMesh = nullptr;

	/** 可选的专用干净碰撞网格（CollisionMode == CustomCollisionMesh 时使用）。 */
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Monument|Part")
	TObjectPtr<UDynamicMesh> CollisionMesh = nullptr;

	/** 按 MaterialID 0, 1, 2... 顺序绑定的局部采样材质列表。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Part")
	TArray<FERMonumentMaterialSlot> Materials;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Part")
	EERMonumentCollisionMode CollisionMode = EERMonumentCollisionMode::ComplexAsSimple;

	/** 启用 Nanite（透明玻璃或半透材质部件务必设为 false）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Part")
	bool bEnableNanite = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Part")
	bool bCastShadow = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Part")
	bool bAffectDistanceFieldLighting = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Part")
	bool bVisibleInRayTracing = true;

	/** Lumen Mesh Distance Field 分辨率倍率（默认 2.0，让窄缝天窗与凹陷裂隙获得细腻间接光与接触阴影）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Part", meta = (ClampMin = "0.5", ClampMax = "4.0"))
	float DistanceFieldResolutionScale = 2.0f;

	/** Nanite 回退网格保留面数百分比（0..100，用于 HWRT 代理或非 Nanite 回退）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Part", meta = (ClampMin = "5.0", ClampMax = "100.0"))
	float FallbackPercentTriangles = 25.0f;

	/** AutoConvexHulls 模式下的最大凸包数量。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Part", meta = (ClampMin = "1", ClampMax = "64"))
	int32 MaxConvexHulls = 16;

	/** AutoConvexHulls 模式下单个凸包目标面数。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Part", meta = (ClampMin = "8", ClampMax = "64"))
	int32 ConvexHullTargetFaceCount = 24;

	/** 相对巨构 Actor 根节点的局部变换。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Part")
	FTransform RelativeTransform = FTransform::Identity;
};

/** 烘焙完成后持久化记录在 Actor 上的子部件引用（指向已构建好的 Nanite/Lumen/Chaos StaticMesh）。 */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FERMonumentBakedPart
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Monument|Baked")
	FName PartName = NAME_None;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Monument|Baked")
	TObjectPtr<UStaticMesh> StaticMesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Monument|Baked")
	FTransform RelativeTransform = FTransform::Identity;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Monument|Baked")
	EERMonumentCollisionMode CollisionMode = EERMonumentCollisionMode::ComplexAsSimple;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Monument|Baked")
	bool bCastShadow = true;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Monument|Baked")
	bool bAffectDistanceFieldLighting = true;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Monument|Baked")
	bool bVisibleInRayTracing = true;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Monument|Baked")
	int32 BakedTriangleCount = 0;
};

/** 巨构烘焙配置（可在 Details 面板调整输出路径、局部 UV 尺度与 Nanite/Lumen 默认参数）。 */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FERMonumentBakeSettings
{
	GENERATED_BODY()

	/** 烘焙资产输出目录（默认位于 DefaultGame.ini 已登记 AlwaysCook 的 /Game/Architecture 下）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Bake", meta = (DisplayName = "烘焙输出目录"))
	FString OutputFolder = TEXT("/Game/Architecture/Generated");

	/** 资产前缀（生成 SM_<Prefix>_<PartName> 与 BP_<Prefix>）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Bake", meta = (DisplayName = "资产名称前缀"))
	FString AssetPrefix = TEXT("Monument");

	/** 默认对非透明子部件开启 Nanite。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Bake", meta = (DisplayName = "启用 Nanite"))
	bool bEnableNanite = true;

	/** 本项目关闭了 StaticLighting（纯 Lumen），默认不浪费额外 Lightmap UV 通道。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Bake", meta = (DisplayName = "生成 Lightmap UV"))
	bool bGenerateLightmapUVs = false;

	/** Lumen Mesh Distance Field 默认分辨率倍率。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Bake", meta = (DisplayName = "Lumen DF 分辨率倍率", ClampMin = "0.5", ClampMax = "4.0"))
	float DefaultDistanceFieldScale = 2.0f;

	/** 局部空间 Box UV 投影平铺尺度（厘米）。默认 400 cm = 4m 清水混凝土模板单元，严守公转局部采样铁律。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Bake", meta = (DisplayName = "局部 UV 平铺尺度 (cm)", ClampMin = "25.0", ClampMax = "4000.0"))
	float LocalUVTileSizeCm = 400.f;

	/** 锐边法线分割折角（度）：曲面内部平滑过渡，混凝土转角与窗框保持刀削锐度。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Bake", meta = (DisplayName = "锐边折角阈值 (度)", ClampMin = "5.0", ClampMax = "85.0"))
	float SplitNormalAngleDeg = 32.f;

	/** 烘焙完成后自动将 StaticMesh .uasset 落盘保存。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Bake", meta = (DisplayName = "自动保存烘焙资产"))
	bool bAutoSaveBakedAssets = true;
};

/** 一次烘焙操作的汇总结果。 */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FERMonumentBakeResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Monument|Bake")
	bool bSuccess = false;

	UPROPERTY(BlueprintReadOnly, Category = "Monument|Bake")
	TArray<FERMonumentBakedPart> BakedParts;

	UPROPERTY(BlueprintReadOnly, Category = "Monument|Bake")
	int32 TotalTriangles = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Monument|Bake")
	FString ActorBlueprintPath;

	UPROPERTY(BlueprintReadOnly, Category = "Monument|Bake")
	FString Summary;
};
