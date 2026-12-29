#include "Campaign/Host/ERLoadingScreen.h"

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
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/TextBlock.h"
#include "ContentStreaming.h"
#include "Core/ERLog.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GrassInstancedStaticMeshComponent.h"
#include "HAL/IConsoleManager.h"
#include "LandscapeProxy.h"
#include "LandscapeSubsystem.h"
#include "UI/Common/ERMuralPool.h"
#include "UI/Common/ERUIStatics.h"
#include "UI/Common/ERUITheme.h"

namespace
{
	constexpr TCHAR IrisWhiteLogoPath[] = TEXT("/Game/UI/Textures/T_UI_Faction_Iris_White.T_UI_Faction_Iris_White");
	static TWeakObjectPtr<USanctumLoadingScreen> GSanctumTransitScreen;
	static FString GLastTransitMuralPath;
}

void USanctumLoadingScreen::SetupTransit()
{
	bTransit = true;
	bWaitForGrass = false;
	SelectedMuralPath = ER::Sanctum::Murals::PickRandomPath();
	GLastTransitMuralPath = SelectedMuralPath;
	GSanctumTransitScreen = this;
	ApplyMuralTexture();
}

void USanctumLoadingScreen::SetupLoading(bool bInWaitForGrass)
{
	bTransit = false;
	bWaitForGrass = bInWaitForGrass;
	MinDwellSeconds = 1.4f;
	ForceReadySeconds = bWaitForGrass ? 18.0f : 6.0f;

	if (!GLastTransitMuralPath.IsEmpty())
	{
		SelectedMuralPath = GLastTransitMuralPath;
		GLastTransitMuralPath.Reset();
	}
	else if (SelectedMuralPath.IsEmpty())
	{
		SelectedMuralPath = ER::Sanctum::Murals::PickRandomPath();
	}

	TakeOverTransitScreen();
	ApplyMuralTexture();
	if (bWaitForGrass)
	{
		ApplyGrassBoost();
	}
}

void USanctumLoadingScreen::TakeOverTransitScreen()
{
	if (GSanctumTransitScreen.IsValid() && GSanctumTransitScreen.Get() != this)
	{
		GSanctumTransitScreen->RemoveFromParent();
		GSanctumTransitScreen.Reset();
	}
}

TSharedRef<SWidget> USanctumLoadingScreen::RebuildWidget()
{
	if (!bBuilt && WidgetTree)
	{
		bBuilt = true;
		BuildLayout();
	}
	return Super::RebuildWidget();
}

