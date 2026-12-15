#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SanctumLoadingScreen.generated.h"

class UBorder;
class UButton;
class UImage;
class UTextBlock;

/**
 * 「无天穹」独立过渡与加载确认屏（无 Legacy 依赖）。
 * - SetupTransit(): 大厅/重开触发 OpenLevel 期间的静态墨黑过渡遮罩；
 * - SetupLoading(): 接管静态过渡屏，轮询流送就绪后淡入「进入圣殿」按钮。
 */
UCLASS()
class EBBINGRAINBOW_API USanctumLoadingScreen : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetupTransit();
	void SetupLoading();
	void TickLoading(float DeltaSeconds);

	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	void BuildLayout();
	void TakeOverTransitScreen();
	void PollReadiness();
	void RevealEnterButton();
	void TickEnterButtonVisual();

	UFUNCTION()
	void HandleEnterClicked();

	bool bTransit = false;
	bool bBuilt = false;
	bool bDismissing = false;
	bool bReady = false;
	bool bStreamDone = false;
	bool bTimeoutLogged = false;
	bool bEnterRevealed = false;
	bool bBtnHovered = false;
	bool bBtnPressed = false;

	float LiveTime = 0.0f;
	float PollAccum = 0.0f;
	float FadeAlpha = 1.0f;
	float EnterRevealAlpha = 0.0f;
	float MinDwellSeconds = 1.4f;
	float ForceReadySeconds = 6.0f;

	UPROPERTY(Transient) TObjectPtr<UTextBlock> TitleText;
	UPROPERTY(Transient) TObjectPtr<UImage> LogoImage;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> FlavorText;
	UPROPERTY(Transient) TObjectPtr<UButton> EnterButton;
	UPROPERTY(Transient) TObjectPtr<UBorder> EnterBorder;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> EnterText;
};
