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
#include "Engine/Texture2D.h"
#include "Legacy/Stock/StockMarketSubsystem.h"
#include "UI/Common/ERActionButton.h"
#include "Legacy/UI/Stock/ERStockChartWidget.h"
#include "UI/Common/ERUIStatics.h"
#include "UI/Common/ERUITheme.h"
#include "UI/Primitives/ERTechPrimitives.h"

#include "Legacy/UI/Stock/ERStockMarketPanelInternal.h"

using namespace ERStockPanelInternal;

UWidget* UERStockMarketPanel::BuildDetailPage()
{
	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("DetailPage"));

	// 1. 顶部三家公司快速切换条
	{
		UHorizontalBox* QuickRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		QuickTabs.Reset();
		QuickTabs.SetNum(3);

		for (int32 i = 0; i < 3; ++i)
		{
			UButton* TabBtn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
			StyleTabButton(TabBtn, i == 0);
			if (i == 0) { TabBtn->OnClicked.AddUniqueDynamic(this, &UERStockMarketPanel::OnQuickTabClicked0); }
			else if (i == 1) { TabBtn->OnClicked.AddUniqueDynamic(this, &UERStockMarketPanel::OnQuickTabClicked1); }
			else { TabBtn->OnClicked.AddUniqueDynamic(this, &UERStockMarketPanel::OnQuickTabClicked2); }

			UHorizontalBox* Inner = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
			Inner->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

			UImage* Bar = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			Bar->SetBrush(ERUI::WhiteBrush(FVector2D(3.0f, 36.0f)));
			Bar->SetColorAndOpacity(StockGoldCol);
			Inner->AddChildToHorizontalBox(Bar)->SetVerticalAlignment(VAlign_Fill);

			UHorizontalBox* TextRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

			USizeBox* TabLogoSizer = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			TabLogoSizer->SetWidthOverride(30.0f);
			TabLogoSizer->SetHeightOverride(30.0f);
			TabLogoSizer->SetContent(MakeLogoSeal(QuickTabs[i].LogoImage, 24.0f, 2.0f));
			UHorizontalBoxSlot* TLS = TextRow->AddChildToHorizontalBox(TabLogoSizer);
			TLS->SetVerticalAlignment(VAlign_Center);
			TLS->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));

			QuickTabs[i].TitleText = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Body, StockBoneCol, false);
			ERUI::ApplyResonantText(QuickTabs[i].TitleText, 15, true, 40, StockBoneCol, FVector2D(1.0f, 1.5f), 0.82f);
			TextRow->AddChildToHorizontalBox(QuickTabs[i].TitleText)->SetVerticalAlignment(VAlign_Center);

			QuickTabs[i].QuoteText = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Caption, StockBoneCol, false);
			ERUI::ApplyResonantText(QuickTabs[i].QuoteText, 14, true, 40, StockBoneCol, FVector2D(1.0f, 1.5f), 0.82f);
			UHorizontalBoxSlot* QS = TextRow->AddChildToHorizontalBox(QuickTabs[i].QuoteText);
			QS->SetVerticalAlignment(VAlign_Center);
			QS->SetPadding(FMargin(14.0f, 0.0f, 0.0f, 0.0f));

			UHorizontalBoxSlot* TS = Inner->AddChildToHorizontalBox(TextRow);
			TS->SetPadding(FMargin(12.0f, 8.0f, 16.0f, 8.0f));
			TS->SetVerticalAlignment(VAlign_Center);

			TabBtn->SetContent(Inner);
			QuickTabs[i].TabButton = TabBtn;
			QuickTabs[i].ActiveBar = Bar;

			UHorizontalBoxSlot* S = QuickRow->AddChildToHorizontalBox(TabBtn);
			S->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));
		}

		Box->AddChildToVerticalBox(QuickRow)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
	}

	// 2. 个股指标横幅 + 周期切换按钮
	{
		UBorder* QuoteBanner = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		QuoteBanner->SetBrush(ERUI::RoundedBrush(0.0f, FLinearColor(0.011f, 0.013f, 0.018f, 0.94f), 1.0f, FLinearColor(0.92f, 0.92f, 0.90f, 0.14f)));
		QuoteBanner->SetPadding(FMargin(18.0f, 10.0f));

		UHorizontalBox* BannerRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

		// 左侧大价格与涨跌
		UVerticalBox* MainQuote = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		DetailPriceText = ERUI::MakeText(this, INVTEXT("200.00"), EERTypeScale::Display, StockUpCol, false);
		ERUI::ApplyResonantText(DetailPriceText, 34, true, 40, StockUpCol, FVector2D(2.0f, 2.5f), 0.85f);
		MainQuote->AddChildToVerticalBox(DetailPriceText);

		DetailChangeText = ERUI::MakeText(this, INVTEXT("+2.40  +1.21%"), EERTypeScale::Caption, StockUpCol, false);
		ERUI::ApplyResonantText(DetailChangeText, 13, true, 40, StockUpCol, FVector2D(1.0f, 1.5f), 0.82f);
		MainQuote->AddChildToVerticalBox(DetailChangeText);
		BannerRow->AddChildToHorizontalBox(MainQuote)->SetVerticalAlignment(VAlign_Center);

		// 中间六项关键指标
		auto MakeStatPair = [&](const FText& Label, TObjectPtr<UTextBlock>& OutValue)
		{
			UVerticalBox* Pair = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
			UTextBlock* LK = ERUI::MakeText(this, Label, EERTypeScale::Micro, StockDimCol, false);
			ERUI::ApplyResonantText(LK, 11, false, 80, StockDimCol, FVector2D(1.0f, 1.0f), 0.75f);
			Pair->AddChildToVerticalBox(LK)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 2.0f));

			OutValue = ERUI::MakeText(this, INVTEXT("--"), EERTypeScale::Body, StockBoneCol, false);
			ERUI::ApplyResonantText(OutValue, 15, true, 40, StockBoneCol, FVector2D(1.0f, 1.5f), 0.82f);
			Pair->AddChildToVerticalBox(OutValue);

			UHorizontalBoxSlot* PS = BannerRow->AddChildToHorizontalBox(Pair);
			PS->SetVerticalAlignment(VAlign_Center);
			PS->SetPadding(FMargin(28.0f, 0.0f, 0.0f, 0.0f));
		};

		MakeStatPair(INVTEXT("总市值"), DetailCapText);
		MakeStatPair(INVTEXT("今开"), DetailOpenText);
		MakeStatPair(INVTEXT("最高"), DetailHighText);
		MakeStatPair(INVTEXT("最低"), DetailLowText);
		MakeStatPair(INVTEXT("成交量"), DetailVolText);
		MakeStatPair(INVTEXT("成交额"), DetailTurnoverText);

		// 占位弹簧
		{
			USpacer* FillGap = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass());
			BannerRow->AddChildToHorizontalBox(FillGap)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}

		// 右侧周期切换: 1分 / 15分 / 日线
		TimeframeButtons.Reset();
		TimeframeLabels.Reset();
		const FText TfTexts[] = { INVTEXT("1分"), INVTEXT("15分"), INVTEXT("日线") };
		for (int32 i = 0; i < 3; ++i)
		{
			UButton* TfBtn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
			StyleTabButton(TfBtn, i == 0);
			if (i == 0) { TfBtn->OnClicked.AddUniqueDynamic(this, &UERStockMarketPanel::OnTimeframeMin1Clicked); }
			else if (i == 1) { TfBtn->OnClicked.AddUniqueDynamic(this, &UERStockMarketPanel::OnTimeframeMin15Clicked); }
			else { TfBtn->OnClicked.AddUniqueDynamic(this, &UERStockMarketPanel::OnTimeframeDailyClicked); }

			UBorder* Pad = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
			Pad->SetBrush(ERUI::TransparentBrush());
			Pad->SetPadding(FMargin(14.0f, 6.0f));
			UTextBlock* TfLab = ERUI::MakeText(this, TfTexts[i], EERTypeScale::Caption, StockBoneCol, false);
			ERUI::ApplyResonantText(TfLab, 14, true, 80, StockBoneCol, FVector2D(1.0f, 1.5f), 0.8f);
			Pad->SetContent(TfLab);
			TfBtn->SetContent(Pad);

			TimeframeButtons.Add(TfBtn);
			TimeframeLabels.Add(TfLab);
			UHorizontalBoxSlot* S = BannerRow->AddChildToHorizontalBox(TfBtn);
			S->SetVerticalAlignment(VAlign_Center);
			S->SetPadding(FMargin(8.0f, 0.0f, 0.0f, 0.0f));
		}

		QuoteBanner->SetContent(BannerRow);
		Box->AddChildToVerticalBox(QuoteBanner)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
	}

	// 3. 主区左右分栏: 左侧交互 K 线图 (74%) + 右侧五档竞价盘口 & 逐笔成交 (26%)
	{
		UHorizontalBox* MainSplit = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		UVerticalBoxSlot* SplitSlot = Box->AddChildToVerticalBox(MainSplit);
		SplitSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

		StockChart = WidgetTree->ConstructWidget<UERStockChartWidget>(UERStockChartWidget::StaticClass());
		{
			UHorizontalBoxSlot* CS = MainSplit->AddChildToHorizontalBox(StockChart);
			SetFillWeight(CS, 0.74f);
			CS->SetHorizontalAlignment(HAlign_Fill);
			CS->SetVerticalAlignment(VAlign_Fill);
		}

		// 右侧盘口 + 逐笔成交列
		UVerticalBox* SideCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		{
			UHorizontalBoxSlot* SS = MainSplit->AddChildToHorizontalBox(SideCol);
			SetFillWeight(SS, 0.26f);
			SS->SetHorizontalAlignment(HAlign_Fill);
			SS->SetVerticalAlignment(VAlign_Fill);
			SS->SetPadding(FMargin(14.0f, 0.0f, 0.0f, 0.0f));
		}

		// 五档竞价盘口卡
		{
			UBorder* BookCard = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
			BookCard->SetBrush(ERUI::RoundedBrush(0.0f, FLinearColor(0.008f, 0.010f, 0.015f, 0.95f), 1.0f, FLinearColor(0.92f, 0.92f, 0.90f, 0.16f)));
			BookCard->SetPadding(FMargin(12.0f, 10.0f));

			UVerticalBox* BookBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
			UTextBlock* BookTitle = ERUI::MakeText(this, INVTEXT("五档竞价盘口"), EERTypeScale::Caption, StockBoneCol, false);
			ERUI::ApplyResonantText(BookTitle, 14, true, 120, StockBoneCol, FVector2D(1.0f, 1.5f), 0.82f);
			BookBox->AddChildToVerticalBox(BookTitle)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
			BookBox->AddChildToVerticalBox(MakeHairline(0.16f))->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));

			auto BuildOrderRows = [&](TArray<FOrderBookRowWidgets>& OutRows, bool bIsAsk)
			{
				OutRows.Reset(5);
				OutRows.SetNum(5);
				for (int32 i = 0; i < 5; ++i)
				{
					UOverlay* RowOv = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());

					// 底层右对齐委托深度条
					UHorizontalBox* DepthBg = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
					UHorizontalBoxSlot* PadSlot = DepthBg->AddChildToHorizontalBox(WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass()));
					SetFillWeight(PadSlot, 0.7f);

					UImage* BarImg = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
					BarImg->SetBrush(ERUI::WhiteBrush());
					BarImg->SetColorAndOpacity(bIsAsk
						? FLinearColor(0.02f, 0.52f, 0.24f, 0.22f)
						: FLinearColor(0.84f, 0.06f, 0.05f, 0.22f));
					UHorizontalBoxSlot* BarSlot = DepthBg->AddChildToHorizontalBox(BarImg);
					SetFillWeight(BarSlot, 0.3f);

					UOverlaySlot* BgSlot = RowOv->AddChildToOverlay(DepthBg);
					BgSlot->SetHorizontalAlignment(HAlign_Fill);
					BgSlot->SetVerticalAlignment(VAlign_Fill);

					// 文本层
					UHorizontalBox* RowText = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
					UTextBlock* LvLab = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Micro, StockDimCol, false);
					ERUI::ApplyResonantText(LvLab, 12, false, 40, StockDimCol, FVector2D(1.0f, 1.0f), 0.75f);
					SetFillWeight(RowText->AddChildToHorizontalBox(LvLab), 0.30f);

					UTextBlock* PriceLab = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Caption, bIsAsk ? StockDownCol : StockUpCol, false);
					ERUI::ApplyResonantText(PriceLab, 13, true, 30, bIsAsk ? StockDownCol : StockUpCol, FVector2D(1.0f, 1.0f), 0.8f);
					UHorizontalBoxSlot* PS = RowText->AddChildToHorizontalBox(PriceLab);
					SetFillWeight(PS, 0.35f);
					PS->SetHorizontalAlignment(HAlign_Right);

					UTextBlock* VolLab = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Micro, StockBoneCol, false);
					ERUI::ApplyResonantText(VolLab, 12, false, 20, StockBoneCol, FVector2D(1.0f, 1.0f), 0.75f);
					UHorizontalBoxSlot* VS = RowText->AddChildToHorizontalBox(VolLab);
					SetFillWeight(VS, 0.35f);
					VS->SetHorizontalAlignment(HAlign_Right);

					UOverlaySlot* TextSlot = RowOv->AddChildToOverlay(RowText);
					TextSlot->SetHorizontalAlignment(HAlign_Fill);
					TextSlot->SetVerticalAlignment(VAlign_Center);
					TextSlot->SetPadding(FMargin(4.0f, 2.0f));

					OutRows[i].LevelLabel = LvLab;
					OutRows[i].PriceText = PriceLab;
					OutRows[i].VolumeText = VolLab;
					OutRows[i].EmptyPadSlot = PadSlot;
					OutRows[i].DepthBarSlot = BarSlot;
					OutRows[i].DepthBarImage = BarImg;

					BookBox->AddChildToVerticalBox(RowOv)->SetPadding(FMargin(0.0f, 1.0f));
				}
			};

			BuildOrderRows(AskBookRows, true);

			// 中间最新价与委比分割条
			{
				UBorder* MidBand = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
				MidBand->SetBrush(ERUI::RoundedBrush(0.0f, FLinearColor(0.022f, 0.025f, 0.034f, 0.96f), 1.0f, FLinearColor(0.96f, 0.56f, 0.04f, 0.35f)));
				MidBand->SetPadding(FMargin(8.0f, 5.0f));
				UHorizontalBox* MidRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

				BookSpreadPriceText = ERUI::MakeText(this, INVTEXT("最新 200.00"), EERTypeScale::Caption, StockGoldCol, false);
				ERUI::ApplyResonantText(BookSpreadPriceText, 14, true, 40, StockGoldCol, FVector2D(1.0f, 1.0f), 0.85f);
				SetFillWeight(MidRow->AddChildToHorizontalBox(BookSpreadPriceText), 0.5f);

				BookImbalanceText = ERUI::MakeText(this, INVTEXT("委比 +0.0%"), EERTypeScale::Micro, StockBoneCol, false);
				ERUI::ApplyResonantText(BookImbalanceText, 12, true, 40, StockBoneCol, FVector2D(1.0f, 1.0f), 0.8f);
				UHorizontalBoxSlot* IS = MidRow->AddChildToHorizontalBox(BookImbalanceText);
				SetFillWeight(IS, 0.5f);
				IS->SetHorizontalAlignment(HAlign_Right);

				MidBand->SetContent(MidRow);
				BookBox->AddChildToVerticalBox(MidBand)->SetPadding(FMargin(0.0f, 6.0f));
			}

			BuildOrderRows(BidBookRows, false);

			BookCard->SetContent(BookBox);
			SideCol->AddChildToVerticalBox(BookCard)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
		}

		// 逐笔成交明细卡
		{
			UBorder* TradeCard = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
			TradeCard->SetBrush(ERUI::RoundedBrush(0.0f, FLinearColor(0.008f, 0.010f, 0.015f, 0.95f), 1.0f, FLinearColor(0.92f, 0.92f, 0.90f, 0.16f)));
			TradeCard->SetPadding(FMargin(12.0f, 8.0f));

			UVerticalBox* TradeBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
			UTextBlock* TradeTitle = ERUI::MakeText(this, INVTEXT("逐笔成交"), EERTypeScale::Caption, StockBoneCol, false);
			ERUI::ApplyResonantText(TradeTitle, 14, true, 120, StockBoneCol, FVector2D(1.0f, 1.5f), 0.82f);
			TradeBox->AddChildToVerticalBox(TradeTitle)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 4.0f));
			TradeBox->AddChildToVerticalBox(MakeHairline(0.16f))->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 4.0f));

			TradeRows.Reset(5);
			TradeRows.SetNum(5);
			for (int32 i = 0; i < 5; ++i)
			{
				UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
				UTextBlock* TimeT = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Micro, StockDimCol, false);
				ERUI::ApplyResonantText(TimeT, 12, false, 20, StockDimCol, FVector2D(1.0f, 1.0f), 0.75f);
				SetFillWeight(Row->AddChildToHorizontalBox(TimeT), 0.36f);

				UTextBlock* PriceT = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Caption, StockBoneCol, false);
				ERUI::ApplyResonantText(PriceT, 12, true, 20, StockBoneCol, FVector2D(1.0f, 1.0f), 0.8f);
				UHorizontalBoxSlot* PS = Row->AddChildToHorizontalBox(PriceT);
				SetFillWeight(PS, 0.34f);
				PS->SetHorizontalAlignment(HAlign_Right);

				UTextBlock* VolT = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Micro, StockBoneCol, false);
				ERUI::ApplyResonantText(VolT, 12, false, 20, StockBoneCol, FVector2D(1.0f, 1.0f), 0.75f);
				UHorizontalBoxSlot* VS = Row->AddChildToHorizontalBox(VolT);
				SetFillWeight(VS, 0.30f);
				VS->SetHorizontalAlignment(HAlign_Right);

				TradeRows[i].TimeText = TimeT;
				TradeRows[i].PriceText = PriceT;
				TradeRows[i].VolumeText = VolT;
				TradeBox->AddChildToVerticalBox(Row)->SetPadding(FMargin(2.0f, 1.5f));
			}

			TradeCard->SetContent(TradeBox);
			UVerticalBoxSlot* TS = SideCol->AddChildToVerticalBox(TradeCard);
			TS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}
	}

	return Box;
}


