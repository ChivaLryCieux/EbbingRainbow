// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/FrontEnd/ERHallHUD.h"
#include "Animation/WidgetAnimation.h"
#include "Blueprint/WidgetTree.h"
#include "Core/ERLog.h"
#include "UI/Common/ERActionButton.h"
#include "UI/FrontEnd/ERHallButton.h"
#include "UI/Common/ERUIStatics.h"
#include "UI/Primitives/ERTechPrimitives.h"

#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"

TSharedRef<SWidget> UERHallHUD::RebuildWidget()
{
	if (!bLayoutBuilt)
	{
		bLayoutBuilt = true;
		BuildLayout();
	}
	return Super::RebuildWidget();
}

void UERHallHUD::NativePreConstruct()
{
	if (!bLayoutBuilt)
	{
		bLayoutBuilt = true;
		BuildLayout();
	}
	Super::NativePreConstruct();

	ApplyResonantLayoutStyle();
	if (IsDesignTime())
	{
		ApplyZenState(bPreviewZenMode);
	}
}

void UERHallHUD::NativeConstruct()
{
	if (!bLayoutBuilt)
	{
		bLayoutBuilt = true;
		BuildLayout();
	}
	Super::NativeConstruct();

	RefreshCampaignSaveNotice();

	// 标题主菜单 (按钮变量名保留旧蓝图兼容绑定; 文案/行为已是新游戏流程)
	if (PersonnelButton)
	{
		PersonnelButton->SetButtonTexts(INVTEXT("继续游戏"), FText::GetEmpty());
		PersonnelButton->OnButtonClicked.AddUniqueDynamic(this, &UERHallHUD::HandlePersonnelClicked);
	}
	if (RoutesButton)
	{
		RoutesButton->SetButtonTexts(INVTEXT("开始新游戏"), FText::GetEmpty());
		RoutesButton->OnButtonClicked.AddUniqueDynamic(this, &UERHallHUD::HandleRoutesClicked);
	}
	if (SituationButton)
	{
		SituationButton->SetButtonTexts(INVTEXT("读取存档"), FText::GetEmpty());
		SituationButton->OnButtonClicked.AddUniqueDynamic(this, &UERHallHUD::HandleSituationClicked);
	}
	if (SettingsButton)
	{
		SettingsButton->SetButtonTexts(INVTEXT("设置"), FText::GetEmpty());
		SettingsButton->OnButtonClicked.AddUniqueDynamic(this, &UERHallHUD::HandleSettingsClicked);
	}
	if (QuitButton)
	{
		QuitButton->SetButtonTexts(INVTEXT("退出游戏"), FText::GetEmpty());
		QuitButton->OnButtonClicked.AddUniqueDynamic(this, &UERHallHUD::HandleQuitClicked);
	}

	ApplyResonantLayoutStyle();

	if (!bBaseCached)
	{
		bBaseCached = true;
		if (NavBox)
		{
			BaseDockTranslation = NavBox->GetRenderTransform().Translation;
			BaseDockOpacity = NavBox->GetRenderOpacity();
		}
		if (MastheadContainer)
		{
			BaseMastheadTranslation = MastheadContainer->GetRenderTransform().Translation;
		}
	}

	if (bLayerFrontEndMode)
	{
		ApplyLayerFrontEndMode();
	}
	RefreshTitleMenuState();

	ApplyZenState(false);

	if (bEnableEntranceAnimation && !IsDesignTime())
	{
		EntranceTrack.Trigger(FMath::Max(0.45f, EntranceDuration));
		MastheadTagCipher.FinishImmediately();
		MastheadMetaCipher.FinishImmediately();
		if (PersonnelButton) { PersonnelButton->TriggerEntrancePulse(0.26f); }
		if (RoutesButton)    { RoutesButton->TriggerEntrancePulse(0.36f); }
		if (SituationButton) { SituationButton->TriggerEntrancePulse(0.46f); }
		if (SettingsButton)  { SettingsButton->TriggerEntrancePulse(0.56f); }
		if (QuitButton)      { QuitButton->TriggerEntrancePulse(0.66f); }
		ApplyEntrancePose();
	}
	else
	{
		EntranceTrack.FinishImmediately();
		ApplyEntrancePose();
	}

	if (Anim_Intro)
	{
		PlayAnimationForward(Anim_Intro);
	}
}

