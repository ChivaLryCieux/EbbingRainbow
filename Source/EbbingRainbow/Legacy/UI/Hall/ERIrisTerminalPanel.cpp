// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/UI/Hall/ERIrisTerminalPanel.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Legacy/DroneSystem/RecycleStashSubsystem.h"
#include "Legacy/DroneSystem/RecycleUpgradeSubsystem.h"
#include "Engine/World.h"
#include "Legacy/Stock/StockMarketSubsystem.h"
#include "UI/Common/ERActionButton.h"
#include "UI/Common/ERUIStatics.h"
#include "UI/Common/ERUITheme.h"
#include "UI/Primitives/ERTechPrimitives.h"
#include "Legacy/UI/Stock/ERStockMarketPanel.h"
#include "Legacy/UI/Stock/ERStockMarketPanelInternal.h"

using namespace ERStockPanelInternal;

namespace
{
	const FLinearColor TerminalCardFill(0.012f, 0.014f, 0.020f, 0.94f);
	const FLinearColor TerminalCardEdge(0.92f, 0.92f, 0.90f, 0.16f);
	const FLinearColor TerminalPrivateCol(0.05f, 0.56f, 0.94f, 1.0f);
	const FLinearColor TerminalDangerCol(0.86f, 0.30f, 0.26f, 1.0f);
	const FLinearColor TerminalPipOff(0.92f, 0.92f, 0.90f, 0.18f);
}

// ============================================================================
// 页签 → 目录映射（纯逻辑）
// ============================================================================

namespace ERIrisTerminalLayout
{
	FString GetTabDisplayName(const EIrisTerminalTab Tab)
	{
		switch (Tab)
		{
		case EIrisTerminalTab::Gear:   return TEXT("装备改装");
		case EIrisTerminalTab::Fleet:  return TEXT("无人机编队");
		case EIrisTerminalTab::Codex:  return TEXT("回收图鉴");
		case EIrisTerminalTab::Market: return TEXT("虹膜股市");
		default:                       return TEXT("未知页签");
		}
	}

	TArray<ERecycleUpgradeTree> GetTreesForTab(const EIrisTerminalTab Tab)
	{
		switch (Tab)
		{
		case EIrisTerminalTab::Gear:
			return { ERecycleUpgradeTree::SoloNightGear, ERecycleUpgradeTree::PulseScan };
		case EIrisTerminalTab::Fleet:
			return { ERecycleUpgradeTree::DroneFleetWinch };
		case EIrisTerminalTab::Market:
			return { ERecycleUpgradeTree::FinanceOps };
		default:
			return {};
		}
	}

	TArray<ERecycleUpgradeId> GetUpgradeIdsForTab(const EIrisTerminalTab Tab)
	{
		TArray<ERecycleUpgradeId> Out;
		for (const ERecycleUpgradeTree Tree : GetTreesForTab(Tab))
		{
			Out.Append(ERecycleUpgradeCatalog::GetIdsInTree(Tree));
		}
		return Out;
	}

	TArray<ERecycleJunkType> GetCodexTypes()
	{
		return ERecycleJunkCatalog::GetAllTypes();
	}

	FString GetTraitLabel(const ERecycleJunkType Type)
	{
		const FRecycleJunkTypeInfo& Info = ERecycleJunkCatalog::GetInfo(Type);
		TArray<FString> Parts;
		if (Info.HasTrait(ERecycleJunkTrait::ExtremelyHeavy)) { Parts.Add(TEXT("极重")); }
		if (Info.HasTrait(ERecycleJunkTrait::ExtremelyFragile)) { Parts.Add(TEXT("极脆")); }
		if (Info.HasTrait(ERecycleJunkTrait::LowFrequencyRadiation)) { Parts.Add(TEXT("低频辐射")); }
		if (Info.HasTrait(ERecycleJunkTrait::Anomaly)) { Parts.Add(TEXT("异象")); }
		return Parts.Num() > 0 ? FString::Join(Parts, TEXT(" · ")) : TEXT("—");
	}

	bool ValidateLayout(FString& OutError)
	{
		TSet<ERecycleUpgradeId> SeenUpgrades;
		for (int32 TabIndex = 0; TabIndex < TabCount; ++TabIndex)
		{
			const TArray<ERecycleUpgradeId> Ids = GetUpgradeIdsForTab(static_cast<EIrisTerminalTab>(TabIndex));
			for (const ERecycleUpgradeId Id : Ids)
			{
				if (SeenUpgrades.Contains(Id))
				{
					OutError = FString::Printf(TEXT("upgrade %d appears in more than one tab"), static_cast<int32>(Id));
					return false;
				}
				SeenUpgrades.Add(Id);
			}
		}

		if (SeenUpgrades.Num() != ERecycleUpgradeCatalog::ExpectedUpgradeCount)
		{
			OutError = FString::Printf(TEXT("tab coverage=%d expected=%d"),
				SeenUpgrades.Num(), ERecycleUpgradeCatalog::ExpectedUpgradeCount);
			return false;
		}
		for (const ERecycleUpgradeId Id : ERecycleUpgradeCatalog::GetAllIds())
		{
			if (!SeenUpgrades.Contains(Id))
			{
				OutError = FString::Printf(TEXT("upgrade %d is not reachable from any tab"), static_cast<int32>(Id));
				return false;
			}
		}

		const TArray<ERecycleJunkType> CodexTypes = GetCodexTypes();
		if (CodexTypes.Num() != ERecycleJunkCatalog::ExpectedTypeCount)
		{
			OutError = FString::Printf(TEXT("codex types=%d expected=%d"),
				CodexTypes.Num(), ERecycleJunkCatalog::ExpectedTypeCount);
			return false;
		}
		TSet<ERecycleJunkType> SeenTypes;
		for (const ERecycleJunkType Type : CodexTypes)
		{
			if (SeenTypes.Contains(Type))
			{
				OutError = FString::Printf(TEXT("codex type %d duplicated"), static_cast<int32>(Type));
				return false;
			}
			SeenTypes.Add(Type);
		}
		return true;
	}
}

