// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/UI/Stock/ERStockChartWidget.h"

#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "UI/Common/ERUIStatics.h"
#include "Widgets/SLeafWidget.h"

namespace
{
	const FSlateBrush* GetChartWhiteBrush()
	{
		static FSlateBrush WhiteBrush;
		UTexture2D* WhiteTex = ERUI::GetWhiteTexture();
		if (WhiteTex && WhiteBrush.GetResourceObject() != WhiteTex)
		{
			WhiteBrush.SetResourceObject(WhiteTex);
			WhiteBrush.DrawAs = ESlateBrushDrawType::Image;
			WhiteBrush.ImageSize = FVector2D(4.0f, 4.0f);
			WhiteBrush.TintColor = FSlateColor(FLinearColor::White);
		}
		if (WhiteBrush.GetResourceObject())
		{
			return &WhiteBrush;
		}
		return FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox"));
	}

	void DrawSolidRect(
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FGeometry& Geo,
		const FVector2D& Pos,
		const FVector2D& Size,
		const FLinearColor& Color)
	{
		if (Size.X <= 0.1f || Size.Y <= 0.1f || Color.A <= 0.001f)
		{
			return;
		}
		if (const FSlateBrush* Brush = GetChartWhiteBrush())
		{
			FSlateDrawElement::MakeBox(
				OutDrawElements,
				LayerId,
				Geo.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)),
				Brush,
				ESlateDrawEffect::None,
				Color);
		}
	}

	void DrawDashedLine(
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FGeometry& Geo,
		const FVector2D& Start,
		const FVector2D& End,
		float DashLen,
		float GapLen,
		const FLinearColor& Color,
		float Thickness)
	{
		const FVector2D Delta = End - Start;
		const float TotalLen = Delta.Size();
		if (TotalLen <= 1.0f || Color.A <= 0.001f)
		{
			return;
		}
		const FVector2D Dir = Delta / TotalLen;
		const FPaintGeometry PaintGeo = Geo.ToPaintGeometry();
		float Cursor = 0.0f;
		while (Cursor < TotalLen)
		{
			const float SegEnd = FMath::Min(TotalLen, Cursor + DashLen);
			TArray<FVector2D> Seg = { Start + Dir * Cursor, Start + Dir * SegEnd };
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId, PaintGeo, Seg, ESlateDrawEffect::None, Color, true, Thickness);
			Cursor += DashLen + GapLen;
		}
	}

	double ComputeSMA(const TArray<FERStockCandle>& Candles, int32 Index, int32 Period)
	{
		if (!Candles.IsValidIndex(Index) || Period <= 0)
		{
			return 0.0;
		}
		const int32 StartIdx = FMath::Max(0, Index - Period + 1);
		double Sum = 0.0;
		int32 Count = 0;
		for (int32 i = StartIdx; i <= Index; ++i)
		{
			Sum += Candles[i].Close;
			++Count;
		}
		return Count > 0 ? (Sum / static_cast<double>(Count)) : Candles[Index].Close;
	}

	FString FormatPrice(double Price)
	{
		return FString::Printf(TEXT("%.2f"), Price);
	}
}

// ============================================================
// SERStockChartLeaf
// ============================================================