void UERHallHUD::BuildLayout()
{
	const UERUITheme* T = ERUI::Theme();

	if (!RootCanvas)
	{
		if (UCanvasPanel* Existing = Cast<UCanvasPanel>(WidgetTree->RootWidget))
		{
			RootCanvas = Existing;
		}
		else if (!WidgetTree->RootWidget)
		{
			RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
			WidgetTree->RootWidget = RootCanvas;
		}
	}
	if (!RootCanvas)
	{
		return;
	}
	RootCanvas->SetVisibility(ESlateVisibility::Visible);

	UCanvasPanel* DashCanvas = Cast<UCanvasPanel>(DashboardContainer);
	if (!DashCanvas)
	{
		DashCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("DashboardContainer"));
		DashCanvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		UCanvasPanelSlot* DS = RootCanvas->AddChildToCanvas(DashCanvas);
		DS->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		DS->SetOffsets(FMargin(0.0f));
		DashboardContainer = DashCanvas;
	}

	// 1. 全屏四角静谧光学标尺
	if (!CornerReticle)
	{
		CornerReticle = WidgetTree->ConstructWidget<UERCornerReticle>(UERCornerReticle::StaticClass(), TEXT("CornerReticle"));
		CornerReticle->TopRightCode = TEXT("");
		CornerReticle->BottomRightCode = TEXT("");
		CornerReticle->ReticleColor = FLinearColor(0.95f, 0.95f, 0.92f, 0.46f);
		CornerReticle->ShadowColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.65f);
		CornerReticle->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		UCanvasPanelSlot* RS = DashCanvas->AddChildToCanvas(CornerReticle);
		RS->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		RS->SetOffsets(FMargin(0.0f));
	}

	// 2. 左上《控制:共振》式巨型粗体标题碑 (黑曜石切角背板确保在明亮金色圣殿上锐利夺目)
	if (!MastheadContainer)
	{
		UOverlay* MastOv = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("MastheadContainer"));
		MastOv->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		MastheadContainer = MastOv;

		MastheadFrame = WidgetTree->ConstructWidget<UERTechFrame>(UERTechFrame::StaticClass(), TEXT("MastheadFrame"));
		MastheadFrame->Chamfer = FVector4(0.0f, 0.0f, 18.0f, 0.0f);
		MastheadFrame->FillColor = FLinearColor(0.006f, 0.007f, 0.010f, 0.88f);
		MastheadFrame->BorderColor = FLinearColor(0.92f, 0.92f, 0.90f, 0.16f);
		MastheadFrame->bDrawCornerBrackets = true;
		MastheadFrame->BracketLength = 10.0f;
		MastheadFrame->BracketColor = FLinearColor(0.92f, 0.92f, 0.90f, 0.68f);
		MastheadFrame->AccentEdge = EERAccentEdge::Left;
		MastheadFrame->bUsePrismAccent = true;
		MastheadFrame->AccentThickness = 4.0f;
		MastheadFrame->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		{
			UOverlaySlot* S = MastOv->AddChildToOverlay(MastheadFrame);
			S->SetHorizontalAlignment(HAlign_Fill);
			S->SetVerticalAlignment(VAlign_Fill);
		}

		UVerticalBox* MCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MastheadCol"));
		MCol->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		{
			UOverlaySlot* S = MastOv->AddChildToOverlay(MCol);
			S->SetPadding(FMargin(24.0f, 16.0f, 34.0f, 16.0f));
		}

		MastheadTagText = ERUI::MakeText(this, INVTEXT("虹膜基金会 · 银河军事指挥服务"), EERTypeScale::Micro, T->BoneSecondary, false);
		MCol->AddChildToVerticalBox(MastheadTagText);

		MastheadTitleText = ERUI::MakeText(this, INVTEXT("虹不我与"), EERTypeScale::Hero, T->Bone);
		MCol->AddChildToVerticalBox(MastheadTitleText);

		MastheadDivider = WidgetTree->ConstructWidget<UERTechDivider>(UERTechDivider::StaticClass(), TEXT("MastheadDivider"));
		MastheadDivider->SetVisibility(ESlateVisibility::Collapsed);
		MCol->AddChildToVerticalBox(MastheadDivider);

		MastheadMetaText = ERUI::MakeText(this, INVTEXT("我们面向全银河提供军事指挥服务"), EERTypeScale::Micro, T->BoneSecondary, false);
		MCol->AddChildToVerticalBox(MastheadMetaText);

		UCanvasPanelSlot* MS = DashCanvas->AddChildToCanvas(MastOv);
		MS->SetAnchors(FAnchors(0.0f, 0.0f));
		MS->SetPosition(FVector2D(72.0f, 58.0f));
		MS->SetAutoSize(true);
	}

	// 3. 左下纯白排印纵向导航: 继续游戏 / 开始新游戏 / 读取存档 / 设置 / 退出游戏
	//    (旧蓝图设计器里的底部双按钮 DockBox 仅作兼容绑定, 折叠隐藏)
	if (DockBox)
	{
		DockBox->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (!NavBox)
	{
		NavBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("NavBox"));
		NavBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		UCanvasPanelSlot* DockSlot = DashCanvas->AddChildToCanvas(NavBox);
		DockSlot->SetAnchors(FAnchors(0.0f, 1.0f));
		DockSlot->SetAlignment(FVector2D(0.0f, 1.0f));
		DockSlot->SetPosition(FVector2D(64.0f, -82.0f));
		DockSlot->SetAutoSize(true);

		auto MakeNavButton = [&](const TCHAR* Name, const FText& Code) -> UERHallButton*
		{
			UERHallButton* B = WidgetTree->ConstructWidget<UERHallButton>(UERHallButton::StaticClass(), Name);
			B->IndexCode = Code;
			B->AccentColor = T->Accent;
			B->bPrimary = true;
			return B;
		};

		PersonnelButton = MakeNavButton(TEXT("NavPersonnelButton"), INVTEXT("01"));
		RoutesButton    = MakeNavButton(TEXT("NavRoutesButton"), INVTEXT("02"));
		SituationButton = MakeNavButton(TEXT("NavSituationButton"), INVTEXT("03"));
		SettingsButton  = MakeNavButton(TEXT("NavSettingsButton"), INVTEXT("04"));
		QuitButton      = MakeNavButton(TEXT("NavQuitButton"), INVTEXT("05"));

		UERHallButton* NavButtons[] = { PersonnelButton, RoutesButton, SituationButton, SettingsButton, QuitButton };
		for (UERHallButton* Btn : NavButtons)
		{
			NavBox->AddChildToVerticalBox(Btn)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
		}

		MenuStatusText = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Micro, T->BoneSecondary, false);
		MenuStatusText->SetAutoWrapText(true);
		NavBox->AddChildToVerticalBox(MenuStatusText)->SetPadding(FMargin(14.0f, 6.0f, 0.0f, 0.0f));
	}
	if (NavBox && !QuitButton)
	{
		QuitButton = WidgetTree->ConstructWidget<UERHallButton>(UERHallButton::StaticClass(), TEXT("NavQuitButton"));
		QuitButton->IndexCode = INVTEXT("05");
		QuitButton->AccentColor = T->Accent;
		QuitButton->bPrimary = true;
		NavBox->AddChildToVerticalBox(QuitButton)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
	}
	if (NavBox && !MenuStatusText)
	{
		MenuStatusText = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Micro, T->BoneSecondary, false);
		MenuStatusText->SetAutoWrapText(true);
		NavBox->AddChildToVerticalBox(MenuStatusText)->SetPadding(FMargin(14.0f, 6.0f, 0.0f, 0.0f));
	}

	// 4. 观景模式提示条 (无底卡纯白字 + 错位黑影)
	if (!ZenHintBorder)
	{
		ZenHintBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ZenHintBorder"));
		ZenHintBorder->SetBrush(ERUI::TransparentBrush());
		ZenHintBorder->SetPadding(FMargin(0.0f));
		ZenHintBorder->SetVisibility(ESlateVisibility::Hidden);

		ZenHintText = ERUI::MakeText(this, ZenHintMessage, EERTypeScale::Micro, T->BoneSecondary, false);
		ZenHintBorder->SetContent(ZenHintText);

		UCanvasPanelSlot* HintSlot = RootCanvas->AddChildToCanvas(ZenHintBorder);
		HintSlot->SetAnchors(FAnchors(0.5f, 1.0f));
		HintSlot->SetAlignment(FVector2D(0.5f, 1.0f));
		HintSlot->SetPosition(FVector2D(0.0f, -32.0f));
		HintSlot->SetAutoSize(true);
	}

	// 右上银河战役存档提示 (无底卡纯白字 + 错位黑影, 正常时折叠)
	if (!CampaignSaveNoticeBorder)
	{
		CampaignSaveNoticeBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("CampaignSaveNoticeBorder"));
		CampaignSaveNoticeBorder->SetBrush(ERUI::TransparentBrush());
		CampaignSaveNoticeBorder->SetPadding(FMargin(0.0f));
		CampaignSaveNoticeBorder->SetVisibility(ESlateVisibility::Collapsed);

		CampaignSaveNoticeText = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Micro, T->BoneSecondary, false);
		CampaignSaveNoticeText->SetAutoWrapText(true);
		CampaignSaveNoticeBorder->SetContent(CampaignSaveNoticeText);

		UCanvasPanelSlot* NoticeSlot = RootCanvas->AddChildToCanvas(CampaignSaveNoticeBorder);
		NoticeSlot->SetAnchors(FAnchors(1.0f, 0.0f));
		NoticeSlot->SetAlignment(FVector2D(1.0f, 0.0f));
		NoticeSlot->SetPosition(FVector2D(-72.0f, 58.0f));
		NoticeSlot->SetAutoSize(true);
	}

	// 读取存档抽屉: 无底卡建筑竖线 + 纯白错位阴影列表
	if (!LoadMenuBorder)
	{
		LoadMenuBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("LoadMenuBorder"));
		LoadMenuBorder->SetBrush(ERUI::TransparentBrush());
		LoadMenuBorder->SetPadding(FMargin(0.0f));
		LoadMenuBorder->SetVisibility(ESlateVisibility::Collapsed);

		UHorizontalBox* LoadWrap = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("LoadMenuWrap"));
		LoadMenuBorder->SetContent(LoadWrap);

		UImage* SepLine = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("LoadMenuSepLine"));
		SepLine->SetBrush(ERUI::WhiteBrush(FVector2D(1.0f, 1.0f)));
		SepLine->SetColorAndOpacity(FLinearColor(0.99f, 0.99f, 0.98f, 0.35f));
		{
			UHorizontalBoxSlot* SS = LoadWrap->AddChildToHorizontalBox(SepLine);
			SS->SetVerticalAlignment(VAlign_Fill);
			SS->SetPadding(FMargin(0.0f, 4.0f, 20.0f, 4.0f));
		}

		UVerticalBox* LoadCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("LoadMenuCol"));
		LoadWrap->AddChildToHorizontalBox(LoadCol);

		UTextBlock* LoadTitle = ERUI::MakeText(this, INVTEXT("选择战役检查点"), EERTypeScale::Title, T->Bone, false);
		ERUI::ApplyResonantText(LoadTitle, 17, true, 140, FLinearColor(0.99f, 0.99f, 0.98f, 0.96f), FVector2D(2.0f, 2.5f), 0.86f);
		LoadCol->AddChildToVerticalBox(LoadTitle)->SetPadding(FMargin(4.0f, 0.0f, 0.0f, 10.0f));

		LoadSlotListBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("LoadSlotListBox"));
		LoadCol->AddChildToVerticalBox(LoadSlotListBox);

		LoadMenuStatusText = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Micro, T->BoneSecondary, false);
		ERUI::ApplyResonantText(LoadMenuStatusText, 13, false, 80, FLinearColor(0.99f, 0.99f, 0.98f, 0.78f), FVector2D(1.5f, 2.0f), 0.86f);
		LoadMenuStatusText->SetAutoWrapText(true);
		LoadCol->AddChildToVerticalBox(LoadMenuStatusText)->SetPadding(FMargin(4.0f, 6.0f, 0.0f, 8.0f));

		UERActionButton* BackBtn = UERActionButton::Make(this, INVTEXT("返回"), 17, false);
		BackBtn->SetResonantHudStyle(true, true);
		BackBtn->SetMinSize(140.0f, 0.0f);
		BackBtn->SetNativeClick([this]() { HideLoadMenu(); });
		LoadCol->AddChildToVerticalBox(BackBtn);

		UCanvasPanelSlot* LoadSlot = RootCanvas->AddChildToCanvas(LoadMenuBorder);
		LoadSlot->SetAnchors(FAnchors(0.0f, 1.0f));
		LoadSlot->SetAlignment(FVector2D(0.0f, 1.0f));
		LoadSlot->SetPosition(FVector2D(304.0f, -82.0f));
		LoadSlot->SetAutoSize(true);
	}

	// 空设置界面 (关卡前端): 居中黑曜石卡片 + 标题 + 空白内容区 + 返回。
	if (!SettingsPanelBorder)
	{
		SettingsPanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("SettingsPanelBorder"));
		SettingsPanelBorder->SetBrush(ERUI::RoundedBrush(0.0f, FLinearColor(0.006f, 0.007f, 0.010f, 0.94f), 1.0f, FLinearColor(0.92f, 0.92f, 0.90f, 0.28f)));
		SettingsPanelBorder->SetPadding(FMargin(38.0f, 30.0f, 38.0f, 30.0f));
		SettingsPanelBorder->SetVisibility(ESlateVisibility::Collapsed);

		UVerticalBox* SettingsCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("SettingsCol"));
		SettingsPanelBorder->SetContent(SettingsCol);

		UTextBlock* SettingsTitle = ERUI::MakeText(this, INVTEXT("设置"), EERTypeScale::Title, T->Bone, false);
		ERUI::ApplyResonantText(SettingsTitle, 34, true, 160, FLinearColor(0.99f, 0.99f, 0.98f, 1.0f), FVector2D(2.0f, 3.0f), 0.82f);
		SettingsCol->AddChildToVerticalBox(SettingsTitle)->SetPadding(FMargin(4.0f, 0.0f, 0.0f, 12.0f));

		UImage* SettingsRule = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("SettingsRule"));
		SettingsRule->SetBrush(ERUI::WhiteBrush(FVector2D(1.0f, 1.0f)));
		SettingsRule->SetColorAndOpacity(FLinearColor(0.92f, 0.92f, 0.90f, 0.22f));
		SettingsCol->AddChildToVerticalBox(SettingsRule)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 18.0f));

		// 空设置内容区：后续的选项直接加入 SettingsBodyBox。
		SettingsBodyBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("SettingsBodyBox"));
		UVerticalBoxSlot* SettingsBodySlot = SettingsCol->AddChildToVerticalBox(SettingsBodyBox);
		SettingsBodySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		SettingsBodySlot->SetPadding(FMargin(4.0f, 4.0f, 4.0f, 18.0f));

		UERActionButton* SettingsBack = UERActionButton::Make(this, INVTEXT("返回"), 17, false);
		SettingsBack->SetResonantHudStyle(true, true);
		SettingsBack->SetMinSize(140.0f, 0.0f);
		SettingsBack->SetNativeClick([this]() { CloseSettingsPanel(); });
		SettingsCol->AddChildToVerticalBox(SettingsBack);

		if (UCanvasPanelSlot* SettingsSlot = RootCanvas->AddChildToCanvas(SettingsPanelBorder))
		{
			SettingsSlot->SetAnchors(FAnchors(0.5f, 0.5f));
			SettingsSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			SettingsSlot->SetPosition(FVector2D(0.0f, 0.0f));
			SettingsSlot->SetSize(FVector2D(760.0f, 460.0f));
		}
	}

