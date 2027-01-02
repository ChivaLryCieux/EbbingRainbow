// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ERMonumentGeometryOps.generated.h"

class UDynamicMesh;

/**
 * 曲线粗野主义巨构几何算子库（基于 UE 5.9 Geometry Script）。
 *
 * 为 C++ 与蓝图巨构生成器提供《沙丘》/《Blackshard》风格的高层实体建模原语：
 *   1. 变截面曲面放样（AppendCurvedLoft）与路径扫掠（AppendSweptProfile）
 *   2. 实体加厚（ThickenShell）——自动产出真实墙体厚度与内壁
 *   3. 布尔挖洞与凹陷裂隙（CutAperture / UnionSolid / CutFormworkGrooves）——自动生成侧壁与独立材质 ID
 *   4. 粗野主义倒角（ApplyBrutalistBevel）——让巨构转角在掠射光下呈现锐利高光
 *   5. 局部空间 UV + 锐边法线 + MikkT 切线收尾（FinalizeBrutalistSurface）——严格遵守公转局部采样铁律
 */
UCLASS()
class EBBINGRAINBOW_API UERMonumentGeometryOps : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** 创建一个瞬态 UDynamicMesh 对象（不污染地图包），并默认开启 PolyGroup 与 MaterialID 属性层。 */
	UFUNCTION(BlueprintCallable, Category = "Monument|Geometry")
	static UDynamicMesh* CreateTransientMesh(UObject* Outer = nullptr);

	/**
	 * 变截面曲面放样（C++ / 蓝图共用）。
	 *
	 * 传入沿路径排列的若干截面顶点环（每环顶点数相同，建议逆时针朝外排列），
	 * 自动生成连续曲面网格，可选首尾封口以形成水密实体，供后续加厚 / 布尔 / 倒角直接消费。
	 *
	 * @param TargetMesh 目标动态网格
	 * @param CrossSectionRings 至少 2 个截面环，每环至少 3 个顶点（局部厘米坐标）
	 * @param MaterialID 赋予生成面的材质槽 ID
	 * @param bClosedRing 截面本身是否首尾闭合（闭合柱/筒选 true，开放薄壳曲面选 false）
	 * @param bCapEnds 当 bClosedRing 为 true 时，是否自动三角化封闭首尾两端形成实心体
	 */
	static UDynamicMesh* AppendCurvedLoft(
		UDynamicMesh* TargetMesh,
		const TArray<TArray<FVector>>& CrossSectionRings,
		int32 MaterialID = 0,
		bool bClosedRing = true,
		bool bCapEnds = true);

	/** 沿 3D 变换路径扫掠闭合 2D 截面，自动赋予 MaterialID。 */
	UFUNCTION(BlueprintCallable, Category = "Monument|Geometry")
	static UDynamicMesh* AppendSweptProfile(
		UDynamicMesh* TargetMesh,
		const TArray<FVector2D>& Profile2D,
		const TArray<FTransform>& PathFrames,
		int32 MaterialID = 0,
		bool bCapped = true,
		bool bLoop = false,
		float StartScale = 1.0f,
		float EndScale = 1.0f);

	/** 添加带材质 ID 的实体方体（常用于基座、压顶、门柱或布尔切刀）。 */
	UFUNCTION(BlueprintCallable, Category = "Monument|Geometry")
	static UDynamicMesh* AppendSolidBox(
		UDynamicMesh* TargetMesh,
		const FTransform& Transform,
		const FVector& DimensionsCm,
		int32 MaterialID = 0,
		int32 StepsX = 1,
		int32 StepsY = 1,
		int32 StepsZ = 1,
		bool bOriginAtCenter = true);

	/** 添加带材质 ID 的圆柱/圆锥实体（常用于穹顶、观星塔身或圆形天窗切刀）。 */
	UFUNCTION(BlueprintCallable, Category = "Monument|Geometry")
	static UDynamicMesh* AppendSolidCylinder(
		UDynamicMesh* TargetMesh,
		const FTransform& Transform,
		float RadiusCm,
		float HeightCm,
		int32 RadialSteps = 48,
		int32 HeightSteps = 1,
		int32 MaterialID = 0,
		bool bOriginAtCenter = true);

	/**
	 * 将曲面薄壳沿法线加厚成拥有真实内外双面与厚度的水密实体。
	 *
	 * @param ThicknessCm 混凝土壁厚（厘米，例如 120 cm）
	 * @param bInward true 向内偏移（保持外轮廓严格不变），false 向外加厚
	 */
	UFUNCTION(BlueprintCallable, Category = "Monument|Geometry")
	static UDynamicMesh* ThickenShell(
		UDynamicMesh* TargetMesh,
		float ThicknessCm = 120.f,
		bool bInward = true,
		int32 SolveSteps = 4);

	/**
	 * 布尔挖洞 / 切出凹陷裂隙。
	 *
	 * 自动把 CutterMesh 的材质 ID 设为 RevealMaterialID，再执行 Subtract 布尔：
	 * 切出来的窗洞内壁、天窗侧壁或建筑阴影裂隙会自动水密封口并继承 RevealMaterialID。
	 * 注意：切刀在穿透方向应比墙厚多伸出 10-50 cm，避免共面退化。
	 */
	UFUNCTION(BlueprintCallable, Category = "Monument|Geometry")
	static UDynamicMesh* CutAperture(
		UDynamicMesh* TargetMesh,
		UDynamicMesh* CutterMesh,
		const FTransform& CutterTransform,
		int32 RevealMaterialID = 1,
		bool bSimplifyPlanar = true);

	/** 布尔并集：将飞扶壁、压顶、门廊、台基融合为主体实心网格。 */
	UFUNCTION(BlueprintCallable, Category = "Monument|Geometry")
	static UDynamicMesh* UnionSolid(
		UDynamicMesh* TargetMesh,
		UDynamicMesh* ToolMesh,
		const FTransform& ToolTransform,
		int32 ToolMaterialID = 0,
		bool bSimplifyPlanar = true);

	/**
	 * 在指定局部区域切割《沙丘》风格的建筑模板分缝 / 阴影凹槽阵列（供 Nanite 渲染真实微几何阴影线）。
	 *
	 * @param RegionLocal 切割覆盖的局部包围盒（厘米）
	 * @param Axis 槽线排列步进轴（例如 FVector::UpVector 表示水平混凝土层缝）
	 * @param SpacingCm 两条凹槽中心间距（厘米，例如 400 cm）
	 * @param GrooveWidthCm 凹槽开口宽度（厘米，例如 8 cm）
	 * @param GrooveDepthCm 凹槽向表面内切的深度（厘米，通常需结合 RegionLocal 表面深度设置）
	 * @param GrooveMaterialID 凹槽侧壁与底面的材质槽 ID
	 */
	UFUNCTION(BlueprintCallable, Category = "Monument|Geometry")
	static UDynamicMesh* CutFormworkGrooves(
		UDynamicMesh* TargetMesh,
		const FBox& RegionLocal,
		const FVector& StepAxis,
		float SpacingCm = 400.f,
		float GrooveWidthCm = 8.f,
		int32 GrooveMaterialID = 1);

	/**
	 * 粗野主义棱边倒角：先按折角自动划分 PolyGroup，再对所有 PolyGroup 交界棱边执行倒角。
	 *
	 * @param BevelDistanceCm 倒角宽度（厘米，巨构常用 6-18 cm，近看掠射光高光极锐利）
	 * @param Subdivisions 倒角段数（0 = 45° 硬切倒角，1-2 = 微圆弧混凝土倒角）
	 * @param CreaseAngleDeg 触发 PolyGroup 划分的最小折角（度）
	 */
	UFUNCTION(BlueprintCallable, Category = "Monument|Geometry")
	static UDynamicMesh* ApplyBrutalistBevel(
		UDynamicMesh* TargetMesh,
		float BevelDistanceCm = 10.f,
		int32 Subdivisions = 1,
		float CreaseAngleDeg = 35.f,
		bool bInferMaterialID = true);

	/** 沿局部 X=0 或 Y=0 平面对称镜像并自动焊接中缝，适合对称圣殿/双翼巨构。 */
	UFUNCTION(BlueprintCallable, Category = "Monument|Geometry")
	static UDynamicMesh* MirrorSymmetry(
		UDynamicMesh* TargetMesh,
		bool bMirrorAcrossY = true,
		bool bFlipSide = false);

	/** 网格修复与压缩：焊接边界缝、修复一致法线朝向、清理极小碎片。 */
	UFUNCTION(BlueprintCallable, Category = "Monument|Geometry")
	static UDynamicMesh* RepairAndClean(
		UDynamicMesh* TargetMesh,
		float WeldToleranceCm = 0.05f);

	/**
	 * 巨构表面收尾 Pass（必须作为几何构造的最后一步调用）：
	 *   1. 按折角与面组计算锐边法线（ComputeSplitNormals）
	 *   2. 按 LocalUVTileSizeCm 执行局部空间 Box UV 投影（彻底满足公转局部采样铁律）
	 *   3. 计算 MikkT 切线（确保 Substrate 混凝土法线贴图与孔隙正确受光）
	 */
	UFUNCTION(BlueprintCallable, Category = "Monument|Geometry")
	static UDynamicMesh* FinalizeBrutalistSurface(
		UDynamicMesh* TargetMesh,
		float LocalUVTileSizeCm = 400.f,
		float SplitNormalAngleDeg = 32.f,
		bool bComputeTangents = true);
};