// ============================================================================
// 生命周期
// ============================================================================

TSharedRef<SWidget> UERIrisTerminalPanel::RebuildWidget()
{
	SetIsFocusable(true);
	if (!bBuilt)
	{
		bBuilt = true;
		BuildLayout();
	}
	return Super::RebuildWidget();
}

void UERIrisTerminalPanel::NativeConstruct()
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
		BindDelegates(true);
		RefreshAll();
	}
}

void UERIrisTerminalPanel::NativeDestruct()
{
	BindDelegates(false);
	Super::NativeDestruct();
}

FReply UERIrisTerminalPanel::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	// 3D 场景化嵌入时按键由玩家控制器统一处理 (Esc 逐层回退 / 退出推镜)
	if (bEmbeddedScreenMode || !bIsOpen)
	{
		return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
	}

	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Escape)
	{
		if (!HandleBackAction())
		{
			ClosePanel();
		}
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

void UERIrisTerminalPanel::BindDelegates(const bool bBind)
{
	if (URecycleUpgradeSubsystem* Upgrades = URecycleUpgradeSubsystem::Get(this))
	{
		if (bBind)
		{
			if (!UpgradeChangedHandle.IsValid())
			{
				UpgradeChangedHandle = Upgrades->OnUpgradesChanged.AddUObject(this, &UERIrisTerminalPanel::RefreshAll);
			}
		}
		else if (UpgradeChangedHandle.IsValid())
		{
			Upgrades->OnUpgradesChanged.Remove(UpgradeChangedHandle);
			UpgradeChangedHandle.Reset();
		}
	}

	if (UStockMarketSubsystem* Market = UStockMarketSubsystem::Get(this))
	{
		if (bBind)
		{
			if (!MarketUpdateHandle.IsValid())
			{
				MarketUpdateHandle = Market->OnMarketUpdated.AddUObject(this, &UERIrisTerminalPanel::RefreshHeader);
			}
		}
		else if (MarketUpdateHandle.IsValid())
		{
			Market->OnMarketUpdated.Remove(MarketUpdateHandle);
			MarketUpdateHandle.Reset();
		}
	}
}

void UERIrisTerminalPanel::OpenPanel()
{
	bIsOpen = true;
	SetVisibility(ESlateVisibility::Visible);
	BindDelegates(true);
	ShowTab(ActiveTab);
	RefreshAll();
	ApplyEmbeddedScreenStyle();
	if (!bEmbeddedScreenMode)
	{
		SetKeyboardFocus();
	}
}

void UERIrisTerminalPanel::ClosePanel()
{
	if (bEmbeddedScreenMode)
	{
		// 嵌入式 3D 屏幕:「离开终端」按钮只请求退出推镜(与 Esc 键路径一致),
		// 面板常驻屏幕作环境显示;若在此折叠自身,WidgetComponent 将黑屏且无处重开。
		OnPanelClosed.Broadcast();
		return;
	}
	if (!bIsOpen) { return; }
	bIsOpen = false;
	BindDelegates(false);
	if (HostedStockPanel)
	{
		HostedStockPanel->SetHostedActive(false);
	}
	SetVisibility(ESlateVisibility::Collapsed);
	OnPanelClosed.Broadcast();
}

void UERIrisTerminalPanel::SetEmbeddedScreenMode(const bool bInEmbedded)
{
	bEmbeddedScreenMode = bInEmbedded;
	ApplyEmbeddedScreenStyle();
}

void UERIrisTerminalPanel::ApplyEmbeddedScreenStyle()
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
		CloseButton->SetLabel(bEmbeddedScreenMode ? INVTEXT("离开终端 [ESC]") : INVTEXT("关闭 [ESC]"));
	}
}

bool UERIrisTerminalPanel::HandleBackAction()
{
	if (ActiveTab == EIrisTerminalTab::Market && HostedStockPanel && HostedStockPanel->IsShowingDetail())
	{
		HostedStockPanel->ShowOverview();
		RefreshMarketToolbar();
		return true;
	}
	return false;
}

// ============================================================================
// 通用构件
// ============================================================================

UTextBlock* UERIrisTerminalPanel::MakeLine(const FText& Text, const int32 FontSize, const bool bBold,
	const FLinearColor Color, const int32 Tracking)
{
	UTextBlock* TB = ERUI::MakeText(this, Text, EERTypeScale::Body, Color, false);
	ERUI::ApplyResonantText(TB, FontSize, bBold, Tracking, Color, FVector2D(1.0f, 1.5f), 0.82f);
	return TB;
}

UImage* UERIrisTerminalPanel::MakeHairline(const float Alpha)
{
	UImage* Line = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	Line->SetBrush(ERUI::WhiteBrush(FVector2D(1.0f, 1.0f)));
	Line->SetColorAndOpacity(FLinearColor(0.95f, 0.95f, 0.93f, Alpha));
	Line->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	return Line;
}

UWidget* UERIrisTerminalPanel::MakeSectionHeader(const FText& Title)
{
	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	UTextBlock* Label = MakeLine(Title, 13, true, StockGoldCol, 160);
	Box->AddChildToVerticalBox(Label)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
	Box->AddChildToVerticalBox(MakeHairline(0.18f));
	return Box;
}

void UERIrisTerminalPanel::StyleTabButton(UButton* Button, const bool bSelected) const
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

// ============================================================================
// 布局
// ============================================================================

