// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/Motion/ERUIMotion.h"
#include "ERHallHUD.generated.h"

class UBorder;
class UCanvasPanel;
class UERActionButton;
class UERCornerReticle;
class UERHallButton;
class UERPrismBar;
class UERTechDivider;
class UERTechFrame;
class UHorizontalBox;
class UImage;
class UOverlay;
class UTextBlock;
class UVerticalBox;
class UWidgetAnimation;

/**
 * 标题 / 暂停前端 UMG 控件 (WBP_HallHUD):
 *  - 全屏静谧四角光学标尺 (UERCornerReticle), 92%+ 空间留给日光建筑圣殿
 *  - 左上《控制:共振》式巨型粗体标题碑: 「虹不我与」48pt 粗体 + 窄光谱虹彩条 + 极小 Linux Biolinum 遥测副标
 *  - 左部标题下方纵向四机能切角主控按钮: [01 兵团整备] [02 银河委托] [03 银河局势] [04 设置]
 *  - 错峰建筑展开 + 英文副标译码 + Esc/空白切观景模式
 *
 * 现在同时服务 Hall 大厅与核心关卡 Cosmos：控件本身不依赖任何战役/存档系统，
 * 标题菜单动作由宿主通过下方回调注入（Hall 绑定旧战役存档流转，Cosmos 绑定层入口）。
 */
UCLASS(BlueprintType, Blueprintable)
class EBBINGRAINBOW_API UERHallHUD : public UUserWidget
{
	GENERATED_BODY()

public:
	/** One entry of the host-supplied load-game list. */
	struct FERFrontEndLoadSlot
	{
		FString Label;
		int32 SlotIndex = INDEX_NONE;
	};

	/** First-person resource readout supplied by the host. */
	struct FERFrontEndResourceReadout
	{
		FString OxygenText;
		FString PowerText;
		FString CoinsText;
		bool bOxygenLow = false;
		bool bPowerLow = false;
	};

#if !UE_BUILD_SHIPPING
	/** Host-injected debug button shown in the Esc pause screen (non-Shipping only). */
	struct FERFrontEndDebugAction
	{
		FName Id;
		TFunction<FText()> LabelProvider;
		TFunction<bool()> ActiveProvider;
		TFunction<void()> Action;
	};
#endif

	// ---- Host-injected title-menu behaviour (bind after CreateWidget) ----
	/** Whether "继续游戏" is enabled. Unbound -> enabled (layer front-ends). */
	TFunction<bool()> CanContinueProvider;
	/** Save notice text shown in the top-right corner. Unbound -> hidden. */
	TFunction<FText()> SaveNoticeProvider;
	/** Fills the load-game drawer. Unbound -> empty list. */
	TFunction<void(TArray<FERFrontEndLoadSlot>&)> LoadSlotsProvider;
	/** "继续游戏" / "开始新游戏" actions; return false to show the failure status. */
	TFunction<bool()> ContinueAction;
	TFunction<bool()> NewGameAction;
	/** Loads one checkpoint; return false to show the failure status. */
	TFunction<bool(int32)> LoadSlotAction;
	/** First-person resource readout (Hall only). Unbound -> panel stays empty. */
	TFunction<void(FERFrontEndResourceReadout&)> ResourceTextProvider;
	/** Broadcast after a successful title-menu action so the host can show the gameplay HUD. */
	FSimpleMulticastDelegate OnEnterRequested;
	/** "设置" action. */
	FSimpleMulticastDelegate OnSettingsRequested;
	/** Legacy debug route-map entry. */
	FSimpleMulticastDelegate OnLaunchRouteRequested;

	/**
	 * 关卡前端模式 (Cosmos): 「继续游戏」与「开始新游戏」含义相同，都只触发 OnEnterRequested；
	 * 「读取存档」「设置」在关卡内没有意义，折叠隐藏。退出游戏保留。
	 */
	void SetLayerFrontEndMode(bool bEnabled);
	bool IsLayerFrontEndMode() const { return bLayerFrontEndMode; }

