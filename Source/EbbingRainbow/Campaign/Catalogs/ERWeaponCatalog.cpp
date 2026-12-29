#include "Campaign/Catalogs/ERWeaponCatalog.h"
#include "Core/ERLog.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

namespace ER::Campaign
{
	FSimpleMulticastDelegate FERWeaponCatalog::OnCatalogReloaded;

namespace
{
	const UDataTable* LoadWeaponTableSource(
		TArray<FString>& OutProblems,
		FString& OutSourceTag,
		TStrongObjectPtr<UDataTable>& OutTransientHold)
	{
#if !UE_BUILD_SHIPPING
		const FString CsvPath = FPaths::ProjectContentDir() / TEXT("Weapons/Data/DT_Weapons.csv");
		FString CsvText;
		if (FPaths::FileExists(CsvPath) && FFileHelper::LoadFileToString(CsvText, *CsvPath))
		{
			UDataTable* Table = NewObject<UDataTable>(GetTransientPackage());
			Table->RowStruct = FERWeaponRow::StaticStruct();
			OutProblems = Table->CreateTableFromCSVString(CsvText);
			if (OutProblems.IsEmpty() && !Table->GetRowNames().IsEmpty())
			{
				OutSourceTag = TEXT("CSV");
				OutTransientHold.Reset(Table);
				return Table;
			}
			UE_LOG(LogERWFC, Warning, TEXT("[Weapon] CSV parse issues in %s: %d problems"),
				*CsvPath, OutProblems.Num());
			for (const FString& P : OutProblems)
			{
				UE_LOG(LogERWFC, Warning, TEXT("[Weapon] CSV: %s"), *P);
			}
		}
#endif
		constexpr TCHAR AssetPath[] = TEXT("/Game/Weapons/Data/DT_Weapons.DT_Weapons");
		if (const UDataTable* Asset = LoadObject<UDataTable>(nullptr, AssetPath))
		{
			if (Asset->GetRowStruct() == FERWeaponRow::StaticStruct() && !Asset->GetRowNames().IsEmpty())
			{
				OutSourceTag = TEXT("DataTable");
				return Asset;
			}
		}
		OutSourceTag = TEXT("BuiltIn");
		return nullptr;
	}
}

FERWeaponCatalog::FERWeaponCatalog()
{
	Load();
}

FERWeaponCatalog& FERWeaponCatalog::Mutable()
{
	static FERWeaponCatalog Instance;
	return Instance;
}

const FERWeaponCatalog& FERWeaponCatalog::Get()
{
	return Mutable();
}

void FERWeaponCatalog::Reload()
{
	Mutable().Load();
	OnCatalogReloaded.Broadcast();
}

void FERWeaponCatalog::InitDefaults()
{
	WeaponIds.Reset();
	Weapons.Reset();
	auto AddWeapon = [&](FName Id, FERWeaponRow Row)
	{
		WeaponIds.Add(Id);
		Weapons.Add(MoveTemp(Row));
	};

	{
		FERWeaponRow Row;
		Row.DisplayName = TEXT("无天穹");
		Row.Origin = TEXT("初始配枪");
		Row.Kind = EERWeaponKind::Rifle;
		Row.ShortDesc = TEXT("全自动步枪");
		Row.MeshPaths = TEXT("/Game/Fab/FPS_Guns_4K_-_Rifle_1/Rifle_1.Rifle_1");
		Row.VisualLocX = 0.f; Row.VisualLocY = 16.f; Row.VisualLocZ = -10.f;
		Row.VisualRotYaw = 180.f;
		Row.MuzzleX = 0.f; Row.MuzzleY = -46.5f; Row.MuzzleZ = 20.5f;
		Row.Damage = 24.f; Row.PelletCount = 1; Row.RefireRate = 0.115f;
		Row.MagazineSize = 30; Row.ReloadDuration = 1.65f; Row.SpreadDeg = 0.6f;
		Row.bFullAuto = true; Row.ProjectileSpeed = 6800.f; Row.ViewKickPitch = -0.22f;
		Row.bDefaultUnlocked = true; Row.SortOrder = 0;
		AddWeapon(TEXT("Rifle_1"), Row);
	}
	{
		FERWeaponRow Row;
		Row.DisplayName = TEXT("维护手枪");
		Row.Origin = TEXT("维护舱");
		Row.Kind = EERWeaponKind::Pistol;
		Row.ShortDesc = TEXT("半自动手枪");
		Row.MeshPaths = TEXT("/Game/Weapons/Pistol/Meshes/SM_Pistol.SM_Pistol");
		Row.VisualRotYaw = 90.f;
		Row.MuzzleX = 18.f; Row.MuzzleY = 0.f; Row.MuzzleZ = 4.f;
		Row.Damage = 48.f; Row.PelletCount = 1; Row.RefireRate = 0.30f;
		Row.MagazineSize = 12; Row.ReloadDuration = 1.35f; Row.SpreadDeg = 0.8f;
		Row.bFullAuto = false; Row.ProjectileSpeed = 6800.f; Row.ViewKickPitch = -0.55f;
		Row.bDefaultUnlocked = true; Row.SortOrder = 1;
		AddWeapon(TEXT("MaintPistol"), Row);
	}
	{
		FERWeaponRow Row;
		Row.DisplayName = TEXT("错层");
		Row.Origin = TEXT("赤砾星");
		Row.Kind = EERWeaponKind::LongGun;
		Row.ShortDesc = TEXT("八弹散射长枪");
		Row.MeshPaths = TEXT("/Game/Weapons/Generated/Caldera_Fault/SM_Caldera_Fault_Body.SM_Caldera_Fault_Body")
			TEXT(";/Game/Weapons/Generated/Caldera_Fault/SM_Caldera_Fault_Plate_L.SM_Caldera_Fault_Plate_L")
			TEXT(";/Game/Weapons/Generated/Caldera_Fault/SM_Caldera_Fault_Plate_R.SM_Caldera_Fault_Plate_R")
			TEXT(";/Game/Weapons/Generated/Caldera_Fault/SM_Caldera_Fault_Cell.SM_Caldera_Fault_Cell");
		Row.VisualRotYaw = 90.f;
		Row.MuzzleX = 55.f; Row.MuzzleY = 0.f; Row.MuzzleZ = 10.5f;
		Row.Damage = 12.f; Row.PelletCount = 8; Row.RefireRate = 0.64f;
		Row.MagazineSize = 6; Row.ReloadDuration = 2.10f; Row.SpreadDeg = 6.0f;
		Row.bFullAuto = true; Row.ProjectileSpeed = 6800.f; Row.ViewKickPitch = -1.1f;
		Row.bDefaultUnlocked = true; Row.SortOrder = 2;
		AddWeapon(TEXT("Caldera_Fault"), Row);
	}
	{
		FERWeaponRow Row;
		Row.DisplayName = TEXT("水门");
		Row.Origin = TEXT("Oasis");
		Row.Kind = EERWeaponKind::Pistol;
		Row.ShortDesc = TEXT("半自动手枪");
		Row.MeshPaths = TEXT("/Game/Weapons/Generated/Oasis_Sluice/SM_Oasis_Sluice_Body.SM_Oasis_Sluice_Body")
			TEXT(";/Game/Weapons/Generated/Oasis_Sluice/SM_Oasis_Sluice_Slide.SM_Oasis_Sluice_Slide")
			TEXT(";/Game/Weapons/Generated/Oasis_Sluice/SM_Oasis_Sluice_Cell.SM_Oasis_Sluice_Cell");
		Row.VisualRotYaw = 90.f;
		Row.MuzzleX = 18.3f; Row.MuzzleY = 0.f; Row.MuzzleZ = 5.8f;
		Row.Damage = 30.f; Row.PelletCount = 1; Row.RefireRate = 0.28f;
		Row.MagazineSize = 10; Row.ReloadDuration = 1.30f; Row.SpreadDeg = 1.0f;
		Row.bFullAuto = false; Row.ProjectileSpeed = 6800.f; Row.ViewKickPitch = -0.6f;
		Row.bDefaultUnlocked = true; Row.SortOrder = 3;
		AddWeapon(TEXT("Oasis_Sluice"), Row);
	}
	{
		FERWeaponRow Row;
		Row.DisplayName = TEXT("缺口");
		Row.Origin = TEXT("冰川星");
		Row.Kind = EERWeaponKind::LongGun;
		Row.ShortDesc = TEXT("精确长枪");
		Row.MeshPaths = TEXT("/Game/Weapons/Generated/Glacier_Lacuna/SM_Glacier_Lacuna_Body.SM_Glacier_Lacuna_Body")
			TEXT(";/Game/Weapons/Generated/Glacier_Lacuna/SM_Glacier_Lacuna_Bolt.SM_Glacier_Lacuna_Bolt")
			TEXT(";/Game/Weapons/Generated/Glacier_Lacuna/SM_Glacier_Lacuna_Cell.SM_Glacier_Lacuna_Cell")
			TEXT(";/Game/Weapons/Generated/Glacier_Lacuna/SM_Glacier_Lacuna_Fins.SM_Glacier_Lacuna_Fins");
		Row.VisualRotYaw = 90.f;
		Row.MuzzleX = 62.86f; Row.MuzzleY = 0.f; Row.MuzzleZ = 11.f;
		Row.Damage = 36.f; Row.PelletCount = 1; Row.RefireRate = 0.55f;
		Row.MagazineSize = 8; Row.ReloadDuration = 1.90f; Row.SpreadDeg = 0.4f;
		Row.bFullAuto = false; Row.ProjectileSpeed = 6800.f; Row.ViewKickPitch = -0.9f;
		Row.bDefaultUnlocked = true; Row.SortOrder = 4;
		AddWeapon(TEXT("Glacier_Lacuna"), Row);
	}
	{
		FERWeaponRow Row;
		Row.DisplayName = TEXT("辐条");
		Row.Origin = TEXT("Meridian");
		Row.Kind = EERWeaponKind::LongGun;
		Row.ShortDesc = TEXT("三弹连射长枪");
		Row.MeshPaths = TEXT("/Game/Weapons/Generated/Meridian_Spoke/SM_Meridian_Spoke_Body.SM_Meridian_Spoke_Body")
			TEXT(";/Game/Weapons/Generated/Meridian_Spoke/SM_Meridian_Spoke_Cell.SM_Meridian_Spoke_Cell")
			TEXT(";/Game/Weapons/Generated/Meridian_Spoke/SM_Meridian_Spoke_Ring.SM_Meridian_Spoke_Ring");
		Row.VisualRotYaw = 90.f;
		Row.MuzzleX = 40.41f; Row.MuzzleY = 0.f; Row.MuzzleZ = 9.8f;
		Row.Damage = 16.f; Row.PelletCount = 3; Row.RefireRate = 0.18f;
		Row.MagazineSize = 24; Row.ReloadDuration = 1.80f; Row.SpreadDeg = 2.5f;
		Row.bFullAuto = true; Row.ProjectileSpeed = 6800.f; Row.ViewKickPitch = -0.35f;
		Row.bDefaultUnlocked = true; Row.SortOrder = 5;
		AddWeapon(TEXT("Meridian_Spoke"), Row);
	}
	{
		FERWeaponRow Row;
		Row.DisplayName = TEXT("回声框");
		Row.Origin = TEXT("第五轨道圣匣");
		Row.Kind = EERWeaponKind::LongGun;
		Row.ShortDesc = TEXT("双弹长枪");
		Row.MeshPaths = TEXT("/Game/Weapons/Generated/Fifth_Echo/SM_Fifth_Echo_Body.SM_Fifth_Echo_Body")
			TEXT(";/Game/Weapons/Generated/Fifth_Echo/SM_Fifth_Echo_FrameOuter.SM_Fifth_Echo_FrameOuter")
			TEXT(";/Game/Weapons/Generated/Fifth_Echo/SM_Fifth_Echo_Frames.SM_Fifth_Echo_Frames")
			TEXT(";/Game/Weapons/Generated/Fifth_Echo/SM_Fifth_Echo_Cell.SM_Fifth_Echo_Cell");
		Row.VisualRotYaw = 90.f;
		Row.MuzzleX = 57.24f; Row.MuzzleY = 0.f; Row.MuzzleZ = 10.8f;
		Row.Damage = 20.f; Row.PelletCount = 2; Row.RefireRate = 0.22f;
		Row.MagazineSize = 18; Row.ReloadDuration = 1.70f; Row.SpreadDeg = 1.2f;
		Row.bFullAuto = true; Row.ProjectileSpeed = 6800.f; Row.ViewKickPitch = -0.4f;
		Row.bDefaultUnlocked = true; Row.SortOrder = 6;
		AddWeapon(TEXT("Fifth_Echo"), Row);
	}
	{
		FERWeaponRow Row;
		Row.DisplayName = TEXT("夕祷");
		Row.Origin = TEXT("第五轨道");
		Row.Kind = EERWeaponKind::Rifle;
		Row.ShortDesc = TEXT("默认制式脉冲步枪（C++ 兜底条目，与 DT_Weapons.csv 同步）");
		Row.MeshPaths = TEXT("/Game/Weapons/Generated/Fifth_Vesper/SM_Fifth_Vesper_Body.SM_Fifth_Vesper_Body");
		Row.VisualRotYaw = 90.f;
		Row.MuzzleX = 55.4f; Row.MuzzleY = 0.f; Row.MuzzleZ = 10.3f;
		Row.Damage = 17.f; Row.PelletCount = 1; Row.RefireRate = 0.082f;
		Row.MagazineSize = 36; Row.ReloadDuration = 1.85f; Row.SpreadDeg = 0.95f;
		Row.bFullAuto = true; Row.ProjectileSpeed = 7800.f; Row.ViewKickPitch = -0.17f;
		Row.ProjectileStyle = EERProjectileStyle::Crescent;
		Row.bDefaultUnlocked = true; Row.SortOrder = 7;
		AddWeapon(TEXT("Fifth_Vesper"), Row);
	}
}

void FERWeaponCatalog::Load()
{
	InitDefaults();

	TArray<FString> Problems;
	TStrongObjectPtr<UDataTable> Hold;
	if (const UDataTable* Table = LoadWeaponTableSource(Problems, WeaponSource, Hold))
	{
		TArray<FName> ParsedIds;
		TArray<FERWeaponRow> ParsedRows;
		for (const FName& RowName : Table->GetRowNames())
		{
			if (const FERWeaponRow* Row = Table->FindRow<FERWeaponRow>(RowName, TEXT("ERWeaponCatalog")))
			{
				if (!Row->DisplayName.IsEmpty() && !Row->MeshPaths.IsEmpty() &&
					Row->Damage > 0.f && Row->MagazineSize >= 1 && Row->RefireRate > 0.f)
				{
					ParsedIds.Add(RowName);
					ParsedRows.Add(*Row);
				}
				else
				{
					UE_LOG(LogERWFC, Warning, TEXT("[Weapon] Weapon '%s' has invalid row data"),
						*RowName.ToString());
				}
			}
		}
		if (!ParsedRows.IsEmpty())
		{
			WeaponIds = MoveTemp(ParsedIds);
			Weapons = MoveTemp(ParsedRows);
		}
	}

	TArray<int32> Order;
	Order.Reserve(Weapons.Num());
	for (int32 I = 0; I < Weapons.Num(); ++I)
	{
		Order.Add(I);
	}
	Order.Sort([this](int32 A, int32 B) { return Weapons[A].SortOrder < Weapons[B].SortOrder; });
	TArray<FName> SortedIds;
	TArray<FERWeaponRow> SortedRows;
	for (int32 Idx : Order)
	{
		SortedIds.Add(WeaponIds[Idx]);
		SortedRows.Add(Weapons[Idx]);
	}
	WeaponIds = MoveTemp(SortedIds);
	Weapons = MoveTemp(SortedRows);
	WeaponIndexById.Reset();
	WeaponIndexById.Reserve(WeaponIds.Num());
	for (int32 I = 0; I < WeaponIds.Num(); ++I)
	{
		WeaponIndexById.Add(WeaponIds[I], I);
	}
}

const FERWeaponRow* FERWeaponCatalog::FindWeapon(FName WeaponId) const
{
	if (const int32* Idx = WeaponIndexById.Find(WeaponId))
	{
		return Weapons.IsValidIndex(*Idx) ? &Weapons[*Idx] : nullptr;
	}
	return nullptr;
}

bool FERWeaponCatalog::Validate(FString& OutError) const
{
	if (Weapons.IsEmpty())
	{
		OutError = TEXT("Weapon table is empty");
		return false;
	}
	TSet<FName> SeenIds;
	for (int32 I = 0; I < Weapons.Num(); ++I)
	{
		const FERWeaponRow& Row = Weapons[I];
		if (SeenIds.Contains(WeaponIds[I]) || Row.DisplayName.IsEmpty() || Row.MeshPaths.IsEmpty() ||
			Row.Damage <= 0.f || Row.PelletCount < 1 || Row.MagazineSize < 1 ||
			Row.RefireRate <= 0.f || Row.ReloadDuration <= 0.f || Row.ProjectileSpeed <= 0.f)
		{
			OutError = FString::Printf(TEXT("Weapon[%d] invalid metadata"), I);
			return false;
		}
		SeenIds.Add(WeaponIds[I]);
	}
	OutError.Reset();
	return true;
}
}
