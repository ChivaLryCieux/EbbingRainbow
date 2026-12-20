// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/Hall/SanctumDispatchPanel.h"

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
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Legacy/Hall/SanctumDispatchActor.h"
#include "Styling/CoreStyle.h"
#include "UI/Common/ERUIStatics.h"
#include "UI/Common/ERUITheme.h"
#include "Widgets/SLeafWidget.h"

namespace
{
	const TCHAR* FallbackDispatchPortraitPath = TEXT("/Game/UI/Textures/T_UI_SanctumDispatchPortrait.T_UI_SanctumDispatchPortrait");

	FSlateResourceHandle GetWaveWhiteResourceHandle()
	{
		if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
		{
			return FSlateResourceHandle();
		}
		FSlateRenderer* Renderer = FSlateApplication::Get().GetRenderer();

		if (UTexture2D* WhiteTex = ERUI::GetWhiteTexture())
		{
			static FSlateBrush WhiteBrush;
			if (WhiteBrush.GetResourceObject() != WhiteTex)
			{
				WhiteBrush.SetResourceObject(WhiteTex);
				WhiteBrush.DrawAs = ESlateBrushDrawType::Image;
				WhiteBrush.ImageSize = FVector2D(4.0f, 4.0f);
				WhiteBrush.TintColor = FSlateColor(FLinearColor::White);
			}
			const FSlateResourceHandle Handle = Renderer->GetResourceHandle(WhiteBrush);
			if (Handle.IsValid())
			{
				return Handle;
			}
		}

		if (const FSlateBrush* GenericWhite = FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox")))
		{
			const FSlateResourceHandle Handle = Renderer->GetResourceHandle(*GenericWhite);
			if (Handle.IsValid())
			{
				return Handle;
			}
		}
		return FSlateResourceHandle();
	}

	float ComputeSpeechEnvelope(float U, float Time)
	{
		const float EdgeWindow = FMath::Square(FMath::Sin(PI * FMath::Clamp(U, 0.0f, 1.0f)));
		const float Syllables = FMath::Pow(0.5f + 0.5f * FMath::Sin(Time * 6.8f + U * 3.8f), 1.55f);
		const float PhraseMod = 0.62f + 0.38f * FMath::Sin(Time * 2.3f + U * 5.2f);
		const float PauseGate = FMath::SmoothStep(-0.32f, 0.28f, FMath::Sin(Time * 1.35f - U * 1.45f));
		const float BreathingFloor = 0.14f;
		return EdgeWindow * (BreathingFloor + (1.0f - BreathingFloor) * PauseGate * (0.34f + 0.66f * Syllables) * PhraseMod);
	}

	float ComputeSpeechSample(float U, float Time)
	{
		const float H1 = 0.52f * FMath::Sin(U * 18.0f - Time * 7.2f);
		const float H2 = 0.28f * FMath::Sin(U * 34.0f + Time * 10.4f + 1.1f);
		const float H3 = 0.14f * FMath::Sin(U * 58.0f - Time * 15.6f + 2.3f);
		const float H4 = 0.08f * FMath::Sin(U * 86.0f + Time * 21.0f + 0.7f);
		return H1 + H2 + H3 + H4;
	}
}

class SSanctumVoiceWaveLeaf : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSanctumVoiceWaveLeaf)
		: _WaveTime(0.0f)
		, _RevealAlpha(1.0f)
		, _DesiredSize(FVector2D(540.0f, 86.0f))
		, _WaveColor(FLinearColor(0.97f, 0.97f, 0.95f, 0.94f))
		, _EchoColor(FLinearColor(0.96f, 0.68f, 0.24f, 0.45f))
		, _RibbonColor(FLinearColor(0.95f, 0.95f, 0.92f, 0.16f))
	{}
		SLATE_ARGUMENT(float, WaveTime)
		SLATE_ARGUMENT(float, RevealAlpha)
		SLATE_ARGUMENT(FVector2D, DesiredSize)
		SLATE_ARGUMENT(FLinearColor, WaveColor)
		SLATE_ARGUMENT(FLinearColor, EchoColor)
		SLATE_ARGUMENT(FLinearColor, RibbonColor)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		WaveTime = InArgs._WaveTime;
		RevealAlpha = InArgs._RevealAlpha;
		DesiredSize = InArgs._DesiredSize;
		WaveColor = InArgs._WaveColor;
		EchoColor = InArgs._EchoColor;
		RibbonColor = InArgs._RibbonColor;
	}

	void SetParams(float InWaveTime, float InRevealAlpha, const FVector2D& InDesiredSize,
		const FLinearColor& InWaveColor, const FLinearColor& InEchoColor, const FLinearColor& InRibbonColor)
	{
		WaveTime = InWaveTime;
		RevealAlpha = FMath::Clamp(InRevealAlpha, 0.0f, 1.0f);
		DesiredSize = InDesiredSize;
		WaveColor = InWaveColor;
		EchoColor = InEchoColor;
		RibbonColor = InRibbonColor;
	}

	virtual FVector2D ComputeDesiredSize(float) const override
	{
		return DesiredSize;
	}

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
	{
		const FVector2f Size(AllottedGeometry.GetLocalSize());
		if (Size.X < 8.0f || Size.Y < 8.0f || RevealAlpha <= 0.005f)
		{
			return LayerId;
		}

		const float MidY = Size.Y * 0.5f;
		const float MaxAmp = Size.Y * 0.42f;
		constexpr int32 NumSegments = 128;
		constexpr int32 NumPoints = NumSegments + 1;

		// 1. Center baseline hairline
		{
			TArray<FVector2f> Baseline;
			Baseline.Add(FVector2f(0.0f, MidY));
			Baseline.Add(FVector2f(Size.X, MidY));
			FLinearColor BaseCol(0.95f, 0.95f, 0.92f, 0.16f * RevealAlpha);
			FSlateDrawElement::MakeLines(
				OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(),
				MoveTemp(Baseline), ESlateDrawEffect::None, BaseCol, true, 1.0f);
		}

		TArray<FVector2f> PrimaryPts;
		TArray<FVector2f> EchoPts;
		TArray<float> EnvAmps;
		PrimaryPts.Reserve(NumPoints);
		EchoPts.Reserve(NumPoints);
		EnvAmps.Reserve(NumPoints);

		for (int32 i = 0; i < NumPoints; ++i)
		{
			const float U = (float)i / (float)NumSegments;
			const float X = U * Size.X;
			const float Env = ComputeSpeechEnvelope(U, WaveTime);
			const float Sample = ComputeSpeechSample(U, WaveTime);
			const float EchoSample = ComputeSpeechSample(U, WaveTime - 0.18f) * 0.64f;
			const float EnvEcho = ComputeSpeechEnvelope(U, WaveTime - 0.18f);

			PrimaryPts.Add(FVector2f(X, MidY - Env * Sample * MaxAmp));
			EchoPts.Add(FVector2f(X, MidY - EnvEcho * EchoSample * MaxAmp));
			EnvAmps.Add(FMath::Clamp(Env * 0.88f, 0.0f, 1.0f) * MaxAmp);
		}

		// 2. Translucent loudness envelope ribbon
		const FSlateResourceHandle WhiteHandle = GetWaveWhiteResourceHandle();
		if (WhiteHandle.IsValid() && RibbonColor.A * RevealAlpha > 0.002f)
		{
			const FSlateRenderTransform& RT = AllottedGeometry.GetAccumulatedRenderTransform();
			FLinearColor Rib = RibbonColor;
			Rib.A *= RevealAlpha;
			const FColor RibCol = Rib.ToFColor(true);

			TArray<FSlateVertex> Verts;
			TArray<SlateIndex> Indices;
			Verts.Reserve(NumPoints * 2);
			Indices.Reserve(NumSegments * 6);

			for (int32 i = 0; i < NumPoints; ++i)
			{
				const float X = PrimaryPts[i].X;
				const float A = EnvAmps[i];
				Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(RT, FVector2f(X, MidY - A), FVector2f(0.5f, 0.0f), RibCol));
				Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(RT, FVector2f(X, MidY + A), FVector2f(0.5f, 1.0f), RibCol));
			}

			for (int32 i = 0; i < NumSegments; ++i)
			{
				const SlateIndex V0 = (SlateIndex)(i * 2);
				const SlateIndex V1 = (SlateIndex)(i * 2 + 1);
				const SlateIndex V2 = (SlateIndex)((i + 1) * 2);
				const SlateIndex V3 = (SlateIndex)((i + 1) * 2 + 1);
				Indices.Add(V0); Indices.Add(V2); Indices.Add(V1);
				Indices.Add(V1); Indices.Add(V2); Indices.Add(V3);
			}

			FSlateDrawElement::MakeCustomVerts(
				OutDrawElements, LayerId + 1, WhiteHandle,
				MoveTemp(Verts), MoveTemp(Indices), nullptr, 0, 0);
		}

		// 3. Secondary warm-gold harmonic echo curve
		{
			FLinearColor EchoCol = EchoColor;
			EchoCol.A *= RevealAlpha;
			FSlateDrawElement::MakeLines(
				OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(),
				MoveTemp(EchoPts), ESlateDrawEffect::None, EchoCol, true, 1.1f);
		}

		// 4. Primary ivory-white speech loudness curve
		{
			FLinearColor MainCol = WaveColor;
			MainCol.A *= RevealAlpha;
			FSlateDrawElement::MakeLines(
				OutDrawElements, LayerId + 3, AllottedGeometry.ToPaintGeometry(),
				MoveTemp(PrimaryPts), ESlateDrawEffect::None, MainCol, true, 2.0f);
		}

		return LayerId + 4;
	}

