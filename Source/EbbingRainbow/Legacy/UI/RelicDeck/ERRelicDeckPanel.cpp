// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/UI/RelicDeck/ERRelicDeckPanel.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/MultiLineEditableTextBox.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Legacy/RelicDeck/RelicGoBoardActor.h"
#include "UI/Common/ERActionButton.h"
#include "Legacy/UI/RelicDeck/ERRelicGoBoardWidget.h"
#include "UI/Common/ERUIStatics.h"
#include "UI/Common/ERUITheme.h"

namespace
{
	const FLinearColor RelicColPlacement(0.14f, 0.62f, 1.00f, 1.0f);     // 落子：亮蔚蓝
	const FLinearColor RelicColCapture(0.94f, 0.20f, 0.18f, 1.0f);       // 围杀：朱红
	const FLinearColor RelicColManipulation(0.98f, 0.68f, 0.12f, 1.0f);  // 干涉：琥珀金
	const FLinearColor RelicColUnknown(0.45f, 0.48f, 0.54f, 1.0f);
	const FLinearColor RelicColGreen(0.16f, 0.82f, 0.44f, 1.0f);
	const FLinearColor RelicColObsidian(0.012f, 0.015f, 0.020f, 0.92f);
	const FLinearColor RelicColPlate(0.016f, 0.020f, 0.028f, 0.88f);
	const FLinearColor RelicColBone(0.94f, 0.94f, 0.92f, 1.0f);
	const FLinearColor RelicColDim(0.86f, 0.88f, 0.90f, 0.58f);

	void SetBoxFill(UHorizontalBoxSlot* Slot, float Weight)
	{
		if (!Slot) { return; }
		FSlateChildSize Rule(ESlateSizeRule::Fill);
		Rule.Value = FMath::Max(0.0001f, Weight);
		Slot->SetSize(Rule);
	}
}

TSharedRef<SWidget> UERRelicDeckPanel::RebuildWidget()
{
	SetIsFocusable(true);
	if (!bBuilt)
	{
		bBuilt = true;
		BuildLayout();
	}
	return Super::RebuildWidget();
}

void UERRelicDeckPanel::NativeConstruct()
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
		ApplyDisplayModeLayout();
		RefreshAll();
	}
}

void UERRelicDeckPanel::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!bIsOpen)
	{
		return;
	}

	if (IsAnimating())
	{
		AnimStepElapsed += InDeltaTime;
		const FRelicBoardAnimStep& CurStep = ActiveAnimQueue[CurrentAnimStepIdx];
		if (AnimStepElapsed >= CurStep.Duration)
		{
			++CurrentAnimStepIdx;
			AnimStepElapsed = 0.0f;
			++BoardSyncRevision;
			bNext3DSyncAnimate = true;
			if (!ActiveAnimQueue.IsValidIndex(CurrentAnimStepIdx))
			{
				ActiveAnimQueue.Empty();
				CurrentAnimStepIdx = 0;
				RefreshAll();
				SyncInspectorInputsFromNote();
				return;
			}
		}
		RefreshBoardVisuals();
	}
	else if (!b3DBoardMode && GoBoardWidget)
	{
		GoBoardWidget->RequestRepaint();
	}
}

FReply UERRelicDeckPanel::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (bIsOpen && InKeyEvent.GetKey() == EKeys::Escape)
	{
		if (PreviewPlayedRecordIndex != INDEX_NONE)
		{
			ClearGhostPreview();
			return FReply::Handled();
		}
		ClosePanel();
		return FReply::Handled();
	}

	if (bIsOpen && InKeyEvent.GetKey() == EKeys::SpaceBar && IsAnimating())
	{
		const bool bTypingInBox = (CustomNameInput && CustomNameInput->HasKeyboardFocus())
			|| (CustomDescInput && CustomDescInput->HasKeyboardFocus());
		if (!bTypingInBox)
		{
			SkipActiveAnimation();
			return FReply::Handled();
		}
	}

	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

bool UERRelicDeckPanel::IsPointerOverHUD() const
{
	if (!bIsOpen) { return false; }
	if (!b3DBoardMode) { return true; }

	for (const UWidget* W : {
		static_cast<const UWidget*>(TopBarBorder.Get()),
		static_cast<const UWidget*>(UsedCardsFrameBorder.Get()),
		static_cast<const UWidget*>(OutcomeBanner.Get()),
		static_cast<const UWidget*>(EnergyBoxBorder.Get()),
		static_cast<const UWidget*>(DeckBoxBorder.Get()),
		static_cast<const UWidget*>(HandRowBox.Get()),
		static_cast<const UWidget*>(EndTurnButton.Get()),
		static_cast<const UWidget*>(SideFrameBorder.Get()) })
	{
		if (W && W->IsVisible() && W->IsHovered())
		{
			return true;
		}
	}
	return false;
}

void UERRelicDeckPanel::OpenPanel()
{
	OpenPanelInternal(nullptr);
}

void UERRelicDeckPanel::OpenPanelFor3DBoard(ARelicGoBoardActor* InBoard)
{
	OpenPanelInternal(InBoard);
}

void UERRelicDeckPanel::OpenPanelInternal(ARelicGoBoardActor* In3DBoard)
{
	if (LinkedBoardActor.IsValid() && LinkedBoardActor.Get() != In3DBoard)
	{
		LinkedBoardActor->ClearHUDTargetingState();
	}

	b3DBoardMode = (In3DBoard != nullptr);
	LinkedBoardActor = In3DBoard;
	bIsOpen = true;
	SetVisibility(ESlateVisibility::Visible);

	if (!bHasStartedOnce)
	{
		bHasStartedOnce = true;
		bRevealOfficialArchive = false;
		Match.StartNewSeries(false);
	}

	if (b3DBoardMode && LinkedBoardActor.IsValid())
	{
		LinkedBoardActor->On3DSkipAnim.BindUObject(this, &UERRelicDeckPanel::SkipActiveAnimation);
	}

	ActiveAnimQueue.Empty();
	CurrentAnimStepIdx = 0;
	PreviewPlayedRecordIndex = INDEX_NONE;
	SyncedGhostPreviewIndex = INDEX_NONE;
	++BoardSyncRevision;
	bNext3DSyncAnimate = false;

	if (SelectedCodeId.IsNone())
	{
		if (Match.GetHand().Num() > 0)
		{
			SelectCode(Match.GetHand()[0], 0);
		}
		else if (FRelicDeckMatch::GetAllCardDefs().Num() > 0)
		{
			SelectedCodeId = FRelicDeckMatch::GetAllCardDefs()[0].CodeId;
			SelectedHandIndex = INDEX_NONE;
		}
	}

	ApplyDisplayModeLayout();
	RefreshAll();
	SyncInspectorInputsFromNote();
	SetKeyboardFocus();
}

void UERRelicDeckPanel::ClosePanel()
{
	if (!bIsOpen) { return; }
	bIsOpen = false;
	ActiveAnimQueue.Empty();
	CurrentAnimStepIdx = 0;
	PreviewPlayedRecordIndex = INDEX_NONE;
	SyncedGhostPreviewIndex = INDEX_NONE;

	if (LinkedBoardActor.IsValid())
	{
		LinkedBoardActor->ClearHUDTargetingState();
	}
	LinkedBoardActor = nullptr;
	b3DBoardMode = false;

	SetVisibility(ESlateVisibility::Collapsed);
	OnPanelClosed.Broadcast();
}

