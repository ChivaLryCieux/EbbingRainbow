#include "Campaign/Catalogs/ERRelicCatalog.h"
#include "Core/ERLog.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

namespace ER::Campaign
{
	FSimpleMulticastDelegate FERRelicCatalog::OnCatalogReloaded;

namespace
{
	const UDataTable* LoadRelicTableSource(
		TArray<FString>& OutProblems,
		FString& OutSourceTag,
		TStrongObjectPtr<UDataTable>& OutTransientHold)
	{
#if !UE_BUILD_SHIPPING
		const FString CsvPath = FPaths::ProjectContentDir() / TEXT("Sanctum/Data/DT_SanctumRelics.csv");
		FString CsvText;
		if (FPaths::FileExists(CsvPath) && FFileHelper::LoadFileToString(CsvText, *CsvPath))
		{
			UDataTable* Table = NewObject<UDataTable>(GetTransientPackage());
			Table->RowStruct = FSanctumRelicRow::StaticStruct();
			OutProblems = Table->CreateTableFromCSVString(CsvText);
			if (OutProblems.IsEmpty() && !Table->GetRowNames().IsEmpty())
			{
				OutSourceTag = TEXT("CSV");
				OutTransientHold.Reset(Table);
				return Table;
			}
			UE_LOG(LogERWFC, Warning, TEXT("[Campaign] CSV parse issues in %s: %d problems"),
				*CsvPath, OutProblems.Num());
			for (const FString& P : OutProblems)
			{
				UE_LOG(LogERWFC, Warning, TEXT("[Campaign] CSV: %s"), *P);
			}
		}
#endif
		constexpr TCHAR AssetPath[] = TEXT("/Game/Sanctum/Data/DT_SanctumRelics.DT_SanctumRelics");
		if (const UDataTable* Asset = LoadObject<UDataTable>(nullptr, AssetPath))
		{
			if (Asset->GetRowStruct() == FSanctumRelicRow::StaticStruct() && !Asset->GetRowNames().IsEmpty())
			{
				OutSourceTag = TEXT("DataTable");
				return Asset;
			}
		}
		OutSourceTag = TEXT("BuiltIn");
		return nullptr;
	}
}

FERRelicCatalog::FERRelicCatalog()
{
	Load();
}

FERRelicCatalog& FERRelicCatalog::Mutable()
{
	static FERRelicCatalog Instance;
	return Instance;
}

const FERRelicCatalog& FERRelicCatalog::Get()
{
	return Mutable();
}

void FERRelicCatalog::Reload()
{
	Mutable().Load();
	OnCatalogReloaded.Broadcast();
}

void FERRelicCatalog::InitDefaults()
{
	RelicIds.Reset();
	Relics.Reset();
	auto AddRelic = [&](FName Id, int32 Opt, const TCHAR* Name, const TCHAR* ShortEff, const TCHAR* DetailEff,
		const TCHAR* Icon, int32 P, int32 H, int32 V, int32 MaxV, int32 Heal)
	{
		FSanctumRelicRow R;
		R.OptionIndex = Opt;
		R.DisplayName = Name;
		R.ShortEffect = ShortEff;
		R.DetailedEffect = DetailEff;
		R.IconKind = Icon;
		R.PowerDelta = P;
		R.HasteDelta = H;
		R.VitalityDelta = V;
		R.MaxVigorDelta = MaxV;
		R.HealAmount = Heal;
		R.SourceTags = TEXT("TrialReward;Reliquary");
		RelicIds.Add(Id);
		Relics.Add(R);
	};
	AddRelic(TEXT("Prism"),       1, TEXT("棱镜"), TEXT("伤害 +9"),        TEXT("步枪单发伤害 +9"),     TEXT("Diamond"), 1, 0, 0, 0,  0);
	AddRelic(TEXT("Haste"),       2, TEXT("急拍"), TEXT("射速换弹 +18%"), TEXT("射速与换弹速率 +18%"), TEXT("Bars"),    0, 1, 0, 0,  0);
	AddRelic(TEXT("WhiteBranch"), 3, TEXT("白枝"), TEXT("生命 +30"),       TEXT("生命上限 +30，恢复 55"), TEXT("Cross"),   0, 0, 1, 30, 55);
}

void FERRelicCatalog::Load()
{
	InitDefaults();

	TArray<FString> Problems;
	TStrongObjectPtr<UDataTable> Hold;
	if (const UDataTable* Table = LoadRelicTableSource(Problems, RelicSource, Hold))
	{
		TArray<FName> ParsedIds;
		TArray<FSanctumRelicRow> ParsedRows;
		for (const FName& RowName : Table->GetRowNames())
		{
			if (const FSanctumRelicRow* Row = Table->FindRow<FSanctumRelicRow>(RowName, TEXT("ERRelicCatalog")))
			{
				if (Row->OptionIndex >= 1)
				{
					ParsedIds.Add(RowName);
					ParsedRows.Add(*Row);
				}
				else
				{
					UE_LOG(LogERWFC, Warning, TEXT("[Campaign] Relic '%s' has invalid OptionIndex=%d"),
						*RowName.ToString(), Row->OptionIndex);
				}
			}
		}
		if (!ParsedRows.IsEmpty())
		{
			RelicIds = MoveTemp(ParsedIds);
			Relics = MoveTemp(ParsedRows);
		}
	}
	RelicIndexById.Reset();
	RelicIndexByOption.Reset();
	RelicIndexById.Reserve(Relics.Num());
	RelicIndexByOption.Reserve(Relics.Num());
	for (int32 I = 0; I < Relics.Num(); ++I)
	{
		if (RelicIds.IsValidIndex(I))
		{
			RelicIndexById.Add(RelicIds[I], I);
		}
		RelicIndexByOption.Add(Relics[I].OptionIndex, I);
	}
}

const FSanctumRelicRow& FERRelicCatalog::GetRelic(int32 OptionIndex) const
{
	if (const FSanctumRelicRow* Found = FindRelicByOption(OptionIndex))
	{
		return *Found;
	}
	if (!Relics.IsEmpty())
	{
		const int32 Idx = FMath::Clamp(OptionIndex - 1, 0, Relics.Num() - 1);
		return Relics[Idx];
	}
	static const FSanctumRelicRow EmptyRelic;
	return EmptyRelic;
}

const FSanctumRelicRow* FERRelicCatalog::FindRelic(FName RelicId) const
{
	if (const int32* Idx = RelicIndexById.Find(RelicId))
	{
		return Relics.IsValidIndex(*Idx) ? &Relics[*Idx] : nullptr;
	}
	return nullptr;
}

const FSanctumRelicRow* FERRelicCatalog::FindRelicByOption(int32 OptionIndex) const
{
	if (const int32* Idx = RelicIndexByOption.Find(OptionIndex))
	{
		return Relics.IsValidIndex(*Idx) ? &Relics[*Idx] : nullptr;
	}
	return nullptr;
}

bool FERRelicCatalog::Validate(FString& OutError) const
{
	if (Relics.Num() < 3)
	{
		OutError = TEXT("Relics table must have at least 3 rows");
		return false;
	}
	TSet<int32> SeenOptionIndices;
	for (int32 I = 0; I < Relics.Num(); ++I)
	{
		const FSanctumRelicRow& R = Relics[I];
		if (R.DisplayName.IsEmpty() || R.ShortEffect.IsEmpty() || R.OptionIndex < 1 || SeenOptionIndices.Contains(R.OptionIndex))
		{
			OutError = FString::Printf(TEXT("Relic[%d] invalid metadata"), I);
			return false;
		}
		SeenOptionIndices.Add(R.OptionIndex);
	}
	OutError.Reset();
	return true;
}
}