class SERStockChartLeaf : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SERStockChartLeaf)
		: _CurrentPrice(0.0)
		, _PrevClose(0.0)
		, _Timeframe(EERStockTimeframe::Min1)
	{}
		SLATE_ARGUMENT(double, CurrentPrice)
		SLATE_ARGUMENT(double, PrevClose)
		SLATE_ARGUMENT(EERStockTimeframe, Timeframe)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		CurrentPrice = InArgs._CurrentPrice;
		PrevClose = InArgs._PrevClose;
		Timeframe = InArgs._Timeframe;
	}

	void UpdateData(
		const TArray<FERStockCandle>& InCandles,
		double InCurrentPrice,
		double InPrevClose,
		EERStockTimeframe InTimeframe,
		const FString& InStockName,
		const FString& InStockCode)
	{
		Candles = InCandles;
		CurrentPrice = InCurrentPrice;
		PrevClose = InPrevClose;
		Timeframe = InTimeframe;
		StockName = InStockName;
		StockCode = InStockCode;
		Invalidate(EInvalidateWidgetReason::Paint);
	}

	virtual FVector2D ComputeDesiredSize(float) const override
	{
		return FVector2D(920.0f, 520.0f);
	}

	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
	{
		bMouseInside = true;
		MouseLocalPos = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
		Invalidate(EInvalidateWidgetReason::Paint);
		return FReply::Handled();
	}

	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override
	{
		bMouseInside = false;
		Invalidate(EInvalidateWidgetReason::Paint);
	}

	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
	{
		const float Delta = MouseEvent.GetWheelDelta();
		if (FMath::Abs(Delta) > KINDA_SMALL_NUMBER)
		{
			VisibleCount = FMath::Clamp(VisibleCount + (Delta > 0.0f ? -6 : 6), 24, 84);
			Invalidate(EInvalidateWidgetReason::Paint);
			return FReply::Handled();
		}
		return FReply::Unhandled();
	}

	virtual int32 OnPaint(
		const FPaintArgs& Args,
		const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled) const override
	{
		const FVector2D Size = AllottedGeometry.GetLocalSize();
		if (Size.X < 180.0f || Size.Y < 140.0f)
		{
			return LayerId;
		}

		// 颜色规范（Linear 空间）
		const FLinearColor BgCol(0.006f, 0.008f, 0.012f, 0.94f);
		const FLinearColor SubBgCol(0.010f, 0.012f, 0.018f, 0.96f);
		const FLinearColor GridCol(0.92f, 0.92f, 0.90f, 0.08f);
		const FLinearColor AxisLineCol(0.92f, 0.92f, 0.90f, 0.22f);
		const FLinearColor TextMain(0.95f, 0.95f, 0.93f, 1.0f);
		const FLinearColor TextDim(0.92f, 0.92f, 0.90f, 0.56f);

		const FLinearColor BullCol(0.84f, 0.06f, 0.05f, 1.0f);     // 阳线/涨: 朱红
		const FLinearColor BearCol(0.02f, 0.52f, 0.24f, 1.0f);     // 阴线/跌: 翡翠绿
		const FLinearColor Ma5Col(0.92f, 0.92f, 0.90f, 0.88f);     // 5日均线: 骨白
		const FLinearColor Ma10Col(0.96f, 0.56f, 0.04f, 0.92f);    // 10日均线: 暖金
		const FLinearColor Ma20Col(0.05f, 0.56f, 0.94f, 0.90f);    // 20日均线: 冷青
		const FLinearColor GoldCol(0.96f, 0.56f, 0.04f, 1.0f);

		// 布局区域划分
		const float HeaderH = 32.0f;
		const float AxisRightW = 86.0f;
		const float AxisBottomH = 26.0f;
		const float SplitGap = 8.0f;

		const float PlotLeft = 10.0f;
		const float PlotRight = FMath::Max(PlotLeft + 80.0f, Size.X - AxisRightW);
		const float PlotWidth = PlotRight - PlotLeft;

		const float WorkTop = HeaderH + 4.0f;
		const float WorkBottom = FMath::Max(WorkTop + 60.0f, Size.Y - AxisBottomH);
		const float WorkHeight = WorkBottom - WorkTop;

		const float MainTop = WorkTop;
		const float MainHeight = FMath::Max(40.0f, (WorkHeight - SplitGap) * 0.72f);
		const float MainBottom = MainTop + MainHeight;

		const float VolTop = MainBottom + SplitGap;
		const float VolBottom = WorkBottom;
		const float VolHeight = FMath::Max(20.0f, VolBottom - VolTop);

		// 背景与边框
		DrawSolidRect(OutDrawElements, LayerId, AllottedGeometry, FVector2D(0.0f, 0.0f), Size, BgCol);
		DrawSolidRect(OutDrawElements, LayerId, AllottedGeometry, FVector2D(0.0f, 0.0f), FVector2D(Size.X, HeaderH), SubBgCol);

		const FPaintGeometry PaintGeo = AllottedGeometry.ToPaintGeometry();
		{
			TArray<FVector2D> Box = {
				FVector2D(0.5f, 0.5f),
				FVector2D(Size.X - 0.5f, 0.5f),
				FVector2D(Size.X - 0.5f, Size.Y - 0.5f),
				FVector2D(0.5f, Size.Y - 0.5f),
				FVector2D(0.5f, 0.5f)
			};
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, PaintGeo, Box, ESlateDrawEffect::None, AxisLineCol, false, 1.0f);

			TArray<FVector2D> SepH = { FVector2D(0.0f, HeaderH), FVector2D(Size.X, HeaderH) };
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, PaintGeo, SepH, ESlateDrawEffect::None, AxisLineCol, false, 1.0f);

			TArray<FVector2D> SepVol = { FVector2D(PlotLeft, VolTop - SplitGap * 0.5f), FVector2D(Size.X, VolTop - SplitGap * 0.5f) };
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, PaintGeo, SepVol, ESlateDrawEffect::None, AxisLineCol, false, 1.0f);

			TArray<FVector2D> SepV = { FVector2D(PlotRight, HeaderH), FVector2D(PlotRight, WorkBottom) };
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, PaintGeo, SepV, ESlateDrawEffect::None, AxisLineCol, false, 1.0f);

			TArray<FVector2D> SepB = { FVector2D(PlotLeft, WorkBottom), FVector2D(Size.X, WorkBottom) };
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, PaintGeo, SepB, ESlateDrawEffect::None, AxisLineCol, false, 1.0f);
		}

		if (Candles.Num() == 0)
		{
			return LayerId + 2;
		}

		const int32 TotalCount = Candles.Num();
		const int32 ShowCount = FMath::Clamp(VisibleCount, 12, TotalCount);
		const int32 StartIdx = FMath::Max(0, TotalCount - ShowCount);
		const int32 EndIdx = TotalCount - 1;
		const int32 Count = EndIdx - StartIdx + 1;

		// 计算可视区间高低价与最大成交量
		double MinPrice = Candles[StartIdx].Low;
		double MaxPrice = Candles[StartIdx].High;
		double MaxVolume = Candles[StartIdx].Volume;
		int32 MaxPriceIdx = StartIdx;
		int32 MinPriceIdx = StartIdx;

		for (int32 i = StartIdx; i <= EndIdx; ++i)
		{
			const FERStockCandle& C = Candles[i];
			if (C.High > MaxPrice) { MaxPrice = C.High; MaxPriceIdx = i; }
			if (C.Low < MinPrice) { MinPrice = C.Low; MinPriceIdx = i; }
			MaxVolume = FMath::Max(MaxVolume, C.Volume);

			for (int32 Period : { 5, 10, 20 })
			{
				const double Ma = ComputeSMA(Candles, i, Period);
				MaxPrice = FMath::Max(MaxPrice, Ma);
				MinPrice = FMath::Min(MinPrice, Ma);
			}
		}

		if (CurrentPrice > 0.0)
		{
			MaxPrice = FMath::Max(MaxPrice, CurrentPrice);
			MinPrice = FMath::Min(MinPrice, CurrentPrice);
		}

		const double RawSpan = FMath::Max(0.04, MaxPrice - MinPrice);
		const double Pad = RawSpan * 0.10;
		const double ViewMin = FMath::Max(0.01, MinPrice - Pad);
		const double ViewMax = MaxPrice + Pad;
		const double ViewSpan = FMath::Max(0.05, ViewMax - ViewMin);
		MaxVolume = FMath::Max(1.0, MaxVolume);

		auto PriceToY = [&](double P) -> float
		{
			const float T = static_cast<float>((P - ViewMin) / ViewSpan);
			return MainBottom - FMath::Clamp(T, 0.0f, 1.0f) * MainHeight;
		};

		const float StepW = PlotWidth / static_cast<float>(Count);
		const float BodyW = FMath::Clamp(StepW * 0.64f, 2.0f, 18.0f);
		auto IndexToCenterX = [&](int32 GlobalIdx) -> float
		{
			const int32 LocalIdx = GlobalIdx - StartIdx;
			return PlotLeft + (static_cast<float>(LocalIdx) + 0.5f) * StepW;
		};

		const bool bHasFontMeasure = FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer();
		const FSlateFontInfo AxisFont = ERUI::FontRegular(11, 20);
		const FSlateFontInfo BoldSmallFont = ERUI::FontBold(11, 20);
		const FSlateFontInfo HeaderFont = ERUI::FontRegular(12, 20);

		auto MeasureText = [&](const FString& Str, const FSlateFontInfo& Font) -> FVector2D
		{
			if (bHasFontMeasure)
			{
				return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Str, Font);
			}
			return FVector2D(Str.Len() * 7.0f, 14.0f);
		};

		auto DrawLabel = [&](int32 TargetLayer, const FString& Str, const FVector2D& Pos, const FSlateFontInfo& Font, const FLinearColor& Col)
		{
			const FVector2D TS = MeasureText(Str, Font);
			FSlateDrawElement::MakeText(
				OutDrawElements,
				TargetLayer,
				AllottedGeometry.ToPaintGeometry(TS, FSlateLayoutTransform(Pos)),
				Str,
				Font,
				ESlateDrawEffect::None,
				Col);
		};

		// 1. 水平网格与右侧价格刻度
		constexpr int32 HGridCount = 5;
		for (int32 g = 0; g < HGridCount; ++g)
		{
			const float Frac = static_cast<float>(g) / static_cast<float>(HGridCount - 1);
			const float Y = FMath::Lerp(MainTop + 8.0f, MainBottom - 8.0f, Frac);
			const double TickPrice = FMath::Lerp(ViewMax, ViewMin, (Y - MainTop) / MainHeight);

			TArray<FVector2D> GridLine = { FVector2D(PlotLeft, Y), FVector2D(PlotRight, Y) };
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, PaintGeo, GridLine, ESlateDrawEffect::None, GridCol, false, 1.0f);

			DrawLabel(LayerId + 2, FormatPrice(TickPrice), FVector2D(PlotRight + 8.0f, Y - 7.0f), AxisFont, TextDim);
		}

		// 2. 垂直网格与底部时间刻度
		constexpr int32 VGridCount = 6;
		for (int32 v = 0; v < VGridCount; ++v)
		{
			const int32 LocalIdx = FMath::Clamp(FMath::RoundToInt((static_cast<float>(v) + 0.5f) * Count / VGridCount), 0, Count - 1);
			const int32 GlobalIdx = StartIdx + LocalIdx;
			const float X = IndexToCenterX(GlobalIdx);

			TArray<FVector2D> GridLine = { FVector2D(X, MainTop), FVector2D(X, WorkBottom) };
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, PaintGeo, GridLine, ESlateDrawEffect::None, GridCol, false, 1.0f);

			const FString& LabelStr = Candles[GlobalIdx].TimeLabel;
			const FVector2D TS = MeasureText(LabelStr, AxisFont);
			DrawLabel(LayerId + 2, LabelStr, FVector2D(X - TS.X * 0.5f, WorkBottom + 5.0f), AxisFont, TextDim);
		}

		// 副图右上角成交量最大刻度
		DrawLabel(LayerId + 2, FERStockCompanyData::FormatVolume(MaxVolume), FVector2D(PlotRight + 8.0f, VolTop + 2.0f), AxisFont, TextDim);
		DrawLabel(LayerId + 2, TEXT("成交量"), FVector2D(PlotLeft + 4.0f, VolTop + 2.0f), AxisFont, TextDim);

		// 3. 蜡烛图与成交量柱
		for (int32 i = StartIdx; i <= EndIdx; ++i)
		{
			const FERStockCandle& C = Candles[i];
			const float CX = IndexToCenterX(i);
			const bool bBull = C.Close >= C.Open;
			const FLinearColor Col = bBull ? BullCol : BearCol;

			const float YHigh = PriceToY(C.High);
			const float YLow = PriceToY(C.Low);
			const float YOpen = PriceToY(C.Open);
			const float YClose = PriceToY(C.Close);

			// 上下影线
			TArray<FVector2D> Wick = { FVector2D(CX, YHigh), FVector2D(CX, YLow) };
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 2, PaintGeo, Wick, ESlateDrawEffect::None, Col, false, 1.25f);

			// 实体
			const float BodyTop = FMath::Min(YOpen, YClose);
			const float BodyH = FMath::Max(2.0f, FMath::Abs(YClose - YOpen));
			DrawSolidRect(
				OutDrawElements,
				LayerId + 3,
				AllottedGeometry,
				FVector2D(CX - BodyW * 0.5f, BodyTop),
				FVector2D(BodyW, BodyH),
				Col);

			// 成交量柱
			const float VolBarH = FMath::Max(2.0f, static_cast<float>(C.Volume / MaxVolume) * (VolHeight - 14.0f));
			const FLinearColor VolCol(Col.R, Col.G, Col.B, 0.78f);
			DrawSolidRect(
				OutDrawElements,
				LayerId + 2,
				AllottedGeometry,
				FVector2D(CX - BodyW * 0.5f, VolBottom - VolBarH),
				FVector2D(BodyW, VolBarH),
				VolCol);
		}

		// 4. MA5 / MA10 / MA20 均线
		auto DrawMALine = [&](int32 Period, const FLinearColor& Color)
		{
			TArray<FVector2D> Pts;
			Pts.Reserve(Count);
			for (int32 i = StartIdx; i <= EndIdx; ++i)
			{
				Pts.Add(FVector2D(IndexToCenterX(i), PriceToY(ComputeSMA(Candles, i, Period))));
			}
			if (Pts.Num() >= 2)
			{
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 4, PaintGeo, Pts, ESlateDrawEffect::None, Color, true, 1.5f);
			}
		};
		DrawMALine(5, Ma5Col);
		DrawMALine(10, Ma10Col);
		DrawMALine(20, Ma20Col);

		// 5. 区间最高 / 最低价格极值标注
		{
			const float HighX = IndexToCenterX(MaxPriceIdx);
			const float HighY = PriceToY(MaxPrice);
			const FString HighTag = FString::Printf(TEXT("← 最高 %.2f"), MaxPrice);
			const FVector2D HighTS = MeasureText(HighTag, AxisFont);
			const bool bFlipLeft = (HighX + HighTS.X + 8.0f) > PlotRight;
			const FString FinalHighTag = bFlipLeft ? FString::Printf(TEXT("最高 %.2f →"), MaxPrice) : HighTag;
			const FVector2D FinalHighTS = MeasureText(FinalHighTag, AxisFont);
			DrawLabel(
				LayerId + 5,
				FinalHighTag,
				FVector2D(bFlipLeft ? HighX - FinalHighTS.X - 4.0f : HighX + 4.0f, FMath::Max(MainTop + 2.0f, HighY - 14.0f)),
				AxisFont,
				TextMain);

			const float LowX = IndexToCenterX(MinPriceIdx);
			const float LowY = PriceToY(MinPrice);
			const FString LowTag = FString::Printf(TEXT("← 最低 %.2f"), MinPrice);
			const FVector2D LowTS = MeasureText(LowTag, AxisFont);
			const bool bLowFlipLeft = (LowX + LowTS.X + 8.0f) > PlotRight;
			const FString FinalLowTag = bLowFlipLeft ? FString::Printf(TEXT("最低 %.2f →"), MinPrice) : LowTag;
			const FVector2D FinalLowTS = MeasureText(FinalLowTag, AxisFont);
			DrawLabel(
				LayerId + 5,
				FinalLowTag,
				FVector2D(bLowFlipLeft ? LowX - FinalLowTS.X - 4.0f : LowX + 4.0f, FMath::Min(MainBottom - 16.0f, LowY + 2.0f)),
				AxisFont,
				TextMain);
		}

		// 6. 最新现价水平虚线与右侧标签牌
		const double LivePrice = CurrentPrice > 0.0 ? CurrentPrice : Candles.Last().Close;
		const bool bLiveUp = LivePrice >= PrevClose;
		const FLinearColor LiveBadgeCol = bLiveUp ? BullCol : BearCol;
		const float LiveY = FMath::Clamp(PriceToY(LivePrice), MainTop + 10.0f, MainBottom - 10.0f);
		DrawDashedLine(OutDrawElements, LayerId + 5, AllottedGeometry, FVector2D(PlotLeft, LiveY), FVector2D(PlotRight, LiveY), 6.0f, 4.0f, GoldCol, 1.2f);
		DrawSolidRect(OutDrawElements, LayerId + 6, AllottedGeometry, FVector2D(PlotRight + 2.0f, LiveY - 10.0f), FVector2D(AxisRightW - 6.0f, 20.0f), LiveBadgeCol);
		DrawLabel(LayerId + 7, FormatPrice(LivePrice), FVector2D(PlotRight + 8.0f, LiveY - 7.0f), BoldSmallFont, TextMain);

		// 7. 鼠标十字光标与悬浮 K 线确定
		int32 FocusIdx = EndIdx;
		const bool bMouseInPlot = bMouseInside
			&& MouseLocalPos.X >= PlotLeft && MouseLocalPos.X <= PlotRight
			&& MouseLocalPos.Y >= MainTop && MouseLocalPos.Y <= VolBottom;
		if (bMouseInPlot)
		{
			const int32 LocalHover = FMath::Clamp(FMath::FloorToInt((MouseLocalPos.X - PlotLeft) / StepW), 0, Count - 1);
			FocusIdx = StartIdx + LocalHover;
			const float SnapX = IndexToCenterX(FocusIdx);
			const float CursorY = FMath::Clamp(MouseLocalPos.Y, MainTop, VolBottom);
			const FLinearColor CrossCol(0.95f, 0.95f, 0.93f, 0.55f);

			DrawDashedLine(OutDrawElements, LayerId + 6, AllottedGeometry, FVector2D(SnapX, MainTop), FVector2D(SnapX, WorkBottom), 4.0f, 4.0f, CrossCol, 1.0f);
			DrawDashedLine(OutDrawElements, LayerId + 6, AllottedGeometry, FVector2D(PlotLeft, CursorY), FVector2D(PlotRight, CursorY), 4.0f, 4.0f, CrossCol, 1.0f);

			// 光标右侧价位标签 (若在主图范围内)
			if (CursorY <= MainBottom)
			{
				const double HoverPrice = FMath::Lerp(ViewMax, ViewMin, (CursorY - MainTop) / MainHeight);
				const FLinearColor TagBg(0.14f, 0.16f, 0.22f, 0.96f);
				DrawSolidRect(OutDrawElements, LayerId + 7, AllottedGeometry, FVector2D(PlotRight + 2.0f, CursorY - 10.0f), FVector2D(AxisRightW - 6.0f, 20.0f), TagBg);
				DrawLabel(LayerId + 8, FormatPrice(HoverPrice), FVector2D(PlotRight + 8.0f, CursorY - 7.0f), BoldSmallFont, TextMain);
			}

			// 光标底部时间浮标
			const FString& HoverTime = Candles[FocusIdx].TimeLabel;
			const FVector2D TimeTS = MeasureText(HoverTime, BoldSmallFont);
			const float BadgeW = TimeTS.X + 14.0f;
			const float BadgeX = FMath::Clamp(SnapX - BadgeW * 0.5f, PlotLeft, PlotRight - BadgeW);
			DrawSolidRect(OutDrawElements, LayerId + 7, AllottedGeometry, FVector2D(BadgeX, WorkBottom + 2.0f), FVector2D(BadgeW, 20.0f), FLinearColor(0.14f, 0.16f, 0.22f, 0.96f));
			DrawLabel(LayerId + 8, HoverTime, FVector2D(BadgeX + 7.0f, WorkBottom + 5.0f), BoldSmallFont, TextMain);
		}

		// 8. 顶部 K 线参数与三日均线实时读数条（全中文）
		const FERStockCandle& FocusCandle = Candles[FocusIdx];
		const double FocusRef = (FocusIdx > 0) ? Candles[FocusIdx - 1].Close : FocusCandle.Open;
		const double BarPct = FocusRef > 1e-6 ? ((FocusCandle.Close - FocusRef) / FocusRef) * 100.0 : 0.0;
		const FLinearColor BarCol = FocusCandle.Close >= FocusCandle.Open ? BullCol : BearCol;

		const double VMa5 = ComputeSMA(Candles, FocusIdx, 5);
		const double VMa10 = ComputeSMA(Candles, FocusIdx, 10);
		const double VMa20 = ComputeSMA(Candles, FocusIdx, 20);

		float CurX = 12.0f;
		const float HeaderTextY = 8.0f;
		auto AppendSegment = [&](const FString& SegText, const FLinearColor& Col)
		{
			if (CurX > Size.X - 40.0f)
			{
				return;
			}
			DrawLabel(LayerId + 8, SegText, FVector2D(CurX, HeaderTextY), HeaderFont, Col);
			CurX += MeasureText(SegText, HeaderFont).X + 14.0f;
		};

		const TCHAR* TfName = Timeframe == EERStockTimeframe::Min1 ? TEXT("1分") : (Timeframe == EERStockTimeframe::Min15 ? TEXT("15分") : TEXT("日线"));
		AppendSegment(FString::Printf(TEXT("%s %s"), TfName, *FocusCandle.TimeLabel), GoldCol);
		AppendSegment(FString::Printf(TEXT("开 %.2f"), FocusCandle.Open), TextMain);
		AppendSegment(FString::Printf(TEXT("高 %.2f"), FocusCandle.High), BullCol);
		AppendSegment(FString::Printf(TEXT("低 %.2f"), FocusCandle.Low), BearCol);
		AppendSegment(FString::Printf(TEXT("收 %.2f"), FocusCandle.Close), BarCol);
		AppendSegment(FString::Printf(TEXT("涨跌 %+.2f%%"), BarPct), BarCol);
		AppendSegment(FString::Printf(TEXT("量 %s"), *FERStockCompanyData::FormatVolume(FocusCandle.Volume)), TextDim);
		AppendSegment(FString::Printf(TEXT("5日 %.2f"), VMa5), Ma5Col);
		AppendSegment(FString::Printf(TEXT("10日 %.2f"), VMa10), Ma10Col);
		AppendSegment(FString::Printf(TEXT("20日 %.2f"), VMa20), Ma20Col);

		return LayerId + 9;
	}

