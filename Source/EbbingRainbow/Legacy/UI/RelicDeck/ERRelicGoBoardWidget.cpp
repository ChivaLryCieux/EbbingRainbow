// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/UI/RelicDeck/ERRelicGoBoardWidget.h"

#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "Legacy/RelicDeck/RelicGoBoard.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "UI/Common/ERUIStatics.h"
#include "Widgets/SLeafWidget.h"

namespace
{
	const FSlateBrush* GetGoWhiteBrush()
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

	void DrawRect(
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FGeometry& Geo,
		const FVector2D& Pos,
		const FVector2D& Size,
		const FLinearColor& Color)
	{
		if (Size.X <= 0.1f || Size.Y <= 0.1f || Color.A <= 0.001f) { return; }
		if (const FSlateBrush* Brush = GetGoWhiteBrush())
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

	void DrawRounded(
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FGeometry& Geo,
		const FVector2D& Pos,
		const FVector2D& Size,
		float Radius,
		const FLinearColor& Fill,
		float OutlineWidth = 0.0f,
		const FLinearColor& Outline = FLinearColor::Transparent)
	{
		if (Size.X <= 0.1f || Size.Y <= 0.1f) { return; }
		const FSlateBrush Brush = ERUI::RoundedBrush(Radius, Fill, OutlineWidth, Outline);
		FSlateDrawElement::MakeBox(
			OutDrawElements,
			LayerId,
			Geo.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)),
			&Brush,
			ESlateDrawEffect::None,
			FLinearColor::White);
	}

	void DrawOutlineBox(
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FGeometry& Geo,
		const FVector2D& Pos,
		const FVector2D& Size,
		const FLinearColor& Color,
		float Thickness)
	{
		const FPaintGeometry PaintGeo = Geo.ToPaintGeometry();
		TArray<FVector2D> Pts = {
			Pos,
			FVector2D(Pos.X + Size.X, Pos.Y),
			FVector2D(Pos.X + Size.X, Pos.Y + Size.Y),
			FVector2D(Pos.X, Pos.Y + Size.Y),
			Pos
		};
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, PaintGeo, Pts, ESlateDrawEffect::None, Color, true, Thickness);
	}

	void DrawGoDashedLine(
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
		if (TotalLen <= 1.0f || Color.A <= 0.001f) { return; }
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

	void DrawGoDashedRect(
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FGeometry& Geo,
		const FVector2D& Pos,
		const FVector2D& Size,
		const FLinearColor& Color,
		float Thickness)
	{
		const FVector2D TR(Pos.X + Size.X, Pos.Y);
		const FVector2D BR(Pos.X + Size.X, Pos.Y + Size.Y);
		const FVector2D BL(Pos.X, Pos.Y + Size.Y);
		DrawGoDashedLine(OutDrawElements, LayerId, Geo, Pos, TR, 6.0f, 4.0f, Color, Thickness);
		DrawGoDashedLine(OutDrawElements, LayerId, Geo, TR, BR, 6.0f, 4.0f, Color, Thickness);
		DrawGoDashedLine(OutDrawElements, LayerId, Geo, BR, BL, 6.0f, 4.0f, Color, Thickness);
		DrawGoDashedLine(OutDrawElements, LayerId, Geo, BL, Pos, 6.0f, 4.0f, Color, Thickness);
	}

	struct FGoBoardLayoutMetrics
	{
		FVector2D TopLeft = FVector2D::ZeroVector;
		float OuterSize = 0.0f;
		FVector2D GridOrigin = FVector2D::ZeroVector;
		float GridSpan = 0.0f;
		float Step = 0.0f;
		float TopPillarY = 0.0f;
		float BottomPillarY = 0.0f;
		bool bValid = false;

		FVector2D CellCenter(int32 X, int32 Y) const
		{
			return GridOrigin + FVector2D(static_cast<float>(X) * Step, static_cast<float>(Y) * Step);
		}
	};

	FGoBoardLayoutMetrics ComputeLayout(const FVector2D& Size)
	{
		FGoBoardLayoutMetrics M;
		constexpr float TopPillarAreaH = 44.0f;
		constexpr float BottomPillarAreaH = 44.0f;
		constexpr float PadX = 16.0f;
		constexpr float PadMid = 10.0f;

		const float AvailW = Size.X - PadX * 2.0f;
		const float AvailH = Size.Y - TopPillarAreaH - BottomPillarAreaH - PadMid * 2.0f;
		if (AvailW < 120.0f || AvailH < 120.0f)
		{
			return M;
		}

		M.OuterSize = FMath::Min(AvailW, AvailH);
		M.TopLeft = FVector2D((Size.X - M.OuterSize) * 0.5f, TopPillarAreaH + PadMid);
		M.TopPillarY = 4.0f;
		M.BottomPillarY = M.TopLeft.Y + M.OuterSize + 8.0f;

		const float InnerMargin = FMath::Clamp(M.OuterSize * 0.095f, 24.0f, 38.0f);
		M.GridSpan = FMath::Max(40.0f, M.OuterSize - InnerMargin * 2.0f);
		M.Step = M.GridSpan / 8.0f;
		M.GridOrigin = M.TopLeft + FVector2D(InnerMargin, InnerMargin);
		M.bValid = true;
		return M;
	}

	void GatherLocalGroupFromSnapshot(
		const FRelicGoBoardSnapshot& Snap,
		const FIntPoint& Start,
		TArray<FIntPoint>& OutGroupCells,
		TArray<FIntPoint>& OutLiberties)
	{
		OutGroupCells.Reset();
		OutLiberties.Reset();
		if (!FRelicGoBoard::IsInBounds(Start)) { return; }

		const ERelicGoCell StartCell = Snap.Cells[FRelicGoBoard::ToIndex(Start.X, Start.Y)];
		const ERelicGoTeam Team = FRelicGoBoard::GetTeam(StartCell);
		if (Team == ERelicGoTeam::None) { return; }

		constexpr int32 DX[4] = { 1, -1, 0, 0 };
		constexpr int32 DY[4] = { 0, 0, 1, -1 };

		TSet<int32> Visited;
		TSet<int32> LibSet;
		TArray<FIntPoint> Queue;
		Queue.Add(Start);
		Visited.Add(FRelicGoBoard::ToIndex(Start.X, Start.Y));

		for (int32 Head = 0; Head < Queue.Num(); ++Head)
		{
			const FIntPoint P = Queue[Head];
			OutGroupCells.Add(P);

			for (int32 d = 0; d < 4; ++d)
			{
				const int32 NX = P.X + DX[d];
				const int32 NY = P.Y + DY[d];
				if (!FRelicGoBoard::IsInBounds(NX, NY)) { continue; }
				const int32 NIdx = FRelicGoBoard::ToIndex(NX, NY);
				const ERelicGoCell NC = Snap.Cells[NIdx];
				if (NC == ERelicGoCell::Empty)
				{
					if (!LibSet.Contains(NIdx))
					{
						LibSet.Add(NIdx);
						OutLiberties.Add(FIntPoint(NX, NY));
					}
				}
				else if (!Visited.Contains(NIdx) && FRelicGoBoard::GetTeam(NC) == Team)
				{
					Visited.Add(NIdx);
					Queue.Add(FIntPoint(NX, NY));
				}
			}
		}
	}
}

