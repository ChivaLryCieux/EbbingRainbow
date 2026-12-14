// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/DroneSystem/RecycleStashSubsystem.h"

#include "Core/ERLog.h"
#include "Legacy/DroneSystem/RecycleUpgradeSubsystem.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Parse.h"

void URecycleStashSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	const UGameInstance* GameInstance = GetGameInstance();
	const FWorldContext* Context = GameInstance ? GameInstance->GetWorldContext() : nullptr;
	const bool bGameWorld = Context && Context->WorldType == EWorldType::Game;
	bVolatile = !bGameWorld || IsRunningDedicatedServer() || IsRunningCommandlet() || GIsAutomationTesting
		|| FParse::Param(FCommandLine::Get(), TEXT("RecycleSmoke"))
		|| FParse::Param(FCommandLine::Get(), TEXT("HallLoopSmoke"));
	if (!bVolatile)
	{
		LoadStash();
	}
}

URecycleStashSubsystem* URecycleStashSubsystem::Get(const UObject* WorldContextObject)
{
	if (!WorldContextObject || !GEngine) { return nullptr; }
	UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
	if (!World) { return nullptr; }
	UGameInstance* GI = World->GetGameInstance();
	return GI ? GI->GetSubsystem<URecycleStashSubsystem>() : nullptr;
}

void URecycleStashSubsystem::AddRecoveredItems(const FRecycleMissionResult& Result)
{
	LastMissionResult = Result;
	if (!Result.bValid) { return; }

	++CompletedMissions;
	Coins += FMath::Max(0, Result.RecoveredValue);
	for (const FRecycleJunkStock& Item : Result.Items)
	{
		if (Item.Count <= 0) { continue; }
		if (!ERecycleJunkCatalog::IsValidType(Item.Type))
		{
			UE_LOG(LogERRecycle, Error, TEXT("[RecycleStash] rejected invalid recovered type=%d"), static_cast<int32>(Item.Type));
			continue;
		}
		FRecycleJunkStock& Stock = Stocks.FindOrAdd(Item.Type);
		Stock.Type = Item.Type;
		Stock.Count += Item.Count;
		Stock.TotalValue += Item.TotalValue;
	}

	UE_LOG(LogERRecycle, Log, TEXT("[RecycleStash] mission recovered %d items / value %d; stash total %d items"),
		Result.RecoveredCount, Result.RecoveredValue, GetTotalCount());
	SaveStash();
}

int32 URecycleStashSubsystem::GetCount(ERecycleJunkType Type) const
{
	if (const FRecycleJunkStock* Found = Stocks.Find(Type))
	{
		return Found->Count;
	}
	return 0;
}

int32 URecycleStashSubsystem::GetTotalCount() const
{
	int32 Sum = 0;
	for (const TPair<ERecycleJunkType, FRecycleJunkStock>& Pair : Stocks)
	{
		Sum += Pair.Value.Count;
	}
	return Sum;
}

int32 URecycleStashSubsystem::GetTotalValue() const
{
	int32 Sum = 0;
	for (const TPair<ERecycleJunkType, FRecycleJunkStock>& Pair : Stocks)
	{
		Sum += Pair.Value.TotalValue;
	}
	return Sum;
}

TArray<FRecycleJunkStock> URecycleStashSubsystem::GetStocks() const
{
	TArray<FRecycleJunkStock> Out;
	for (ERecycleJunkType Type : ERecycleJunkCatalog::GetAllTypes())
	{
		if (const FRecycleJunkStock* Found = Stocks.Find(Type))
		{
			if (Found->Count > 0) { Out.Add(*Found); }
		}
	}
	return Out;
}

float URecycleStashSubsystem::GetResourceDays(ERecycleResourceKind Kind) const
{
	return Kind == ERecycleResourceKind::Oxygen ? OxygenDays : PowerDays;
}

void URecycleStashSubsystem::AddResourceDays(ERecycleResourceKind Kind, float Days)
{
	if (Kind == ERecycleResourceKind::Oxygen) { OxygenDays += Days; }
	else { PowerDays += Days; }
	SaveStash();
}

void URecycleStashSubsystem::ConsumeMissionUpkeep(float OxygenCost, float PowerCost)
{
	OxygenDays = FMath::Max(0.0f, OxygenDays - OxygenCost);
	PowerDays = FMath::Max(0.0f, PowerDays - PowerCost);
	UE_LOG(LogERRecycle, Log, TEXT("[RecycleStash] upkeep -%.1f O2 -%.1f Power -> O2=%.1f Power=%.1f"),
		OxygenCost, PowerCost, OxygenDays, PowerDays);
	SaveStash();
}

bool URecycleStashSubsystem::ConsumeStashItem(ERecycleJunkType Type)
{
	FRecycleJunkStock* Stock = Stocks.Find(Type);
	if (!Stock || Stock->Count <= 0) { return false; }

	// 旧库存保存的是实际完好运损混合后的累计估值，不按当前目录价重估或漂移。
	const int32 AverageItemValue = FMath::Max(0, FMath::RoundToInt(static_cast<double>(Stock->TotalValue) / Stock->Count));
	--Stock->Count;
	Stock->TotalValue = FMath::Max(0, Stock->TotalValue - AverageItemValue);
	if (Stock->Count <= 0)
	{
		Stocks.Remove(Type);
	}
	return true;
}

