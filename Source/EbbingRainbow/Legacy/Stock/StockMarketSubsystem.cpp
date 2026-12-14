// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/Stock/StockMarketSubsystem.h"

#include "Core/ERLog.h"
#include "Legacy/DroneSystem/RecycleUpgradeSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Parse.h"

namespace
{
	constexpr int32 StockMarketSeed = 20261203;
	constexpr int32 HistoryCandleCount = 72;
	constexpr int32 MaxCandleHistory = 90;
	constexpr double TickIntervalSec = 1.0;
	constexpr double CandleRollIntervalSec = 10.0;

	double NextGaussianLike(FRandomStream& Rng)
	{
		// 中心极限定理近似正态分布 [-3, 3]
		double Sum = 0.0;
		for (int32 i = 0; i < 4; ++i)
		{
			Sum += Rng.FRandRange(-1.0f, 1.0f);
		}
		return Sum * 0.65;
	}

	double RoundTickPrice(double Price)
	{
		return FMath::Max(0.01, FMath::RoundToDouble(Price * 100.0) / 100.0);
	}
}

UStockMarketSubsystem* UStockMarketSubsystem::Get(const UObject* WorldContextObject)
{
	if (!WorldContextObject)
	{
		return nullptr;
	}
	if (const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr)
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			return GI->GetSubsystem<UStockMarketSubsystem>();
		}
	}
	return nullptr;
}

void UStockMarketSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	LiveRng.Initialize(StockMarketSeed + 7919);
	TickAccumulator = -1.5;
	InitializeCompanies();

	const UGameInstance* GameInstance = GetGameInstance();
	const FWorldContext* Context = GameInstance ? GameInstance->GetWorldContext() : nullptr;
	const bool bGameWorld = Context && Context->WorldType == EWorldType::Game;
	bVolatile = !bGameWorld || IsRunningDedicatedServer() || IsRunningCommandlet() || GIsAutomationTesting
		|| FParse::Param(FCommandLine::Get(), TEXT("RecycleSmoke"))
		|| FParse::Param(FCommandLine::Get(), TEXT("HallLoopSmoke"));
	if (!bVolatile)
	{
		LoadMarketState();
	}

	TWeakObjectPtr<UStockMarketSubsystem> WeakSelf(this);
	TickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateLambda([WeakSelf](float DeltaTime) -> bool
		{
			if (!WeakSelf.IsValid())
			{
				return false;
			}
			return WeakSelf->HandleMarketTick(DeltaTime);
		}),
		0.1f);
}

void UStockMarketSubsystem::Deinitialize()
{
	if (TickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
		TickerHandle.Reset();
	}
	Super::Deinitialize();
}

const FERStockCompanyData* UStockMarketSubsystem::GetCompany(int32 CompanyIndex) const
{
	return Companies.IsValidIndex(CompanyIndex) ? &Companies[CompanyIndex] : nullptr;
}

TArray<int32> UStockMarketSubsystem::GetRankedCompanyIndices() const
{
	TArray<int32> Indices;
	Indices.Reserve(Companies.Num());
	for (int32 i = 0; i < Companies.Num(); ++i)
	{
		Indices.Add(i);
	}
	Indices.Sort([this](int32 A, int32 B)
	{
		const double CapA = Companies[A].GetMarketCap();
		const double CapB = Companies[B].GetMarketCap();
		if (!FMath::IsNearlyEqual(CapA, CapB, 1.0))
		{
			return CapA > CapB;
		}
		return A < B;
	});
	return Indices;
}

double UStockMarketSubsystem::GetTotalMarketCap() const
{
	double Total = 0.0;
	for (const FERStockCompanyData& C : Companies)
	{
		Total += C.GetMarketCap();
	}
	return Total;
}