void USanctumLoadingScreen::BuildLayout()
{
	const UERUITheme* T = ERUI::Theme();
	if (!WidgetTree || !T)
	{
		return;
	}

	RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
	WidgetTree->RootWidget = RootCanvas;
	RootCanvas->SetVisibility(ESlateVisibility::Visible);

	// 1. Pure black base backdrop behind the cover-cropped mural
	UImage* Scrim = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Scrim"));
	Scrim->SetBrush(ERUI::WhiteBrush());
	Scrim->SetColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 1.0f));
	Scrim->SetVisibility(ESlateVisibility::Visible);
	if (UCanvasPanelSlot* S = RootCanvas->AddChildToCanvas(Scrim))
	{
		S->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		S->SetOffsets(FMargin(0.0f));
	}

	// 2. Center aperture cover-cropped mural (ScaleToFill preserves aspect ratio and crops overflow, never stretches)
	MuralScaleBox = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("MuralScaleBox"));
	MuralScaleBox->SetStretch(EStretch::ScaleToFill);
	MuralScaleBox->SetStretchDirection(EStretchDirection::Both);
	MuralScaleBox->SetClipping(EWidgetClipping::ClipToBounds);
	MuralScaleBox->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UCanvasPanelSlot* S = RootCanvas->AddChildToCanvas(MuralScaleBox))
	{
		S->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		S->SetOffsets(FMargin(0.0f, 150.0f, 0.0f, 150.0f));
	}

	MuralImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("MuralImage"));
	MuralImage->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UScaleBoxSlot* S = Cast<UScaleBoxSlot>(MuralScaleBox->AddChild(MuralImage)))
	{
		S->SetHorizontalAlignment(HAlign_Center);
		S->SetVerticalAlignment(VAlign_Center);
	}

	// 3. Top 2.39:1 cinema black letterbox bar
	TopLetterboxBar = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("TopLetterboxBar"));
	TopLetterboxBar->SetBrush(ERUI::WhiteBrush());
	TopLetterboxBar->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 1.0f));
	TopLetterboxBar->SetPadding(FMargin(0.0f));
	TopLetterboxBar->SetVisibility(ESlateVisibility::Visible);
	if (UCanvasPanelSlot* S = RootCanvas->AddChildToCanvas(TopLetterboxBar))
	{
		S->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 0.0f));
		S->SetAlignment(FVector2D(0.0f, 0.0f));
		S->SetOffsets(FMargin(0.0f, 0.0f, 0.0f, 150.0f));
	}

	UOverlay* TopBarOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("TopBarOverlay"));
	TopBarOverlay->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	TopLetterboxBar->SetContent(TopBarOverlay);

	TopHairline = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("TopHairline"));
	TopHairline->SetBrush(ERUI::WhiteBrush(FVector2D(1.0f, 1.0f)));
	TopHairline->SetColorAndOpacity(FLinearColor(0.92f, 0.92f, 0.90f, 0.10f));
	if (UOverlaySlot* S = TopBarOverlay->AddChildToOverlay(TopHairline))
	{
		S->SetHorizontalAlignment(HAlign_Fill);
		S->SetVerticalAlignment(VAlign_Bottom);
	}

	// 4. Bottom 2.39:1 cinema black letterbox bar (centered rotating IRIS logo + "加载中", bottom-right "接入" button)
	BottomLetterboxBar = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("BottomLetterboxBar"));
	BottomLetterboxBar->SetBrush(ERUI::WhiteBrush());
	BottomLetterboxBar->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 1.0f));
	BottomLetterboxBar->SetPadding(FMargin(0.0f));
	BottomLetterboxBar->SetVisibility(ESlateVisibility::Visible);
	if (UCanvasPanelSlot* S = RootCanvas->AddChildToCanvas(BottomLetterboxBar))
	{
		S->SetAnchors(FAnchors(0.0f, 1.0f, 1.0f, 1.0f));
		S->SetAlignment(FVector2D(0.0f, 1.0f));
		S->SetOffsets(FMargin(0.0f, 0.0f, 0.0f, 150.0f));
	}

	UOverlay* BottomBarOuter = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("BottomBarOuter"));
	BottomBarOuter->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	BottomLetterboxBar->SetContent(BottomBarOuter);

	BottomHairline = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("BottomHairline"));
	BottomHairline->SetBrush(ERUI::WhiteBrush(FVector2D(1.0f, 1.0f)));
	BottomHairline->SetColorAndOpacity(FLinearColor(0.92f, 0.92f, 0.90f, 0.12f));
	if (UOverlaySlot* S = BottomBarOuter->AddChildToOverlay(BottomHairline))
	{
		S->SetHorizontalAlignment(HAlign_Fill);
		S->SetVerticalAlignment(VAlign_Top);
	}

	UOverlay* BottomContentOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("BottomContentOverlay"));
	BottomContentOverlay->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	if (UOverlaySlot* S = BottomBarOuter->AddChildToOverlay(BottomContentOverlay))
	{
		S->SetHorizontalAlignment(HAlign_Fill);
		S->SetVerticalAlignment(VAlign_Fill);
		S->SetPadding(FMargin(80.0f, 0.0f, 80.0f, 0.0f));
	}

	StatusRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("StatusRow"));
	StatusRow->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UOverlaySlot* S = BottomContentOverlay->AddChildToOverlay(StatusRow))
	{
		S->SetHorizontalAlignment(HAlign_Center);
		S->SetVerticalAlignment(VAlign_Center);
	}

	if (UTexture2D* LogoTex = LoadObject<UTexture2D>(nullptr, IrisWhiteLogoPath))
	{
		LogoImage = ERUI::MakeLogoImage(this, LogoTex, 34.0f);
	}
	if (LogoImage)
	{
		LogoImage->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
		LogoImage->SetColorAndOpacity(FLinearColor(0.95f, 0.95f, 0.92f, 0.92f));
		if (UHorizontalBoxSlot* S = StatusRow->AddChildToHorizontalBox(LogoImage))
		{
			S->SetVerticalAlignment(VAlign_Center);
		}
	}

	StatusText = ERUI::MakeText(this, INVTEXT("加载中"), EERTypeScale::Body,
		FLinearColor(0.95f, 0.95f, 0.92f, 0.92f), false);
	StatusText->SetFont(ERUI::FontRegular(20, 180));
	if (UHorizontalBoxSlot* S = StatusRow->AddChildToHorizontalBox(StatusText))
	{
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(LogoImage ? 16.0f : 0.0f, 0.0f, 0.0f, 0.0f));
	}

	EnterButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("EnterButton"));
	{
		FButtonStyle TransparentStyle;
		const FSlateBrush Tr = ERUI::TransparentBrush();
		TransparentStyle.SetNormal(Tr);
		TransparentStyle.SetHovered(Tr);
		TransparentStyle.SetPressed(Tr);
		TransparentStyle.SetDisabled(Tr);
		TransparentStyle.SetNormalPadding(FMargin(0.0f));
		TransparentStyle.SetPressedPadding(FMargin(0.0f));
		EnterButton->SetStyle(TransparentStyle);
		EnterButton->SetCursor(EMouseCursor::Hand);
	}
	EnterButton->OnClicked.AddDynamic(this, &USanctumLoadingScreen::HandleEnterClicked);
	EnterButton->SetVisibility(ESlateVisibility::Hidden);
	if (UOverlaySlot* S = BottomContentOverlay->AddChildToOverlay(EnterButton))
	{
		S->SetHorizontalAlignment(HAlign_Right);
		S->SetVerticalAlignment(VAlign_Center);
	}

	EnterBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("EnterBorder"));
	EnterBorder->SetBrush(ERUI::HairlineBoxBrush(FLinearColor(0.95f, 0.95f, 0.92f, 0.45f)));
	EnterBorder->SetPadding(FMargin(22.0f, 10.0f));
	EnterBorder->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	EnterButton->SetContent(EnterBorder);

	UHorizontalBox* EnterRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("EnterRow"));
	EnterRow->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	EnterBorder->SetContent(EnterRow);

	EnterText = ERUI::MakeText(this, INVTEXT("接入"), EERTypeScale::Body,
		FLinearColor(0.96f, 0.96f, 0.94f, 1.0f), false);
	EnterText->SetFont(ERUI::FontBold(21, 220));
	if (UHorizontalBoxSlot* S = EnterRow->AddChildToHorizontalBox(EnterText))
	{
		S->SetVerticalAlignment(VAlign_Center);
	}

	EnterArrowText = ERUI::MakeText(this, INVTEXT("→"), EERTypeScale::Body,
		FLinearColor(0.96f, 0.96f, 0.94f, 1.0f), false);
	EnterArrowText->SetFont(ERUI::FontBold(20, 0));
	if (UHorizontalBoxSlot* S = EnterRow->AddChildToHorizontalBox(EnterArrowText))
	{
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(10.0f, 0.0f, 0.0f, 0.0f));
	}

	ApplyMuralTexture();
}

