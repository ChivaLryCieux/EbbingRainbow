// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/ERStockMarketPanel.h"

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
#include "Stock/StockMarketSubsystem.h"
#include "UI/ERActionButton.h"
#include "UI/ERStockChartWidget.h"
#include "UI/ERUIStatics.h"
#include "UI/ERUITheme.h"
#include "UI/Primitives/ERTechPrimitives.h"

namespace
{
	const FLinearColor StockUpCol(0.84f, 0.06f, 0.05f, 1.0f);
	const FLinearColor StockDownCol(0.02f, 0.52f, 0.24f, 1.0f);
	const FLinearColor StockFlatCol(0.95f, 0.95f, 0.93f, 0.90f);
	const FLinearColor StockGoldCol(0.96f, 0.56f, 0.04f, 1.0f);
	const FLinearColor StockBoneCol(0.95f, 0.95f, 0.93f, 1.0f);
	const FLinearColor StockDimCol(0.92f, 0.92f, 0.90f, 0.58f);

	FLinearColor GetQuoteColor(double Change)
	{
		if (Change > 1e-4) { return StockUpCol; }
		if (Change < -1e-4) { return StockDownCol; }
		return StockFlatCol;
	}

	void SetFillWeight(UHorizontalBoxSlot* Slot, float Weight)
	{
		if (!Slot) { return; }
		FSlateChildSize SizeRule(ESlateSizeRule::Fill);
		SizeRule.Value = FMath::Max(0.001f, Weight);
		Slot->SetSize(SizeRule);
	}
}

TSharedRef<SWidget> UERStockMarketPanel::RebuildWidget()
{
	SetIsFocusable(true);
	if (!bBuilt)
	{
		bBuilt = true;
		BuildLayout();
	}
	return Super::RebuildWidget();
}