void UStockMarketSubsystem::InitializeCompanies()
{
	Companies.Reset();
	FRandomStream InitRng(StockMarketSeed);

	// 1. 银河共享单车集团: 总股本 100亿股 * 200.00 = 2.00 万亿
	{
		FERStockCompanyData C;
		C.CompanyId = 0;
		C.StockCode = TEXT("000001");
		C.Name = INVTEXT("银河共享单车集团");
		C.Sector = INVTEXT("星际出行 · 权重蓝筹");
		C.Tagline = INVTEXT("覆盖四百星系轨道停泊点，日均骑行破九千亿次");
		C.LogoAssetPath = TEXT("/Game/UI/Textures/T_UI_Faction_Rebels.T_UI_Faction_Rebels");
		C.bIsPlayerCompany = false;
		C.AccentColor = FLinearColor(0.05f, 0.56f, 0.94f, 1.0f);
		C.TotalShares = 10000000000.0;
		C.InitialPrice = 200.00;
		C.PrevClose = 197.60;
		C.CurrentPrice = 200.00;
		C.MeanRevertTarget = 200.00;
		C.BaseVolatility = 0.0045;
		GenerateHistoricalCandles(C, InitRng);
		RefreshOrderBook(C, InitRng);
		SeedInitialTrades(C, InitRng);
		Companies.Add(MoveTemp(C));
	}

	// 2. 帝国核武器美容公司: 总股本 60亿股 * 300.00 = 1.80 万亿
	{
		FERStockCompanyData C;
		C.CompanyId = 1;
		C.StockCode = TEXT("000002");
		C.Name = INVTEXT("帝国核武器美容公司");
		C.Sector = INVTEXT("军工医美 · 权重龙头");
		C.Tagline = INVTEXT("为泰拉战列舰核弹头提供光子抛光、哑光镀膜与玻尿酸防锈");
		C.LogoAssetPath = TEXT("/Game/UI/Textures/T_UI_Faction_Empire.T_UI_Faction_Empire");
		C.bIsPlayerCompany = false;
		C.AccentColor = FLinearColor(0.92f, 0.92f, 0.90f, 1.0f);
		C.TotalShares = 6000000000.0;
		C.InitialPrice = 300.00;
		C.PrevClose = 295.80;
		C.CurrentPrice = 300.00;
		C.MeanRevertTarget = 300.00;
		C.BaseVolatility = 0.0085;
		GenerateHistoricalCandles(C, InitRng);
		RefreshOrderBook(C, InitRng);
		SeedInitialTrades(C, InitRng);
		Companies.Add(MoveTemp(C));
	}

	// 3. 虹膜基金会: 总股本 2000万股 * 5.00 = 1.00 亿
	{
		FERStockCompanyData C;
		C.CompanyId = 2;
		C.StockCode = TEXT("000888");
		C.Name = INVTEXT("虹膜基金会");
		C.Sector = INVTEXT("军事外包 · 微盘风险");
		C.Tagline = INVTEXT("「我们面向全银河提供军事指挥与战后清道夫服务」");
		C.LogoAssetPath = TEXT("/Game/UI/Textures/T_UI_Faction_Iris.T_UI_Faction_Iris");
		C.bIsPlayerCompany = true;
		C.AccentColor = FLinearColor(0.96f, 0.56f, 0.04f, 1.0f);
		C.TotalShares = 20000000.0;
		C.InitialPrice = 5.00;
		C.PrevClose = 5.28;
		C.CurrentPrice = 5.00;
		C.MeanRevertTarget = 5.00;
		C.BaseVolatility = 0.0175;
		GenerateHistoricalCandles(C, InitRng);
		RefreshOrderBook(C, InitRng);
		SeedInitialTrades(C, InitRng);
		Companies.Add(MoveTemp(C));
	}
}

void UStockMarketSubsystem::GenerateHistoricalCandles(FERStockCompanyData& Company, FRandomStream& Rng)
{
	const double BaseHands = Company.bIsPlayerCompany ? 6800.0 : (Company.CompanyId == 0 ? 185000.0 : 142000.0);

	BuildTimeframeHistory(Company.CandlesMin1, Company.InitialPrice, Company.BaseVolatility * 0.45, BaseHands * 0.35, EERStockTimeframe::Min1, Company.bIsPlayerCompany, Rng);
	BuildTimeframeHistory(Company.CandlesMin15, Company.InitialPrice, Company.BaseVolatility * 0.95, BaseHands * 1.4, EERStockTimeframe::Min15, Company.bIsPlayerCompany, Rng);
	BuildTimeframeHistory(Company.CandlesDaily, Company.InitialPrice, Company.BaseVolatility * 2.10, BaseHands * 8.5, EERStockTimeframe::Daily, Company.bIsPlayerCompany, Rng);

	if (Company.CandlesMin1.Num() > 0)
	{
		Company.DayOpen = Company.CandlesMin1[0].Open;
		double High = Company.CandlesMin1[0].High;
		double Low = Company.CandlesMin1[0].Low;
		double SumVol = 0.0;
		double SumTurnover = 0.0;
		for (const FERStockCandle& Candle : Company.CandlesMin1)
		{
			High = FMath::Max(High, Candle.High);
			Low = FMath::Min(Low, Candle.Low);
			SumVol += Candle.Volume;
			SumTurnover += Candle.Volume * 100.0 * Candle.Close;
		}
		Company.DayHigh = FMath::Max(High, Company.CurrentPrice);
		Company.DayLow = FMath::Min(Low, Company.CurrentPrice);
		Company.DayVolumeHands = SumVol;
		Company.DayTurnover = SumTurnover;
	}
}

