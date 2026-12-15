#include "Sanctum/SanctumLoadingScreen.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "ContentStreaming.h"
#include "Core/ERLog.h"
#include "Engine/Texture2D.h"
#include "UI/Common/ERUIStatics.h"
#include "UI/Common/ERUITheme.h"

namespace
{
	constexpr TCHAR SanctumIrisLogoPath[] = TEXT("/Game/UI/Textures/T_UI_IrisWhiteLogo.T_UI_IrisWhiteLogo");
	static TWeakObjectPtr<USanctumLoadingScreen> GSanctumTransitScreen;
}

void USanctumLoadingScreen::SetupTransit()
{
	bTransit = true;
	GSanctumTransitScreen = this;
}

void USanctumLoadingScreen::SetupLoading()
{
	bTransit = false;
	ForceReadySeconds = 6.0f;
	TakeOverTransitScreen();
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

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Root;

	UImage* Scrim = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Scrim"));
	Scrim->SetBrush(ERUI::WhiteBrush());
	Scrim->SetColorAndOpacity(FLinearColor(T->PureInk.R, T->PureInk.G, T->PureInk.B, 1.0f));
	Scrim->SetVisibility(ESlateVisibility::Visible);
	if (UCanvasPanelSlot* S = Root->AddChildToCanvas(Scrim))
	{
		S->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		S->SetOffsets(FMargin(0.0f));
	}

	UVerticalBox* CenterCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("CenterCol"));
	if (UCanvasPanelSlot* S = Root->AddChildToCanvas(CenterCol))
	{
		S->SetAnchors(FAnchors(0.5f, 0.5f));
		S->SetAlignment(FVector2D(0.5f, 0.5f));
		S->SetPosition(FVector2D::ZeroVector);
		S->SetAutoSize(true);
	}

	TitleText = ERUI::MakeText(this, INVTEXT("无天穹"), EERTypeScale::Hero, T->Bone, false);
	TitleText->SetFont(ERUI::FontBold(88, 0));
	TitleText->SetJustification(ETextJustify::Center);
	if (UVerticalBoxSlot* S = CenterCol->AddChildToVerticalBox(TitleText))
	{
		S->SetHorizontalAlignment(HAlign_Center);
	}

	if (UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, SanctumIrisLogoPath))
	{
		LogoImage = ERUI::MakeLogoImage(this, Tex, 56.0f);
	}
	if (LogoImage)
	{
		if (UVerticalBoxSlot* S = CenterCol->AddChildToVerticalBox(LogoImage))
		{
			S->SetHorizontalAlignment(HAlign_Center);
			S->SetPadding(FMargin(0.0f, 64.0f, 0.0f, 0.0f));
		}
	}

	const FText Flavor = bTransit ? INVTEXT("正在接入无天穹……") : INVTEXT("正在构筑封闭箱庭……");
	FlavorText = ERUI::MakeText(this, Flavor, EERTypeScale::Caption, T->BoneSecondary, false);
	FlavorText->SetFont(ERUI::FontRegular(16, 40));
	FlavorText->SetJustification(ETextJustify::Center);
	if (UVerticalBoxSlot* S = CenterCol->AddChildToVerticalBox(FlavorText))
	{
		S->SetHorizontalAlignment(HAlign_Center);
		S->SetPadding(FMargin(0.0f, 48.0f, 0.0f, 0.0f));
	}

	EnterButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("EnterButton"));
	FButtonStyle BtnStyle;
	BtnStyle.SetNormal(ERUI::TransparentBrush());
	BtnStyle.SetHovered(ERUI::TransparentBrush());
	BtnStyle.SetPressed(ERUI::TransparentBrush());
	BtnStyle.SetDisabled(ERUI::TransparentBrush());
	BtnStyle.SetNormalPadding(FMargin(0.0f));
	BtnStyle.SetPressedPadding(FMargin(0.0f));
	EnterButton->SetStyle(BtnStyle);
	EnterButton->SetCursor(EMouseCursor::Hand);
	EnterButton->OnClicked.AddDynamic(this, &USanctumLoadingScreen::HandleEnterClicked);

	EnterBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("EnterBorder"));
	EnterBorder->SetBrush(ERUI::RoundedBrush(0.0f, FLinearColor::Transparent, 1.0f,
		FLinearColor(T->Bone.R, T->Bone.G, T->Bone.B, 0.55f)));
	EnterBorder->SetBrushColor(FLinearColor::White);
	EnterBorder->SetPadding(FMargin(36.0f, 13.0f));

	EnterText = ERUI::MakeText(this, INVTEXT("进入圣殿"), EERTypeScale::Body, T->Bone, false);
	EnterText->SetFont(ERUI::FontBold(16, 140));
	EnterBorder->SetContent(EnterText);
	EnterButton->SetContent(EnterBorder);

	EnterButton->SetVisibility(ESlateVisibility::Hidden);
	if (UVerticalBoxSlot* S = CenterCol->AddChildToVerticalBox(EnterButton))
	{
		S->SetHorizontalAlignment(HAlign_Center);
		S->SetPadding(FMargin(0.0f, 88.0f, 0.0f, 0.0f));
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
	if (!bTransit)
	{
		TakeOverTransitScreen();
		PollReadiness();
	}
}