void UERRelicDeckPanel::ApplyDisplayModeLayout()
{
	if (CanvasRootPanel)
	{
		CanvasRootPanel->SetVisibility(b3DBoardMode ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Visible);
	}
	if (ScrimImage)
	{
		ScrimImage->SetVisibility(b3DBoardMode ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}
	if (OuterFrameBorder)
	{
		if (b3DBoardMode)
		{
			OuterFrameBorder->SetBrush(ERUI::TransparentBrush());
			OuterFrameBorder->SetPadding(FMargin(0.0f));
			OuterFrameBorder->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
		else
		{
			OuterFrameBorder->SetBrush(ERUI::RoundedBrush(0.0f, FLinearColor(0.010f, 0.012f, 0.016f, 0.96f), 1.5f, FLinearColor(0.92f, 0.92f, 0.90f, 0.22f)));
			OuterFrameBorder->SetPadding(FMargin(18.0f, 12.0f));
			OuterFrameBorder->SetVisibility(ESlateVisibility::Visible);
		}
	}
	for (UWidget* Container : {
		static_cast<UWidget*>(RootColBox.Get()),
		static_cast<UWidget*>(BodyRowBox.Get()),
		static_cast<UWidget*>(LeftColBox.Get()),
		static_cast<UWidget*>(MiddleRowBox.Get()),
		static_cast<UWidget*>(CenterOverlayBox.Get()) })
	{
		if (Container)
		{
			Container->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
	}
	if (BoardFrameBorder)
	{
		if (b3DBoardMode)
		{
			BoardFrameBorder->SetBrush(ERUI::TransparentBrush());
			BoardFrameBorder->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			BoardFrameBorder->SetBrush(ERUI::RoundedBrush(0.0f, FLinearColor(0.008f, 0.010f, 0.014f, 0.96f), 1.0f, FLinearColor(0.92f, 0.92f, 0.90f, 0.18f)));
			BoardFrameBorder->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
	}
	if (GoBoardWidget)
	{
		GoBoardWidget->SetVisibility(b3DBoardMode ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}
	if (CloseButton)
	{
		CloseButton->SetLabel(b3DBoardMode ? INVTEXT("离开") : INVTEXT("关闭"));
	}
}

FLinearColor UERRelicDeckPanel::GetCategoryColor(ERelicGuessCategory Category) const
{
	switch (Category)
	{
	case ERelicGuessCategory::Placement:    return RelicColPlacement;
	case ERelicGuessCategory::Capture:      return RelicColCapture;
	case ERelicGuessCategory::Manipulation: return RelicColManipulation;
	default:                                return RelicColUnknown;
	}
}

void UERRelicDeckPanel::StyleDarkInputBox(UEditableTextBox* Box, const FText& Hint)
{
	if (!Box) { return; }
	const UERUITheme* T = ERUI::Theme();
	FEditableTextBoxStyle Style = Box->GetWidgetStyle();
	Style.SetFont(ERUI::FontRegular(14, 20));
	Style.SetForegroundColor(FSlateColor(RelicColBone));
	Style.SetFocusedForegroundColor(FSlateColor(RelicColBone));
	Style.SetBackgroundColor(FSlateColor(FLinearColor(0.012f, 0.014f, 0.020f, 0.96f)));
	Style.SetBackgroundImageNormal(ERUI::RoundedBrush(0.0f, FLinearColor(0.012f, 0.014f, 0.020f, 0.94f), 1.0f, FLinearColor(0.92f, 0.92f, 0.90f, 0.26f)));
	Style.SetBackgroundImageHovered(ERUI::RoundedBrush(0.0f, FLinearColor(0.020f, 0.022f, 0.030f, 0.98f), 1.0f, FLinearColor(0.92f, 0.92f, 0.90f, 0.52f)));
	Style.SetBackgroundImageFocused(ERUI::RoundedBrush(0.0f, FLinearColor(0.022f, 0.026f, 0.036f, 0.98f), 1.5f, T->Accent));
	Style.SetPadding(FMargin(12.0f, 9.0f));
	Box->SetWidgetStyle(Style);
	Box->SetHintText(Hint);
}

void UERRelicDeckPanel::StyleDarkMultiLineInputBox(UMultiLineEditableTextBox* Box, const FText& Hint)
{
	if (!Box) { return; }
	const UERUITheme* T = ERUI::Theme();
	FEditableTextBoxStyle Style = Box->WidgetStyle;
	FTextBlockStyle TextStyle = Style.TextStyle;
	TextStyle.SetFont(ERUI::FontRegular(14, 20));
	TextStyle.SetColorAndOpacity(FSlateColor(RelicColBone));
	Style.SetTextStyle(TextStyle);
	Style.SetFont(ERUI::FontRegular(14, 20));
	Style.SetForegroundColor(FSlateColor(RelicColBone));
	Style.SetFocusedForegroundColor(FSlateColor(RelicColBone));
	Style.SetBackgroundColor(FSlateColor(FLinearColor(0.012f, 0.014f, 0.020f, 0.96f)));
	Style.SetBackgroundImageNormal(ERUI::RoundedBrush(0.0f, FLinearColor(0.012f, 0.014f, 0.020f, 0.94f), 1.0f, FLinearColor(0.92f, 0.92f, 0.90f, 0.26f)));
	Style.SetBackgroundImageHovered(ERUI::RoundedBrush(0.0f, FLinearColor(0.020f, 0.022f, 0.030f, 0.98f), 1.0f, FLinearColor(0.92f, 0.92f, 0.90f, 0.52f)));
	Style.SetBackgroundImageFocused(ERUI::RoundedBrush(0.0f, FLinearColor(0.022f, 0.026f, 0.036f, 0.98f), 1.5f, T->Accent));
	Style.SetPadding(FMargin(12.0f, 10.0f));
	Box->WidgetStyle = Style;
	Box->SetTextStyle(TextStyle);
	Box->SetHintText(Hint);
	Box->SetAutoWrapText(true);
	Box->SynchronizeProperties();
}

void UERRelicDeckPanel::StyleCardFrameButton(UButton* Button, bool bSelected, bool bClassified, const FLinearColor& AccentCol) const
{
	if (!Button) { return; }
	FButtonStyle Style;
	const FLinearColor NormalFill = bSelected
		? FLinearColor(AccentCol.R, AccentCol.G, AccentCol.B, bClassified ? 0.14f : 0.08f)
		: (bClassified ? FLinearColor(AccentCol.R, AccentCol.G, AccentCol.B, 0.06f) : FLinearColor::Transparent);
	const FLinearColor HoverFill(AccentCol.R, AccentCol.G, AccentCol.B, bClassified ? 0.22f : 0.14f);
	const FLinearColor PressFill(AccentCol.R, AccentCol.G, AccentCol.B, 0.30f);

	Style.SetNormal(ERUI::RoundedBrush(0.0f, NormalFill, 0.0f, FLinearColor::Transparent));
	Style.SetHovered(ERUI::RoundedBrush(0.0f, HoverFill, 1.0f, AccentCol));
	Style.SetPressed(ERUI::RoundedBrush(0.0f, PressFill, 1.0f, AccentCol));
	Button->SetStyle(Style);
}

void UERRelicDeckPanel::BuildLayout()
{
	CanvasRootPanel = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RelicCanvas"));
	WidgetTree->RootWidget = CanvasRootPanel;

	ScrimImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	ScrimImage->SetBrush(ERUI::WhiteBrush());
	ScrimImage->SetColorAndOpacity(FLinearColor(0.005f, 0.006f, 0.010f, 0.90f));
	UCanvasPanelSlot* ScrimSlot = CanvasRootPanel->AddChildToCanvas(ScrimImage);
	ScrimSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
	ScrimSlot->SetOffsets(FMargin(0.0f));

	OuterFrameBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	OuterFrameBorder->SetBrush(ERUI::RoundedBrush(0.0f, FLinearColor(0.010f, 0.012f, 0.016f, 0.96f), 1.5f, FLinearColor(0.92f, 0.92f, 0.90f, 0.22f)));
	OuterFrameBorder->SetBrushColor(FLinearColor::White);
	OuterFrameBorder->SetPadding(FMargin(18.0f, 12.0f));
	UCanvasPanelSlot* FrameSlot = CanvasRootPanel->AddChildToCanvas(OuterFrameBorder);
	FrameSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
	FrameSlot->SetOffsets(FMargin(22.0f, 14.0f, 22.0f, 14.0f));

	RootColBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	OuterFrameBorder->SetContent(RootColBox);

	// ---- 极简合并顶栏：赛程 + 敌方名 + 敌方意图卡 + 回溯/重置/离开 ----
	TopBarBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	TopBarBorder->SetBrush(ERUI::RoundedBrush(0.0f, RelicColPlate, 1.0f, FLinearColor(0.92f, 0.92f, 0.90f, 0.20f)));
	TopBarBorder->SetBrushColor(FLinearColor::White);
	TopBarBorder->SetPadding(FMargin(14.0f, 7.0f));
	RootColBox->AddChildToVerticalBox(TopBarBorder);

	UHorizontalBox* TopBar = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	TopBarBorder->SetContent(TopBar);

	UHorizontalBox* EnemyLeftRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UHorizontalBoxSlot* ELeftSlot = TopBar->AddChildToHorizontalBox(EnemyLeftRow);
	ELeftSlot->SetVerticalAlignment(VAlign_Center);
	SetBoxFill(ELeftSlot, 1.0f);

	HeaderProgressText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	HeaderProgressText->SetFont(ERUI::FontBold(15, 30));
	HeaderProgressText->SetColorAndOpacity(FSlateColor(RelicColManipulation));
	UHorizontalBoxSlot* HProgSlot = EnemyLeftRow->AddChildToHorizontalBox(HeaderProgressText);
	HProgSlot->SetVerticalAlignment(VAlign_Center);

	USpacer* EG0 = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass());
	EG0->SetSize(FVector2D(16.0f, 1.0f));
	EnemyLeftRow->AddChildToHorizontalBox(EG0);

	EnemyNameText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	EnemyNameText->SetFont(ERUI::FontBold(17, 30));
	EnemyNameText->SetColorAndOpacity(FSlateColor(RelicColBone));
	UHorizontalBoxSlot* ENameSlot = EnemyLeftRow->AddChildToHorizontalBox(EnemyNameText);
	ENameSlot->SetVerticalAlignment(VAlign_Center);

	USpacer* EG2 = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass());
	EG2->SetSize(FVector2D(14.0f, 1.0f));
	EnemyLeftRow->AddChildToHorizontalBox(EG2);

	EnemyEchoText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	EnemyEchoText->SetFont(ERUI::FontBold(14, 20));
	EnemyEchoText->SetColorAndOpacity(FSlateColor(RelicColManipulation));
	UHorizontalBoxSlot* EEchoSlot = EnemyLeftRow->AddChildToHorizontalBox(EnemyEchoText);
	EEchoSlot->SetVerticalAlignment(VAlign_Center);

	// 紧凑敌方意图卡（仅代号 + 玩家自填名称）
	USizeBox* IntentSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	IntentSize->SetWidthOverride(132.0f);
	UHorizontalBoxSlot* IntentBoxSlot = TopBar->AddChildToHorizontalBox(IntentSize);
	IntentBoxSlot->SetVerticalAlignment(VAlign_Center);
	IntentBoxSlot->SetPadding(FMargin(8.0f, 0.0f, 8.0f, 0.0f));

	EnemyIntentBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	EnemyIntentBorder->SetBrush(ERUI::RoundedBrush(0.0f, RelicColObsidian, 1.0f, FLinearColor(0.92f, 0.92f, 0.90f, 0.22f)));
	EnemyIntentBorder->SetBrushColor(FLinearColor::White);
	EnemyIntentBorder->SetPadding(FMargin(0.0f));
	IntentSize->SetContent(EnemyIntentBorder);

	UVerticalBox* IntentStack = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	EnemyIntentBorder->SetContent(IntentStack);

	EnemyIntentBar = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	EnemyIntentBar->SetBrush(ERUI::WhiteBrush(FVector2D(1.0f, 4.0f)));
	EnemyIntentBar->SetColorAndOpacity(RelicColUnknown);
	IntentStack->AddChildToVerticalBox(EnemyIntentBar);

	EnemyIntentButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
	EnemyIntentButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnEnemyIntentClicked);
	IntentStack->AddChildToVerticalBox(EnemyIntentButton);

	UVerticalBox* IntentContent = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	EnemyIntentButton->SetContent(IntentContent);

	EnemyIntentCodeText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	EnemyIntentCodeText->SetFont(ERUI::FontBold(16, 40));
	EnemyIntentCodeText->SetColorAndOpacity(FSlateColor(RelicColBone));
	IntentContent->AddChildToVerticalBox(EnemyIntentCodeText);

	EnemyIntentNameText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	EnemyIntentNameText->SetFont(ERUI::FontRegular(11, 10));
	EnemyIntentNameText->SetColorAndOpacity(FSlateColor(RelicColBone));
	IntentContent->AddChildToVerticalBox(EnemyIntentNameText);

	auto AddTopAction = [this, TopBar](TObjectPtr<UERActionButton>& OutBtn, const FText& Label, const FLinearColor& Accent, bool bPrism)
	{
		USpacer* Gap = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass());
		Gap->SetSize(FVector2D(8.0f, 1.0f));
		TopBar->AddChildToHorizontalBox(Gap);

		OutBtn = UERActionButton::Make(this, Label, 13, false, bPrism);
		OutBtn->SetAccentColor(Accent, bPrism);
		OutBtn->SetMinSize(0.0f, 32.0f);
		UHorizontalBoxSlot* BtnSlot = TopBar->AddChildToHorizontalBox(OutBtn);
		BtnSlot->SetVerticalAlignment(VAlign_Center);
	};

	AddTopAction(RewindButton, INVTEXT("回溯 (1)"), RelicColGreen, false);
	RewindButton->SetNativeClick([this]()
	{
		if (IsAnimating()) { return; }
		if (Match.RewindLastPlay())
		{
			PreviewPlayedRecordIndex = INDEX_NONE;
			++BoardSyncRevision;
			bNext3DSyncAnimate = false;
			RefreshAll();
		}
	});

	AddTopAction(ResetSeriesButton, INVTEXT("重置"), RelicColManipulation, false);
	ResetSeriesButton->SetNativeClick([this]()
	{
		ActiveAnimQueue.Empty();
		CurrentAnimStepIdx = 0;
		PreviewPlayedRecordIndex = INDEX_NONE;
		bRevealOfficialArchive = false;
		Match.StartNewSeries(true);
		++BoardSyncRevision;
		bNext3DSyncAnimate = false;
		SelectedHandIndex = Match.GetHand().Num() > 0 ? 0 : INDEX_NONE;
		if (Match.GetHand().Num() > 0)
		{
			SelectedCodeId = Match.GetHand()[0];
		}
		RefreshAll();
		SyncInspectorInputsFromNote();
	});

	AddTopAction(CloseButton, INVTEXT("离开"), RelicColBone, true);
	CloseButton->SetNativeClick([this]()
	{
		ClosePanel();
	});

	USpacer* TopGap = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass());
	TopGap->SetSize(FVector2D(1.0f, 10.0f));
	RootColBox->AddChildToVerticalBox(TopGap);

	// ---- 主体双栏（左 74% 左栏已用+棋盘+底部 / 右 26% 宽松记录面板）----
	BodyRowBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UVerticalBoxSlot* BodySlot = RootColBox->AddChildToVerticalBox(BodyRowBox);
	FSlateChildSize BodyFill(ESlateSizeRule::Fill);
	BodyFill.Value = 1.0f;
	BodySlot->SetSize(BodyFill);

	UWidget* LeftCol = BuildLeftTableColumn();
	UHorizontalBoxSlot* LeftSlot = BodyRowBox->AddChildToHorizontalBox(LeftCol);
	SetBoxFill(LeftSlot, 0.74f);
	LeftSlot->SetPadding(FMargin(0.0f, 0.0f, 14.0f, 0.0f));

	UWidget* RightCol = BuildRightInspectorColumn();
	UHorizontalBoxSlot* RightSlot = BodyRowBox->AddChildToHorizontalBox(RightCol);
	SetBoxFill(RightSlot, 0.26f);
	RightSlot->SetVerticalAlignment(VAlign_Top);
}

