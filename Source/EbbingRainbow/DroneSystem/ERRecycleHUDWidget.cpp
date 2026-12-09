// Copyright Epic Games, Inc. All Rights Reserved.

#include "DroneSystem/ERRecycleHUDWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "DroneSystem/RecycleDepositZone.h"
#include "DroneSystem/RecycleDrone.h"
#include "DroneSystem/RecycleEnemyDrone.h"
#include "DroneSystem/RecycleGameMode.h"
#include "DroneSystem/RecycleJunkActor.h"
#include "DroneSystem/RecyclePlayerController.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Experimental/LegionBattle/FPS/LegionCommanderCharacter.h"
#include "Experimental/LegionBattle/LegionWeather.h"
#include "Stock/StockMarketSubsystem.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "UI/ERActionButton.h"
#include "UI/ERUIStatics.h"
#include "UI/ERUITheme.h"
#include "UI/Primitives/ERTechPrimitives.h"

namespace
{
	const FSlateBrush* GetHUDWhiteBrush()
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

	void DrawSolidBox(FSlateWindowElementList& OutDrawElements, int32 LayerId, const FGeometry& Geo,
		const FVector2D& Pos, const FVector2D& Size, const FLinearColor& Color)
	{
		if (Size.X <= 0.1f || Size.Y <= 0.1f || Color.A <= 0.001f) { return; }
		if (const FSlateBrush* Brush = GetHUDWhiteBrush())
		{
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
				Geo.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)),
				Brush, ESlateDrawEffect::None, Color);
		}
	}

	void DrawSeg(FSlateWindowElementList& OutDrawElements, int32 LayerId, const FGeometry& Geo,
		const FVector2D& A, const FVector2D& B, const FLinearColor& Color, float Thickness)
	{
		if (Color.A <= 0.001f) { return; }
		TArray<FVector2D> Pts = { A, B };
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, Geo.ToPaintGeometry(), Pts,
			ESlateDrawEffect::None, Color, true, Thickness);
	}

	void DrawRingPoly(FSlateWindowElementList& OutDrawElements, int32 LayerId, const FGeometry& Geo,
		const FVector2D& Center, float Radius, int32 Segments, const FLinearColor& Color, float Thickness)
	{
		if (Radius <= 1.0f || Segments < 4 || Color.A <= 0.001f) { return; }
		TArray<FVector2D> Pts;
		Pts.Reserve(Segments + 1);
		for (int32 i = 0; i <= Segments; ++i)
		{
			const float A = (2.0f * PI * i) / Segments;
			Pts.Add(Center + FVector2D(FMath::Cos(A) * Radius, FMath::Sin(A) * Radius));
		}
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, Geo.ToPaintGeometry(), Pts,
			ESlateDrawEffect::None, Color, true, Thickness);
	}

	void DrawShadowTextVec(FSlateWindowElementList& OutDrawElements, int32 LayerId, const FGeometry& Geo,
		const FString& Text, const FSlateFontInfo& Font, const FVector2D& Pos, const FLinearColor& Color,
		const FVector2D& ShadowOffset = FVector2D(1.5f, 2.0f))
	{
		if (Text.IsEmpty() || Color.A <= 0.001f || !FSlateApplication::IsInitialized()) { return; }
		const TSharedRef<FSlateFontMeasure> FM = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		const FVector2D Size = FM->Measure(Text, Font);
		const FLinearColor Shadow(0.0f, 0.0f, 0.0f, FMath::Clamp(Color.A * 0.86f, 0.0f, 1.0f));
		FSlateDrawElement::MakeText(OutDrawElements, LayerId,
			Geo.ToPaintGeometry(Size, FSlateLayoutTransform(Pos + ShadowOffset)),
			Text, Font, ESlateDrawEffect::None, Shadow);
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 1,
			Geo.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)),
			Text, Font, ESlateDrawEffect::None, Color);
	}

	FVector2D MeasureVecText(const FString& Text, const FSlateFontInfo& Font)
	{
		if (Text.IsEmpty() || !FSlateApplication::IsInitialized()) { return FVector2D::ZeroVector; }
		return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font);
	}

	void DrawDiamond(FSlateWindowElementList& OutDrawElements, int32 LayerId, const FGeometry& Geo,
		const FVector2D& Center, float Radius, const FLinearColor& Color, float Thickness)
	{
		const FVector2D Top(Center.X, Center.Y - Radius);
		const FVector2D Right(Center.X + Radius, Center.Y);
		const FVector2D Bot(Center.X, Center.Y + Radius);
		const FVector2D Left(Center.X - Radius, Center.Y);
		TArray<FVector2D> Pts = { Top, Right, Bot, Left, Top };
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, Geo.ToPaintGeometry(), Pts,
			ESlateDrawEffect::None, Color, true, Thickness);
	}

	FString ShortDroneStateLabel(ERecycleDroneState State)
	{
		switch (State)
		{
		case ERecycleDroneState::FollowPlayer:        return TEXT("待命");
		case ERecycleDroneState::MovingToJunk:        return TEXT("前去");
		case ERecycleDroneState::DescendingToJunk:    return TEXT("放钩");
		case ERecycleDroneState::LiftingCargo:        return TEXT("起吊");
		case ERecycleDroneState::EscortingCargo:      return TEXT("护航");
		case ERecycleDroneState::Delivering:          return TEXT("运送");
		case ERecycleDroneState::DescendingToDeposit: return TEXT("卸货");
		case ERecycleDroneState::ReleasingCargo:      return TEXT("收绳");
		case ERecycleDroneState::Stunned:             return TEXT("失控");
		default:                                      return TEXT("未知");
		}
	}

	float GetDroneStateProgress(ERecycleDroneState State)
	{
		switch (State)
		{
		case ERecycleDroneState::FollowPlayer:        return 0.0f;
		case ERecycleDroneState::MovingToJunk:        return 0.18f;
		case ERecycleDroneState::DescendingToJunk:    return 0.34f;
		case ERecycleDroneState::LiftingCargo:        return 0.50f;
		case ERecycleDroneState::EscortingCargo:      return 0.55f;
		case ERecycleDroneState::Delivering:          return 0.72f;
		case ERecycleDroneState::DescendingToDeposit: return 0.88f;
		case ERecycleDroneState::ReleasingCargo:      return 0.96f;
		case ERecycleDroneState::Stunned:             return 1.0f;
		default:                                      return 0.0f;
		}
	}
}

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
		const FString FlashHint = (PC && PC->IsFlashlightOn()) ? TEXT("F 手电(开)") : TEXT("F 手电(关)");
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

