// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/Hall/SanctumCharacterSelectPanel.h"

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
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Legacy/Hall/SanctumCharacterSelectActor.h"
#include "UI/Common/ERUIStatics.h"
#include "UI/Common/ERUITheme.h"

namespace
{
	const FLinearColor PanelWhite(1.0f, 1.0f, 1.0f, 1.0f);
	constexpr float StatBarWidth = 260.0f;
	constexpr float StatBarHeight = 4.0f;
}

USanctumCharacterSelectPanel::USanctumCharacterSelectPanel(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(false);
}

TSharedRef<SWidget> USanctumCharacterSelectPanel::RebuildWidget()
{
	if (!bLayoutBuilt)
	{
		bLayoutBuilt = true;
		BuildLayout();
	}
	return Super::RebuildWidget();
}

void USanctumCharacterSelectPanel::NativeConstruct()
{
	if (!bLayoutBuilt)
	{
		bLayoutBuilt = true;
		BuildLayout();
	}
	Super::NativeConstruct();

	if (!bDelegatesBound && ConfirmButton)
	{
		bDelegatesBound = true;
		ConfirmButton->OnClicked.AddDynamic(this, &USanctumCharacterSelectPanel::HandleConfirmClicked);
	}
}

void USanctumCharacterSelectPanel::NativeDestruct()
{
	bPanelOpen = false;
	bClosing = false;
	Super::NativeDestruct();
}