private:
	float WaveTime = 0.0f;
	float RevealAlpha = 1.0f;
	FVector2D DesiredSize = FVector2D(540.0f, 86.0f);
	FLinearColor WaveColor = FLinearColor(0.97f, 0.97f, 0.95f, 0.94f);
	FLinearColor EchoColor = FLinearColor(0.96f, 0.68f, 0.24f, 0.45f);
	FLinearColor RibbonColor = FLinearColor(0.95f, 0.95f, 0.92f, 0.16f);
};

TSharedRef<SWidget> USanctumVoiceWaveWidget::RebuildWidget()
{
	MyLeaf = SNew(SSanctumVoiceWaveLeaf)
		.WaveTime(CurrentWaveTime)
		.RevealAlpha(CurrentRevealAlpha)
		.DesiredSize(DesiredWaveSize)
		.WaveColor(WaveColor)
		.EchoColor(EchoColor)
		.RibbonColor(RibbonColor);
	return MyLeaf.ToSharedRef();
}

void USanctumVoiceWaveWidget::SynchronizeProperties()
{
	Super::SynchronizeProperties();
	if (MyLeaf.IsValid())
	{
		MyLeaf->SetParams(CurrentWaveTime, CurrentRevealAlpha, DesiredWaveSize, WaveColor, EchoColor, RibbonColor);
	}
}

void USanctumVoiceWaveWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	MyLeaf.Reset();
}

void USanctumVoiceWaveWidget::SetWaveState(float InWaveTime, float InRevealAlpha)
{
	CurrentWaveTime = InWaveTime;
	CurrentRevealAlpha = FMath::Clamp(InRevealAlpha, 0.0f, 1.0f);
	if (MyLeaf.IsValid())
	{
		MyLeaf->SetParams(CurrentWaveTime, CurrentRevealAlpha, DesiredWaveSize, WaveColor, EchoColor, RibbonColor);
	}
}

USanctumDispatchPanel::USanctumDispatchPanel(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(false);
}

TSharedRef<SWidget> USanctumDispatchPanel::RebuildWidget()
{
	if (!bLayoutBuilt)
	{
		bLayoutBuilt = true;
		BuildLayout();
	}
	return Super::RebuildWidget();
}

void USanctumDispatchPanel::NativeConstruct()
{
	if (!bLayoutBuilt)
	{
		bLayoutBuilt = true;
		BuildLayout();
	}
	Super::NativeConstruct();

	if (!bDelegatesBound && DepartButton)
	{
		bDelegatesBound = true;
		DepartButton->OnClicked.AddDynamic(this, &USanctumDispatchPanel::HandleDepartClicked);
	}

	if (!BoundPortraitTexture)
	{
		ResolveAndApplyPortrait(nullptr);
	}
}

void USanctumDispatchPanel::NativeDestruct()
{
	bPanelOpen = false;
	bClosing = false;
	Super::NativeDestruct();
}

