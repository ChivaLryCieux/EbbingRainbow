// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Environment/Architecture/ERMonumentTypes.h"
#include "ERMonumentActor.generated.h"

class UDynamicMeshComponent;
class UMaterialInterface;
class UStaticMeshComponent;

/**
 * 曲线粗野主义巨构建筑统一基类（参数化源 + 一键烘焙 Nanite/Lumen/Chaos StaticMesh）。
 *
 * 所有后续粗野主义建筑（教堂、观星圣所、机库、前哨、巨构遗迹等）均继承本类（C++ 或蓝图子类）：
 *   1. 子类暴露精炼的外形 UPROPERTY（高度、收束指数、裂隙宽度、壁厚等），并覆写 BuildMonumentParts；
 *   2. 编辑期调参时，基类自动创建仅瞬态的 UDynamicMeshComponent 实时预览（绝不污染 .umap）；
 *   3. 调形定版后，在 Details 面板点击「烘焙为 Nanite StaticMesh」或「烘焙并导出可复用蓝图 Actor」，
 *      即可产出具备 Nanite、Lumen 表面缓存（高分辨率 MDF）、HWRT 与 Chaos 碰撞的模块化 StaticMesh 资产；
 *   4. 运行时默认直接挂载烘焙后的 Movable StaticMeshComponent（0 ms 建网耗时，天然兼容公转星系 Lvl_Cosmos）。
 */
UCLASS(Abstract, Blueprintable, Placeable)
class EBBINGRAINBOW_API AERMonumentActor : public AActor
{
	GENERATED_BODY()

public:
	AERMonumentActor();

	virtual void PostRegisterAllComponents() override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
	virtual void PostEditUndo() override;
#endif

	/**
	 * 核心几何生成钩子（C++ 子类覆写 BuildMonumentParts_Implementation，蓝图子类覆写 BuildMonumentParts）。
	 * 使用 UERMonumentGeometryOps 与 Geometry Script 算子填充 1..N 个逻辑子部件。
	 */
	UFUNCTION(BlueprintNativeEvent, Category = "Monument|Generation")
	void BuildMonumentParts(EERMonumentQualityTier Quality, TArray<FERMonumentPartSpec>& OutParts) const;
	virtual void BuildMonumentParts_Implementation(EERMonumentQualityTier Quality, TArray<FERMonumentPartSpec>& OutParts) const;

	/** 几何/组件刷新完成后回调（子类可用来同步灯光、锚点、植被净空或装饰件）。 */
	UFUNCTION(BlueprintNativeEvent, Category = "Monument|Generation")
	void OnMonumentRebuilt();
	virtual void OnMonumentRebuilt_Implementation() {}

	/** 根据当前 DisplayMode 与 BakedParts 状态重建视口/运行时组件（全瞬态，不脏地图）。 */
	UFUNCTION(BlueprintCallable, Category = "Monument|Generation")
	void RebuildMonumentVisuals();

	/** 【编辑器按钮】强制以实时动态网格刷新预览（便于继续拖动参数调形）。 */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Monument|Actions", meta = (DisplayName = "刷新实时预览 (DynamicMesh)"))
	void RebuildLivePreview();

	/** 【编辑器按钮】按 Bake 最高精度生成几何并一键烘焙为 Nanite + Lumen + Chaos StaticMesh 资产。 */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Monument|Actions", meta = (DisplayName = "一键烘焙 StaticMesh (Nanite/Lumen/Chaos)"))
	void BakeMonumentToStaticMeshes();

	/** 【编辑器按钮】烘焙全部 StaticMesh，并同步导出/更新为可复用蓝图 Actor 资产（BP_<AssetPrefix>）。 */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Monument|Actions", meta = (DisplayName = "烘焙并导出可复用蓝图 Actor"))
	void BakeAndExportActorBlueprint();

