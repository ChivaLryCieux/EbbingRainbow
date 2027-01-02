// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Environment/Architecture/ERMonumentTypes.h"
#include "ERMonumentBaker.generated.h"

class AERMonumentActor;

/**
 * 巨构一键烘焙与验证工具库。
 *
 * 将参数化生成的多个 UDynamicMesh 子部件烘焙为独立的 Nanite + Lumen MDF + HWRT + Chaos UStaticMesh 资产，
 * 支持：
 *   - 同路径原地更新（不破坏关卡引用与材质/灯光配置）
 *   - 导出可复用 Baked Actor Blueprint（BP_<AssetPrefix>）
 *   - 无头自测（RunMonumentPipelineSelfTest），供 Python / CI 回归验证
 */
UCLASS()
class EBBINGRAINBOW_API UERMonumentBakeLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * 将一组 FERMonumentPartSpec 烘焙为 UStaticMesh 资产（仅编辑器可用）。
	 * 已存在同名资产时执行原地更新以保留引用；不存在时创建新资产并自动开启 Nanite / Lumen DF / Chaos。
	 */
	UFUNCTION(BlueprintCallable, Category = "Monument|Bake")
	static FERMonumentBakeResult BakeMonumentParts(
		const TArray<FERMonumentPartSpec>& Parts,
		const FERMonumentBakeSettings& Settings);

	/** 一键烘焙指定巨构 Actor，并将结果回写至该 Actor 的 BakedParts 并立即切换视口显示。 */
	UFUNCTION(BlueprintCallable, Category = "Monument|Bake")
	static FERMonumentBakeResult BakeMonumentActor(AERMonumentActor* MonumentActor);

	/**
	 * 将已完成烘焙的巨构 Actor 导出/更新为可复用蓝图 Actor 资产（BP_<AssetPrefix>）。
	 * 蓝图保留所有参数化属性与 BakedParts StaticMesh 引用，可直接拖入任意轨道星球或运行时生成。
	 */
	UFUNCTION(BlueprintCallable, Category = "Monument|Bake")
	static bool ExportMonumentActorBlueprint(
		AERMonumentActor* MonumentActor,
		FString& OutBlueprintAssetPath,
		FString& OutError);

	/**
	 * 运行端到端巨构几何管线自测：
	 *   - 运行时与编辑器通用：验证 CurvedLoft -> ThickenShell -> CutAperture -> ApplyBrutalistBevel -> FinalizeBrutalistSurface
	 *     生成有效三角面、合法局部 UV、合法法线与非退化包围盒；
	 *   - 编辑器环境追加：验证 UStaticMesh 内存烘焙（Nanite + Lumen DF + Chaos 碰撞），不向 Content/ 残留临时文件。
	 */
	UFUNCTION(BlueprintCallable, Category = "Monument|Debug")
	static bool RunMonumentPipelineSelfTest(FString& OutReport);
};
