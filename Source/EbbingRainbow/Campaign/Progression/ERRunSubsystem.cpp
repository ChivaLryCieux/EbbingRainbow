#include "Campaign/Progression/ERRunSubsystem.h"
#include "Campaign/Catalogs/ERRelicCatalog.h"
#include "Core/ERLog.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	struct FParsedTravelBuild
	{
		int32 Power = 0;
		int32 Haste = 0;
		int32 Vitality = 0;
		int32 Capacity = 100;
		int32 Vigor = 100;
	};

	FParsedTravelBuild ParseTravelBuildOptions(const FString& Options)
	{
		FParsedTravelBuild Result;
		Result.Power = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("Power"), 0), 0, 32);
		Result.Haste = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("Haste"), 0), 0, 32);
		Result.Vitality = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("Vitality"), 0), 0, 32);
		Result.Capacity = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("Capacity"), 100), 100, 2000);
		Result.Vigor = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("Vigor"), 100), 1, Result.Capacity);
		return Result;
	}
}

UERRunSubsystem* UERRunSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World)
	{
		return nullptr;
	}
	return World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UERRunSubsystem>() : nullptr;
}

void UERRunSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	CurrentState = FERRunSnapshot();
	LayerEntrySnapshot = FERRunSnapshot();
	CurrentLayerIndex = INDEX_NONE;
	bHasEntrySnapshot = false;
	CatalogReloadedHandle = ER::Campaign::FERRelicCatalog::OnCatalogReloaded.AddUObject(this, &UERRunSubsystem::RecalculateStats);
	RecalculateStats();
}

void UERRunSubsystem::Deinitialize()
{
	if (CatalogReloadedHandle.IsValid())
	{
		ER::Campaign::FERRelicCatalog::OnCatalogReloaded.Remove(CatalogReloadedHandle);
		CatalogReloadedHandle.Reset();
	}
	Super::Deinitialize();
}

void UERRunSubsystem::BeginNewCampaign(int32 Seed)
{
	CurrentState = FERRunSnapshot();
	CurrentState.CampaignSeed = Seed;
	CurrentState.Health = 100;
	CurrentState.MaxHealth = 100;
	CurrentState.bCampaignActive = true;
	LayerEntrySnapshot = CurrentState;
	CurrentLayerIndex = 0;
	bHasEntrySnapshot = true;
	RecalculateStats();
	OnHealthChanged.Broadcast(CurrentState.Health, CurrentState.MaxHealth);
	OnRelicsChanged.Broadcast();
}

void UERRunSubsystem::SyncFromLayerEntry(const FString& OptionsString, int32 LayerIndex, int32 ResolvedSeed)
{
	const bool bHasExplicitTravelBuild =
		UGameplayStatics::HasOption(OptionsString, TEXT("Power")) ||
		UGameplayStatics::HasOption(OptionsString, TEXT("Haste")) ||
		UGameplayStatics::HasOption(OptionsString, TEXT("Vitality")) ||
		UGameplayStatics::HasOption(OptionsString, TEXT("Capacity")) ||
		UGameplayStatics::HasOption(OptionsString, TEXT("Vigor"));
	const bool bForceReset = UGameplayStatics::HasOption(OptionsString, TEXT("ResetRun"));

	if (bForceReset)
	{
		BeginNewCampaign(ResolvedSeed);
	}
	else if (!CurrentState.bCampaignActive || (bHasExplicitTravelBuild && CurrentLayerIndex == INDEX_NONE))
	{
		const FParsedTravelBuild Parsed = ParseTravelBuildOptions(OptionsString);
		CurrentState = FERRunSnapshot();
		CurrentState.CampaignSeed = ResolvedSeed;
		CurrentState.Power = Parsed.Power;
		CurrentState.Haste = Parsed.Haste;
		CurrentState.Vitality = Parsed.Vitality;
		CurrentState.MaxHealth = Parsed.Capacity;
		CurrentState.Health = Parsed.Vigor;
		CurrentState.Pressure = 0;
		CurrentState.bCampaignActive = true;
		PopulateDefaultStacksFromLegacyCounters();
	}
	else
	{
		CurrentState.CampaignSeed = ResolvedSeed;
		if (CurrentLayerIndex != LayerIndex)
		{
			CurrentState.Pressure = 0;
		}
		if (bHasExplicitTravelBuild && CurrentLayerIndex != LayerIndex)
		{
			// Ensure legacy travel URLs that alter build stats stay consistent if modified externally.
			const FParsedTravelBuild Parsed = ParseTravelBuildOptions(OptionsString);
			if (Parsed.Power > CurrentState.Power || Parsed.Haste > CurrentState.Haste || Parsed.Vitality > CurrentState.Vitality)
			{
				CurrentState.Power = Parsed.Power;
				CurrentState.Haste = Parsed.Haste;
				CurrentState.Vitality = Parsed.Vitality;
				CurrentState.MaxHealth = Parsed.Capacity;
				CurrentState.Health = Parsed.Vigor;
				PopulateDefaultStacksFromLegacyCounters();
			}
		}
	}

	if (!bHasEntrySnapshot || CurrentLayerIndex != LayerIndex)
	{
		LayerEntrySnapshot = CurrentState;
		bHasEntrySnapshot = true;
	}
	CurrentLayerIndex = LayerIndex;

	RecalculateStats();
	OnHealthChanged.Broadcast(CurrentState.Health, CurrentState.MaxHealth);
	OnRelicsChanged.Broadcast();
}

