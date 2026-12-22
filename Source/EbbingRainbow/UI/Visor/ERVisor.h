#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "Fonts/SlateFontInfo.h"

class UCanvas;

/**
 * 曲面面罩 HUD 投影与高清抗锯齿矢量绘制器（ARC Raiders 式头盔面罩观感）。
 *
 * 弯曲模型（C2 连续、宽高比平衡的各向异性凹面罩投影，无死区折角）：
 *   g(t) = t^3 * (0.45 + 0.55 * t)   (t = |n| ∈ [0, 1])
 *   sx = 1 + CurveX * g(|ny|)
 *   sy = 1 + CurveY * g(|nx|)
 *   CurveX = CurveY * clamp((Half.Y / Half.X)^2, 0.20, 1.0)
 *
 * 关键性质：
 *  1. 屏幕中心 (0, 0) 处 g = g' = g'' = 0，雅可比严格为单位阵，零缩放畸变、零剪切；
 *     越靠近中心，倾角与二阶曲率均严格单调趋近于 0，没有任何分段阈值接缝或折痕。
 *  2. 宽高比平衡：在 16:9 / 21:9 / 16:10 下像素空间剪切对称，角落圆形雷达不会斜向压扁。
 *  3. 世界空间标记（3D 目标框、速度矢量、敌人血条）可通过 bAllowWarp=false 跳过弯曲映射，
 *     但仍复用同一套解析抗锯齿 (AA fringe) 光栅化管线，消除所有锯齿。
 *
 * 高清抗锯齿管线：
 *  - 折线/弧线/方框：自适应细分的连续斜接 (miter-joined) 抗锯齿丝带 + 1.15px 羽化边缘 + 端点渐变封口；
 *    无段间重叠，半透明轨道线与圆弧接头零双重叠加。
 *  - 填充矩形/多边形/菱形/三角形：曲面细分的无自交四边形条带 + 四周解析 AA 羽化边。
 *  - 曲面文字：2x 超采样字形图集 (精确 2x2 双线性盒滤波，无 Mipmap 闪烁) + 逐字形四角曲面映射。
 */
namespace ERVisor
{
	struct FView
	{
		FVector2D Center = FVector2D::ZeroVector;
		FVector2D Half = FVector2D(1.f, 1.f);

		/** 纵向线在上下边缘的外扩比例（随宽高比自动平衡，防止宽屏过度剪切） */
		float CurveX = 0.f;
		/** 横向线在左右边缘的外扩比例（凹面罩主弯曲） */
		float CurveY = 0.f;
		/** HUD 缩放（与 AERLayerHUD 的 S 一致，用于阴影偏移） */
		float Scale = 1.f;

		bool IsActive() const
		{
			return CurveX > 1e-5f || CurveY > 1e-5f;
		}

		/** Strength: 0 = 平面 HUD（恒等），1 = 标准面罩弯曲 */
		void Setup(float W, float H, float S, float Strength);

		/** 平面 HUD 坐标 -> 面罩曲面屏幕坐标 */
		FVector2D Map(const FVector2D& P) const;

		/** 解析局部雅可比：OutX = d(Map)/dx，OutY = d(Map)/dy */
		void Jacobian(const FVector2D& P, FVector2D& OutX, FVector2D& OutY) const;

		/** 局部线宽缩放（边缘随透视略微加粗，中心严格为 1.0） */
		float ThicknessAt(const FVector2D& P) const;

		/** 该包围盒是否近乎完全平坦（仅用于极靠近中心区域的快速路径） */
		bool IsFlatBox(const FVector2D& A, const FVector2D& B) const;

	private:
		/** C2 连续单调权重：0 处值/一阶/二阶导均为 0，越靠中心弯曲越不明显 */
		static float Weight(float AbsN)
		{
			const float T = FMath::Clamp(AbsN, 0.f, 1.25f);
			const float T2 = T * T;
			return T2 * T * (0.45f + 0.55f * T);
		}