void UStockMarketSubsystem::BuildTimeframeHistory(
	TArray<FERStockCandle>& OutCandles,
	double AnchorClose,
	double Volatility,
	double BaseVolumeHands,
	EERStockTimeframe Timeframe,
	bool bBearishTail,
	FRandomStream& Rng) const
{
	OutCandles.Reset(HistoryCandleCount);

	// 分阶段生成随机游走骨架: 震荡 / 拉升 / 回调 / 尾盘整理
	TArray<double> Opens;
	TArray<double> Closes;
	Opens.SetNum(HistoryCandleCount);
	Closes.SetNum(HistoryCandleCount);

	double Cursor = AnchorClose * (bBearishTail ? 1.18 : 0.94);
	int32 RegimeRemain = 0;
	double RegimeDrift = 0.0;

	for (int32 i = 0; i < HistoryCandleCount; ++i)
	{
		if (RegimeRemain <= 0)
		{
			RegimeRemain = Rng.RandRange(6, 14);
			const int32 RegimePick = Rng.RandRange(0, 3);
			if (RegimePick == 0) { RegimeDrift = Volatility * 0.42; }
			else if (RegimePick == 1) { RegimeDrift = -Volatility * 0.36; }
			else { RegimeDrift = Volatility * 0.05; }

			if (bBearishTail && i > HistoryCandleCount - 22)
			{
				RegimeDrift = -Volatility * 0.48;
			}
			else if (!bBearishTail && i > HistoryCandleCount - 18)
			{
				RegimeDrift = Volatility * 0.24;
			}
		}
		--RegimeRemain;

		const double Gap = (i > 0 && Timeframe == EERStockTimeframe::Daily)
			? NextGaussianLike(Rng) * Volatility * 0.28
			: NextGaussianLike(Rng) * Volatility * 0.05;
		const double OpenVal = FMath::Max(0.2, Cursor * (1.0 + Gap));
		const double Return = RegimeDrift + NextGaussianLike(Rng) * Volatility;
		const double CloseVal = FMath::Max(0.2, OpenVal * (1.0 + Return));

		Opens[i] = OpenVal;
		Closes[i] = CloseVal;
		Cursor = CloseVal;
	}

	// 平滑缩放锚定使最后一根收盘精确落在 AnchorClose，保留整段趋势形态
	const double LastRawClose = FMath::Max(0.01, Closes.Last());
	const double ScaleFactor = AnchorClose / LastRawClose;

	for (int32 i = 0; i < HistoryCandleCount; ++i)
	{
		const double BlendT = static_cast<double>(i) / static_cast<double>(HistoryCandleCount - 1);
		const double AdjScale = FMath::Lerp(1.0, ScaleFactor, 0.35 + 0.65 * BlendT);
		const double OpenP = RoundTickPrice(Opens[i] * AdjScale);
		const double CloseP = (i == HistoryCandleCount - 1)
			? RoundTickPrice(AnchorClose)
			: RoundTickPrice(Closes[i] * AdjScale);

		const double BodyTop = FMath::Max(OpenP, CloseP);
		const double BodyBottom = FMath::Min(OpenP, CloseP);
		const double BodyRange = FMath::Max(AnchorClose * Volatility * 0.25, BodyTop - BodyBottom);

		const double UpperWickFactor = FMath::Pow(Rng.FRandRange(0.10f, 1.0f), 1.45) * 1.35;
		const double LowerWickFactor = FMath::Pow(Rng.FRandRange(0.10f, 1.0f), 1.45) * 1.35;
		const double HighP = RoundTickPrice(BodyTop + BodyRange * UpperWickFactor + AnchorClose * Volatility * 0.12);
		const double LowP = RoundTickPrice(FMath::Max(0.05, BodyBottom - BodyRange * LowerWickFactor - AnchorClose * Volatility * 0.12));

		const double AmpRatio = FMath::Clamp((HighP - LowP) / FMath::Max(0.01, AnchorClose * Volatility * 2.2), 0.35, 3.4);
		const double Vol = FMath::RoundToDouble(BaseVolumeHands * AmpRatio * Rng.FRandRange(0.65f, 1.55f));

		FERStockCandle Candle;
		Candle.Open = OpenP;
		Candle.High = FMath::Max(HighP, BodyTop);
		Candle.Low = FMath::Min(LowP, BodyBottom);
		Candle.Close = CloseP;
		Candle.Volume = FMath::Max(10.0, Vol);

		const int32 StepsBack = HistoryCandleCount - 1 - i;
		if (Timeframe == EERStockTimeframe::Min1)
		{
			const int32 TotalMin = FMath::Max(9 * 60 + 30, MinuteCursor - StepsBack);
			Candle.TimeLabel = FString::Printf(TEXT("%02d:%02d"), (TotalMin / 60) % 24, TotalMin % 60);
		}
		else if (Timeframe == EERStockTimeframe::Min15)
		{
			const int32 TotalMin = MinuteCursor - StepsBack * 15;
			const int32 ModMin = ((TotalMin % (24 * 60)) + (24 * 60)) % (24 * 60);
			Candle.TimeLabel = FString::Printf(TEXT("%02d:%02d"), ModMin / 60, ModMin % 60);
		}
		else
		{
			// 简明交易日标签
			const int32 DayIndex = HistoryCandleCount - StepsBack;
			const int32 Month = 9 + (DayIndex - 1) / 22;
			const int32 Day = 1 + ((DayIndex - 1) % 22);
			Candle.TimeLabel = FString::Printf(TEXT("%02d/%02d"), ((Month - 1) % 12) + 1, Day);
		}

		OutCandles.Add(MoveTemp(Candle));
	}
}