int32 UERRecycleHUDWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	int32 MaxLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements,
		LayerId, InWidgetStyle, bParentEnabled);

	const FVector2D LocalSize = AllottedGeometry.GetLocalSize();
	if (LocalSize.X < 64.0f || LocalSize.Y < 64.0f) { return MaxLayer; }

	UWorld* World = GetWorld();
	ARecycleGameMode* GM = World ? Cast<ARecycleGameMode>(World->GetAuthGameMode()) : nullptr;
	if (!GM || !GM->IsMissionStarted() || GM->IsMissionFinished()) { return MaxLayer; }

	const UERUITheme* T = ERUI::Theme();
	int32 DrawLayer = MaxLayer + 1;

	// 受击瞬间四边朱红警报边线
	if (HitFlashTimer > 0.0f)
	{
		const float Alpha = FMath::Clamp(HitFlashTimer / 0.35f, 0.0f, 1.0f) * 0.65f;
		const FLinearColor FlashCol = ERUI::Fade(T->DangerColor, Alpha);
		const float EdgeW = 4.0f;
		DrawSolidBox(OutDrawElements, DrawLayer, AllottedGeometry, FVector2D(0.0f, 0.0f), FVector2D(LocalSize.X, EdgeW), FlashCol);
		DrawSolidBox(OutDrawElements, DrawLayer, AllottedGeometry, FVector2D(0.0f, LocalSize.Y - EdgeW), FVector2D(LocalSize.X, EdgeW), FlashCol);
		DrawSolidBox(OutDrawElements, DrawLayer, AllottedGeometry, FVector2D(0.0f, 0.0f), FVector2D(EdgeW, LocalSize.Y), FlashCol);
		DrawSolidBox(OutDrawElements, DrawLayer, AllottedGeometry, FVector2D(LocalSize.X - EdgeW, 0.0f), FVector2D(EdgeW, LocalSize.Y), FlashCol);
		++DrawLayer;
	}

	DrawLayer = DrawWorldMarkers(AllottedGeometry, OutDrawElements, DrawLayer);
	DrawLayer = DrawCompass(AllottedGeometry, OutDrawElements, DrawLayer);
	DrawLayer = DrawReticle(AllottedGeometry, OutDrawElements, DrawLayer);
	DrawLayer = DrawDroneDock(AllottedGeometry, OutDrawElements, DrawLayer);
	return DrawLayer;
}