float URecycleStashSubsystem::InsertItemForResource(ERecycleJunkType Type, ERecycleResourceKind Kind, bool bFromStash)
{
	if (!ERecycleJunkCatalog::IsValidType(Type))
	{
		UE_LOG(LogERRecycle, Warning, TEXT("[HallResource] rejected invalid item type=%d"), static_cast<int32>(Type));
		return 0.0f;
	}
	if (bFromStash && !ConsumeStashItem(Type))
	{
		UE_LOG(LogERRecycle, Warning, TEXT("[HallResource] rejected stash item with missing stock: %s"), *ERecycleJunkCatalog::GetInfo(Type).DisplayName);
		return 0.0f;
	}

	const URecycleUpgradeSubsystem* Upgrades = GetGameInstance()
		? GetGameInstance()->GetSubsystem<URecycleUpgradeSubsystem>()
		: URecycleUpgradeSubsystem::Get(this);
	const float Efficiency = Upgrades ? Upgrades->GetHallMachineEfficiencyMultiplier() : 1.0f;
	const float Days = ERecycleJunkCatalog::GetInfo(Type).GetResourceDays(Kind) * Efficiency;
	if (Kind == ERecycleResourceKind::Oxygen) { OxygenDays += Days; }
	else { PowerDays += Days; }
	SaveStash();

	UE_LOG(LogERRecycle, Log, TEXT("[HallResource] insert %s -> %s +%.2f days (eff=%.2fx) total=%.1f stash=%d"),
		*ERecycleJunkCatalog::GetInfo(Type).DisplayName,
		Kind == ERecycleResourceKind::Oxygen ? TEXT("氧气") : TEXT("电量"),
		Days, Efficiency, GetResourceDays(Kind), GetTotalCount());
	return Days;
}

void URecycleStashSubsystem::AddCoins(int32 Delta)
{
	if (Delta == 0) { return; }
	Coins = FMath::Max(0, Coins + Delta);
	SaveStash();
}

bool URecycleStashSubsystem::TrySpendCoins(int32 Cost)
{
	if (Cost < 0 || Coins < Cost)
	{
		return false;
	}
	if (Cost == 0)
	{
		return true;
	}
	Coins -= Cost;
	UE_LOG(LogERRecycle, Log, TEXT("[RecycleStash] spent coins=%d remaining=%d"), Cost, Coins);
	SaveStash();
	return true;
}

void URecycleStashSubsystem::DebugSeedForSmoke()
{
	if (!bVolatile || GetTotalCount() > 0) { return; }

	for (const ERecycleJunkType Type : ERecycleJunkCatalog::GetAllTypes())
	{
		FRecycleJunkStock& Stock = Stocks.FindOrAdd(Type);
		Stock.Type = Type;
		Stock.Count = 1;
		Stock.TotalValue = ERecycleJunkCatalog::GetInfo(Type).BaseValue;
	}
	UE_LOG(LogERRecycle, Log, TEXT("[HallLoopSmoke] seeded all catalog types, stash items=%d"), GetTotalCount());
}

bool URecycleStashSubsystem::SaveStash()
{
	if (bVolatile) { return false; }

	URecycleStashSaveGame* Snapshot = NewObject<URecycleStashSaveGame>(this);
	if (!Snapshot) { return false; }
	Snapshot->Items = GetStocks();
	Snapshot->CompletedMissions = CompletedMissions;
	Snapshot->SavedAtUnixTime = FDateTime::UtcNow().ToUnixTimestamp();
	Snapshot->OxygenDays = OxygenDays;
	Snapshot->PowerDays = PowerDays;
	Snapshot->Coins = Coins;
	const bool bOk = UGameplayStatics::SaveGameToSlot(Snapshot, GetSlotName(), 0);
	if (!bOk)
	{
		UE_LOG(LogERRecycle, Warning, TEXT("[RecycleStash] save failed: %s"), *GetSlotName());
	}
	return bOk;
}

void URecycleStashSubsystem::LoadStash()
{
	Stocks.Reset();
	CompletedMissions = 0;
	if (!UGameplayStatics::DoesSaveGameExist(GetSlotName(), 0)) { return; }

	USaveGame* Loaded = UGameplayStatics::LoadGameFromSlot(GetSlotName(), 0);
	const URecycleStashSaveGame* Snapshot = Cast<URecycleStashSaveGame>(Loaded);
	if (!Snapshot)
	{
		UE_LOG(LogERRecycle, Warning, TEXT("[RecycleStash] save exists but has unexpected class: %s"), *GetSlotName());
		return;
	}

	for (const FRecycleJunkStock& Item : Snapshot->Items)
	{
		if (Item.Count <= 0) { continue; }
		if (!ERecycleJunkCatalog::IsValidType(Item.Type))
		{
			UE_LOG(LogERRecycle, Warning, TEXT("[RecycleStash] quarantined unknown saved type=%d count=%d"),
				static_cast<int32>(Item.Type), Item.Count);
			continue;
		}
		FRecycleJunkStock& Stock = Stocks.FindOrAdd(Item.Type);
		Stock = Item;
	}
	CompletedMissions = Snapshot->CompletedMissions;
	OxygenDays = Snapshot->OxygenDays;
	PowerDays = Snapshot->PowerDays;
	Coins = Snapshot->Coins;
	UE_LOG(LogERRecycle, Log, TEXT("[RecycleStash] loaded %d items across %d missions"),
		GetTotalCount(), CompletedMissions);
}