void UERStockMarketPanel::NativeConstruct()
{
	SetIsFocusable(true);
	if (!bBuilt)
	{
		bBuilt = true;
		BuildLayout();
	}
	Super::NativeConstruct();
	SetVisibility(bIsOpen ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	if (bIsOpen)
	{
		BindMarketDelegate(true);
		RefreshData();
	}
}

void UERStockMarketPanel::NativeDestruct()
{
	BindMarketDelegate(false);
	Super::NativeDestruct();
}

FReply UERStockMarketPanel::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (bEmbeddedScreenMode)
	{
		return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
	}
	if (bIsOpen)
	{
		const FKey Key = InKeyEvent.GetKey();
		if (Key == EKeys::Tab)
		{
			ClosePanel();
			return FReply::Handled();
		}
		if (Key == EKeys::Escape)
		{
			if (bShowingDetail)
			{
				ShowOverview();
			}
			else
			{
				ClosePanel();
			}
			return FReply::Handled();
		}
	}
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

void UERStockMarketPanel::BindMarketDelegate(bool bBind)
{
	if (UStockMarketSubsystem* Market = UStockMarketSubsystem::Get(this))
	{
		if (bBind)
		{
			if (!MarketUpdateHandle.IsValid())
			{
				MarketUpdateHandle = Market->OnMarketUpdated.AddUObject(this, &UERStockMarketPanel::RefreshData);
			}
		}
		else if (MarketUpdateHandle.IsValid())
		{
			Market->OnMarketUpdated.Remove(MarketUpdateHandle);
			MarketUpdateHandle.Reset();
		}
	}
	else if (!bBind)
	{
		MarketUpdateHandle.Reset();
	}
}

void UERStockMarketPanel::OpenPanel()
{
	bIsOpen = true;
	bShowingDetail = false;
	SetVisibility(ESlateVisibility::Visible);
	BindMarketDelegate(true);
	ShowOverview();
	ApplyEmbeddedScreenStyle();
	if (!bEmbeddedScreenMode)
	{
		SetKeyboardFocus();
	}
}

void UERStockMarketPanel::ClosePanel()
{
	if (bEmbeddedScreenMode)
	{
		OnPanelClosed.Broadcast();
		return;
	}
	if (!bIsOpen) { return; }
	bIsOpen = false;
	BindMarketDelegate(false);
	SetVisibility(ESlateVisibility::Collapsed);
	OnPanelClosed.Broadcast();
}

void UERStockMarketPanel::SetEmbeddedScreenMode(bool bInEmbedded)
{
	bEmbeddedScreenMode = bInEmbedded;
	ApplyEmbeddedScreenStyle();
}

void UERStockMarketPanel::ApplyEmbeddedScreenStyle()
{
	if (ScrimImage)
	{
		ScrimImage->SetColorAndOpacity(bEmbeddedScreenMode
			? FLinearColor(0.005f, 0.006f, 0.010f, 1.0f)
			: FLinearColor(0.004f, 0.005f, 0.008f, 0.90f));
	}
	if (MainColSlot)
	{
		MainColSlot->SetOffsets(bEmbeddedScreenMode
			? FMargin(32.0f, 20.0f, 32.0f, 20.0f)
			: FMargin(56.0f, 28.0f, 56.0f, 28.0f));
	}
	if (CloseButton)
	{
		CloseButton->SetLabel(bEmbeddedScreenMode ? INVTEXT("离开终端 [ESC]") : INVTEXT("关闭 [TAB]"));
	}
}

void UERStockMarketPanel::ShowOverview()
{
	bShowingDetail = false;
	if (OverviewPage) { OverviewPage->SetVisibility(ESlateVisibility::Visible); }
	if (DetailPage) { DetailPage->SetVisibility(ESlateVisibility::Collapsed); }
	if (BackToOverviewButton) { BackToOverviewButton->SetVisibility(ESlateVisibility::Collapsed); }
	if (DetailHeaderLogoBox) { DetailHeaderLogoBox->SetVisibility(ESlateVisibility::Collapsed); }
	if (HeaderKickerText) { HeaderKickerText->SetText(INVTEXT("虹膜证券交易所  ·  实时连续竞价排行")); }
	if (HeaderTitleText) { HeaderTitleText->SetText(INVTEXT("银河证券 · 实时竞价行情")); }
	if (HeaderSubText)
	{
		HeaderSubText->SetText(INVTEXT("点击任意挂牌公司行进入交互式 K 线图与五档竞价盘口"));
		HeaderSubText->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	RefreshData();
}

void UERStockMarketPanel::OpenCompanyDetail(int32 CompanyIndex)
{
	SelectedCompanyIndex = FMath::Clamp(CompanyIndex, 0, 2);
	bShowingDetail = true;
	if (OverviewPage) { OverviewPage->SetVisibility(ESlateVisibility::Collapsed); }
	if (DetailPage) { DetailPage->SetVisibility(ESlateVisibility::Visible); }
	if (BackToOverviewButton) { BackToOverviewButton->SetVisibility(ESlateVisibility::Visible); }
	if (DetailHeaderLogoBox) { DetailHeaderLogoBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible); }
	if (HeaderSubText) { HeaderSubText->SetVisibility(ESlateVisibility::Collapsed); }
	RefreshData();
}

void UERStockMarketPanel::SetTimeframe(EERStockTimeframe NewTimeframe)
{
	ActiveTimeframe = NewTimeframe;
	RefreshData();
}

UImage* UERStockMarketPanel::MakeHairline(float Alpha)
{
	UImage* Line = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	Line->SetBrush(ERUI::WhiteBrush(FVector2D(1.0f, 1.0f)));
	Line->SetColorAndOpacity(FLinearColor(0.95f, 0.95f, 0.93f, Alpha));
	Line->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	return Line;
}

UBorder* UERStockMarketPanel::MakeLogoSeal(TObjectPtr<UImage>& OutImage, float Height, float InPadding)
{
	UBorder* Stamp = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	Stamp->SetBrush(ERUI::RoundedBrush(0.0f, FLinearColor(0.95f, 0.95f, 0.93f, 0.96f), 1.0f, FLinearColor(0.0f, 0.0f, 0.0f, 0.45f)));
	Stamp->SetBrushColor(FLinearColor::White);
	Stamp->SetPadding(FMargin(InPadding));
	Stamp->SetHorizontalAlignment(HAlign_Center);
	Stamp->SetVerticalAlignment(VAlign_Center);
	Stamp->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	UImage* Img = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	Img->SetBrush(ERUI::WhiteBrush(FVector2D(Height, Height)));
	Img->SetColorAndOpacity(FLinearColor::White);
	Img->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	OutImage = Img;

	Stamp->SetContent(Img);
	return Stamp;
}

void UERStockMarketPanel::ApplyLogoSeal(UImage* Img, const FString& AssetPath, float Height) const
{
	if (!Img || AssetPath.IsEmpty()) { return; }
	if (UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, *AssetPath))
	{
		const float TexW = FMath::Max(1.0f, static_cast<float>(Tex->GetSizeX()));
		const float TexH = FMath::Max(1.0f, static_cast<float>(Tex->GetSizeY()));
		const float Aspect = TexW / TexH;
		// 既保持纹理原始比例, 又把宽度限制在 1.35 * Height 以内, 避免宽幅徽标顶歪文字对齐
		const float DrawH = Aspect > 1.35f ? (Height * 1.35f / Aspect) : Height;
		const float DrawW = DrawH * Aspect;

		FSlateBrush Brush;
		Brush.SetResourceObject(Tex);
		Brush.ImageSize = FVector2D(DrawW, DrawH);
		Brush.DrawAs = ESlateBrushDrawType::Image;
		Img->SetBrush(Brush);
	}
}