	/** 空设置界面：Cosmos 标题/暂停前端里「设置」按钮打开的内置占位面板（暂无设置项）。 */
	void OpenSettingsPanel();
	void CloseSettingsPanel();
	bool IsSettingsPanelOpen() const;

	/** 刷新标题菜单与存档提示 (宿主收到外部状态变化后调用)。 */
	void RefreshFrontEndState();

#if !UE_BUILD_SHIPPING
	/** 配置并控制 Esc 暂停界面的调试功能面板（仅非 Shipping 构建）。 */
	void SetDebugActions(TArray<FERFrontEndDebugAction> InActions);
	void SetDebugPanelVisible(bool bVisible);
	bool IsDebugPanelVisible() const;
	void RefreshDebugActions();
	bool ClickDebugAction(FName ActionId);
#endif

	/** 与点击标题菜单「继续游戏」「开始新游戏」完全一致，供自动化烟测使用。 */
	void ClickContinueEntry() { HandlePersonnelClicked(); }
	void ClickNewGameEntry() { HandleRoutesClicked(); }
	void ClickSettingsEntry() { HandleSettingsClicked(); }

	UFUNCTION(BlueprintCallable, Category = "ERUI|Hall")
	void ToggleZenMode();

	UFUNCTION(BlueprintCallable, Category = "ERUI|Hall")
	void SetZenMode(bool bInZenMode);

	UFUNCTION(BlueprintPure, Category = "ERUI|Hall")
	bool IsZenMode() const { return bZenMode; }

	/** 标题菜单模式: 显示「虹不我与」标题与继续/新游戏/读档/设置/退出五按钮 */
	UFUNCTION(BlueprintCallable, Category = "ERUI|Hall")
	void ShowTitleMenu();

	/** 面板模态打开期间临时隐藏标题菜单, 防止空透明区域误触底层菜单按钮 */
	UFUNCTION(BlueprintCallable, Category = "ERUI|Hall")
	void SetTitleMenuHidden(bool bHidden);

	/** 第一人称备战模式: 隐藏标题菜单, 显示准星; 控制台接近后另显 E 交互提示 */
	UFUNCTION(BlueprintCallable, Category = "ERUI|Hall")
	void EnterFirstPersonMode();

	UFUNCTION(BlueprintPure, Category = "ERUI|Hall")
	bool IsFirstPersonMode() const { return bFirstPersonMode; }

	/** 第一人称控制台交互提示 */
	UFUNCTION(BlueprintCallable, Category = "ERUI|Hall")
	void SetInteractionPromptVisible(bool bVisible, const FText& PromptText = FText::GetEmpty());

	/** 推镜接入 3D 场景化终端时隐藏第一人称准星、底部提示与左上角资源面板 */
	UFUNCTION(BlueprintCallable, Category = "ERUI|Hall")
	void SetDiegeticFocusMode(bool bFocused);

	/** 兼容旧入口: 航线图已不再是Hall主流程, 保留给调试/旧蓝图调用 */
	UFUNCTION(BlueprintCallable, Category = "ERUI|Hall")
	void LaunchRouteMap();