void USanctumCharacterSelectPanel::BuildLayout()
{
	RootCanvas = Cast<UCanvasPanel>(WidgetTree->RootWidget);
	if (!RootCanvas)
	{
		RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
		WidgetTree->RootWidget = RootCanvas;
	}
	RootCanvas->SetVisibility(ESlateVisibility::Visible);

	// 1. 全屏暗幕（压住后方大厅实景）
	BackdropScrim = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("BackdropScrim"));
	BackdropScrim->SetBrush(ERUI::WhiteBrush());
	BackdropScrim->SetColorAndOpacity(FLinearColor(0.004f, 0.005f, 0.008f, 0.82f));
	BackdropScrim->SetVisibility(ESlateVisibility::HitTestInvisible);
	{
		UCanvasPanelSlot* S = RootCanvas->AddChildToCanvas(BackdropScrim);
		S->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		S->SetOffsets(FMargin(0.0f));
	}

	// 2. 左侧人物原画：尺寸与位置由 UpdateVisualPose 按原图比例计算（不拉伸）
	PortraitImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("PortraitImage"));
	PortraitImage->SetVisibility(ESlateVisibility::HitTestInvisible);
	{
		UCanvasPanelSlot* S = RootCanvas->AddChildToCanvas(PortraitImage);
		S->SetAnchors(FAnchors(0.0f, 0.0f));
		S->SetAlignment(FVector2D(0.0f, 0.0f));
		S->SetPosition(FVector2D(0.0f, 0.0f));
		S->SetSize(FVector2D(640.0f, 640.0f));
	}

	// 3. 右侧数值 / 武器面板
	InfoColumn = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("InfoColumn"));
	InfoColumn->SetVisibility(ESlateVisibility::HitTestInvisible);
	{
		UCanvasPanelSlot* S = RootCanvas->AddChildToCanvas(InfoColumn);
		S->SetAnchors(FAnchors(0.60f, 0.0f, 0.95f, 1.0f));
		S->SetOffsets(FMargin(0.0f, 160.0f, 0.0f, 160.0f));
	}

	// 4. 上黑条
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

	UImage* TopHairline = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("TopHairline"));
	TopHairline->SetBrush(ERUI::WhiteBrush(FVector2D(1.0f, 1.0f)));
	TopHairline->SetColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.12f));
	{
		UOverlaySlot* S = TopBarOverlay->AddChildToOverlay(TopHairline);
		S->SetHorizontalAlignment(HAlign_Fill);
		S->SetVerticalAlignment(VAlign_Bottom);
	}

	EscHintText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("EscHintText"));
	EscHintText->SetFont(ERUI::FontRegular(12, 180));
	EscHintText->SetColorAndOpacity(FSlateColor(PanelWhite));
	EscHintText->SetText(INVTEXT("ESC"));
	EscHintText->SetVisibility(ESlateVisibility::HitTestInvisible);
	{
		UOverlaySlot* S = TopBarOverlay->AddChildToOverlay(EscHintText);
		S->SetHorizontalAlignment(HAlign_Right);
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(0.0f, 0.0f, 48.0f, 0.0f));
	}

	// 5. 下黑条 + 右下角确认按钮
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

	UImage* BottomHairline = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("BottomHairline"));
	BottomHairline->SetBrush(ERUI::WhiteBrush(FVector2D(1.0f, 1.0f)));
	BottomHairline->SetColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.12f));
	{
		UOverlaySlot* S = BottomBarOuter->AddChildToOverlay(BottomHairline);
		S->SetHorizontalAlignment(HAlign_Fill);
		S->SetVerticalAlignment(VAlign_Top);
	}

	ConfirmButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ConfirmButton"));
	{
		FButtonStyle TransparentStyle;
		const FSlateBrush Tr = ERUI::TransparentBrush();
		TransparentStyle.SetNormal(Tr);
		TransparentStyle.SetHovered(Tr);
		TransparentStyle.SetPressed(Tr);
		TransparentStyle.SetDisabled(Tr);
		TransparentStyle.SetNormalPadding(FMargin(0.0f));
		TransparentStyle.SetPressedPadding(FMargin(0.0f));
		ConfirmButton->SetStyle(TransparentStyle);
		ConfirmButton->SetCursor(EMouseCursor::Hand);
	}
	{
		UOverlaySlot* S = BottomBarOuter->AddChildToOverlay(ConfirmButton);
		S->SetHorizontalAlignment(HAlign_Right);
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(0.0f, 0.0f, 80.0f, 0.0f));
	}

	ConfirmButtonFrame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ConfirmButtonFrame"));
	ConfirmButtonFrame->SetBrush(ERUI::HairlineBoxBrush(FLinearColor(1.0f, 1.0f, 1.0f, 0.45f)));
	ConfirmButtonFrame->SetPadding(FMargin(26.0f, 11.0f));
	ConfirmButtonFrame->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	ConfirmButton->SetContent(ConfirmButtonFrame);

	UHorizontalBox* ConfirmRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("ConfirmRow"));
	ConfirmRow->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	ConfirmButtonFrame->SetContent(ConfirmRow);

	ConfirmLabelText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ConfirmLabelText"));
	ConfirmLabelText->SetFont(ERUI::FontBold(21, 220));
	ConfirmLabelText->SetColorAndOpacity(FSlateColor(PanelWhite));
	ConfirmLabelText->SetText(ConfirmLabel);
	{
		UHorizontalBoxSlot* S = ConfirmRow->AddChildToHorizontalBox(ConfirmLabelText);
		S->SetVerticalAlignment(VAlign_Center);
	}

	ConfirmArrowText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ConfirmArrowText"));
	ConfirmArrowText->SetFont(ERUI::FontBold(20, 0));
	ConfirmArrowText->SetColorAndOpacity(FSlateColor(PanelWhite));
	ConfirmArrowText->SetText(INVTEXT("→"));
	{
		UHorizontalBoxSlot* S = ConfirmRow->AddChildToHorizontalBox(ConfirmArrowText);
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(10.0f, 0.0f, 0.0f, 0.0f));
	}

	// 默认档案占位（打开前若未 Configure 也有可见内容）
	RebuildInfoColumn(GetDefault<ASanctumCharacterSelectActor>());
	ApplyPortrait(GetDefault<ASanctumCharacterSelectActor>()->ResolvePortraitTexture());
}

void USanctumCharacterSelectPanel::AddSectionHeader(const FText& Title)
{
	if (!InfoColumn)
	{
		return;
	}
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	Row->SetVisibility(ESlateVisibility::HitTestInvisible);
	{
		UVerticalBoxSlot* S = InfoColumn->AddChildToVerticalBox(Row);
		S->SetPadding(FMargin(0.0f, 26.0f, 0.0f, 12.0f));
	}

	UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Text->SetFont(ERUI::FontBold(14, 260));
	Text->SetColorAndOpacity(FSlateColor(PanelWhite));
	Text->SetText(Title);
	{
		UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Text);
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(0.0f, 0.0f, 16.0f, 0.0f));
	}

	UImage* Line = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	Line->SetBrush(ERUI::WhiteBrush(FVector2D(1.0f, 1.0f)));
	Line->SetColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.28f));
	{
		UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Line);
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetVerticalAlignment(VAlign_Center);
	}
}