private:
	TArray<FERStockCandle> Candles;
	double CurrentPrice = 0.0;
	double PrevClose = 0.0;
	EERStockTimeframe Timeframe = EERStockTimeframe::Min1;
	FString StockName;
	FString StockCode;

	int32 VisibleCount = 56;
	bool bMouseInside = false;
	FVector2D MouseLocalPos = FVector2D::ZeroVector;
};

// ============================================================
// UERStockChartWidget
// ============================================================

TSharedRef<SWidget> UERStockChartWidget::RebuildWidget()
{
	MyLeaf = SNew(SERStockChartLeaf)
		.CurrentPrice(CachedCurrentPrice)
		.PrevClose(CachedPrevClose)
		.Timeframe(CachedTimeframe);
	MyLeaf->UpdateData(CachedCandles, CachedCurrentPrice, CachedPrevClose, CachedTimeframe, CachedStockName, CachedStockCode);
	return MyLeaf.ToSharedRef();
}

void UERStockChartWidget::SetChartData(
	const TArray<FERStockCandle>& InCandles,
	double InCurrentPrice,
	double InPrevClose,
	EERStockTimeframe InTimeframe,
	const FString& InStockName,
	const FString& InStockCode)
{
	CachedCandles = InCandles;
	CachedCurrentPrice = InCurrentPrice;
	CachedPrevClose = InPrevClose;
	CachedTimeframe = InTimeframe;
	CachedStockName = InStockName;
	CachedStockCode = InStockCode;
	if (MyLeaf.IsValid())
	{
		MyLeaf->UpdateData(CachedCandles, CachedCurrentPrice, CachedPrevClose, CachedTimeframe, CachedStockName, CachedStockCode);
	}
}