void UERRunSubsystem::RestoreLayerEntrySnapshot(int32 NewSeed)
{
	if (bHasEntrySnapshot)
	{
		CurrentState = LayerEntrySnapshot;
	}
	else
	{
		CurrentState = FERRunSnapshot();
	}
	CurrentState.bCampaignActive = true;
	CurrentState.CampaignSeed = NewSeed;
	RecalculateStats();
	OnHealthChanged.Broadcast(CurrentState.Health, CurrentState.MaxHealth);
	OnRelicsChanged.Broadcast();
}

void UERRunSubsystem::EndCampaign()
{
	CurrentState = FERRunSnapshot();
	LayerEntrySnapshot = FERRunSnapshot();
	CurrentLayerIndex = INDEX_NONE;
	bHasEntrySnapshot = false;
	RecalculateStats();
}

int32 UERRunSubsystem::ApplyDamage(int32 Amount)
{
#if !UE_BUILD_SHIPPING
	if (bGodMode)
	{
		return 0;
	}
#endif
	if (Amount <= 0 || CurrentState.Health <= 0)
	{
		return 0;
	}
	const int32 Prev = CurrentState.Health;
	CurrentState.Health = FMath::Max(0, CurrentState.Health - Amount);
	const int32 Delta = Prev - CurrentState.Health;
	OnHealthChanged.Broadcast(CurrentState.Health, CurrentState.MaxHealth);
	OnPlayerDamaged.Broadcast(Delta);
	if (CurrentState.Health <= 0)
	{
		OnPlayerDied.Broadcast();
	}
	return Delta;
}

#if !UE_BUILD_SHIPPING
void UERRunSubsystem::SetGodMode(bool bEnabled)
{
	bGodMode = bEnabled;
	if (bGodMode && CurrentState.Health > 0 && CurrentState.Health < CurrentState.MaxHealth)
	{
		HealToFull();
	}
}
#endif

void UERRunSubsystem::Heal(int32 Amount)
{
	if (Amount <= 0 || CurrentState.Health <= 0)
	{
		return;
	}
	const int32 Prev = CurrentState.Health;
	CurrentState.Health = FMath::Min(CurrentState.MaxHealth, CurrentState.Health + Amount);
	if (CurrentState.Health != Prev)
	{
		OnHealthChanged.Broadcast(CurrentState.Health, CurrentState.MaxHealth);
	}
}

void UERRunSubsystem::HealToFull()
{
	if (CurrentState.Health <= 0)
	{
		return;
	}
	if (CurrentState.Health != CurrentState.MaxHealth)
	{
		CurrentState.Health = CurrentState.MaxHealth;
		OnHealthChanged.Broadcast(CurrentState.Health, CurrentState.MaxHealth);
	}
}

bool UERRunSubsystem::ApplyRelicByOption(int32 OptionIndex)
{
	const auto& Cat = ER::Campaign::FERRelicCatalog::Get();
	const int32 Count = Cat.GetRelicCount();
	if (Count <= 0)
	{
		return false;
	}
	const auto& Ids = Cat.GetRelicIds();
	const auto& Rows = Cat.GetRelics();
	for (int32 I = 0; I < Rows.Num(); ++I)
	{
		if (Rows[I].OptionIndex == OptionIndex && Ids.IsValidIndex(I))
		{
			return ApplyRelicById(Ids[I]);
		}
	}
	return false;
}