UWidget* UERRelicDeckPanel::BuildLeftTableColumn()
{
	LeftColBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());

	// 1. 中部双区：左侧本回合已用牌复盘栏 + 中央棋盘视窗（3D 模式下透明穿透）
	MiddleRowBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UVerticalBoxSlot* MidSlot = LeftColBox->AddChildToVerticalBox(MiddleRowBox);
	FSlateChildSize MidFill(ESlateSizeRule::Fill);
	MidFill.Value = 1.0f;
	MidSlot->SetSize(MidFill);
	MidSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));

	USizeBox* UsedWidthBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	UsedWidthBox->SetWidthOverride(154.0f);
	UsedWidthBox->SetMaxDesiredHeight(440.0f);
	UHorizontalBoxSlot* UsedColSlot = MiddleRowBox->AddChildToHorizontalBox(UsedWidthBox);
	UsedColSlot->SetVerticalAlignment(VAlign_Top);
	UsedColSlot->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));

	UsedCardsFrameBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	UsedCardsFrameBorder->SetBrush(ERUI::RoundedBrush(0.0f, RelicColPlate, 1.0f, FLinearColor(0.92f, 0.92f, 0.90f, 0.18f)));
	UsedCardsFrameBorder->SetBrushColor(FLinearColor::White);
	UsedCardsFrameBorder->SetPadding(FMargin(7.0f, 8.0f));
	UsedCardsFrameBorder->SetVisibility(ESlateVisibility::Collapsed);
	UsedWidthBox->SetContent(UsedCardsFrameBorder);

	UsedCardsScrollBox = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass());
	UsedCardsScrollBox->SetOrientation(Orient_Vertical);
	UsedCardsFrameBorder->SetContent(UsedCardsScrollBox);

	PlayedSlots.SetNum(MaxPlayedHistorySlots);
	for (int32 i = 0; i < MaxPlayedHistorySlots; ++i)
	{
		FPlayedCardWidgets& PCard = PlayedSlots[i];

		USizeBox* PSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		PSize->SetWidthOverride(136.0f);
		PSize->SetVisibility(ESlateVisibility::Collapsed);
		UsedCardsScrollBox->AddChild(PSize);
		PCard.RootContainer = PSize;

		UBorder* OuterPad = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		OuterPad->SetBrush(ERUI::TransparentBrush());
		OuterPad->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
		PSize->SetContent(OuterPad);

		PCard.CardBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		PCard.CardBorder->SetBrush(ERUI::RoundedBrush(0.0f, RelicColObsidian, 1.5f, RelicColUnknown));
		PCard.CardBorder->SetBrushColor(FLinearColor::White);
		PCard.CardBorder->SetPadding(FMargin(0.0f));
		OuterPad->SetContent(PCard.CardBorder);

		UVerticalBox* PStack = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		PCard.CardBorder->SetContent(PStack);

		PCard.CategoryBar = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		PCard.CategoryBar->SetBrush(ERUI::WhiteBrush(FVector2D(1.0f, 6.0f)));
		PCard.CategoryBar->SetColorAndOpacity(RelicColUnknown);
		PStack->AddChildToVerticalBox(PCard.CategoryBar);

		PCard.SelectButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
		switch (i)
		{
		case 0:  PCard.SelectButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnPlayedClicked0); break;
		case 1:  PCard.SelectButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnPlayedClicked1); break;
		case 2:  PCard.SelectButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnPlayedClicked2); break;
		case 3:  PCard.SelectButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnPlayedClicked3); break;
		case 4:  PCard.SelectButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnPlayedClicked4); break;
		case 5:  PCard.SelectButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnPlayedClicked5); break;
		case 6:  PCard.SelectButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnPlayedClicked6); break;
		case 7:  PCard.SelectButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnPlayedClicked7); break;
		case 8:  PCard.SelectButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnPlayedClicked8); break;
		case 9:  PCard.SelectButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnPlayedClicked9); break;
		case 10: PCard.SelectButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnPlayedClicked10); break;
		case 11: PCard.SelectButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnPlayedClicked11); break;
		default: break;
		}
		PStack->AddChildToVerticalBox(PCard.SelectButton);

		UVerticalBox* FaceCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		PCard.SelectButton->SetContent(FaceCol);

		UHorizontalBox* TopRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		FaceCol->AddChildToVerticalBox(TopRow);

		PCard.CodeText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		PCard.CodeText->SetFont(ERUI::FontBold(16, 40));
		PCard.CodeText->SetColorAndOpacity(FSlateColor(RelicColBone));
		UHorizontalBoxSlot* PCodeSlot = TopRow->AddChildToHorizontalBox(PCard.CodeText);
		SetBoxFill(PCodeSlot, 1.0f);
		PCodeSlot->SetVerticalAlignment(VAlign_Center);

		PCard.ActorTagText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		PCard.ActorTagText->SetFont(ERUI::FontBold(11, 15));
		PCard.ActorTagText->SetColorAndOpacity(FSlateColor(RelicColDim));
		UHorizontalBoxSlot* TagSlot = TopRow->AddChildToHorizontalBox(PCard.ActorTagText);
		TagSlot->SetVerticalAlignment(VAlign_Center);

		PCard.CustomNameText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		PCard.CustomNameText->SetFont(ERUI::FontRegular(11, 10));
		PCard.CustomNameText->SetColorAndOpacity(FSlateColor(RelicColBone));
		PCard.CustomNameText->SetAutoWrapText(true);
		UVerticalBoxSlot* PNameSlot = FaceCol->AddChildToVerticalBox(PCard.CustomNameText);
		PNameSlot->SetPadding(FMargin(0.0f, 2.0f, 0.0f, 0.0f));
	}

	CenterOverlayBox = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
	UHorizontalBoxSlot* CenterSlot = MiddleRowBox->AddChildToHorizontalBox(CenterOverlayBox);
	SetBoxFill(CenterSlot, 1.0f);
	CenterSlot->SetHorizontalAlignment(HAlign_Fill);
	CenterSlot->SetVerticalAlignment(VAlign_Fill);

	BoardFrameBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	BoardFrameBorder->SetBrush(ERUI::RoundedBrush(0.0f, FLinearColor(0.008f, 0.010f, 0.014f, 0.96f), 1.0f, FLinearColor(0.92f, 0.92f, 0.90f, 0.18f)));
	BoardFrameBorder->SetBrushColor(FLinearColor::White);
	BoardFrameBorder->SetPadding(FMargin(4.0f));
	UOverlaySlot* BoardSlot = CenterOverlayBox->AddChildToOverlay(BoardFrameBorder);
	BoardSlot->SetHorizontalAlignment(HAlign_Fill);
	BoardSlot->SetVerticalAlignment(VAlign_Fill);

	GoBoardWidget = WidgetTree->ConstructWidget<UERRelicGoBoardWidget>(UERRelicGoBoardWidget::StaticClass());
	GoBoardWidget->OnSkipAnimClicked.BindUObject(this, &UERRelicDeckPanel::SkipActiveAnimation);
	BoardFrameBorder->SetContent(GoBoardWidget);

	// 极简局末覆盖条
	OutcomeBanner = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	OutcomeBanner->SetBrush(ERUI::RoundedBrush(0.0f, FLinearColor(0.012f, 0.015f, 0.022f, 0.96f), 2.0f, RelicColManipulation));
	OutcomeBanner->SetBrushColor(FLinearColor::White);
	OutcomeBanner->SetPadding(FMargin(24.0f, 16.0f));
	OutcomeBanner->SetVisibility(ESlateVisibility::Collapsed);
	UOverlaySlot* OutSlot = CenterOverlayBox->AddChildToOverlay(OutcomeBanner);
	OutSlot->SetHorizontalAlignment(HAlign_Center);
	OutSlot->SetVerticalAlignment(VAlign_Center);

	UVerticalBox* OutCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	OutcomeBanner->SetContent(OutCol);

	OutcomeTitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	OutcomeTitleText->SetFont(ERUI::FontBold(22, 60));
	OutcomeTitleText->SetColorAndOpacity(FSlateColor(RelicColManipulation));
	UVerticalBoxSlot* OTitleSlot = OutCol->AddChildToVerticalBox(OutcomeTitleText);
	OTitleSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));

	UHorizontalBox* OutBtnRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	OutCol->AddChildToVerticalBox(OutBtnRow);

	OutcomePrimaryButton = UERActionButton::Make(this, INVTEXT("下一关"), 15, true, true);
	OutcomePrimaryButton->SetNativeClick([this]()
	{
		if (Match.GetStatus() == ERelicMatchStatus::EncounterWon)
		{
			Match.AdvanceNextEncounter();
		}
		else
		{
			bRevealOfficialArchive = false;
			Match.StartNewSeries(true);
		}
		ActiveAnimQueue.Empty();
		CurrentAnimStepIdx = 0;
		PreviewPlayedRecordIndex = INDEX_NONE;
		++BoardSyncRevision;
		bNext3DSyncAnimate = false;
		SelectedHandIndex = Match.GetHand().Num() > 0 ? 0 : INDEX_NONE;
		if (Match.GetHand().Num() > 0)
		{
			SelectedCodeId = Match.GetHand()[0];
		}
		RefreshAll();
		SyncInspectorInputsFromNote();
	});
	OutBtnRow->AddChildToHorizontalBox(OutcomePrimaryButton);

	USpacer* OutGap = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass());
	OutGap->SetSize(FVector2D(10.0f, 1.0f));
	OutBtnRow->AddChildToHorizontalBox(OutGap);

	RevealArchiveButton = UERActionButton::Make(this, INVTEXT("揭晓档案"), 14, false, false);
	RevealArchiveButton->SetAccentColor(RelicColPlacement, false);
	RevealArchiveButton->SetNativeClick([this]()
	{
		bRevealOfficialArchive = !bRevealOfficialArchive;
		RefreshAll();
	});
	OutBtnRow->AddChildToHorizontalBox(RevealArchiveButton);

	// 2. 演播期临时简报字幕（平时折叠不占位）
	TargetPromptText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	TargetPromptText->SetFont(ERUI::FontBold(13, 20));
	TargetPromptText->SetColorAndOpacity(FSlateColor(RelicColManipulation));
	TargetPromptText->SetVisibility(ESlateVisibility::Collapsed);
	UVerticalBoxSlot* PromptSlot = LeftColBox->AddChildToVerticalBox(TargetPromptText);
	PromptSlot->SetHorizontalAlignment(HAlign_Center);
	PromptSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));

	// 3. 底部自左向右统一栏：能量（左下角放大） | 牌堆（放大） | 手牌（点击即触发） | 结束回合
	BottomDockRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	LeftColBox->AddChildToVerticalBox(BottomDockRow);

	auto MakeBottomStatPlate = [this](
		TObjectPtr<UBorder>& OutBorder,
		const FText& Caption,
		const FLinearColor& Accent,
		int32 ValueFontSize,
		TObjectPtr<UTextBlock>& OutValueText,
		TObjectPtr<UTextBlock>* OutExtraBadge)
	{
		USizeBox* BoxSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		BoxSize->SetWidthOverride(112.0f);
		BoxSize->SetHeightOverride(122.0f);
		UHorizontalBoxSlot* BSlot = BottomDockRow->AddChildToHorizontalBox(BoxSize);
		BSlot->SetVerticalAlignment(VAlign_Bottom);
		BSlot->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));

		OutBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		OutBorder->SetBrush(ERUI::RoundedBrush(0.0f, RelicColPlate, 1.5f, FLinearColor(Accent.R, Accent.G, Accent.B, 0.45f)));
		OutBorder->SetBrushColor(FLinearColor::White);
		OutBorder->SetPadding(FMargin(10.0f, 10.0f));
		BoxSize->SetContent(OutBorder);

		UVerticalBox* VCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		OutBorder->SetContent(VCol);

		UTextBlock* CapTB = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		CapTB->SetText(Caption);
		CapTB->SetFont(ERUI::FontBold(12, 20));
		CapTB->SetColorAndOpacity(FSlateColor(RelicColDim));
		UVerticalBoxSlot* CapSlot = VCol->AddChildToVerticalBox(CapTB);
		CapSlot->SetHorizontalAlignment(HAlign_Center);

		OutValueText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		OutValueText->SetFont(ERUI::FontBold(ValueFontSize, 40));
		OutValueText->SetColorAndOpacity(FSlateColor(Accent));
		UVerticalBoxSlot* ValSlot = VCol->AddChildToVerticalBox(OutValueText);
		FSlateChildSize ValFill(ESlateSizeRule::Fill);
		ValFill.Value = 1.0f;
		ValSlot->SetSize(ValFill);
		ValSlot->SetHorizontalAlignment(HAlign_Center);
		ValSlot->SetVerticalAlignment(VAlign_Center);

		if (OutExtraBadge)
		{
			*OutExtraBadge = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
			(*OutExtraBadge)->SetFont(ERUI::FontBold(13, 20));
			(*OutExtraBadge)->SetColorAndOpacity(FSlateColor(RelicColPlacement));
			(*OutExtraBadge)->SetVisibility(ESlateVisibility::Collapsed);
			UVerticalBoxSlot* ExSlot = VCol->AddChildToVerticalBox(*OutExtraBadge);
			ExSlot->SetHorizontalAlignment(HAlign_Center);
		}
	};

	MakeBottomStatPlate(EnergyBoxBorder, INVTEXT("能量"), RelicColManipulation, 34, PlayerEnergyText, &PlayerEchoText);
	MakeBottomStatPlate(DeckBoxBorder, INVTEXT("抽 / 弃"), RelicColBone, 26, DrawPileText, nullptr);

	// 中间手牌桌面区（7 张极简点击即出卡牌）
	USizeBox* HandAreaSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	HandAreaSizeBox->SetHeightOverride(158.0f);
	UHorizontalBoxSlot* HandAreaSlot = BottomDockRow->AddChildToHorizontalBox(HandAreaSizeBox);
	SetBoxFill(HandAreaSlot, 1.0f);
	HandAreaSlot->SetVerticalAlignment(VAlign_Bottom);

	UOverlay* HandOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
	HandAreaSizeBox->SetContent(HandOverlay);

	HandRowBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UOverlaySlot* HRowSlot = HandOverlay->AddChildToOverlay(HandRowBox);
	HRowSlot->SetHorizontalAlignment(HAlign_Center);
	HRowSlot->SetVerticalAlignment(VAlign_Fill);

	EmptyHandHintText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	EmptyHandHintText->SetText(INVTEXT("手牌已空"));
	EmptyHandHintText->SetFont(ERUI::FontRegular(14, 20));
	EmptyHandHintText->SetColorAndOpacity(FSlateColor(RelicColDim));
	EmptyHandHintText->SetVisibility(ESlateVisibility::Collapsed);
	UOverlaySlot* EmptySlot = HandOverlay->AddChildToOverlay(EmptyHandHintText);
	EmptySlot->SetHorizontalAlignment(HAlign_Center);
	EmptySlot->SetVerticalAlignment(VAlign_Center);

	HandSlots.SetNum(FRelicDeckMatch::MaxHandSize);
	for (int32 i = 0; i < FRelicDeckMatch::MaxHandSize; ++i)
	{
		FHandCardWidgets& Card = HandSlots[i];

		USizeBox* CardSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		CardSize->SetWidthOverride(130.0f);
		CardSize->SetHeightOverride(152.0f);
		UHorizontalBoxSlot* CSlot = HandRowBox->AddChildToHorizontalBox(CardSize);
		CSlot->SetPadding(FMargin(4.0f, 0.0f));
		Card.RootContainer = CardSize;

		Card.CardBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Card.CardBorder->SetBrush(ERUI::RoundedBrush(0.0f, RelicColObsidian, 1.5f, RelicColUnknown));
		Card.CardBorder->SetBrushColor(FLinearColor::White);
		Card.CardBorder->SetPadding(FMargin(0.0f));
		CardSize->SetContent(Card.CardBorder);

		UVerticalBox* CardStack = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Card.CardBorder->SetContent(CardStack);

		Card.CategoryBar = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		Card.CategoryBar->SetBrush(ERUI::WhiteBrush(FVector2D(1.0f, 6.0f)));
		Card.CategoryBar->SetColorAndOpacity(RelicColUnknown);
		CardStack->AddChildToVerticalBox(Card.CategoryBar);

		Card.SelectButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
		switch (i)
		{
		case 0: Card.SelectButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnHandClicked0); break;
		case 1: Card.SelectButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnHandClicked1); break;
		case 2: Card.SelectButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnHandClicked2); break;
		case 3: Card.SelectButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnHandClicked3); break;
		case 4: Card.SelectButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnHandClicked4); break;
		case 5: Card.SelectButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnHandClicked5); break;
		case 6: Card.SelectButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnHandClicked6); break;
		default: break;
		}
		UVerticalBoxSlot* FaceSlot = CardStack->AddChildToVerticalBox(Card.SelectButton);
		FSlateChildSize FaceFill(ESlateSizeRule::Fill);
		FaceFill.Value = 1.0f;
		FaceSlot->SetSize(FaceFill);

		UVerticalBox* FaceCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Card.SelectButton->SetContent(FaceCol);

		// 顶行仅右侧纯数字能耗
		UHorizontalBox* TopMeta = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		FaceCol->AddChildToVerticalBox(TopMeta);

		USpacer* CostPush = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass());
		UHorizontalBoxSlot* PushSlot = TopMeta->AddChildToHorizontalBox(CostPush);
		SetBoxFill(PushSlot, 1.0f);

		Card.CostText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		Card.CostText->SetFont(ERUI::FontBold(16, 10));
		Card.CostText->SetColorAndOpacity(FSlateColor(RelicColManipulation));
		TopMeta->AddChildToHorizontalBox(Card.CostText);

		// 核心代号
		Card.CodeText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		Card.CodeText->SetFont(ERUI::FontBold(24, 60));
		Card.CodeText->SetColorAndOpacity(FSlateColor(RelicColBone));
		UVerticalBoxSlot* CodeSlot = FaceCol->AddChildToVerticalBox(Card.CodeText);
		CodeSlot->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 3.0f));

		// 自定义名称（未填时自动折叠）
		Card.CustomNameText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		Card.CustomNameText->SetFont(ERUI::FontBold(12, 10));
		Card.CustomNameText->SetColorAndOpacity(FSlateColor(RelicColBone));
		Card.CustomNameText->SetAutoWrapText(true);
		FaceCol->AddChildToVerticalBox(Card.CustomNameText);

		// 自定义备注（未填时自动折叠）
		Card.CustomDescText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		Card.CustomDescText->SetFont(ERUI::FontRegular(11, 10));
		Card.CustomDescText->SetColorAndOpacity(FSlateColor(FLinearColor(0.86f, 0.90f, 0.94f, 0.92f)));
		Card.CustomDescText->SetAutoWrapText(true);
		UVerticalBoxSlot* DescSlot = FaceCol->AddChildToVerticalBox(Card.CustomDescText);
		DescSlot->SetPadding(FMargin(0.0f, 3.0f, 0.0f, 0.0f));
	}

	// 右下角结束回合按钮
	EndTurnButton = UERActionButton::Make(this, INVTEXT("结束回合"), 16, true, true);
	EndTurnButton->SetMinSize(124.0f, 68.0f);
	EndTurnButton->SetNativeClick([this]()
	{
		if (IsAnimating()) { return; }
		PreviewPlayedRecordIndex = INDEX_NONE;
		Match.EndPlayerTurn();
		SelectedHandIndex = Match.GetHand().Num() > 0 ? 0 : INDEX_NONE;
		if (Match.GetHand().Num() > 0)
		{
			SelectedCodeId = Match.GetHand()[0];
		}
		EnqueueMatchAnimSteps();
	});
	UHorizontalBoxSlot* EndSlot = BottomDockRow->AddChildToHorizontalBox(EndTurnButton);
	EndSlot->SetVerticalAlignment(VAlign_Bottom);
	EndSlot->SetPadding(FMargin(12.0f, 0.0f, 0.0f, 0.0f));

	return LeftColBox;
}