	/** 【编辑器按钮】清空当前烘焙引用并切回实时动态预览（不会删除磁盘上的 StaticMesh 资产）。 */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Monument|Actions", meta = (DisplayName = "切回纯动态预览 (清除绑定)"))
	void ClearBakedReferences();

	/** 是否已绑定有效的烘焙 StaticMesh 子部件。 */
	UFUNCTION(BlueprintPure, Category = "Monument|Bake")
	bool HasValidBakedParts() const;

	/** 按槽位名组装标准粗野主义材质列表（0=Concrete, 1=Recess, 2=Bronze, 3=Emissive），供子类快速复用。 */
	UFUNCTION(BlueprintPure, Category = "Monument|Material")
	TArray<FERMonumentMaterialSlot> BuildStandardSolidMaterials() const;

	/** 构建玻璃子部件的材质列表（0=Glass）。 */
	UFUNCTION(BlueprintPure, Category = "Monument|Material")
	TArray<FERMonumentMaterialSlot> BuildStandardGlassMaterials() const;

public:
	/** 烘焙路径、资产前缀、Nanite/Lumen 与局部 UV 默认参数。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Bake")
	FERMonumentBakeSettings BakeSettings;

	/** 视口显示模式（Auto 优先渲染烘焙 Nanite 网格；调形时可切 LiveDynamicPreview）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Display", meta = (DisplayName = "显示模式"))
	EERMonumentDisplayMode DisplayMode = EERMonumentDisplayMode::Auto;

	/** 修改参数时自动切回实时动态预览，方便边调滑块边看造型变化。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Display", meta = (DisplayName = "调参自动切换实时预览"))
	bool bAutoPreviewOnShapeEdit = true;

	/** 白色/浅灰清水混凝土主立面材质（须使用局部 UV 或 LocalPosition 采样）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Materials", meta = (DisplayName = "主混凝土材质 (Slot 0)"))
	TObjectPtr<UMaterialInterface> ConcreteMaterial = nullptr;

	/** 凹陷裂隙 / 窗洞侧壁 / 模板暗缝材质（须使用局部 UV 或 LocalPosition 采样）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Materials", meta = (DisplayName = "裂隙/暗面材质 (Slot 1)"))
	TObjectPtr<UMaterialInterface> RecessMaterial = nullptr;

	/** 暗金 / 金属框架、窗棂与结构接头材质。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Materials", meta = (DisplayName = "金属/青铜材质 (Slot 2)"))
	TObjectPtr<UMaterialInterface> BronzeMaterial = nullptr;

	/** 克制的暖光 / 圣殿导引自发光材质。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Materials", meta = (DisplayName = "暖光自发光材质 (Slot 3)"))
	TObjectPtr<UMaterialInterface> EmissiveMaterial = nullptr;

	/** 无色透明玻璃材质（须放在独立子部件且 bEnableNanite = false）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monument|Materials", meta = (DisplayName = "透明玻璃材质 (Glass)"))
	TObjectPtr<UMaterialInterface> GlassMaterial = nullptr;

	/** 烘焙生成的 StaticMesh 子部件清单（由烘焙按钮自动维护，随 Actor / 蓝图持久化）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Monument|Baked")
	TArray<FERMonumentBakedPart> BakedParts;

	/** 最近一次烘焙的汇总状态（仅查看）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Monument|Baked", meta = (DisplayName = "最近烘焙状态"))
	FString LastBakeSummary;

protected:
	void DestroyGeneratedComponents();
	void SpawnBakedStaticMeshComponents();
	void SpawnLiveDynamicMeshComponents(EERMonumentQualityTier Quality);
	bool ShouldRenderBakedMeshes() const;

	UPROPERTY(Transient, DuplicateTransient)
	TArray<TObjectPtr<UStaticMeshComponent>> GeneratedStaticComponents;

	UPROPERTY(Transient, DuplicateTransient)
	TArray<TObjectPtr<UDynamicMeshComponent>> GeneratedDynamicComponents;
};
