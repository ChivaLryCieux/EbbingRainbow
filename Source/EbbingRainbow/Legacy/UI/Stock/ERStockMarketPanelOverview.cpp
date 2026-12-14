// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/UI/Stock/ERStockMarketPanel.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Legacy/DroneSystem/RecycleUpgradeSubsystem.h"
#include "Engine/Texture2D.h"
#include "Legacy/Stock/StockMarketSubsystem.h"
#include "UI/Common/ERActionButton.h"
#include "Legacy/UI/Stock/ERStockChartWidget.h"
#include "UI/Common/ERUIStatics.h"
#include "UI/Common/ERUITheme.h"
#include "UI/Primitives/ERTechPrimitives.h"

#include "Legacy/UI/Stock/ERStockMarketPanelInternal.h"

using namespace ERStockPanelInternal;

UWidget* UERStockMarketPanel::BuildOverviewPage()
{
	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("OverviewPage"));

	// 1. 顶部市值总览与对比占比卡
	{
		UBorder* SummaryCard = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		SummaryCard->SetBrush(ERUI::RoundedBrush(0.0f, FLinearColor(0.012f, 0.014f, 0.020f, 0.94f), 1.0f, FLinearColor(0.92f, 0.92f, 0.90f, 0.16f)));
		SummaryCard->SetPadding(FMargin(24.0f, 18.0f));

		UVerticalBox* SumCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		UHorizontalBox* TopRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

		UVerticalBox* LeftCap = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		UTextBlock* CapLabel = ERUI::MakeText(this, INVTEXT("星区挂牌总市值"), EERTypeScale::Caption, StockDimCol, false);
		ERUI::ApplyResonantText(CapLabel, 13, true, 160, StockDimCol, FVector2D(1.0f, 1.5f), 0.8f);
		LeftCap->AddChildToVerticalBox(CapLabel);

		OverviewTotalCapText = ERUI::MakeText(this, INVTEXT("3.80 万亿"), EERTypeScale::Display, StockBoneCol, false);
		ERUI::ApplyResonantText(OverviewTotalCapText, 38, true, 80, StockBoneCol, FVector2D(2.0f, 3.0f), 0.86f);
		LeftCap->AddChildToVerticalBox(OverviewTotalCapText);
		TopRow->AddChildToHorizontalBox(LeftCap)->SetVerticalAlignment(VAlign_Center);

		UVerticalBox* RightShare = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		ShareLegendText = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Caption, StockBoneCol, false);
		ERUI::ApplyResonantText(ShareLegendText, 13, false, 60, FLinearColor(0.95f, 0.95f, 0.93f, 0.84f), FVector2D(1.0f, 1.5f), 0.8f);
		RightShare->AddChildToVerticalBox(ShareLegendText)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));

		USizeBox* BarSizer = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		BarSizer->SetHeightOverride(12.0f);
		UHorizontalBox* ShareBar = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		ShareBarSlots.Reset();
		const FLinearColor SegCols[] = {
			FLinearColor(0.05f, 0.56f, 0.94f, 0.96f),
			FLinearColor(0.92f, 0.92f, 0.90f, 0.90f),
			StockGoldCol
		};
		for (int32 i = 0; i < 3; ++i)
		{
			UImage* Seg = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			Seg->SetBrush(ERUI::WhiteBrush());
			Seg->SetColorAndOpacity(SegCols[i]);
			UHorizontalBoxSlot* SS = ShareBar->AddChildToHorizontalBox(Seg);
			SS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			ShareBarSlots.Add(SS);
		}
		BarSizer->SetContent(ShareBar);
		RightShare->AddChildToVerticalBox(BarSizer);

		{
			UHorizontalBoxSlot* RS = TopRow->AddChildToHorizontalBox(RightShare);
			RS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			RS->SetVerticalAlignment(VAlign_Center);
			RS->SetPadding(FMargin(48.0f, 0.0f, 0.0f, 0.0f));
		}

		SumCol->AddChildToVerticalBox(TopRow);
		SummaryCard->SetContent(SumCol);
		Box->AddChildToVerticalBox(SummaryCard)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
	}

	// 1.5 总裁暗箱操盘与财报预期栏 (私房钱 / 做多 / 做空 / 平仓 / 稽查度)
	{
		UBorder* TradeCard = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		TradeCard->SetBrush(ERUI::RoundedBrush(0.0f, FLinearColor(0.014f, 0.016f, 0.024f, 0.94f), 1.0f, FLinearColor(0.96f, 0.56f, 0.04f, 0.28f)));
		TradeCard->SetPadding(FMargin(22.0f, 14.0f));

		UVerticalBox* TradeCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		UHorizontalBox* TopLine = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

		UVerticalBox* InfoCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		PresidentStatsText = ERUI::MakeText(this, INVTEXT("私房钱 1000  ·  下轮市场预期估值 220  ·  稽查风险 0%"),
			EERTypeScale::Body, StockBoneCol, false);
		ERUI::ApplyResonantText(PresidentStatsText, 15, true, 40, StockBoneCol, FVector2D(1.0f, 1.5f), 0.84f);
		InfoCol->AddChildToVerticalBox(PresidentStatsText)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 4.0f));

		PresidentPositionText = ERUI::MakeText(this, INVTEXT("当前持仓：空仓（出击前可建仓做多或秘密做空虹膜基金会）"),
			EERTypeScale::Caption, StockDimCol, false);
		ERUI::ApplyResonantText(PresidentPositionText, 13, false, 30, StockDimCol, FVector2D(1.0f, 1.5f), 0.80f);
		InfoCol->AddChildToVerticalBox(PresidentPositionText);

		UHorizontalBoxSlot* InfoSlot = TopLine->AddChildToHorizontalBox(InfoCol);
		InfoSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		InfoSlot->SetVerticalAlignment(VAlign_Center);

		// 右侧操盘按钮组
		UHorizontalBox* BtnRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		OpenLongButton = UERActionButton::Make(this, INVTEXT("做多虹膜 (500)"), 14, false, false);
		OpenLongButton->SetMinSize(136.0f, 36.0f);
		OpenLongButton->SetNativeClick([this]() { OnOpenLongClicked(); });
		BtnRow->AddChildToHorizontalBox(OpenLongButton)->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));

		OpenShortButton = UERActionButton::Make(this, INVTEXT("秘密做空 (500)"), 14, false, false);
		OpenShortButton->SetMinSize(136.0f, 36.0f);
		OpenShortButton->SetNativeClick([this]() { OnOpenShortClicked(); });
		BtnRow->AddChildToHorizontalBox(OpenShortButton)->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));

		ClosePositionButton = UERActionButton::Make(this, INVTEXT("立即平仓"), 14, false, true);
		ClosePositionButton->SetMinSize(108.0f, 36.0f);
		ClosePositionButton->SetNativeClick([this]() { OnClosePositionClicked(); });
		BtnRow->AddChildToHorizontalBox(ClosePositionButton);

		TopLine->AddChildToHorizontalBox(BtnRow)->SetVerticalAlignment(VAlign_Center);
		TradeCol->AddChildToVerticalBox(TopLine);

		LastHeadlineText = ERUI::MakeText(this, INVTEXT("财报快讯：尚无本周期回收业绩记录"),
			EERTypeScale::Caption, StockGoldCol, false);
		ERUI::ApplyResonantText(LastHeadlineText, 12, false, 30, StockGoldCol, FVector2D(1.0f, 1.5f), 0.78f);
		TradeCol->AddChildToVerticalBox(LastHeadlineText)->SetPadding(FMargin(0.0f, 8.0f, 0.0f, 0.0f));

		TradeCard->SetContent(TradeCol);
		Box->AddChildToVerticalBox(TradeCard)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 14.0f));
	}

	// 2. 竞价排行榜表头
	{
		UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		auto AddHead = [&](const FText& Label, float Weight, float FixedW, EHorizontalAlignment Align)
		{
			UTextBlock* TB = ERUI::MakeText(this, Label, EERTypeScale::Caption, StockDimCol, false);
			ERUI::ApplyResonantText(TB, 13, true, 120, StockDimCol, FVector2D(1.0f, 1.5f), 0.78f);
			if (FixedW > 0.0f)
			{
				USizeBox* SB = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
				SB->SetWidthOverride(FixedW);
				SB->SetContent(TB);
				UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(SB);
				S->SetHorizontalAlignment(Align);
				S->SetVerticalAlignment(VAlign_Center);
			}
			else
			{
				UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(TB);
				SetFillWeight(S, Weight);
				S->SetHorizontalAlignment(Align);
				S->SetVerticalAlignment(VAlign_Center);
			}
		};

		AddHead(INVTEXT("排名"), 0.0f, 92.0f, HAlign_Left);
		AddHead(INVTEXT("公司名称"), 2.5f, 0.0f, HAlign_Left);
		AddHead(INVTEXT("总市值"), 1.35f, 0.0f, HAlign_Left);
		AddHead(INVTEXT("现价 / 涨跌幅"), 1.25f, 0.0f, HAlign_Left);
		AddHead(INVTEXT("实时竞价盘口（买一 / 卖一）"), 1.55f, 0.0f, HAlign_Left);
		AddHead(INVTEXT("实时走势"), 0.0f, 196.0f, HAlign_Center);
		AddHead(INVTEXT("详情"), 0.0f, 110.0f, HAlign_Right);

		Box->AddChildToVerticalBox(Header)->SetPadding(FMargin(22.0f, 0.0f, 22.0f, 8.0f));
		Box->AddChildToVerticalBox(MakeHairline(0.18f))->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
	}

	// 3. 三家公司竞价排行行
	OverviewRows.Reset();
	OverviewRows.SetNum(3);
	for (int32 RowIdx = 0; RowIdx < 3; ++RowIdx)
	{
		FOverviewRowWidgets& RowW = OverviewRows[RowIdx];

		UButton* RowBtn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
		{
			FButtonStyle RowStyle;
			RowStyle.SetNormal(ERUI::RoundedBrush(0.0f, FLinearColor(0.012f, 0.014f, 0.019f, 0.92f), 1.0f, FLinearColor(0.92f, 0.92f, 0.90f, 0.14f)));
			RowStyle.SetHovered(ERUI::RoundedBrush(0.0f, FLinearColor(0.026f, 0.030f, 0.042f, 0.96f), 1.5f, StockGoldCol));
			RowStyle.SetPressed(ERUI::RoundedBrush(0.0f, FLinearColor(0.018f, 0.020f, 0.028f, 0.98f), 1.5f, StockGoldCol));
			RowStyle.SetNormalPadding(FMargin(0.0f));
			RowStyle.SetPressedPadding(FMargin(0.0f));
			RowBtn->SetStyle(RowStyle);
			RowBtn->SetCursor(EMouseCursor::Hand);
		}

		if (RowIdx == 0) { RowBtn->OnClicked.AddUniqueDynamic(this, &UERStockMarketPanel::OnOverviewRowClicked0); }
		else if (RowIdx == 1) { RowBtn->OnClicked.AddUniqueDynamic(this, &UERStockMarketPanel::OnOverviewRowClicked1); }
		else { RowBtn->OnClicked.AddUniqueDynamic(this, &UERStockMarketPanel::OnOverviewRowClicked2); }

		UHorizontalBox* RowContainer = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		RowContainer->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

		// 左侧 4px 彩色标识条
		UImage* AccentBar = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		AccentBar->SetBrush(ERUI::WhiteBrush(FVector2D(4.0f, 84.0f)));
		AccentBar->SetColorAndOpacity(StockGoldCol);
		RowContainer->AddChildToHorizontalBox(AccentBar)->SetVerticalAlignment(VAlign_Fill);

		UHorizontalBox* ContentRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		ContentRow->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		{
			UHorizontalBoxSlot* CS = RowContainer->AddChildToHorizontalBox(ContentRow);
			CS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			CS->SetPadding(FMargin(18.0f, 14.0f, 22.0f, 14.0f));
			CS->SetVerticalAlignment(VAlign_Center);
		}

		// Col 1: 排名
		{
			USizeBox* SB = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			SB->SetWidthOverride(92.0f);
			UVerticalBox* RankCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
			RowW.RankNumText = ERUI::MakeText(this, INVTEXT("01"), EERTypeScale::Display, StockBoneCol, false);
			ERUI::ApplyResonantText(RowW.RankNumText, 30, true, 60, StockBoneCol, FVector2D(1.5f, 2.0f), 0.85f);
			RankCol->AddChildToVerticalBox(RowW.RankNumText);

			RowW.RankTagText = ERUI::MakeText(this, INVTEXT("第一名"), EERTypeScale::Micro, StockDimCol, false);
			ERUI::ApplyResonantText(RowW.RankTagText, 12, true, 80, StockDimCol, FVector2D(1.0f, 1.5f), 0.78f);
			RankCol->AddChildToVerticalBox(RowW.RankTagText);
			SB->SetContent(RankCol);
			ContentRow->AddChildToHorizontalBox(SB)->SetVerticalAlignment(VAlign_Center);
		}

		// Col 2: 势力 Logo + 公司名称
		{
			UHorizontalBox* NameRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

			USizeBox* LogoSizer = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			LogoSizer->SetWidthOverride(52.0f);
			LogoSizer->SetHeightOverride(52.0f);
			LogoSizer->SetContent(MakeLogoSeal(RowW.LogoImage, 42.0f, 4.0f));
			NameRow->AddChildToHorizontalBox(LogoSizer)->SetVerticalAlignment(VAlign_Center);

			RowW.NameText = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Title, StockBoneCol, false);
			ERUI::ApplyResonantText(RowW.NameText, 24, true, 60, StockBoneCol, FVector2D(1.5f, 2.0f), 0.86f);
			UHorizontalBoxSlot* NS = NameRow->AddChildToHorizontalBox(RowW.NameText);
			NS->SetVerticalAlignment(VAlign_Center);
			NS->SetPadding(FMargin(16.0f, 0.0f, 0.0f, 0.0f));

			UHorizontalBoxSlot* S = ContentRow->AddChildToHorizontalBox(NameRow);
			SetFillWeight(S, 2.5f);
			S->SetVerticalAlignment(VAlign_Center);
			S->SetPadding(FMargin(0.0f, 0.0f, 20.0f, 0.0f));
		}

		// Col 3: 总市值
		{
			RowW.MarketCapText = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Title, StockBoneCol, false);
			ERUI::ApplyResonantText(RowW.MarketCapText, 24, true, 40, StockBoneCol, FVector2D(1.5f, 2.0f), 0.86f);

			UHorizontalBoxSlot* S = ContentRow->AddChildToHorizontalBox(RowW.MarketCapText);
			SetFillWeight(S, 1.35f);
			S->SetVerticalAlignment(VAlign_Center);
		}

		// Col 4: 现价 / 涨跌幅
		{
			UVerticalBox* PriceCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
			RowW.PriceText = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Title, StockBoneCol, false);
			ERUI::ApplyResonantText(RowW.PriceText, 24, true, 40, StockBoneCol, FVector2D(1.5f, 2.0f), 0.86f);
			PriceCol->AddChildToVerticalBox(RowW.PriceText)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 4.0f));

			RowW.ChangeText = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Caption, StockBoneCol, false);
			ERUI::ApplyResonantText(RowW.ChangeText, 14, true, 40, StockBoneCol, FVector2D(1.0f, 1.5f), 0.82f);
			PriceCol->AddChildToVerticalBox(RowW.ChangeText);

			UHorizontalBoxSlot* S = ContentRow->AddChildToHorizontalBox(PriceCol);
			SetFillWeight(S, 1.25f);
			S->SetVerticalAlignment(VAlign_Center);
		}

		// Col 5: 买一 / 卖一竞价盘口 + 买卖力量条
		{
			UVerticalBox* BookCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
			RowW.AskText = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Caption, StockDownCol, false);
			ERUI::ApplyResonantText(RowW.AskText, 13, false, 30, StockDownCol, FVector2D(1.0f, 1.5f), 0.8f);
			BookCol->AddChildToVerticalBox(RowW.AskText)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 3.0f));

			RowW.BidText = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Caption, StockUpCol, false);
			ERUI::ApplyResonantText(RowW.BidText, 13, false, 30, StockUpCol, FVector2D(1.0f, 1.5f), 0.8f);
			BookCol->AddChildToVerticalBox(RowW.BidText)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 7.0f));

			USizeBox* RatioBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			RatioBox->SetWidthOverride(170.0f);
			RatioBox->SetHeightOverride(5.0f);
			UHorizontalBox* RatioBar = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

			UImage* BidBar = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			BidBar->SetBrush(ERUI::WhiteBrush());
			BidBar->SetColorAndOpacity(StockUpCol);
			RowW.BidFillSlot = RatioBar->AddChildToHorizontalBox(BidBar);
			SetFillWeight(RowW.BidFillSlot, 0.5f);

			UImage* AskBar = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			AskBar->SetBrush(ERUI::WhiteBrush());
			AskBar->SetColorAndOpacity(StockDownCol);
			RowW.AskFillSlot = RatioBar->AddChildToHorizontalBox(AskBar);
			SetFillWeight(RowW.AskFillSlot, 0.5f);

			RatioBox->SetContent(RatioBar);
			BookCol->AddChildToVerticalBox(RatioBox);

			UHorizontalBoxSlot* S = ContentRow->AddChildToHorizontalBox(BookCol);
			SetFillWeight(S, 1.55f);
			S->SetVerticalAlignment(VAlign_Center);
			S->SetPadding(FMargin(0.0f, 0.0f, 12.0f, 0.0f));
		}

		// Col 6: 迷你走势
		{
			USizeBox* SB = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			SB->SetWidthOverride(196.0f);
			SB->SetHeightOverride(52.0f);
			RowW.Sparkline = WidgetTree->ConstructWidget<UERStockSparklineWidget>(UERStockSparklineWidget::StaticClass());
			SB->SetContent(RowW.Sparkline);
			ContentRow->AddChildToHorizontalBox(SB)->SetVerticalAlignment(VAlign_Center);
		}

		// Col 7: 详情入口
		{
			USizeBox* SB = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			SB->SetWidthOverride(110.0f);
			UTextBlock* EnterText = ERUI::MakeText(this, INVTEXT("查看K线 →"), EERTypeScale::Body, StockGoldCol, false);
			ERUI::ApplyResonantText(EnterText, 15, true, 60, StockGoldCol, FVector2D(1.5f, 2.0f), 0.85f);
			SB->SetContent(EnterText);
			UHorizontalBoxSlot* S = ContentRow->AddChildToHorizontalBox(SB);
			S->SetHorizontalAlignment(HAlign_Right);
			S->SetVerticalAlignment(VAlign_Center);
		}

		RowW.RowButton = RowBtn;
		RowW.AccentBar = AccentBar;
		RowBtn->SetContent(RowContainer);
		if (UButtonSlot* BtnSlot = Cast<UButtonSlot>(RowContainer->Slot))
		{
			BtnSlot->SetHorizontalAlignment(HAlign_Fill);
			BtnSlot->SetVerticalAlignment(VAlign_Fill);
			BtnSlot->SetPadding(FMargin(0.0f));
		}

		UVerticalBoxSlot* RS = Box->AddChildToVerticalBox(RowBtn);
		RS->SetHorizontalAlignment(HAlign_Fill);
		RS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
	}

	return Box;
}


