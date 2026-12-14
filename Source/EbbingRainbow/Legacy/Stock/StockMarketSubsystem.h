// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Legacy/DroneSystem/RecycleTypes.h"
#include "GameFramework/SaveGame.h"
#include "Legacy/Stock/StockMarketTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "StockMarketSubsystem.generated.h"

/** 虹膜股市双轨资金与财报预期轻量存档（独立于银河战役检查点）。 */
UCLASS()
class EBBINGRAINBOW_API UStockMarketSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY()
	int32 PrivateFunds = 1000;

	UPROPERTY()
	float AuditSuspicion = 0.0f;

	UPROPERTY()
	int32 ExpectedMissionRevenue = 220;

	UPROPERTY()
	int32 EarningsMissionCounter = 0;

	UPROPERTY()
	int64 SavedAtUnixTime = 0;
};

/**
 * 银河证券实时行情与市值竞价子系统:
 *  - 维护三家上市公司（银河共享单车集团、帝国核武器美容公司、虹膜基金会）的真实量级市值与多周期 K 线;
 *  - 通过 CoreTicker 每 0.5 秒推进一次带均值回归的实时竞价跳动，刷新五档盘口与逐笔成交;
 *  - 跨关卡存活于 GameInstance。
 */
UCLASS()
class EBBINGRAINBOW_API UStockMarketSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UStockMarketSubsystem* Get(const UObject* WorldContextObject);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	const TArray<FERStockCompanyData>& GetCompanies() const { return Companies; }
	const FERStockCompanyData* GetCompany(int32 CompanyIndex) const;
	TArray<int32> GetRankedCompanyIndices() const;
	double GetTotalMarketCap() const;

	// ---- 双轨金融与财报联动 ----
	int32 GetPlayerCompanyIndex() const { return 2; }
	int32 GetPrivateFunds() const { return PrivateFunds; }
	int32 GetExpectedMissionRevenue() const { return ExpectedMissionRevenue; }
	float GetAuditSuspicion() const { return AuditSuspicion; }
	const FERStockPosition& GetActivePosition() const { return ActivePosition; }
	const FERStockEarningsReport& GetLastEarningsReport() const { return LastEarningsReport; }
	double GetActivePositionUnrealizedPnL() const;

	bool OpenPosition(EERStockPositionType Direction, int32 StakeAmount = 500, float Leverage = 2.0f);
	int32 ClosePosition();
	FERStockEarningsReport ApplyRecycleMissionReport(const FRecycleMissionResult& Result);

	bool TrySpendPrivateFunds(int32 Cost);
	void AddPrivateFunds(int32 Delta);
	bool ReduceAuditSuspicion(float Delta);

#if WITH_DEV_AUTOMATION_TESTS
	void SetAuditSuspicionForTest(float InSuspicion) { AuditSuspicion = FMath::Clamp(InSuspicion, 0.0f, 100.0f); }
#endif

	UFUNCTION(BlueprintCallable, Category = "Stock")
	bool SaveMarketState();

	bool IsVolatile() const { return bVolatile; }

	FSimpleMulticastDelegate OnMarketUpdated;

private:
	bool HandleMarketTick(float DeltaTime);
	void InitializeCompanies();
	void GenerateHistoricalCandles(FERStockCompanyData& Company, FRandomStream& Rng);
	void BuildTimeframeHistory(
		TArray<FERStockCandle>& OutCandles,
		double AnchorClose,
		double Volatility,
		double BaseVolumeHands,
		EERStockTimeframe Timeframe,
		bool bBearishTail,
		FRandomStream& Rng) const;
	void RefreshOrderBook(FERStockCompanyData& Company, FRandomStream& Rng) const;
	void SeedInitialTrades(FERStockCompanyData& Company, FRandomStream& Rng) const;
	void PushRecentTrade(FERStockCompanyData& Company, double Price, int32 Hands, bool bIsBuy) const;
	FString FormatClockTime(int32 TotalSeconds) const;
	void LoadMarketState();
	static FString GetSlotName() { return TEXT("ER_StockMarket"); }

	TArray<FERStockCompanyData> Companies;
	FRandomStream LiveRng;
	FTSTicker::FDelegateHandle TickerHandle;

	double TickAccumulator = 0.0;
	double CandleRollAccumulator = 0.0;
	int32 SimulatedClockSeconds = 14 * 3600 + 32 * 60 + 18;
	int32 MinuteCursor = 14 * 60 + 32;

	int32 PrivateFunds = 1000;
	int32 ExpectedMissionRevenue = 220;
	float AuditSuspicion = 0.0f;
	int32 EarningsMissionCounter = 0;
	bool bVolatile = true;
	FERStockPosition ActivePosition;
	FERStockEarningsReport LastEarningsReport;
};