void USanctumLoadingScreen::NativeDestruct()
{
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
	LiveTime += InDeltaTime;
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

	LiveTime += DeltaSeconds;
	if (!bReady)
	{
		PollAccum += DeltaSeconds;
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

	if (bEnterRevealed && EnterButton)
	{
		if (EnterRevealAlpha < 1.0f)
		{
			EnterRevealAlpha = FMath::Min(1.0f, EnterRevealAlpha + DeltaSeconds / 0.35f);
			EnterButton->SetRenderOpacity(EnterRevealAlpha);
		}
		TickEnterButtonVisual();
	}
}

void USanctumLoadingScreen::PollReadiness()
{
	const int32 Wanting = IStreamingManager::Get().GetNumWantingResources();
	if (Wanting <= 0)
	{
		bStreamDone = true;
	}

	const bool bTimeout = (LiveTime >= ForceReadySeconds);
	if (bTimeout && !bTimeoutLogged)
	{
		bTimeoutLogged = true;
		UE_LOG(LogERWFC, Log, TEXT("[SanctumLoading] Readiness force-fired after %.0fs (stream=%d wanting=%d)"),
			ForceReadySeconds, (int32)bStreamDone, Wanting);
	}

	bReady = (LiveTime >= MinDwellSeconds) && (bStreamDone || bTimeout);
	if (bReady && FlavorText)
	{
		FlavorText->SetText(INVTEXT("封闭箱庭已就绪"));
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
	EnterButton->SetVisibility(ESlateVisibility::Visible);
	EnterButton->SetRenderOpacity(0.0f);
}

void USanctumLoadingScreen::TickEnterButtonVisual()
{
	if (!EnterButton || !EnterBorder || !EnterText)
	{
		return;
	}
	const bool bHovered = EnterButton->IsHovered();
	const bool bPressed = EnterButton->IsPressed();
	if (bHovered == bBtnHovered && bPressed == bBtnPressed)
	{
		return;
	}
	bBtnHovered = bHovered;
	bBtnPressed = bPressed;

	const UERUITheme* T = ERUI::Theme();
	if (!T)
	{
		return;
	}
	if (bHovered)
	{
		const float Dim = bPressed ? 0.82f : 1.0f;
		EnterBorder->SetBrush(ERUI::RoundedBrush(0.0f,
			FLinearColor(T->Bone.R * Dim, T->Bone.G * Dim, T->Bone.B * Dim, 1.0f), 1.0f, T->Bone));
		EnterText->SetColorAndOpacity(FSlateColor(T->PureInk));
	}
	else
	{
		EnterBorder->SetBrush(ERUI::RoundedBrush(0.0f, FLinearColor::Transparent, 1.0f,
			FLinearColor(T->Bone.R, T->Bone.G, T->Bone.B, 0.55f)));
		EnterText->SetColorAndOpacity(FSlateColor(T->Bone));
	}
}

void USanctumLoadingScreen::HandleEnterClicked()
{
	if (!bReady || bDismissing)
	{
		return;
	}
	bDismissing = true;
	FadeAlpha = 1.0f;
}