class SERRelicGoBoardLeaf : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SERRelicGoBoardLeaf) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&) {}

	void UpdateState(
		const FRelicGoBoardSnapshot& InBoard,
		const TArray<FRelicPillarState>& InPlayerPillars,
		const TArray<FRelicPillarState>& InEnemyPillars,
		const FRelicGoBoardOverlayState& InOverlay)
	{
		Board = InBoard;
		PlayerPillars = InPlayerPillars;
		EnemyPillars = InEnemyPillars;
		Overlay = InOverlay;
		Invalidate(EInvalidateWidgetReason::Paint);
	}

	void RequestRepaint()
	{
		Invalidate(EInvalidateWidgetReason::Paint);
	}

	FOnRelicBoardCellClicked OnCellClicked;
	FOnRelicBoardQuadrantClicked OnQuadrantClicked;
	FOnRelicBoardSkipAnim OnSkipAnimClicked;

	virtual FVector2D ComputeDesiredSize(float) const override
	{
		return FVector2D(520.0f, 520.0f);
	}

	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
	{
		bMouseInside = true;
		MouseLocalPos = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
		UpdateHoveredTarget(MyGeometry.GetLocalSize());
		Invalidate(EInvalidateWidgetReason::Paint);
		return FReply::Handled();
	}

	virtual void OnMouseLeave(const FPointerEvent&) override
	{
		bMouseInside = false;
		HoveredCell = FIntPoint(-1, -1);
		HoveredQuadrant = -1;
		Invalidate(EInvalidateWidgetReason::Paint);
	}

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
	{
		if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
		{
			return FReply::Unhandled();
		}

		if (Overlay.bIsAnimating || Overlay.bGhostPreviewActive)
		{
			OnSkipAnimClicked.ExecuteIfBound();
			return FReply::Handled();
		}

		MouseLocalPos = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
		UpdateHoveredTarget(MyGeometry.GetLocalSize());

		if (!Overlay.bCanClickBoard)
		{
			return FReply::Handled();
		}

		if (Overlay.ActiveTargetMode == ERelicTargetMode::Cell && FRelicGoBoard::IsInBounds(HoveredCell))
		{
			OnCellClicked.ExecuteIfBound(HoveredCell);
			return FReply::Handled();
		}
		if (Overlay.ActiveTargetMode == ERelicTargetMode::Quadrant && HoveredQuadrant >= 0 && HoveredQuadrant <= 3)
		{
			OnQuadrantClicked.ExecuteIfBound(HoveredQuadrant);
			return FReply::Handled();
		}

		return FReply::Handled();
	}

	virtual int32 OnPaint(
		const FPaintArgs&,
		const FGeometry& AllottedGeometry,
		const FSlateRect&,
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FWidgetStyle&,
		bool) const override
	{
		const FVector2D Size = AllottedGeometry.GetLocalSize();
		const FGoBoardLayoutMetrics L = ComputeLayout(Size);
		if (!L.bValid)
		{
			return LayerId;
		}

		const FLinearColor ColBg(0.008f, 0.010f, 0.015f, 0.96f);
		const FLinearColor ColBoardPlate(0.014f, 0.017f, 0.024f, 0.98f);
		const FLinearColor ColQuadFill(0.022f, 0.026f, 0.036f, 0.88f);
		const FLinearColor ColGrid(0.92f, 0.92f, 0.90f, 0.22f);
		const FLinearColor ColAxisMid(0.92f, 0.92f, 0.90f, 0.10f);
		const FLinearColor ColBone(0.94f, 0.94f, 0.92f, 1.0f);
		const FLinearColor ColDim(0.86f, 0.88f, 0.90f, 0.56f);
		const FLinearColor ColCrimson(0.90f, 0.18f, 0.15f, 1.0f);
		const FLinearColor ColCyan(0.10f, 0.64f, 0.94f, 1.0f);
		const FLinearColor ColGold(0.96f, 0.62f, 0.08f, 1.0f);
		const FLinearColor ColGreen(0.16f, 0.82f, 0.44f, 1.0f);

		const bool bHasFontMeasure = FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer();
		const FSlateFontInfo SmallFont = ERUI::FontRegular(10, 20);
		const FSlateFontInfo BoldSmallFont = ERUI::FontBold(11, 20);
		const FSlateFontInfo StoneNumFont = ERUI::FontBold(13, 10);

		auto MeasureText = [&](const FString& Str, const FSlateFontInfo& Font) -> FVector2D
		{
			if (bHasFontMeasure)
			{
				return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Str, Font);
			}
			return FVector2D(Str.Len() * 7.0f, 13.0f);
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

		const double TimeSec = FPlatformTime::Seconds();
		const float Pulse01 = 0.5f + 0.5f * FMath::Sin(static_cast<float>(TimeSec * 4.2));

		// 1. 整体容器底板
		DrawRect(OutDrawElements, LayerId, AllottedGeometry, FVector2D::ZeroVector, Size, ColBg);

		// 2. 顶部敌方命柱 + 底部我方命柱
		auto DrawPillarRow = [&](const TArray<FRelicPillarState>& Pillars, float StartY, bool bIsEnemyRow)
		{
			if (Pillars.Num() == 0) { return; }
			const float CardW = FMath::Clamp((Size.X - 48.0f) / static_cast<float>(FMath::Max(3, Pillars.Num())), 72.0f, 152.0f);
			const float Gap = 10.0f;
			const float TotalW = CardW * Pillars.Num() + Gap * (Pillars.Num() - 1);
			float CurX = (Size.X - TotalW) * 0.5f;

			for (const FRelicPillarState& P : Pillars)
			{
				const bool bIntact = P.IsIntact();
				const FLinearColor Accent = !bIntact
					? FLinearColor(0.32f, 0.34f, 0.38f, 0.65f)
					: (bIsEnemyRow ? (P.bOnBoard ? ColGold : ColCrimson) : ColGreen);
				const FLinearColor Fill = bIntact
					? FLinearColor(0.018f, 0.022f, 0.030f, 0.96f)
					: FLinearColor(0.012f, 0.013f, 0.016f, 0.85f);

				DrawRounded(OutDrawElements, LayerId + 1, AllottedGeometry,
					FVector2D(CurX, StartY), FVector2D(CardW, 38.0f), 2.0f, Fill,
					bIntact ? 1.25f : 1.0f, FLinearColor(Accent.R, Accent.G, Accent.B, bIntact ? 0.72f : 0.32f));

				const FString Title = P.bOnBoard
					? FString::Printf(TEXT("盘内命柱 %s"), *RelicDeckCatalog::FormatCoord(P.BoardPos))
					: FString::Printf(TEXT("%s命柱 #%d"), bIsEnemyRow ? TEXT("外围") : TEXT("己方"), P.PillarIndex + 1);
				DrawLabel(LayerId + 2, Title, FVector2D(CurX + 8.0f, StartY + 4.0f), SmallFont, bIntact ? ColBone : ColDim);

				const FString HPText = bIntact
					? FString::Printf(TEXT("%d/%d"), P.HP, P.MaxHP)
					: TEXT("碎裂");
				const FVector2D HPSize = MeasureText(HPText, BoldSmallFont);
				DrawLabel(LayerId + 2, HPText, FVector2D(CurX + CardW - HPSize.X - 8.0f, StartY + 4.0f), BoldSmallFont, Accent);

				const float BarW = CardW - 16.0f;
				const float Frac = (P.MaxHP > 0 && bIntact) ? FMath::Clamp(static_cast<float>(P.HP) / static_cast<float>(P.MaxHP), 0.0f, 1.0f) : 0.0f;
				DrawRect(OutDrawElements, LayerId + 2, AllottedGeometry, FVector2D(CurX + 8.0f, StartY + 25.0f), FVector2D(BarW, 6.0f), FLinearColor(0.10f, 0.12f, 0.16f, 0.9f));
				if (Frac > 0.0f)
				{
					DrawRect(OutDrawElements, LayerId + 3, AllottedGeometry, FVector2D(CurX + 8.0f, StartY + 25.0f), FVector2D(BarW * Frac, 6.0f), Accent);
				}

				CurX += CardW + Gap;
			}
		};

		DrawPillarRow(EnemyPillars, L.TopPillarY, true);
		DrawPillarRow(PlayerPillars, L.BottomPillarY, false);

		// 3. 棋盘底板与四个 4x4 象限分区底色
		DrawRounded(OutDrawElements, LayerId + 1, AllottedGeometry,
			L.TopLeft, FVector2D(L.OuterSize, L.OuterSize), 2.0f, ColBoardPlate, 1.5f, FLinearColor(0.92f, 0.92f, 0.90f, 0.24f));

		auto GetQuadVisualRect = [&](int32 QIdx, FVector2D& OutPos, FVector2D& OutSize)
		{
			int32 MinX = 0, MinY = 0;
			FRelicGoBoard::GetQuadrantBounds(QIdx, MinX, MinY);
			const float Pad = L.Step * 0.44f;
			const FVector2D TL = L.CellCenter(MinX, MinY) - FVector2D(Pad, Pad);
			const FVector2D BR = L.CellCenter(MinX + 3, MinY + 3) + FVector2D(Pad, Pad);
			OutPos = TL;
			OutSize = BR - TL;
		};

		for (int32 Q = 0; Q < 4; ++Q)
		{
			FVector2D QPos, QSize;
			GetQuadVisualRect(Q, QPos, QSize);
			DrawRect(OutDrawElements, LayerId + 2, AllottedGeometry, QPos, QSize, ColQuadFill);

			// 象限选区悬停高亮或演播象限高亮
			const bool bHoverQuad = Overlay.bCanClickBoard && Overlay.ActiveTargetMode == ERelicTargetMode::Quadrant && HoveredQuadrant == Q;
			const bool bAnimQuad = Overlay.AnimHighlightQuadrant == Q;
			if (bHoverQuad)
			{
				DrawRect(OutDrawElements, LayerId + 3, AllottedGeometry, QPos, QSize, FLinearColor(ColGold.R, ColGold.G, ColGold.B, 0.16f));
				DrawOutlineBox(OutDrawElements, LayerId + 4, AllottedGeometry, QPos, QSize, ColGold, 2.0f);
			}
			else if (bAnimQuad)
			{
				DrawRect(OutDrawElements, LayerId + 3, AllottedGeometry, QPos, QSize, FLinearColor(ColCyan.R, ColCyan.G, ColCyan.B, 0.18f));
				DrawOutlineBox(OutDrawElements, LayerId + 4, AllottedGeometry, QPos, QSize, ColCyan, 2.0f);
			}

			// 敌方意图象限虚线红框预告
			if (Overlay.EnemyIntentQuadrant == Q)
			{
				DrawGoDashedRect(OutDrawElements, LayerId + 4, AllottedGeometry,
					QPos + FVector2D(2.0f, 2.0f), QSize - FVector2D(4.0f, 4.0f),
					FLinearColor(ColCrimson.R, ColCrimson.G, ColCrimson.B, 0.78f), 1.6f);
			}
		}

		// 4. 9x9 网格线、坐标刻度与星位
		const FPaintGeometry PaintGeo = AllottedGeometry.ToPaintGeometry();
		for (int32 i = 0; i < 9; ++i)
		{
			const float X = L.GridOrigin.X + static_cast<float>(i) * L.Step;
			const float Y = L.GridOrigin.Y + static_cast<float>(i) * L.Step;
			const bool bCenterAxis = (i == 4);
			const FLinearColor LineCol = bCenterAxis ? FLinearColor(0.92f, 0.92f, 0.90f, 0.36f) : ColGrid;
			const float LineW = bCenterAxis ? 1.35f : 1.0f;

			TArray<FVector2D> VLine = { FVector2D(X, L.GridOrigin.Y), FVector2D(X, L.GridOrigin.Y + L.GridSpan) };
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 3, PaintGeo, VLine, ESlateDrawEffect::None, LineCol, false, LineW);

			TArray<FVector2D> HLine = { FVector2D(L.GridOrigin.X, Y), FVector2D(L.GridOrigin.X + L.GridSpan, Y) };
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 3, PaintGeo, HLine, ESlateDrawEffect::None, LineCol, false, LineW);

			const FString ColStr = FString::Printf(TEXT("%c"), static_cast<TCHAR>(TEXT('A') + i));
			const FVector2D ColTS = MeasureText(ColStr, SmallFont);
			DrawLabel(LayerId + 3, ColStr, FVector2D(X - ColTS.X * 0.5f, L.TopLeft.Y + 4.0f), SmallFont, bCenterAxis ? ColGold : ColDim);

			const FString RowStr = FString::Printf(TEXT("%d"), i + 1);
			const FVector2D RowTS = MeasureText(RowStr, SmallFont);
			DrawLabel(LayerId + 3, RowStr, FVector2D(L.TopLeft.X + 6.0f, Y - RowTS.Y * 0.5f), SmallFont, bCenterAxis ? ColGold : ColDim);
		}

		// 星位与天元标记
		const FIntPoint StarPts[5] = { {2,2}, {6,2}, {2,6}, {6,6}, {4,4} };
		for (const FIntPoint& SP : StarPts)
		{
			const FVector2D C = L.CellCenter(SP.X, SP.Y);
			const float R = (SP.X == 4 && SP.Y == 4) ? 4.0f : 2.8f;
			DrawRounded(OutDrawElements, LayerId + 4, AllottedGeometry,
				C - FVector2D(R, R), FVector2D(R * 2.0f, R * 2.0f), R,
				(SP.X == 4 && SP.Y == 4) ? ColGold : FLinearColor(0.92f, 0.92f, 0.90f, 0.55f));
		}

		// 5. 若悬停在已有棋子/命柱上，提前计算该连通块及其全部气眼
		TSet<int32> HoverGroupIdxSet;
		TSet<int32> HoverLibIdxSet;
		int32 HoverGroupSize = 0;
		int32 HoverGroupLibs = 0;
		if (bMouseInside && FRelicGoBoard::IsInBounds(HoveredCell))
		{
			const int32 HIdx = FRelicGoBoard::ToIndex(HoveredCell.X, HoveredCell.Y);
			if (Board.Cells.IsValidIndex(HIdx) && Board.Cells[HIdx] != ERelicGoCell::Empty)
			{
				TArray<FIntPoint> GCells, GLibs;
				GatherLocalGroupFromSnapshot(Board, HoveredCell, GCells, GLibs);
				HoverGroupSize = GCells.Num();
				HoverGroupLibs = GLibs.Num();
				for (const FIntPoint& P : GCells) { HoverGroupIdxSet.Add(FRelicGoBoard::ToIndex(P.X, P.Y)); }
				for (const FIntPoint& P : GLibs) { HoverLibIdxSet.Add(FRelicGoBoard::ToIndex(P.X, P.Y)); }
			}
		}

		// 6. 合法目标提示微点（选点模式下）
		if (Overlay.bCanClickBoard && Overlay.ActiveTargetMode == ERelicTargetMode::Cell)
		{
			for (const int32 ValidIdx : Overlay.ValidTargetCellIndices)
			{
				const int32 VX = ValidIdx % 9;
				const int32 VY = ValidIdx / 9;
				const FVector2D C = L.CellCenter(VX, VY);
				DrawRounded(OutDrawElements, LayerId + 4, AllottedGeometry,
					C - FVector2D(2.5f, 2.5f), FVector2D(5.0f, 5.0f), 2.5f,
					FLinearColor(ColGold.R, ColGold.G, ColGold.B, 0.30f));
			}
		}

		// 7. 叫吃（仅剩 1 口气）气眼菱形/脉冲标记
		for (const FIntPoint& Eye : Board.AtariEyes)
		{
			const FVector2D C = L.CellCenter(Eye.X, Eye.Y);
			const float Sz = L.Step * (0.26f + 0.06f * Pulse01);
			const FLinearColor EyeCol(0.98f, 0.34f, 0.16f, 0.55f + 0.40f * Pulse01);
			const FPaintGeometry PGeo = AllottedGeometry.ToPaintGeometry();
			TArray<FVector2D> Diamond = {
				C + FVector2D(0.0f, -Sz),
				C + FVector2D(Sz, 0.0f),
				C + FVector2D(0.0f, Sz),
				C + FVector2D(-Sz, 0.0f),
				C + FVector2D(0.0f, -Sz)
			};
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 5, PGeo, Diamond, ESlateDrawEffect::None, EyeCol, true, 1.8f);
		}

		// 悬停连通块的气眼高亮
		for (const int32 LibIdx : HoverLibIdxSet)
		{
			const FVector2D C = L.CellCenter(LibIdx % 9, LibIdx / 9);
			const float R = L.Step * 0.18f;
			DrawRounded(OutDrawElements, LayerId + 6, AllottedGeometry,
				C - FVector2D(R, R), FVector2D(R * 2.0f, R * 2.0f), R,
				FLinearColor(ColCyan.R, ColCyan.G, ColCyan.B, 0.25f), 1.6f, ColCyan);
		}

		// 8. 绘制棋子与盘内命柱
		const float StoneR = L.Step * 0.40f;
		for (int32 Y = 0; Y < 9; ++Y)
		{
			for (int32 X = 0; X < 9; ++X)
			{
				const int32 Idx = FRelicGoBoard::ToIndex(X, Y);
				if (!Board.Cells.IsValidIndex(Idx)) { continue; }
				const ERelicGoCell Cell = Board.Cells[Idx];
				if (Cell == ERelicGoCell::Empty) { continue; }

				const FVector2D C = L.CellCenter(X, Y);
				const int32 Libs = Board.CellLiberties.IsValidIndex(Idx) ? Board.CellLiberties[Idx] : 0;
				const bool bInAtari = (Libs == 1);
				const bool bInHoverGroup = HoverGroupIdxSet.Contains(Idx);
				const float GhostAlpha = Overlay.bGhostPreviewActive ? 0.48f : 1.0f;

				if (Cell == ERelicGoCell::White)
				{
					const FLinearColor FillCol = Overlay.bGhostPreviewActive
						? FLinearColor(0.76f, 0.92f, 1.00f, GhostAlpha)
						: ColBone;
					const FLinearColor RimCol = Overlay.bGhostPreviewActive
						? ColCyan
						: FLinearColor(0.22f, 0.25f, 0.30f, 0.95f);
					DrawRounded(OutDrawElements, LayerId + 6, AllottedGeometry,
						C - FVector2D(StoneR, StoneR), FVector2D(StoneR * 2.0f, StoneR * 2.0f), StoneR,
						FillCol, 1.5f, RimCol);
					// 轻微立体高光点
					const float SpecR = StoneR * 0.22f;
					DrawRounded(OutDrawElements, LayerId + 7, AllottedGeometry,
						C - FVector2D(StoneR * 0.42f, StoneR * 0.42f), FVector2D(SpecR * 2.0f, SpecR * 2.0f), SpecR,
						FLinearColor(1.0f, 1.0f, 1.0f, 0.65f * GhostAlpha));
				}
				else if (Cell == ERelicGoCell::Black)
				{
					const FLinearColor FillCol = Overlay.bGhostPreviewActive
						? FLinearColor(0.20f, 0.26f, 0.48f, GhostAlpha)
						: FLinearColor(0.028f, 0.032f, 0.042f, 1.0f);
					const FLinearColor RimCol = Overlay.bGhostPreviewActive
						? ColCyan
						: FLinearColor(0.68f, 0.72f, 0.78f, 0.92f);
					DrawRounded(OutDrawElements, LayerId + 6, AllottedGeometry,
						C - FVector2D(StoneR, StoneR), FVector2D(StoneR * 2.0f, StoneR * 2.0f), StoneR,
						FillCol, 1.6f, RimCol);
				}
				else if (Cell == ERelicGoCell::EnemyPillar)
				{
					const float PR = L.Step * 0.43f;
					DrawRounded(OutDrawElements, LayerId + 6, AllottedGeometry,
						C - FVector2D(PR, PR), FVector2D(PR * 2.0f, PR * 2.0f), 3.0f,
						FLinearColor(0.14f, 0.03f, 0.04f, 0.98f * GhostAlpha), 2.2f, ColCrimson);

					// 查找对应盘内命柱当前剩余 HP
					int32 PillarHP = 0;
					for (const FRelicPillarState& P : EnemyPillars)
					{
						if (P.bOnBoard && P.BoardPos == FIntPoint(X, Y))
						{
							PillarHP = P.HP;
							break;
						}
					}
					const FString HPStr = FString::Printf(TEXT("%d"), PillarHP);
					const FVector2D HPTS = MeasureText(HPStr, StoneNumFont);
					DrawLabel(LayerId + 7, HPStr, C - HPTS * 0.5f, StoneNumFont, ColBone);
				}

				// 仅剩 1 气叫吃警示圈
				if (bInAtari)
				{
					const float WarnR = StoneR + 3.5f;
					DrawRounded(OutDrawElements, LayerId + 8, AllottedGeometry,
						C - FVector2D(WarnR, WarnR), FVector2D(WarnR * 2.0f, WarnR * 2.0f), WarnR,
						FLinearColor::Transparent, 1.8f, FLinearColor(ColGold.R, ColGold.G, ColGold.B, 0.45f + 0.50f * Pulse01));
				}

				// 悬停连通块外轮廓高亮
				if (bInHoverGroup)
				{
					const float RingR = StoneR + 2.5f;
					DrawRounded(OutDrawElements, LayerId + 8, AllottedGeometry,
						C - FVector2D(RingR, RingR), FVector2D(RingR * 2.0f, RingR * 2.0f), RingR,
						FLinearColor::Transparent, 1.8f, ColCyan);
				}
			}
		}

		// 9. 敌方意图坐标红框预告
		if (FRelicGoBoard::IsInBounds(Overlay.EnemyIntentCell))
		{
			const FVector2D C = L.CellCenter(Overlay.EnemyIntentCell.X, Overlay.EnemyIntentCell.Y);
			const float BoxR = L.Step * 0.46f;
			DrawGoDashedRect(OutDrawElements, LayerId + 9, AllottedGeometry,
				C - FVector2D(BoxR, BoxR), FVector2D(BoxR * 2.0f, BoxR * 2.0f),
				FLinearColor(ColCrimson.R, ColCrimson.G, ColCrimson.B, 0.85f), 1.8f);
		}

		// 10. 演播高亮格子
		if (Overlay.AnimHighlightCells.Num() > 0)
		{
			FLinearColor AnimCol = ColCyan;
			if (Overlay.AnimStepKind == ERelicAnimStepKind::FlipStones || Overlay.AnimStepKind == ERelicAnimStepKind::MoveStones)
			{
				AnimCol = ColGold;
			}
			else if (Overlay.AnimStepKind == ERelicAnimStepKind::CaptureStones || Overlay.AnimStepKind == ERelicAnimStepKind::PillarShatter)
			{
				AnimCol = ColCrimson;
			}

			for (const FIntPoint& HP : Overlay.AnimHighlightCells)
			{
				if (!FRelicGoBoard::IsInBounds(HP)) { continue; }
				const FVector2D C = L.CellCenter(HP.X, HP.Y);
				const float RingR = L.Step * 0.48f;
				DrawRounded(OutDrawElements, LayerId + 10, AllottedGeometry,
					C - FVector2D(RingR, RingR), FVector2D(RingR * 2.0f, RingR * 2.0f), RingR,
					FLinearColor(AnimCol.R, AnimCol.G, AnimCol.B, 0.22f), 2.2f, AnimCol);
			}
		}

		// 10b. 复盘虚影变更格位高亮
		if (Overlay.bGhostPreviewActive && Overlay.GhostDiffCells.Num() > 0)
		{
			for (const FIntPoint& DP : Overlay.GhostDiffCells)
			{
				if (!FRelicGoBoard::IsInBounds(DP)) { continue; }
				const FVector2D C = L.CellCenter(DP.X, DP.Y);
				const float RingR = L.Step * 0.48f;
				DrawRounded(OutDrawElements, LayerId + 10, AllottedGeometry,
					C - FVector2D(RingR, RingR), FVector2D(RingR * 2.0f, RingR * 2.0f), 4.0f,
					FLinearColor(ColCyan.R, ColCyan.G, ColCyan.B, 0.14f), 2.2f, ColCyan);
			}
		}

		// 11. 选点光标准星
		if (bMouseInside && Overlay.bCanClickBoard && Overlay.ActiveTargetMode == ERelicTargetMode::Cell && FRelicGoBoard::IsInBounds(HoveredCell))
		{
			const int32 HIdx = FRelicGoBoard::ToIndex(HoveredCell.X, HoveredCell.Y);
			const bool bValid = Overlay.ValidTargetCellIndices.Contains(HIdx);
			const FLinearColor CursorCol = bValid ? ColGold : ColCrimson;
			const FVector2D C = L.CellCenter(HoveredCell.X, HoveredCell.Y);
			const float CR = L.Step * 0.44f;
			DrawRounded(OutDrawElements, LayerId + 11, AllottedGeometry,
				C - FVector2D(CR, CR), FVector2D(CR * 2.0f, CR * 2.0f), CR,
				FLinearColor(CursorCol.R, CursorCol.G, CursorCol.B, 0.18f), 2.0f, CursorCol);
		}

		// 12. 棋盘左下角状态读数（气数 / 选区提示）
		FString FooterInfo;
		if (HoverGroupSize > 0)
		{
			FooterInfo = FString::Printf(TEXT("坐标 %s · 连通块 %d 子 · 剩余 %d 气"),
				*RelicDeckCatalog::FormatCoord(HoveredCell), HoverGroupSize, HoverGroupLibs);
		}
		else if (bMouseInside && Overlay.bCanClickBoard && Overlay.ActiveTargetMode == ERelicTargetMode::Quadrant && HoveredQuadrant >= 0)
		{
			FooterInfo = FString::Printf(TEXT("点击激发：%s"), *FRelicGoBoard::GetQuadrantName(HoveredQuadrant));
		}
		else if (bMouseInside && FRelicGoBoard::IsInBounds(HoveredCell))
		{
			FooterInfo = FString::Printf(TEXT("交叉点 %s（空）"), *RelicDeckCatalog::FormatCoord(HoveredCell));
		}

		if (!FooterInfo.IsEmpty())
		{
			const FVector2D FTS = MeasureText(FooterInfo, SmallFont);
			DrawRect(OutDrawElements, LayerId + 12, AllottedGeometry,
				FVector2D(L.TopLeft.X + 4.0f, L.TopLeft.Y + L.OuterSize - 22.0f),
				FVector2D(FTS.X + 12.0f, 18.0f), FLinearColor(0.01f, 0.012f, 0.018f, 0.88f));
			DrawLabel(LayerId + 13, FooterInfo, FVector2D(L.TopLeft.X + 10.0f, L.TopLeft.Y + L.OuterSize - 20.0f), SmallFont, ColBone);
		}

		// 13. 演播横幅
		if (Overlay.bIsAnimating && !Overlay.AnimBannerText.IsEmpty())
		{
			const FString Banner = FString::Printf(TEXT("%s   [点击棋盘跳过]"), *Overlay.AnimBannerText);
			const FVector2D BTS = MeasureText(Banner, BoldSmallFont);
			const float BW = FMath::Min(L.OuterSize - 12.0f, BTS.X + 20.0f);
			const float BX = L.TopLeft.X + (L.OuterSize - BW) * 0.5f;
			const float BY = L.TopLeft.Y + 4.0f;
			DrawRounded(OutDrawElements, LayerId + 14, AllottedGeometry,
				FVector2D(BX, BY), FVector2D(BW, 22.0f), 2.0f,
				FLinearColor(0.012f, 0.016f, 0.024f, 0.94f), 1.2f, ColCyan);
			DrawLabel(LayerId + 15, Banner, FVector2D(BX + 10.0f, BY + 4.0f), BoldSmallFont, ColBone);
		}

		return LayerId + 16;
	}