void USanctumDispatchPanel::BuildLayout()
{
	const UERUITheme* T = ERUI::Theme();

	RootCanvas = Cast<UCanvasPanel>(WidgetTree->RootWidget);
	if (!RootCanvas)
	{
		RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
		WidgetTree->RootWidget = RootCanvas;
	}
	RootCanvas->SetVisibility(ESlateVisibility::Visible);

	// 1. Fullscreen dark scrim over the live Hall background
	BackdropScrim = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("BackdropScrim"));
	BackdropScrim->SetBrush(ERUI::WhiteBrush());
	BackdropScrim->SetColorAndOpacity(FLinearColor(0.004f, 0.005f, 0.008f, 0.66f));
	BackdropScrim->SetVisibility(ESlateVisibility::HitTestInvisible);
	{
		UCanvasPanelSlot* S = RootCanvas->AddChildToCanvas(BackdropScrim);
		S->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		S->SetOffsets(FMargin(0.0f));
	}

	// 2. Centered portrait + bottom readability scrim + live speech waveform curve
	PortraitContainer = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("PortraitContainer"));
	PortraitContainer->SetBrush(ERUI::HairlineBoxBrush(FLinearColor(0.92f, 0.92f, 0.90f, 0.22f)));
	PortraitContainer->SetPadding(FMargin(1.0f));
	PortraitContainer->SetVisibility(ESlateVisibility::HitTestInvisible);
	{
		UCanvasPanelSlot* S = RootCanvas->AddChildToCanvas(PortraitContainer);
		S->SetAnchors(FAnchors(0.5f, 0.5f));
		S->SetAlignment(FVector2D(0.5f, 0.5f));
		S->SetPosition(FVector2D(0.0f, 0.0f));
		S->SetAutoSize(true);
	}

	PortraitSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("PortraitSizeBox"));
	PortraitSizeBox->SetWidthOverride(784.0f);
	PortraitSizeBox->SetHeightOverride(440.0f);
	PortraitContainer->SetContent(PortraitSizeBox);

	PortraitOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("PortraitOverlay"));
	PortraitSizeBox->SetContent(PortraitOverlay);

	PortraitImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("PortraitImage"));
	PortraitImage->SetVisibility(ESlateVisibility::HitTestInvisible);
	{
		UOverlaySlot* S = PortraitOverlay->AddChildToOverlay(PortraitImage);
		S->SetHorizontalAlignment(HAlign_Fill);
		S->SetVerticalAlignment(VAlign_Fill);
	}

	PortraitScrimSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("PortraitScrimSizeBox"));
	PortraitScrimSizeBox->SetHeightOverride(148.0f);
	{
		UOverlaySlot* S = PortraitOverlay->AddChildToOverlay(PortraitScrimSizeBox);
		S->SetHorizontalAlignment(HAlign_Fill);
		S->SetVerticalAlignment(VAlign_Bottom);
	}

	PortraitBottomScrim = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("PortraitBottomScrim"));
	PortraitBottomScrim->SetBrush(ERUI::ScrimBrush());
	PortraitBottomScrim->SetColorAndOpacity(FLinearColor(0.004f, 0.005f, 0.008f, 0.86f));
	PortraitBottomScrim->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	PortraitBottomScrim->SetRenderTransformAngle(180.0f);
	PortraitBottomScrim->SetVisibility(ESlateVisibility::HitTestInvisible);
	PortraitScrimSizeBox->SetContent(PortraitBottomScrim);

	VoiceWaveSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("VoiceWaveSizeBox"));
	VoiceWaveSizeBox->SetWidthOverride(540.0f);
	VoiceWaveSizeBox->SetHeightOverride(86.0f);
	{
		UOverlaySlot* S = PortraitOverlay->AddChildToOverlay(VoiceWaveSizeBox);
		S->SetHorizontalAlignment(HAlign_Center);
		S->SetVerticalAlignment(VAlign_Bottom);
		S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 22.0f));
	}

	VoiceWaveWidget = WidgetTree->ConstructWidget<USanctumVoiceWaveWidget>(USanctumVoiceWaveWidget::StaticClass(), TEXT("VoiceWaveWidget"));
	VoiceWaveWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
	VoiceWaveSizeBox->SetContent(VoiceWaveWidget);

	// 3. Top cinema letterbox bar
	TopLetterboxBar = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("TopLetterboxBar"));
	TopLetterboxBar->SetBrush(ERUI::WhiteBrush());
	TopLetterboxBar->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 1.0f));
	TopLetterboxBar->SetPadding(FMargin(0.0f));
	TopLetterboxBar->SetVisibility(ESlateVisibility::Visible);
	{
		UCanvasPanelSlot* S = RootCanvas->AddChildToCanvas(TopLetterboxBar);
		S->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 0.0f));
		S->SetAlignment(FVector2D(0.0f, 0.0f));
		S->SetOffsets(FMargin(0.0f, 0.0f, 0.0f, 0.0f));
	}

	UOverlay* TopBarOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("TopBarOverlay"));
	TopBarOverlay->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	TopLetterboxBar->SetContent(TopBarOverlay);

	TopHairline = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("TopHairline"));
	TopHairline->SetBrush(ERUI::WhiteBrush(FVector2D(1.0f, 1.0f)));
	TopHairline->SetColorAndOpacity(FLinearColor(0.92f, 0.92f, 0.90f, 0.10f));
	{
		UOverlaySlot* S = TopBarOverlay->AddChildToOverlay(TopHairline);
		S->SetHorizontalAlignment(HAlign_Fill);
		S->SetVerticalAlignment(VAlign_Bottom);
	}

	EscHintText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("EscHintText"));
	EscHintText->SetFont(ERUI::FontRegular(12, 180));
	EscHintText->SetColorAndOpacity(FSlateColor(T->BoneTertiary));
	EscHintText->SetText(INVTEXT("ESC · 返回"));
	EscHintText->SetVisibility(ESlateVisibility::HitTestInvisible);
	{
		UOverlaySlot* S = TopBarOverlay->AddChildToOverlay(EscHintText);
		S->SetHorizontalAlignment(HAlign_Right);
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(0.0f, 0.0f, 48.0f, 0.0f));
	}

	// 4. Bottom cinema letterbox bar (dialogue centered, breathing "Depart" aligned right)
	BottomLetterboxBar = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("BottomLetterboxBar"));
	BottomLetterboxBar->SetBrush(ERUI::WhiteBrush());
	BottomLetterboxBar->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 1.0f));
	BottomLetterboxBar->SetPadding(FMargin(0.0f));
	BottomLetterboxBar->SetVisibility(ESlateVisibility::Visible);
	{
		UCanvasPanelSlot* S = RootCanvas->AddChildToCanvas(BottomLetterboxBar);
		S->SetAnchors(FAnchors(0.0f, 1.0f, 1.0f, 1.0f));
		S->SetAlignment(FVector2D(0.0f, 1.0f));
		S->SetOffsets(FMargin(0.0f, 0.0f, 0.0f, 0.0f));
	}

	UOverlay* BottomBarOuter = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("BottomBarOuter"));
	BottomBarOuter->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	BottomLetterboxBar->SetContent(BottomBarOuter);

	BottomHairline = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("BottomHairline"));
	BottomHairline->SetBrush(ERUI::WhiteBrush(FVector2D(1.0f, 1.0f)));
	BottomHairline->SetColorAndOpacity(FLinearColor(0.92f, 0.92f, 0.90f, 0.12f));
	{
		UOverlaySlot* S = BottomBarOuter->AddChildToOverlay(BottomHairline);
		S->SetHorizontalAlignment(HAlign_Fill);
		S->SetVerticalAlignment(VAlign_Top);
	}

	UOverlay* BottomContentOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("BottomContentOverlay"));
	BottomContentOverlay->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	{
		UOverlaySlot* S = BottomBarOuter->AddChildToOverlay(BottomContentOverlay);
		S->SetHorizontalAlignment(HAlign_Fill);
		S->SetVerticalAlignment(VAlign_Fill);
		S->SetPadding(FMargin(80.0f, 0.0f, 80.0f, 0.0f));
	}

	DialogueTextBlock = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DialogueTextBlock"));
	DialogueTextBlock->SetFont(ERUI::FontRegular(24, 160));
	DialogueTextBlock->SetColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.95f, 0.92f, 1.0f)));
	DialogueTextBlock->SetText(DialogueLine);
	DialogueTextBlock->SetVisibility(ESlateVisibility::HitTestInvisible);
	{
		UOverlaySlot* S = BottomContentOverlay->AddChildToOverlay(DialogueTextBlock);
		S->SetHorizontalAlignment(HAlign_Center);
		S->SetVerticalAlignment(VAlign_Center);
	}

	DepartButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("DepartButton"));
	{
		FButtonStyle TransparentStyle;
		const FSlateBrush Tr = ERUI::TransparentBrush();
		TransparentStyle.SetNormal(Tr);
		TransparentStyle.SetHovered(Tr);
		TransparentStyle.SetPressed(Tr);
		TransparentStyle.SetDisabled(Tr);
		TransparentStyle.SetNormalPadding(FMargin(0.0f));
		TransparentStyle.SetPressedPadding(FMargin(0.0f));
		DepartButton->SetStyle(TransparentStyle);
		DepartButton->SetCursor(EMouseCursor::Hand);
	}
	{
		UOverlaySlot* S = BottomContentOverlay->AddChildToOverlay(DepartButton);
		S->SetHorizontalAlignment(HAlign_Right);
		S->SetVerticalAlignment(VAlign_Center);
	}

	DepartButtonFrame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("DepartButtonFrame"));
	DepartButtonFrame->SetBrush(ERUI::HairlineBoxBrush(FLinearColor(0.95f, 0.95f, 0.92f, 0.45f)));
	DepartButtonFrame->SetPadding(FMargin(22.0f, 10.0f));
	DepartButtonFrame->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	DepartButton->SetContent(DepartButtonFrame);

	UHorizontalBox* DepartRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("DepartRow"));
	DepartRow->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	DepartButtonFrame->SetContent(DepartRow);

	DepartLabelText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DepartLabelText"));
	DepartLabelText->SetFont(ERUI::FontBold(21, 220));
	DepartLabelText->SetColorAndOpacity(FSlateColor(FLinearColor(0.96f, 0.96f, 0.94f, 1.0f)));
	DepartLabelText->SetText(DepartLabel);
	{
		UHorizontalBoxSlot* S = DepartRow->AddChildToHorizontalBox(DepartLabelText);
		S->SetVerticalAlignment(VAlign_Center);
	}

	DepartArrowText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DepartArrowText"));
	DepartArrowText->SetFont(ERUI::FontBold(20, 0));
	DepartArrowText->SetColorAndOpacity(FSlateColor(FLinearColor(0.96f, 0.96f, 0.94f, 1.0f)));
	DepartArrowText->SetText(INVTEXT("→"));
	{
		UHorizontalBoxSlot* S = DepartRow->AddChildToHorizontalBox(DepartArrowText);
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(10.0f, 0.0f, 0.0f, 0.0f));
	}

	ResolveAndApplyPortrait(nullptr);
}