void USanctumLoadingScreen::ApplyMuralTexture()
{
	if (SelectedMuralPath.IsEmpty())
	{
		SelectedMuralPath = ER::Sanctum::Murals::PickRandomPath();
	}
	UTexture2D* Tex = ER::Sanctum::Murals::LoadMural(*SelectedMuralPath);
	BoundMuralTexture = Tex;

	if (MuralImage && Tex)
	{
		const FIntPoint Dim = ER::Sanctum::Murals::GetMuralDimensions(Tex);
		FSlateBrush Brush;
		Brush.SetResourceObject(Tex);
		Brush.DrawAs = ESlateBrushDrawType::Image;
		Brush.ImageSize = FVector2D(
			FMath::Max(1.0f, static_cast<float>(Dim.X)),
			FMath::Max(1.0f, static_cast<float>(Dim.Y)));
		Brush.TintColor = FSlateColor(FLinearColor::White);
		MuralImage->SetBrush(Brush);
	}
}

void USanctumLoadingScreen::NativeConstruct()
{
	Super::NativeConstruct();
	if (!bBuilt)
	{
		bBuilt = true;
		BuildLayout();
	}
	ApplyMuralTexture();
	UpdateVisualPose(0.0f, GetCachedGeometry());
	if (!bTransit)
	{
		TakeOverTransitScreen();
		if (bWaitForGrass)
		{
			ApplyGrassBoost();
		}
		PollReadiness();
	}
}