private:
	void UpdateHoveredTarget(const FVector2D& WidgetSize)
	{
		HoveredCell = FIntPoint(-1, -1);
		HoveredQuadrant = -1;

		const FGoBoardLayoutMetrics L = ComputeLayout(WidgetSize);
		if (!L.bValid) { return; }

		const float Margin = L.Step * 0.55f;
		if (MouseLocalPos.X < L.GridOrigin.X - Margin || MouseLocalPos.X > L.GridOrigin.X + L.GridSpan + Margin
			|| MouseLocalPos.Y < L.GridOrigin.Y - Margin || MouseLocalPos.Y > L.GridOrigin.Y + L.GridSpan + Margin)
		{
			return;
		}

		const int32 GX = FMath::Clamp(FMath::RoundToInt((MouseLocalPos.X - L.GridOrigin.X) / L.Step), 0, 8);
		const int32 GY = FMath::Clamp(FMath::RoundToInt((MouseLocalPos.Y - L.GridOrigin.Y) / L.Step), 0, 8);
		HoveredCell = FIntPoint(GX, GY);

		// 象限按连续位置归属，靠近中轴线时自然落入指针偏侧象限
		const float MidX = L.GridOrigin.X + 4.0f * L.Step;
		const float MidY = L.GridOrigin.Y + 4.0f * L.Step;
		const int32 QX = (MouseLocalPos.X >= MidX) ? 1 : 0;
		const int32 QY = (MouseLocalPos.Y >= MidY) ? 2 : 0;
		HoveredQuadrant = QX + QY;
	}

	FRelicGoBoardSnapshot Board;
	TArray<FRelicPillarState> PlayerPillars;
	TArray<FRelicPillarState> EnemyPillars;
	FRelicGoBoardOverlayState Overlay;

	bool bMouseInside = false;
	FVector2D MouseLocalPos = FVector2D::ZeroVector;
	FIntPoint HoveredCell = FIntPoint(-1, -1);
	int32 HoveredQuadrant = -1;
};

