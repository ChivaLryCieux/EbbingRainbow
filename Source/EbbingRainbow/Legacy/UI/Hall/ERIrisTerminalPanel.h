// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Legacy/DroneSystem/RecycleTypes.h"
#include "Legacy/DroneSystem/RecycleUpgradeTypes.h"
#include "ERIrisTerminalPanel.generated.h"

class UBorder;
class UButton;
class UCanvasPanelSlot;
class UERActionButton;
class UERPrismBar;
class UERStockMarketPanel;
class UHorizontalBox;
class UImage;
class UTextBlock;
class UVerticalBox;
class UWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnIrisTerminalClosed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnIrisTerminalLaunchRecycle);

/** 四合一虹膜终端页签。 */
UENUM(BlueprintType)
enum class EIrisTerminalTab : uint8
{
	Gear   = 0 UMETA(DisplayName = "装备改装"),
	Fleet  = 1 UMETA(DisplayName = "无人机编队"),
	Codex  = 2 UMETA(DisplayName = "回收图鉴"),
	Market = 3 UMETA(DisplayName = "虹膜股市")
};

/**
 * 终端页签 → 目录条目的纯逻辑映射（不依赖控件树，供自动化测试做覆盖校验）。
 * 升级树归属：装备改装 = 单兵暗夜装备 + 脉冲测向与侦察；无人机编队 = 无人机编队与绞盘；
 * 虹膜股市 = 经营与金融特权（作为行情页上方的特权条）。
 */
namespace ERIrisTerminalLayout
{
	constexpr int32 TabCount = 4;

	FString GetTabDisplayName(EIrisTerminalTab Tab);
	TArray<ERecycleUpgradeTree> GetTreesForTab(EIrisTerminalTab Tab);
	TArray<ERecycleUpgradeId> GetUpgradeIdsForTab(EIrisTerminalTab Tab);
	TArray<ERecycleJunkType> GetCodexTypes();
	FString GetTraitLabel(ERecycleJunkType Type);

	/** 校验 10 项升级与 14 类物资在四个页签中恰好各出现一次。 */
	bool ValidateLayout(FString& OutError);
}

/**
 * 大厅统一「虹膜终端」全屏面板 (Day 3):
 *  - 视觉规范完全沿用 UERStockMarketPanel（深墨底幕 + 顶部虹彩条 + 眉标/标题/副标顶栏 + 发丝线 + 白底墨字按钮）;
 *  - [装备改装] / [无人机编队] 两页直接驱动 URecycleUpgradeSubsystem 的公账·私房钱双轨购买;
 *  - [回收图鉴] 页按四梯队列出 ERecycleJunkCatalog 全部 14 类物资与当前跨关卡库存;
 *  - [虹膜股市] 页托管现有 UERStockMarketPanel（被托管模式隐藏其自身顶栏），上方补经营与金融特权条;
 *  - 顶栏常驻双轨资产（公账 / 私房钱 / 稽查风险 / 氧气 / 电量）与「出击回收」入口。
 */