void USanctumDispatchPanel::ResolveAndApplyPortrait(UTexture2D* ExplicitTexture)
{
	UTexture2D* Tex = ExplicitTexture;
	if (!Tex)
	{
		Tex = LoadObject<UTexture2D>(nullptr, FallbackDispatchPortraitPath);
	}
	BoundPortraitTexture = Tex;

	if (PortraitImage && Tex)
	{
		const int32 RawW = Tex->GetSizeX() > 0 ? Tex->GetSizeX() : Tex->GetImportedSize().X;
		const int32 RawH = Tex->GetSizeY() > 0 ? Tex->GetSizeY() : Tex->GetImportedSize().Y;
		FSlateBrush Brush;
		Brush.SetResourceObject(Tex);
		Brush.DrawAs = ESlateBrushDrawType::Image;
		Brush.ImageSize = FVector2D(
			FMath::Max(1.0f, (float)RawW),
			FMath::Max(1.0f, (float)RawH));
		Brush.TintColor = FSlateColor(FLinearColor::White);
		PortraitImage->SetBrush(Brush);
	}
}

void USanctumDispatchPanel::ConfigureFromActor(const ASanctumDispatchActor* SourceActor)
{
	if (!SourceActor)
	{
		return;
	}

	DialogueLine = SourceActor->GetDialogueText();
	DepartLabel = SourceActor->GetDepartButtonText();
	if (DialogueTextBlock)
	{
		DialogueTextBlock->SetText(DialogueLine);
	}
	if (DepartLabelText)
	{
		DepartLabelText->SetText(DepartLabel);
	}
	ResolveAndApplyPortrait(SourceActor->ResolvePortraitTexture());
}