int32 UERRecycleHUDWidget::DrawCompass(const FGeometry& Geo, FSlateWindowElementList& OutDrawElements, int32 LayerId) const
{
	APlayerController* PC = GetOwningPlayer();
	UWorld* World = GetWorld();
	ARecycleGameMode* GM = World ? Cast<ARecycleGameMode>(World->GetAuthGameMode()) : nullptr;
	if (!PC || !GM) { return LayerId; }

	const UERUITheme* T = ERUI::Theme();
	const FVector2D Size = Geo.GetLocalSize();
	const float CX = Size.X * 0.5f;
	const float StripW = 460.0f;
	const float HalfW = StripW * 0.5f;
	const float StripY = 34.0f;
	const float HalfFovDeg = 70.0f;

	FVector ViewLoc;
	FRotator ViewRot;
	PC->GetPlayerViewPoint(ViewLoc, ViewRot);
	const float CamYaw = ViewRot.Yaw;

	DrawSeg(OutDrawElements, LayerId, Geo,
		FVector2D(CX - HalfW, StripY), FVector2D(CX + HalfW, StripY),
		FLinearColor(0.96f, 0.96f, 0.94f, 0.24f), 1.0f);
	DrawSeg(OutDrawElements, LayerId + 1, Geo,
		FVector2D(CX, StripY - 5.0f), FVector2D(CX, StripY + 5.0f),
		FLinearColor(0.99f, 0.99f, 0.98f, 0.90f), 1.6f);

	const FSlateFontInfo MicroFont = ERUI::FontBold(11, 20);
	const FSlateFontInfo DistFont = ERUI::FontBold(10, 0);

	auto DrawBearingItem = [&](float WorldYawDeg, const FString& Label, bool bMajor)
	{
		const float RelYaw = FRotator::NormalizeAxis(WorldYawDeg - CamYaw);
		if (FMath::Abs(RelYaw) > HalfFovDeg) { return; }
		const float X = CX + (RelYaw / HalfFovDeg) * HalfW;
		const float TickH = bMajor ? 8.0f : 4.0f;
		DrawSeg(OutDrawElements, LayerId, Geo,
			FVector2D(X, StripY - TickH), FVector2D(X, StripY),
			FLinearColor(0.96f, 0.96f, 0.94f, bMajor ? 0.65f : 0.28f), bMajor ? 1.4f : 1.0f);
		if (!Label.IsEmpty())
		{
			const FVector2D TS = MeasureVecText(Label, MicroFont);
			DrawShadowTextVec(OutDrawElements, LayerId + 1, Geo, Label, MicroFont,
				FVector2D(X - TS.X * 0.5f, StripY - 24.0f),
				FLinearColor(0.96f, 0.96f, 0.94f, 0.82f));
		}
	};

	for (int32 Deg = 0; Deg < 360; Deg += 15)
	{
		FString Label;
		bool bMajor = false;
		if (Deg == 0)        { Label = TEXT("东"); bMajor = true; }
		else if (Deg == 90)  { Label = TEXT("南"); bMajor = true; }
		else if (Deg == 180) { Label = TEXT("西"); bMajor = true; }
		else if (Deg == 270) { Label = TEXT("北"); bMajor = true; }
		DrawBearingItem((float)Deg, Label, bMajor);
	}

	// 扫描激活期间在罗盘上标注高价值物方位小点
	if (GM->IsScanActive())
	{
		for (const TWeakObjectPtr<ARecycleJunkActor>& WeakJunk : GM->GetScannedJunkItems())
		{
			const ARecycleJunkActor* Junk = WeakJunk.Get();
			if (!Junk || !Junk->IsAvailableForPickup() || Junk->GetTypeInfo().BaseValue < 80) { continue; }
			const float RelYaw = FRotator::NormalizeAxis((Junk->GetActorLocation() - ViewLoc).Rotation().Yaw - CamYaw);
			if (FMath::Abs(RelYaw) > HalfFovDeg) { continue; }
			const float JX = CX + (RelYaw / HalfFovDeg) * HalfW;
			DrawDiamond(OutDrawElements, LayerId + 2, Geo, FVector2D(JX, StripY - 6.0f), 3.5f, T->Accent, 1.4f);
		}
	}

	// 折跃传送门方位菱形 + 距离（未发现时隐藏精确位置，仅在按 Q 测向时短暂显影）
	if (ARecycleDepositZone* Zone = GM->GetDepositZone())
	{
		if (GM->IsPortalDiscovered() || GM->IsPortalTempPinged())
		{
			const FVector ToZone = Zone->GetActorLocation() - ViewLoc;
			const float DistMeters = ToZone.Size2D() / 100.0f;
			const float RelYaw = FRotator::NormalizeAxis(ToZone.Rotation().Yaw - CamYaw);
			const float MarkerX = CX + (FMath::Clamp(RelYaw, -HalfFovDeg, HalfFovDeg) / HalfFovDeg) * HalfW;

			const float Pulse = GM->IsPortalDiscovered() ? 0.95f : (0.50f + 0.45f * FMath::Sin(AnimTime * 8.0f));
			const FLinearColor PortalCol = GM->IsPlayerInDepositZone()
				? T->AllyMark
				: ERUI::Fade(FLinearColor(0.52f, 0.84f, 0.98f, 1.0f), Pulse);
			DrawDiamond(OutDrawElements, LayerId + 2, Geo, FVector2D(MarkerX, StripY + 8.0f), 6.0f, PortalCol, 1.8f);

			const FString DistStr = GM->IsPlayerInDepositZone()
				? TEXT("折跃区")
				: FString::Printf(TEXT("%s %dm"), GM->IsPortalDiscovered() ? TEXT("折跃门") : TEXT("裂隙信号"), FMath::RoundToInt(DistMeters));
			const FVector2D TS = MeasureVecText(DistStr, DistFont);
			DrawShadowTextVec(OutDrawElements, LayerId + 2, Geo, DistStr, DistFont,
				FVector2D(MarkerX - TS.X * 0.5f, StripY + 17.0f), PortalCol);
		}
		else
		{
			const FString HuntHint = TEXT("搜寻折跃传送门 · 聆听共鸣或按 Q 测向");
			const FVector2D HS = MeasureVecText(HuntHint, DistFont);
			DrawShadowTextVec(OutDrawElements, LayerId + 1, Geo, HuntHint, DistFont,
				FVector2D(CX - HS.X * 0.5f, StripY + 16.0f), FLinearColor(0.76f, 0.84f, 0.92f, 0.55f));
		}
	}

	// 敌机威胁角标与玩家被锁定警告
	const APawn* PlayerPawn = PC->GetPawn();
	bool bPlayerBeingLocked = false;
	for (ARecycleEnemyDrone* Enemy : GM->GetEnemyDrones())
	{
		if (!IsValid(Enemy)) { continue; }
		if (Enemy->IsLockingTarget() && Enemy->GetCurrentTarget() == PlayerPawn)
		{
			bPlayerBeingLocked = true;
		}
		const FVector ToEnemy = Enemy->GetActorLocation() - ViewLoc;
		if (ToEnemy.Size2D() > 12000.0f) { continue; }
		const float RelYaw = FRotator::NormalizeAxis(ToEnemy.Rotation().Yaw - CamYaw);
		const float EX = CX + (FMath::Clamp(RelYaw, -HalfFovDeg, HalfFovDeg) / HalfFovDeg) * HalfW;
		DrawSeg(OutDrawElements, LayerId + 2, Geo, FVector2D(EX - 4.0f, StripY + 11.0f), FVector2D(EX, StripY + 5.0f), T->DangerColor, 1.8f);
		DrawSeg(OutDrawElements, LayerId + 2, Geo, FVector2D(EX, StripY + 5.0f), FVector2D(EX + 4.0f, StripY + 11.0f), T->DangerColor, 1.8f);
	}

	float BannerY = StripY + 38.0f;

	// 撤离防守倒计时进度条
	if (GM->GetMissionPhase() == ERecycleMissionPhase::ExtractionHold)
	{
		const float HoldRem = GM->GetExtractionHoldRemaining();
		const float HoldDur = FMath::Max(1.0f, GM->GetExtractionHoldDuration());
		const float Ratio = FMath::Clamp(1.0f - HoldRem / HoldDur, 0.0f, 1.0f);
		const bool bInside = GM->IsPlayerInDepositZone();
		const FLinearColor BarCol = bInside ? T->Accent : T->DangerColor;

		const float BarW = 280.0f;
		DrawSolidBox(OutDrawElements, LayerId + 2, Geo, FVector2D(CX - BarW * 0.5f, BannerY), FVector2D(BarW, 4.0f),
			FLinearColor(0.0f, 0.0f, 0.0f, 0.65f));
		DrawSolidBox(OutDrawElements, LayerId + 3, Geo, FVector2D(CX - BarW * 0.5f, BannerY), FVector2D(BarW * Ratio, 4.0f), BarCol);

		const FString HoldStr = bInside
			? FString::Printf(TEXT("折跃稳定中 · 坚守传送门 %.0fs"), FMath::CeilToFloat(HoldRem))
			: FString::Printf(TEXT("已脱离折跃区 · 请立即返回传送门（%.0fs）"), FMath::CeilToFloat(HoldRem));
		const FSlateFontInfo HoldFont = ERUI::FontBold(13, 30);
		const FVector2D HS = MeasureVecText(HoldStr, HoldFont);
		DrawShadowTextVec(OutDrawElements, LayerId + 3, Geo, HoldStr, HoldFont,
			FVector2D(CX - HS.X * 0.5f, BannerY + 8.0f), BarCol);
		BannerY += 32.0f;
	}

	// 敌机锁定警告
	if (bPlayerBeingLocked)
	{
		const float Blink = 0.55f + 0.45f * FMath::Sin(AnimTime * 16.0f);
		const FString WarnStr = TEXT("警报 · 已被敌方掠夺机锁定");
		const FSlateFontInfo WarnFont = ERUI::FontBold(14, 40);
		const FVector2D WS = MeasureVecText(WarnStr, WarnFont);
		DrawShadowTextVec(OutDrawElements, LayerId + 3, Geo, WarnStr, WarnFont,
			FVector2D(CX - WS.X * 0.5f, BannerY), ERUI::Fade(T->DangerColor, Blink));
	}

	return LayerId + 5;
}