void USanctumCharacterSelectPanel::AddStatRow(const FText& Label, const FText& Value, float Ratio)
{
	if (!InfoColumn)
	{
		return;
	}
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	Row->SetVisibility(ESlateVisibility::HitTestInvisible);
	{
		UVerticalBoxSlot* S = InfoColumn->AddChildToVerticalBox(Row);
		S->SetPadding(FMargin(0.0f, 7.0f));
	}

	USizeBox* LabelBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	LabelBox->SetWidthOverride(96.0f);
	{
		UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(LabelBox);
		S->SetVerticalAlignment(VAlign_Center);
	}
	UTextBlock* LabelText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	LabelText->SetFont(ERUI::FontRegular(19, 60));
	LabelText->SetColorAndOpacity(FSlateColor(PanelWhite));
	LabelText->SetText(Label);
	LabelBox->SetContent(LabelText);

	USizeBox* BarBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	BarBox->SetWidthOverride(StatBarWidth);
	BarBox->SetHeightOverride(StatBarHeight);
	{
		UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(BarBox);
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(8.0f, 0.0f, 20.0f, 0.0f));
	}
	UOverlay* BarOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
	BarBox->SetContent(BarOverlay);

	UImage* Track = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	Track->SetBrush(ERUI::WhiteBrush(FVector2D(1.0f, 1.0f)));
	Track->SetColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.16f));
	{
		UOverlaySlot* S = BarOverlay->AddChildToOverlay(Track);
		S->SetHorizontalAlignment(HAlign_Fill);
		S->SetVerticalAlignment(VAlign_Fill);
	}

	USizeBox* FillBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	FillBox->SetWidthOverride(FMath::Max(2.0f, StatBarWidth * FMath::Clamp(Ratio, 0.0f, 1.0f)));
	FillBox->SetHeightOverride(StatBarHeight);
	{
		UOverlaySlot* S = BarOverlay->AddChildToOverlay(FillBox);
		S->SetHorizontalAlignment(HAlign_Left);
		S->SetVerticalAlignment(VAlign_Fill);
	}
	UImage* Fill = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	Fill->SetBrush(ERUI::WhiteBrush(FVector2D(1.0f, 1.0f)));
	Fill->SetColorAndOpacity(PanelWhite);
	FillBox->SetContent(Fill);

	UTextBlock* ValueText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	ValueText->SetFont(ERUI::FontBold(22, 0));
	ValueText->SetColorAndOpacity(FSlateColor(PanelWhite));
	ValueText->SetText(Value);
	ValueText->SetJustification(ETextJustify::Right);
	{
		UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(ValueText);
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetHorizontalAlignment(HAlign_Right);
		S->SetVerticalAlignment(VAlign_Center);
	}
}

void USanctumCharacterSelectPanel::RebuildInfoColumn(const ASanctumCharacterSelectActor* SourceActor)
{
	if (!InfoColumn || !SourceActor)
	{
		return;
	}
	InfoColumn->ClearChildren();
	const FSanctumHeroProfile& H = SourceActor->GetHeroProfile();

	// 名称 / 代号
	UTextBlock* NameText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	NameText->SetFont(ERUI::FontBold(54, 40));
	NameText->SetColorAndOpacity(FSlateColor(PanelWhite));
	NameText->SetText(H.HeroName);
	InfoColumn->AddChildToVerticalBox(NameText);

	UTextBlock* TitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	TitleText->SetFont(ERUI::FontRegular(16, 300));
	TitleText->SetColorAndOpacity(FSlateColor(PanelWhite));
	TitleText->SetText(H.HeroTitle);
	{
		UVerticalBoxSlot* S = InfoColumn->AddChildToVerticalBox(TitleText);
		S->SetPadding(FMargin(2.0f, 4.0f, 0.0f, 0.0f));
	}

	// 角色数值
	AddSectionHeader(INVTEXT("属性"));
	AddStatRow(INVTEXT("生命"), FText::AsNumber(H.MaxHealth), H.MaxHealth / 200.0f);
	AddStatRow(INVTEXT("移速"), FText::AsNumber(FMath::RoundToInt(H.WalkSpeed)), H.WalkSpeed / 1200.0f);
	AddStatRow(INVTEXT("冲刺"), FText::AsNumber(FMath::RoundToInt(H.SprintSpeed)), H.SprintSpeed / 1500.0f);
	AddStatRow(INVTEXT("跳跃"), FText::AsNumber(FMath::RoundToInt(H.JumpVelocity)), H.JumpVelocity / 800.0f);

	// 默认武器
	AddSectionHeader(INVTEXT("武器"));
	{
		UTextBlock* WeaponText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		WeaponText->SetFont(ERUI::FontBold(26, 80));
		WeaponText->SetColorAndOpacity(FSlateColor(PanelWhite));
		WeaponText->SetText(H.WeaponName);
		UVerticalBoxSlot* S = InfoColumn->AddChildToVerticalBox(WeaponText);
		S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
	}
	const float RPM = H.WeaponRefireSeconds > KINDA_SMALL_NUMBER ? 60.0f / H.WeaponRefireSeconds : 0.0f;
	AddStatRow(INVTEXT("伤害"), FText::AsNumber(FMath::RoundToInt(H.WeaponDamage)), H.WeaponDamage / 60.0f);
	AddStatRow(INVTEXT("射速"), FText::AsNumber(FMath::RoundToInt(RPM)), RPM / 900.0f);
	AddStatRow(INVTEXT("弹匣"), FText::AsNumber(H.MagazineSize), H.MagazineSize / 60.0f);
	AddStatRow(INVTEXT("换弹"), FText::FromString(FString::Printf(TEXT("%.2fs"), H.ReloadSeconds)),
		1.0f - FMath::Clamp(H.ReloadSeconds / 4.0f, 0.0f, 1.0f));
}