void UERStockMarketPanel::StyleTabButton(UButton* Button, bool bSelected) const
{
	if (!Button) { return; }
	FButtonStyle Style;
	const FLinearColor NormalFill = bSelected
		? FLinearColor(0.036f, 0.042f, 0.056f, 0.96f)
		: FLinearColor(0.014f, 0.016f, 0.022f, 0.90f);
	const FLinearColor HoverFill(0.048f, 0.054f, 0.070f, 0.98f);
	const FLinearColor BorderCol = bSelected ? StockGoldCol : FLinearColor(0.92f, 0.92f, 0.90f, 0.16f);

	Style.SetNormal(ERUI::RoundedBrush(0.0f, NormalFill, bSelected ? 1.5f : 1.0f, BorderCol));
	Style.SetHovered(ERUI::RoundedBrush(0.0f, HoverFill, 1.5f, StockGoldCol));
	Style.SetPressed(ERUI::RoundedBrush(0.0f, FLinearColor(0.024f, 0.028f, 0.036f, 0.98f), 1.5f, StockGoldCol));
	Style.SetNormalPadding(FMargin(0.0f));
	Style.SetPressedPadding(FMargin(0.0f));
	Button->SetStyle(Style);
	Button->SetCursor(EMouseCursor::Hand);
}