#if !UE_BUILD_SHIPPING
	// 右下调试面板 (仅 Esc 暂停且宿主注入了调试动作时显示；挂在 DashCanvas 下随设置/观景自动隐藏)
	if (!DebugPanelBorder)
	{
		DebugPanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("DebugPanelBorder"));
		DebugPanelBorder->SetBrush(ERUI::RoundedBrush(0.0f, FLinearColor(0.006f, 0.007f, 0.010f, 0.88f), 1.0f, FLinearColor(0.92f, 0.92f, 0.90f, 0.24f)));
		DebugPanelBorder->SetPadding(FMargin(22.0f, 18.0f, 22.0f, 16.0f));
		DebugPanelBorder->SetVisibility(ESlateVisibility::Collapsed);

		UVerticalBox* DebugCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("DebugCol"));
		DebugPanelBorder->SetContent(DebugCol);

		UTextBlock* DebugTitle = ERUI::MakeText(this, INVTEXT("DEBUG · 调试"), EERTypeScale::Micro, T->BoneSecondary, false);
		ERUI::ApplyResonantText(DebugTitle, 13, true, 120, FLinearColor(0.96f, 0.72f, 0.22f, 0.95f), FVector2D(1.5f, 2.0f), 0.86f);
		DebugCol->AddChildToVerticalBox(DebugTitle)->SetPadding(FMargin(4.0f, 0.0f, 0.0f, 8.0f));

		UImage* DebugRule = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("DebugRule"));
		DebugRule->SetBrush(ERUI::WhiteBrush(FVector2D(1.0f, 1.0f)));
		DebugRule->SetColorAndOpacity(FLinearColor(0.92f, 0.92f, 0.90f, 0.20f));
		DebugCol->AddChildToVerticalBox(DebugRule)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));

		DebugActionListBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("DebugActionListBox"));
		DebugCol->AddChildToVerticalBox(DebugActionListBox);

		if (UCanvasPanelSlot* DebugSlot = DashCanvas->AddChildToCanvas(DebugPanelBorder))
		{
			DebugSlot->SetAnchors(FAnchors(1.0f, 1.0f));
			DebugSlot->SetAlignment(FVector2D(1.0f, 1.0f));
			DebugSlot->SetPosition(FVector2D(-72.0f, -82.0f));
			DebugSlot->SetAutoSize(true);
		}
	}