void USanctumCharacterSelectPanel::ApplyPortrait(UTexture2D* Tex)
{
	BoundPortraitTexture = Tex;
	if (PortraitImage && Tex)
	{
		const int32 RawW = Tex->GetSizeX() > 0 ? Tex->GetSizeX() : Tex->GetImportedSize().X;
		const int32 RawH = Tex->GetSizeY() > 0 ? Tex->GetSizeY() : Tex->GetImportedSize().Y;
		FSlateBrush Brush;
		Brush.SetResourceObject(Tex);
		Brush.DrawAs = ESlateBrushDrawType::Image;
		Brush.ImageSize = FVector2D(FMath::Max(1.0f, (float)RawW), FMath::Max(1.0f, (float)RawH));
		Brush.TintColor = FSlateColor(FLinearColor::White);
		PortraitImage->SetBrush(Brush);
	}
}

void USanctumCharacterSelectPanel::ConfigureFromActor(const ASanctumCharacterSelectActor* SourceActor)
{
	if (!SourceActor)
	{
		return;
	}
	if (!bLayoutBuilt)
	{
		bLayoutBuilt = true;
		BuildLayout();
	}
	RebuildInfoColumn(SourceActor);
	PortraitScale = FMath::Max(0.1f, SourceActor->GetHeroProfile().PortraitScale);
	PortraitOffset = SourceActor->GetHeroProfile().PortraitOffset;
	ApplyPortrait(SourceActor->ResolvePortraitTexture());
}

void USanctumCharacterSelectPanel::OpenPanel()
{
	if (!bLayoutBuilt)
	{
		bLayoutBuilt = true;
		BuildLayout();
	}

	bPanelOpen = true;
	bClosing = false;
	bConfirmTriggered = false;
	OpenElapsed = 0.0f;
	CloseElapsed = 0.0f;
	BreathTime = 0.0f;
	HoverSpring.SnapTo(0.0f);

	SetVisibility(ESlateVisibility::Visible);
	if (ConfirmButton)
	{
		ConfirmButton->SetIsEnabled(true);
	}
	UpdateVisualPose(0.0f, GetCachedGeometry());
}

void USanctumCharacterSelectPanel::ClosePanel()
{
	if (!bPanelOpen && !bClosing)
	{
		return;
	}
	bPanelOpen = false;
	bClosing = true;
	CloseElapsed = 0.0f;
	SetVisibility(ESlateVisibility::HitTestInvisible);
	if (ConfirmButton)
	{
		ConfirmButton->SetIsEnabled(false);
	}
}

bool USanctumCharacterSelectPanel::HasValidLayout() const
{
	return bLayoutBuilt && RootCanvas && BackdropScrim && PortraitImage && InfoColumn
		&& TopLetterboxBar && BottomLetterboxBar && ConfirmButton;
}

void USanctumCharacterSelectPanel::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!bPanelOpen && !bClosing)
	{
		return;
	}

	const float Dt = FMath::Clamp(InDeltaTime, 0.0f, 0.05f);
	BreathTime += Dt;

	if (bClosing)
	{
		CloseElapsed += Dt;
		if (CloseElapsed >= 0.24f)
		{
			UpdateVisualPose(Dt, MyGeometry);
			FinishClosing();
			return;
		}
	}
	else
	{
		OpenElapsed += Dt;
	}
	UpdateVisualPose(Dt, MyGeometry);
}