		/** Weight 的解析导数 dWeight/d|n| */
		static float WeightDeriv(float AbsN)
		{
			const float T = FMath::Clamp(AbsN, 0.f, 1.25f);
			return T * T * (1.35f + 2.20f * T);
		}
	};

	/**
	 * 帧级矢量合批与复用 Scratch 缓冲：
	 * 挂在 AERLayerHUD 上跨帧复用容量，将单帧 80-130 次独立 GWhiteTexture Canvas->DrawItem
	 * 与 300-600 次临时 TArray 堆分配收敛为极少数合批提交与近零每帧分配。
	 */
	struct EBBINGRAINBOW_API FBatch
	{
		struct FStationScratch
		{
			FVector2D Pos;
			FVector2D MiterN;
			float MiterScale = 1.f;
			float CoreHalf = 0.f;
			float OuterHalf = 1.f;
			FLinearColor Col;
			FLinearColor EdgeCol;
		};

		struct FColPtsScratch
		{
			FVector2D TopOut, TopIn, BotIn, BotOut;
		};

		TArray<FCanvasUVTri> PendingTris;
		TArray<FVector2D> Mapped;
		TArray<FVector2D> Flat;
		TArray<FLinearColor> Cols;
		TArray<FVector2D> SegDirs;
		TArray<FStationScratch> Stations;
		TArray<FColPtsScratch> ColPts;
		TArray<FVector2D> Inner;
		TArray<FVector2D> Outer;
		TArray<FVector2D> TempPts;
		TArray<FLinearColor> TempCols;

		void ResetForFrame()
		{
			PendingTris.Reset();
		}

		void Flush(UCanvas* Canvas);
	};
}

enum class EERVisorAlign : uint8
{
	Left,
	Center,
	Right
};

/**
 * 面罩曲面高清抗锯齿绘制器。
 * bInAllowWarp = false 时跳过曲面映射，但仍使用解析抗锯齿几何管线绘制锐利平面图元。
 */
class FERVisorPainter
{
public:
	FERVisorPainter(UCanvas* InCanvas, const ERVisor::FView& InView, bool bInAllowWarp = true, ERVisor::FBatch* InBatch = nullptr);

	bool IsValid() const { return Canvas != nullptr; }
	void FlushBatch() const { if (Batch) { Batch->Flush(Canvas); } }
	bool IsWarpEnabled() const { return bHasLocalDisc || (bAllowWarp && View.IsActive()); }

	/**
	 * 局部球面透视映射（用于右上角等角落圆形雷达）：
	 * 锚点仍随 View.Map 落位在曲面角落，盘面按球面面罩正透视变换——
	 * 外缘（靠屏幕角，离眼睛更近）略微放大，内缘（朝屏幕中心，更远）略微缩小。
	 */
	void SetLocalDiscWarp(const FVector2D& InFlatCenter, float InRadius, float InRadialScale = 1.0f, float InTaper = 0.075f);
	void ClearLocalDiscWarp() { bHasLocalDisc = false; }

	void Line(const FVector2D& A, const FVector2D& B, const FLinearColor& Color, float Thickness, bool bShadow = true);
	void LineGradient(const FVector2D& A, const FVector2D& B, const FLinearColor& ColorA, const FLinearColor& ColorB,
		float Thickness, bool bShadow = false);
	void Polyline(const TArray<FVector2D>& Points, const FLinearColor& Color, float Thickness, bool bClosed = false, bool bShadow = true);
	void PolylineGradient(const TArray<FVector2D>& Points, const TArray<FLinearColor>& Colors, float Thickness,
		bool bClosed = false, bool bShadow = false);
	void BoxOutline(const FVector2D& Pos, const FVector2D& Size, const FLinearColor& Color, float Thickness, bool bShadow = true);
	void Rect(const FVector2D& Pos, const FVector2D& Size, const FLinearColor& Color, bool bShadow = true);
	void Triangle(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FLinearColor& Color, bool bShadow = false);
	void Diamond(const FVector2D& Center, float Radius, const FLinearColor& Color, float Thickness, bool bFilled, bool bShadow = true);
	void ConvexPolygon(const TArray<FVector2D>& FlatVerts, const FLinearColor& Color, bool bShadow = false);
	void Arc(const FVector2D& Center, float Radius, float StartDeg, float EndDeg, const FLinearColor& Color,
		float Thickness, int32 Segments = 0, bool bShadow = true);
	void ArcGradient(const FVector2D& Center, float Radius, float StartDeg, float EndDeg,
		const FLinearColor& ColorStart, const FLinearColor& ColorMid, const FLinearColor& ColorEnd,
		float Thickness, int32 Segments = 0, bool bShadow = false);

