// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Widget.h"
#include "UI/Motion/ERUIMotion.h"
#include "SanctumDispatchPanel.generated.h"

class ASanctumDispatchActor;
class SSanctumVoiceWaveLeaf;
class UBorder;
class UButton;
class UCanvasPanel;
class UHorizontalBox;
class UImage;
class UOverlay;
class USizeBox;
class UTextBlock;
class UTexture2D;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSanctumDispatchEvent);

/**
 * Dynamic speech loudness waveform curve widget rendered directly in Slate.
 */
UCLASS(BlueprintType, meta = (DisplayName = "Sanctum Voice Wave"))
class EBBINGRAINBOW_API USanctumVoiceWaveWidget : public UWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sanctum|Dispatch")
	FVector2D DesiredWaveSize = FVector2D(540.0f, 86.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sanctum|Dispatch")
	FLinearColor WaveColor = FLinearColor(0.97f, 0.97f, 0.95f, 0.94f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sanctum|Dispatch")
	FLinearColor EchoColor = FLinearColor(0.96f, 0.68f, 0.24f, 0.45f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sanctum|Dispatch")
	FLinearColor RibbonColor = FLinearColor(0.95f, 0.95f, 0.92f, 0.16f);

	void SetWaveState(float InWaveTime, float InRevealAlpha);

	virtual void SynchronizeProperties() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	float CurrentWaveTime = 0.0f;
	float CurrentRevealAlpha = 1.0f;
	TSharedPtr<SSanctumVoiceWaveLeaf> MyLeaf;
};

/**
 * Cinematic letterbox HUD panel opened when interacting with ASanctumDispatchActor in Hall.
 * - Slides in 2.39:1 top/bottom black cinema bars;
 * - Centers the portrait with a live speech-loudness waveform curve overlaid near its lower edge;
 * - Displays dialogue text centered in the bottom black bar with a breathing "Depart" button aligned to its right.
 */
UCLASS(BlueprintType, Blueprintable)
class EBBINGRAINBOW_API USanctumDispatchPanel : public UUserWidget
{
	GENERATED_BODY()

public:
	USanctumDispatchPanel(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category = "Sanctum|Dispatch")
	void ConfigureFromActor(const ASanctumDispatchActor* SourceActor);

	UFUNCTION(BlueprintCallable, Category = "Sanctum|Dispatch")
	void OpenPanel();

	UFUNCTION(BlueprintCallable, Category = "Sanctum|Dispatch")
	void ClosePanel();

	UFUNCTION(BlueprintPure, Category = "Sanctum|Dispatch")
	bool IsPanelOpen() const { return bPanelOpen; }

	UFUNCTION(BlueprintPure, Category = "Sanctum|Dispatch")
	UTexture2D* GetBoundPortraitTexture() const { return BoundPortraitTexture; }

	bool HasValidLayout() const;

	UPROPERTY(BlueprintAssignable, Category = "Sanctum|Dispatch")
	FOnSanctumDispatchEvent OnDepartConfirmed;

	UPROPERTY(BlueprintAssignable, Category = "Sanctum|Dispatch")
	FOnSanctumDispatchEvent OnPanelClosed;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sanctum|Dispatch")
	FText DialogueLine = INVTEXT("准备好出发了吗？");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sanctum|Dispatch")
	FText DepartLabel = INVTEXT("出发");

	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	void BuildLayout();
	void ResolveAndApplyPortrait(UTexture2D* ExplicitTexture);
	void UpdateVisualPose(float DeltaTime, const FGeometry& MyGeometry);
	void FinishClosing();

	UFUNCTION()
	void HandleDepartClicked();

	UPROPERTY(Transient) TObjectPtr<UCanvasPanel> RootCanvas;
	UPROPERTY(Transient) TObjectPtr<UImage> BackdropScrim;
	UPROPERTY(Transient) TObjectPtr<UBorder> PortraitContainer;
	UPROPERTY(Transient) TObjectPtr<USizeBox> PortraitSizeBox;
	UPROPERTY(Transient) TObjectPtr<UOverlay> PortraitOverlay;
	UPROPERTY(Transient) TObjectPtr<UImage> PortraitImage;
	UPROPERTY(Transient) TObjectPtr<USizeBox> PortraitScrimSizeBox;
	UPROPERTY(Transient) TObjectPtr<UImage> PortraitBottomScrim;
	UPROPERTY(Transient) TObjectPtr<USizeBox> VoiceWaveSizeBox;
	UPROPERTY(Transient) TObjectPtr<USanctumVoiceWaveWidget> VoiceWaveWidget;

	UPROPERTY(Transient) TObjectPtr<UBorder> TopLetterboxBar;
	UPROPERTY(Transient) TObjectPtr<UImage> TopHairline;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> EscHintText;

	UPROPERTY(Transient) TObjectPtr<UBorder> BottomLetterboxBar;
	UPROPERTY(Transient) TObjectPtr<UImage> BottomHairline;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> DialogueTextBlock;
	UPROPERTY(Transient) TObjectPtr<UButton> DepartButton;
	UPROPERTY(Transient) TObjectPtr<UBorder> DepartButtonFrame;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> DepartLabelText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> DepartArrowText;

	UPROPERTY(Transient) TObjectPtr<UTexture2D> BoundPortraitTexture;

	bool bLayoutBuilt = false;
	bool bDelegatesBound = false;
	bool bPanelOpen = false;
	bool bClosing = false;
	bool bDepartTriggered = false;

	float OpenElapsed = 0.0f;
	float CloseElapsed = 0.0f;
	float WaveTime = 0.0f;
	float BreathTime = 0.0f;
	FERFloatSpring HoverSpring = FERFloatSpring::Tactile(0.0f);
};