void UERIrisTerminalPanel::BuildLayout()
{
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("IrisTerminalRoot"));
	WidgetTree->RootWidget = Root;

	// 深墨全屏底幕
	ScrimImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("IrisTerminalScrim"));
	ScrimImage->SetBrush(ERUI::WhiteBrush());
	ScrimImage->SetColorAndOpacity(FLinearColor(0.004f, 0.005f, 0.008f, 0.90f));
	{
		UCanvasPanelSlot* S = Root->AddChildToCanvas(ScrimImage);
		S->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		S->SetOffsets(FMargin(0.0f));
	}

	// 顶部 2px 通栏虹彩条
	TopPrism = WidgetTree->ConstructWidget<UERPrismBar>(UERPrismBar::StaticClass(), TEXT("IrisTerminalTopPrism"));
	TopPrism->bVertical = false;
	TopPrism->BarSize = FVector2D(1920.0f, 2.0f);
	{
		UCanvasPanelSlot* S = Root->AddChildToCanvas(TopPrism);
		S->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 0.0f));
		S->SetOffsets(FMargin(0.0f, 0.0f, 0.0f, 2.0f));
	}

	UVerticalBox* MainCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("IrisTerminalMainCol"));
	{
		MainColSlot = Root->AddChildToCanvas(MainCol);
		MainColSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		MainColSlot->SetOffsets(FMargin(56.0f, 28.0f, 56.0f, 28.0f));
	}

	// ---- 顶栏 ----
	{
		UHorizontalBox* HeaderRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

		UVerticalBox* BrandCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		HeaderKickerText = MakeLine(INVTEXT("虹膜基金会总署  ·  局外整备与证券终端"), 12, false,
			FLinearColor(0.95f, 0.95f, 0.93f, 0.62f), 200);
		BrandCol->AddChildToVerticalBox(HeaderKickerText)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 2.0f));

		HeaderTitleText = MakeLine(INVTEXT("虹膜终端"), 36, true, StockBoneCol, 120);
		ERUI::ApplyResonantText(HeaderTitleText, 36, true, 120, StockBoneCol, FVector2D(2.5f, 3.5f), 0.86f);
		BrandCol->AddChildToVerticalBox(HeaderTitleText)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 2.0f));

		HeaderSubText = MakeLine(INVTEXT("装备改装 · 无人机编队 · 回收图鉴 · 虹膜股市"), 13, false, StockDimCol, 80);
		BrandCol->AddChildToVerticalBox(HeaderSubText);

		{
			UHorizontalBoxSlot* S = HeaderRow->AddChildToHorizontalBox(BrandCol);
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			S->SetVerticalAlignment(VAlign_Center);
		}

		UHorizontalBox* RightCluster = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

		UVerticalBox* StatusCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		AssetLineText = MakeLine(INVTEXT("公账 0  ·  私房钱 0  ·  稽查风险 0%"), 16, true, StockBoneCol, 60);
		{
			UVerticalBoxSlot* S = StatusCol->AddChildToVerticalBox(AssetLineText);
			S->SetHorizontalAlignment(HAlign_Right);
		}
		AssetSubLineText = MakeLine(INVTEXT("氧气 0.0 天  ·  电量 0.0 天  ·  库存 0 件"), 13, false, StockDimCol, 40);
		{
			UVerticalBoxSlot* S = StatusCol->AddChildToVerticalBox(AssetSubLineText);
			S->SetHorizontalAlignment(HAlign_Right);
			S->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 0.0f));
		}
		RightCluster->AddChildToHorizontalBox(StatusCol)->SetVerticalAlignment(VAlign_Center);

		LaunchButton = UERActionButton::Make(this, INVTEXT("出击回收"), 16, false, true);
		LaunchButton->SetResonantHudStyle(true, false);
		LaunchButton->SetNativeClick([this]() { OnLaunchRecycleRequested.Broadcast(); });
		{
			UHorizontalBoxSlot* S = RightCluster->AddChildToHorizontalBox(LaunchButton);
			S->SetVerticalAlignment(VAlign_Center);
			S->SetPadding(FMargin(24.0f, 0.0f, 0.0f, 0.0f));
		}

		CloseButton = UERActionButton::Make(this, INVTEXT("关闭 [ESC]"), 16, false, true);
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

	MainCol->AddChildToVerticalBox(MakeHairline(0.22f))->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));

	// ---- 页签行 ----
	{
		UHorizontalBox* TabRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		Tabs.Reset();

		for (int32 Index = 0; Index < ERIrisTerminalLayout::TabCount; ++Index)
		{
			const EIrisTerminalTab Tab = static_cast<EIrisTerminalTab>(Index);

			UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
			StyleTabButton(Button, Index == 0);

			UBorder* Pad = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
			Pad->SetBrush(ERUI::TransparentBrush());
			Pad->SetBrushColor(FLinearColor::Transparent);
			Pad->SetPadding(FMargin(18.0f, 9.0f));
			Pad->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

			UHorizontalBox* Inner = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
			UImage* ActiveBar = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			ActiveBar->SetBrush(ERUI::WhiteBrush(FVector2D(3.0f, 20.0f)));
			ActiveBar->SetColorAndOpacity(StockGoldCol);
			{
				UHorizontalBoxSlot* S = Inner->AddChildToHorizontalBox(ActiveBar);
				S->SetVerticalAlignment(VAlign_Center);
				S->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));
			}

			UTextBlock* Label = MakeLine(
				FText::FromString(ERIrisTerminalLayout::GetTabDisplayName(Tab)), 18, true, StockBoneCol, 100);
			Inner->AddChildToHorizontalBox(Label)->SetVerticalAlignment(VAlign_Center);

			Pad->SetContent(Inner);
			Button->SetContent(Pad);

			switch (Index)
			{
			case 0: Button->OnClicked.AddDynamic(this, &UERIrisTerminalPanel::OnTabClicked0); break;
			case 1: Button->OnClicked.AddDynamic(this, &UERIrisTerminalPanel::OnTabClicked1); break;
			case 2: Button->OnClicked.AddDynamic(this, &UERIrisTerminalPanel::OnTabClicked2); break;
			default: Button->OnClicked.AddDynamic(this, &UERIrisTerminalPanel::OnTabClicked3); break;
			}

			FTabWidgets TabWidgets;
			TabWidgets.Tab = Tab;
			TabWidgets.Button = Button;
			TabWidgets.ActiveBar = ActiveBar;
			TabWidgets.LabelText = Label;
			Tabs.Add(TabWidgets);

			TabRow->AddChildToHorizontalBox(Button)->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));
		}

		USpacer* Fill = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass());
		{
			UHorizontalBoxSlot* S = TabRow->AddChildToHorizontalBox(Fill);
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}

		StatusText = MakeLine(INVTEXT("选择页签查看改装、编队、图鉴与行情"), 13, false, StockDimCol, 40);
		TabRow->AddChildToHorizontalBox(StatusText)->SetVerticalAlignment(VAlign_Center);

		MainCol->AddChildToVerticalBox(TabRow)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
	}

	// ---- 四个页面 ----
	UOverlay* PageHost = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("IrisTerminalPageHost"));
	{
		UVerticalBoxSlot* S = MainCol->AddChildToVerticalBox(PageHost);
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	GearPage = BuildUpgradePage(EIrisTerminalTab::Gear);
	FleetPage = BuildUpgradePage(EIrisTerminalTab::Fleet);
	CodexPage = BuildCodexPage();
	MarketPage = BuildMarketPage();

	for (UWidget* Page : { GearPage.Get(), FleetPage.Get(), CodexPage.Get(), MarketPage.Get() })
	{
		if (!Page) { continue; }
		UOverlaySlot* OS = PageHost->AddChildToOverlay(Page);
		OS->SetHorizontalAlignment(HAlign_Fill);
		OS->SetVerticalAlignment(VAlign_Fill);
	}

	ApplyEmbeddedScreenStyle();
	ShowTab(ActiveTab);
}

