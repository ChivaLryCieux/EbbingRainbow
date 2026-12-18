#include "Sanctum/SanctumCatalog.h"
#include "Core/ERLog.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"

namespace ER::Sanctum
{
namespace
{
	const FName GRoomRowNames[] = {
		TEXT("Arrival"), TEXT("Hollow"), TEXT("Abbey"), TEXT("Towers"), TEXT("Crypt"),
		TEXT("Garden"), TEXT("Gate"), TEXT("Reservoir"), TEXT("Archive"), TEXT("Theatre")
	};
	static_assert(UE_ARRAY_COUNT(GRoomRowNames) == int32(EHall::Count), "Room row names must match EHall");

	int32 HallIndexFromRowName(FName RowName)
	{
		for (int32 I = 0; I < int32(EHall::Count); ++I)
		{
			if (GRoomRowNames[I] == RowName) return I;
		}
		return INDEX_NONE;
	}

	template <typename TRow>
	const UDataTable* LoadTableSource(const TCHAR* CsvFileName, const TCHAR* AssetPath,
		TArray<FString>& OutProblems, FString& OutSourceTag, TStrongObjectPtr<UDataTable>& OutTransientHold)
	{
#if !UE_BUILD_SHIPPING
		const FString CsvPath = FPaths::ProjectContentDir() / TEXT("Sanctum/Data") / CsvFileName;
		FString CsvText;
		if (FPaths::FileExists(CsvPath) && FFileHelper::LoadFileToString(CsvText, *CsvPath))
		{
			UDataTable* Table = NewObject<UDataTable>(GetTransientPackage());
			Table->RowStruct = TRow::StaticStruct();
			OutProblems = Table->CreateTableFromCSVString(CsvText);
			if (OutProblems.IsEmpty() && !Table->GetRowNames().IsEmpty())
			{
				OutSourceTag = TEXT("CSV");
				OutTransientHold.Reset(Table);
				return Table;
			}
			UE_LOG(LogERWFC, Warning, TEXT("[Sanctum] CSV parse issues in %s: %d problems"),
				*CsvPath, OutProblems.Num());
			for (const FString& P : OutProblems)
			{
				UE_LOG(LogERWFC, Warning, TEXT("[Sanctum] CSV: %s"), *P);
			}
		}
#endif
		if (const UDataTable* Asset = LoadObject<UDataTable>(nullptr, AssetPath))
		{
			if (Asset->GetRowStruct() == TRow::StaticStruct() && !Asset->GetRowNames().IsEmpty())
			{
				OutSourceTag = TEXT("DataTable");
				return Asset;
			}
		}
		OutSourceTag = TEXT("BuiltIn");
		return nullptr;
	}

#if !UE_BUILD_SHIPPING
	FAutoConsoleCommand GCmdReloadCatalog(
		TEXT("Sanctum.ReloadCatalog"),
		TEXT("Reload DT_SanctumRooms/Relics/Enemies CSV or DataTable assets and validate."),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			FSanctumCatalog::Reload();
			FString Err;
			const bool bOk = FSanctumCatalog::Get().Validate(Err);
			UE_LOG(LogERWFC, Log, TEXT("[Sanctum] Catalog reloaded source=%s valid=%d %s"),
				*FSanctumCatalog::Get().GetSourceSummary(), int32(bOk), *Err);
		}));

	FAutoConsoleCommand GCmdDumpCatalog(
		TEXT("Sanctum.DumpCatalog"),
		TEXT("Dump loaded Sanctum room, relic, and enemy catalog entries."),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			const FSanctumCatalog& Cat = FSanctumCatalog::Get();
			UE_LOG(LogERWFC, Log, TEXT("[Sanctum] Catalog source=%s"), *Cat.GetSourceSummary());
			for (int32 I = 0; I < int32(EHall::Count); ++I)
			{
				const FSanctumRoomRow& R = Cat.GetRoom(EHall(I));
				UE_LOG(LogERWFC, Log, TEXT("  Room[%d] %s (%s): H=%d Half=%d..%d WFC=%d Reliquary=%d Roles=%s"),
					I, *GRoomRowNames[I].ToString(), *R.DisplayName, R.HeightCm, R.MinHalfCm, R.MaxHalfCm,
					int32(R.bHasSideAisleWFC), int32(R.bHasReliquary), *R.AllowedRoles);
			}
			for (int32 K = 0; K < Cat.GetRelicCount(); ++K)
			{
				const FSanctumRelicRow& Rel = Cat.GetRelics()[K];
				UE_LOG(LogERWFC, Log, TEXT("  Relic[%d] %s: %s (%s)"), Rel.OptionIndex, *Rel.DisplayName, *Rel.ShortEffect, *Rel.DetailedEffect);
			}
			for (int32 E = 0; E < Cat.GetEnemies().Num(); ++E)
			{
				const FSanctumEnemyRow& En = Cat.GetEnemies()[E];
				UE_LOG(LogERWFC, Log, TEXT("  Enemy[%s] %s (%s): Integ=%d Dmg=%d Cadence=%.2fs"),
					*Cat.GetEnemyIds()[E].ToString(), *En.DisplayName, *En.Archetype,
					En.BaseIntegrity, En.BaseDamage, En.CadenceSeconds);
			}
		}));