int32 UERRecycleHUDWidget::DrawReticle(const FGeometry& Geo, FSlateWindowElementList& OutDrawElements, int32 LayerId) const
{
	ARecyclePlayerController* PC = Cast<ARecyclePlayerController>(GetOwningPlayer());
	UWorld* World = GetWorld();
	ARecycleGameMode* GM = World ? Cast<ARecycleGameMode>(World->GetAuthGameMode()) : nullptr;
	if (!PC || !GM) { return LayerId; }

	const UERUITheme* T = ERUI::Theme();
	const FVector2D Size = Geo.GetLocalSize();
	const float CX = Size.X * 0.5f;
	const float CY = Size.Y * 0.5f;

	// 声波扫描扩散波纹
	const float ScanElapsed = GM->GetScanPulseElapsed();
	if (ScanElapsed >= 0.0f && ScanElapsed < 0.72f)
	{
		const float U = ScanElapsed / 0.72f;
		const float Eased = ERMotion::ExpoOut(U);
		const float RingR = FMath::Lerp(32.0f, 460.0f, Eased);
		const float RingAlpha = (1.0f - U) * 0.65f;
		DrawRingPoly(OutDrawElements, LayerId, Geo, FVector2D(CX, CY), RingR, 40, ERUI::Fade(T->AllyMark, RingAlpha), 1.6f);
	}

	ARecycleJunkActor* Junk = PC->GetFocusedJunk();
	ARecycleEnemyDrone* Enemy = PC->GetFocusedEnemy();
	const float FocusAlpha = FMath::Clamp(ReticleFocusSpring.Value, 0.0f, 1.2f);
	const float PulseAlpha = FMath::Clamp(ConfirmPulseSpring.Value, 0.0f, 1.2f);

	FLinearColor ReticleCol(0.98f, 0.98f, 0.96f, 0.86f);
	if (Enemy && !Junk)
	{
		ReticleCol = T->DangerColor;
	}
	else if (Junk)
	{
		if (Junk->IsShattered())                     { ReticleCol = T->DangerColor; }
		else if (Junk->GetTypeInfo().BaseValue >= 80){ ReticleCol = T->Accent; }
		else if (Junk->GetTypeInfo().BaseValue >= 24){ ReticleCol = T->AllyMark; }
	}
	if (PulseAlpha > 0.05f)
	{
		const FLinearColor PulseCol = GM->WasLastCommandAccepted() ? T->Accent : T->DangerColor;
		ReticleCol = FMath::Lerp(ReticleCol, PulseCol, FMath::Clamp(PulseAlpha, 0.0f, 1.0f));
	}

	DrawSolidBox(OutDrawElements, LayerId, Geo, FVector2D(CX - 1.0f, CY - 1.0f), FVector2D(2.0f, 2.0f), ReticleCol);

	const float Gap = 5.0f + PulseAlpha * 6.0f;
	const float Arm = 6.0f;
	DrawSeg(OutDrawElements, LayerId, Geo, FVector2D(CX - Gap - Arm, CY), FVector2D(CX - Gap, CY), ReticleCol, 1.4f);
	DrawSeg(OutDrawElements, LayerId, Geo, FVector2D(CX + Gap, CY), FVector2D(CX + Gap + Arm, CY), ReticleCol, 1.4f);
	DrawSeg(OutDrawElements, LayerId, Geo, FVector2D(CX, CY - Gap - Arm), FVector2D(CX, CY - Gap), ReticleCol, 1.4f);
	DrawSeg(OutDrawElements, LayerId, Geo, FVector2D(CX, CY + Gap), FVector2D(CX, CY + Gap + Arm), ReticleCol, 1.4f);

	// 射击命中/击杀对角线 X 确认标记
	const float HitElapsed = World->GetTimeSeconds() - GM->GetLastHitConfirmTime();
	if (HitElapsed >= 0.0f && HitElapsed < 0.22f)
	{
		const float HU = HitElapsed / 0.22f;
		const float HAlpha = 1.0f - HU;
		const bool bKill = GM->WasLastHitKill();
		const FLinearColor HCol = ERUI::Fade(bKill ? T->DangerColor : FLinearColor(0.99f, 0.99f, 0.98f, 1.0f), HAlpha);
		const float HG = FMath::Lerp(6.0f, bKill ? 14.0f : 11.0f, ERMotion::ExpoOut(HU));
		const float HL = bKill ? 9.0f : 6.5f;
		const float HTh = bKill ? 2.2f : 1.6f;
		DrawSeg(OutDrawElements, LayerId + 2, Geo, FVector2D(CX - HG, CY - HG), FVector2D(CX - HG - HL, CY - HG - HL), HCol, HTh);
		DrawSeg(OutDrawElements, LayerId + 2, Geo, FVector2D(CX + HG, CY - HG), FVector2D(CX + HG + HL, CY - HG - HL), HCol, HTh);
		DrawSeg(OutDrawElements, LayerId + 2, Geo, FVector2D(CX - HG, CY + HG), FVector2D(CX - HG - HL, CY + HG + HL), HCol, HTh);
		DrawSeg(OutDrawElements, LayerId + 2, Geo, FVector2D(CX + HG, CY + HG), FVector2D(CX + HG + HL, CY + HG + HL), HCol, HTh);
	}

	if (FocusAlpha > 0.02f)
	{
		const float BoxR = FMath::Lerp(28.0f, 17.0f, FocusAlpha) + PulseAlpha * 4.0f;
		const float BArm = 7.0f;
		const FLinearColor CalCol = ERUI::Fade(ReticleCol, FMath::Clamp(FocusAlpha, 0.0f, 1.0f));
		DrawSeg(OutDrawElements, LayerId + 1, Geo, FVector2D(CX - BoxR, CY - BoxR), FVector2D(CX - BoxR + BArm, CY - BoxR), CalCol, 1.6f);
		DrawSeg(OutDrawElements, LayerId + 1, Geo, FVector2D(CX - BoxR, CY - BoxR), FVector2D(CX - BoxR, CY - BoxR + BArm), CalCol, 1.6f);
		DrawSeg(OutDrawElements, LayerId + 1, Geo, FVector2D(CX + BoxR, CY - BoxR), FVector2D(CX + BoxR - BArm, CY - BoxR), CalCol, 1.6f);
		DrawSeg(OutDrawElements, LayerId + 1, Geo, FVector2D(CX + BoxR, CY - BoxR), FVector2D(CX + BoxR, CY - BoxR + BArm), CalCol, 1.6f);
		DrawSeg(OutDrawElements, LayerId + 1, Geo, FVector2D(CX + BoxR, CY + BoxR), FVector2D(CX + BoxR - BArm, CY + BoxR), CalCol, 1.6f);
		DrawSeg(OutDrawElements, LayerId + 1, Geo, FVector2D(CX + BoxR, CY + BoxR), FVector2D(CX + BoxR, CY + BoxR - BArm), CalCol, 1.6f);
		DrawSeg(OutDrawElements, LayerId + 1, Geo, FVector2D(CX - BoxR, CY + BoxR), FVector2D(CX - BoxR + BArm, CY + BoxR), CalCol, 1.6f);
		DrawSeg(OutDrawElements, LayerId + 1, Geo, FVector2D(CX - BoxR, CY + BoxR), FVector2D(CX - BoxR, CY + BoxR - BArm), CalCol, 1.6f);
	}

	if (Junk)
	{
		const FSlateFontInfo NameFont = ERUI::FontBold(15, 20);
		const FSlateFontInfo SubFont = ERUI::FontBold(11, 10);
		const float InfoX = CX + 32.0f;
		const float InfoY = CY - 24.0f;

		const FString Title = FString::Printf(TEXT("%s  %d"), *Junk->GetDisplayName(), Junk->GetEstimatedValue());
		DrawShadowTextVec(OutDrawElements, LayerId + 2, Geo, Title, NameFont, FVector2D(InfoX, InfoY), ReticleCol);

		const float MassKg = Junk->GetMassKg();
		const int32 WeightPips = (MassKg > 12.0f) ? 3 : (MassKg > 4.0f ? 2 : 1);
		const float PipY = InfoY + 23.0f;
		for (int32 p = 0; p < 3; ++p)
		{
			const FLinearColor PipCol = (p < WeightPips)
				? FLinearColor(0.96f, 0.96f, 0.94f, 0.90f)
				: FLinearColor(0.96f, 0.96f, 0.94f, 0.22f);
			DrawSolidBox(OutDrawElements, LayerId + 2, Geo, FVector2D(InfoX + p * 8.0f, PipY + 3.0f), FVector2D(6.0f, 7.0f), PipCol);
		}

		FString SpecStr = FString::Printf(TEXT("%.1fkg"), MassKg);
		if (Junk->IsShattered())
		{
			SpecStr += TEXT(" · 已损毁");
		}
		else if (Junk->GetIntegrity() < 0.99f)
		{
			SpecStr += FString::Printf(TEXT(" · 完整度 %d%%"), FMath::RoundToInt(Junk->GetIntegrity() * 100.0f));
		}
		else if (Junk->IsFragile())
		{
			SpecStr += TEXT(" · 易碎");
		}
		DrawShadowTextVec(OutDrawElements, LayerId + 2, Geo, SpecStr, SubFont,
			FVector2D(InfoX + 28.0f, PipY), FLinearColor(0.92f, 0.92f, 0.90f, 0.88f));

		FString ActionStr;
		FLinearColor ActionCol = T->Accent;
		if (Junk->IsSecured())
		{
			ActionStr = TEXT("已入库");
			ActionCol = T->AllyMark;
		}
		else if (Junk->IsCarried())
		{
			ActionStr = TEXT("运输中");
			ActionCol = T->Accent;
		}
		else if (GM->IsJunkAssigned(Junk))
		{
			ActionStr = TEXT("无人机前往中");
			ActionCol = T->AllyMark;
		}
		else
		{
			bool bHasIdle = false;
			for (const ARecycleDrone* D : GM->GetDrones())
			{
				if (D && D->IsAvailableForPickupCommand()) { bHasIdle = true; break; }
			}
			ActionStr = bHasIdle ? TEXT("[右键] 指派回收") : TEXT("无人机全部忙碌");
			ActionCol = bHasIdle ? FLinearColor(0.99f, 0.99f, 0.98f, 0.95f) : T->Accent;
		}
		DrawShadowTextVec(OutDrawElements, LayerId + 2, Geo, ActionStr, SubFont,
			FVector2D(InfoX, PipY + 18.0f), ActionCol);
	}
	else if (Enemy)
	{
		const float HPRatio = FMath::Clamp(Enemy->GetCurrentHP() / FMath::Max(1.0f, Enemy->GetMaxHP()), 0.0f, 1.0f);
		const float BarW = 54.0f;
		DrawSolidBox(OutDrawElements, LayerId + 1, Geo, FVector2D(CX - BarW * 0.5f, CY + 24.0f), FVector2D(BarW, 4.0f),
			FLinearColor(0.0f, 0.0f, 0.0f, 0.65f));
		DrawSolidBox(OutDrawElements, LayerId + 2, Geo, FVector2D(CX - BarW * 0.5f, CY + 24.0f), FVector2D(BarW * HPRatio, 4.0f),
			T->DangerColor);
		const FSlateFontInfo EnemyFont = ERUI::FontBold(11, 20);
		const FString EnemyTag = (Enemy->GetRole() == ERecycleEnemyRole::Interceptor)
			? TEXT("拦截机 · 左键击落")
			: TEXT("侦察机 · 左键击落");
		const FVector2D TS = MeasureVecText(EnemyTag, EnemyFont);
		DrawShadowTextVec(OutDrawElements, LayerId + 2, Geo, EnemyTag, EnemyFont,
			FVector2D(CX - TS.X * 0.5f, CY + 31.0f), T->DangerColor);
	}

	return LayerId + 4;
}

