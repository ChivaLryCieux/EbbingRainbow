// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "Legacy/RelicDeck/RelicCardTypes.h"
#include "ERRelicGoBoardWidget.generated.h"

class SERRelicGoBoardLeaf;

DECLARE_DELEGATE_OneParam(FOnRelicBoardCellClicked, FIntPoint);
DECLARE_DELEGATE_OneParam(FOnRelicBoardQuadrantClicked, int32);
DECLARE_DELEGATE(FOnRelicBoardSkipAnim);

/**
 * 棋盘叠加交互与演播视觉状态
 */
struct FRelicGoBoardOverlayState
{
	ERelicTargetMode ActiveTargetMode = ERelicTargetMode::None;
	FName ArmedCodeId = NAME_None;
	bool bCanClickBoard = false;
	bool bIsAnimating = false;
	bool bGhostPreviewActive = false;

	TSet<int32> ValidTargetCellIndices;
	TArray<FIntPoint> GhostDiffCells;
	FIntPoint EnemyIntentCell = FIntPoint(-1, -1);
	int32 EnemyIntentQuadrant = -1;

	ERelicAnimStepKind AnimStepKind = ERelicAnimStepKind::PlaceStones;
	TArray<FIntPoint> AnimHighlightCells;
	int32 AnimHighlightQuadrant = -1;
	float AnimProgress01 = 0.0f;
	FString AnimBannerText;
};

/**
 * 纯 C++ Slate GPU 绘制的 9x9 卡牌驱动围棋盘与空间化命柱控件：
 *  - 顶部绘制敌方 3 根命柱状态、底部绘制我方 3 根命柱状态、中部绘制 9x9 黑曜石棋盘与 4x4 象限分区；
 *  - 实时可视化连通块“气”数、叫吃（1 气）脉冲预警点、鼠标悬停整块高亮与敌方目标红框预告；
 *  - 支持交叉点选点、象限点选以及演播期间点击快进。
 */
UCLASS(BlueprintType, meta = (DisplayName = "ER Relic Go Board"))
class EBBINGRAINBOW_API UERRelicGoBoardWidget : public UWidget
{
	GENERATED_BODY()

public:
	void SetBoardVisualState(
		const FRelicGoBoardSnapshot& InBoard,
		const TArray<FRelicPillarState>& InPlayerPillars,
		const TArray<FRelicPillarState>& InEnemyPillars,
		const FRelicGoBoardOverlayState& InOverlay);

	void RequestRepaint();

	FOnRelicBoardCellClicked OnCellClicked;
	FOnRelicBoardQuadrantClicked OnQuadrantClicked;
	FOnRelicBoardSkipAnim OnSkipAnimClicked;

	virtual void SynchronizeProperties() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	FRelicGoBoardSnapshot CachedBoard;
	TArray<FRelicPillarState> CachedPlayerPillars;
	TArray<FRelicPillarState> CachedEnemyPillars;
	FRelicGoBoardOverlayState CachedOverlay;

	TSharedPtr<SERRelicGoBoardLeaf> MyLeaf;
};