UWidget* UERRelicDeckPanel::BuildRightInspectorColumn()
{
	SideFrameBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	SideFrameBorder->SetBrush(ERUI::RoundedBrush(0.0f, RelicColPlate, 1.0f, FLinearColor(0.92f, 0.92f, 0.90f, 0.22f)));
	SideFrameBorder->SetBrushColor(FLinearColor::White);
	SideFrameBorder->SetPadding(FMargin(16.0f, 16.0f));

	UVerticalBox* SideCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	SideFrameBorder->SetContent(SideCol);

	// 12 格代号索引芯片（3 行 × 4 列，宽松排列）
	const TArray<FRelicCardDef>& AllDefs = FRelicDeckMatch::GetAllCardDefs();
	CodexChips.SetNum(AllDefs.Num());
	for (int32 RowIdx = 0; RowIdx < 3; ++RowIdx)
	{
		UHorizontalBox* ChipRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		UVerticalBoxSlot* CRSlot = SideCol->AddChildToVerticalBox(ChipRow);
		CRSlot->SetPadding(FMargin(0.0f, RowIdx == 0 ? 0.0f : 6.0f, 0.0f, 0.0f));

		for (int32 ColIdx = 0; ColIdx < 4; ++ColIdx)
		{
			const int32 Idx = RowIdx * 4 + ColIdx;
			if (!AllDefs.IsValidIndex(Idx)) { break; }

			FCodexChipWidgets& Chip = CodexChips[Idx];
			Chip.CodeId = AllDefs[Idx].CodeId;

			USizeBox* ChipSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			ChipSize->SetHeightOverride(36.0f);
			UHorizontalBoxSlot* CSlot = ChipRow->AddChildToHorizontalBox(ChipSize);
			SetBoxFill(CSlot, 1.0f);
			CSlot->SetPadding(FMargin(ColIdx == 0 ? 0.0f : 3.0f, 0.0f, ColIdx == 3 ? 0.0f : 3.0f, 0.0f));

			Chip.ChipBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
			Chip.ChipBorder->SetBrush(ERUI::RoundedBrush(0.0f, RelicColObsidian, 1.0f, FLinearColor(0.92f, 0.92f, 0.90f, 0.16f)));
			Chip.ChipBorder->SetBrushColor(FLinearColor::White);
			Chip.ChipBorder->SetPadding(FMargin(0.0f));
			ChipSize->SetContent(Chip.ChipBorder);

			Chip.ChipButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
			switch (Idx)
			{
			case 0:  Chip.ChipButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnCodexClicked0); break;
			case 1:  Chip.ChipButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnCodexClicked1); break;
			case 2:  Chip.ChipButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnCodexClicked2); break;
			case 3:  Chip.ChipButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnCodexClicked3); break;
			case 4:  Chip.ChipButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnCodexClicked4); break;
			case 5:  Chip.ChipButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnCodexClicked5); break;
			case 6:  Chip.ChipButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnCodexClicked6); break;
			case 7:  Chip.ChipButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnCodexClicked7); break;
			case 8:  Chip.ChipButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnCodexClicked8); break;
			case 9:  Chip.ChipButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnCodexClicked9); break;
			case 10: Chip.ChipButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnCodexClicked10); break;
			case 11: Chip.ChipButton->OnClicked.AddUniqueDynamic(this, &UERRelicDeckPanel::OnCodexClicked11); break;
			default: break;
			}
			Chip.ChipBorder->SetContent(Chip.ChipButton);

			UHorizontalBox* Inner = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
			Chip.ChipButton->SetContent(Inner);

			Chip.DotImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			Chip.DotImage->SetBrush(ERUI::WhiteBrush(FVector2D(6.0f, 14.0f)));
			Chip.DotImage->SetColorAndOpacity(RelicColUnknown);
			UHorizontalBoxSlot* DotSlot = Inner->AddChildToHorizontalBox(Chip.DotImage);
			DotSlot->SetVerticalAlignment(VAlign_Center);
			DotSlot->SetPadding(FMargin(2.0f, 0.0f, 5.0f, 0.0f));

			Chip.CodeText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
			Chip.CodeText->SetFont(ERUI::FontBold(13, 15));
			Chip.CodeText->SetColorAndOpacity(FSlateColor(RelicColBone));
			UHorizontalBoxSlot* CTxtSlot = Inner->AddChildToHorizontalBox(Chip.CodeText);
			CTxtSlot->SetVerticalAlignment(VAlign_Center);
		}
	}

	UImage* Div1 = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	Div1->SetBrush(ERUI::WhiteBrush(FVector2D(1.0f, 1.0f)));
	Div1->SetColorAndOpacity(FLinearColor(0.92f, 0.92f, 0.90f, 0.16f));
	UVerticalBoxSlot* D1Slot = SideCol->AddChildToVerticalBox(Div1);
	D1Slot->SetPadding(FMargin(0.0f, 14.0f, 0.0f, 14.0f));

	// 选中代号 + 能耗
	UHorizontalBox* CodeHeaderRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UVerticalBoxSlot* CHSlot = SideCol->AddChildToVerticalBox(CodeHeaderRow);
	CHSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 14.0f));

	InspectorCodeText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	InspectorCodeText->SetFont(ERUI::FontBold(28, 60));
	InspectorCodeText->SetColorAndOpacity(FSlateColor(RelicColBone));
	UHorizontalBoxSlot* ICodeSlot = CodeHeaderRow->AddChildToHorizontalBox(InspectorCodeText);
	SetBoxFill(ICodeSlot, 1.0f);
	ICodeSlot->SetVerticalAlignment(VAlign_Center);

	InspectorCostText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	InspectorCostText->SetFont(ERUI::FontBold(22, 20));
	InspectorCostText->SetColorAndOpacity(FSlateColor(RelicColManipulation));
	UHorizontalBoxSlot* ICostSlot = CodeHeaderRow->AddChildToHorizontalBox(InspectorCostText);
	ICostSlot->SetVerticalAlignment(VAlign_Center);

	// 4 枚分类按钮（2 行 × 2 列，宽松不拥挤）
	auto MakeCatBtn = [this](UHorizontalBox* TargetRow, TObjectPtr<UERActionButton>& OutBtn, const FText& Label, ERelicGuessCategory Cat, const FLinearColor& Col, bool bLeftCol)
	{
		OutBtn = UERActionButton::Make(this, Label, 13, false, false);
		OutBtn->SetAccentColor(Col, false);
		OutBtn->SetMinSize(0.0f, 36.0f);
		OutBtn->SetNativeClick([this, Cat]()
		{
			if (!SelectedCodeId.IsNone())
			{
				Match.SetCardGuessCategory(SelectedCodeId, Cat);
				RefreshCardAnnotationsOnly();
				RefreshInspectorPanel();
			}
		});
		UHorizontalBoxSlot* BSlot = TargetRow->AddChildToHorizontalBox(OutBtn);
		SetBoxFill(BSlot, 1.0f);
		BSlot->SetPadding(FMargin(bLeftCol ? 0.0f : 4.0f, 0.0f, bLeftCol ? 4.0f : 0.0f, 0.0f));
	};

	UHorizontalBox* CatRow1 = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UVerticalBoxSlot* CatRow1Slot = SideCol->AddChildToVerticalBox(CatRow1);
	CatRow1Slot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
	MakeCatBtn(CatRow1, CatUnclassifiedBtn, INVTEXT("未归类"), ERelicGuessCategory::Unclassified, RelicColUnknown, true);
	MakeCatBtn(CatRow1, CatPlacementBtn,    INVTEXT("落子"),   ERelicGuessCategory::Placement,    RelicColPlacement, false);

	UHorizontalBox* CatRow2 = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UVerticalBoxSlot* CatRow2Slot = SideCol->AddChildToVerticalBox(CatRow2);
	CatRow2Slot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 14.0f));
	MakeCatBtn(CatRow2, CatCaptureBtn,      INVTEXT("围杀"),   ERelicGuessCategory::Capture,      RelicColCapture, true);
	MakeCatBtn(CatRow2, CatManipulationBtn, INVTEXT("干涉"),   ERelicGuessCategory::Manipulation, RelicColManipulation, false);

	// 名称与宽敞多行备注框
	CustomNameInput = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass());
	StyleDarkInputBox(CustomNameInput, INVTEXT("名称"));
	CustomNameInput->OnTextChanged.AddUniqueDynamic(this, &UERRelicDeckPanel::OnCustomNameChanged);
	UVerticalBoxSlot* NameInputSlot = SideCol->AddChildToVerticalBox(CustomNameInput);
	NameInputSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));

	USizeBox* DescSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	DescSizeBox->SetHeightOverride(118.0f);
	SideCol->AddChildToVerticalBox(DescSizeBox);

	CustomDescInput = WidgetTree->ConstructWidget<UMultiLineEditableTextBox>(UMultiLineEditableTextBox::StaticClass());
	StyleDarkMultiLineInputBox(CustomDescInput, INVTEXT("备注"));
	CustomDescInput->OnTextChanged.AddUniqueDynamic(this, &UERRelicDeckPanel::OnCustomDescChanged);
	DescSizeBox->SetContent(CustomDescInput);

	// 通关后可选揭晓官方档案容器
	OfficialRevealBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	OfficialRevealBox->SetVisibility(ESlateVisibility::Collapsed);
	UVerticalBoxSlot* RevSlot = SideCol->AddChildToVerticalBox(OfficialRevealBox);
	RevSlot->SetPadding(FMargin(0.0f, 12.0f, 0.0f, 0.0f));

	UBorder* RevealCard = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	RevealCard->SetBrush(ERUI::RoundedBrush(0.0f, FLinearColor(0.020f, 0.045f, 0.055f, 0.95f), 1.0f, RelicColPlacement));
	RevealCard->SetBrushColor(FLinearColor::White);
	RevealCard->SetPadding(FMargin(10.0f, 8.0f));
	OfficialRevealBox->AddChildToVerticalBox(RevealCard);

	OfficialRevealText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	OfficialRevealText->SetFont(ERUI::FontRegular(12, 15));
	OfficialRevealText->SetColorAndOpacity(FSlateColor(RelicColPlacement));
	OfficialRevealText->SetAutoWrapText(true);
	RevealCard->SetContent(OfficialRevealText);

	return SideFrameBorder;
}