void UERStockMarketPanel::RefreshDetail(const UStockMarketSubsystem* Market)
{
	if (!Market) { return; }
	const TArray<FERStockCompanyData>& Companies = Market->GetCompanies();
	const FERStockCompanyData* Comp = Market->GetCompany(SelectedCompanyIndex);
	if (!Comp) { return; }

	if (HeaderKickerText)
	{
		HeaderKickerText->SetText(INVTEXT("银河证券交易所  ·  实时 K 线行情"));
	}
	if (HeaderTitleText) { HeaderTitleText->SetText(Comp->Name); }
	ApplyLogoSeal(DetailHeaderLogoImage, Comp->LogoAssetPath, 44.0f);

	// 顶部快捷切换条
	for (int32 i = 0; i < QuickTabs.Num() && i < Companies.Num(); ++i)
	{
		const FERStockCompanyData& TC = Companies[i];
		const bool bActive = (i == SelectedCompanyIndex);
		StyleTabButton(QuickTabs[i].TabButton, bActive);
		if (QuickTabs[i].ActiveBar)
		{
			QuickTabs[i].ActiveBar->SetColorAndOpacity(bActive ? TC.AccentColor : FLinearColor(0.92f, 0.92f, 0.90f, 0.16f));
		}
		ApplyLogoSeal(QuickTabs[i].LogoImage, TC.LogoAssetPath, 24.0f);
		if (QuickTabs[i].TitleText) { QuickTabs[i].TitleText->SetText(TC.Name); }
		if (QuickTabs[i].QuoteText)
		{
			const FLinearColor QCol = GetQuoteColor(TC.GetChangeAmount());
			QuickTabs[i].QuoteText->SetText(FText::FromString(FString::Printf(TEXT("%.2f (%+.2f%%)"), TC.CurrentPrice, TC.GetChangePercent())));
			QuickTabs[i].QuoteText->SetColorAndOpacity(QCol);
		}
	}

	// 周期按钮高亮
	const EERStockTimeframe TFs[] = { EERStockTimeframe::Min1, EERStockTimeframe::Min15, EERStockTimeframe::Daily };
	for (int32 i = 0; i < TimeframeButtons.Num(); ++i)
	{
		const bool bSel = (TFs[i] == ActiveTimeframe);
		StyleTabButton(TimeframeButtons[i], bSel);
		if (TimeframeLabels.IsValidIndex(i) && TimeframeLabels[i])
		{
			TimeframeLabels[i]->SetColorAndOpacity(bSel ? StockGoldCol : StockBoneCol);
		}
	}

	// 个股报价指标
	const double Chg = Comp->GetChangeAmount();
	const double ChgPct = Comp->GetChangePercent();
	const FLinearColor QuoteCol = GetQuoteColor(Chg);

	if (DetailPriceText)
	{
		DetailPriceText->SetText(FText::FromString(FString::Printf(TEXT("%.2f"), Comp->CurrentPrice)));
		DetailPriceText->SetColorAndOpacity(QuoteCol);
	}
	if (DetailChangeText)
	{
		DetailChangeText->SetText(FText::FromString(FString::Printf(TEXT("%+.2f   %+.2f%%"), Chg, ChgPct)));
		DetailChangeText->SetColorAndOpacity(QuoteCol);
	}
	if (DetailCapText) { DetailCapText->SetText(FText::FromString(FERStockCompanyData::FormatMarketCap(Comp->GetMarketCap()))); }
	if (DetailOpenText) { DetailOpenText->SetText(FText::FromString(FString::Printf(TEXT("%.2f"), Comp->DayOpen))); }
	if (DetailHighText)
	{
		DetailHighText->SetText(FText::FromString(FString::Printf(TEXT("%.2f"), Comp->DayHigh)));
		DetailHighText->SetColorAndOpacity(StockUpCol);
	}
	if (DetailLowText)
	{
		DetailLowText->SetText(FText::FromString(FString::Printf(TEXT("%.2f"), Comp->DayLow)));
		DetailLowText->SetColorAndOpacity(StockDownCol);
	}
	if (DetailVolText) { DetailVolText->SetText(FText::FromString(FERStockCompanyData::FormatVolume(Comp->DayVolumeHands))); }
	if (DetailTurnoverText) { DetailTurnoverText->SetText(FText::FromString(FERStockCompanyData::FormatMarketCap(Comp->DayTurnover))); }

	// 更新 K 线图
	if (StockChart)
	{
		StockChart->SetChartData(
			Comp->GetCandles(ActiveTimeframe),
			Comp->CurrentPrice,
			Comp->PrevClose,
			ActiveTimeframe,
			Comp->Name.ToString(),
			Comp->StockCode);
	}

	// 五档盘口（卖五->卖一，买一->买五）
	int32 MaxHands = 1;
	int32 TotalBidHands = 0;
	int32 TotalAskHands = 0;
	for (const FEROrderBookLevel& L : Comp->AskLevels)
	{
		MaxHands = FMath::Max(MaxHands, L.VolumeHands);
		TotalAskHands += L.VolumeHands;
	}
	for (const FEROrderBookLevel& L : Comp->BidLevels)
	{
		MaxHands = FMath::Max(MaxHands, L.VolumeHands);
		TotalBidHands += L.VolumeHands;
	}

	static const TCHAR* AskNames[] = { TEXT("卖五"), TEXT("卖四"), TEXT("卖三"), TEXT("卖二"), TEXT("卖一") };
	static const TCHAR* BidNames[] = { TEXT("买一"), TEXT("买二"), TEXT("买三"), TEXT("买四"), TEXT("买五") };

	for (int32 RowIdx = 0; RowIdx < 5; ++RowIdx)
	{
		const int32 AskDataIdx = 4 - RowIdx;
		if (AskBookRows.IsValidIndex(RowIdx) && Comp->AskLevels.IsValidIndex(AskDataIdx))
		{
			const FEROrderBookLevel& Lv = Comp->AskLevels[AskDataIdx];
			FOrderBookRowWidgets& W = AskBookRows[RowIdx];
			if (W.LevelLabel) { W.LevelLabel->SetText(FText::FromString(AskNames[RowIdx])); }
			if (W.PriceText) { W.PriceText->SetText(FText::FromString(FString::Printf(TEXT("%.2f"), Lv.Price))); }
			if (W.VolumeText) { W.VolumeText->SetText(FText::FromString(FString::Printf(TEXT("%d"), Lv.VolumeHands))); }
			const float FillRatio = FMath::Clamp(static_cast<float>(Lv.VolumeHands) / static_cast<float>(MaxHands), 0.05f, 0.98f);
			SetFillWeight(W.EmptyPadSlot, 1.0f - FillRatio);
			SetFillWeight(W.DepthBarSlot, FillRatio);
		}

		if (BidBookRows.IsValidIndex(RowIdx) && Comp->BidLevels.IsValidIndex(RowIdx))
		{
			const FEROrderBookLevel& Lv = Comp->BidLevels[RowIdx];
			FOrderBookRowWidgets& W = BidBookRows[RowIdx];
			if (W.LevelLabel) { W.LevelLabel->SetText(FText::FromString(BidNames[RowIdx])); }
			if (W.PriceText) { W.PriceText->SetText(FText::FromString(FString::Printf(TEXT("%.2f"), Lv.Price))); }
			if (W.VolumeText) { W.VolumeText->SetText(FText::FromString(FString::Printf(TEXT("%d"), Lv.VolumeHands))); }
			const float FillRatio = FMath::Clamp(static_cast<float>(Lv.VolumeHands) / static_cast<float>(MaxHands), 0.05f, 0.98f);
			SetFillWeight(W.EmptyPadSlot, 1.0f - FillRatio);
			SetFillWeight(W.DepthBarSlot, FillRatio);
		}
	}

	if (BookSpreadPriceText)
	{
		BookSpreadPriceText->SetText(FText::FromString(FString::Printf(TEXT("最新 %.2f"), Comp->CurrentPrice)));
		BookSpreadPriceText->SetColorAndOpacity(QuoteCol);
	}
	if (BookImbalanceText)
	{
		const double Imb = (TotalBidHands + TotalAskHands) > 0
			? (static_cast<double>(TotalBidHands - TotalAskHands) / static_cast<double>(TotalBidHands + TotalAskHands)) * 100.0
			: 0.0;
		BookImbalanceText->SetText(FText::FromString(FString::Printf(TEXT("委比 %+.1f%%"), Imb)));
		BookImbalanceText->SetColorAndOpacity(Imb >= 0.0 ? StockUpCol : StockDownCol);
	}

	// 逐笔成交
	for (int32 i = 0; i < TradeRows.Num(); ++i)
	{
		if (Comp->RecentTrades.IsValidIndex(i))
		{
			const FERRecentTrade& Tr = Comp->RecentTrades[i];
			const FLinearColor TCol = Tr.bIsBuy ? StockUpCol : StockDownCol;
			if (TradeRows[i].TimeText) { TradeRows[i].TimeText->SetText(FText::FromString(Tr.TimeLabel)); }
			if (TradeRows[i].PriceText)
			{
				TradeRows[i].PriceText->SetText(FText::FromString(FString::Printf(TEXT("%.2f"), Tr.Price)));
				TradeRows[i].PriceText->SetColorAndOpacity(TCol);
			}
			if (TradeRows[i].VolumeText)
			{
				TradeRows[i].VolumeText->SetText(FText::FromString(FString::Printf(TEXT("%d手"), Tr.VolumeHands)));
				TradeRows[i].VolumeText->SetColorAndOpacity(TCol);
			}
		}
	}
}

