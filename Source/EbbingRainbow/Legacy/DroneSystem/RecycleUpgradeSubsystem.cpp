// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/DroneSystem/RecycleUpgradeSubsystem.h"

#include "Core/ERLog.h"
#include "Legacy/DroneSystem/RecycleStashSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Parse.h"
#include "Legacy/Stock/StockMarketSubsystem.h"

namespace
{
#if !UE_BUILD_SHIPPING
	bool ParseUpgradeIdArg(const FString& Arg, ERecycleUpgradeId& OutId)
	{
		if (Arg.IsNumeric())
		{
			const int32 Raw = FCString::Atoi(*Arg);
			const ERecycleUpgradeId Candidate = static_cast<ERecycleUpgradeId>(Raw);
			if (ERecycleUpgradeCatalog::IsValidId(Candidate))
			{
				OutId = Candidate;
				return true;
			}
		}
		for (const ERecycleUpgradeId Id : ERecycleUpgradeCatalog::GetAllIds())
		{
			if (ERecycleUpgradeCatalog::GetInfo(Id).DisplayName.Equals(Arg))
			{
				OutId = Id;
				return true;
			}
		}
		return false;
	}
#endif
}

void URecycleUpgradeSubsystem::Initialize(FSubsystemCollectionBase& Collection)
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
		LoadUpgrades();
	}

#if !UE_BUILD_SHIPPING
	RegisterConsoleCommands();
#endif
}

void URecycleUpgradeSubsystem::Deinitialize()
{
#if !UE_BUILD_SHIPPING
	UnregisterConsoleCommands();
#endif
	Super::Deinitialize();
}

URecycleUpgradeSubsystem* URecycleUpgradeSubsystem::Get(const UObject* WorldContextObject)
{
	if (!WorldContextObject || !GEngine) { return nullptr; }
	const UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
	if (!World) { return nullptr; }
	UGameInstance* GI = World->GetGameInstance();
	return GI ? GI->GetSubsystem<URecycleUpgradeSubsystem>() : nullptr;
}

int32 URecycleUpgradeSubsystem::GetLevel(const ERecycleUpgradeId Id) const
{
	if (!ERecycleUpgradeCatalog::IsValidId(Id)) { return 0; }
	const int32 MaxLv = ERecycleUpgradeCatalog::GetInfo(Id).MaxLevel;
	const int32* Found = Levels.Find(Id);
	return Found ? FMath::Clamp(*Found, 0, MaxLv) : 0;
}

int32 URecycleUpgradeSubsystem::GetMaxLevel(const ERecycleUpgradeId Id) const
{
	return ERecycleUpgradeCatalog::IsValidId(Id) ? ERecycleUpgradeCatalog::GetInfo(Id).MaxLevel : 0;
}

bool URecycleUpgradeSubsystem::IsMaxLevel(const ERecycleUpgradeId Id) const
{
	const FRecycleUpgradeDef& Def = ERecycleUpgradeCatalog::GetInfo(Id);
	return !Def.bRepeatableService && GetLevel(Id) >= Def.MaxLevel;
}

int32 URecycleUpgradeSubsystem::GetNextCost(const ERecycleUpgradeId Id) const
{
	if (!ERecycleUpgradeCatalog::IsValidId(Id)) { return 0; }
	const FRecycleUpgradeDef& Def = ERecycleUpgradeCatalog::GetInfo(Id);
	return Def.GetCostForNextLevel(GetLevel(Id));
}

void URecycleUpgradeSubsystem::ResolveProviders(URecycleStashSubsystem*& OutStash, UStockMarketSubsystem*& OutMarket) const
{
	UGameInstance* GI = GetGameInstance();
	OutStash = GI ? GI->GetSubsystem<URecycleStashSubsystem>() : nullptr;
	OutMarket = GI ? GI->GetSubsystem<UStockMarketSubsystem>() : nullptr;
}

bool URecycleUpgradeSubsystem::CanPurchaseUpgrade(const ERecycleUpgradeId Id, FString* OutReason) const
{
	URecycleStashSubsystem* Stash = nullptr;
	UStockMarketSubsystem* Market = nullptr;
	ResolveProviders(Stash, Market);
	return CanPurchaseUpgradeWithProviders(Id, Stash, Market, OutReason);
}