void USanctumLoadingScreen::NativeDestruct()
{
	RestoreGrassBoost();
	if (GSanctumTransitScreen.Get() == this)
	{
		GSanctumTransitScreen.Reset();
	}
	Super::NativeDestruct();
}

void USanctumLoadingScreen::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!bTransit)
	{
		return;
	}
	const float ClampedDt = FMath::Clamp(InDeltaTime, 0.0f, 0.05f);
	LiveTime += ClampedDt;
	UpdateVisualPose(ClampedDt, MyGeometry);
	if (LiveTime >= 12.0f)
	{
		RemoveFromParent();
	}
}

void USanctumLoadingScreen::TickLoading(float DeltaSeconds)
{
	if (bTransit)
	{
		return;
	}

	if (bDismissing)
	{
		FadeAlpha -= DeltaSeconds / 0.45f;
		if (FadeAlpha <= 0.0f)
		{
			FadeAlpha = 0.0f;
			SetRenderOpacity(0.0f);
			RemoveFromParent();
			return;
		}
		SetRenderOpacity(FadeAlpha);
		return;
	}

	const float ClampedDt = FMath::Clamp(DeltaSeconds, 0.0f, 0.05f);
	LiveTime += ClampedDt;
	BreathTime += ClampedDt;

	if (!bReady)
	{
		PollAccum += ClampedDt;
		if (PollAccum >= 0.15f)
		{
			PollAccum = 0.0f;
			PollReadiness();
		}
	}

	if (bReady && !bEnterRevealed)
	{
		RevealEnterButton();
	}

	UpdateVisualPose(ClampedDt, GetCachedGeometry());
}

void USanctumLoadingScreen::ApplyGrassBoost()
{
	if (bTransit || !bWaitForGrass)
	{
		return;
	}
	if (!bGrassPrioritized)
	{
		if (UWorld* World = GetWorld())
		{
			if (ULandscapeSubsystem* LandscapeSys = World->GetSubsystem<ULandscapeSubsystem>())
			{
				LandscapeSys->PrioritizeGrassCreation(true);
				bGrassPrioritized = true;
			}
		}
	}
	if (!bGrassBoosted)
	{
		CVarMaxCreate = IConsoleManager::Get().FindConsoleVariable(TEXT("grass.MaxCreatePerFrame"));
		if (CVarMaxCreate)
		{
			const int32 CurrentVal = CVarMaxCreate->GetInt();
			SavedMaxCreate = (CurrentVal > 0 && CurrentVal != 4) ? CurrentVal : 1;
			CVarMaxCreate->Set(4, ECVF_SetByCode);
		}
		bGrassBoosted = true;
	}
}