	// ---- 可调参数 ----

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ERUI|Hall")
	FName RouteLevelName = FName(TEXT("/Game/Battle/Maps/Lvl_Route"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ERUI|Hall")
	FString RouteLevelOptions = TEXT("game=/Script/EbbingRainbow.RouteGameMode");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ERUI|Hall")
	FText ZenHintMessage = INVTEXT("观景模式 · 点击任意位置或按 ESC 返回");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ERUI|Motion")
	bool bEnableEntranceAnimation = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ERUI|Motion")
	float EntranceDuration = 0.85f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ERUI|Motion")
	float EntranceOffsetY = 24.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ERUI|Preview")
	bool bPreviewZenMode = false;

	UFUNCTION(BlueprintImplementableEvent, Category = "ERUI|Hall", meta = (DisplayName = "On Personnel Clicked"))
	void BP_OnPersonnelClicked();

	UFUNCTION(BlueprintImplementableEvent, Category = "ERUI|Hall", meta = (DisplayName = "On Routes Clicked"))
	void BP_OnRoutesClicked();

	UFUNCTION(BlueprintImplementableEvent, Category = "ERUI|Hall", meta = (DisplayName = "On Zen Mode Changed"))
	void BP_OnZenModeChanged(bool bIsZen);

	void SetMenuStatus(const FText& Message, bool bError = false);
	void RefreshTitleMenuState();
	void RefreshCampaignSaveNotice();

	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	UFUNCTION() void HandlePersonnelClicked();
	UFUNCTION() void HandleRoutesClicked();
	UFUNCTION() void HandleSituationClicked();
	UFUNCTION() void HandleSettingsClicked();
	UFUNCTION() void HandleQuitClicked();
	void HandleLoadSlotClicked(int32 SlotIndex);
	void EnterFirstPersonFromMenu();
	void ShowLoadMenu();
	void HideLoadMenu();
	void RebuildLoadSlotList();
	void ApplyLayerFrontEndMode();

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UCanvasPanel> RootCanvas;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> DashboardContainer;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UERCornerReticle> CornerReticle;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> MastheadContainer;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UERTechFrame> MastheadFrame;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UERPrismBar> MastheadPrism;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> MastheadTagText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> MastheadTitleText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UERTechDivider> MastheadDivider;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> MastheadMetaText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UHorizontalBox> DockBox;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UVerticalBox> NavBox;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UERHallButton> PersonnelButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UERHallButton> RoutesButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UERHallButton> SituationButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UERHallButton> SettingsButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UERHallButton> QuitButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> ZenHintBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ZenHintText;
	UPROPERTY(Transient) TObjectPtr<UHorizontalBox> MastheadTitleRow;
	UPROPERTY(Transient) TObjectPtr<UOverlay> MastheadLogoOverlay;
	UPROPERTY(Transient) TObjectPtr<UBorder> CampaignSaveNoticeBorder;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> CampaignSaveNoticeText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> MenuStatusText;
	UPROPERTY(Transient) TObjectPtr<UBorder> LoadMenuBorder;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> LoadSlotListBox;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> LoadMenuStatusText;
	UPROPERTY(Transient) TObjectPtr<UBorder> CrosshairDot;
	UPROPERTY(Transient) TObjectPtr<UBorder> InteractionPromptBorder;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> InteractionPromptText;
	UPROPERTY(Transient) TObjectPtr<UBorder> ResourcePanelBorder;
	UPROPERTY(Transient) TObjectPtr<UBorder> SettingsPanelBorder;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> SettingsBodyBox;
	UPROPERTY(Transient) TObjectPtr<UBorder> DebugPanelBorder;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> DebugActionListBox;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> OxygenResourceText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> PowerResourceText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> CoinsResourceText;

	UPROPERTY(Transient, meta = (BindWidgetAnimOptional)) TObjectPtr<UWidgetAnimation> Anim_Intro;
	UPROPERTY(Transient, meta = (BindWidgetAnimOptional)) TObjectPtr<UWidgetAnimation> Anim_ZenEnter;

private:
	void BuildLayout();
	void ApplyResonantLayoutStyle();
	void ApplyZenState(bool bInZen);
	void ApplyEntrancePose();
	UWorld* ResolvePlayWorld() const;

	FVector2D BaseDockTranslation = FVector2D::ZeroVector;
	FVector2D BaseMastheadTranslation = FVector2D::ZeroVector;
	float BaseDockOpacity = 1.0f;
	bool bBaseCached = false;

	bool bZenMode = false;
	bool bFirstPersonMode = false;
	bool bLayerFrontEndMode = false;
	FERRevealTrack EntranceTrack;
	FERCipherReveal MastheadTagCipher;
	FERCipherReveal MastheadMetaCipher;
	bool bLayoutBuilt = false;
	FString CachedOxygenResource;
	FString CachedPowerResource;
	FString CachedCoinsResource;
	int32 CachedOxygenLowState = -1;
	int32 CachedPowerLowState = -1;
#if !UE_BUILD_SHIPPING
	TArray<FERFrontEndDebugAction> DebugActions;
	TArray<TWeakObjectPtr<UERActionButton>> DebugActionButtons;
	bool bDebugPanelRequested = false;
	void RebuildDebugActionList();
#endif
};