void UERRelicDeckPanel::ExecutePlayHandCard(int32 HandIdx)
{
	if (IsAnimating() || !Match.GetHand().IsValidIndex(HandIdx))
	{
		return;
	}
	const FName PlayedCode = Match.GetHand()[HandIdx];
	if (!Match.PlayHandCard(HandIdx))
	{
		return;
	}

	// 出牌后退出虚影并让右侧记录仪聚焦在刚激发的协议，方便立刻记录现象
	PreviewPlayedRecordIndex = INDEX_NONE;
	SelectedCodeId = PlayedCode;
	SelectedHandIndex = INDEX_NONE;

	EnqueueMatchAnimSteps();
}

void UERRelicDeckPanel::EnqueueMatchAnimSteps()
{
	const TArray<FRelicBoardAnimStep>& Steps = Match.GetLastAnimSteps();
	++BoardSyncRevision;
	bNext3DSyncAnimate = true;

	if (Steps.Num() == 0)
	{
		ActiveAnimQueue.Empty();
		CurrentAnimStepIdx = 0;
		RefreshAll();
		SyncInspectorInputsFromNote();
		return;
	}

	ActiveAnimQueue = Steps;
	CurrentAnimStepIdx = 0;
	AnimStepElapsed = 0.0f;

	RefreshHeaderAndStats();
	RefreshHandCards();
	RefreshPlayedCards();
	RefreshCardAnnotationsOnly();
	RefreshInspectorPanel();
	RefreshBoardVisuals();
}