UWidget* UERIrisTerminalPanel::BuildUpgradePage(const EIrisTerminalTab Tab)
{
	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());

	for (const ERecycleUpgradeTree Tree : ERIrisTerminalLayout::GetTreesForTab(Tab))
	{
		Box->AddChildToVerticalBox(MakeSectionHeader(
			FText::FromString(ERecycleUpgradeCatalog::GetTreeDisplayName(Tree))))->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));

		for (const ERecycleUpgradeId Id : ERecycleUpgradeCatalog::GetIdsInTree(Tree))
		{
			BuildUpgradeCard(Box, Id);
		}
	}
	return Box;
}

void UERIrisTerminalPanel::BuildUpgradeCard(UVerticalBox* Parent, const ERecycleUpgradeId Id)
{
	const FRecycleUpgradeDef& Def = ERecycleUpgradeCatalog::GetInfo(Id);
	const bool bPrivate = Def.Currency == ERecycleCurrencyTrack::PrivateFunds;

	UBorder* Card = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	Card->SetBrush(ERUI::RoundedBrush(0.0f, TerminalCardFill, 1.0f, TerminalCardEdge));
	Card->SetPadding(FMargin(20.0f, 12.0f));

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

	FUpgradeCardWidgets Widgets;
	Widgets.Id = Id;

	// 左：名称 / 货币轨 / 摘要 / 当前与下一级效果
	UVerticalBox* Left = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	{
		UHorizontalBox* NameRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		Widgets.NameText = MakeLine(FText::FromString(Def.DisplayName), 18, true, StockBoneCol, 60);
		NameRow->AddChildToHorizontalBox(Widgets.NameText)->SetVerticalAlignment(VAlign_Center);

		Widgets.CurrencyText = MakeLine(
			FText::FromString(ERecycleUpgradeCatalog::GetCurrencyDisplayName(Def.Currency)),
			12, false, bPrivate ? TerminalPrivateCol : StockGoldCol, 120);
		{
			UHorizontalBoxSlot* S = NameRow->AddChildToHorizontalBox(Widgets.CurrencyText);
			S->SetVerticalAlignment(VAlign_Center);
			S->SetPadding(FMargin(12.0f, 0.0f, 0.0f, 0.0f));
		}
		Left->AddChildToVerticalBox(NameRow)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 4.0f));

		Widgets.SummaryText = MakeLine(FText::FromString(Def.Summary), 13, false, StockDimCol, 30);
		Widgets.SummaryText->SetAutoWrapText(true);
		Left->AddChildToVerticalBox(Widgets.SummaryText)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));

		Widgets.CurrentText = MakeLine(FText::GetEmpty(), 13, false, StockBoneCol, 30);
		Widgets.CurrentText->SetAutoWrapText(true);
		Left->AddChildToVerticalBox(Widgets.CurrentText)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 2.0f));

		Widgets.NextText = MakeLine(FText::GetEmpty(), 13, false, StockGoldCol, 30);
		Widgets.NextText->SetAutoWrapText(true);
		Left->AddChildToVerticalBox(Widgets.NextText);

		UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Left);
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetVerticalAlignment(VAlign_Center);
	}

	// 右：等级刻度 / 价格 / 购买按钮 / 不可买原因
	USizeBox* RightSizer = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	RightSizer->SetWidthOverride(300.0f);
	UVerticalBox* Right = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());

	{
		UHorizontalBox* LevelRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		for (int32 PipIndex = 0; PipIndex < Def.MaxLevel; ++PipIndex)
		{
			USizeBox* PipSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			PipSize->SetWidthOverride(22.0f);
			PipSize->SetHeightOverride(6.0f);

			UImage* Pip = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			Pip->SetBrush(ERUI::WhiteBrush(FVector2D(22.0f, 6.0f)));
			Pip->SetColorAndOpacity(TerminalPipOff);
			PipSize->SetContent(Pip);

			UHorizontalBoxSlot* S = LevelRow->AddChildToHorizontalBox(PipSize);
			S->SetVerticalAlignment(VAlign_Center);
			S->SetPadding(FMargin(0.0f, 0.0f, 4.0f, 0.0f));
			Widgets.Pips.Add(Pip);
		}

		Widgets.LevelText = MakeLine(FText::GetEmpty(), 12, false, StockDimCol, 60);
		LevelRow->AddChildToHorizontalBox(Widgets.LevelText)->SetVerticalAlignment(VAlign_Center);
		Right->AddChildToVerticalBox(LevelRow)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
	}

	Widgets.CostText = MakeLine(FText::GetEmpty(), 14, true, StockBoneCol, 40);
	Right->AddChildToVerticalBox(Widgets.CostText)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));

	Widgets.BuyButton = UERActionButton::Make(this,
		Def.bRepeatableService ? INVTEXT("购买服务") : INVTEXT("升级"), 14, false, false);
	Widgets.BuyButton->SetResonantHudStyle(true, false);
	Widgets.BuyButton->SetMinSize(132.0f, 34.0f);
	Widgets.BuyButton->SetNativeClick([this, Id]() { HandlePurchase(Id); });
	Right->AddChildToVerticalBox(Widgets.BuyButton)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 4.0f));

	Widgets.ReasonText = MakeLine(FText::GetEmpty(), 11, false, TerminalDangerCol, 30);
	Widgets.ReasonText->SetAutoWrapText(true);
	Right->AddChildToVerticalBox(Widgets.ReasonText);

	RightSizer->SetContent(Right);
	{
		UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(RightSizer);
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(24.0f, 0.0f, 0.0f, 0.0f));
	}

	Card->SetContent(Row);
	Parent->AddChildToVerticalBox(Card)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));

	UpgradeCards.Add(Widgets);
}