void UERStockChartWidget::SynchronizeProperties()
{
	Super::SynchronizeProperties();
	if (MyLeaf.IsValid())
	{
		MyLeaf->UpdateData(CachedCandles, CachedCurrentPrice, CachedPrevClose, CachedTimeframe, CachedStockName, CachedStockCode);
	}
}

void UERStockChartWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	MyLeaf.Reset();
}

// ============================================================
// SERStockSparklineLeaf & UERStockSparklineWidget
// ============================================================

class SERStockSparklineLeaf : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SERStockSparklineLeaf)
		: _PrevClose(0.0)
		, _bIsUp(true)
	{}
		SLATE_ARGUMENT(double, PrevClose)
		SLATE_ARGUMENT(bool, bIsUp)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		PrevClose = InArgs._PrevClose;
		bIsUp = InArgs._bIsUp;
	}

	void UpdateData(const TArray<double>& InCloses, double InPrevClose, bool bInIsUp)
	{
		Closes = InCloses;
		PrevClose = InPrevClose;
		bIsUp = bInIsUp;
		Invalidate(EInvalidateWidgetReason::Paint);
	}

	virtual FVector2D ComputeDesiredSize(float) const override
	{
		return FVector2D(180.0f, 44.0f);
	}

	virtual int32 OnPaint(
		const FPaintArgs& Args,
		const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled) const override
	{
		const FVector2D Size = AllottedGeometry.GetLocalSize();
		if (Size.X < 20.0f || Size.Y < 12.0f || Closes.Num() < 2)
		{
			return LayerId;
		}

		const FLinearColor LineCol = bIsUp
			? FLinearColor(0.84f, 0.06f, 0.05f, 1.0f)
			: FLinearColor(0.02f, 0.52f, 0.24f, 1.0f);
		const FLinearColor BaseLineCol(0.92f, 0.92f, 0.90f, 0.25f);

		double MinVal = PrevClose > 0.0 ? PrevClose : Closes[0];
		double MaxVal = MinVal;
		for (double V : Closes)
		{
			MinVal = FMath::Min(MinVal, V);
			MaxVal = FMath::Max(MaxVal, V);
		}
		const double Span = FMath::Max(0.02, MaxVal - MinVal);
		const float PadY = 4.0f;
		const float DrawH = FMath::Max(4.0f, Size.Y - PadY * 2.0f);

		auto ValToY = [&](double V) -> float
		{
			const float T = static_cast<float>((V - MinVal) / Span);
			return (Size.Y - PadY) - FMath::Clamp(T, 0.0f, 1.0f) * DrawH;
		};

		if (PrevClose > 0.0)
		{
			const float BaseY = ValToY(PrevClose);
			DrawDashedLine(OutDrawElements, LayerId, AllottedGeometry, FVector2D(0.0f, BaseY), FVector2D(Size.X, BaseY), 4.0f, 3.0f, BaseLineCol, 1.0f);
		}

		TArray<FVector2D> Pts;
		Pts.Reserve(Closes.Num());
		for (int32 i = 0; i < Closes.Num(); ++i)
		{
			const float X = (static_cast<float>(i) / static_cast<float>(Closes.Num() - 1)) * (Size.X - 4.0f);
			Pts.Add(FVector2D(X, ValToY(Closes[i])));
		}
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), Pts, ESlateDrawEffect::None, LineCol, true, 1.75f);

		const FVector2D LastPt = Pts.Last();
		DrawSolidRect(OutDrawElements, LayerId + 2, AllottedGeometry, LastPt - FVector2D(2.5f, 2.5f), FVector2D(5.0f, 5.0f), LineCol);

		return LayerId + 3;
	}