void USanctumLoadingScreen::RestoreGrassBoost()
{
	if (!bGrassBoosted)
	{
		return;
	}
	if (CVarMaxCreate)
	{
		CVarMaxCreate->Set(SavedMaxCreate, ECVF_SetByCode);
		CVarMaxCreate = nullptr;
	}
	if (bGrassPrioritized)
	{
		if (UWorld* World = GetWorld())
		{
			if (ULandscapeSubsystem* LandscapeSys = World->GetSubsystem<ULandscapeSubsystem>())
			{
				LandscapeSys->PrioritizeGrassCreation(false);
			}
		}
		bGrassPrioritized = false;
	}
	bGrassBoosted = false;
}

int32 USanctumLoadingScreen::CountGrassInstances(bool& bOutAnyLandscape) const
{
	bOutAnyLandscape = false;
	int32 Total = 0;
	UWorld* World = GetWorld();
	if (!World)
	{
		return 0;
	}

	FVector CamPos = FVector::ZeroVector;
	bool bHasCam = false;
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		if (PC->PlayerCameraManager)
		{
			CamPos = PC->PlayerCameraManager->GetCameraLocation();
			bHasCam = true;
		}
		else if (APawn* Pawn = PC->GetPawn())
		{
			CamPos = Pawn->GetActorLocation();
			bHasCam = true;
		}
	}
	constexpr float VisibleRadiusSq = 8000.0f * 8000.0f;

	for (TActorIterator<ALandscapeProxy> It(World); It; ++It)
	{
		bOutAnyLandscape = true;
		TArray<UGrassInstancedStaticMeshComponent*> GrassComps;
		It->GetComponents<UGrassInstancedStaticMeshComponent>(GrassComps);
		for (const UGrassInstancedStaticMeshComponent* G : GrassComps)
		{
			if (!G)
			{
				continue;
			}
			if (bHasCam && FVector::DistSquared(G->Bounds.Origin, CamPos) > VisibleRadiusSq)
			{
				continue;
			}
			Total += G->GetNumRenderInstances();
		}
	}
	return Total;
}

void USanctumLoadingScreen::PollReadiness()
{
	const int32 Wanting = IStreamingManager::Get().GetNumWantingResources();
	if (Wanting <= 0)
	{
		bStreamDone = true;
	}

	bool bGrassDone = true;
	if (bWaitForGrass)
	{
		bool bAnyLandscape = false;
		const int32 Grass = CountGrassInstances(bAnyLandscape);
		if (Grass == LastGrassInstances)
		{
			++StablePolls;
		}
		else
		{
			StablePolls = 0;
			LastGrassInstances = Grass;
		}

		if (!bAnyLandscape)
		{
			bGrassDone = true;
		}
		else if (Grass > 0)
		{
			bGrassDone = (StablePolls >= 4);
		}
		else
		{
			bGrassDone = (StablePolls >= 4) && (LiveTime >= 6.0f);
		}
	}

	const bool bTimeout = (LiveTime >= ForceReadySeconds);
	if (bTimeout && !bTimeoutLogged)
	{
		bTimeoutLogged = true;
		UE_LOG(LogERWFC, Log, TEXT("[SanctumLoading] Readiness force-fired after %.0fs (stream=%d wanting=%d grass=%d)"),
			ForceReadySeconds, static_cast<int32>(bStreamDone), Wanting, LastGrassInstances);
	}

	const bool bEnvReady = bWaitForGrass ? ((bStreamDone && bGrassDone) || bTimeout) : (bStreamDone || bTimeout);
	bReady = (LiveTime >= MinDwellSeconds) && bEnvReady;
	if (bReady && StatusText)
	{
		StatusText->SetText(INVTEXT("已就绪"));
	}
}

void USanctumLoadingScreen::RevealEnterButton()
{
	if (bEnterRevealed || !EnterButton)
	{
		return;
	}
	bEnterRevealed = true;
	EnterRevealAlpha = 0.0f;
	BreathTime = 0.0f;
	HoverSpring.SnapTo(0.0f);
	EnterButton->SetVisibility(ESlateVisibility::Visible);
	EnterButton->SetRenderOpacity(0.0f);
}