#endif

	// 第一人称准星与交互提示均挂在 RootCanvas, 不受标题菜单 Dashboard 隐藏影响
	if (!CrosshairDot)
	{
		CrosshairDot = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("CrosshairDot"));
		CrosshairDot->SetBrush(ERUI::RoundedBrush(2.0f, FLinearColor(0.96f, 0.97f, 1.0f, 0.80f), 0.0f, FLinearColor::Transparent));
		CrosshairDot->SetVisibility(ESlateVisibility::Hidden);
		UCanvasPanelSlot* CrossSlot = RootCanvas->AddChildToCanvas(CrosshairDot);
		CrossSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		CrossSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		CrossSlot->SetSize(FVector2D(4.0f, 4.0f));
	}

	if (!InteractionPromptBorder)
	{
		InteractionPromptBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("InteractionPromptBorder"));
		InteractionPromptBorder->SetBrush(ERUI::TransparentBrush());
		InteractionPromptBorder->SetPadding(FMargin(0.0f));
		InteractionPromptBorder->SetVisibility(ESlateVisibility::Hidden);
		InteractionPromptText = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Micro, T->Bone, false);
		InteractionPromptBorder->SetContent(InteractionPromptText);

		UCanvasPanelSlot* PromptSlot = RootCanvas->AddChildToCanvas(InteractionPromptBorder);
		PromptSlot->SetAnchors(FAnchors(0.5f, 1.0f));
		PromptSlot->SetAlignment(FVector2D(0.5f, 1.0f));
		PromptSlot->SetPosition(FVector2D(0.0f, -118.0f));
		PromptSlot->SetAutoSize(true);
	}

	if (!ResourcePanelBorder)
	{
		ResourcePanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ResourcePanelBorder"));
		ResourcePanelBorder->SetBrush(ERUI::TransparentBrush());
		ResourcePanelBorder->SetPadding(FMargin(0.0f));
		ResourcePanelBorder->SetVisibility(ESlateVisibility::Hidden);

		UVerticalBox* ResourceRows = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ResourcePanelRows"));
		ResourcePanelBorder->SetContent(ResourceRows);
		auto MakeResourceRow = [&]() -> UTextBlock*
		{
			UTextBlock* Row = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Micro, T->Bone, false);
			ERUI::ApplyResonantText(Row, 16, true, 120, FLinearColor(0.99f, 0.99f, 0.98f, 0.94f), FVector2D(1.6f, 2.2f), 0.88f);
			ResourceRows->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 4.0f));
			return Row;
		};
		OxygenResourceText = MakeResourceRow();
		PowerResourceText = MakeResourceRow();
		CoinsResourceText = MakeResourceRow();

		UCanvasPanelSlot* ResourceSlot = RootCanvas->AddChildToCanvas(ResourcePanelBorder);
		ResourceSlot->SetAnchors(FAnchors(0.0f, 0.0f));
		ResourceSlot->SetPosition(FVector2D(40.0f, 36.0f));
		ResourceSlot->SetAutoSize(true);
	}

	ApplyResonantLayoutStyle();
}