private:
	TArray<double> Closes;
	double PrevClose = 0.0;
	bool bIsUp = true;
};

TSharedRef<SWidget> UERStockSparklineWidget::RebuildWidget()
{
	MyLeaf = SNew(SERStockSparklineLeaf)
		.PrevClose(CachedPrevClose)
		.bIsUp(bCachedIsUp);
	MyLeaf->UpdateData(CachedCloses, CachedPrevClose, bCachedIsUp);
	return MyLeaf.ToSharedRef();
}

void UERStockSparklineWidget::SetSparkData(const TArray<FERStockCandle>& InCandles, double InPrevClose, bool bInIsUp)
{
	const int32 TakeCount = FMath::Min(32, InCandles.Num());
	const int32 StartIdx = FMath::Max(0, InCandles.Num() - TakeCount);
	CachedCloses.Reset(TakeCount);
	for (int32 i = StartIdx; i < InCandles.Num(); ++i)
	{
		CachedCloses.Add(InCandles[i].Close);
	}
	CachedPrevClose = InPrevClose;
	bCachedIsUp = bInIsUp;
	if (MyLeaf.IsValid())
	{
		MyLeaf->UpdateData(CachedCloses, CachedPrevClose, bCachedIsUp);
	}
}

void UERStockSparklineWidget::SynchronizeProperties()
{
	Super::SynchronizeProperties();
	if (MyLeaf.IsValid())
	{
		MyLeaf->UpdateData(CachedCloses, CachedPrevClose, bCachedIsUp);
	}
}

void UERStockSparklineWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	MyLeaf.Reset();
}