bool UERRunSubsystem::ApplyRelicById(FName RelicId)
{
	const auto& Cat = ER::Campaign::FERRelicCatalog::Get();
	const FSanctumRelicRow* Relic = Cat.FindRelic(RelicId);
	if (!Relic)
	{
		return false;
	}

	int32& Stacks = CurrentState.RelicStacks.FindOrAdd(RelicId);
	++Stacks;

	CurrentState.Power += Relic->PowerDelta;
	CurrentState.Haste += Relic->HasteDelta;
	CurrentState.Vitality += Relic->VitalityDelta;
	CurrentState.MaxHealth = FMath::Clamp(CurrentState.MaxHealth + Relic->MaxVigorDelta, 1, 2000);
	CurrentState.Health = FMath::Min(CurrentState.MaxHealth, CurrentState.Health + Relic->HealAmount);

	RecalculateStats();
	OnHealthChanged.Broadcast(CurrentState.Health, CurrentState.MaxHealth);
	OnRelicsChanged.Broadcast();
	return true;
}

TArray<int32> UERRunSubsystem::RollRelicOptionIndices(int32 Count, FName LayerTag, FRandomStream& Rng) const
{
	const auto& Cat = ER::Campaign::FERRelicCatalog::Get();
	const auto& Rows = Cat.GetRelics();
	TArray<int32> Pool;
	const FString LayerStr = LayerTag.IsNone() ? FString() : LayerTag.ToString();

	for (const FSanctumRelicRow& Row : Rows)
	{
		if (!LayerStr.IsEmpty() && !Row.AllowedLayers.IsEmpty())
		{
			TArray<FString> Tokens;
			Row.AllowedLayers.ParseIntoArray(Tokens, TEXT(","), true);
			bool bAllowed = false;
			for (FString& Tok : Tokens)
			{
				Tok.TrimStartAndEndInline();
				if (Tok.Equals(LayerStr, ESearchCase::IgnoreCase))
				{
					bAllowed = true;
					break;
				}
			}
			if (!bAllowed)
			{
				continue;
			}
		}
		Pool.Add(Row.OptionIndex);
	}

	if (Pool.Num() <= Count)
	{
		return Pool;
	}

	// Deterministic shuffle for larger relic catalogs.
	for (int32 I = Pool.Num() - 1; I > 0; --I)
	{
		const int32 J = Rng.RandRange(0, I);
		Pool.Swap(I, J);
	}
	Pool.SetNum(Count);
	return Pool;
}

void UERRunSubsystem::SetHealthAndMax(int32 NewHealth, int32 NewMaxHealth)
{
	CurrentState.MaxHealth = FMath::Clamp(NewMaxHealth, 1, 2000);
	CurrentState.Health = FMath::Clamp(NewHealth, 0, CurrentState.MaxHealth);
	OnHealthChanged.Broadcast(CurrentState.Health, CurrentState.MaxHealth);
}

void UERRunSubsystem::SetLegacyBuildCounters(int32 InPower, int32 InHaste, int32 InVitality)
{
	CurrentState.Power = FMath::Max(0, InPower);
	CurrentState.Haste = FMath::Max(0, InHaste);
	CurrentState.Vitality = FMath::Max(0, InVitality);
	PopulateDefaultStacksFromLegacyCounters();
	RecalculateStats();
	OnRelicsChanged.Broadcast();
}

void UERRunSubsystem::AddPressure(int32 Delta)
{
	CurrentState.Pressure = FMath::Max(0, CurrentState.Pressure + Delta);
}

void UERRunSubsystem::SetPressure(int32 NewPressure)
{
	CurrentState.Pressure = FMath::Max(0, NewPressure);
}

FString UERRunSubsystem::BuildTravelOptions(int32 Seed) const
{
	return FString::Printf(TEXT("SanctumSeed=%d?Power=%d?Haste=%d?Vitality=%d?Capacity=%d?Vigor=%d"),
		Seed, CurrentState.Power, CurrentState.Haste, CurrentState.Vitality, CurrentState.MaxHealth, CurrentState.Health);
}