void UERHallHUD::ApplyResonantLayoutStyle()
{
	if (CornerReticle)   { CornerReticle->SetVisibility(ESlateVisibility::Collapsed); }
	if (MastheadFrame)   { MastheadFrame->SetVisibility(ESlateVisibility::Collapsed); }
	if (MastheadDivider) { MastheadDivider->SetVisibility(ESlateVisibility::Collapsed); }
	if (DockBox)         { DockBox->SetVisibility(ESlateVisibility::Collapsed); }

	static constexpr TCHAR TitleZhPath[] = TEXT("/Game/UI/Textures/T_UI_Title_Zh.T_UI_Title_Zh");
	UTexture2D* TitleZhTex = LoadObject<UTexture2D>(nullptr, TitleZhPath);

	if (TitleZhTex)
	{
		UOverlay* TitleImgOv = Cast<UOverlay>(WidgetTree->FindWidget(TEXT("MastheadTitleImageOverlay")));
		if (!TitleImgOv)
		{
			UVerticalBox* MastCol = MastheadTitleText ? Cast<UVerticalBox>(MastheadTitleText->GetParent()) : nullptr;
			if (!MastCol && MastheadTitleRow)
			{
				MastCol = Cast<UVerticalBox>(MastheadTitleRow->GetParent());
			}
			if (!MastCol && MastheadContainer)
			{
				if (UOverlay* MastOv = Cast<UOverlay>(MastheadContainer))
				{
					for (int32 Idx = 0; Idx < MastOv->GetChildrenCount(); ++Idx)
					{
						if (UVerticalBox* Candidate = Cast<UVerticalBox>(MastOv->GetChildAt(Idx)))
						{
							MastCol = Candidate;
							break;
						}
					}
				}
			}

			if (MastCol)
			{
				constexpr float TitleDisplayHeight = 480.0f;
				TitleImgOv = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("MastheadTitleImageOverlay"));
				TitleImgOv->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

				UImage* TitleShadow = ERUI::MakeLogoImage(this, TitleZhTex, TitleDisplayHeight);
				TitleShadow->SetColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.80f));
				TitleShadow->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
				if (UOverlaySlot* SS = TitleImgOv->AddChildToOverlay(TitleShadow))
				{
					SS->SetHorizontalAlignment(HAlign_Left);
					SS->SetVerticalAlignment(VAlign_Top);
					SS->SetPadding(FMargin(5.0f, 7.0f, 0.0f, 0.0f));
				}

				UImage* TitleMain = ERUI::MakeLogoImage(this, TitleZhTex, TitleDisplayHeight);
				TitleMain->SetColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 1.0f));
				TitleMain->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
				if (UOverlaySlot* MS = TitleImgOv->AddChildToOverlay(TitleMain))
				{
					MS->SetHorizontalAlignment(HAlign_Left);
					MS->SetVerticalAlignment(VAlign_Top);
					MS->SetPadding(FMargin(0.0f, 0.0f, 5.0f, 7.0f));
				}

				if (UVerticalBoxSlot* TS = MastCol->AddChildToVerticalBox(TitleImgOv))
				{
					TS->SetHorizontalAlignment(HAlign_Left);
					TS->SetPadding(FMargin(0.0f));
				}
			}
		}

		if (TitleImgOv)
		{
			TitleImgOv->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
		if (MastheadTitleRow)    { MastheadTitleRow->SetVisibility(ESlateVisibility::Collapsed); }
		if (MastheadLogoOverlay) { MastheadLogoOverlay->SetVisibility(ESlateVisibility::Collapsed); }
		if (MastheadTagText)     { MastheadTagText->SetVisibility(ESlateVisibility::Collapsed); }
		if (MastheadTitleText)   { MastheadTitleText->SetVisibility(ESlateVisibility::Collapsed); }
		if (MastheadMetaText)    { MastheadMetaText->SetVisibility(ESlateVisibility::Collapsed); }

		if (MastheadContainer)
		{
			if (UCanvasPanelSlot* MS = Cast<UCanvasPanelSlot>(MastheadContainer->Slot))
			{
				MS->SetAnchors(FAnchors(0.0f, 0.0f));
				MS->SetAlignment(FVector2D(0.0f, 0.0f));
				MS->SetPosition(FVector2D(72.0f, 58.0f));
				MS->SetAutoSize(true);
			}
			if (UWidget* ParentCol = TitleImgOv ? TitleImgOv->GetParent() : nullptr)
			{
				if (UOverlaySlot* ColSlot = Cast<UOverlaySlot>(ParentCol->Slot))
				{
					ColSlot->SetPadding(FMargin(0.0f));
				}
			}
		}
	}
	else
	{
		if (MastheadTitleText && !MastheadTitleRow)
		{
			if (UVerticalBox* MastCol = Cast<UVerticalBox>(MastheadTitleText->GetParent()))
			{
				MastheadTitleRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("MastheadTitleRow"));
				MastheadTitleRow->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

				if (UTexture2D* IrisTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/Textures/T_UI_Faction_Iris_White.T_UI_Faction_Iris_White")))
				{
					constexpr float LogoSize = 128.0f;
					MastheadLogoOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("MastheadLogoOverlay"));
					MastheadLogoOverlay->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

					UImage* LogoShadow = ERUI::MakeLogoImage(this, IrisTex, LogoSize);
					LogoShadow->SetColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.80f));
					LogoShadow->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
					if (UOverlaySlot* SS = MastheadLogoOverlay->AddChildToOverlay(LogoShadow))
					{
						SS->SetHorizontalAlignment(HAlign_Left);
						SS->SetVerticalAlignment(VAlign_Top);
						SS->SetPadding(FMargin(5.0f, 7.0f, 0.0f, 0.0f));
					}

					UImage* LogoMain = ERUI::MakeLogoImage(this, IrisTex, LogoSize);
					LogoMain->SetColorAndOpacity(FLinearColor(0.99f, 0.99f, 0.98f, 1.0f));
					LogoMain->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
					if (UOverlaySlot* MS = MastheadLogoOverlay->AddChildToOverlay(LogoMain))
					{
						MS->SetHorizontalAlignment(HAlign_Left);
						MS->SetVerticalAlignment(VAlign_Top);
						MS->SetPadding(FMargin(0.0f, 0.0f, 5.0f, 7.0f));
					}

					if (UHorizontalBoxSlot* LS = MastheadTitleRow->AddChildToHorizontalBox(MastheadLogoOverlay))
					{
						LS->SetVerticalAlignment(VAlign_Center);
						LS->SetPadding(FMargin(0.0f, 4.0f, 24.0f, 0.0f));
					}
				}

				const bool bMoveDivider = MastheadDivider && MastheadDivider->GetParent() == MastCol;
				const bool bMoveMeta = MastheadMetaText && MastheadMetaText->GetParent() == MastCol;
				if (bMoveDivider) { MastheadDivider->RemoveFromParent(); }
				if (bMoveMeta)    { MastheadMetaText->RemoveFromParent(); }

				MastheadTitleText->RemoveFromParent();
				if (UHorizontalBoxSlot* TS = MastheadTitleRow->AddChildToHorizontalBox(MastheadTitleText))
				{
					TS->SetVerticalAlignment(VAlign_Center);
					TS->SetPadding(FMargin(0.0f));
				}

				if (UVerticalBoxSlot* RS = MastCol->AddChildToVerticalBox(MastheadTitleRow))
				{
					RS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
				}
				if (bMoveDivider)
				{
					MastCol->AddChildToVerticalBox(MastheadDivider);
				}
				if (bMoveMeta)
				{
					MastCol->AddChildToVerticalBox(MastheadMetaText);
				}
			}
		}

		if (MastheadContainer)
		{
			if (UCanvasPanelSlot* MS = Cast<UCanvasPanelSlot>(MastheadContainer->Slot))
			{
				MS->SetAnchors(FAnchors(0.0f, 0.0f));
				MS->SetAlignment(FVector2D(0.0f, 0.0f));
				MS->SetPosition(FVector2D(72.0f, 58.0f));
				MS->SetAutoSize(true);
			}
			if (UWidget* ParentCol = MastheadTitleRow ? MastheadTitleRow->GetParent() : (MastheadTitleText ? MastheadTitleText->GetParent() : nullptr))
			{
				if (UOverlaySlot* ColSlot = Cast<UOverlaySlot>(ParentCol->Slot))
				{
					ColSlot->SetPadding(FMargin(0.0f));
				}
			}
		}

		if (MastheadTagText)
		{
			MastheadTagText->SetVisibility(ESlateVisibility::Collapsed);
		}
		if (MastheadTitleText)
		{
			MastheadTitleText->SetText(INVTEXT("虹不我与"));
			ERUI::ApplyResonantText(MastheadTitleText, 124, true, 160,
				FLinearColor(0.99f, 0.99f, 0.98f, 1.00f), FVector2D(5.0f, 7.0f), 0.80f);
			if (UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(MastheadTitleText->Slot))
			{
				S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
			}
		}
		if (MastheadMetaText)
		{
			MastheadMetaText->SetText(INVTEXT("我们面向全银河提供军事指挥服务"));
			ERUI::ApplyResonantText(MastheadMetaText, 15, false, 220,
				FLinearColor(0.99f, 0.99f, 0.98f, 0.88f), FVector2D(1.5f, 2.5f), 0.86f);
			if (UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(MastheadMetaText->Slot))
			{
				S->SetPadding(FMargin(4.0f, 0.0f, 0.0f, 0.0f));
			}
		}
	}

	if (NavBox)
	{
		if (UCanvasPanelSlot* DockSlot = Cast<UCanvasPanelSlot>(NavBox->Slot))
		{
			DockSlot->SetAnchors(FAnchors(0.0f, 1.0f));
			DockSlot->SetAlignment(FVector2D(0.0f, 1.0f));
			DockSlot->SetPosition(FVector2D(64.0f, -82.0f));
			DockSlot->SetAutoSize(true);
		}
	}
	if (MenuStatusText)
	{
		ERUI::ApplyResonantText(MenuStatusText, 13, false, 100,
			FLinearColor(0.99f, 0.99f, 0.98f, 0.80f), FVector2D(1.5f, 2.0f), 0.86f);
	}

	if (ZenHintBorder)
	{
		ZenHintBorder->SetBrush(ERUI::TransparentBrush());
		ZenHintBorder->SetPadding(FMargin(0.0f));
	}
	if (ZenHintText)
	{
		FText HintText = ZenHintMessage;
		if (HintText.ToString().Contains(TEXT("ZEN MODE")))
		{
			HintText = INVTEXT("观景模式 · 点击任意位置或按 ESC 返回");
		}
		if (!HintText.IsEmpty())
		{
			ZenHintText->SetText(HintText);
		}
		ERUI::ApplyResonantText(ZenHintText, 13, false, 180,
			FLinearColor(0.99f, 0.99f, 0.98f, 0.82f), FVector2D(1.5f, 2.0f), 0.86f);
	}

	if (CampaignSaveNoticeBorder)
	{
		CampaignSaveNoticeBorder->SetBrush(ERUI::TransparentBrush());
		CampaignSaveNoticeBorder->SetPadding(FMargin(0.0f));
	}
	if (CampaignSaveNoticeText)
	{
		ERUI::ApplyResonantText(CampaignSaveNoticeText, 13, false, 100,
			FLinearColor(0.99f, 0.99f, 0.98f, 0.86f), FVector2D(1.5f, 2.0f), 0.86f);
	}

	if (InteractionPromptBorder)
	{
		InteractionPromptBorder->SetBrush(ERUI::TransparentBrush());
		InteractionPromptBorder->SetPadding(FMargin(0.0f));
	}
	if (InteractionPromptText)
	{
		ERUI::ApplyResonantText(InteractionPromptText, 19, true, 160,
			FLinearColor(0.99f, 0.99f, 0.98f, 0.98f), FVector2D(2.0f, 3.0f), 0.90f);
	}
}