bool URecycleUpgradeSubsystem::TryPurchaseUpgrade(const ERecycleUpgradeId Id, FString* OutReason)
{
	URecycleStashSubsystem* Stash = nullptr;
	UStockMarketSubsystem* Market = nullptr;
	ResolveProviders(Stash, Market);
	return TryPurchaseUpgradeWithProviders(Id, Stash, Market, OutReason);
}

bool URecycleUpgradeSubsystem::CanPurchaseUpgradeWithProviders(
	const ERecycleUpgradeId Id,
	const URecycleStashSubsystem* Stash,
	const UStockMarketSubsystem* Market,
	FString* OutReason) const
{
	auto Fail = [&](const TCHAR* Reason) -> bool
	{
		if (OutReason) { *OutReason = Reason; }
		return false;
	};

	if (!ERecycleUpgradeCatalog::IsValidId(Id))
	{
		return Fail(TEXT("未知改装项目"));
	}

	const FRecycleUpgradeDef& Def = ERecycleUpgradeCatalog::GetInfo(Id);
	const int32 CurrentLevel = GetLevel(Id);
	if (!Def.bRepeatableService && CurrentLevel >= Def.MaxLevel)
	{
		return Fail(TEXT("已达最高等级"));
	}

	if (Id == ERecycleUpgradeId::AuditPR)
	{
		if (!Market)
		{
			return Fail(TEXT("股市终端未就绪"));
		}
		if (Market->GetAuditSuspicion() <= 0.01f)
		{
			return Fail(TEXT("当前无稽查风险"));
		}
	}

	const int32 Cost = Def.GetCostForNextLevel(CurrentLevel);
	if (Cost <= 0)
	{
		return Fail(TEXT("当前不可购买"));
	}

	if (Def.Currency == ERecycleCurrencyTrack::CompanyCoins)
	{
		if (!Stash) { return Fail(TEXT("公司账簿未就绪")); }
		if (Stash->GetCoins() < Cost) { return Fail(TEXT("公司公账余额不足")); }
	}
	else
	{
		if (!Market) { return Fail(TEXT("股市终端未就绪")); }
		if (Market->GetPrivateFunds() < Cost) { return Fail(TEXT("私房钱余额不足")); }
	}

	if (OutReason) { OutReason->Reset(); }
	return true;
}

bool URecycleUpgradeSubsystem::TryPurchaseUpgradeWithProviders(
	const ERecycleUpgradeId Id,
	URecycleStashSubsystem* Stash,
	UStockMarketSubsystem* Market,
	FString* OutReason)
{
	if (!CanPurchaseUpgradeWithProviders(Id, Stash, Market, OutReason))
	{
		return false;
	}

	const FRecycleUpgradeDef& Def = ERecycleUpgradeCatalog::GetInfo(Id);
	const int32 CurrentLevel = GetLevel(Id);
	const int32 Cost = Def.GetCostForNextLevel(CurrentLevel);

	bool bPaid = false;
	if (Def.Currency == ERecycleCurrencyTrack::CompanyCoins)
	{
		bPaid = Stash && Stash->TrySpendCoins(Cost);
	}
	else
	{
		bPaid = Market && Market->TrySpendPrivateFunds(Cost);
	}
	if (!bPaid)
	{
		if (OutReason) { *OutReason = TEXT("扣款失败"); }
		return false;
	}

	if (Id == ERecycleUpgradeId::AuditPR)
	{
		if (Market)
		{
			Market->ReduceAuditSuspicion(GetAuditPRReductionAmount());
		}
		++AuditPRCount;
		UE_LOG(LogERRecycle, Log, TEXT("[RecycleUpgrade] purchased service=%s cost=%d count=%d"),
			*Def.DisplayName, Cost, AuditPRCount);
	}
	else
	{
		const int32 NextLevel = CurrentLevel + 1;
		Levels.FindOrAdd(Id) = NextLevel;
		UE_LOG(LogERRecycle, Log, TEXT("[RecycleUpgrade] upgraded %s lv %d->%d track=%s cost=%d"),
			*Def.DisplayName, CurrentLevel, NextLevel,
			*ERecycleUpgradeCatalog::GetCurrencyDisplayName(Def.Currency), Cost);
	}

	SaveUpgrades();
	OnUpgradesChanged.Broadcast();
	if (OutReason) { OutReason->Reset(); }
	return true;
}