void UERIrisTerminalPanel::BuildCompactUpgradeCard(UHorizontalBox* Parent, const ERecycleUpgradeId Id)
{
	const FRecycleUpgradeDef& Def = ERecycleUpgradeCatalog::GetInfo(Id);
	const bool bPrivate = Def.Currency == ERecycleCurrencyTrack::PrivateFunds;

	UBorder* Card = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	Card->SetBrush(ERUI::RoundedBrush(0.0f, TerminalCardFill, 1.0f, TerminalCardEdge));
	Card->SetPadding(FMargin(16.0f, 10.0f));

	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());

	FUpgradeCardWidgets Widgets;
	Widgets.Id = Id;

	{
		UHorizontalBox* NameRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		Widgets.NameText = MakeLine(FText::FromString(Def.DisplayName), 15, true, StockBoneCol, 60);
		NameRow->AddChildToHorizontalBox(Widgets.NameText)->SetVerticalAlignment(VAlign_Center);

		Widgets.CurrencyText = MakeLine(
			FText::FromString(ERecycleUpgradeCatalog::GetCurrencyDisplayName(Def.Currency)),
			11, false, bPrivate ? TerminalPrivateCol : StockGoldCol, 120);
		{
			UHorizontalBoxSlot* S = NameRow->AddChildToHorizontalBox(Widgets.CurrencyText);
			S->SetVerticalAlignment(VAlign_Center);
			S->SetPadding(FMargin(10.0f, 0.0f, 0.0f, 0.0f));
		}
		Box->AddChildToVerticalBox(NameRow)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 4.0f));
	}

	{
		UHorizontalBox* LevelRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		for (int32 PipIndex = 0; PipIndex < Def.MaxLevel; ++PipIndex)
		{
			USizeBox* PipSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			PipSize->SetWidthOverride(18.0f);
			PipSize->SetHeightOverride(5.0f);

			UImage* Pip = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			Pip->SetBrush(ERUI::WhiteBrush(FVector2D(18.0f, 5.0f)));
			Pip->SetColorAndOpacity(TerminalPipOff);
			PipSize->SetContent(Pip);

			UHorizontalBoxSlot* S = LevelRow->AddChildToHorizontalBox(PipSize);
			S->SetVerticalAlignment(VAlign_Center);
			S->SetPadding(FMargin(0.0f, 0.0f, 4.0f, 0.0f));
			Widgets.Pips.Add(Pip);
		}

		Widgets.LevelText = MakeLine(FText::GetEmpty(), 11, false, StockDimCol, 60);
		LevelRow->AddChildToHorizontalBox(Widgets.LevelText)->SetVerticalAlignment(VAlign_Center);
		Box->AddChildToVerticalBox(LevelRow)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 4.0f));
	}

	Widgets.CurrentText = MakeLine(FText::GetEmpty(), 12, false, StockBoneCol, 30);
	Widgets.CurrentText->SetAutoWrapText(true);
	Box->AddChildToVerticalBox(Widgets.CurrentText)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 2.0f));

	Widgets.NextText = MakeLine(FText::GetEmpty(), 12, false, StockGoldCol, 30);
	Widgets.NextText->SetAutoWrapText(true);
	Box->AddChildToVerticalBox(Widgets.NextText)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));

	{
		UHorizontalBox* BuyRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		Widgets.CostText = MakeLine(FText::GetEmpty(), 13, true, StockBoneCol, 40);
		{
			UHorizontalBoxSlot* S = BuyRow->AddChildToHorizontalBox(Widgets.CostText);
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			S->SetVerticalAlignment(VAlign_Center);
		}

		Widgets.BuyButton = UERActionButton::Make(this,
			Def.bRepeatableService ? INVTEXT("购买服务") : INVTEXT("升级"), 13, false, false);
		Widgets.BuyButton->SetResonantHudStyle(true, false);
		Widgets.BuyButton->SetMinSize(108.0f, 30.0f);
		Widgets.BuyButton->SetNativeClick([this, Id]() { HandlePurchase(Id); });
		BuyRow->AddChildToHorizontalBox(Widgets.BuyButton)->SetVerticalAlignment(VAlign_Center);
		Box->AddChildToVerticalBox(BuyRow)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 4.0f));
	}

	Widgets.ReasonText = MakeLine(FText::GetEmpty(), 11, false, TerminalDangerCol, 30);
	Widgets.ReasonText->SetAutoWrapText(true);
	Box->AddChildToVerticalBox(Widgets.ReasonText);

	Card->SetContent(Box);
	{
		UHorizontalBoxSlot* S = Parent->AddChildToHorizontalBox(Card);
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));
	}

	UpgradeCards.Add(Widgets);
}