void UERStockMarketPanel::BuildLayout()
{
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("StockRoot"));
	WidgetTree->RootWidget = Root;

	// 深墨全屏底幕
	ScrimImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("StockScrim"));
	ScrimImage->SetBrush(ERUI::WhiteBrush());
	ScrimImage->SetColorAndOpacity(FLinearColor(0.004f, 0.005f, 0.008f, 0.90f));
	ScrimImage->SetVisibility(ESlateVisibility::Visible);
	{
		UCanvasPanelSlot* S = Root->AddChildToCanvas(ScrimImage);
		S->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		S->SetOffsets(FMargin(0.0f));
	}

	// 顶部 2px 通栏虹彩条
	UERPrismBar* TopPrism = WidgetTree->ConstructWidget<UERPrismBar>(UERPrismBar::StaticClass(), TEXT("StockTopPrism"));
	TopPrism->bVertical = false;
	TopPrism->BarSize = FVector2D(1920.0f, 2.0f);
	{
		UCanvasPanelSlot* S = Root->AddChildToCanvas(TopPrism);
		S->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 0.0f));
		S->SetOffsets(FMargin(0.0f, 0.0f, 0.0f, 2.0f));
	}

	UVerticalBox* MainCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("StockMainCol"));
	{
		MainColSlot = Root->AddChildToCanvas(MainCol);
		MainColSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		MainColSlot->SetOffsets(FMargin(56.0f, 28.0f, 56.0f, 28.0f));
	}

	// ---- 顶栏 ----
	{
		UHorizontalBox* HeaderRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

		USizeBox* HeaderLogoSizer = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		HeaderLogoSizer->SetWidthOverride(54.0f);
		HeaderLogoSizer->SetHeightOverride(54.0f);
		HeaderLogoSizer->SetContent(MakeLogoSeal(DetailHeaderLogoImage, 44.0f, 4.0f));
		HeaderLogoSizer->SetVisibility(ESlateVisibility::Collapsed);
		DetailHeaderLogoBox = HeaderLogoSizer;
		{
			UHorizontalBoxSlot* LS = HeaderRow->AddChildToHorizontalBox(HeaderLogoSizer);
			LS->SetVerticalAlignment(VAlign_Center);
			LS->SetPadding(FMargin(0.0f, 0.0f, 16.0f, 0.0f));
		}

		UVerticalBox* BrandCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		HeaderKickerText = ERUI::MakeText(this, INVTEXT("虹膜证券交易所  ·  实时连续竞价排行"), EERTypeScale::Micro, StockDimCol, false);
		ERUI::ApplyResonantText(HeaderKickerText, 12, false, 200, FLinearColor(0.95f, 0.95f, 0.93f, 0.62f), FVector2D(1.5f, 2.0f), 0.82f);
		BrandCol->AddChildToVerticalBox(HeaderKickerText)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 2.0f));

		HeaderTitleText = ERUI::MakeText(this, INVTEXT("银河证券 · 实时竞价行情"), EERTypeScale::Display, StockBoneCol, false);
		ERUI::ApplyResonantText(HeaderTitleText, 36, true, 120, StockBoneCol, FVector2D(2.5f, 3.5f), 0.86f);
		BrandCol->AddChildToVerticalBox(HeaderTitleText)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 2.0f));

		HeaderSubText = ERUI::MakeText(this, INVTEXT("点击任意挂牌公司行进入交互式 K 线图与五档竞价盘口"), EERTypeScale::Caption, StockDimCol, false);
		ERUI::ApplyResonantText(HeaderSubText, 13, false, 80, StockDimCol, FVector2D(1.0f, 1.5f), 0.78f);
		BrandCol->AddChildToVerticalBox(HeaderSubText);

		{
			UHorizontalBoxSlot* S = HeaderRow->AddChildToHorizontalBox(BrandCol);
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			S->SetVerticalAlignment(VAlign_Center);
		}

		// 右侧状态与操作按钮
		UHorizontalBox* RightCluster = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

		UVerticalBox* StatusCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		{
			UHorizontalBox* LiveRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
			UImage* LiveDot = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			LiveDot->SetBrush(ERUI::WhiteBrush(FVector2D(7.0f, 7.0f)));
			LiveDot->SetColorAndOpacity(StockUpCol);
			LiveRow->AddChildToHorizontalBox(LiveDot)->SetVerticalAlignment(VAlign_Center);

			UTextBlock* LiveText = ERUI::MakeText(this, INVTEXT("连续竞价中"), EERTypeScale::Caption, StockGoldCol, false);
			ERUI::ApplyResonantText(LiveText, 13, true, 140, StockGoldCol, FVector2D(1.0f, 1.5f), 0.85f);
			UHorizontalBoxSlot* LS = LiveRow->AddChildToHorizontalBox(LiveText);
			LS->SetPadding(FMargin(8.0f, 0.0f, 0.0f, 0.0f));
			LS->SetVerticalAlignment(VAlign_Center);
			StatusCol->AddChildToVerticalBox(LiveRow)->SetHorizontalAlignment(HAlign_Right);

			TotalMarketCapHeaderText = ERUI::MakeText(this, INVTEXT("三家总市值 3.80 万亿"), EERTypeScale::Body, StockBoneCol, false);
			ERUI::ApplyResonantText(TotalMarketCapHeaderText, 16, true, 80, StockBoneCol, FVector2D(1.5f, 2.0f), 0.85f);
			UVerticalBoxSlot* CS = StatusCol->AddChildToVerticalBox(TotalMarketCapHeaderText);
			CS->SetHorizontalAlignment(HAlign_Right);
			CS->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 0.0f));
		}
		RightCluster->AddChildToHorizontalBox(StatusCol)->SetVerticalAlignment(VAlign_Center);

		BackToOverviewButton = UERActionButton::Make(this, INVTEXT("返回竞价排行"), 16, false, false);
		BackToOverviewButton->SetResonantHudStyle(true, false);
		BackToOverviewButton->SetNativeClick([this]() { ShowOverview(); });
		BackToOverviewButton->SetVisibility(ESlateVisibility::Collapsed);
		{
			UHorizontalBoxSlot* S = RightCluster->AddChildToHorizontalBox(BackToOverviewButton);
			S->SetVerticalAlignment(VAlign_Center);
			S->SetPadding(FMargin(24.0f, 0.0f, 0.0f, 0.0f));
		}

		CloseButton = UERActionButton::Make(this, INVTEXT("关闭 [TAB]"), 16, false, true);
		CloseButton->SetResonantHudStyle(true, false);
		CloseButton->SetNativeClick([this]() { ClosePanel(); });
		{
			UHorizontalBoxSlot* S = RightCluster->AddChildToHorizontalBox(CloseButton);
			S->SetVerticalAlignment(VAlign_Center);
			S->SetPadding(FMargin(18.0f, 0.0f, 0.0f, 0.0f));
		}

		HeaderRow->AddChildToHorizontalBox(RightCluster)->SetVerticalAlignment(VAlign_Center);
		MainCol->AddChildToVerticalBox(HeaderRow)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
	}

	MainCol->AddChildToVerticalBox(MakeHairline(0.22f))->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 14.0f));

	// ---- 双页面容器 ----
	UOverlay* PageHost = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("PageHost"));
	{
		UVerticalBoxSlot* S = MainCol->AddChildToVerticalBox(PageHost);
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	OverviewPage = BuildOverviewPage();
	DetailPage = BuildDetailPage();
	DetailPage->SetVisibility(ESlateVisibility::Collapsed);

	for (UWidget* Page : { OverviewPage.Get(), DetailPage.Get() })
	{
		UOverlaySlot* OS = PageHost->AddChildToOverlay(Page);
		OS->SetHorizontalAlignment(HAlign_Fill);
		OS->SetVerticalAlignment(VAlign_Fill);
	}
	ApplyEmbeddedScreenStyle();
}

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