bool URecycleUpgradeSubsystem::SetLevelForDebug(const ERecycleUpgradeId Id, const int32 NewLevel)
{
	if (!ERecycleUpgradeCatalog::IsValidId(Id)) { return false; }
	const FRecycleUpgradeDef& Def = ERecycleUpgradeCatalog::GetInfo(Id);
	if (Def.bRepeatableService) { return false; }

	const int32 Clamped = FMath::Clamp(NewLevel, 0, Def.MaxLevel);
	if (Clamped == 0)
	{
		Levels.Remove(Id);
	}
	else
	{
		Levels.FindOrAdd(Id) = Clamped;
	}
	SaveUpgrades();
	OnUpgradesChanged.Broadcast();
	return true;
}

void URecycleUpgradeSubsystem::ResetAllUpgrades()
{
	Levels.Reset();
	AuditPRCount = 0;
	SaveUpgrades();
	OnUpgradesChanged.Broadcast();
}

bool URecycleUpgradeSubsystem::SaveUpgrades()
{
	if (bVolatile) { return false; }

	URecycleUpgradeSaveGame* Snapshot = NewObject<URecycleUpgradeSaveGame>(this);
	if (!Snapshot) { return false; }
	Snapshot->Levels = Levels;
	Snapshot->AuditPRCount = AuditPRCount;
	Snapshot->SavedAtUnixTime = FDateTime::UtcNow().ToUnixTimestamp();

	const bool bOk = UGameplayStatics::SaveGameToSlot(Snapshot, GetSlotName(), 0);
	if (!bOk)
	{
		UE_LOG(LogERRecycle, Warning, TEXT("[RecycleUpgrade] save failed: %s"), *GetSlotName());
	}
	return bOk;
}

void URecycleUpgradeSubsystem::LoadUpgrades()
{
	Levels.Reset();
	AuditPRCount = 0;
	if (!UGameplayStatics::DoesSaveGameExist(GetSlotName(), 0)) { return; }

	USaveGame* Loaded = UGameplayStatics::LoadGameFromSlot(GetSlotName(), 0);
	const URecycleUpgradeSaveGame* Snapshot = Cast<URecycleUpgradeSaveGame>(Loaded);
	if (!Snapshot)
	{
		UE_LOG(LogERRecycle, Warning, TEXT("[RecycleUpgrade] save exists but has unexpected class: %s"), *GetSlotName());
		return;
	}

	for (const TPair<ERecycleUpgradeId, int32>& Pair : Snapshot->Levels)
	{
		if (!ERecycleUpgradeCatalog::IsValidId(Pair.Key))
		{
			UE_LOG(LogERRecycle, Warning, TEXT("[RecycleUpgrade] quarantined unknown saved id=%d"),
				static_cast<int32>(Pair.Key));
			continue;
		}
		const FRecycleUpgradeDef& Def = ERecycleUpgradeCatalog::GetInfo(Pair.Key);
		if (Def.bRepeatableService) { continue; }
		const int32 Clamped = FMath::Clamp(Pair.Value, 0, Def.MaxLevel);
		if (Clamped > 0)
		{
			Levels.Add(Pair.Key, Clamped);
		}
	}
	AuditPRCount = FMath::Max(0, Snapshot->AuditPRCount);
	UE_LOG(LogERRecycle, Log, TEXT("[RecycleUpgrade] loaded %d upgraded entries (auditPR=%d)"),
		Levels.Num(), AuditPRCount);
}

// ---- 1. 单兵暗夜装备 ----

float URecycleUpgradeSubsystem::GetCrouchMoveSpeed() const
{
	static constexpr float Table[] = { 310.0f, 355.0f, 400.0f, 440.0f };
	return Table[FMath::Clamp(GetLevel(ERecycleUpgradeId::StealthSuit), 0, 3)];
}