UWidget* UERIrisTerminalPanel::BuildCodexPage()
{
	UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass());
	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Scroll->AddChild(Box);

	// 表头
	{
		UHorizontalBox* Head = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		auto AddHead = [&](const FText& Label, const float Width, const bool bFill)
		{
			UTextBlock* TB = MakeLine(Label, 12, true, StockDimCol, 80);
			if (bFill)
			{
				UHorizontalBoxSlot* S = Head->AddChildToHorizontalBox(TB);
				S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
				S->SetVerticalAlignment(VAlign_Center);
				return;
			}
			USizeBox* Sizer = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			Sizer->SetWidthOverride(Width);
			Sizer->SetContent(TB);
			Head->AddChildToHorizontalBox(Sizer)->SetVerticalAlignment(VAlign_Center);
		};

		AddHead(INVTEXT("物资"), 0.0f, true);
		AddHead(INVTEXT("完好估值"), 100.0f, false);
		AddHead(INVTEXT("质量"), 90.0f, false);
		AddHead(INVTEXT("词条"), 180.0f, false);
		AddHead(INVTEXT("氧气/天"), 90.0f, false);
		AddHead(INVTEXT("电量/天"), 90.0f, false);
		AddHead(INVTEXT("库存"), 80.0f, false);
		AddHead(INVTEXT("库存估值"), 110.0f, false);

		Box->AddChildToVerticalBox(Head)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
	}

	const ERecycleJunkTier Tiers[] = {
		ERecycleJunkTier::T1Scrap,
		ERecycleJunkTier::T2Industrial,
		ERecycleJunkTier::T3Precision,
		ERecycleJunkTier::T4Anomaly
	};

	const TArray<ERecycleJunkType> AllTypes = ERIrisTerminalLayout::GetCodexTypes();
	for (const ERecycleJunkTier Tier : Tiers)
	{
		Box->AddChildToVerticalBox(MakeSectionHeader(
			FText::FromString(ERecycleJunkCatalog::GetTierShortLabel(Tier))))->SetPadding(FMargin(0.0f, 6.0f, 0.0f, 6.0f));

		for (const ERecycleJunkType Type : AllTypes)
		{
			if (ERecycleJunkCatalog::GetInfo(Type).Tier == Tier)
			{
				BuildCodexRow(Box, Type);
			}
		}
	}
	return Scroll;
}

void UERIrisTerminalPanel::BuildCodexRow(UVerticalBox* Parent, const ERecycleJunkType Type)
{
	const FRecycleJunkTypeInfo& Info = ERecycleJunkCatalog::GetInfo(Type);

	UBorder* RowBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	RowBorder->SetBrush(ERUI::TransparentBrush());
	RowBorder->SetBrushColor(FLinearColor::Transparent);
	RowBorder->SetPadding(FMargin(0.0f, 5.0f));
	RowBorder->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

	FCodexRowWidgets Widgets;
	Widgets.Type = Type;

	auto AddCell = [&](UTextBlock* TB, const float Width, const bool bFill)
	{
		if (bFill)
		{
			UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(TB);
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			S->SetVerticalAlignment(VAlign_Center);
			return;
		}
		USizeBox* Sizer = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		Sizer->SetWidthOverride(Width);
		Sizer->SetContent(TB);
		Row->AddChildToHorizontalBox(Sizer)->SetVerticalAlignment(VAlign_Center);
	};

	Widgets.NameText = MakeLine(FText::FromString(Info.DisplayName), 14, true, StockBoneCol, 40);
	AddCell(Widgets.NameText, 0.0f, true);

	Widgets.ValueText = MakeLine(FText::FromString(FString::Printf(TEXT("%d"), Info.BaseValue)), 13, false, StockBoneCol, 30);
	AddCell(Widgets.ValueText, 100.0f, false);

	Widgets.MassText = MakeLine(FText::FromString(FString::Printf(TEXT("%.1f kg"), Info.MassKg)), 13, false, StockDimCol, 30);
	AddCell(Widgets.MassText, 90.0f, false);

	Widgets.TraitText = MakeLine(FText::FromString(ERIrisTerminalLayout::GetTraitLabel(Type)), 12, false, StockGoldCol, 30);
	AddCell(Widgets.TraitText, 180.0f, false);

	Widgets.OxygenText = MakeLine(FText::FromString(FString::Printf(TEXT("%.1f"), Info.OxygenDays)), 13, false, StockDimCol, 30);
	AddCell(Widgets.OxygenText, 90.0f, false);

	Widgets.PowerText = MakeLine(FText::FromString(FString::Printf(TEXT("%.1f"), Info.PowerDays)), 13, false, StockDimCol, 30);
	AddCell(Widgets.PowerText, 90.0f, false);

	Widgets.StockCountText = MakeLine(FText::GetEmpty(), 13, true, StockBoneCol, 30);
	AddCell(Widgets.StockCountText, 80.0f, false);

	Widgets.StockValueText = MakeLine(FText::GetEmpty(), 13, false, StockDimCol, 30);
	AddCell(Widgets.StockValueText, 110.0f, false);

	RowBorder->SetContent(Row);
	Parent->AddChildToVerticalBox(RowBorder);

	CodexRows.Add(Widgets);
}

