// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "Legacy/Stock/StockMarketTypes.h"
#include "ERStockChartWidget.generated.h"

class SERStockChartLeaf;
class SERStockSparklineLeaf;

/**
 * 交互式专业 K 线与成交量副图控件 (纯 C++ Slate GPU 绘制):
 *  - 支持 5/10/20 日均线、阴阳蜡烛实体与上下影线、区间最高/最低极值浮标、现价虚线标签;
 *  - 支持鼠标十字光标联动读数、滚轮缩放可视 K 线根数 (24~84 根)。
 */
UCLASS(BlueprintType, meta = (DisplayName = "ER Stock K-Line Chart"))
class EBBINGRAINBOW_API UERStockChartWidget : public UWidget
{
	GENERATED_BODY()

public:
	void SetChartData(
		const TArray<FERStockCandle>& InCandles,
		double InCurrentPrice,
		double InPrevClose,
		EERStockTimeframe InTimeframe,
		const FString& InStockName,
		const FString& InStockCode);

	virtual void SynchronizeProperties() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	TArray<FERStockCandle> CachedCandles;
	double CachedCurrentPrice = 0.0;
	double CachedPrevClose = 0.0;
	EERStockTimeframe CachedTimeframe = EERStockTimeframe::Min1;
	FString CachedStockName;
	FString CachedStockCode;

	TSharedPtr<SERStockChartLeaf> MyLeaf;
};

/**
 * 竞价排行总览行内嵌迷你实时走势图 (纯 C++ Slate 绘制):
 *  - 绘制分时折线、昨收基准虚线与末端高亮报价点。
 */
UCLASS(BlueprintType, meta = (DisplayName = "ER Stock Sparkline"))
class EBBINGRAINBOW_API UERStockSparklineWidget : public UWidget
{
	GENERATED_BODY()

public:
	void SetSparkData(const TArray<FERStockCandle>& InCandles, double InPrevClose, bool bInIsUp);

	virtual void SynchronizeProperties() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	TArray<double> CachedCloses;
	double CachedPrevClose = 0.0;
	bool bCachedIsUp = true;

	TSharedPtr<SERStockSparklineLeaf> MyLeaf;
};