void USanctumDispatchPanel::OpenPanel()
{
	if (!bLayoutBuilt)
	{
		bLayoutBuilt = true;
		BuildLayout();
	}
	if (!BoundPortraitTexture)
	{
		ResolveAndApplyPortrait(nullptr);
	}
	if (DialogueTextBlock)
	{
		DialogueTextBlock->SetText(DialogueLine);
	}
	if (DepartLabelText)
	{
		DepartLabelText->SetText(DepartLabel);
	}

	bPanelOpen = true;
	bClosing = false;
	bDepartTriggered = false;
	OpenElapsed = 0.0f;
	CloseElapsed = 0.0f;
	WaveTime = 0.0f;
	BreathTime = 0.0f;
	HoverSpring.SnapTo(0.0f);

	SetVisibility(ESlateVisibility::Visible);
	if (DepartButton)
	{
		DepartButton->SetIsEnabled(true);
	}
	UpdateVisualPose(0.0f, GetCachedGeometry());
}

void USanctumDispatchPanel::ClosePanel()
{
	if (!bPanelOpen && !bClosing)
	{
		return;
	}

	bPanelOpen = false;
	bClosing = true;
	CloseElapsed = 0.0f;
	SetVisibility(ESlateVisibility::HitTestInvisible);
	if (DepartButton)
	{
		DepartButton->SetIsEnabled(false);
	}
}