float URecycleUpgradeSubsystem::GetArmorDamageReduction() const
{
	static constexpr float Table[] = { 0.0f, 0.12f, 0.24f, 0.35f };
	return Table[FMath::Clamp(GetLevel(ERecycleUpgradeId::StealthSuit), 0, 3)];
}

float URecycleUpgradeSubsystem::GetStealthDetectionMultiplier() const
{
	static constexpr float Table[] = { 1.0f, 0.88f, 0.76f, 0.65f };
	return Table[FMath::Clamp(GetLevel(ERecycleUpgradeId::StealthSuit), 0, 3)];
}

int32 URecycleUpgradeSubsystem::GetSonicDecoyMaxCharges() const
{
	static constexpr int32 Table[] = { 0, 1, 2 };
	return Table[FMath::Clamp(GetLevel(ERecycleUpgradeId::SonicDecoy), 0, 2)];
}

float URecycleUpgradeSubsystem::GetSonicDecoyDurationSec() const
{
	static constexpr float Table[] = { 0.0f, 10.0f, 12.0f };
	return Table[FMath::Clamp(GetLevel(ERecycleUpgradeId::SonicDecoy), 0, 2)];
}

float URecycleUpgradeSubsystem::GetSonicDecoyAttractRadius() const
{
	static constexpr float Table[] = { 0.0f, 4500.0f, 5500.0f };
	return Table[FMath::Clamp(GetLevel(ERecycleUpgradeId::SonicDecoy), 0, 2)];
}

// ---- 2. 无人机编队与绞盘 ----

int32 URecycleUpgradeSubsystem::GetDroneFleetCap() const
{
	static constexpr int32 Table[] = { 2, 3, 4, 5 };
	return Table[FMath::Clamp(GetLevel(ERecycleUpgradeId::DroneFleetCap), 0, 3)];
}

float URecycleUpgradeSubsystem::GetWinchWindScale() const
{
	static constexpr float Table[] = { 1.0f, 0.75f, 0.50f, 0.28f };
	return Table[FMath::Clamp(GetLevel(ERecycleUpgradeId::GyroWinch), 0, 3)];
}

float URecycleUpgradeSubsystem::GetWinchDampingScale() const
{
	static constexpr float Table[] = { 1.0f, 1.35f, 1.75f, 2.20f };
	return Table[FMath::Clamp(GetLevel(ERecycleUpgradeId::GyroWinch), 0, 3)];
}

float URecycleUpgradeSubsystem::GetWinchImpactThresholdScale() const
{
	static constexpr float Table[] = { 1.0f, 1.18f, 1.38f, 1.60f };
	return Table[FMath::Clamp(GetLevel(ERecycleUpgradeId::GyroWinch), 0, 3)];
}

float URecycleUpgradeSubsystem::GetWinchFragileDamageScale() const
{
	static constexpr float Table[] = { 1.0f, 0.85f, 0.70f, 0.55f };
	return Table[FMath::Clamp(GetLevel(ERecycleUpgradeId::GyroWinch), 0, 3)];
}

float URecycleUpgradeSubsystem::GetDroneNoiseDetectMultiplier() const
{
	static constexpr float Table[] = { 1.0f, 0.74f, 0.52f };
	return Table[FMath::Clamp(GetLevel(ERecycleUpgradeId::SilentRotors), 0, 2)];
}

// ---- 3. 脉冲测向与侦察 ----

float URecycleUpgradeSubsystem::GetScanCooldownDuration() const
{
	static constexpr float Table[] = { 10.0f, 8.5f, 7.2f, 6.0f };
	return Table[FMath::Clamp(GetLevel(ERecycleUpgradeId::NarrowBeamScan), 0, 3)];
}

float URecycleUpgradeSubsystem::GetScanAlertRadius() const
{
	static constexpr float Table[] = { 7500.0f, 6000.0f, 4500.0f, 3000.0f };
	return Table[FMath::Clamp(GetLevel(ERecycleUpgradeId::NarrowBeamScan), 0, 3)];
}

float URecycleUpgradeSubsystem::GetScanRadius() const
{
	static constexpr float Table[] = { 8500.0f, 9200.0f, 10000.0f, 11000.0f };
	return Table[FMath::Clamp(GetLevel(ERecycleUpgradeId::NarrowBeamScan), 0, 3)];
}