UWidget* UERIrisTerminalPanel::BuildMarketPage()
{
	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());

	// 经营与金融特权条
	{
		UHorizontalBox* PrivRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		for (const ERecycleUpgradeId Id : ERecycleUpgradeCatalog::GetIdsInTree(ERecycleUpgradeTree::FinanceOps))
		{
			BuildCompactUpgradeCard(PrivRow, Id);
		}
		Box->AddChildToVerticalBox(PrivRow)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
	}

	// 工具条：详情页返回按钮 + 提示
	{
		UHorizontalBox* Toolbar = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

		MarketBackButton = UERActionButton::Make(this, INVTEXT("返回行情总览"), 14, false, false);
		MarketBackButton->SetResonantHudStyle(true, false);
		MarketBackButton->SetNativeClick([this]()
		{
			if (HostedStockPanel)
			{
				HostedStockPanel->ShowOverview();
			}
			RefreshMarketToolbar();
		});
		MarketBackButton->SetVisibility(ESlateVisibility::Collapsed);
		{
			UHorizontalBoxSlot* S = Toolbar->AddChildToHorizontalBox(MarketBackButton);
			S->SetVerticalAlignment(VAlign_Center);
			S->SetPadding(FMargin(0.0f, 0.0f, 16.0f, 0.0f));
		}

		MarketHintText = MakeLine(INVTEXT("点击任意挂牌公司行进入交互式 K 线图与五档竞价盘口"), 12, false, StockDimCol, 40);
		{
			UHorizontalBoxSlot* S = Toolbar->AddChildToHorizontalBox(MarketHintText);
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			S->SetVerticalAlignment(VAlign_Center);
		}

		Box->AddChildToVerticalBox(Toolbar)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
	}

	// 托管股市面板（被托管模式：隐藏其自身顶栏与关闭按钮）
	UOverlay* StockHost = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("IrisTerminalStockHost"));
	if (UWorld* World = GetWorld())
	{
		HostedStockPanel = CreateWidget<UERStockMarketPanel>(World, UERStockMarketPanel::StaticClass());
		if (HostedStockPanel)
		{
			HostedStockPanel->SetEmbeddedScreenMode(true);
			HostedStockPanel->SetHostedInTerminal(true);
			HostedStockPanel->SetVisibility(ESlateVisibility::Collapsed);
			UOverlaySlot* OS = StockHost->AddChildToOverlay(HostedStockPanel);
			OS->SetHorizontalAlignment(HAlign_Fill);
			OS->SetVerticalAlignment(VAlign_Fill);
		}
	}
	{
		UVerticalBoxSlot* S = Box->AddChildToVerticalBox(StockHost);
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	return Box;
}

// ============================================================================
// 页签与刷新
// ============================================================================