void UStockMarketSubsystem::RefreshOrderBook(FERStockCompanyData& Company, FRandomStream& Rng) const
{
	Company.AskLevels.Reset(5);
	Company.BidLevels.Reset(5);

	const double PriceStep = Company.CurrentPrice >= 100.0 ? 0.05 : 0.01;
	const int32 BaseDepth = Company.bIsPlayerCompany ? 180 : (Company.CompanyId == 0 ? 4200 : 2800);
	const double TrendBias = Company.GetChangePercent() >= 0.0 ? 1.18 : 0.85;

	for (int32 i = 0; i < 5; ++i)
	{
		FEROrderBookLevel Ask;
		Ask.Price = RoundTickPrice(Company.CurrentPrice + PriceStep * (i + 1));
		Ask.VolumeHands = FMath::Max(5, FMath::RoundToInt(BaseDepth * Rng.FRandRange(0.45f, 1.85f) * (1.0 + 0.14 * i) / TrendBias));
		Company.AskLevels.Add(Ask);

		FEROrderBookLevel Bid;
		Bid.Price = RoundTickPrice(FMath::Max(0.01, Company.CurrentPrice - PriceStep * i));
		if (i > 0)
		{
			Bid.Price = RoundTickPrice(FMath::Max(0.01, Company.CurrentPrice - PriceStep * i));
		}
		else
		{
			Bid.Price = RoundTickPrice(FMath::Max(0.01, Company.CurrentPrice - PriceStep * 0.0));
			if (Bid.Price >= Ask.Price)
			{
				Bid.Price = RoundTickPrice(FMath::Max(0.01, Ask.Price - PriceStep));
			}
		}
		Bid.VolumeHands = FMath::Max(5, FMath::RoundToInt(BaseDepth * Rng.FRandRange(0.45f, 1.95f) * (1.0 + 0.14 * i) * TrendBias));
		Company.BidLevels.Add(Bid);
	}
}

void UStockMarketSubsystem::SeedInitialTrades(FERStockCompanyData& Company, FRandomStream& Rng) const
{
	Company.RecentTrades.Reset(8);
	const int32 BaseHands = Company.bIsPlayerCompany ? 24 : 320;
	for (int32 i = 0; i < 8; ++i)
	{
		FERRecentTrade Trade;
		Trade.TimeLabel = FormatClockTime(SimulatedClockSeconds - i * 2);
		Trade.Price = RoundTickPrice(Company.CurrentPrice + Rng.FRandRange(-0.04f, 0.04f) * (Company.CurrentPrice >= 100.0 ? 1.0 : 0.25));
		Trade.VolumeHands = FMath::Max(1, FMath::RoundToInt(BaseHands * Rng.FRandRange(0.25f, 2.2f)));
		Trade.bIsBuy = Rng.FRand() > (Company.bIsPlayerCompany ? 0.56f : 0.44f);
		Company.RecentTrades.Add(MoveTemp(Trade));
	}
}

void UStockMarketSubsystem::PushRecentTrade(FERStockCompanyData& Company, double Price, int32 Hands, bool bIsBuy) const
{
	FERRecentTrade Trade;
	Trade.TimeLabel = FormatClockTime(SimulatedClockSeconds);
	Trade.Price = Price;
	Trade.VolumeHands = FMath::Max(1, Hands);
	Trade.bIsBuy = bIsBuy;
	Company.RecentTrades.Insert(MoveTemp(Trade), 0);
	if (Company.RecentTrades.Num() > 8)
	{
		Company.RecentTrades.SetNum(8);
	}
}