void USanctumLoadingScreen::UpdateVisualPose(float DeltaSeconds, const FGeometry& MyGeometry)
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

	if (!LastAppliedViewSize.Equals(ViewSize, 0.5f))
	{
		LastAppliedViewSize = ViewSize;
		const float TargetFrac = FMath::Clamp(0.5f * (1.0f - (ViewSize.X / 2.39f) / FMath::Max(1.0f, ViewSize.Y)), 0.135f, 0.22f);
		const float BarH = ViewSize.Y * TargetFrac;

		if (TopLetterboxBar)
		{
			if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(TopLetterboxBar->Slot))
			{
				S->SetOffsets(FMargin(0.0f, 0.0f, 0.0f, BarH));
			}
		}
		if (BottomLetterboxBar)
		{
			if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(BottomLetterboxBar->Slot))
			{
				S->SetOffsets(FMargin(0.0f, 0.0f, 0.0f, BarH));
			}
		}
		if (MuralScaleBox)
		{
			if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(MuralScaleBox->Slot))
			{
				S->SetOffsets(FMargin(0.0f, BarH, 0.0f, BarH));
			}
		}
	}

	if (LogoImage)
	{
		LogoImage->SetRenderTransformAngle(FMath::Fmod(LiveTime * 54.0f, 360.0f));
	}

	if (bEnterRevealed && EnterButton)
	{
		if (EnterRevealAlpha < 1.0f)
		{
			EnterRevealAlpha = FMath::Min(1.0f, EnterRevealAlpha + DeltaSeconds / 0.35f);
		}

		const bool bHovered = EnterButton->IsHovered();
		HoverSpring.SetTarget(bHovered ? 1.0f : 0.0f);
		const float HoverAlpha = HoverSpring.Tick(DeltaSeconds);
		const float Pulse01 = ERMotion::SolemnPulse(BreathTime, 2.0f);
		const float BreathingOpacity = FMath::Lerp(0.28f, 1.00f, Pulse01);
		const float ButtonOpacity = FMath::Lerp(BreathingOpacity, 1.0f, HoverAlpha) * EnterRevealAlpha;
		EnterButton->SetRenderOpacity(ButtonOpacity);

		const UERUITheme* T = ERUI::Theme();
		const FLinearColor RestCol(0.96f, 0.96f, 0.94f, 1.0f);
		const FLinearColor AccentCol = T ? T->Accent : FLinearColor(0.96f, 0.56f, 0.04f, 1.0f);
		const FLinearColor ActiveCol = FMath::Lerp(RestCol, AccentCol, HoverAlpha * 0.85f);

		if (EnterBorder)
		{
			const FLinearColor FrameTint = FMath::Lerp(
				FLinearColor(0.95f, 0.95f, 0.92f, 0.42f + 0.35f * Pulse01),
				AccentCol,
				HoverAlpha);
			if (!bEnterBorderBrushInit)
			{
				EnterBorder->SetBrush(ERUI::HairlineBoxBrush(FLinearColor::White));
				bEnterBorderBrushInit = true;
			}
			EnterBorder->SetBrushColor(FrameTint);
		}
		if (EnterText)
		{
			EnterText->SetColorAndOpacity(FSlateColor(ActiveCol));
		}
		if (EnterArrowText)
		{
			EnterArrowText->SetColorAndOpacity(FSlateColor(ActiveCol));
			EnterArrowText->SetRenderTranslation(FVector2D(HoverAlpha * 5.0f, 0.0f));
		}
	}
}

void USanctumLoadingScreen::HandleEnterClicked()
{
	if (!bReady || bDismissing)
	{
		return;
	}
	RestoreGrassBoost();
	bDismissing = true;
	FadeAlpha = 1.0f;
	if (EnterButton)
	{
		EnterButton->SetIsEnabled(false);
	}
}