void UERIrisTerminalPanel::ShowTab(const EIrisTerminalTab Tab)
{
	ActiveTab = Tab;

	auto SetPageVisible = [](UWidget* Page, const bool bVisible)
	{
		if (Page)
		{
			// 页面内含滚动区与可点按钮, 必须保持 Visible 才能接收鼠标
			Page->SetVisibility(bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		}
	};

	SetPageVisible(GearPage, Tab == EIrisTerminalTab::Gear);
	SetPageVisible(FleetPage, Tab == EIrisTerminalTab::Fleet);
	SetPageVisible(CodexPage, Tab == EIrisTerminalTab::Codex);
	SetPageVisible(MarketPage, Tab == EIrisTerminalTab::Market);

	if (HostedStockPanel)
	{
		HostedStockPanel->SetHostedActive(Tab == EIrisTerminalTab::Market);
	}

	RefreshTabs();
	RefreshMarketToolbar();
}

void UERIrisTerminalPanel::RefreshTabs()
{
	for (FTabWidgets& TabWidgets : Tabs)
	{
		const bool bSelected = TabWidgets.Tab == ActiveTab;
		StyleTabButton(TabWidgets.Button, bSelected);
		if (TabWidgets.ActiveBar)
		{
			TabWidgets.ActiveBar->SetVisibility(bSelected ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Hidden);
		}
		if (TabWidgets.LabelText)
		{
			TabWidgets.LabelText->SetColorAndOpacity(bSelected ? StockBoneCol : StockDimCol);
		}
	}
}

void UERIrisTerminalPanel::RefreshAll()
{
	RefreshHeader();
	RefreshTabs();
	RefreshUpgradeCards();
	RefreshCodex();
	RefreshMarketToolbar();
}

void UERIrisTerminalPanel::RefreshHeader()
{
	const URecycleStashSubsystem* Stash = URecycleStashSubsystem::Get(this);
	const UStockMarketSubsystem* Market = UStockMarketSubsystem::Get(this);

	const int32 Coins = Stash ? Stash->GetCoins() : 0;
	const int32 PrivateFunds = Market ? Market->GetPrivateFunds() : 0;
	const float Audit = Market ? Market->GetAuditSuspicion() : 0.0f;

	if (AssetLineText)
	{
		AssetLineText->SetText(FText::FromString(FString::Printf(
			TEXT("公账 %d  ·  私房钱 %d  ·  稽查风险 %.0f%%"), Coins, PrivateFunds, Audit)));
	}

	if (AssetSubLineText)
	{
		const float Oxygen = Stash ? Stash->GetResourceDays(ERecycleResourceKind::Oxygen) : 0.0f;
		const float Power = Stash ? Stash->GetResourceDays(ERecycleResourceKind::Power) : 0.0f;
		const int32 TotalCount = Stash ? Stash->GetTotalCount() : 0;
		const int32 TotalValue = Stash ? Stash->GetTotalValue() : 0;
		AssetSubLineText->SetText(FText::FromString(FString::Printf(
			TEXT("氧气 %.1f 天  ·  电量 %.1f 天  ·  库存 %d 件 / 估值 %d"), Oxygen, Power, TotalCount, TotalValue)));
	}

	if (LaunchButton)
	{
		const bool bShortage = Stash && Stash->HasResourceShortage();
		LaunchButton->SetLabel(bShortage ? INVTEXT("出击回收（资源短缺）") : INVTEXT("出击回收"));
	}
}

void UERIrisTerminalPanel::RefreshUpgradeCards()
{
	const URecycleUpgradeSubsystem* Upgrades = URecycleUpgradeSubsystem::Get(this);

	for (FUpgradeCardWidgets& Card : UpgradeCards)
	{
		const FRecycleUpgradeDef& Def = ERecycleUpgradeCatalog::GetInfo(Card.Id);
		const int32 Level = Upgrades ? Upgrades->GetLevel(Card.Id) : 0;
		const bool bService = Def.bRepeatableService;
		const bool bMax = Upgrades ? Upgrades->IsMaxLevel(Card.Id) : false;
		const int32 Cost = Upgrades ? Upgrades->GetNextCost(Card.Id) : Def.GetCostForNextLevel(Level);

		FString Reason;
		const bool bCanBuy = Upgrades ? Upgrades->CanPurchaseUpgrade(Card.Id, &Reason) : false;

		if (Card.LevelText)
		{
			Card.LevelText->SetText(FText::FromString(bService
				? FString::Printf(TEXT("可重复服务 · 已用 %d 次"), Upgrades ? Upgrades->GetAuditPRCount() : 0)
				: FString::Printf(TEXT("Lv %d / %d"), Level, Def.MaxLevel)));
		}

		for (int32 PipIndex = 0; PipIndex < Card.Pips.Num(); ++PipIndex)
		{
			if (Card.Pips[PipIndex])
			{
				Card.Pips[PipIndex]->SetColorAndOpacity(PipIndex < Level ? StockGoldCol : TerminalPipOff);
			}
		}

		if (Card.CurrentText)
		{
			Card.CurrentText->SetText(FText::FromString(FString::Printf(TEXT("当前 · %s"),
				*Def.GetLevelDescription(bService ? 0 : Level))));
		}

		if (Card.NextText)
		{
			FString NextLine;
			if (bService)
			{
				NextLine = FString::Printf(TEXT("效果 · %s"), *Def.GetLevelDescription(0));
			}
			else if (bMax)
			{
				NextLine = TEXT("已达最高等级");
			}
			else
			{
				NextLine = FString::Printf(TEXT("下一级 · %s"), *Def.GetLevelDescription(Level + 1));
			}
			Card.NextText->SetText(FText::FromString(NextLine));
		}

		if (Card.CostText)
		{
			FString CostLine;
			if (bMax)
			{
				CostLine = TEXT("—");
			}
			else
			{
				CostLine = FString::Printf(TEXT("%d %s"), Cost,
					*ERecycleUpgradeCatalog::GetCurrencyDisplayName(Def.Currency));
			}
			Card.CostText->SetText(FText::FromString(CostLine));
		}

		if (Card.BuyButton)
		{
			Card.BuyButton->SetLabel(bService ? INVTEXT("购买服务") : (bMax ? INVTEXT("已满级") : INVTEXT("升级")));
			Card.BuyButton->SetButtonEnabled(bCanBuy);
		}

		if (Card.ReasonText)
		{
			Card.ReasonText->SetText(FText::FromString(bCanBuy ? FString() : Reason));
		}
	}
}

void UERIrisTerminalPanel::RefreshCodex()
{
	const URecycleStashSubsystem* Stash = URecycleStashSubsystem::Get(this);

	TMap<ERecycleJunkType, int32> StockValues;
	if (Stash)
	{
		for (const FRecycleJunkStock& Stock : Stash->GetStocks())
		{
			StockValues.Add(Stock.Type, Stock.TotalValue);
		}
	}

	for (FCodexRowWidgets& Row : CodexRows)
	{
		const int32 Count = Stash ? Stash->GetCount(Row.Type) : 0;
		const int32 Value = StockValues.FindRef(Row.Type);

		if (Row.StockCountText)
		{
			Row.StockCountText->SetText(FText::FromString(FString::Printf(TEXT("%d"), Count)));
			Row.StockCountText->SetColorAndOpacity(Count > 0 ? StockGoldCol : StockDimCol);
		}
		if (Row.StockValueText)
		{
			Row.StockValueText->SetText(FText::FromString(FString::Printf(TEXT("%d"), Value)));
		}
	}
}

void UERIrisTerminalPanel::RefreshMarketToolbar()
{
	const bool bDetail = HostedStockPanel && HostedStockPanel->IsShowingDetail();
	if (MarketBackButton)
	{
		MarketBackButton->SetVisibility(bDetail ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (MarketHintText)
	{
		MarketHintText->SetText(bDetail
			? INVTEXT("交互式 K 线图与五档竞价盘口  ·  可直接做多 / 做空 / 平仓")
			: INVTEXT("点击任意挂牌公司行进入交互式 K 线图与五档竞价盘口"));
	}
}

void UERIrisTerminalPanel::HandlePurchase(const ERecycleUpgradeId Id)
{
	URecycleUpgradeSubsystem* Upgrades = URecycleUpgradeSubsystem::Get(this);
	if (!Upgrades)
	{
		SetStatusMessage(TEXT("局外成长子系统未就绪"), true);
		return;
	}

	const FRecycleUpgradeDef& Def = ERecycleUpgradeCatalog::GetInfo(Id);
	FString Reason;
	if (Upgrades->TryPurchaseUpgrade(Id, &Reason))
	{
		SetStatusMessage(Def.bRepeatableService
			? FString::Printf(TEXT("已完成 · %s"), *Def.DisplayName)
			: FString::Printf(TEXT("已完成 · %s Lv%d"), *Def.DisplayName, Upgrades->GetLevel(Id)), false);
	}
	else
	{
		SetStatusMessage(Reason.IsEmpty() ? TEXT("无法购买") : Reason, true);
	}

	RefreshAll();
}

void UERIrisTerminalPanel::SetStatusMessage(const FString& Message, const bool bIsError)
{
	if (!StatusText) { return; }
	StatusText->SetText(FText::FromString(Message));
	StatusText->SetColorAndOpacity(bIsError ? TerminalDangerCol : StockGoldCol);
}
