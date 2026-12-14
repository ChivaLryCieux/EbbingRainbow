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
	// 被虹膜终端托管时按键统一由宿主 / 玩家控制器处理
	if (bEmbeddedScreenMode || bHostedInTerminal)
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
	if (bHostedInTerminal)
	{
		// 托管模式下关闭由宿主负责, 这里只停掉行情绑定
		BindMarketDelegate(false);
		bIsOpen = false;
		return;
	}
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

void UERStockMarketPanel::SetHostedInTerminal(bool bInHosted)
{
	bHostedInTerminal = bInHosted;
	ApplyHostedStyle();
}

void UERStockMarketPanel::SetHostedActive(bool bActive)
{
	if (!bHostedInTerminal) { return; }

	if (bActive)
	{
		bIsOpen = true;
		SetVisibility(ESlateVisibility::Visible);
		BindMarketDelegate(true);
		RefreshData();
	}
	else
	{
		bIsOpen = false;
		BindMarketDelegate(false);
		SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UERStockMarketPanel::ApplyHostedStyle()
{
	if (!bHostedInTerminal)
	{
		ApplyEmbeddedScreenStyle();
		return;
	}

	// 宿主提供底幕与顶栏: 自身只保留内容区
	if (ScrimImage)
	{
		ScrimImage->SetColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.0f));
	}
	if (TopPrismBar)
	{
		TopPrismBar->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (HeaderRowWidget)
	{
		HeaderRowWidget->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (HeaderRuleWidget)
	{
		HeaderRuleWidget->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (CloseButton)
	{
		CloseButton->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (BackToOverviewButton)
	{
		BackToOverviewButton->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (MainColSlot)
	{
		MainColSlot->SetOffsets(FMargin(0.0f));
	}
}

void UERStockMarketPanel::ApplyEmbeddedScreenStyle()
{
	if (bHostedInTerminal)
	{
		ApplyHostedStyle();
		return;
	}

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
	TopPrismBar = TopPrism;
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
		HeaderRowWidget = HeaderRow;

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

	UImage* HeaderRule = MakeHairline(0.22f);
	HeaderRuleWidget = HeaderRule;
	MainCol->AddChildToVerticalBox(HeaderRule)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 14.0f));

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
		const URecycleUpgradeSubsystem* Upgrades = URecycleUpgradeSubsystem::Get(this);
		const int32 StakeCap = Upgrades ? Upgrades->GetStockPositionStakeCap() : 500;
		const float Leverage = Upgrades ? Upgrades->GetStockLeverage() : 2.0f;
		Market->OpenPosition(EERStockPositionType::Long, StakeCap, Leverage);
	}
}

void UERStockMarketPanel::OnOpenShortClicked()
{
	if (UStockMarketSubsystem* Market = UStockMarketSubsystem::Get(this))
	{
		const URecycleUpgradeSubsystem* Upgrades = URecycleUpgradeSubsystem::Get(this);
		const int32 StakeCap = Upgrades ? Upgrades->GetStockPositionStakeCap() : 500;
		const float Leverage = Upgrades ? Upgrades->GetStockLeverage() : 2.0f;
		Market->OpenPosition(EERStockPositionType::Short, StakeCap, Leverage);
	}
}

void UERStockMarketPanel::OnClosePositionClicked()
{
	if (UStockMarketSubsystem* Market = UStockMarketSubsystem::Get(this))
	{
		Market->ClosePosition();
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