void UERStockMarketPanel::RefreshOverview(const UStockMarketSubsystem* Market)
{
	if (!Market) { return; }
	const TArray<FERStockCompanyData>& Companies = Market->GetCompanies();
	const TArray<int32> Ranked = Market->GetRankedCompanyIndices();
	const double TotalCap = FMath::Max(1.0, Market->GetTotalMarketCap());

	if (OverviewTotalCapText)
	{
		OverviewTotalCapText->SetText(FText::FromString(FERStockCompanyData::FormatMarketCap(TotalCap)));
	}

	// 刷新总裁操盘与财报栏
	{
		const FERStockPosition& Pos = Market->GetActivePosition();
		const bool bHasPos = (Pos.Type != EERStockPositionType::None);
		if (PresidentStatsText)
		{
			PresidentStatsText->SetText(FText::FromString(FString::Printf(
				TEXT("私房钱 %d  ·  下轮市场预期估值 %d  ·  稽查风险 %.0f%%"),
				Market->GetPrivateFunds(), Market->GetExpectedMissionRevenue(), Market->GetAuditSuspicion())));
		}
		if (PresidentPositionText)
		{
			if (bHasPos)
			{
				const int32 Unrealized = FMath::RoundToInt(Market->GetActivePositionUnrealizedPnL());
				const TCHAR* DirStr = (Pos.Type == EERStockPositionType::Long) ? TEXT("做多") : TEXT("秘密做空");
				PresidentPositionText->SetText(FText::FromString(FString::Printf(
					TEXT("当前持仓：%s 虹膜基金会（本金 %d · %.1f倍杠杆 · 开仓价 %.2f · 浮盈 %+d）"),
					DirStr, Pos.StakeCoins, Pos.Leverage, Pos.EntryPrice, Unrealized)));
				PresidentPositionText->SetColorAndOpacity(Unrealized >= 0 ? StockUpCol : StockDownCol);
			}
			else
			{
				PresidentPositionText->SetText(INVTEXT("当前持仓：空仓（出击前可建仓做多或秘密做空虹膜基金会）"));
				PresidentPositionText->SetColorAndOpacity(StockDimCol);
			}
		}
		if (LastHeadlineText)
		{
			const FERStockEarningsReport& Rep = Market->GetLastEarningsReport();
			if (Rep.bValid)
			{
				LastHeadlineText->SetText(FText::FromString(FString::Printf(
					TEXT("第 %d 轮财报：%s（实际 %d / 预期 %d · 股价 %.2f → %.2f %+.1f%%）"),
					Rep.MissionIndex, *Rep.Headline, Rep.ActualRevenue, Rep.ExpectedRevenue,
					Rep.PriceBefore, Rep.PriceAfter, Rep.PriceImpactPct)));
			}
		}
		const URecycleUpgradeSubsystem* Upgrades = URecycleUpgradeSubsystem::Get(this);
		const int32 StakeCap = Upgrades ? Upgrades->GetStockPositionStakeCap() : 500;
		const float Leverage = Upgrades ? Upgrades->GetStockLeverage() : 2.0f;
		// 实际本金取上限与当前私房钱的较小值(开仓时子系统同样如此钳制), 按钮文案与实扣一致
		const int32 EffectiveStake = FMath::Min(StakeCap, Market->GetPrivateFunds());
		if (OpenLongButton)
		{
			OpenLongButton->SetLabel(FText::FromString(FString::Printf(TEXT("做多虹膜 (%d · %.1f倍)"), EffectiveStake, Leverage)));
			OpenLongButton->SetIsEnabled(!bHasPos && Market->GetPrivateFunds() >= 100);
		}
		if (OpenShortButton)
		{
			OpenShortButton->SetLabel(FText::FromString(FString::Printf(TEXT("秘密做空 (%d · %.1f倍)"), EffectiveStake, Leverage)));
			OpenShortButton->SetIsEnabled(!bHasPos && Market->GetPrivateFunds() >= 100);
		}
		if (ClosePositionButton) { ClosePositionButton->SetIsEnabled(bHasPos); }
	}

	if (Companies.Num() >= 3 && ShareBarSlots.Num() >= 3)
	{
		FString LegendStr;
		for (int32 i = 0; i < 3; ++i)
		{
			const double Ratio = Companies[i].GetMarketCap() / TotalCap;
			// 虹膜基金会占比极小(约0.003%), 视觉条给最小可辨识宽度, 文本显示真实比例
			const float VisualWeight = FMath::Max(0.006f, static_cast<float>(Ratio));
			SetFillWeight(ShareBarSlots[i], VisualWeight);

			if (i > 0) { LegendStr += TEXT("   |   "); }
			LegendStr += FString::Printf(TEXT("%s %.3f%%"), *Companies[i].Name.ToString(), Ratio * 100.0);
		}
		if (ShareLegendText)
		{
			ShareLegendText->SetText(FText::FromString(LegendStr));
		}
	}

	static const TCHAR* RankNames[] = { TEXT("第一名"), TEXT("第二名"), TEXT("第三名") };
	for (int32 RowIdx = 0; RowIdx < OverviewRows.Num() && RowIdx < Ranked.Num(); ++RowIdx)
	{
		const int32 CompIdx = Ranked[RowIdx];
		const FERStockCompanyData& C = Companies[CompIdx];
		FOverviewRowWidgets& W = OverviewRows[RowIdx];
		W.BoundCompanyIndex = CompIdx;

		const double Chg = C.GetChangeAmount();
		const double ChgPct = C.GetChangePercent();
		const FLinearColor QuoteCol = GetQuoteColor(Chg);

		if (W.AccentBar) { W.AccentBar->SetColorAndOpacity(C.AccentColor); }
		if (W.RankNumText)
		{
			W.RankNumText->SetText(FText::FromString(FString::Printf(TEXT("0%d"), RowIdx + 1)));
			W.RankNumText->SetColorAndOpacity(RowIdx == 0 ? StockGoldCol : StockBoneCol);
		}
		if (W.RankTagText) { W.RankTagText->SetText(FText::FromString(RankNames[FMath::Clamp(RowIdx, 0, 2)])); }
		ApplyLogoSeal(W.LogoImage, C.LogoAssetPath, 42.0f);
		if (W.NameText) { W.NameText->SetText(C.Name); }
		if (W.MarketCapText) { W.MarketCapText->SetText(FText::FromString(FERStockCompanyData::FormatMarketCap(C.GetMarketCap()))); }
		if (W.PriceText)
		{
			W.PriceText->SetText(FText::FromString(FString::Printf(TEXT("%.2f"), C.CurrentPrice)));
			W.PriceText->SetColorAndOpacity(QuoteCol);
		}
		if (W.ChangeText)
		{
			W.ChangeText->SetText(FText::FromString(FString::Printf(TEXT("%+.2f  %+.2f%%"), Chg, ChgPct)));
			W.ChangeText->SetColorAndOpacity(QuoteCol);
		}

		const int32 Bid1Vol = C.BidLevels.Num() > 0 ? C.BidLevels[0].VolumeHands : 0;
		const double Bid1Price = C.BidLevels.Num() > 0 ? C.BidLevels[0].Price : C.CurrentPrice;
		const int32 Ask1Vol = C.AskLevels.Num() > 0 ? C.AskLevels[0].VolumeHands : 0;
		const double Ask1Price = C.AskLevels.Num() > 0 ? C.AskLevels[0].Price : C.CurrentPrice;

		if (W.AskText)
		{
			W.AskText->SetText(FText::FromString(FString::Printf(TEXT("卖一  %.2f  (%d手)"), Ask1Price, Ask1Vol)));
		}
		if (W.BidText)
		{
			W.BidText->SetText(FText::FromString(FString::Printf(TEXT("买一  %.2f  (%d手)"), Bid1Price, Bid1Vol)));
		}
		const float SumVol = static_cast<float>(FMath::Max(1, Bid1Vol + Ask1Vol));
		SetFillWeight(W.BidFillSlot, static_cast<float>(Bid1Vol) / SumVol);
		SetFillWeight(W.AskFillSlot, static_cast<float>(Ask1Vol) / SumVol);

		if (W.Sparkline)
		{
			W.Sparkline->SetSparkData(C.CandlesMin1, C.PrevClose, Chg >= 0.0);
		}
	}
}

