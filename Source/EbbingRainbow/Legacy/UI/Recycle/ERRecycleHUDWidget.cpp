// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/UI/Recycle/ERRecycleHUDWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Legacy/DroneSystem/RecycleDepositZone.h"
#include "Legacy/DroneSystem/RecycleDrone.h"
#include "Legacy/DroneSystem/RecycleEnemyDrone.h"
#include "Legacy/DroneSystem/RecycleGameMode.h"
#include "Legacy/DroneSystem/RecycleJunkActor.h"
#include "Legacy/DroneSystem/RecyclePlayerController.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Legacy/Legion/FPS/LegionCommanderCharacter.h"
#include "Environment/LegionWeather.h"
#include "Legacy/Stock/StockMarketSubsystem.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "UI/Common/ERActionButton.h"
#include "UI/Common/ERUIStatics.h"
#include "UI/Common/ERUITheme.h"
#include "UI/Primitives/ERTechPrimitives.h"


TSharedRef<SWidget> UERRecycleHUDWidget::RebuildWidget()
{
	if (!bBuilt)
	{
		bBuilt = true;
		Build();
	}
	return Super::RebuildWidget();
}

void UERRecycleHUDWidget::Build()
{
	const UERUITheme* T = ERUI::Theme();
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
	Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	WidgetTree->RootWidget = Root;
	RootPanel = Root;

	auto Anchor = [](UWidget* W, UCanvasPanel* P, const FAnchors& A, const FVector2D& Align,
		const FVector2D& Pos, bool bAutoSize = true)
	{
		UCanvasPanelSlot* S = P->AddChildToCanvas(W);
		S->SetAnchors(A);
		S->SetAlignment(Align);
		S->SetPosition(Pos);
		S->SetAutoSize(bAutoSize);
		return S;
	};

	// ---- 右上角：无底盒纯白错位阴影排印 (大字倒计时 + 虹彩标线 + 入库/估值/气象) ----
	{
		UVerticalBox* TopRightBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TopRightBox"));
		TopRightBox->SetVisibility(ESlateVisibility::HitTestInvisible);

		TimerText = ERUI::MakeText(this, INVTEXT("03:00"), EERTypeScale::Display, FLinearColor(0.99f, 0.99f, 0.98f, 1.0f), true);
		ERUI::ApplyResonantText(TimerText, 44, true, 60, FLinearColor(0.99f, 0.99f, 0.98f, 1.0f), FVector2D(2.5f, 3.5f), 0.88f);
		TimerText->SetJustification(ETextJustify::Right);
		TopRightBox->AddChildToVerticalBox(TimerText)->SetHorizontalAlignment(HAlign_Right);

		TopPrismBar = WidgetTree->ConstructWidget<UERPrismBar>(UERPrismBar::StaticClass(), TEXT("TopPrismBar"));
		TopPrismBar->bVertical = false;
		TopPrismBar->BarSize = FVector2D(176.0f, 3.0f);
		UVerticalBoxSlot* PrismSlot = TopRightBox->AddChildToVerticalBox(TopPrismBar);
		PrismSlot->SetHorizontalAlignment(HAlign_Right);
		PrismSlot->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 6.0f));

		TelemetryText = ERUI::MakeText(this, INVTEXT("入库 0 · 估值 0"), EERTypeScale::Caption, FLinearColor(0.96f, 0.96f, 0.94f, 0.92f));
		ERUI::ApplyResonantText(TelemetryText, 14, true, 40, FLinearColor(0.96f, 0.96f, 0.94f, 0.92f), FVector2D(1.5f, 2.0f), 0.86f);
		TelemetryText->SetJustification(ETextJustify::Right);
		TopRightBox->AddChildToVerticalBox(TelemetryText)->SetHorizontalAlignment(HAlign_Right);

		PositionHintText = ERUI::MakeText(this, INVTEXT("市场预期估值 220"), EERTypeScale::Caption, T->Accent);
		ERUI::ApplyResonantText(PositionHintText, 13, true, 30, T->Accent, FVector2D(1.5f, 2.0f), 0.84f);
		PositionHintText->SetJustification(ETextJustify::Right);
		UVerticalBoxSlot* PosSlot = TopRightBox->AddChildToVerticalBox(PositionHintText);
		PosSlot->SetHorizontalAlignment(HAlign_Right);
		PosSlot->SetPadding(FMargin(0.0f, 3.0f, 0.0f, 0.0f));

		Anchor(TopRightBox, Root, FAnchors(1.0f, 0.0f), FVector2D(1.0f, 0.0f),
			FVector2D(-T->ScreenMargin, 28.0f));
	}

	// ---- 右下角：极简动态操作提示 ----
	{
		KeyHintText = ERUI::MakeText(this, INVTEXT("Q 声波扫描    E 撤离信标    M 紧急撤离    Tab 股价终端"),
			EERTypeScale::Caption, FLinearColor(0.94f, 0.94f, 0.92f, 0.78f));
		ERUI::ApplyResonantText(KeyHintText, 13, true, 30, FLinearColor(0.94f, 0.94f, 0.92f, 0.78f),
			FVector2D(1.5f, 2.0f), 0.84f);
		KeyHintText->SetJustification(ETextJustify::Right);
		KeyHintText->SetVisibility(ESlateVisibility::HitTestInvisible);
		Anchor(KeyHintText, Root, FAnchors(1.0f, 1.0f), FVector2D(1.0f, 1.0f),
			FVector2D(-T->ScreenMargin, -36.0f));
	}

	// ---- 中下方：信标激活交互提示 ----
	{
		BeaconPromptText = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Body, T->Accent);
		ERUI::ApplyResonantText(BeaconPromptText, 17, true, 40, T->Accent, FVector2D(1.5f, 2.0f), 0.88f);
		BeaconPromptText->SetJustification(ETextJustify::Center);
		BeaconPromptText->SetVisibility(ESlateVisibility::Collapsed);
		Anchor(BeaconPromptText, Root, FAnchors(0.5f, 1.0f), FVector2D(0.5f, 1.0f),
			FVector2D(0.0f, -124.0f));
	}

	// ---- 左下角：指令播报 (位于生命条与无人机图标坞上方) ----
	{
		ToastText = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Body, T->Accent);
		ERUI::ApplyResonantText(ToastText, 15, true, 30, T->Accent, FVector2D(1.5f, 2.0f), 0.88f);
		ToastText->SetVisibility(ESlateVisibility::Collapsed);
		Anchor(ToastText, Root, FAnchors(0.0f, 1.0f), FVector2D(0.0f, 1.0f),
			FVector2D(T->ScreenMargin, -138.0f));
	}

	// ---- 战果覆盖层 (仅任务结束时显示) ----
	{
		ResultRoot = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("ResultRoot"));
		ResultRoot->SetVisibility(ESlateVisibility::Collapsed);
		UCanvasPanelSlot* FullSlot = Root->AddChildToCanvas(ResultRoot);
		FullSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		FullSlot->SetOffsets(FMargin(0.0f));

		ResultScrim = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ResultScrim"));
		ResultScrim->SetVisibility(ESlateVisibility::Visible);
		ResultScrim->SetBrush(ERUI::WhiteBrush());
		ResultScrim->SetBrushColor(FLinearColor(T->InkScrim.R, T->InkScrim.G, T->InkScrim.B, 0.82f));
		UCanvasPanelSlot* ScrimSlot = ResultRoot->AddChildToCanvas(ResultScrim);
		ScrimSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		ScrimSlot->SetOffsets(FMargin(0.0f));

		UVerticalBox* CenterBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ResultCenter"));
		CenterBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

		UERPrismBar* ResPrism = WidgetTree->ConstructWidget<UERPrismBar>(UERPrismBar::StaticClass(), TEXT("ResPrism"));
		ResPrism->bVertical = false;
		ResPrism->BarSize = FVector2D(320.0f, 3.0f);
		CenterBox->AddChildToVerticalBox(ResPrism)->SetHorizontalAlignment(HAlign_Center);

		ResultTitleText = ERUI::MakeText(this, INVTEXT("安全撤离"), EERTypeScale::Display, T->Bone);
		ERUI::ApplyResonantText(ResultTitleText, 64, true, 160, FLinearColor(0.99f, 0.99f, 0.98f, 1.0f),
			FVector2D(3.5f, 5.0f), 0.90f);
		UVerticalBoxSlot* TitleSlot = CenterBox->AddChildToVerticalBox(ResultTitleText);
		TitleSlot->SetHorizontalAlignment(HAlign_Center);
		TitleSlot->SetPadding(FMargin(0.0f, 18.0f, 0.0f, 8.0f));

		ResultSummaryText = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Title, T->AllyMark);
		ERUI::ApplyResonantText(ResultSummaryText, 22, true, 60, T->AllyMark, FVector2D(2.0f, 2.5f), 0.88f);
		UVerticalBoxSlot* SumSlot = CenterBox->AddChildToVerticalBox(ResultSummaryText);
		SumSlot->SetHorizontalAlignment(HAlign_Center);
		SumSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));

		ResultEarningsText = ERUI::MakeText(this, FText::GetEmpty(), EERTypeScale::Body, T->Accent);
		ERUI::ApplyResonantText(ResultEarningsText, 16, true, 40, T->Accent, FVector2D(1.5f, 2.0f), 0.86f);
		ResultEarningsText->SetJustification(ETextJustify::Center);
		UVerticalBoxSlot* EarnSlot = CenterBox->AddChildToVerticalBox(ResultEarningsText);
		EarnSlot->SetHorizontalAlignment(HAlign_Center);
		EarnSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 16.0f));

		ResultItemsBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ResultItemsBox"));
		CenterBox->AddChildToVerticalBox(ResultItemsBox)->SetHorizontalAlignment(HAlign_Center);

		ReturnToHallButton = UERActionButton::Make(this, INVTEXT("返回大厅"), 16, true, false);
		ReturnToHallButton->SetVisibility(ESlateVisibility::Visible);
		ReturnToHallButton->SetMinSize(220.0f, 44.0f);
		ReturnToHallButton->SetNativeClick([this]() { OnReturnToHallClicked(); });
		UVerticalBoxSlot* BtnSlot = CenterBox->AddChildToVerticalBox(ReturnToHallButton);
		BtnSlot->SetHorizontalAlignment(HAlign_Center);
		BtnSlot->SetPadding(FMargin(0.0f, 28.0f, 0.0f, 0.0f));

		Anchor(CenterBox, ResultRoot, FAnchors(0.5f, 0.5f), FVector2D(0.5f, 0.5f), FVector2D(0.0f, -20.0f));
	}

	ReticleFocusSpring = FERFloatSpring::Tactile(0.0f);
	ConfirmPulseSpring = FERFloatSpring::Snappy(0.0f);
}

void UERRecycleHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	AnimTime += InDeltaTime;
	RefreshTexts(InDeltaTime);
}

void UERRecycleHUDWidget::RefreshTexts(float DeltaTime)
{
	UWorld* World = GetWorld();
	ARecycleGameMode* GM = World ? Cast<ARecycleGameMode>(World->GetAuthGameMode()) : nullptr;
	if (!GM || !GM->IsMissionStarted()) { return; }

	const UERUITheme* T = ERUI::Theme();

	// 弹簧更新：准星聚焦 & 指令脉冲 & 受伤闪红
	ARecyclePlayerController* PC = Cast<ARecyclePlayerController>(GetOwningPlayer());
	const bool bHasJunkFocus = PC && PC->GetFocusedJunk() != nullptr;
	const bool bHasEnemyFocus = PC && PC->GetFocusedEnemy() != nullptr;
	ReticleFocusSpring.SetTarget((bHasJunkFocus || bHasEnemyFocus) ? 1.0f : 0.0f);
	ReticleFocusSpring.Tick(DeltaTime);

	if (GM->GetLastCommandTime() > ObservedCommandTime + KINDA_SMALL_NUMBER)
	{
		ObservedCommandTime = GM->GetLastCommandTime();
		ConfirmPulseSpring.Value = 1.0f;
		ConfirmPulseSpring.Velocity = 0.0f;
	}
	ConfirmPulseSpring.SetTarget(0.0f);
	ConfirmPulseSpring.Tick(DeltaTime);

	if (const ALegionCommanderCharacter* Commander = Cast<ALegionCommanderCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)))
	{
		const float HP = Commander->GetCurrentHP();
		if (LastObservedHP >= 0.0f && HP < LastObservedHP - 0.5f)
		{
			HitFlashTimer = 0.35f;
		}
		LastObservedHP = HP;
	}
	HitFlashTimer = FMath::Max(0.0f, HitFlashTimer - DeltaTime);

	// 倒计时与状态
	const bool bHoldPhase = (GM->GetMissionPhase() == ERecycleMissionPhase::ExtractionHold);
	if (TimerText)
	{
		const int32 Sec = FMath::Max(0, FMath::CeilToInt(GM->GetTimeRemaining()));
		TimerText->SetText(FText::FromString(FString::Printf(TEXT("%02d:%02d"), Sec / 60, Sec % 60)));
		const FLinearColor Col = (bHoldPhase || Sec < 25) ? T->DangerColor : FLinearColor(0.99f, 0.99f, 0.98f, 1.0f);
		TimerText->SetColorAndOpacity(Col);
	}

	if (TelemetryText)
	{
		const FString WeatherName = FLegionWeatherSystem::GetPresetName(GM->GetWeatherPreset());
		TelemetryText->SetText(FText::FromString(FString::Printf(
			TEXT("已入库 %d 件 · 估值 %d · %s"),
			GM->GetSecuredJunkCount(), GM->GetSecuredValuePreview(), *WeatherName)));
	}

	if (PositionHintText)
	{
		if (const UStockMarketSubsystem* Market = UStockMarketSubsystem::Get(this))
		{
			const FERStockPosition& Pos = Market->GetActivePosition();
			const int32 ExpRev = Market->GetExpectedMissionRevenue();
			if (Pos.Type == EERStockPositionType::Long)
			{
				PositionHintText->SetText(FText::FromString(FString::Printf(TEXT("做多持仓 · 目标估值 ≥ %d"), ExpRev)));
				PositionHintText->SetColorAndOpacity(T->AllyMark);
			}
			else if (Pos.Type == EERStockPositionType::Short)
			{
				PositionHintText->SetText(FText::FromString(FString::Printf(TEXT("秘密做空 · 制造事故砸盘（预期 %d）"), ExpRev)));
				PositionHintText->SetColorAndOpacity(T->DangerColor);
			}
			else
			{
				PositionHintText->SetText(FText::FromString(FString::Printf(TEXT("市场预期估值 %d（按 Tab 操盘）"), ExpRev)));
				PositionHintText->SetColorAndOpacity(FLinearColor(0.92f, 0.92f, 0.90f, 0.72f));
			}
		}
	}

	if (KeyHintText)
	{
		const float ScanCD = GM->GetScanCooldownRemaining();
		const FString FlashHint = FString::Printf(TEXT("F 手电(%s)"), PC ? *PC->GetFlashlightModeLabel() : TEXT("关"));
		const FString ScanHint = (ScanCD > 0.2f)
			? FString::Printf(TEXT("Q 冷却 %ds"), FMath::CeilToInt(ScanCD))
			: TEXT("Q 声波扫描");
		KeyHintText->SetText(FText::FromString(FString::Printf(
			TEXT("%s    C/Ctrl 潜行    %s    E 折跃门    M 紧急撤离    Tab 终端"), *FlashHint, *ScanHint)));
	}

	if (BeaconPromptText)
	{
		if (GM->GetMissionPhase() == ERecycleMissionPhase::Scavenging && GM->IsNearDepositBeacon())
		{
			BeaconPromptText->SetText(FText::FromString(FString::Printf(
				TEXT("[E] 稳定折跃传送门 · 坚守 %.0f 秒"), GM->GetExtractionHoldDuration())));
			BeaconPromptText->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			BeaconPromptText->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	// 指令播报渐变
	if (ToastText)
	{
		const FString Feedback = GM->GetCommandFeedback();
		if (!Feedback.IsEmpty() && Feedback != LastToastString)
		{
			LastToastString = Feedback;
			ToastFadeTimer = 3.2f;
			ToastText->SetText(FText::FromString(Feedback));
			ToastText->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		if (ToastFadeTimer > 0.0f)
		{
			ToastFadeTimer = FMath::Max(0.0f, ToastFadeTimer - DeltaTime);
			const float Alpha = (ToastFadeTimer < 0.6f) ? (ToastFadeTimer / 0.6f) : 1.0f;
			const FLinearColor BaseCol = (bHoldPhase || !GM->WasLastCommandAccepted())
				? (GM->WasLastCommandAccepted() ? T->Accent : T->DangerColor)
				: T->Accent;
			ToastText->SetColorAndOpacity(ERUI::Fade(BaseCol, Alpha));
			if (ToastFadeTimer <= 0.0f)
			{
				ToastText->SetVisibility(ESlateVisibility::Collapsed);
				LastToastString.Reset();
			}
		}
	}

	// 任务结算覆盖层
	if (GM->IsMissionFinished())
	{
		ShowMissionResult();
	}
}

void UERRecycleHUDWidget::ShowMissionResult()
{
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	if (RootPanel)
	{
		RootPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	if (ResultRoot)
	{
		ResultRoot->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	if (!bResultPopulated)
	{
		PopulateResultPanel();
	}
}

void UERRecycleHUDWidget::OnReturnToHallClicked()
{
	if (UWorld* World = GetWorld())
	{
		if (ARecycleGameMode* GM = Cast<ARecycleGameMode>(World->GetAuthGameMode()))
		{
			GM->RequestReturnToHall();
		}
	}
}

void UERRecycleHUDWidget::PopulateResultPanel()
{
	bResultPopulated = true;
	UWorld* World = GetWorld();
	ARecycleGameMode* GM = World ? Cast<ARecycleGameMode>(World->GetAuthGameMode()) : nullptr;
	if (!GM) { return; }

	const UERUITheme* T = ERUI::Theme();
	const FRecycleMissionResult& R = GM->GetMissionResult();

	if (ResultTitleText)
	{
		if (R.bPlayerDowned)
		{
			ResultTitleText->SetText(INVTEXT("信号失联 · 脱离"));
			ResultTitleText->SetColorAndOpacity(T->DangerColor);
		}
		else if (!R.bExtractedCleanly)
		{
			ResultTitleText->SetText(INVTEXT("紧急撤离"));
			ResultTitleText->SetColorAndOpacity(T->Accent);
		}
		else
		{
			ResultTitleText->SetText(INVTEXT("安全撤离"));
			ResultTitleText->SetColorAndOpacity(FLinearColor(0.99f, 0.99f, 0.98f, 1.0f));
		}
	}

	if (ResultSummaryText)
	{
		FString Sum = FString::Printf(TEXT("入库 %d 件  ·  估值 %d"),
			R.RecoveredCount, R.RecoveredValue);
		if (R.EnemiesDestroyed > 0)
		{
			Sum += FString::Printf(TEXT("  ·  击毁敌机 %d"), R.EnemiesDestroyed);
		}
		ResultSummaryText->SetText(FText::FromString(Sum));
	}

	if (ResultEarningsText)
	{
		if (const UStockMarketSubsystem* Market = UStockMarketSubsystem::Get(this))
		{
			const FERStockEarningsReport& Rep = Market->GetLastEarningsReport();
			if (Rep.bValid)
			{
				FString EarnStr = FString::Printf(TEXT("虹膜股价 %.2f → %.2f (%+.1f%%)"),
					Rep.PriceBefore, Rep.PriceAfter, Rep.PriceImpactPct);
				if (Rep.RealizedPnL != 0)
				{
					EarnStr += FString::Printf(TEXT("  ·  私房钱平仓 %+d"), Rep.RealizedPnL);
				}
				EarnStr += FString::Printf(TEXT("\n%s"), *Rep.Headline);
				ResultEarningsText->SetText(FText::FromString(EarnStr));
				ResultEarningsText->SetColorAndOpacity(Rep.PriceImpactPct >= 0.0 ? T->Accent : T->DangerColor);
			}
		}
	}

	if (ResultItemsBox)
	{
		ResultItemsBox->ClearChildren();
		for (const FRecycleJunkStock& Stock : R.Items)
		{
			const FString RowStr = FString::Printf(TEXT("%s ×%d    +%d"),
				*ERecycleJunkCatalog::GetInfo(Stock.Type).DisplayName, Stock.Count, Stock.TotalValue);
			UTextBlock* RowTB = ERUI::MakeText(this, FText::FromString(RowStr), EERTypeScale::Body,
				FLinearColor(0.95f, 0.95f, 0.92f, 0.95f));
			ERUI::ApplyResonantText(RowTB, 15, true, 30, FLinearColor(0.95f, 0.95f, 0.92f, 0.95f),
				FVector2D(1.5f, 2.0f), 0.85f);
			UVerticalBoxSlot* S = ResultItemsBox->AddChildToVerticalBox(RowTB);
			S->SetHorizontalAlignment(HAlign_Center);
			S->SetPadding(FMargin(0.0f, 3.0f));
		}
	}
}