bool USanctumDispatchPanel::HasValidLayout() const
{
	return bLayoutBuilt
		&& RootCanvas != nullptr
		&& BackdropScrim != nullptr
		&& PortraitContainer != nullptr
		&& PortraitImage != nullptr
		&& VoiceWaveWidget != nullptr
		&& TopLetterboxBar != nullptr
		&& BottomLetterboxBar != nullptr
		&& DialogueTextBlock != nullptr
		&& DepartButton != nullptr;
}

void USanctumDispatchPanel::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!bPanelOpen && !bClosing)
	{
		return;
	}

	const float ClampedDt = FMath::Clamp(InDeltaTime, 0.0f, 0.05f);
	WaveTime += ClampedDt;
	BreathTime += ClampedDt;

	if (bClosing)
	{
		CloseElapsed += ClampedDt;
		if (CloseElapsed >= 0.24f)
		{
			UpdateVisualPose(ClampedDt, MyGeometry);
			FinishClosing();
			return;
		}
	}
	else
	{
		OpenElapsed += ClampedDt;
	}

	UpdateVisualPose(ClampedDt, MyGeometry);
}

void USanctumDispatchPanel::UpdateVisualPose(float DeltaTime, const FGeometry& MyGeometry)
{
	FVector2D ViewSize = MyGeometry.GetLocalSize();
	if (ViewSize.X < 64.0f || ViewSize.Y < 64.0f)
	{
		if (GEngine && GEngine->GameViewport)
		{
			GEngine->GameViewport->GetViewportSize(ViewSize);
		}
	}
	if (ViewSize.X < 64.0f || ViewSize.Y < 64.0f)
	{
		ViewSize = FVector2D(1920.0f, 1080.0f);
	}

	const float OpenBarAlpha = ERMotion::QuartInOut(ERMotion::Window(OpenElapsed, 0.0f, 0.48f));
	const float OpenPortraitAlpha = ERMotion::QuintOut(ERMotion::Window(OpenElapsed, 0.12f, 0.48f));
	const float OpenTextAlpha = ERMotion::QuintOut(ERMotion::Window(OpenElapsed, 0.24f, 0.36f));

	const float CloseAlpha = bClosing ? (1.0f - ERMotion::QuartInOut(ERMotion::Window(CloseElapsed, 0.0f, 0.24f))) : 1.0f;

	const float BarProgress = OpenBarAlpha * CloseAlpha;
	const float PortraitAlpha = OpenPortraitAlpha * CloseAlpha;
	const float TextAlpha = OpenTextAlpha * CloseAlpha;

	// 2.39:1 cinema aspect letterbox bars
	const float TargetFrac = FMath::Clamp(0.5f * (1.0f - (ViewSize.X / 2.39f) / FMath::Max(1.0f, ViewSize.Y)), 0.135f, 0.22f);
	const float TargetBarH = ViewSize.Y * TargetFrac;
	const float CurrentBarH = TargetBarH * BarProgress;
	const float ApertureH = FMath::Max(120.0f, ViewSize.Y - 2.0f * TargetBarH);

	if (TopLetterboxBar)
	{
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(TopLetterboxBar->Slot))
		{
			S->SetOffsets(FMargin(0.0f, 0.0f, 0.0f, CurrentBarH));
		}
	}
	if (BottomLetterboxBar)
	{
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(BottomLetterboxBar->Slot))
		{
			S->SetOffsets(FMargin(0.0f, 0.0f, 0.0f, CurrentBarH));
		}
	}

	if (BackdropScrim)
	{
		BackdropScrim->SetColorAndOpacity(FLinearColor(0.004f, 0.005f, 0.008f, 0.66f * BarProgress));
	}

	// Preserve portrait aspect ratio inside open cinema aperture
	float TexAspect = 1456.0f / 816.0f;
	if (BoundPortraitTexture)
	{
		const int32 TexW = BoundPortraitTexture->GetSizeX() > 0 ? BoundPortraitTexture->GetSizeX() : BoundPortraitTexture->GetImportedSize().X;
		const int32 TexH = BoundPortraitTexture->GetSizeY() > 0 ? BoundPortraitTexture->GetSizeY() : BoundPortraitTexture->GetImportedSize().Y;
		if (TexW > 0 && TexH > 0)
		{
			TexAspect = (float)TexW / (float)TexH;
		}
	}

	float PortraitH = FMath::Clamp(ApertureH * 0.78f, 220.0f, 640.0f);
	float PortraitW = PortraitH * TexAspect;
	const float MaxPortraitW = ViewSize.X * 0.74f;
	if (PortraitW > MaxPortraitW)
	{
		PortraitW = MaxPortraitW;
		PortraitH = PortraitW / FMath::Max(0.1f, TexAspect);
	}

	if (PortraitSizeBox)
	{
		PortraitSizeBox->SetWidthOverride(PortraitW);
		PortraitSizeBox->SetHeightOverride(PortraitH);
	}
	if (PortraitScrimSizeBox)
	{
		PortraitScrimSizeBox->SetHeightOverride(FMath::Clamp(PortraitH * 0.34f, 96.0f, 170.0f));
	}
	if (VoiceWaveSizeBox)
	{
		const float WaveW = FMath::Clamp(PortraitW * 0.70f, 220.0f, 560.0f);
		const float WaveH = FMath::Clamp(PortraitH * 0.19f, 52.0f, 92.0f);
		VoiceWaveSizeBox->SetWidthOverride(WaveW);
		VoiceWaveSizeBox->SetHeightOverride(WaveH);
		if (VoiceWaveWidget)
		{
			VoiceWaveWidget->DesiredWaveSize = FVector2D(WaveW, WaveH);
			VoiceWaveWidget->SetWaveState(WaveTime, PortraitAlpha);
		}
	}

	if (PortraitContainer)
	{
		PortraitContainer->SetRenderOpacity(PortraitAlpha);
		const float Scale = FMath::Lerp(1.035f, 1.0f, OpenPortraitAlpha);
		PortraitContainer->SetRenderScale(FVector2D(Scale, Scale));
	}

	if (EscHintText)
	{
		EscHintText->SetRenderOpacity(TextAlpha);
	}
	if (DialogueTextBlock)
	{
		DialogueTextBlock->SetRenderOpacity(TextAlpha);
	}

	// Breathing visibility on "Depart" button aligned to the right of dialogue text
	const bool bHovered = DepartButton && DepartButton->IsHovered();
	HoverSpring.SetTarget(bHovered ? 1.0f : 0.0f);
	const float HoverAlpha = HoverSpring.Tick(DeltaTime);

	const float Pulse01 = ERMotion::SolemnPulse(BreathTime, 2.0f);
	const float BreathingOpacity = FMath::Lerp(0.18f, 1.00f, Pulse01);
	const float ButtonOpacity = FMath::Lerp(BreathingOpacity, 1.0f, HoverAlpha) * TextAlpha;

	if (DepartButton)
	{
		DepartButton->SetRenderOpacity(ButtonOpacity);
	}

	const UERUITheme* T = ERUI::Theme();
	const FLinearColor RestCol(0.95f, 0.95f, 0.92f, 1.0f);
	const FLinearColor AccentCol = T->Accent;
	const FLinearColor ActiveCol = FMath::Lerp(RestCol, AccentCol, HoverAlpha * 0.85f);

	if (DepartButtonFrame)
	{
		FLinearColor FrameTint = FMath::Lerp(
			FLinearColor(0.95f, 0.95f, 0.92f, 0.42f + 0.35f * Pulse01),
			AccentCol,
			HoverAlpha);
		DepartButtonFrame->SetBrush(ERUI::HairlineBoxBrush(FrameTint));
	}
	if (DepartLabelText)
	{
		DepartLabelText->SetColorAndOpacity(FSlateColor(ActiveCol));
	}
	if (DepartArrowText)
	{
		DepartArrowText->SetColorAndOpacity(FSlateColor(ActiveCol));
		DepartArrowText->SetRenderTranslation(FVector2D(HoverAlpha * 5.0f, 0.0f));
	}
}

void USanctumDispatchPanel::HandleDepartClicked()
{
	if (bDepartTriggered || bClosing || !bPanelOpen)
	{
		return;
	}
	bDepartTriggered = true;
	if (DepartButton)
	{
		DepartButton->SetIsEnabled(false);
	}
	OnDepartConfirmed.Broadcast();
}

void USanctumDispatchPanel::FinishClosing()
{
	bPanelOpen = false;
	bClosing = false;
	SetVisibility(ESlateVisibility::Collapsed);
	OnPanelClosed.Broadcast();
}