TSharedRef<SWidget> UERRelicGoBoardWidget::RebuildWidget()
{
	MyLeaf = SNew(SERRelicGoBoardLeaf);
	MyLeaf->OnCellClicked.BindLambda([this](FIntPoint Cell)
	{
		OnCellClicked.ExecuteIfBound(Cell);
	});
	MyLeaf->OnQuadrantClicked.BindLambda([this](int32 QuadIdx)
	{
		OnQuadrantClicked.ExecuteIfBound(QuadIdx);
	});
	MyLeaf->OnSkipAnimClicked.BindLambda([this]()
	{
		OnSkipAnimClicked.ExecuteIfBound();
	});
	MyLeaf->UpdateState(CachedBoard, CachedPlayerPillars, CachedEnemyPillars, CachedOverlay);
	return MyLeaf.ToSharedRef();
}

void UERRelicGoBoardWidget::SetBoardVisualState(
	const FRelicGoBoardSnapshot& InBoard,
	const TArray<FRelicPillarState>& InPlayerPillars,
	const TArray<FRelicPillarState>& InEnemyPillars,
	const FRelicGoBoardOverlayState& InOverlay)
{
	CachedBoard = InBoard;
	CachedPlayerPillars = InPlayerPillars;
	CachedEnemyPillars = InEnemyPillars;
	CachedOverlay = InOverlay;
	if (MyLeaf.IsValid())
	{
		MyLeaf->UpdateState(CachedBoard, CachedPlayerPillars, CachedEnemyPillars, CachedOverlay);
	}
}

void UERRelicGoBoardWidget::RequestRepaint()
{
	if (MyLeaf.IsValid())
	{
		MyLeaf->RequestRepaint();
	}
}

void UERRelicGoBoardWidget::SynchronizeProperties()
{
	Super::SynchronizeProperties();
	if (MyLeaf.IsValid())
	{
		MyLeaf->UpdateState(CachedBoard, CachedPlayerPillars, CachedEnemyPillars, CachedOverlay);
	}
}

void UERRelicGoBoardWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	MyLeaf.Reset();
}
