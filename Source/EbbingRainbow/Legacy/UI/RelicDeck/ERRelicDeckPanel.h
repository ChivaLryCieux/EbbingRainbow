// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Legacy/RelicDeck/RelicDeckMatch.h"
#include "ERRelicDeckPanel.generated.h"

class ARelicGoBoardActor;
class UBorder;
class UButton;
class UCanvasPanel;
class UEditableTextBox;
class UERActionButton;
class UERRelicGoBoardWidget;
class UHorizontalBox;
class UHorizontalBoxSlot;
class UImage;
class UMultiLineEditableTextBox;
class UOverlay;
class UScrollBox;
class USizeBox;
class UTextBlock;
class UVerticalBox;
class UWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnRelicDeckPanelClosed);

/**
 * 大厅「遗失协议校验台」（极简自解释 HUD）：
 *  - 支持 3D 桌台叠加模式（按 E 入座）与纯 2D 面板模式（按 L 呼出）；
 *  - 卡牌未标注前仅展示代号、纯数字能耗、分类色条与触发按钮，零多余占位/引导文字；
 *  - 右侧为紧凑悬浮选卡标注卡，点击任意手牌/意图/芯片即可分类染色并填写名称与备注。
 */
UCLASS()
class EBBINGRAINBOW_API UERRelicDeckPanel : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "ERUI|RelicDeck")
	void OpenPanel();

	UFUNCTION(BlueprintCallable, Category = "ERUI|RelicDeck")
	void OpenPanelFor3DBoard(ARelicGoBoardActor* InBoard);

	UFUNCTION(BlueprintCallable, Category = "ERUI|RelicDeck")
	void ClosePanel();

	UFUNCTION(BlueprintPure, Category = "ERUI|RelicDeck")
	bool IsPanelOpen() const { return bIsOpen; }

	UFUNCTION(BlueprintPure, Category = "ERUI|RelicDeck")
	bool Is3DBoardMode() const { return b3DBoardMode; }

	bool IsPointerOverHUD() const;

	FRelicDeckMatch& GetMatch() { return Match; }

	UPROPERTY(BlueprintAssignable, Category = "ERUI|RelicDeck")
	FOnRelicDeckPanelClosed OnPanelClosed;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	static constexpr int32 MaxPlayedHistorySlots = 12;

	struct FHandCardWidgets
	{
		TObjectPtr<UWidget> RootContainer = nullptr;
		TObjectPtr<UBorder> CardBorder = nullptr;
		TObjectPtr<UImage> CategoryBar = nullptr;
		TObjectPtr<UButton> SelectButton = nullptr;
		TObjectPtr<UTextBlock> CostText = nullptr;
		TObjectPtr<UTextBlock> CodeText = nullptr;
		TObjectPtr<UTextBlock> CustomNameText = nullptr;
		TObjectPtr<UTextBlock> CustomDescText = nullptr;
		FName BoundCodeId = NAME_None;
	};

	struct FPlayedCardWidgets
	{
		TObjectPtr<UWidget> RootContainer = nullptr;
		TObjectPtr<UBorder> CardBorder = nullptr;
		TObjectPtr<UImage> CategoryBar = nullptr;
		TObjectPtr<UButton> SelectButton = nullptr;
		TObjectPtr<UTextBlock> ActorTagText = nullptr;
		TObjectPtr<UTextBlock> CodeText = nullptr;
		TObjectPtr<UTextBlock> CustomNameText = nullptr;
		FName BoundCodeId = NAME_None;
	};

	struct FCodexChipWidgets
	{
		TObjectPtr<UButton> ChipButton = nullptr;
		TObjectPtr<UBorder> ChipBorder = nullptr;
		TObjectPtr<UImage> DotImage = nullptr;
		TObjectPtr<UTextBlock> CodeText = nullptr;
		FName CodeId = NAME_None;
	};

	void OpenPanelInternal(ARelicGoBoardActor* In3DBoard);
	void ApplyDisplayModeLayout();

	void BuildLayout();
	UWidget* BuildLeftTableColumn();
	UWidget* BuildRightInspectorColumn();
	void StyleDarkInputBox(UEditableTextBox* Box, const FText& Hint);
	void StyleDarkMultiLineInputBox(UMultiLineEditableTextBox* Box, const FText& Hint);
	void StyleCardFrameButton(UButton* Button, bool bSelected, bool bClassified, const FLinearColor& AccentCol) const;

	void SelectCode(FName CodeId, int32 PreferredHandIdx = INDEX_NONE);
	void SyncInspectorInputsFromNote();
	void RefreshAll();
	void RefreshHeaderAndStats();
	void RefreshBoardVisuals();
	void RefreshHandCards();
	void RefreshPlayedCards();
	void RefreshCardAnnotationsOnly();
	void RefreshInspectorPanel();
	void RefreshOutcomeOverlay();

	void ExecutePlayHandCard(int32 HandIdx);
	void EnqueueMatchAnimSteps();
	void SkipActiveAnimation();
	void ClearGhostPreview();
	bool IsAnimating() const { return ActiveAnimQueue.IsValidIndex(CurrentAnimStepIdx); }

	FLinearColor GetCategoryColor(ERelicGuessCategory Category) const;
	void ApplyCardVisuals(
		FName CodeId,
		bool bSelected,
		UBorder* Border,
		UImage* TopBar,
		UButton* SelectBtn,
		UTextBlock* CostTB,
		UTextBlock* CodeTB,
		UTextBlock* NameTB,
		UTextBlock* DescTB) const;

	void HandleHandSlotClicked(int32 SlotIdx);
	void HandlePlayedSlotClicked(int32 SlotIdx);
	void HandleCodexSlotClicked(int32 CodexIdx);

	UFUNCTION() void OnHandClicked0() { HandleHandSlotClicked(0); }
	UFUNCTION() void OnHandClicked1() { HandleHandSlotClicked(1); }
	UFUNCTION() void OnHandClicked2() { HandleHandSlotClicked(2); }
	UFUNCTION() void OnHandClicked3() { HandleHandSlotClicked(3); }
	UFUNCTION() void OnHandClicked4() { HandleHandSlotClicked(4); }
	UFUNCTION() void OnHandClicked5() { HandleHandSlotClicked(5); }
	UFUNCTION() void OnHandClicked6() { HandleHandSlotClicked(6); }

	UFUNCTION() void OnPlayedClicked0()  { HandlePlayedSlotClicked(0); }
	UFUNCTION() void OnPlayedClicked1()  { HandlePlayedSlotClicked(1); }
	UFUNCTION() void OnPlayedClicked2()  { HandlePlayedSlotClicked(2); }
	UFUNCTION() void OnPlayedClicked3()  { HandlePlayedSlotClicked(3); }
	UFUNCTION() void OnPlayedClicked4()  { HandlePlayedSlotClicked(4); }
	UFUNCTION() void OnPlayedClicked5()  { HandlePlayedSlotClicked(5); }
	UFUNCTION() void OnPlayedClicked6()  { HandlePlayedSlotClicked(6); }
	UFUNCTION() void OnPlayedClicked7()  { HandlePlayedSlotClicked(7); }
	UFUNCTION() void OnPlayedClicked8()  { HandlePlayedSlotClicked(8); }
	UFUNCTION() void OnPlayedClicked9()  { HandlePlayedSlotClicked(9); }
	UFUNCTION() void OnPlayedClicked10() { HandlePlayedSlotClicked(10); }
	UFUNCTION() void OnPlayedClicked11() { HandlePlayedSlotClicked(11); }

	UFUNCTION() void OnCodexClicked0() { HandleCodexSlotClicked(0); }
	UFUNCTION() void OnCodexClicked1() { HandleCodexSlotClicked(1); }
	UFUNCTION() void OnCodexClicked2() { HandleCodexSlotClicked(2); }
	UFUNCTION() void OnCodexClicked3() { HandleCodexSlotClicked(3); }
	UFUNCTION() void OnCodexClicked4() { HandleCodexSlotClicked(4); }
	UFUNCTION() void OnCodexClicked5() { HandleCodexSlotClicked(5); }
	UFUNCTION() void OnCodexClicked6() { HandleCodexSlotClicked(6); }
	UFUNCTION() void OnCodexClicked7() { HandleCodexSlotClicked(7); }
	UFUNCTION() void OnCodexClicked8() { HandleCodexSlotClicked(8); }
	UFUNCTION() void OnCodexClicked9() { HandleCodexSlotClicked(9); }
	UFUNCTION() void OnCodexClicked10() { HandleCodexSlotClicked(10); }
	UFUNCTION() void OnCodexClicked11() { HandleCodexSlotClicked(11); }

	UFUNCTION() void OnEnemyIntentClicked();
	UFUNCTION() void OnCustomNameChanged(const FText& NewText);
	UFUNCTION() void OnCustomDescChanged(const FText& NewText);

	// 布局容器指针（用于 2D / 3D 透明叠加切换与悬停穿透判定）
	UPROPERTY(Transient) TObjectPtr<UCanvasPanel> CanvasRootPanel;
	UPROPERTY(Transient) TObjectPtr<UImage> ScrimImage;
	UPROPERTY(Transient) TObjectPtr<UBorder> OuterFrameBorder;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> RootColBox;
	UPROPERTY(Transient) TObjectPtr<UBorder> TopBarBorder;
	UPROPERTY(Transient) TObjectPtr<UHorizontalBox> BodyRowBox;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> LeftColBox;
	UPROPERTY(Transient) TObjectPtr<UHorizontalBox> MiddleRowBox;
	UPROPERTY(Transient) TObjectPtr<UBorder> UsedCardsFrameBorder;
	UPROPERTY(Transient) TObjectPtr<UScrollBox> UsedCardsScrollBox;
	UPROPERTY(Transient) TObjectPtr<UOverlay> CenterOverlayBox;
	UPROPERTY(Transient) TObjectPtr<UBorder> BoardFrameBorder;
	UPROPERTY(Transient) TObjectPtr<UHorizontalBox> BottomDockRow;
	UPROPERTY(Transient) TObjectPtr<UBorder> EnergyBoxBorder;
	UPROPERTY(Transient) TObjectPtr<UBorder> DeckBoxBorder;
	UPROPERTY(Transient) TObjectPtr<UHorizontalBox> HandRowBox;
	UPROPERTY(Transient) TObjectPtr<UBorder> SideFrameBorder;

	// 合并顶栏：进度 + 敌方名 + 意图卡 + 操作按钮
	UPROPERTY(Transient) TObjectPtr<UTextBlock> HeaderProgressText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> EnemyNameText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> EnemyEchoText;
	UPROPERTY(Transient) TObjectPtr<UERActionButton> RewindButton;
	UPROPERTY(Transient) TObjectPtr<UERActionButton> ResetSeriesButton;
	UPROPERTY(Transient) TObjectPtr<UERActionButton> CloseButton;

	UPROPERTY(Transient) TObjectPtr<UBorder> EnemyIntentBorder;
	UPROPERTY(Transient) TObjectPtr<UImage> EnemyIntentBar;
	UPROPERTY(Transient) TObjectPtr<UButton> EnemyIntentButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> EnemyIntentCodeText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> EnemyIntentNameText;

	// 中部 2D 棋盘（3D 模式下折叠透出实体棋盘）+ 局末覆盖条
	UPROPERTY(Transient) TObjectPtr<UERRelicGoBoardWidget> GoBoardWidget;
	UPROPERTY(Transient) TObjectPtr<UBorder> OutcomeBanner;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> OutcomeTitleText;
	UPROPERTY(Transient) TObjectPtr<UERActionButton> OutcomePrimaryButton;
	UPROPERTY(Transient) TObjectPtr<UERActionButton> RevealArchiveButton;

	// 底部自左向右统一栏：左下角放大能量 + 牌堆 + 手牌 + 结束回合按钮
	UPROPERTY(Transient) TObjectPtr<UTextBlock> PlayerEnergyText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> PlayerEchoText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> DrawPileText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> TargetPromptText;
	UPROPERTY(Transient) TObjectPtr<UERActionButton> EndTurnButton;

	// 手牌区（7 个复用卡槽）与左栏本回合已用复盘区（12 个复用卡槽）
	TArray<FHandCardWidgets> HandSlots;
	TArray<FPlayedCardWidgets> PlayedSlots;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> EmptyHandHintText;

	// 右侧宽松记录面板
	TArray<FCodexChipWidgets> CodexChips;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> InspectorCodeText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> InspectorCostText;
	UPROPERTY(Transient) TObjectPtr<UERActionButton> CatUnclassifiedBtn;
	UPROPERTY(Transient) TObjectPtr<UERActionButton> CatPlacementBtn;
	UPROPERTY(Transient) TObjectPtr<UERActionButton> CatCaptureBtn;
	UPROPERTY(Transient) TObjectPtr<UERActionButton> CatManipulationBtn;
	UPROPERTY(Transient) TObjectPtr<UEditableTextBox> CustomNameInput;
	UPROPERTY(Transient) TObjectPtr<UMultiLineEditableTextBox> CustomDescInput;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> OfficialRevealBox;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> OfficialRevealText;

	FRelicDeckMatch Match;
	FName SelectedCodeId = NAME_None;
	int32 SelectedHandIndex = INDEX_NONE;
	int32 PreviewPlayedRecordIndex = INDEX_NONE;
	int32 SyncedGhostPreviewIndex = INDEX_NONE;

	TWeakObjectPtr<ARelicGoBoardActor> LinkedBoardActor;
	bool b3DBoardMode = false;
	uint32 BoardSyncRevision = 1;
	uint32 LastSyncedBoardRevision = 0;
	bool bNext3DSyncAnimate = false;

	TArray<FRelicBoardAnimStep> ActiveAnimQueue;
	int32 CurrentAnimStepIdx = 0;
	float AnimStepElapsed = 0.0f;

	bool bBuilt = false;
	bool bIsOpen = false;
	bool bHasStartedOnce = false;
	bool bSuppressNoteCallbacks = false;
	bool bRevealOfficialArchive = false;
};