void UERStockMarketPanel::RefreshData()
{
	const UStockMarketSubsystem* Market = UStockMarketSubsystem::Get(this);
	if (!Market) { return; }

	if (TotalMarketCapHeaderText)
	{
		TotalMarketCapHeaderText->SetText(FText::FromString(
			FString::Printf(TEXT("总市值 %s"), *FERStockCompanyData::FormatMarketCap(Market->GetTotalMarketCap()))));
	}

	RefreshOverview(Market);
	if (bShowingDetail)
	{
		RefreshDetail(Market);
	}
}

void UERStockMarketPanel::OnOpenLongClicked()
{
	if (UStockMarketSubsystem* Market = UStockMarketSubsystem::Get(this))
	{
		Market->OpenPosition(EERStockPositionType::Long, 500, 2.0f);
	}
}

void UERStockMarketPanel::OnOpenShortClicked()
{
	if (UStockMarketSubsystem* Market = UStockMarketSubsystem::Get(this))
	{
		Market->OpenPosition(EERStockPositionType::Short, 500, 2.0f);
	}
}

void UERStockMarketPanel::OnClosePositionClicked()
{
	if (UStockMarketSubsystem* Market = UStockMarketSubsystem::Get(this))
	{
		Market->ClosePosition();
	}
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
					TEXT("当前持仓：%s 虹膜基金会（本金 %d · %.0f倍杠杆 · 开仓价 %.2f · 浮盈 %+d）"),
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
		if (OpenLongButton)      { OpenLongButton->SetIsEnabled(!bHasPos && Market->GetPrivateFunds() >= 100); }
		if (OpenShortButton)     { OpenShortButton->SetIsEnabled(!bHasPos && Market->GetPrivateFunds() >= 100); }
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

void UERStockMarketPanel::OnOverviewRowClicked0()
{
	if (OverviewRows.IsValidIndex(0) && OverviewRows[0].BoundCompanyIndex != INDEX_NONE)
	{
		OpenCompanyDetail(OverviewRows[0].BoundCompanyIndex);
	}
}

void UERStockMarketPanel::OnOverviewRowClicked1()
{
	if (OverviewRows.IsValidIndex(1) && OverviewRows[1].BoundCompanyIndex != INDEX_NONE)
	{
		OpenCompanyDetail(OverviewRows[1].BoundCompanyIndex);
	}
}

void UERStockMarketPanel::OnOverviewRowClicked2()
{
	if (OverviewRows.IsValidIndex(2) && OverviewRows[2].BoundCompanyIndex != INDEX_NONE)
	{
		OpenCompanyDetail(OverviewRows[2].BoundCompanyIndex);
	}
}