	/** 高清文字：启用弯曲时使用 2x 超采样字形图集并逐字形映射曲面；关闭弯曲时像素对齐原生绘制 */
	void Text(const FString& Str, const FVector2D& Anchor, const FSlateFontInfo& Font, const FLinearColor& Color,
		EERVisorAlign Align = EERVisorAlign::Left, bool bShadow = true);

	static FVector2D MeasureText(const FString& Str, const FSlateFontInfo& Font);

private:
	FVector2D MapPoint(const FVector2D& P) const;
	float LocalThickness(const FVector2D& FlatPt, float BaseThick) const
	{
		return (!bHasLocalDisc && IsWarpEnabled()) ? (BaseThick * View.ThicknessAt(FlatPt)) : BaseThick;
	}

	/** 自适应细分平面折线（启用弯曲时按 10px 细分保证弧度顺滑无折角） */
	void SubdividePath(const TArray<FVector2D>& InPts, const TArray<FLinearColor>* InCols, bool bClosed,
		const FVector2D& Offset, TArray<FVector2D>& OutMapped, TArray<FVector2D>& OutFlat, TArray<FLinearColor>& OutCols) const;

	/** 连续斜接解析 AA 丝带（零段间重叠、边缘羽化、端点封口） */
	void EmitRibbon(const TArray<FVector2D>& InFlatPts, const TArray<FLinearColor>* InCols,
		const FLinearColor& UniformColor, float Thickness, bool bClosed, const FVector2D& Offset, bool bShadowPass);

	/** 曲面细分无自交矩形条带 + 四边解析 AA 羽化 */
	void EmitRectAA(const FVector2D& Pos, const FVector2D& Size, const FLinearColor& Color, const FVector2D& Offset);

	/** 通用凸多边形填充 + 外缘解析 AA 羽化 */
	void EmitConvexPolyAA(const TArray<FVector2D>& FlatVerts, const FLinearColor& Color, const FVector2D& Offset);

	/** 2x 超采样逐字形曲面映射文字绘制（返回 false 时回退原生 FCanvasTextItem） */
	bool EmitCurvedText(const FString& Str, const FVector2D& Anchor, const FSlateFontInfo& Font,
		const FLinearColor& Color, EERVisorAlign Align, bool bShadow) const;

	FVector2D ShadowOffset() const { return FVector2D(1.4f, 1.8f) * View.Scale; }
	static FLinearColor ShadowOf(const FLinearColor& C, float Mult = 0.80f);
	static FLinearColor TransparentOf(const FLinearColor& C) { return FLinearColor(C.R, C.G, C.B, 0.f); }

	UCanvas* Canvas = nullptr;
	ERVisor::FView View;
	bool bAllowWarp = true;
	ERVisor::FBatch* Batch = nullptr;

	bool bHasLocalDisc = false;
	FVector2D LocalDiscCenter = FVector2D::ZeroVector;
	FVector2D LocalDiscMappedCenter = FVector2D::ZeroVector;
	FVector2D LocalDiscRadDir = FVector2D(1.f, 0.f);
	FVector2D LocalDiscTanDir = FVector2D(0.f, 1.f);
	float LocalDiscRadius = 1.f;
	float LocalDiscRadialScale = 1.f;
	float LocalDiscTaper = 0.f;
};