void UERRelicDeckPanel::SkipActiveAnimation()
{
	if (IsAnimating())
	{
		ActiveAnimQueue.Empty();
		CurrentAnimStepIdx = 0;
		AnimStepElapsed = 0.0f;
		++BoardSyncRevision;
		bNext3DSyncAnimate = false;
		RefreshAll();
		SyncInspectorInputsFromNote();
		return;
	}
	if (PreviewPlayedRecordIndex != INDEX_NONE)
	{
		ClearGhostPreview();
	}
}

void UERRelicDeckPanel::ClearGhostPreview()
{
	if (PreviewPlayedRecordIndex == INDEX_NONE) { return; }
	PreviewPlayedRecordIndex = INDEX_NONE;
	RefreshHeaderAndStats();
	RefreshBoardVisuals();
	RefreshCardAnnotationsOnly();
}

void UERRelicDeckPanel::SelectCode(FName CodeId, int32 PreferredHandIdx)
{
	SelectedCodeId = CodeId;
	if (PreferredHandIdx != INDEX_NONE && Match.GetHand().IsValidIndex(PreferredHandIdx) && Match.GetHand()[PreferredHandIdx] == CodeId)
	{
		SelectedHandIndex = PreferredHandIdx;
	}
	else
	{
		SelectedHandIndex = Match.GetHand().Find(CodeId);
	}

	SyncInspectorInputsFromNote();
	RefreshHeaderAndStats();
	RefreshBoardVisuals();
	RefreshCardAnnotationsOnly();
	RefreshInspectorPanel();
}

void UERRelicDeckPanel::SyncInspectorInputsFromNote()
{
	const FRelicCardNote* Note = Match.FindNote(SelectedCodeId);
	bSuppressNoteCallbacks = true;
	if (CustomNameInput)
	{
		CustomNameInput->SetText(Note ? FText::FromString(Note->CustomName) : FText::GetEmpty());
	}
	if (CustomDescInput)
	{
		CustomDescInput->SetText(Note ? FText::FromString(Note->CustomDesc) : FText::GetEmpty());
	}
	bSuppressNoteCallbacks = false;
}

void UERRelicDeckPanel::HandleHandSlotClicked(int32 SlotIdx)
{
	if (!Match.GetHand().IsValidIndex(SlotIdx)) { return; }
	PreviewPlayedRecordIndex = INDEX_NONE;
	const FName CardId = Match.GetHand()[SlotIdx];
	SelectCode(CardId, SlotIdx);

	if (IsAnimating() || Match.GetStatus() != ERelicMatchStatus::Playing)
	{
		return;
	}
	const FRelicCardDef* Def = FRelicDeckMatch::FindCardDef(CardId);
	if (Def && Match.GetPlayer().Energy >= Def->EnergyCost)
	{
		ExecutePlayHandCard(SlotIdx);
	}
}

void UERRelicDeckPanel::HandlePlayedSlotClicked(int32 SlotIdx)
{
	const TArray<FRelicPlayedCardRecord>& Records = Match.GetTurnPlayedCards();
	if (IsAnimating() || !Records.IsValidIndex(SlotIdx))
	{
		return;
	}

	const bool bToggleOff = (PreviewPlayedRecordIndex == SlotIdx);
	PreviewPlayedRecordIndex = bToggleOff ? INDEX_NONE : SlotIdx;
	SelectCode(Records[SlotIdx].CodeId, INDEX_NONE);
}

void UERRelicDeckPanel::HandleCodexSlotClicked(int32 CodexIdx)
{
	if (!CodexChips.IsValidIndex(CodexIdx)) { return; }
	const FName CodeId = CodexChips[CodexIdx].CodeId;
	const FRelicCardNote* Note = Match.FindNote(CodeId);
	if (!Note || !Note->bSeen) { return; }
	SelectCode(CodeId, INDEX_NONE);
}

void UERRelicDeckPanel::OnEnemyIntentClicked()
{
	if (!Match.GetEnemyIntentCode().IsNone())
	{
		SelectCode(Match.GetEnemyIntentCode(), INDEX_NONE);
	}
}

void UERRelicDeckPanel::OnCustomNameChanged(const FText& NewText)
{
	if (bSuppressNoteCallbacks || SelectedCodeId.IsNone()) { return; }
	Match.SetCardCustomName(SelectedCodeId, NewText.ToString());
	RefreshCardAnnotationsOnly();
}

void UERRelicDeckPanel::OnCustomDescChanged(const FText& NewText)
{
	if (bSuppressNoteCallbacks || SelectedCodeId.IsNone()) { return; }
	Match.SetCardCustomDesc(SelectedCodeId, NewText.ToString());
	RefreshCardAnnotationsOnly();
}