FString UStockMarketSubsystem::FormatClockTime(int32 TotalSeconds) const
{
	const int32 Sec = ((TotalSeconds % 86400) + 86400) % 86400;
	return FString::Printf(TEXT("%02d:%02d:%02d"), Sec / 3600, (Sec % 3600) / 60, Sec % 60);
}

bool UStockMarketSubsystem::HandleMarketTick(float DeltaTime)
{
	TickAccumulator += DeltaTime;
	CandleRollAccumulator += DeltaTime;

	if (TickAccumulator < TickIntervalSec)
	{
		return true;
	}
	TickAccumulator = 0.0;
	SimulatedClockSeconds += 1;

	const bool bRollNewMin1 = CandleRollAccumulator >= CandleRollIntervalSec;
	if (bRollNewMin1)
	{
		CandleRollAccumulator = 0.0;
		MinuteCursor += 1;
	}

	for (FERStockCompanyData& Company : Companies)
	{
		// 压缩虹膜基金会日常噪声，使出击财报在 K 线上清晰可辨
		const double Deviation = (Company.MeanRevertTarget - Company.CurrentPrice) / FMath::Max(0.01, Company.MeanRevertTarget);
		const double NoiseScale = Company.bIsPlayerCompany ? 0.055 : 0.16;
		const double PullGain = Company.bIsPlayerCompany ? 0.060 : 0.045;
		const double MicroStepPct = Deviation * PullGain + NextGaussianLike(LiveRng) * Company.BaseVolatility * NoiseScale;
		const double OldPrice = Company.CurrentPrice;
		const double MinFloor = Company.bIsPlayerCompany ? 0.25 : (Company.MeanRevertTarget * 0.72);
		const double MaxCeil = Company.bIsPlayerCompany ? (Company.InitialPrice * 20.0) : (Company.MeanRevertTarget * 1.28);
		Company.CurrentPrice = RoundTickPrice(FMath::Clamp(OldPrice * (1.0 + MicroStepPct), MinFloor, MaxCeil));

		Company.DayHigh = FMath::Max(Company.DayHigh, Company.CurrentPrice);
		Company.DayLow = FMath::Min(Company.DayLow, Company.CurrentPrice);

		const int32 TradeHands = FMath::Max(1, FMath::RoundToInt((Company.bIsPlayerCompany ? 28.0 : 420.0) * LiveRng.FRandRange(0.25f, 2.4f)));
		Company.DayVolumeHands += TradeHands;
		Company.DayTurnover += static_cast<double>(TradeHands) * 100.0 * Company.CurrentPrice;

		// 同步更新各周期最新 K 线
		for (EERStockTimeframe TF : { EERStockTimeframe::Min1, EERStockTimeframe::Min15, EERStockTimeframe::Daily })
		{
			TArray<FERStockCandle>& Series = Company.GetCandlesMutable(TF);
			if (Series.Num() == 0)
			{
				continue;
			}
			if (TF == EERStockTimeframe::Min1 && bRollNewMin1)
			{
				FERStockCandle NewBar;
				NewBar.Open = Series.Last().Close;
				NewBar.Close = Company.CurrentPrice;
				NewBar.High = FMath::Max(NewBar.Open, NewBar.Close);
				NewBar.Low = FMath::Min(NewBar.Open, NewBar.Close);
				NewBar.Volume = TradeHands;
				NewBar.TimeLabel = FString::Printf(TEXT("%02d:%02d"), (MinuteCursor / 60) % 24, MinuteCursor % 60);
				Series.Add(MoveTemp(NewBar));
				if (Series.Num() > MaxCandleHistory)
				{
					Series.RemoveAt(0);
				}
			}
			else
			{
				FERStockCandle& LastBar = Series.Last();
				LastBar.Close = Company.CurrentPrice;
				LastBar.High = FMath::Max(LastBar.High, Company.CurrentPrice);
				LastBar.Low = FMath::Min(LastBar.Low, Company.CurrentPrice);
				LastBar.Volume += TradeHands;
			}
		}

		const bool bIsBuy = Company.CurrentPrice > OldPrice || (FMath::IsNearlyEqual(Company.CurrentPrice, OldPrice) && LiveRng.FRand() > 0.5f);
		RefreshOrderBook(Company, LiveRng);
		PushRecentTrade(Company, Company.CurrentPrice, TradeHands, bIsBuy);
	}

	OnMarketUpdated.Broadcast();
	return true;
}

