// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/Motion/ERUIMotion.h"
#include "SanctumCharacterSelectPanel.generated.h"

class ASanctumCharacterSelectActor;
class UBorder;
class UButton;
class UCanvasPanel;
class UImage;
class UTextBlock;
class UTexture2D;
class UVerticalBox;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSanctumCharacterSelectEvent);

/**
 * 角色选择电影画幅面板（Hall 内走近角色台按 F 打开）：
 * - 2.39:1 上下黑条；
 * - 左侧人物原画（等比、不拉伸，可被黑条遮挡边缘）；
 * - 右侧白字数值面板 + 默认武器；
 * - 右下角「确认」按钮，点击后关闭面板。
 */
UCLASS(BlueprintType, Blueprintable)
class EBBINGRAINBOW_API USanctumCharacterSelectPanel : public UUserWidget
{
	GENERATED_BODY()

public:
	USanctumCharacterSelectPanel(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category = "Sanctum|CharacterSelect")
	void ConfigureFromActor(const ASanctumCharacterSelectActor* SourceActor);

	UFUNCTION(BlueprintCallable, Category = "Sanctum|CharacterSelect")
	void OpenPanel();

	UFUNCTION(BlueprintCallable, Category = "Sanctum|CharacterSelect")
	void ClosePanel();

	UFUNCTION(BlueprintPure, Category = "Sanctum|CharacterSelect")
	bool IsPanelOpen() const { return bPanelOpen; }

	bool HasValidLayout() const;

	UPROPERTY(BlueprintAssignable, Category = "Sanctum|CharacterSelect")
	FOnSanctumCharacterSelectEvent OnSelectionConfirmed;

	UPROPERTY(BlueprintAssignable, Category = "Sanctum|CharacterSelect")
	FOnSanctumCharacterSelectEvent OnPanelClosed;

	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	void BuildLayout();
	void RebuildInfoColumn(const ASanctumCharacterSelectActor* SourceActor);
	void ApplyPortrait(UTexture2D* Tex);
	void UpdateVisualPose(float DeltaTime, const FGeometry& MyGeometry);
	void FinishClosing();

	void AddSectionHeader(const FText& Title);
	void AddStatRow(const FText& Label, const FText& Value, float Ratio);

	UFUNCTION()
	void HandleConfirmClicked();

	UPROPERTY(Transient) TObjectPtr<UCanvasPanel> RootCanvas;
	UPROPERTY(Transient) TObjectPtr<UImage> BackdropScrim;
	UPROPERTY(Transient) TObjectPtr<UImage> PortraitImage;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> InfoColumn;
	UPROPERTY(Transient) TObjectPtr<UBorder> TopLetterboxBar;
	UPROPERTY(Transient) TObjectPtr<UBorder> BottomLetterboxBar;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> EscHintText;
	UPROPERTY(Transient) TObjectPtr<UButton> ConfirmButton;
	UPROPERTY(Transient) TObjectPtr<UBorder> ConfirmButtonFrame;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ConfirmLabelText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ConfirmArrowText;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> BoundPortraitTexture;

	FText ConfirmLabel = INVTEXT("确认选择");
	float PortraitScale = 1.0f;
	FVector2D PortraitOffset = FVector2D::ZeroVector;

	bool bLayoutBuilt = false;
	bool bDelegatesBound = false;
	bool bPanelOpen = false;
	bool bClosing = false;
	bool bConfirmTriggered = false;
	float OpenElapsed = 0.0f;
	float CloseElapsed = 0.0f;
	float BreathTime = 0.0f;
	FERFloatSpring HoverSpring = FERFloatSpring::Tactile(0.0f);
};