void UERRelicDeckPanel::ApplyCardVisuals(
	FName CodeId,
	bool bSelected,
	UBorder* Border,
	UImage* TopBar,
	UButton* SelectBtn,
	UTextBlock* CostTB,
	UTextBlock* CodeTB,
	UTextBlock* NameTB,
	UTextBlock* DescTB) const
{
	const FRelicCardDef* Def = FRelicDeckMatch::FindCardDef(CodeId);
	if (!Def) { return; }

	const FRelicCardNote* Note = Match.FindNote(CodeId);
	const ERelicGuessCategory Cat = Note ? Note->GuessCategory : ERelicGuessCategory::Unclassified;
	const bool bClassified = (Cat != ERelicGuessCategory::Unclassified);
	const FLinearColor CatCol = GetCategoryColor(Cat);
	const bool bShowOfficial = bRevealOfficialArchive && (Match.GetStatus() == ERelicMatchStatus::AllCleared);

	if (Border)
	{
		const FLinearColor OutlineCol = bClassified
			? (bSelected ? FMath::Lerp(CatCol, FLinearColor::White, 0.28f) : CatCol)
			: (bSelected ? RelicColBone : FLinearColor(CatCol.R, CatCol.G, CatCol.B, 0.45f));
		const FLinearColor FillCol = bClassified
			? FMath::Lerp(RelicColObsidian, CatCol, bSelected ? 0.18f : 0.08f)
			: (bSelected ? FLinearColor(0.036f, 0.040f, 0.052f, 0.96f) : RelicColObsidian);
		const float Thickness = bSelected ? 3.5f : (bClassified ? 2.5f : 1.0f);
		Border->SetBrush(ERUI::RoundedBrush(0.0f, FillCol, Thickness, OutlineCol));
	}
	if (TopBar)
	{
		TopBar->SetColorAndOpacity(CatCol);
	}
	if (SelectBtn)
	{
		StyleCardFrameButton(SelectBtn, bSelected, bClassified, CatCol);
	}
	if (CostTB)
	{
		CostTB->SetText(FText::AsNumber(Def->EnergyCost));
	}
	if (CodeTB)
	{
		CodeTB->SetText(FText::FromString(Def->CodeText));
	}
	if (NameTB)
	{
		FString ShowName;
		if (bShowOfficial)
		{
			ShowName = Def->OfficialName;
		}
		else if (Note && !Note->CustomName.IsEmpty())
		{
			ShowName = Note->CustomName;
		}
		NameTB->SetVisibility(ShowName.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
		NameTB->SetText(FText::FromString(ShowName));
		NameTB->SetColorAndOpacity(FSlateColor(RelicColBone));
	}
	if (DescTB)
	{
		FString ShowDesc;
		if (bShowOfficial)
		{
			ShowDesc = Def->OfficialDesc;
		}
		else if (Note && !Note->CustomDesc.IsEmpty())
		{
			ShowDesc = Note->CustomDesc;
		}
		DescTB->SetVisibility(ShowDesc.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
		DescTB->SetText(FText::FromString(ShowDesc));
	}
}

void UERRelicDeckPanel::RefreshAll()
{
	RefreshHeaderAndStats();
	RefreshBoardVisuals();
	RefreshHandCards();
	RefreshPlayedCards();
	RefreshCardAnnotationsOnly();
	RefreshInspectorPanel();
	RefreshOutcomeOverlay();
}

void UERRelicDeckPanel::RefreshHeaderAndStats()
{
	const bool bPlaying = (Match.GetStatus() == ERelicMatchStatus::Playing) && !IsAnimating();

	if (HeaderProgressText)
	{
		HeaderProgressText->SetText(FText::FromString(FString::Printf(
			TEXT("%d/%d · T%d"),
			Match.GetEncounterIndex(), FRelicDeckMatch::TotalEncounters, Match.GetTurnNumber())));
	}
	if (RewindButton)
	{
		RewindButton->SetLabel(FText::FromString(FString::Printf(TEXT("回溯 (%d)"), Match.GetRewindsRemaining())));
		RewindButton->SetButtonEnabled(Match.CanRewind() && !IsAnimating());
	}

	const FRelicCombatantState& Enemy = Match.GetEnemy();
	if (EnemyNameText) { EnemyNameText->SetText(FText::FromString(Enemy.Name)); }
	if (EnemyEchoText)
	{
		EnemyEchoText->SetVisibility(Enemy.bEchoNextCard ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		EnemyEchoText->SetText(INVTEXT("×2"));
	}

	const FRelicCombatantState& Player = Match.GetPlayer();
	if (PlayerEnergyText)
	{
		PlayerEnergyText->SetText(FText::FromString(FString::Printf(TEXT("%d/%d"), Player.Energy, Player.MaxEnergy)));
	}
	if (PlayerEchoText)
	{
		PlayerEchoText->SetVisibility(Player.bEchoNextCard ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		PlayerEchoText->SetText(INVTEXT("×2"));
	}
	if (DrawPileText)
	{
		DrawPileText->SetText(FText::FromString(FString::Printf(TEXT("%d/%d"), Match.GetDrawPile().Num(), Match.GetDiscardPile().Num())));
	}

	if (TargetPromptText)
	{
		FString PromptStr;
		if (IsAnimating() && ActiveAnimQueue.IsValidIndex(CurrentAnimStepIdx))
		{
			PromptStr = ActiveAnimQueue[CurrentAnimStepIdx].StepCaption;
		}
		else if (Match.GetTurnPlayedCards().IsValidIndex(PreviewPlayedRecordIndex))
		{
			const FRelicPlayedCardRecord& Rec = Match.GetTurnPlayedCards()[PreviewPlayedRecordIndex];
			PromptStr = FString::Printf(TEXT("虚影 · %s"), *Rec.CodeId.ToString());
		}
		TargetPromptText->SetVisibility(PromptStr.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
		TargetPromptText->SetText(FText::FromString(PromptStr));
	}

	if (EndTurnButton)
	{
		EndTurnButton->SetButtonEnabled(bPlaying);
	}
}

void UERRelicDeckPanel::RefreshBoardVisuals()
{
	FRelicGoBoardOverlayState Overlay;

	FRelicGoBoardSnapshot SnapToDisplay;
	TArray<FRelicPillarState> PlayerPillarsToDisplay;
	TArray<FRelicPillarState> EnemyPillarsToDisplay;
	const FRelicPlayedCardRecord* PreviewRecPtr = nullptr;

	if (IsAnimating())
	{
		const FRelicBoardAnimStep& Step = ActiveAnimQueue[CurrentAnimStepIdx];
		Overlay.bIsAnimating = true;
		Overlay.bCanClickBoard = false;
		Overlay.AnimStepKind = Step.Kind;
		Overlay.AnimHighlightCells = Step.HighlightCells;
		Overlay.AnimHighlightQuadrant = Step.HighlightQuadrant;
		Overlay.AnimBannerText = Step.StepCaption;
		Overlay.AnimProgress01 = Step.Duration > 0.001f ? FMath::Clamp(AnimStepElapsed / Step.Duration, 0.0f, 1.0f) : 1.0f;

		SnapToDisplay = Step.BoardSnapshot;
		PlayerPillarsToDisplay = Step.PlayerPillars;
		EnemyPillarsToDisplay = Step.EnemyPillars;
	}
	else
	{
		Overlay.bIsAnimating = false;
		Overlay.bCanClickBoard = false;
		PlayerPillarsToDisplay = Match.GetPlayer().Pillars;
		EnemyPillarsToDisplay = Match.GetEnemy().Pillars;

		if (Match.GetTurnPlayedCards().IsValidIndex(PreviewPlayedRecordIndex))
		{
			PreviewRecPtr = &Match.GetTurnPlayedCards()[PreviewPlayedRecordIndex];
			SnapToDisplay = PreviewRecPtr->PrePlaySnapshot;
			Overlay.bGhostPreviewActive = true;
			for (int32 Y = 0; Y < FRelicGoBoard::Size; ++Y)
			{
				for (int32 X = 0; X < FRelicGoBoard::Size; ++X)
				{
					const int32 Idx = FRelicGoBoard::ToIndex(X, Y);
					if (PreviewRecPtr->PrePlaySnapshot.Cells.IsValidIndex(Idx)
						&& PreviewRecPtr->PostPlaySnapshot.Cells.IsValidIndex(Idx)
						&& PreviewRecPtr->PrePlaySnapshot.Cells[Idx] != PreviewRecPtr->PostPlaySnapshot.Cells[Idx])
					{
						Overlay.GhostDiffCells.Add(FIntPoint(X, Y));
					}
				}
			}
		}
		else
		{
			SnapToDisplay = Match.GetBoard().MakeSnapshot();
		}
	}

	if (b3DBoardMode && LinkedBoardActor.IsValid())
	{
		bool bSnapSyncedThisCall = false;
		if (LastSyncedBoardRevision != BoardSyncRevision)
		{
			LastSyncedBoardRevision = BoardSyncRevision;
			bSnapSyncedThisCall = true;
			const bool bDoAnim = bNext3DSyncAnimate;
			bNext3DSyncAnimate = false;
			LinkedBoardActor->SyncFromBoardSnapshot(
				IsAnimating() ? SnapToDisplay : Match.GetBoard().MakeSnapshot(),
				EnemyPillarsToDisplay,
				bDoAnim,
				&Overlay.AnimHighlightCells,
				Overlay.AnimHighlightQuadrant);
			LinkedBoardActor->SyncPillarActors(PlayerPillarsToDisplay, EnemyPillarsToDisplay, bDoAnim);
		}

		const int32 DesiredGhostIdx = PreviewRecPtr ? PreviewPlayedRecordIndex : INDEX_NONE;
		if (bSnapSyncedThisCall || SyncedGhostPreviewIndex != DesiredGhostIdx)
		{
			SyncedGhostPreviewIndex = DesiredGhostIdx;
			if (PreviewRecPtr)
			{
				LinkedBoardActor->SetGhostBoardPreview(&PreviewRecPtr->PrePlaySnapshot, &PreviewRecPtr->PostPlaySnapshot);
			}
			else
			{
				LinkedBoardActor->SetGhostBoardPreview(nullptr);
			}
		}

		LinkedBoardActor->SetHUDTargetingState(ERelicTargetMode::None, {}, false);
		LinkedBoardActor->ClearEnemyIntentPreview();
		return;
	}

	if (GoBoardWidget)
	{
		GoBoardWidget->SetBoardVisualState(SnapToDisplay, PlayerPillarsToDisplay, EnemyPillarsToDisplay, Overlay);
	}
}

void UERRelicDeckPanel::RefreshHandCards()
{
	const TArray<FName>& Hand = Match.GetHand();
	const bool bPlaying = (Match.GetStatus() == ERelicMatchStatus::Playing) && !IsAnimating();
	const int32 CurrEnergy = Match.GetPlayer().Energy;

	for (int32 i = 0; i < HandSlots.Num(); ++i)
	{
		FHandCardWidgets& HandCard = HandSlots[i];
		if (!HandCard.RootContainer) { continue; }

		if (!Hand.IsValidIndex(i))
		{
			HandCard.BoundCodeId = NAME_None;
			HandCard.RootContainer->SetVisibility(ESlateVisibility::Collapsed);
			continue;
		}

		const FName CodeId = Hand[i];
		HandCard.BoundCodeId = CodeId;
		HandCard.RootContainer->SetVisibility(ESlateVisibility::Visible);

		bool bAffordable = false;
		if (const FRelicCardDef* Def = FRelicDeckMatch::FindCardDef(CodeId))
		{
			bAffordable = bPlaying && (CurrEnergy >= Def->EnergyCost);
		}
		HandCard.RootContainer->SetRenderOpacity(bAffordable ? 1.0f : 0.50f);
	}

	if (EmptyHandHintText)
	{
		EmptyHandHintText->SetVisibility(Hand.Num() == 0 ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void UERRelicDeckPanel::RefreshPlayedCards()
{
	const TArray<FRelicPlayedCardRecord>& Records = Match.GetTurnPlayedCards();
	if (UsedCardsFrameBorder)
	{
		UsedCardsFrameBorder->SetVisibility(Records.Num() > 0 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	for (int32 i = 0; i < PlayedSlots.Num(); ++i)
	{
		FPlayedCardWidgets& PCard = PlayedSlots[i];
		if (!PCard.RootContainer) { continue; }

		if (!Records.IsValidIndex(i))
		{
			PCard.BoundCodeId = NAME_None;
			PCard.RootContainer->SetVisibility(ESlateVisibility::Collapsed);
			continue;
		}

		const FRelicPlayedCardRecord& Rec = Records[i];
		PCard.BoundCodeId = Rec.CodeId;
		PCard.RootContainer->SetVisibility(ESlateVisibility::Visible);

		if (PCard.ActorTagText)
		{
			const bool bIsGhost = (PreviewPlayedRecordIndex == i);
			const FString WhoTag = Rec.bActorIsPlayer ? TEXT("我方") : TEXT("敌方");
			PCard.ActorTagText->SetText(FText::FromString(bIsGhost ? FString::Printf(TEXT("%s · 虚影"), *WhoTag) : WhoTag));
			PCard.ActorTagText->SetColorAndOpacity(FSlateColor(bIsGhost
				? FLinearColor(0.24f, 0.86f, 1.00f, 1.0f)
				: (Rec.bActorIsPlayer ? FLinearColor(0.55f, 0.86f, 0.96f, 0.88f) : RelicColCapture)));
		}
	}
}

void UERRelicDeckPanel::RefreshCardAnnotationsOnly()
{
	for (int32 i = 0; i < HandSlots.Num(); ++i)
	{
		const FHandCardWidgets& HandCard = HandSlots[i];
		if (HandCard.BoundCodeId.IsNone()) { continue; }
		const bool bSel = (SelectedHandIndex == i) || (SelectedHandIndex == INDEX_NONE && PreviewPlayedRecordIndex == INDEX_NONE && HandCard.BoundCodeId == SelectedCodeId);
		ApplyCardVisuals(
			HandCard.BoundCodeId, bSel,
			HandCard.CardBorder, HandCard.CategoryBar, HandCard.SelectButton,
			HandCard.CostText, HandCard.CodeText,
			HandCard.CustomNameText, HandCard.CustomDescText);
	}

	for (int32 i = 0; i < PlayedSlots.Num(); ++i)
	{
		const FPlayedCardWidgets& PCard = PlayedSlots[i];
		if (PCard.BoundCodeId.IsNone()) { continue; }
		const bool bSel = (PreviewPlayedRecordIndex == i);
		ApplyCardVisuals(
			PCard.BoundCodeId, bSel,
			PCard.CardBorder, PCard.CategoryBar, PCard.SelectButton,
			nullptr, PCard.CodeText,
			PCard.CustomNameText, nullptr);

		if (PCard.ActorTagText && Match.GetTurnPlayedCards().IsValidIndex(i))
		{
			const FRelicPlayedCardRecord& Rec = Match.GetTurnPlayedCards()[i];
			const bool bIsGhost = (PreviewPlayedRecordIndex == i);
			const FString WhoTag = Rec.bActorIsPlayer ? TEXT("我方") : TEXT("敌方");
			PCard.ActorTagText->SetText(FText::FromString(bIsGhost ? FString::Printf(TEXT("%s · 虚影"), *WhoTag) : WhoTag));
			PCard.ActorTagText->SetColorAndOpacity(FSlateColor(bIsGhost
				? FLinearColor(0.24f, 0.86f, 1.00f, 1.0f)
				: (Rec.bActorIsPlayer ? FLinearColor(0.55f, 0.86f, 0.96f, 0.88f) : RelicColCapture)));
		}
	}

	const FName IntentCode = Match.GetEnemyIntentCode();
	if (!IntentCode.IsNone())
	{
		const bool bSelIntent = (SelectedCodeId == IntentCode && SelectedHandIndex == INDEX_NONE && PreviewPlayedRecordIndex == INDEX_NONE);
		ApplyCardVisuals(
			IntentCode, bSelIntent,
			EnemyIntentBorder, EnemyIntentBar, EnemyIntentButton,
			nullptr, EnemyIntentCodeText,
			EnemyIntentNameText, nullptr);
	}

	for (FCodexChipWidgets& Chip : CodexChips)
	{
		const FRelicCardNote* Note = Match.FindNote(Chip.CodeId);
		const bool bSeen = Note && Note->bSeen;
		const bool bSel = (Chip.CodeId == SelectedCodeId);
		const ERelicGuessCategory Cat = Note ? Note->GuessCategory : ERelicGuessCategory::Unclassified;
		const bool bClassified = bSeen && (Cat != ERelicGuessCategory::Unclassified);
		const FLinearColor CatCol = bSeen ? GetCategoryColor(Cat) : FLinearColor(0.24f, 0.26f, 0.30f, 0.65f);

		if (Chip.DotImage)
		{
			Chip.DotImage->SetColorAndOpacity(CatCol);
		}
		if (Chip.CodeText)
		{
			Chip.CodeText->SetText(bSeen ? FText::FromName(Chip.CodeId) : INVTEXT("???"));
			Chip.CodeText->SetColorAndOpacity(FSlateColor(bSeen ? RelicColBone : RelicColDim));
		}
		if (Chip.ChipBorder)
		{
			const FLinearColor Outline = bClassified
				? (bSel ? FMath::Lerp(CatCol, FLinearColor::White, 0.28f) : CatCol)
				: (bSel ? RelicColBone : FLinearColor(CatCol.R, CatCol.G, CatCol.B, 0.35f));
			const FLinearColor FillCol = bClassified
				? FMath::Lerp(RelicColObsidian, CatCol, bSel ? 0.20f : 0.08f)
				: RelicColObsidian;
			Chip.ChipBorder->SetBrush(ERUI::RoundedBrush(0.0f, FillCol, bSel ? 2.5f : (bClassified ? 1.8f : 1.0f), Outline));
		}
		if (Chip.ChipButton)
		{
			Chip.ChipButton->SetIsEnabled(bSeen);
			StyleCardFrameButton(Chip.ChipButton, bSel, bClassified, CatCol);
		}
	}
}

void UERRelicDeckPanel::RefreshInspectorPanel()
{
	const FRelicCardDef* Def = FRelicDeckMatch::FindCardDef(SelectedCodeId);
	const FRelicCardNote* Note = Match.FindNote(SelectedCodeId);
	const ERelicGuessCategory CurrentCat = Note ? Note->GuessCategory : ERelicGuessCategory::Unclassified;
	const bool bClassified = (CurrentCat != ERelicGuessCategory::Unclassified);
	const FLinearColor CatCol = GetCategoryColor(CurrentCat);

	if (SideFrameBorder)
	{
		const FLinearColor PanelOutline = bClassified ? CatCol : FLinearColor(0.92f, 0.92f, 0.90f, 0.22f);
		SideFrameBorder->SetBrush(ERUI::RoundedBrush(0.0f, RelicColPlate, bClassified ? 1.5f : 1.0f, PanelOutline));
	}
	if (InspectorCodeText)
	{
		InspectorCodeText->SetText(Def ? FText::FromString(Def->CodeText) : INVTEXT("--"));
		InspectorCodeText->SetColorAndOpacity(FSlateColor(bClassified ? FMath::Lerp(CatCol, FLinearColor::White, 0.35f) : RelicColBone));
	}
	if (InspectorCostText)
	{
		InspectorCostText->SetText(Def ? FText::AsNumber(Def->EnergyCost) : FText::GetEmpty());
	}

	auto UpdateCatBtn = [CurrentCat](UERActionButton* Btn, ERelicGuessCategory Cat)
	{
		if (Btn)
		{
			Btn->SetUrgent(CurrentCat == Cat);
		}
	};
	UpdateCatBtn(CatUnclassifiedBtn, ERelicGuessCategory::Unclassified);
	UpdateCatBtn(CatPlacementBtn,    ERelicGuessCategory::Placement);
	UpdateCatBtn(CatCaptureBtn,      ERelicGuessCategory::Capture);
	UpdateCatBtn(CatManipulationBtn, ERelicGuessCategory::Manipulation);

	if (OfficialRevealBox && OfficialRevealText)
	{
		if (bRevealOfficialArchive && Match.GetStatus() == ERelicMatchStatus::AllCleared && Def)
		{
			OfficialRevealBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			OfficialRevealText->SetText(FText::FromString(FString::Printf(
				TEXT("%s · %s\n%s"),
				*RelicDeckCatalog::GetCategoryDisplayName(Def->TrueCategory), *Def->OfficialName, *Def->OfficialDesc)));
		}
		else
		{
			OfficialRevealBox->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void UERRelicDeckPanel::RefreshOutcomeOverlay()
{
	if (!OutcomeBanner) { return; }
	const ERelicMatchStatus St = Match.GetStatus();
	if (St == ERelicMatchStatus::Playing || IsAnimating())
	{
		OutcomeBanner->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	OutcomeBanner->SetVisibility(ESlateVisibility::Visible);

	if (St == ERelicMatchStatus::EncounterWon)
	{
		if (OutcomeTitleText) { OutcomeTitleText->SetText(INVTEXT("已击穿")); }
		if (OutcomePrimaryButton) { OutcomePrimaryButton->SetLabel(INVTEXT("下一关")); }
		if (RevealArchiveButton) { RevealArchiveButton->SetVisibility(ESlateVisibility::Collapsed); }
	}
	else if (St == ERelicMatchStatus::AllCleared)
	{
		if (OutcomeTitleText) { OutcomeTitleText->SetText(INVTEXT("全部击穿")); }
		if (OutcomePrimaryButton) { OutcomePrimaryButton->SetLabel(INVTEXT("重开")); }
		if (RevealArchiveButton)
		{
			RevealArchiveButton->SetVisibility(ESlateVisibility::Visible);
			RevealArchiveButton->SetLabel(bRevealOfficialArchive ? INVTEXT("隐藏档案") : INVTEXT("揭晓档案"));
		}
	}
	else
	{
		if (OutcomeTitleText) { OutcomeTitleText->SetText(INVTEXT("命柱碎裂")); }
		if (OutcomePrimaryButton) { OutcomePrimaryButton->SetLabel(INVTEXT("重来")); }
		if (RevealArchiveButton) { RevealArchiveButton->SetVisibility(ESlateVisibility::Collapsed); }
	}
}