void UERHallHUD::ShowTitleMenu()
{
	bFirstPersonMode = false;
	HideLoadMenu();
	if (SettingsPanelBorder) { SettingsPanelBorder->SetVisibility(ESlateVisibility::Collapsed); }
	if (DashboardContainer)
	{
		DashboardContainer->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	if (CrosshairDot) { CrosshairDot->SetVisibility(ESlateVisibility::Hidden); }
	if (ZenHintBorder) { ZenHintBorder->SetVisibility(ESlateVisibility::Hidden); }
	if (ResourcePanelBorder) { ResourcePanelBorder->SetVisibility(ESlateVisibility::Hidden); }
	SetInteractionPromptVisible(false);
	RefreshTitleMenuState();
}

void UERHallHUD::SetTitleMenuHidden(bool bHidden)
{
	if (bHidden)
	{
		HideLoadMenu();
	}
	if (DashboardContainer)
	{
		DashboardContainer->SetVisibility(
			bHidden ? ESlateVisibility::Hidden : (bFirstPersonMode ? ESlateVisibility::Hidden : ESlateVisibility::SelfHitTestInvisible));
	}
}

void UERHallHUD::EnterFirstPersonMode()
{
	bFirstPersonMode = true;
	HideLoadMenu();
	if (SettingsPanelBorder) { SettingsPanelBorder->SetVisibility(ESlateVisibility::Collapsed); }
	if (DashboardContainer)
	{
		DashboardContainer->SetVisibility(ESlateVisibility::Hidden);
	}
	if (CrosshairDot) { CrosshairDot->SetVisibility(ESlateVisibility::HitTestInvisible); }
	if (ZenHintBorder) { ZenHintBorder->SetVisibility(ESlateVisibility::Hidden); }
	if (ResourcePanelBorder) { ResourcePanelBorder->SetVisibility(ESlateVisibility::HitTestInvisible); }
}

void UERHallHUD::SetDiegeticFocusMode(bool bFocused)
{
	if (!bFirstPersonMode) { return; }
	const ESlateVisibility Vis = bFocused ? ESlateVisibility::Hidden : ESlateVisibility::HitTestInvisible;
	if (CrosshairDot) { CrosshairDot->SetVisibility(Vis); }
	if (ZenHintBorder) { ZenHintBorder->SetVisibility(ESlateVisibility::Hidden); }
	if (ResourcePanelBorder) { ResourcePanelBorder->SetVisibility(Vis); }
	if (bFocused && InteractionPromptBorder)
	{
		InteractionPromptBorder->SetVisibility(ESlateVisibility::Hidden);
	}
}

void UERHallHUD::SetInteractionPromptVisible(bool bVisible, const FText& PromptText)
{
	if (InteractionPromptText)
	{
		InteractionPromptText->SetText(PromptText);
	}
	if (InteractionPromptBorder)
	{
		InteractionPromptBorder->SetVisibility(bVisible && bFirstPersonMode && !PromptText.IsEmpty()
			? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
}

void UERHallHUD::SetMenuStatus(const FText& Message, bool bError)
{
	if (!MenuStatusText) { return; }
	MenuStatusText->SetText(Message);
	MenuStatusText->SetColorAndOpacity(FSlateColor(bError
		? FLinearColor(1.0f, 0.34f, 0.24f, 0.95f)
		: ERUI::Theme()->BoneSecondary));
}

void UERHallHUD::SetLayerFrontEndMode(bool bEnabled)
{
	bLayerFrontEndMode = bEnabled;
	if (bLayerFrontEndMode)
	{
		ApplyLayerFrontEndMode();
	}
	RefreshTitleMenuState();
}

void UERHallHUD::ApplyLayerFrontEndMode()
{
	if (!bLayerFrontEndMode) { return; }
	HideLoadMenu();
	if (SituationButton) { SituationButton->SetVisibility(ESlateVisibility::Collapsed); }
	if (SettingsButton) { SettingsButton->IndexCode = INVTEXT("03"); }
	if (QuitButton)
	{
		QuitButton->IndexCode = INVTEXT("04");
	}
	SetMenuStatus(FText::GetEmpty());
}

void UERHallHUD::OpenSettingsPanel()
{
	if (bFirstPersonMode) { return; }
	HideLoadMenu();
	if (SettingsPanelBorder)
	{
		SettingsPanelBorder->SetVisibility(ESlateVisibility::Visible);
	}
	if (DashboardContainer)
	{
		DashboardContainer->SetVisibility(ESlateVisibility::Hidden);
	}
}

void UERHallHUD::CloseSettingsPanel()
{
	if (SettingsPanelBorder)
	{
		SettingsPanelBorder->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (!bFirstPersonMode && DashboardContainer)
	{
		DashboardContainer->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
}

bool UERHallHUD::IsSettingsPanelOpen() const
{
	return SettingsPanelBorder && SettingsPanelBorder->GetVisibility() == ESlateVisibility::Visible;
}

void UERHallHUD::RefreshFrontEndState()
{
	RefreshTitleMenuState();
	RefreshCampaignSaveNotice();
#if !UE_BUILD_SHIPPING
	RefreshDebugActions();
#endif
}

#if !UE_BUILD_SHIPPING
void UERHallHUD::SetDebugActions(TArray<FERFrontEndDebugAction> InActions)
{
	DebugActions = MoveTemp(InActions);
	RebuildDebugActionList();
	SetDebugPanelVisible(bDebugPanelRequested);
}

void UERHallHUD::RebuildDebugActionList()
{
	DebugActionButtons.Reset();
	if (!DebugActionListBox)
	{
		return;
	}
	DebugActionListBox->ClearChildren();
	for (int32 I = 0; I < DebugActions.Num(); ++I)
	{
		const FERFrontEndDebugAction& Entry = DebugActions[I];
		const FText Label = Entry.LabelProvider ? Entry.LabelProvider() : FText::FromName(Entry.Id);
		UERActionButton* Btn = UERActionButton::Make(this, Label, 16, true, false);
		Btn->SetResonantHudStyle(true, true);
		Btn->SetMinSize(220.0f, 0.0f);
		Btn->SetUrgent(Entry.ActiveProvider ? Entry.ActiveProvider() : false);
		TWeakObjectPtr<UERHallHUD> WeakSelf(this);
		Btn->SetNativeClick([WeakSelf, I]()
		{
			if (UERHallHUD* Self = WeakSelf.Get())
			{
				if (Self->DebugActions.IsValidIndex(I) && Self->DebugActions[I].Action)
				{
					Self->DebugActions[I].Action();
					if (WeakSelf.IsValid())
					{
						Self->RefreshDebugActions();
					}
				}
			}
		});
		DebugActionListBox->AddChildToVerticalBox(Btn)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
		DebugActionButtons.Add(Btn);
	}
}

void UERHallHUD::SetDebugPanelVisible(bool bVisible)
{
	bDebugPanelRequested = bVisible;
	if (!DebugPanelBorder)
	{
		return;
	}
	const bool bShow = bDebugPanelRequested && !DebugActions.IsEmpty();
	if (bShow && DebugActionButtons.Num() != DebugActions.Num())
	{
		RebuildDebugActionList();
	}
	DebugPanelBorder->SetVisibility(bShow ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	if (bShow)
	{
		RefreshDebugActions();
	}
}

bool UERHallHUD::IsDebugPanelVisible() const
{
	return DebugPanelBorder && DebugPanelBorder->GetVisibility() == ESlateVisibility::Visible;
}

void UERHallHUD::RefreshDebugActions()
{
	for (int32 I = 0; I < DebugActions.Num() && I < DebugActionButtons.Num(); ++I)
	{
		if (UERActionButton* Btn = DebugActionButtons[I].Get())
		{
			if (DebugActions[I].LabelProvider)
			{
				Btn->SetLabel(DebugActions[I].LabelProvider());
			}
			Btn->SetUrgent(DebugActions[I].ActiveProvider ? DebugActions[I].ActiveProvider() : false);
		}
	}
}

bool UERHallHUD::ClickDebugAction(FName ActionId)
{
	for (int32 I = 0; I < DebugActions.Num(); ++I)
	{
		if (DebugActions[I].Id == ActionId && DebugActions[I].Action)
		{
			DebugActions[I].Action();
			RefreshDebugActions();
			return true;
		}
	}
	return false;
}
#endif

void UERHallHUD::RefreshTitleMenuState()
{
	const bool bCanContinue = bLayerFrontEndMode || !CanContinueProvider || CanContinueProvider();
	if (PersonnelButton)
	{
		PersonnelButton->SetIsEnabled(bCanContinue);
		PersonnelButton->SetRenderOpacity(1.0f);
	}
	if (MenuStatusText)
	{
		const FText NoSaveText = INVTEXT("未检测到可用战役存档");
		if (!bCanContinue)
		{
			SetMenuStatus(NoSaveText, true);
		}
		else if (MenuStatusText->GetText().EqualTo(NoSaveText))
		{
			SetMenuStatus(FText::GetEmpty());
		}
	}
}

void UERHallHUD::ShowLoadMenu()
{
	if (bFirstPersonMode || bLayerFrontEndMode) { return; }
	RebuildLoadSlotList();
	if (LoadMenuBorder)
	{
		LoadMenuBorder->SetVisibility(ESlateVisibility::Visible);
	}
}

void UERHallHUD::HideLoadMenu()
{
	if (LoadMenuBorder)
	{
		LoadMenuBorder->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UERHallHUD::RebuildLoadSlotList()
{
	if (!LoadSlotListBox) { return; }
	LoadSlotListBox->ClearChildren();
	if (LoadMenuStatusText) { LoadMenuStatusText->SetText(FText::GetEmpty()); }

	TArray<FERFrontEndLoadSlot> Slots;
	if (LoadSlotsProvider)
	{
		LoadSlotsProvider(Slots);
	}

	int32 ValidCount = 0;
	for (const FERFrontEndLoadSlot& Entry : Slots)
	{
		if (Entry.SlotIndex == INDEX_NONE) { continue; }
		++ValidCount;
		const int32 SlotIndex = Entry.SlotIndex;
		UERActionButton* SlotButton = UERActionButton::Make(this, FText::FromString(Entry.Label), 16, true);
		SlotButton->SetResonantHudStyle(true, true);
		SlotButton->SetMinSize(560.0f, 0.0f);
		SlotButton->SetNativeClick([this, SlotIndex]() { HandleLoadSlotClicked(SlotIndex); });
		LoadSlotListBox->AddChildToVerticalBox(SlotButton)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
	}

	if (ValidCount == 0 && LoadMenuStatusText)
	{
		LoadMenuStatusText->SetText(INVTEXT("没有可读取的持久化战役检查点。PIE/命令行沙盘请直接开始新游戏。"));
	}
}

void UERHallHUD::HandleLoadSlotClicked(int32 SlotIndex)
{
	if (LoadSlotAction && LoadSlotAction(SlotIndex))
	{
		EnterFirstPersonFromMenu();
		return;
	}
	SetMenuStatus(INVTEXT("读取该战役检查点失败"), true);
	RebuildLoadSlotList();
}

void UERHallHUD::EnterFirstPersonFromMenu()
{
	if (OnEnterRequested.IsBound())
	{
		OnEnterRequested.Broadcast();
		return;
	}
	EnterFirstPersonMode();
}

void UERHallHUD::NativeDestruct()
{
	Super::NativeDestruct();
}

void UERHallHUD::RefreshCampaignSaveNotice()
{
	const FText Notice = (!bLayerFrontEndMode && SaveNoticeProvider) ? SaveNoticeProvider() : FText::GetEmpty();
	if (CampaignSaveNoticeText)
	{
		CampaignSaveNoticeText->SetText(Notice);
	}
	if (CampaignSaveNoticeBorder)
	{
		CampaignSaveNoticeBorder->SetVisibility(Notice.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}
}

void UERHallHUD::ApplyEntrancePose()
{
	const float ReticleE = EntranceTrack.Expo(0.00f, 0.45f);
	const float MastE    = EntranceTrack.Expo(0.04f, 0.50f);
	const float DivE     = EntranceTrack.Expo(0.16f, 0.42f);
	const float DockE    = EntranceTrack.Quint(0.18f, 0.55f);

	if (CornerReticle)
	{
		CornerReticle->SetRevealAlpha(ReticleE);
	}
	if (MastheadContainer)
	{
		MastheadContainer->SetRenderOpacity(MastE);
		MastheadContainer->SetRenderTranslation(BaseMastheadTranslation + FVector2D(-18.0f * (1.0f - MastE), 0.0f));
	}
	if (MastheadFrame)
	{
		MastheadFrame->SetMotionState(MastE, 0.0f, MastE < 0.99f ? MastE : 1.0f);
	}
	if (MastheadDivider)
	{
		MastheadDivider->SetRevealAlpha(DivE);
	}
	if (NavBox)
	{
		NavBox->SetRenderOpacity(BaseDockOpacity * DockE);
		NavBox->SetRenderTranslation(BaseDockTranslation + FVector2D(0.0f, (1.0f - DockE) * EntranceOffsetY));
	}
}

void UERHallHUD::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (EntranceTrack.Tick(InDeltaTime))
	{
		ApplyEntrancePose();
	}

	FString Decoded;
	if (MastheadTagCipher.Tick(InDeltaTime, Decoded) && MastheadTagText)
	{
		MastheadTagText->SetText(FText::FromString(Decoded));
	}
	if (MastheadMetaCipher.Tick(InDeltaTime, Decoded) && MastheadMetaText)
	{
		MastheadMetaText->SetText(FText::FromString(Decoded));
	}

	if (bFirstPersonMode && ResourceTextProvider)
	{
		FERFrontEndResourceReadout Readout;
		ResourceTextProvider(Readout);
		{
			const UERUITheme* T = ERUI::Theme();
			if (OxygenResourceText)
			{
				if (Readout.OxygenText != CachedOxygenResource)
				{
					OxygenResourceText->SetText(FText::FromString(Readout.OxygenText));
					CachedOxygenResource = Readout.OxygenText;
				}
				const int32 WantLow = Readout.bOxygenLow ? 1 : 0;
				if (WantLow != CachedOxygenLowState)
				{
					CachedOxygenLowState = WantLow;
					OxygenResourceText->SetColorAndOpacity(Readout.bOxygenLow ? T->DangerColor : FLinearColor(0.98f, 0.98f, 0.96f, 0.96f));
				}
			}
			if (PowerResourceText)
			{
				if (Readout.PowerText != CachedPowerResource)
				{
					PowerResourceText->SetText(FText::FromString(Readout.PowerText));
					CachedPowerResource = Readout.PowerText;
				}
				const int32 WantLow = Readout.bPowerLow ? 1 : 0;
				if (WantLow != CachedPowerLowState)
				{
					CachedPowerLowState = WantLow;
					PowerResourceText->SetColorAndOpacity(Readout.bPowerLow ? T->DangerColor : FLinearColor(0.98f, 0.98f, 0.96f, 0.96f));
				}
			}
			if (CoinsResourceText && Readout.CoinsText != CachedCoinsResource)
			{
				CoinsResourceText->SetText(FText::FromString(Readout.CoinsText));
				CachedCoinsResource = Readout.CoinsText;
			}
		}
	}
}

FReply UERHallHUD::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bZenMode)
	{
		ToggleZenMode();
		return FReply::Handled();
	}
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

void UERHallHUD::ToggleZenMode()
{
	SetZenMode(!bZenMode);
}

void UERHallHUD::SetZenMode(bool bInZenMode)
{
	bZenMode = bInZenMode;
	ApplyZenState(bZenMode);
	if (Anim_ZenEnter && !IsDesignTime())
	{
		PlayAnimation(Anim_ZenEnter, 0.0f, 1, bZenMode ? EUMGSequencePlayMode::Forward : EUMGSequencePlayMode::Reverse);
	}
	if (!IsDesignTime())
	{
		BP_OnZenModeChanged(bZenMode);
	}
}

void UERHallHUD::ApplyZenState(bool bInZen)
{
	if (DashboardContainer)
	{
		DashboardContainer->SetVisibility(bInZen || bFirstPersonMode ? ESlateVisibility::Hidden : ESlateVisibility::SelfHitTestInvisible);
	}
	else if (NavBox)
	{
		NavBox->SetVisibility(bInZen || bFirstPersonMode ? ESlateVisibility::Hidden : ESlateVisibility::SelfHitTestInvisible);
	}
	if (ZenHintBorder)
	{
		ZenHintBorder->SetVisibility(bInZen ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Hidden);
	}
}

UWorld* UERHallHUD::ResolvePlayWorld() const
{
	if (UWorld* W = GetWorld())
	{
		return W;
	}
	if (GEngine)
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::PIE || Context.WorldType == EWorldType::Game)
			{
				if (UWorld* Candidate = Context.World())
				{
					return Candidate;
				}
			}
		}
		return GEngine->GetCurrentPlayWorld();
	}
	return nullptr;
}

void UERHallHUD::LaunchRouteMap()
{
	if (!OnLaunchRouteRequested.IsBound())
	{
		UE_LOG(LogERHall, Warning, TEXT("[Hall] LaunchRouteMap requested but no host handler is bound."));
		return;
	}
	OnLaunchRouteRequested.Broadcast();
}

void UERHallHUD::HandlePersonnelClicked()
{
	UE_LOG(LogERHall, Log, TEXT("[Hall] Continue Game clicked."));
	BP_OnPersonnelClicked();

	if (bLayerFrontEndMode)
	{
		// Cosmos 前端: 继续游戏与开始新游戏等价，都是接管玩家控制器并进入玩家 HUD。
		EnterFirstPersonFromMenu();
		return;
	}
	if (ContinueAction && ContinueAction())
	{
		EnterFirstPersonFromMenu();
		return;
	}
	SetMenuStatus(INVTEXT("无法读取最新战役存档"), true);
	RefreshTitleMenuState();
}

void UERHallHUD::HandleRoutesClicked()
{
	UE_LOG(LogERHall, Log, TEXT("[Hall] Start New Game clicked."));
	BP_OnRoutesClicked();

	if (bLayerFrontEndMode)
	{
		EnterFirstPersonFromMenu();
		return;
	}
	if (NewGameAction && NewGameAction())
	{
		EnterFirstPersonFromMenu();
		return;
	}
	SetMenuStatus(INVTEXT("新战役初始化或存档写入失败"), true);
}

void UERHallHUD::HandleSituationClicked()
{
	UE_LOG(LogERHall, Log, TEXT("[Hall] Load Game clicked."));
	if (bLayerFrontEndMode)
	{
		return;
	}
	if (LoadMenuBorder && LoadMenuBorder->GetVisibility() == ESlateVisibility::Visible)
	{
		HideLoadMenu();
	}
	else
	{
		ShowLoadMenu();
	}
}

void UERHallHUD::HandleSettingsClicked()
{
	UE_LOG(LogERHall, Log, TEXT("[Hall] Settings clicked -> Galactic Panel (Tab 3)."));
	if (bLayerFrontEndMode)
	{
		OpenSettingsPanel();
		return;
	}
	OnSettingsRequested.Broadcast();
}

void UERHallHUD::HandleQuitClicked()
{
	UE_LOG(LogERHall, Log, TEXT("[Hall] Quit Game clicked."));
	UWorld* World = ResolvePlayWorld();
	UKismetSystemLibrary::QuitGame(World ? static_cast<UObject*>(World) : static_cast<UObject*>(this),
		GetOwningPlayer(), EQuitPreference::Quit, false);
}