// ---- 4. 经营与金融特权 ----

float URecycleUpgradeSubsystem::GetHallMachineEfficiencyMultiplier() const
{
	static constexpr float Table[] = { 1.0f, 1.25f, 1.50f, 1.80f };
	return Table[FMath::Clamp(GetLevel(ERecycleUpgradeId::HallEfficiency), 0, 3)];
}

int32 URecycleUpgradeSubsystem::GetStockPositionStakeCap() const
{
	static constexpr int32 Table[] = { 500, 900, 1500 };
	return Table[FMath::Clamp(GetLevel(ERecycleUpgradeId::HighLeverage), 0, 2)];
}

float URecycleUpgradeSubsystem::GetStockLeverage() const
{
	static constexpr float Table[] = { 2.0f, 2.75f, 3.5f };
	return Table[FMath::Clamp(GetLevel(ERecycleUpgradeId::HighLeverage), 0, 2)];
}

#if !UE_BUILD_SHIPPING
void URecycleUpgradeSubsystem::RegisterConsoleCommands()
{
	UnregisterConsoleCommands();
	TWeakObjectPtr<URecycleUpgradeSubsystem> WeakSelf(this);

	auto AddCmd = [&](const TCHAR* Name, const TCHAR* Help, auto Fn)
	{
		if (IConsoleObject* Existing = IConsoleManager::Get().FindConsoleObject(Name))
		{
			IConsoleManager::Get().UnregisterConsoleObject(Existing, false);
		}
		IConsoleObject* Cmd = IConsoleManager::Get().RegisterConsoleCommand(
			Name, Help, FConsoleCommandWithWorldAndArgsDelegate::CreateLambda(Fn), ECVF_Cheat);
		if (Cmd) { ConsoleCommands.Add(Cmd); }
	};

	AddCmd(TEXT("ER.UpgradeList"), TEXT("列出全部回收局外升级与当前双轨余额"),
		[WeakSelf](const TArray<FString>& Args, UWorld* World)
		{
			URecycleUpgradeSubsystem* Self = WeakSelf.Get();
			if (!Self && World) { Self = URecycleUpgradeSubsystem::Get(World); }
			if (!Self) { return; }

			URecycleStashSubsystem* Stash = nullptr;
			UStockMarketSubsystem* Market = nullptr;
			Self->ResolveProviders(Stash, Market);
			UE_LOG(LogERRecycle, Log, TEXT("[UpgradeCmd] 公账=%d 私房钱=%d 稽查=%.0f%% 编队上限=%d 蹲速=%.0f 冷却=%.1fs 加工倍率=%.2fx 仓位=%d/%.2fx"),
				Stash ? Stash->GetCoins() : 0,
				Market ? Market->GetPrivateFunds() : 0,
				Market ? Market->GetAuditSuspicion() : 0.0f,
				Self->GetDroneFleetCap(),
				Self->GetCrouchMoveSpeed(),
				Self->GetScanCooldownDuration(),
				Self->GetHallMachineEfficiencyMultiplier(),
				Self->GetStockPositionStakeCap(),
				Self->GetStockLeverage());

			for (const ERecycleUpgradeId Id : ERecycleUpgradeCatalog::GetAllIds())
			{
				const FRecycleUpgradeDef& Def = ERecycleUpgradeCatalog::GetInfo(Id);
				UE_LOG(LogERRecycle, Log, TEXT("  [%d] %s (%s/%s) Lv %d/%d 下级费用=%d"),
					static_cast<int32>(Id), *Def.DisplayName,
					*ERecycleUpgradeCatalog::GetTreeDisplayName(Def.Tree),
					*ERecycleUpgradeCatalog::GetCurrencyDisplayName(Def.Currency),
					Self->GetLevel(Id), Def.MaxLevel, Self->GetNextCost(Id));
			}
		});

	AddCmd(TEXT("ER.UpgradeBuy"), TEXT("按真实双轨扣费购买升级: ER.UpgradeBuy <Id或名称>"),
		[WeakSelf](const TArray<FString>& Args, UWorld* World)
		{
			URecycleUpgradeSubsystem* Self = WeakSelf.Get();
			if (!Self && World) { Self = URecycleUpgradeSubsystem::Get(World); }
			if (!Self || Args.Num() < 1) { return; }

			ERecycleUpgradeId Id;
			if (!ParseUpgradeIdArg(Args[0], Id))
			{
				UE_LOG(LogERRecycle, Warning, TEXT("[UpgradeCmd] 未知升级编号或名称: %s"), *Args[0]);
				return;
			}
			FString Reason;
			const bool bOk = Self->TryPurchaseUpgrade(Id, &Reason);
			UE_LOG(LogERRecycle, Log, TEXT("[UpgradeCmd] buy %s -> %s (%s)"),
				*ERecycleUpgradeCatalog::GetInfo(Id).DisplayName,
				bOk ? TEXT("成功") : TEXT("失败"), *Reason);
		});

	AddCmd(TEXT("ER.UpgradeSet"), TEXT("调试直接设置升级等级: ER.UpgradeSet <Id或名称> <Level>"),
		[WeakSelf](const TArray<FString>& Args, UWorld* World)
		{
			URecycleUpgradeSubsystem* Self = WeakSelf.Get();
			if (!Self && World) { Self = URecycleUpgradeSubsystem::Get(World); }
			if (!Self || Args.Num() < 2) { return; }

			ERecycleUpgradeId Id;
			if (!ParseUpgradeIdArg(Args[0], Id))
			{
				UE_LOG(LogERRecycle, Warning, TEXT("[UpgradeCmd] 未知升级编号或名称: %s"), *Args[0]);
				return;
			}
			const int32 Lv = FCString::Atoi(*Args[1]);
			Self->SetLevelForDebug(Id, Lv);
			UE_LOG(LogERRecycle, Log, TEXT("[UpgradeCmd] set %s -> Lv %d"),
				*ERecycleUpgradeCatalog::GetInfo(Id).DisplayName, Self->GetLevel(Id));
		});

	AddCmd(TEXT("ER.UpgradeGrant"), TEXT("调试增加资金: ER.UpgradeGrant <公账> <私房钱>"),
		[WeakSelf](const TArray<FString>& Args, UWorld* World)
		{
			URecycleUpgradeSubsystem* Self = WeakSelf.Get();
			if (!Self && World) { Self = URecycleUpgradeSubsystem::Get(World); }
			if (!Self || Args.Num() < 1) { return; }

			URecycleStashSubsystem* Stash = nullptr;
			UStockMarketSubsystem* Market = nullptr;
			Self->ResolveProviders(Stash, Market);
			const int32 AddCoins = FCString::Atoi(*Args[0]);
			const int32 AddPriv = Args.Num() >= 2 ? FCString::Atoi(*Args[1]) : 0;
			if (Stash && AddCoins != 0) { Stash->AddCoins(AddCoins); }
			if (Market && AddPriv != 0) { Market->AddPrivateFunds(AddPriv); }
			UE_LOG(LogERRecycle, Log, TEXT("[UpgradeCmd] grant 公账=%d 私房钱=%d"),
				Stash ? Stash->GetCoins() : 0, Market ? Market->GetPrivateFunds() : 0);
		});

	AddCmd(TEXT("ER.UpgradeReset"), TEXT("重置全部回收局外升级"),
		[WeakSelf](const TArray<FString>& Args, UWorld* World)
		{
			URecycleUpgradeSubsystem* Self = WeakSelf.Get();
			if (!Self && World) { Self = URecycleUpgradeSubsystem::Get(World); }
			if (!Self) { return; }
			Self->ResetAllUpgrades();
			UE_LOG(LogERRecycle, Log, TEXT("[UpgradeCmd] reset all upgrades"));
		});
}

void URecycleUpgradeSubsystem::UnregisterConsoleCommands()
{
	for (IConsoleObject* Cmd : ConsoleCommands)
	{
		if (Cmd)
		{
			IConsoleManager::Get().UnregisterConsoleObject(Cmd, false);
		}
	}
	ConsoleCommands.Reset();
}
#endif