#endif
}

FSanctumCatalog::FSanctumCatalog()
{
	Load();
}

FSanctumCatalog& FSanctumCatalog::Mutable()
{
	static FSanctumCatalog Instance;
	return Instance;
}

const FSanctumCatalog& FSanctumCatalog::Get()
{
	return Mutable();
}

void FSanctumCatalog::Reload()
{
	Mutable().Load();
}

void FSanctumCatalog::InitDefaults()
{
	auto SetRoom = [&](EHall Hall, const TCHAR* Name, int32 Height, int32 MinH, int32 MaxH,
		bool bWFC, bool bReliquary, const TCHAR* Roles)
	{
		FSanctumRoomRow& R = Rooms[int32(Hall)];
		R = FSanctumRoomRow();
		R.DisplayName = Name;
		R.HeightCm = Height;
		R.MinHalfCm = MinH;
		R.MaxHalfCm = MaxH;
		R.bHasSideAisleWFC = bWFC;
		R.bHasReliquary = bReliquary;
		R.bHasSideChapel = true;
		R.AllowedRoles = Roles;
	};
	SetRoom(EHall::Arrival,   TEXT("降临室"),     950,  3000, 3000, false, false, TEXT("Start"));
	SetRoom(EHall::Hollow,    TEXT("中空圣殿"),   6400, 4000, 4000, false, false, TEXT("Fork"));
	SetRoom(EHall::Abbey,     TEXT("悬空修院"),   4000, 3400, 4000, true,  false, TEXT("Seal;Trial"));
	SetRoom(EHall::Towers,    TEXT("倒塔厅"),     7200, 3400, 4000, true,  true,  TEXT("Trial;Merge"));
	SetRoom(EHall::Crypt,     TEXT("地下回廊"),   2800, 3400, 4000, true,  false, TEXT("Seal;Trial"));
	SetRoom(EHall::Garden,    TEXT("银树花园"),   2800, 3200, 3200, false, false, TEXT("Rest"));
	SetRoom(EHall::Gate,      TEXT("终门"),       4800, 3400, 4000, false, false, TEXT("Exit"));
	SetRoom(EHall::Reservoir, TEXT("双渠水钟厅"), 3900, 3400, 4000, false, false, TEXT("Seal;Trial"));
	SetRoom(EHall::Archive,   TEXT("石碑档案馆"), 4600, 3400, 4000, false, false, TEXT("Seal;Trial"));
	SetRoom(EHall::Theatre,   TEXT("回声剧场"),   4200, 3400, 4000, false, false, TEXT("Seal;Trial"));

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

	EnemyIds.Reset();
	Enemies.Reset();
	{
		FSanctumEnemyRow Seal;
		Seal.DisplayName = TEXT("浮印");
		Seal.Archetype = TEXT("TargetCore");
		Seal.ThreatCost = 1;
		Seal.BaseIntegrity = 3;
		Seal.BaseDamage = 0;
		Seal.CadenceSeconds = 0.27f;
		Seal.ImplementationState = TEXT("Implemented");
		EnemyIds.Add(TEXT("FloatingSeal"));
		Enemies.Add(Seal);

		FSanctumEnemyRow Ring;
		Ring.DisplayName = TEXT("共鸣环");
		Ring.Archetype = TEXT("AreaHazard");
		Ring.ThreatCost = 1;
		Ring.BaseIntegrity = 0;
		Ring.BaseDamage = 12;
		Ring.CadenceSeconds = 1.30f;
		Ring.ImplementationState = TEXT("Implemented");
		EnemyIds.Add(TEXT("ResonanceRing"));
		Enemies.Add(Ring);

		FSanctumEnemyRow ConceptDrone;
		ConceptDrone.DisplayName = TEXT("游隼机兵");
		ConceptDrone.Archetype = TEXT("RoamSkirmisher");
		ConceptDrone.ThreatCost = 2;
		ConceptDrone.BaseIntegrity = 90;
		ConceptDrone.BaseDamage = 4;
		ConceptDrone.CadenceSeconds = 2.3f;
		ConceptDrone.ImplementationState = TEXT("Implemented");
		EnemyIds.Add(TEXT("DroneConcept"));
		Enemies.Add(ConceptDrone);

		FSanctumEnemyRow SciFiDrone;
		SciFiDrone.DisplayName = TEXT("重型哨卫");
		SciFiDrone.Archetype = TEXT("HeavySentinel");
		SciFiDrone.ThreatCost = 3;
		SciFiDrone.BaseIntegrity = 165;
		SciFiDrone.BaseDamage = 11;
		SciFiDrone.CadenceSeconds = 3.0f;
		SciFiDrone.ImplementationState = TEXT("Implemented");
		EnemyIds.Add(TEXT("SciFiDrone"));
		Enemies.Add(SciFiDrone);
	}
}