void USanctumCharacterSelectPanel::UpdateVisualPose(float DeltaTime, const FGeometry& MyGeometry)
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
	const float OpenInfoAlpha = ERMotion::QuintOut(ERMotion::Window(OpenElapsed, 0.24f, 0.40f));
	const float CloseAlpha = bClosing ? (1.0f - ERMotion::QuartInOut(ERMotion::Window(CloseElapsed, 0.0f, 0.24f))) : 1.0f;

	const float BarProgress = OpenBarAlpha * CloseAlpha;
	const float PortraitAlpha = OpenPortraitAlpha * CloseAlpha;
	const float InfoAlpha = OpenInfoAlpha * CloseAlpha;

	// 2.39:1 电影画幅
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
		BackdropScrim->SetColorAndOpacity(FLinearColor(0.004f, 0.005f, 0.008f, 0.82f * BarProgress));
	}

	// 原画：保持原图宽高比，高度略大于画幅开口（让黑条遮挡上下边缘），宽度限制在左半屏内
	float TexAspect = 1.0f;
	if (BoundPortraitTexture)
	{
		const int32 TexW = BoundPortraitTexture->GetSizeX() > 0 ? BoundPortraitTexture->GetSizeX() : BoundPortraitTexture->GetImportedSize().X;
		const int32 TexH = BoundPortraitTexture->GetSizeY() > 0 ? BoundPortraitTexture->GetSizeY() : BoundPortraitTexture->GetImportedSize().Y;
		if (TexW > 0 && TexH > 0)
		{
			TexAspect = (float)TexW / (float)TexH;
		}
	}
	float PortraitH = ApertureH + TargetBarH * 0.8f;
	float PortraitW = PortraitH * TexAspect;
	const float MaxPortraitW = ViewSize.X * 0.56f;
	if (PortraitW > MaxPortraitW)
	{
		PortraitW = MaxPortraitW;
		PortraitH = PortraitW / FMath::Max(0.05f, TexAspect);
	}
	PortraitW *= PortraitScale;
	PortraitH *= PortraitScale;
	if (PortraitImage)
	{
		PortraitImage->SetRenderOpacity(PortraitAlpha);
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(PortraitImage->Slot))
		{
			const float X = ViewSize.X * 0.03f + FMath::Lerp(-24.0f, 0.0f, OpenPortraitAlpha);
			S->SetSize(FVector2D(PortraitW, PortraitH));
			S->SetPosition(FVector2D(X + PortraitOffset.X * ViewSize.X,
				(ViewSize.Y - PortraitH) * 0.5f + PortraitOffset.Y * ViewSize.Y));
		}
	}

	// 右侧面板在画幅开口内垂直居中
	if (InfoColumn)
	{
		InfoColumn->SetRenderOpacity(InfoAlpha);
		InfoColumn->SetRenderTranslation(FVector2D(FMath::Lerp(28.0f, 0.0f, OpenInfoAlpha), 0.0f));
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(InfoColumn->Slot))
		{
			const float Pad = TargetBarH + FMath::Max(12.0f, ApertureH * 0.04f);
			S->SetOffsets(FMargin(0.0f, Pad, 0.0f, Pad));
		}
	}
	if (EscHintText)
	{
		EscHintText->SetRenderOpacity(InfoAlpha);
	}

	// 确认按钮：呼吸 + 悬停高亮
	const bool bHovered = ConfirmButton && ConfirmButton->IsHovered();
	HoverSpring.SetTarget(bHovered ? 1.0f : 0.0f);
	const float HoverAlpha = HoverSpring.Tick(DeltaTime);
	const float Pulse01 = ERMotion::SolemnPulse(BreathTime, 2.0f);
	const float ButtonOpacity = FMath::Lerp(FMath::Lerp(0.45f, 1.0f, Pulse01), 1.0f, HoverAlpha) * InfoAlpha;

	if (ConfirmButton)
	{
		ConfirmButton->SetRenderOpacity(ButtonOpacity);
	}
	if (ConfirmButtonFrame)
	{
		ConfirmButtonFrame->SetBrush(ERUI::HairlineBoxBrush(
			FLinearColor(1.0f, 1.0f, 1.0f, FMath::Lerp(0.42f + 0.35f * Pulse01, 1.0f, HoverAlpha))));
	}
	if (ConfirmArrowText)
	{
		ConfirmArrowText->SetRenderTranslation(FVector2D(HoverAlpha * 5.0f, 0.0f));
	}
}

void USanctumCharacterSelectPanel::HandleConfirmClicked()
{
	if (bConfirmTriggered || bClosing || !bPanelOpen)
	{
		return;
	}
	bConfirmTriggered = true;
	OnSelectionConfirmed.Broadcast();
}

void USanctumCharacterSelectPanel::FinishClosing()
{
	bPanelOpen = false;
	bClosing = false;
	SetVisibility(ESlateVisibility::Collapsed);
	OnPanelClosed.Broadcast();
}