double UStockMarketSubsystem::GetActivePositionUnrealizedPnL() const
{
	if (ActivePosition.Type == EERStockPositionType::None) { return 0.0; }
	const FERStockCompanyData* C = GetCompany(ActivePosition.CompanyIndex);
	return C ? ActivePosition.GetUnrealizedPnL(C->CurrentPrice) : 0.0;
}

bool UStockMarketSubsystem::OpenPosition(EERStockPositionType Direction, int32 StakeAmount, float Leverage)
{
	if (Direction == EERStockPositionType::None || StakeAmount <= 0) { return false; }
	if (ActivePosition.Type != EERStockPositionType::None) { return false; }
	// 本金与杠杆上限以局外成长子系统为准: UI 传参之外在子系统内再夹一道, 任何调用方都不得绕过上限
	const URecycleUpgradeSubsystem* Upgrades = GetGameInstance()
		? GetGameInstance()->GetSubsystem<URecycleUpgradeSubsystem>()
		: nullptr;
	const int32 StakeCap = Upgrades ? Upgrades->GetStockPositionStakeCap() : 500;
	const float MaxLeverage = Upgrades ? Upgrades->GetStockLeverage() : 2.0f;
	const int32 UseStake = FMath::Min3(StakeAmount, StakeCap, PrivateFunds);
	if (UseStake < 100) { return false; }
	const float EffectiveLeverage = Leverage > 0.0f ? FMath::Min(Leverage, MaxLeverage) : MaxLeverage;

	const FERStockCompanyData* C = GetCompany(GetPlayerCompanyIndex());
	if (!C) { return false; }

	PrivateFunds -= UseStake;
	ActivePosition.Type = Direction;
	ActivePosition.CompanyIndex = GetPlayerCompanyIndex();
	ActivePosition.EntryPrice = C->CurrentPrice;
	ActivePosition.StakeCoins = UseStake;
	ActivePosition.Leverage = EffectiveLeverage;

	UE_LOG(LogERRecycle, Log, TEXT("[StockPosition] open dir=%s stake=%d entry=%.2f private=%d"),
		Direction == EERStockPositionType::Long ? TEXT("Long") : TEXT("Short"),
		UseStake, ActivePosition.EntryPrice, PrivateFunds);
	SaveMarketState();
	OnMarketUpdated.Broadcast();
	return true;
}

int32 UStockMarketSubsystem::ClosePosition()
{
	if (ActivePosition.Type == EERStockPositionType::None) { return 0; }
	const FERStockCompanyData* C = GetCompany(ActivePosition.CompanyIndex);
	const double CurPrice = C ? C->CurrentPrice : ActivePosition.EntryPrice;
	const int32 PnL = FMath::RoundToInt(ActivePosition.GetUnrealizedPnL(CurPrice));
	const int32 Payout = FMath::Max(0, ActivePosition.StakeCoins + PnL);
	PrivateFunds += Payout;

	UE_LOG(LogERRecycle, Log, TEXT("[StockPosition] close pnl=%+d payout=%d private=%d"), PnL, Payout, PrivateFunds);
	ActivePosition = FERStockPosition();
	SaveMarketState();
	OnMarketUpdated.Broadcast();
	return PnL;
}

