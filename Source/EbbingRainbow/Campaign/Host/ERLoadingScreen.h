#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/Motion/ERUIMotion.h"
#include "ERLoadingScreen.generated.h"

class IConsoleVariable;
class UBorder;
class UButton;
class UCanvasPanel;
class UHorizontalBox;
class UImage;
class UScaleBox;
class UTextBlock;
class UTexture2D;

/**
 * 统一三层过渡与加载确认屏（无 Legacy 依赖）：
 * - 2.39:1 上下电影黑条，中景铺满无拉伸随机壁画（超界裁剪）；
 * - 底部黑条中央显示旋转 IRIS 徽标与「加载中」状态；
 * - 流送（以及 Nature 关卡地形草皮）就绪后，底部黑条右下角显现「接入 →」按钮。
 */
UCLASS()
class EBBINGRAINBOW_API USanctumLoadingScreen : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetupTransit();
	void SetupLoading(bool bInWaitForGrass = false);
	void TickLoading(float DeltaSeconds);

	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	void BuildLayout();
	void ApplyMuralTexture();
	void TakeOverTransitScreen();
	void ApplyGrassBoost();
	void RestoreGrassBoost();
	int32 CountGrassInstances(bool& bOutAnyLandscape) const;
	void PollReadiness();
	void RevealEnterButton();
	void UpdateVisualPose(float DeltaSeconds, const FGeometry& MyGeometry);

	UFUNCTION()
	void HandleEnterClicked();

	bool bTransit = false;
	bool bWaitForGrass = false;
	bool bBuilt = false;
	bool bDismissing = false;
	bool bReady = false;
	bool bStreamDone = false;
	bool bTimeoutLogged = false;
	bool bEnterRevealed = false;
	bool bGrassBoosted = false;
	bool bGrassPrioritized = false;

	float LiveTime = 0.0f;
	float PollAccum = 0.0f;
	float FadeAlpha = 1.0f;
	float EnterRevealAlpha = 0.0f;
	float BreathTime = 0.0f;
	float MinDwellSeconds = 1.4f;
	float ForceReadySeconds = 6.0f;

	int32 StablePolls = 0;
	int32 LastGrassInstances = -1;
	int32 SavedMaxCreate = 0;
	IConsoleVariable* CVarMaxCreate = nullptr;
	FERFloatSpring HoverSpring = FERFloatSpring::Tactile(0.0f);
	FVector2D LastAppliedViewSize = FVector2D::ZeroVector;
	bool bEnterBorderBrushInit = false;
	FString SelectedMuralPath;

	UPROPERTY(Transient) TObjectPtr<UCanvasPanel> RootCanvas;
	UPROPERTY(Transient) TObjectPtr<UScaleBox> MuralScaleBox;
	UPROPERTY(Transient) TObjectPtr<UImage> MuralImage;
	UPROPERTY(Transient) TObjectPtr<UBorder> TopLetterboxBar;
	UPROPERTY(Transient) TObjectPtr<UImage> TopHairline;
	UPROPERTY(Transient) TObjectPtr<UBorder> BottomLetterboxBar;
	UPROPERTY(Transient) TObjectPtr<UImage> BottomHairline;
	UPROPERTY(Transient) TObjectPtr<UHorizontalBox> StatusRow;
	UPROPERTY(Transient) TObjectPtr<UImage> LogoImage;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> StatusText;
	UPROPERTY(Transient) TObjectPtr<UButton> EnterButton;
	UPROPERTY(Transient) TObjectPtr<UBorder> EnterBorder;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> EnterText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> EnterArrowText;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> BoundMuralTexture;
};