UCLASS()
class EBBINGRAINBOW_API UERIrisTerminalPanel : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "ERUI|Terminal")
	void OpenPanel();

	UFUNCTION(BlueprintCallable, Category = "ERUI|Terminal")
	void ClosePanel();

	UFUNCTION(BlueprintPure, Category = "ERUI|Terminal")
	bool IsPanelOpen() const { return bIsOpen; }

	UFUNCTION(BlueprintCallable, Category = "ERUI|Terminal")
	void ShowTab(EIrisTerminalTab Tab);

	UFUNCTION(BlueprintPure, Category = "ERUI|Terminal")
	EIrisTerminalTab GetActiveTab() const { return ActiveTab; }

	/** 3D 场景化嵌入模式: 不透明纯深墨底幕 + 紧凑边距 */
	UFUNCTION(BlueprintCallable, Category = "ERUI|Terminal")
	void SetEmbeddedScreenMode(bool bInEmbedded);

	/** Esc / 返回: 股市页处于公司详情时先回行情总览; 返回 true 表示已消费该按键 */
	bool HandleBackAction();

	UFUNCTION(BlueprintPure, Category = "ERUI|Terminal")
	UERStockMarketPanel* GetHostedStockPanel() const { return HostedStockPanel; }

	/** 面板请求关闭 (由宿主 Actor 转发为退出推镜) */
	UPROPERTY(BlueprintAssignable, Category = "ERUI|Terminal")
	FOnIrisTerminalClosed OnPanelClosed;

	/** 顶栏「出击回收」按钮; 由宿主 Actor 转交玩家控制器执行出击流程 */
	UPROPERTY(BlueprintAssignable, Category = "ERUI|Terminal")
	FOnIrisTerminalLaunchRecycle OnLaunchRecycleRequested;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	struct FTabWidgets
	{
		EIrisTerminalTab Tab = EIrisTerminalTab::Gear;
		TObjectPtr<UButton> Button = nullptr;
		TObjectPtr<UImage> ActiveBar = nullptr;
		TObjectPtr<UTextBlock> LabelText = nullptr;
	};

	struct FUpgradeCardWidgets
	{
		ERecycleUpgradeId Id = ERecycleUpgradeId::TacticalFlashlight;
		TObjectPtr<UTextBlock> NameText = nullptr;
		TObjectPtr<UTextBlock> CurrencyText = nullptr;
		TObjectPtr<UTextBlock> SummaryText = nullptr;
		TObjectPtr<UTextBlock> CurrentText = nullptr;
		TObjectPtr<UTextBlock> NextText = nullptr;
		TObjectPtr<UTextBlock> LevelText = nullptr;
		TObjectPtr<UTextBlock> CostText = nullptr;
		TObjectPtr<UTextBlock> ReasonText = nullptr;
		TObjectPtr<UERActionButton> BuyButton = nullptr;
		TArray<TObjectPtr<UImage>> Pips;
	};

	struct FCodexRowWidgets
	{
		ERecycleJunkType Type = ERecycleJunkType::ScrapTin;
		TObjectPtr<UTextBlock> NameText = nullptr;
		TObjectPtr<UTextBlock> ValueText = nullptr;
		TObjectPtr<UTextBlock> MassText = nullptr;
		TObjectPtr<UTextBlock> TraitText = nullptr;
		TObjectPtr<UTextBlock> OxygenText = nullptr;
		TObjectPtr<UTextBlock> PowerText = nullptr;
		TObjectPtr<UTextBlock> StockCountText = nullptr;
		TObjectPtr<UTextBlock> StockValueText = nullptr;
	};

	void BuildLayout();
	UWidget* BuildUpgradePage(EIrisTerminalTab Tab);
	UWidget* BuildCodexPage();
	UWidget* BuildMarketPage();
	void BuildUpgradeCard(UVerticalBox* Parent, ERecycleUpgradeId Id);
	void BuildCompactUpgradeCard(UHorizontalBox* Parent, ERecycleUpgradeId Id);
	void BuildCodexRow(UVerticalBox* Parent, ERecycleJunkType Type);
	UWidget* MakeSectionHeader(const FText& Title);

	void RefreshAll();
	void RefreshHeader();
	void RefreshTabs();
	void RefreshUpgradeCards();
	void RefreshCodex();
	void RefreshMarketToolbar();

	void HandlePurchase(ERecycleUpgradeId Id);
	void SetStatusMessage(const FString& Message, bool bIsError);
	void BindDelegates(bool bBind);
	void ApplyEmbeddedScreenStyle();

	void StyleTabButton(UButton* Button, bool bSelected) const;
	UImage* MakeHairline(float Alpha = 0.16f);
	UTextBlock* MakeLine(const FText& Text, int32 FontSize, bool bBold, FLinearColor Color, int32 Tracking = 40);

	UFUNCTION() void OnTabClicked0() { ShowTab(EIrisTerminalTab::Gear); }
	UFUNCTION() void OnTabClicked1() { ShowTab(EIrisTerminalTab::Fleet); }
	UFUNCTION() void OnTabClicked2() { ShowTab(EIrisTerminalTab::Codex); }
	UFUNCTION() void OnTabClicked3() { ShowTab(EIrisTerminalTab::Market); }

	UPROPERTY(Transient) TObjectPtr<UImage> ScrimImage;
	UPROPERTY(Transient) TObjectPtr<UERPrismBar> TopPrism;
	TObjectPtr<UCanvasPanelSlot> MainColSlot;

	UPROPERTY(Transient) TObjectPtr<UTextBlock> HeaderKickerText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> HeaderTitleText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> HeaderSubText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> AssetLineText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> AssetSubLineText;
	UPROPERTY(Transient) TObjectPtr<UERActionButton> LaunchButton;
	UPROPERTY(Transient) TObjectPtr<UERActionButton> CloseButton;

	UPROPERTY(Transient) TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(Transient) TObjectPtr<UWidget> GearPage;
	UPROPERTY(Transient) TObjectPtr<UWidget> FleetPage;
	UPROPERTY(Transient) TObjectPtr<UWidget> CodexPage;
	UPROPERTY(Transient) TObjectPtr<UWidget> MarketPage;

	UPROPERTY(Transient) TObjectPtr<UERActionButton> MarketBackButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> MarketHintText;
	UPROPERTY(Transient) TObjectPtr<UERStockMarketPanel> HostedStockPanel;

	TArray<FTabWidgets> Tabs;
	TArray<FUpgradeCardWidgets> UpgradeCards;
	TArray<FCodexRowWidgets> CodexRows;

	FDelegateHandle UpgradeChangedHandle;
	FDelegateHandle MarketUpdateHandle;

	bool bBuilt = false;
	bool bIsOpen = false;
	bool bEmbeddedScreenMode = false;
	EIrisTerminalTab ActiveTab = EIrisTerminalTab::Gear;
};
