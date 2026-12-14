// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "StockMarketTypes.generated.h"

/** K线时间周期 */
UENUM(BlueprintType)
enum class EERStockTimeframe : uint8
{
	Min1  UMETA(DisplayName = "1分"),
	Min15 UMETA(DisplayName = "15分"),
	Daily UMETA(DisplayName = "日线")
};

/** 单根K线数据 */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FERStockCandle
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	double Open = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	double High = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	double Low = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	double Close = 0.0;

	/** 成交量（手） */
	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	double Volume = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	FString TimeLabel;
};

/** 盘口单档委托 */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FEROrderBookLevel
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	double Price = 0.0;

	/** 挂单手数 */
	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	int32 VolumeHands = 0;
};

/** 逐笔成交记录 */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FERRecentTrade
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	FString TimeLabel;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	double Price = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	int32 VolumeHands = 0;

	/** true=主买（外盘红），false=主卖（内盘绿） */
	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	bool bIsBuy = true;
};

/** 单家上市公司全量行情数据 */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FERStockCompanyData
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	int32 CompanyId = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	FString StockCode;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	FText Name;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	FText Sector;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	FText Tagline;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	FString LogoAssetPath;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	bool bIsPlayerCompany = false;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	FLinearColor AccentColor = FLinearColor(0.96f, 0.56f, 0.04f, 1.0f);

	/** 总股本（股） */
	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	double TotalShares = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	double InitialPrice = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	double PrevClose = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	double CurrentPrice = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	double DayOpen = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	double DayHigh = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	double DayLow = 0.0;

	/** 当日累计成交量（手） */
	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	double DayVolumeHands = 0.0;

	/** 当日累计成交额（银河币） */
	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	double DayTurnover = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	double BaseVolatility = 0.01;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	double MeanRevertTarget = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	TArray<FERStockCandle> CandlesMin1;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	TArray<FERStockCandle> CandlesMin15;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	TArray<FERStockCandle> CandlesDaily;

	/** 卖一..卖五（索引 0 为卖一） */
	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	TArray<FEROrderBookLevel> AskLevels;

	/** 买一..买五（索引 0 为买一） */
	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	TArray<FEROrderBookLevel> BidLevels;

	/** 最新逐笔成交（索引 0 为最新一笔） */
	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	TArray<FERRecentTrade> RecentTrades;

	double GetMarketCap() const
	{
		return CurrentPrice * TotalShares;
	}

	double GetChangeAmount() const
	{
		return CurrentPrice - PrevClose;
	}

	double GetChangePercent() const
	{
		return PrevClose > 1e-6 ? ((CurrentPrice - PrevClose) / PrevClose) * 100.0 : 0.0;
	}

	const TArray<FERStockCandle>& GetCandles(EERStockTimeframe Timeframe) const
	{
		switch (Timeframe)
		{
		case EERStockTimeframe::Min1:  return CandlesMin1;
		case EERStockTimeframe::Min15: return CandlesMin15;
		default:                       return CandlesDaily;
		}
	}

	TArray<FERStockCandle>& GetCandlesMutable(EERStockTimeframe Timeframe)
	{
		switch (Timeframe)
		{
		case EERStockTimeframe::Min1:  return CandlesMin1;
		case EERStockTimeframe::Min15: return CandlesMin15;
		default:                       return CandlesDaily;
		}
	}

	static FString FormatMarketCap(double Value)
	{
		const double AbsVal = FMath::Abs(Value);
		const TCHAR* Sign = Value < 0.0 ? TEXT("-") : TEXT("");
		if (AbsVal >= 1.0e12)
		{
			return FString::Printf(TEXT("%s%.2f 万亿"), Sign, AbsVal / 1.0e12);
		}
		if (AbsVal >= 1.0e8)
		{
			return FString::Printf(TEXT("%s%.2f 亿"), Sign, AbsVal / 1.0e8);
		}
		if (AbsVal >= 1.0e4)
		{
			return FString::Printf(TEXT("%s%.1f 万"), Sign, AbsVal / 1.0e4);
		}
		return FString::Printf(TEXT("%s%.0f"), Sign, AbsVal);
	}

	static FString FormatVolume(double Hands)
	{
		const double AbsHands = FMath::Abs(Hands);
		if (AbsHands >= 1.0e8)
		{
			return FString::Printf(TEXT("%.2f亿手"), AbsHands / 1.0e8);
		}
		if (AbsHands >= 1.0e4)
		{
			return FString::Printf(TEXT("%.2f万手"), AbsHands / 1.0e4);
		}
		return FString::Printf(TEXT("%.0f手"), AbsHands);
	}
};

/** 总裁个人多空仓位方向 */
UENUM(BlueprintType)
enum class EERStockPositionType : uint8
{
	None  UMETA(DisplayName = "空仓"),
	Long  UMETA(DisplayName = "做多"),
	Short UMETA(DisplayName = "做空")
};

/** 总裁私房钱多空持仓 */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FERStockPosition
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	EERStockPositionType Type = EERStockPositionType::None;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	int32 CompanyIndex = 2;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	double EntryPrice = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	int32 StakeCoins = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	float Leverage = 2.0f;

	double GetUnrealizedPnL(double CurrentPrice) const
	{
		if (Type == EERStockPositionType::None || EntryPrice <= 1e-6 || StakeCoins <= 0)
		{
			return 0.0;
		}
		const double PctChange = (CurrentPrice - EntryPrice) / EntryPrice;
		const double Dir = (Type == EERStockPositionType::Long) ? 1.0 : -1.0;
		const double RawPnL = static_cast<double>(StakeCoins) * static_cast<double>(Leverage) * PctChange * Dir;
		return FMath::Max(-static_cast<double>(StakeCoins), RawPnL);
	}
};

/** 局内出击结算对虹膜基金会股价的财报冲击 */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FERStockEarningsReport
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	bool bValid = false;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	int32 MissionIndex = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	int32 ExpectedRevenue = 220;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	int32 ActualRevenue = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	double PriceBefore = 5.0;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	double PriceAfter = 5.0;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	double PriceImpactPct = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	int32 RealizedPnL = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	float AuditDelta = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Stock")
	FString Headline;
};