FERStockEarningsReport UStockMarketSubsystem::ApplyRecycleMissionReport(const FRecycleMissionResult& Result)
{
	FERStockEarningsReport Report;
	Report.bValid = true;
	Report.MissionIndex = ++EarningsMissionCounter;
	Report.ExpectedRevenue = ExpectedMissionRevenue;
	Report.ActualRevenue = Result.RecoveredValue;

	const int32 PlayerIdx = GetPlayerCompanyIndex();
	if (!Companies.IsValidIndex(PlayerIdx))
	{
		LastEarningsReport = Report;
		return Report;
	}

	FERStockCompanyData& Iris = Companies[PlayerIdx];
	Report.PriceBefore = Iris.CurrentPrice;

	// 1) 核心预期差 + 事故冲击计算
	const double RevenueDelta = static_cast<double>(Result.RecoveredValue - ExpectedMissionRevenue)
		/ FMath::Max(100.0, static_cast<double>(ExpectedMissionRevenue));
	double ImpactPct = FMath::Clamp(RevenueDelta * 0.16, -0.22, 0.28);

	ImpactPct -= 0.035 * FMath::Min(Result.DamagedItemsCount, 4);
	if (!Result.bExtractedCleanly) { ImpactPct -= 0.08; }
	if (Result.bPlayerDowned)      { ImpactPct -= 0.10; }
	ImpactPct += 0.025 * FMath::Min(Result.EnemiesDestroyed, 4);
	ImpactPct = FMath::Clamp(ImpactPct, -0.35, 0.35);

	const double OldPrice = Iris.CurrentPrice;
	const double NewPrice = RoundTickPrice(FMath::Clamp(OldPrice * (1.0 + ImpactPct), 0.25, Iris.InitialPrice * 20.0));
	Iris.CurrentPrice = NewPrice;
	Iris.MeanRevertTarget = NewPrice;
	Iris.DayHigh = FMath::Max(Iris.DayHigh, NewPrice);
	Iris.DayLow = FMath::Min(Iris.DayLow, NewPrice);

	const int32 BigHands = FMath::Max(120, FMath::RoundToInt(480.0 * (1.0 + FMath::Abs(ImpactPct) * 6.0)));
	Iris.DayVolumeHands += BigHands;
	Iris.DayTurnover += static_cast<double>(BigHands) * 100.0 * NewPrice;

	// 在三档周期中注入放量财报 K 线，确保玩家能直观在图表上看到自己操盘的痕迹
	for (EERStockTimeframe TF : { EERStockTimeframe::Min1, EERStockTimeframe::Min15, EERStockTimeframe::Daily })
	{
		TArray<FERStockCandle>& Series = Iris.GetCandlesMutable(TF);
		if (TF == EERStockTimeframe::Min1)
		{
			MinuteCursor += 1;
			FERStockCandle Bar;
			Bar.Open = OldPrice;
			Bar.Close = NewPrice;
			Bar.High = FMath::Max(OldPrice, NewPrice) * 1.012;
			Bar.Low = FMath::Max(0.20, FMath::Min(OldPrice, NewPrice) * 0.988);
			Bar.Volume = BigHands;
			Bar.TimeLabel = FString::Printf(TEXT("%02d:%02d"), (MinuteCursor / 60) % 24, MinuteCursor % 60);
			Series.Add(MoveTemp(Bar));
			if (Series.Num() > MaxCandleHistory) { Series.RemoveAt(0); }
		}
		else if (Series.Num() > 0)
		{
			FERStockCandle& LastBar = Series.Last();
			LastBar.Close = NewPrice;
			LastBar.High = FMath::Max(LastBar.High, NewPrice);
			LastBar.Low = FMath::Min(LastBar.Low, NewPrice);
			LastBar.Volume += BigHands;
		}
	}

	RefreshOrderBook(Iris, LiveRng);
	PushRecentTrade(Iris, NewPrice, BigHands, NewPrice >= OldPrice);

	// 2) 证监会稽查怀疑度判定（惩罚空手秒退做空，奖励真实物理意外砸盘）
	float AuditDelta = -12.0f;
	bool bPenalty = false;
	if (ActivePosition.Type == EERStockPositionType::Short)
	{
		const bool bLazyThrow = (Result.SecondsUsed < 35 && Result.DamagedItemsCount == 0
			&& !Result.bPlayerDowned && Result.RecoveredValue < ExpectedMissionRevenue * 0.35);
		if (bLazyThrow)
		{
			AuditDelta = 42.0f;
		}
		else if (ImpactPct < -0.05)
		{
			AuditDelta = 6.0f;
		}
		else
		{
			AuditDelta = -8.0f;
		}
	}
	AuditSuspicion = FMath::Clamp(AuditSuspicion + AuditDelta, 0.0f, 100.0f);
	if (AuditSuspicion >= 100.0f)
	{
		bPenalty = true;
		PrivateFunds = FMath::RoundToInt(PrivateFunds * 0.5f);
		AuditSuspicion = 35.0f;
	}

	// 3) 持仓自动兑现结算
	int32 RealizedPnL = 0;
	if (ActivePosition.Type != EERStockPositionType::None)
	{
		RealizedPnL = ClosePosition();
	}

	// 4) 更新下轮市场预期
	ExpectedMissionRevenue = FMath::Clamp(
		FMath::RoundToInt(FMath::Lerp(static_cast<float>(ExpectedMissionRevenue), static_cast<float>(Result.RecoveredValue), 0.45f) + 20.0f),
		140, 680);

	Report.PriceAfter = NewPrice;
	Report.PriceImpactPct = ((NewPrice - OldPrice) / FMath::Max(0.01, OldPrice)) * 100.0;
	Report.RealizedPnL = RealizedPnL;
	Report.AuditDelta = AuditDelta;

	if (bPenalty)
	{
		Report.Headline = TEXT("证监会突击罚没！恶意消极做空触发半数私房钱冻结");
	}
	else if (Result.bPlayerDowned)
	{
		Report.Headline = TEXT("总裁战场失联引发恐慌抛售，市场信心重挫");
	}
	else if (ImpactPct >= 0.08)
	{
		Report.Headline = TEXT("虹膜财报大超预期！多头放量抢筹拉升");
	}
	else if (ImpactPct <= -0.06)
	{
		Report.Headline = TEXT("严重运输事故与业绩不及预期，空头趁势砸盘");
	}
	else
	{
		Report.Headline = TEXT("本轮回收业绩基本符合预期，股价窄幅震荡");
	}

	LastEarningsReport = Report;
	UE_LOG(LogERRecycle, Log, TEXT("[StockEarnings] expected=%d actual=%d impact=%+.1f%% price=%.2f->%.2f pnl=%+d private=%d audit=%.0f"),
		Report.ExpectedRevenue, Report.ActualRevenue, Report.PriceImpactPct,
		Report.PriceBefore, Report.PriceAfter, Report.RealizedPnL, PrivateFunds, AuditSuspicion);

	SaveMarketState();
	OnMarketUpdated.Broadcast();
	return Report;
}

