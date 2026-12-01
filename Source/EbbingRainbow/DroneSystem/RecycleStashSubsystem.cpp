// Copyright Epic Games, Inc. All Rights Reserved.

#include "DroneSystem/RecycleStashSubsystem.h"

#include "Core/ERLog.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"

void URecycleStashSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	const UGameInstance* GameInstance = GetGameInstance();
	const FWorldContext* Context = GameInstance ? GameInstance->GetWorldContext() : nullptr;
	const bool bGameWorld = Context && Context->WorldType == EWorldType::Game;
	bVolatile = !bGameWorld || IsRunningDedicatedServer() || IsRunningCommandlet() || GIsAutomationTesting;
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
	for (const FRecycleJunkStock& Item : Result.Items)
	{
		if (Item.Count <= 0) { continue; }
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

bool URecycleStashSubsystem::SaveStash()
{
	if (bVolatile) { return false; }

	URecycleStashSaveGame* Snapshot = NewObject<URecycleStashSaveGame>(this);
	if (!Snapshot) { return false; }
	Snapshot->Items = GetStocks();
	Snapshot->CompletedMissions = CompletedMissions;
	Snapshot->SavedAtUnixTime = FDateTime::UtcNow().ToUnixTimestamp();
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
		FRecycleJunkStock& Stock = Stocks.FindOrAdd(Item.Type);
		Stock = Item;
	}
	CompletedMissions = Snapshot->CompletedMissions;
	UE_LOG(LogERRecycle, Log, TEXT("[RecycleStash] loaded %d items across %d missions"),
		GetTotalCount(), CompletedMissions);
}
