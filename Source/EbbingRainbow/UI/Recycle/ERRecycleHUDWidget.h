// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/Motion/ERUIMotion.h"
#include "ERRecycleHUDWidget.generated.h"

class UBorder;
class UCanvasPanel;
class UERActionButton;
class UERPrismBar;
class UTextBlock;
class UVerticalBox;

/**
 * Lvl_Recycle 自解释机能 HUD (《控制：共振》纯白阴影排印 × ARC Raiders 战术仪器)：
 *  - 顶部中央：战术方位罗盘（撤离信标、扫描高价信号、敌机威胁角标、中文方位）+ 撤离防守进度条 / 锁定警报
 *  - 右上：极简大字倒计时 + 虹彩标线 + 实时入库估值与气象读数
 *  - 中央：弹簧驱动机械卡尺准星 + 声波扫描扩散波纹
 *  - 左下：玩家生命细条 + 4 格图形化无人机状态坞 + 指令渐变播报
 *  - 世界空间：撤离信标、运货无人机完整度、扫描透视信号与敌机锁定警告
 */
UCLASS()
class EBBINGRAINBOW_API UERRecycleHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void ShowMissionResult();

	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	void Build();
	void RefreshTexts(float DeltaTime);
	void PopulateResultPanel();
	void OnReturnToHallClicked();

	int32 DrawCompass(const FGeometry& Geo, FSlateWindowElementList& OutDrawElements, int32 LayerId) const;
	int32 DrawReticle(const FGeometry& Geo, FSlateWindowElementList& OutDrawElements, int32 LayerId) const;
	int32 DrawDroneDock(const FGeometry& Geo, FSlateWindowElementList& OutDrawElements, int32 LayerId) const;
	int32 DrawWorldMarkers(const FGeometry& Geo, FSlateWindowElementList& OutDrawElements, int32 LayerId) const;

	bool bBuilt = false;
	bool bResultPopulated = false;

	UPROPERTY(Transient) TObjectPtr<UCanvasPanel> RootPanel;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> TimerText;
	UPROPERTY(Transient) TObjectPtr<UERPrismBar> TopPrismBar;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> TelemetryText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> PositionHintText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> KeyHintText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ToastText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> BeaconPromptText;

	UPROPERTY(Transient) TObjectPtr<UBorder> ResultScrim;
	UPROPERTY(Transient) TObjectPtr<UCanvasPanel> ResultRoot;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ResultTitleText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ResultSummaryText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ResultEarningsText;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> ResultItemsBox;
	UPROPERTY(Transient) TObjectPtr<UERActionButton> ReturnToHallButton;

	// 弹簧与反馈状态
	FERFloatSpring ReticleFocusSpring;
	FERFloatSpring ConfirmPulseSpring;
	float ObservedCommandTime = -10.0f;
	float LastObservedHP = -1.0f;
	float HitFlashTimer = 0.0f;
	float ToastFadeTimer = 0.0f;
	FString LastToastString;
	mutable float AnimTime = 0.0f;
};