bool UStockMarketSubsystem::TrySpendPrivateFunds(int32 Cost)
{
	if (Cost < 0 || PrivateFunds < Cost)
	{
		return false;
	}
	if (Cost == 0)
	{
		return true;
	}
	PrivateFunds -= Cost;
	UE_LOG(LogERRecycle, Log, TEXT("[StockMarket] spent private=%d remaining=%d"), Cost, PrivateFunds);
	SaveMarketState();
	OnMarketUpdated.Broadcast();
	return true;
}

void UStockMarketSubsystem::AddPrivateFunds(int32 Delta)
{
	if (Delta == 0) { return; }
	PrivateFunds = FMath::Max(0, PrivateFunds + Delta);
	SaveMarketState();
	OnMarketUpdated.Broadcast();
}

bool UStockMarketSubsystem::ReduceAuditSuspicion(float Delta)
{
	if (Delta <= 0.0f || AuditSuspicion <= 0.01f)
	{
		return false;
	}
	AuditSuspicion = FMath::Clamp(AuditSuspicion - Delta, 0.0f, 100.0f);
	UE_LOG(LogERRecycle, Log, TEXT("[StockMarket] audit suspicion reduced by %.1f -> %.1f"), Delta, AuditSuspicion);
	SaveMarketState();
	OnMarketUpdated.Broadcast();
	return true;
}

bool UStockMarketSubsystem::SaveMarketState()
{
	if (bVolatile) { return false; }

	UStockMarketSaveGame* Snapshot = NewObject<UStockMarketSaveGame>(this);
	if (!Snapshot) { return false; }
	Snapshot->PrivateFunds = PrivateFunds;
	Snapshot->AuditSuspicion = AuditSuspicion;
	Snapshot->ExpectedMissionRevenue = ExpectedMissionRevenue;
	Snapshot->EarningsMissionCounter = EarningsMissionCounter;
	Snapshot->SavedAtUnixTime = FDateTime::UtcNow().ToUnixTimestamp();

	const bool bOk = UGameplayStatics::SaveGameToSlot(Snapshot, GetSlotName(), 0);
	if (!bOk)
	{
		UE_LOG(LogERRecycle, Warning, TEXT("[StockMarket] save failed: %s"), *GetSlotName());
	}
	return bOk;
}

void UStockMarketSubsystem::LoadMarketState()
{
	if (!UGameplayStatics::DoesSaveGameExist(GetSlotName(), 0)) { return; }

	USaveGame* Loaded = UGameplayStatics::LoadGameFromSlot(GetSlotName(), 0);
	const UStockMarketSaveGame* Snapshot = Cast<UStockMarketSaveGame>(Loaded);
	if (!Snapshot)
	{
		UE_LOG(LogERRecycle, Warning, TEXT("[StockMarket] save exists but has unexpected class: %s"), *GetSlotName());
		return;
	}

	PrivateFunds = FMath::Max(0, Snapshot->PrivateFunds);
	AuditSuspicion = FMath::Clamp(Snapshot->AuditSuspicion, 0.0f, 100.0f);
	ExpectedMissionRevenue = FMath::Clamp(Snapshot->ExpectedMissionRevenue, 140, 680);
	EarningsMissionCounter = FMath::Max(0, Snapshot->EarningsMissionCounter);
	UE_LOG(LogERRecycle, Log, TEXT("[StockMarket] loaded private=%d audit=%.0f expected=%d"),
		PrivateFunds, AuditSuspicion, ExpectedMissionRevenue);
}