void FSanctumCatalog::Load()
{
	InitDefaults();

	// 1) Rooms
	{
		TArray<FString> Problems;
		TStrongObjectPtr<UDataTable> Hold;
		if (const UDataTable* Table = LoadTableSource<FSanctumRoomRow>(
			TEXT("DT_SanctumRooms.csv"),
			TEXT("/Game/Sanctum/Data/DT_SanctumRooms.DT_SanctumRooms"),
			Problems, RoomSource, Hold))
		{
			for (const FName& RowName : Table->GetRowNames())
			{
				const int32 Idx = HallIndexFromRowName(RowName);
				if (Idx == INDEX_NONE)
				{
					UE_LOG(LogERWFC, Warning, TEXT("[Sanctum] Unknown room row '%s' ignored"), *RowName.ToString());
					continue;
				}
				if (const FSanctumRoomRow* Row = Table->FindRow<FSanctumRoomRow>(RowName, TEXT("SanctumCatalog")))
				{
					Rooms[Idx] = *Row;
				}
			}
		}
	}

	// 2) Relics
	{
		TArray<FString> Problems;
		TStrongObjectPtr<UDataTable> Hold;
		if (const UDataTable* Table = LoadTableSource<FSanctumRelicRow>(
			TEXT("DT_SanctumRelics.csv"),
			TEXT("/Game/Sanctum/Data/DT_SanctumRelics.DT_SanctumRelics"),
			Problems, RelicSource, Hold))
		{
			TArray<FName> ParsedIds;
			TArray<FSanctumRelicRow> ParsedRows;
			for (const FName& RowName : Table->GetRowNames())
			{
				if (const FSanctumRelicRow* Row = Table->FindRow<FSanctumRelicRow>(RowName, TEXT("SanctumCatalog")))
				{
					if (Row->OptionIndex >= 1)
					{
						ParsedIds.Add(RowName);
						ParsedRows.Add(*Row);
					}
					else
					{
						UE_LOG(LogERWFC, Warning, TEXT("[Sanctum] Relic '%s' has invalid OptionIndex=%d"),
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
	}

	// 3) Enemies
	{
		TArray<FString> Problems;
		TStrongObjectPtr<UDataTable> Hold;
		if (const UDataTable* Table = LoadTableSource<FSanctumEnemyRow>(
			TEXT("DT_SanctumEnemies.csv"),
			TEXT("/Game/Sanctum/Data/DT_SanctumEnemies.DT_SanctumEnemies"),
			Problems, EnemySource, Hold))
		{
			TArray<FName> ParsedIds;
			TArray<FSanctumEnemyRow> ParsedRows;
			for (const FName& RowName : Table->GetRowNames())
			{
				if (const FSanctumEnemyRow* Row = Table->FindRow<FSanctumEnemyRow>(RowName, TEXT("SanctumCatalog")))
				{
					ParsedIds.Add(RowName);
					ParsedRows.Add(*Row);
				}
			}
			if (!ParsedRows.IsEmpty())
			{
				EnemyIds = MoveTemp(ParsedIds);
				Enemies = MoveTemp(ParsedRows);
			}
		}
	}
}

const FSanctumRoomRow& FSanctumCatalog::GetRoom(EHall Hall) const
{
	const int32 Idx = FMath::Clamp(int32(Hall), 0, int32(EHall::Count) - 1);
	return Rooms[Idx];
}

const FSanctumRelicRow& FSanctumCatalog::GetRelic(int32 OptionIndex) const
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

const FSanctumRelicRow* FSanctumCatalog::FindRelic(FName RelicId) const
{
	for (int32 I = 0; I < RelicIds.Num(); ++I)
	{
		if (RelicIds[I] == RelicId) return &Relics[I];
	}
	return nullptr;
}

const FSanctumRelicRow* FSanctumCatalog::FindRelicByOption(int32 OptionIndex) const
{
	for (const FSanctumRelicRow& R : Relics)
	{
		if (R.OptionIndex == OptionIndex) return &R;
	}
	return nullptr;
}

const FSanctumEnemyRow* FSanctumCatalog::FindEnemy(FName EnemyId) const
{
	for (int32 I = 0; I < EnemyIds.Num(); ++I)
	{
		if (EnemyIds[I] == EnemyId) return &Enemies[I];
	}
	return nullptr;
}

bool FSanctumCatalog::Validate(FString& OutError) const
{
	for (int32 I = 0; I < int32(EHall::Count); ++I)
	{
		const FSanctumRoomRow& R = Rooms[I];
		if (R.DisplayName.IsEmpty())
		{
			OutError = FString::Printf(TEXT("Room[%d] empty DisplayName"), I);
			return false;
		}
		if (R.HeightCm <= DoorHeight)
		{
			OutError = FString::Printf(TEXT("Room[%d] HeightCm=%d <= DoorHeight"), I, R.HeightCm);
			return false;
		}
		if (R.MinHalfCm < 3000 || R.MaxHalfCm > 4000 || R.MinHalfCm > R.MaxHalfCm ||
			(R.MinHalfCm % 200) != 0 || (R.MaxHalfCm % 200) != 0)
		{
			OutError = FString::Printf(TEXT("Room[%d] invalid Half range %d..%d"), I, R.MinHalfCm, R.MaxHalfCm);
			return false;
		}
	}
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
	if (Enemies.IsEmpty())
	{
		OutError = TEXT("Enemies table is empty");
		return false;
	}
	for (int32 I = 0; I < Enemies.Num(); ++I)
	{
		if (Enemies[I].DisplayName.IsEmpty())
		{
			OutError = FString::Printf(TEXT("Enemy[%d] empty DisplayName"), I);
			return false;
		}
	}
	const FSanctumEnemyRow* Seal = FindEnemy(TEXT("FloatingSeal"));
	const FSanctumEnemyRow* Ring = FindEnemy(TEXT("ResonanceRing"));
	if (!Seal || Seal->BaseIntegrity < 1 || !Ring || Ring->BaseDamage < 1 || Ring->CadenceSeconds <= 0.f)
	{
		OutError = TEXT("Missing or invalid FloatingSeal / ResonanceRing prototype rows");
		return false;
	}
	OutError.Reset();
	return true;
}

FString FSanctumCatalog::GetSourceSummary() const
{
	if (RoomSource == RelicSource && RelicSource == EnemySource)
	{
		return RoomSource;
	}
	return FString::Printf(TEXT("Rooms=%s,Relics=%s,Enemies=%s"), *RoomSource, *RelicSource, *EnemySource);
}
}