int32 UERRecycleHUDWidget::DrawDroneDock(const FGeometry& Geo, FSlateWindowElementList& OutDrawElements, int32 LayerId) const
{
	UWorld* World = GetWorld();
	ARecycleGameMode* GM = World ? Cast<ARecycleGameMode>(World->GetAuthGameMode()) : nullptr;
	if (!GM) { return LayerId; }

	const UERUITheme* T = ERUI::Theme();
	const FVector2D Size = Geo.GetLocalSize();
	const float StartX = T->ScreenMargin;
	const float SlotW = 76.0f;
	const float SlotH = 54.0f;
	const float Gap = 8.0f;
	const float BaseY = Size.Y - 36.0f - SlotH;

	// 无人机坞上方：极简玩家生命条 (无框纯线 + 危险阈值变红)
	if (const ALegionCommanderCharacter* Commander = Cast<ALegionCommanderCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)))
	{
		const float MaxHP = FMath::Max(1.0f, Commander->GetMaxHP());
		const float CurHP = FMath::Clamp(Commander->GetCurrentHP(), 0.0f, MaxHP);
		const float Ratio = CurHP / MaxHP;
		const float TotalW = SlotW * 4.0f + Gap * 3.0f;
		const float HPY = BaseY - 12.0f;
		const FLinearColor HPCol = (Ratio < 0.35f) ? T->DangerColor : FLinearColor(0.95f, 0.95f, 0.93f, 0.92f);

		DrawSolidBox(OutDrawElements, LayerId, Geo, FVector2D(StartX, HPY), FVector2D(TotalW, 4.0f),
			FLinearColor(0.0f, 0.0f, 0.0f, 0.55f));
		DrawSolidBox(OutDrawElements, LayerId + 1, Geo, FVector2D(StartX, HPY), FVector2D(TotalW * Ratio, 4.0f), HPCol);

		const FSlateFontInfo HPFont = ERUI::FontBold(11, 20);
		const FString HPStr = FString::Printf(TEXT("护甲  %d"), FMath::CeilToInt(CurHP));
		DrawShadowTextVec(OutDrawElements, LayerId + 1, Geo, HPStr, HPFont, FVector2D(StartX, HPY - 17.0f), HPCol);

		FString StealthLabel = TEXT("隐匿");
		FLinearColor StealthCol(0.76f, 0.84f, 0.90f, 0.85f);
		switch (GM->GetPlayerStealthState())
		{
		case ERecycleStealthState::FlashlightExposed:
			StealthLabel = TEXT("手电暴露");
			StealthCol = FLinearColor(0.88f, 0.82f, 0.54f, 0.92f);
			break;
		case ERecycleStealthState::SearchlightExposed:
			StealthLabel = TEXT("探照灯照射");
			StealthCol = ERUI::Fade(T->DangerColor, 0.65f + 0.35f * FMath::Sin(AnimTime * 12.0f));
			break;
		case ERecycleStealthState::Locked:
			StealthLabel = TEXT("已被锁定");
			StealthCol = ERUI::Fade(T->DangerColor, 0.55f + 0.45f * FMath::Sin(AnimTime * 16.0f));
			break;
		default:
			if (const ARecyclePlayerController* RPC = Cast<ARecyclePlayerController>(GetOwningPlayer()))
			{
				if (RPC->IsStealthCrouched()) { StealthLabel = TEXT("蹲伏隐匿"); }
			}
			break;
		}
		const FVector2D SS = MeasureVecText(StealthLabel, HPFont);
		DrawShadowTextVec(OutDrawElements, LayerId + 1, Geo, StealthLabel, HPFont,
			FVector2D(StartX + TotalW - SS.X, HPY - 17.0f), StealthCol);
	}

	const FSlateFontInfo IdxFont = ERUI::FontBold(10, 40);
	const FSlateFontInfo StateFont = ERUI::FontBold(13, 10);

	int32 Index = 0;
	for (ARecycleDrone* Drone : GM->GetDrones())
	{
		if (!Drone) { continue; }
		const float X = StartX + Index * (SlotW + Gap);
		const ERecycleDroneState DState = Drone->GetState();
		const bool bStunned = (DState == ERecycleDroneState::Stunned);
		const bool bTrans = Drone->IsTransporting();
		const bool bCarrying = Drone->IsCarryingCargo();
		const float Integrity = Drone->GetCargoIntegrity();
		const bool bDanger = bStunned || (bCarrying && (Integrity < 0.6f || Drone->GetCableTension() > 1.15f));

		const FLinearColor Accent = bDanger ? T->DangerColor : (bTrans ? T->Accent : T->AllyMark);

		DrawSolidBox(OutDrawElements, LayerId, Geo, FVector2D(X, BaseY), FVector2D(SlotW, SlotH),
			FLinearColor(0.008f, 0.009f, 0.012f, 0.62f));
		DrawSolidBox(OutDrawElements, LayerId + 1, Geo, FVector2D(X, BaseY), FVector2D(3.0f, SlotH), Accent);

		const FLinearColor BorderCol(0.92f, 0.92f, 0.90f, 0.16f);
		DrawSeg(OutDrawElements, LayerId + 1, Geo, FVector2D(X, BaseY), FVector2D(X + SlotW, BaseY), BorderCol, 1.0f);
		DrawSeg(OutDrawElements, LayerId + 1, Geo, FVector2D(X + SlotW, BaseY), FVector2D(X + SlotW, BaseY + SlotH), BorderCol, 1.0f);
		DrawSeg(OutDrawElements, LayerId + 1, Geo, FVector2D(X, BaseY + SlotH), FVector2D(X + SlotW, BaseY + SlotH), BorderCol, 1.0f);

		const FString IdxStr = FString::Printf(TEXT("0%d"), Drone->GetFollowSlot() + 1);
		DrawShadowTextVec(OutDrawElements, LayerId + 2, Geo, IdxStr, IdxFont,
			FVector2D(X + 9.0f, BaseY + 6.0f), FLinearColor(0.92f, 0.92f, 0.90f, 0.56f));

		const FString StateStr = ShortDroneStateLabel(DState);
		DrawShadowTextVec(OutDrawElements, LayerId + 2, Geo, StateStr, StateFont,
			FVector2D(X + 9.0f, BaseY + 21.0f), Accent);

		const float Prog = GetDroneStateProgress(DState);
		const float BarX = X + 8.0f;
		const float BarW = SlotW - 14.0f;
		DrawSolidBox(OutDrawElements, LayerId + 1, Geo, FVector2D(BarX, BaseY + SlotH - 7.0f), FVector2D(BarW, 3.0f),
			FLinearColor(0.92f, 0.92f, 0.90f, 0.14f));
		if (Prog > 0.01f)
		{
			DrawSolidBox(OutDrawElements, LayerId + 2, Geo, FVector2D(BarX, BaseY + SlotH - 7.0f),
				FVector2D(BarW * Prog, 3.0f), Accent);
		}

		if (bCarrying)
		{
			const FLinearColor IntCol = (Integrity < 0.6f) ? T->DangerColor : T->AllyMark;
			DrawSolidBox(OutDrawElements, LayerId + 2, Geo, FVector2D(BarX, BaseY + SlotH - 12.0f),
				FVector2D(BarW * FMath::Clamp(Integrity, 0.0f, 1.0f), 2.0f), IntCol);
		}

		++Index;
	}

	return LayerId + 4;
}