void UERRunSubsystem::TravelToSanctum(const UObject* WorldContextObject, int32 Seed)
{
	if (!CurrentState.bCampaignActive)
	{
		BeginNewCampaign(Seed);
	}
	const FString Options = Seed > 0 ? BuildTravelOptions(Seed) : FString();
	UGameplayStatics::OpenLevel(WorldContextObject, TEXT("/Game/Battle/Maps/Lvl_Sanctum"), true, Options);
}

void UERRunSubsystem::TravelToNature(const UObject* WorldContextObject, int32 Seed)
{
	CurrentState.Pressure = 0;
	UGameplayStatics::OpenLevel(WorldContextObject, TEXT("/Game/Battle/Maps/Lvl_Woodland"), true, BuildTravelOptions(Seed));
}

void UERRunSubsystem::TravelToOrbital(const UObject* WorldContextObject, int32 Seed, bool bFromNature)
{
	CurrentState.Pressure = 0;
	FString Opts = BuildTravelOptions(Seed);
	if (bFromNature)
	{
		Opts += TEXT("?FromNature=1");
	}
	UGameplayStatics::OpenLevel(WorldContextObject, TEXT("/Game/Battle/Maps/Lvl_Cosmos"), true, Opts);
}

void UERRunSubsystem::ReturnToHall(const UObject* WorldContextObject)
{
	EndCampaign();
	// Lvl_Hall 已移除：大厅基地位于 Lvl_Cosmos 的 Oasis 生态筒内，直接回到大厅出生点。
	UGameplayStatics::OpenLevel(WorldContextObject, TEXT("/Game/Battle/Maps/Lvl_Cosmos"), true, TEXT("HallBase=1"));
}

void UERRunSubsystem::RecalculateStats()
{
	FERComputedStats Next;
	float ExtraDamage = 0.f;
	float ExtraFireRate = 0.f;
	float ExtraReload = 0.f;
	float ExtraMoveSpeed = 0.f;
	float ExtraJetpackFuel = 0.f;
	int32 ExtraMagazine = 0;

	const auto& Cat = ER::Campaign::FERRelicCatalog::Get();
	for (const TPair<FName, int32>& Pair : CurrentState.RelicStacks)
	{
		if (Pair.Value <= 0)
		{
			continue;
		}
		if (const FSanctumRelicRow* Row = Cat.FindRelic(Pair.Key))
		{
			const float Count = float(Pair.Value);
			ExtraDamage += Row->DamageBonus * Count;
			ExtraFireRate += Row->FireRateMultBonus * Count;
			ExtraReload += Row->ReloadSpeedMultBonus * Count;
			ExtraMoveSpeed += Row->MoveSpeedMultBonus * Count;
			ExtraJetpackFuel += Row->JetpackFuelMultBonus * Count;
			ExtraMagazine += Row->MagazineBonus * Pair.Value;
		}
	}

	Next.WeaponDamage = FMath::Max(1.f, FERComputedStats::BaseWeaponDamage + 9.f * float(CurrentState.Power) + ExtraDamage);
	Next.FireRateMult = FMath::Max(0.25f, (1.f + 0.18f * float(CurrentState.Haste)) * (1.f + ExtraFireRate));
	Next.ReloadSpeedMult = FMath::Max(0.25f, (1.f + 0.18f * float(CurrentState.Haste)) * (1.f + ExtraReload));
	Next.MagazineBonus = FMath::Max(0, ExtraMagazine);
	Next.MoveSpeedMult = FMath::Clamp(1.f + ExtraMoveSpeed, 0.5f, 2.5f);
	Next.JetpackFuelMult = FMath::Clamp(1.f + ExtraJetpackFuel, 0.5f, 3.0f);

	ComputedStats = Next;
	OnStatsRecalculated.Broadcast(ComputedStats);
}

void UERRunSubsystem::PopulateDefaultStacksFromLegacyCounters()
{
	if (CurrentState.Power > 0)
	{
		CurrentState.RelicStacks.FindOrAdd(TEXT("Prism")) = CurrentState.Power;
	}
	if (CurrentState.Haste > 0)
	{
		CurrentState.RelicStacks.FindOrAdd(TEXT("Haste")) = CurrentState.Haste;
	}
	if (CurrentState.Vitality > 0)
	{
		CurrentState.RelicStacks.FindOrAdd(TEXT("WhiteBranch")) = CurrentState.Vitality;
	}
}
