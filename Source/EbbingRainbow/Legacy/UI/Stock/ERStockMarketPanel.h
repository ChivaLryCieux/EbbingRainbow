// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Legacy/Stock/StockMarketTypes.h"
#include "ERStockMarketPanel.generated.h"

class UBorder;
class UButton;
class UCanvasPanelSlot;
class UERActionButton;
class UERPrismBar;
class UERStockChartWidget;
class UERStockSparklineWidget;
class UHorizontalBoxSlot;
class UImage;
class UTextBlock;
class UWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnStockMarketPanelClosed);

/**
 * 按 TAB 呼出的全屏实时股价竞价与 K 线行情终端:
 *  - 总览页: 三家挂牌企业（银河共享单车集团 / 帝国核武器美容公司 / 虹膜基金会）市值排行、竞价盘口与实时分时走势;
 *  - 详情页: 点击任意公司进入交互式多周期 K 线图（5/10/20日均线、成交量、十字光标）与实时五档盘口/逐笔成交。
 */
UCLASS()
class EBBINGRAINBOW_API UERStockMarketPanel : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "ERUI|Stock")
	void OpenPanel();

	UFUNCTION(BlueprintCallable, Category = "ERUI|Stock")
	void ClosePanel();

	UFUNCTION(BlueprintPure, Category = "ERUI|Stock")
	bool IsPanelOpen() const { return bIsOpen; }

	UFUNCTION(BlueprintPure, Category = "ERUI|Stock")
	bool IsShowingDetail() const { return bShowingDetail; }

	UFUNCTION(BlueprintCallable, Category = "ERUI|Stock")
	void ShowOverview();

	UFUNCTION(BlueprintCallable, Category = "ERUI|Stock")
	void OpenCompanyDetail(int32 CompanyIndex);

	UFUNCTION(BlueprintCallable, Category = "ERUI|Stock")
	void SetTimeframe(EERStockTimeframe NewTimeframe);

	/** 3D 场景化嵌入模式: 不透明纯深墨底幕、紧凑边距、关闭时保持屏幕常亮并只广播退出焦点 */
	UFUNCTION(BlueprintCallable, Category = "ERUI|Stock")
	void SetEmbeddedScreenMode(bool bInEmbedded);

	/**
	 * 被「虹膜终端」托管模式: 隐藏自身顶栏 / 关闭按钮 / 顶部虹彩条与底幕, 不再自行处理按键与关闭广播,
	 * 由宿主面板负责页签切换、返回与关闭。默认关闭, 不影响既有 Tab 终端与 3D 屏幕用法。
	 */
	UFUNCTION(BlueprintCallable, Category = "ERUI|Stock")
	void SetHostedInTerminal(bool bInHosted);

	UFUNCTION(BlueprintPure, Category = "ERUI|Stock")
	bool IsHostedInTerminal() const { return bHostedInTerminal; }

	/** 托管模式下由宿主控制行情绑定与显隐 (不广播 OnPanelClosed, 不抢键盘焦点) */
	void SetHostedActive(bool bActive);

	UPROPERTY(BlueprintAssignable, Category = "ERUI|Stock")
	FOnStockMarketPanelClosed OnPanelClosed;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	struct FOverviewRowWidgets
	{
		int32 BoundCompanyIndex = INDEX_NONE;
		TObjectPtr<UButton> RowButton = nullptr;
		TObjectPtr<UImage> AccentBar = nullptr;
		TObjectPtr<UTextBlock> RankNumText = nullptr;
		TObjectPtr<UTextBlock> RankTagText = nullptr;
		TObjectPtr<UImage> LogoImage = nullptr;
		TObjectPtr<UTextBlock> NameText = nullptr;
		TObjectPtr<UTextBlock> MarketCapText = nullptr;
		TObjectPtr<UTextBlock> PriceText = nullptr;
		TObjectPtr<UTextBlock> ChangeText = nullptr;
		TObjectPtr<UTextBlock> BidText = nullptr;
		TObjectPtr<UTextBlock> AskText = nullptr;
		TObjectPtr<UHorizontalBoxSlot> BidFillSlot = nullptr;
		TObjectPtr<UHorizontalBoxSlot> AskFillSlot = nullptr;
		TObjectPtr<UERStockSparklineWidget> Sparkline = nullptr;
	};

	struct FQuickTabWidgets
	{
		TObjectPtr<UButton> TabButton = nullptr;
		TObjectPtr<UImage> ActiveBar = nullptr;
		TObjectPtr<UImage> LogoImage = nullptr;
		TObjectPtr<UTextBlock> TitleText = nullptr;
		TObjectPtr<UTextBlock> QuoteText = nullptr;
	};

	struct FOrderBookRowWidgets
	{
		TObjectPtr<UTextBlock> LevelLabel = nullptr;
		TObjectPtr<UTextBlock> PriceText = nullptr;
		TObjectPtr<UTextBlock> VolumeText = nullptr;
		TObjectPtr<UHorizontalBoxSlot> EmptyPadSlot = nullptr;
		TObjectPtr<UHorizontalBoxSlot> DepthBarSlot = nullptr;
		TObjectPtr<UImage> DepthBarImage = nullptr;
	};

	struct FTradeRowWidgets
	{
		TObjectPtr<UTextBlock> TimeText = nullptr;
		TObjectPtr<UTextBlock> PriceText = nullptr;
		TObjectPtr<UTextBlock> VolumeText = nullptr;
	};

	void BuildLayout();
	UWidget* BuildOverviewPage();
	UWidget* BuildDetailPage();
	void RefreshData();
	void RefreshOverview(const class UStockMarketSubsystem* Market);
	void RefreshDetail(const class UStockMarketSubsystem* Market);
	void BindMarketDelegate(bool bBind);

	void StyleTabButton(UButton* Button, bool bSelected) const;
	UImage* MakeHairline(float Alpha = 0.16f);
	UBorder* MakeLogoSeal(TObjectPtr<UImage>& OutImage, float Height, float InPadding);
	void ApplyLogoSeal(UImage* Img, const FString& AssetPath, float Height) const;

	UFUNCTION() void OnOverviewRowClicked0();
	UFUNCTION() void OnOverviewRowClicked1();
	UFUNCTION() void OnOverviewRowClicked2();
	UFUNCTION() void OnQuickTabClicked0() { OpenCompanyDetail(0); }
	UFUNCTION() void OnQuickTabClicked1() { OpenCompanyDetail(1); }
	UFUNCTION() void OnQuickTabClicked2() { OpenCompanyDetail(2); }
	UFUNCTION() void OnTimeframeMin1Clicked() { SetTimeframe(EERStockTimeframe::Min1); }
	UFUNCTION() void OnTimeframeMin15Clicked() { SetTimeframe(EERStockTimeframe::Min15); }
	UFUNCTION() void OnTimeframeDailyClicked() { SetTimeframe(EERStockTimeframe::Daily); }
	UFUNCTION() void OnOpenLongClicked();
	UFUNCTION() void OnOpenShortClicked();
	UFUNCTION() void OnClosePositionClicked();

	UPROPERTY(Transient) TObjectPtr<UImage> ScrimImage;
	TObjectPtr<UCanvasPanelSlot> MainColSlot;
	UPROPERTY(Transient) TObjectPtr<UWidget> DetailHeaderLogoBox;
	UPROPERTY(Transient) TObjectPtr<UImage> DetailHeaderLogoImage;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> HeaderKickerText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> HeaderTitleText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> HeaderSubText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> TotalMarketCapHeaderText;
	UPROPERTY(Transient) TObjectPtr<UERActionButton> BackToOverviewButton;
	UPROPERTY(Transient) TObjectPtr<UERActionButton> CloseButton;

	UPROPERTY(Transient) TObjectPtr<UWidget> OverviewPage;
	UPROPERTY(Transient) TObjectPtr<UWidget> DetailPage;

	// 总览汇总与三行竞价卡
	UPROPERTY(Transient) TObjectPtr<UTextBlock> OverviewTotalCapText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ShareLegendText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> PresidentStatsText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> PresidentPositionText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> LastHeadlineText;
	UPROPERTY(Transient) TObjectPtr<UERActionButton> OpenLongButton;
	UPROPERTY(Transient) TObjectPtr<UERActionButton> OpenShortButton;
	UPROPERTY(Transient) TObjectPtr<UERActionButton> ClosePositionButton;
	TArray<TObjectPtr<UHorizontalBoxSlot>> ShareBarSlots;
	TArray<FOverviewRowWidgets> OverviewRows;

	// 详情页控件
	TArray<FQuickTabWidgets> QuickTabs;
	TArray<TObjectPtr<UButton>> TimeframeButtons;
	TArray<TObjectPtr<UTextBlock>> TimeframeLabels;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> DetailPriceText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> DetailChangeText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> DetailCapText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> DetailOpenText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> DetailHighText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> DetailLowText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> DetailVolText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> DetailTurnoverText;
	UPROPERTY(Transient) TObjectPtr<UERStockChartWidget> StockChart;

	// 五档盘口与逐笔成交
	TArray<FOrderBookRowWidgets> AskBookRows;
	TArray<FOrderBookRowWidgets> BidBookRows;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> BookSpreadPriceText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> BookImbalanceText;
	TArray<FTradeRowWidgets> TradeRows;

	void ApplyEmbeddedScreenStyle();
	void ApplyHostedStyle();

	UPROPERTY(Transient) TObjectPtr<UWidget> HeaderRowWidget;
	UPROPERTY(Transient) TObjectPtr<UWidget> HeaderRuleWidget;
	UPROPERTY(Transient) TObjectPtr<UERPrismBar> TopPrismBar;

	FDelegateHandle MarketUpdateHandle;
	bool bBuilt = false;
	bool bIsOpen = false;
	bool bShowingDetail = false;
	bool bEmbeddedScreenMode = false;
	bool bHostedInTerminal = false;
	int32 SelectedCompanyIndex = 0;
	EERStockTimeframe ActiveTimeframe = EERStockTimeframe::Min1;
};