int32 UERRecycleHUDWidget::DrawWorldMarkers(const FGeometry& Geo, FSlateWindowElementList& OutDrawElements, int32 LayerId) const
{
	APlayerController* PC = GetOwningPlayer();
	UWorld* World = GetWorld();
	ARecycleGameMode* GM = World ? Cast<ARecycleGameMode>(World->GetAuthGameMode()) : nullptr;
	if (!PC || !GM) { return LayerId; }

	int32 VPX = 0, VPY = 0;
	PC->GetViewportSize(VPX, VPY);
	if (VPX <= 0 || VPY <= 0) { return LayerId; }

	const FVector2D LocalSize = Geo.GetLocalSize();
	const FVector2D Scale(LocalSize.X / (float)VPX, LocalSize.Y / (float)VPY);
	const UERUITheme* T = ERUI::Theme();
	const FSlateFontInfo TagFont = ERUI::FontBold(10, 10);

	auto ProjectToLocal = [&](const FVector& WorldPos, FVector2D& OutLocal) -> bool
	{
		FVector2D ScreenPx;
		if (!PC->ProjectWorldLocationToScreen(WorldPos, ScreenPx, true)) { return false; }
		OutLocal = FVector2D(ScreenPx.X * Scale.X, ScreenPx.Y * Scale.Y);
		return OutLocal.X >= -40.0f && OutLocal.X <= LocalSize.X + 40.0f
			&& OutLocal.Y >= -40.0f && OutLocal.Y <= LocalSize.Y + 40.0f;
	};

	// 1) 折跃传送门世界标牌（仅在发现后或 Q 测向脉冲期间可见）
	if (ARecycleDepositZone* Zone = GM->GetDepositZone())
	{
		if ((GM->IsPortalDiscovered() || GM->IsPortalTempPinged()) && !GM->IsPlayerInDepositZone())
		{
			FVector2D Pt;
			if (ProjectToLocal(Zone->GetActorLocation() + FVector(0.0f, 0.0f, 880.0f), Pt))
			{
				const bool bUrgent = (GM->GetMissionPhase() == ERecycleMissionPhase::ExtractionHold) || (GM->GetTimeRemaining() < 25.0f);
				const float Pulse = (bUrgent || !GM->IsPortalDiscovered())
					? (0.60f + 0.40f * ERMotion::SolemnPulse(AnimTime, 2.5f))
					: 0.90f;
				const FLinearColor IceCyan(0.52f, 0.84f, 0.98f, 1.0f);
				const FLinearColor Col = ERUI::Fade(bUrgent ? T->DangerColor : IceCyan, Pulse);
				DrawDiamond(OutDrawElements, LayerId, Geo, Pt, 8.0f, Col, 1.8f);

				FVector ViewLoc;
				FRotator ViewRot;
				PC->GetPlayerViewPoint(ViewLoc, ViewRot);
				const int32 DistM = FMath::RoundToInt(FVector::Dist2D(Zone->GetActorLocation(), ViewLoc) / 100.0f);
				const FString Tag = FString::Printf(TEXT("%s %dm"),
					GM->IsPortalDiscovered() ? TEXT("折跃传送门") : TEXT("裂隙信号"), DistM);
				const FVector2D TS = MeasureVecText(Tag, TagFont);
				DrawShadowTextVec(OutDrawElements, LayerId + 1, Geo, Tag, TagFont,
					FVector2D(Pt.X - TS.X * 0.5f, Pt.Y + 11.0f), Col);
			}
		}
	}

	// 2) 声波扫描透视信号（高价暖金名牌 / 中价冷青菱形 / 基础骨白小点）
	if (GM->IsScanActive())
	{
		for (const TWeakObjectPtr<ARecycleJunkActor>& WeakJunk : GM->GetScannedJunkItems())
		{
			const ARecycleJunkActor* Junk = WeakJunk.Get();
			if (!Junk || !Junk->IsAvailableForPickup()) { continue; }
			FVector2D Pt;
			if (!ProjectToLocal(Junk->GetActorLocation() + FVector(0.0f, 0.0f, 45.0f), Pt)) { continue; }

			const int32 Val = Junk->GetTypeInfo().BaseValue;
			if (Val >= 80)
			{
				DrawDiamond(OutDrawElements, LayerId, Geo, Pt, 7.0f, T->Accent, 1.6f);
				const FString Tag = FString::Printf(TEXT("%s %d"), *Junk->GetDisplayName(), Junk->GetEstimatedValue());
				const FVector2D TS = MeasureVecText(Tag, TagFont);
				DrawShadowTextVec(OutDrawElements, LayerId + 1, Geo, Tag, TagFont,
					FVector2D(Pt.X - TS.X * 0.5f, Pt.Y + 10.0f), T->Accent);
			}
			else if (Val >= 24)
			{
				DrawDiamond(OutDrawElements, LayerId, Geo, Pt, 5.0f, T->AllyMark, 1.4f);
			}
			else
			{
				DrawSolidBox(OutDrawElements, LayerId, Geo, Pt - FVector2D(2.0f, 2.0f), FVector2D(4.0f, 4.0f),
					FLinearColor(0.94f, 0.94f, 0.92f, 0.65f));
			}
		}
	}

	// 3) 运货中/失控无人机菱形 + 货物完整度细条
	for (ARecycleDrone* Drone : GM->GetDrones())
	{
		if (!Drone) { continue; }
		const bool bStunned = (Drone->GetState() == ERecycleDroneState::Stunned);
		const bool bTrans = Drone->IsTransporting();
		if (!bStunned && !bTrans) { continue; }

		FVector2D Pt;
		if (!ProjectToLocal(Drone->GetActorLocation() + FVector(0.0f, 0.0f, 65.0f), Pt)) { continue; }

		const float Integrity = Drone->GetCargoIntegrity();
		const bool bWarn = bStunned || (Drone->IsCarryingCargo() && Integrity < 0.6f);
		const FLinearColor MarkCol = bWarn ? T->DangerColor : T->AllyMark;
		DrawDiamond(OutDrawElements, LayerId, Geo, Pt, 5.5f, MarkCol, 1.5f);

		if (Drone->IsCarryingCargo())
		{
			const float BW = 28.0f;
			DrawSolidBox(OutDrawElements, LayerId, Geo, FVector2D(Pt.X - BW * 0.5f, Pt.Y + 9.0f),
				FVector2D(BW, 3.0f), FLinearColor(0.0f, 0.0f, 0.0f, 0.60f));
			DrawSolidBox(OutDrawElements, LayerId + 1, Geo, FVector2D(Pt.X - BW * 0.5f, Pt.Y + 9.0f),
				FVector2D(BW * FMath::Clamp(Integrity, 0.0f, 1.0f), 3.0f), MarkCol);
		}
	}

	// 4) 处于锁定/攻击状态的敌方掠夺机警告菱形
	for (ARecycleEnemyDrone* Enemy : GM->GetEnemyDrones())
	{
		if (!IsValid(Enemy)) { continue; }
		if (Enemy->GetEnemyState() != ERecycleEnemyState::Locking && Enemy->GetEnemyState() != ERecycleEnemyState::Attacking)
		{
			continue;
		}
		FVector2D Pt;
		if (!ProjectToLocal(Enemy->GetActorLocation() + FVector(0.0f, 0.0f, 80.0f), Pt)) { continue; }

		DrawDiamond(OutDrawElements, LayerId + 1, Geo, Pt, 8.0f, T->DangerColor, 1.8f);
		const float BW = 30.0f;
		DrawSolidBox(OutDrawElements, LayerId + 1, Geo, FVector2D(Pt.X - BW * 0.5f, Pt.Y + 11.0f),
			FVector2D(BW, 3.0f), FLinearColor(0.0f, 0.0f, 0.0f, 0.65f));
		DrawSolidBox(OutDrawElements, LayerId + 2, Geo, FVector2D(Pt.X - BW * 0.5f, Pt.Y + 11.0f),
			FVector2D(BW * Enemy->GetLockProgress(), 3.0f), T->DangerColor);
	}

	return LayerId + 3;
}
