#include "Campaign/Tests/ERSmokeDriverSubsystem.h"

#if !UE_BUILD_SHIPPING
#include "Campaign/ERWeaponCatalog.h"
#include "Campaign/ERWeaponStation.h"
#include "Campaign/ERWeaponSubsystem.h"
#include "Core/ERLog.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Sanctum/SanctumCharacter.h"
#include "Sanctum/SanctumGameMode.h"
#include "Sanctum/SanctumRifle.h"
#include "TimerManager.h"

namespace
{
bool WeaponSmokeFail(const FString& Reason)
{
	UE_LOG(LogERWFC, Error, TEXT("[Weapon] FAIL %s"), *Reason);
	FPlatformMisc::RequestExit(false);
	return false;
}
}

void UERSmokeDriverSubsystem::TickWeaponSmoke(int32 Frame)
{
	UWorld* World = GetWorld();
	ASanctumGameMode* GM = World ? World->GetAuthGameMode<ASanctumGameMode>() : nullptr;
	if (!World || !GM)
	{
		return;
	}

	auto* PC = World->GetFirstPlayerController();
	auto* Hero = PC ? Cast<ASanctumCharacter>(PC->GetPawn()) : nullptr;
	auto* Rifle = Hero ? Hero->GetSanctumRifle() : nullptr;
	UERWeaponSubsystem* WeaponSub = UERWeaponSubsystem::Get(World);
	const ER::Campaign::FERWeaponCatalog& Catalog = ER::Campaign::FERWeaponCatalog::Get();

	auto Key = [PC](const FKey& K, bool Down)
	{
		if (PC)
		{
			PC->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), K,
				Down ? IE_Pressed : IE_Released, Down ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
		}
	};

	if (Frame == 0)
	{
		FString Error;
		if (!Catalog.Validate(Error) || Catalog.GetWeaponCount() != 7)
		{
			WeaponSmokeFail(FString::Printf(TEXT("catalog invalid count=%d err=%s"), Catalog.GetWeaponCount(), *Error));
			return;
		}
		for (int32 I = 0; I < Catalog.GetWeaponIds().Num(); ++I)
		{
			const FERWeaponRow& Row = Catalog.GetWeapons()[I];
			for (const FString& MeshPath : Row.GetMeshPathList())
			{
				if (!LoadObject<UStaticMesh>(nullptr, *MeshPath))
				{
					WeaponSmokeFail(FString::Printf(TEXT("mesh missing %s (%s)"), *MeshPath, *Catalog.GetWeaponIds()[I].ToString()));
					return;
				}
			}
		}
		if (!WeaponSub || WeaponSub->GetUnlockedWeaponCount() != 7 ||
			WeaponSub->GetEquippedWeaponId() != TEXT("Rifle_1") || !Hero || !Rifle ||
			Rifle->GetWeaponId() != TEXT("Rifle_1") || Rifle->GetMagazineSize() != 30)
		{
			WeaponSmokeFail(TEXT("initial equip/unlock state wrong"));
			return;
		}

		for (const FName& WeaponId : Catalog.GetWeaponIds())
		{
			const FERWeaponRow* Row = Catalog.FindWeapon(WeaponId);
			if (!WeaponSub->EquipWeapon(WeaponId) || Rifle->GetWeaponId() != WeaponId ||
				Rifle->GetMagazineSize() != Row->MagazineSize || Rifle->GetPelletCount() != Row->PelletCount)
			{
				WeaponSmokeFail(FString::Printf(TEXT("equip apply failed %s"), *WeaponId.ToString()));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Weapon] equipped %s mag=%d pellets=%d"), *WeaponId.ToString(),
				Rifle->GetMagazineSize(), Rifle->GetPelletCount());
		}
		if (!WeaponSub->EquipWeapon(TEXT("Rifle_1")))
		{
			WeaponSmokeFail(TEXT("re-equip Rifle_1 failed"));
			return;
		}

		WeaponSub->SetWeaponUnlocked(TEXT("Caldera_Fault"), false);
		if (WeaponSub->EquipWeapon(TEXT("Caldera_Fault")) || WeaponSub->GetEquippedWeaponId() != TEXT("Rifle_1"))
		{
			WeaponSmokeFail(TEXT("locked weapon was equipable"));
			return;
		}
		WeaponSub->SetWeaponUnlocked(TEXT("Caldera_Fault"), true);

		const FVector StationLoc = Hero->GetActorLocation() + Hero->GetActorForwardVector() * 120.f + FVector(0.f, 0.f, 90.f);
		if (!World->SpawnActor<AERWeaponStation>(StationLoc, FRotator::ZeroRotator))
		{
			WeaponSmokeFail(TEXT("station spawn failed"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Weapon] catalog+equip checks PASS"));
	}
	else if (Frame == 1)
	{
		Key(EKeys::F, true);
	}
	else if (Frame == 2)
	{
		Key(EKeys::F, false);
	}
	else if (Frame == 3)
	{
		if (!GM->IsWeaponStationOpen())
		{
			WeaponSmokeFail(TEXT("station did not open on F"));
			return;
		}
	}
	else if (Frame == 4)
	{
		Key(EKeys::Two, true);
	}
	else if (Frame == 5)
	{
		Key(EKeys::Two, false);
	}
	else if (Frame == 6)
	{
		if (GM->IsWeaponStationOpen() || !WeaponSub || WeaponSub->GetEquippedWeaponId() != TEXT("MaintPistol") ||
			!Rifle || Rifle->GetWeaponId() != TEXT("MaintPistol") || Rifle->GetMagazineSize() != 12)
		{
			WeaponSmokeFail(TEXT("number-key selection failed"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Weapon] F+2 selection PASS"));
	}
	else if (Frame == 8)
	{
		Key(EKeys::F, true);
	}
	else if (Frame == 9)
	{
		Key(EKeys::F, false);
	}
	else if (Frame == 11)
	{
		if (!GM->IsWeaponStationOpen())
		{
			WeaponSmokeFail(TEXT("station did not reopen"));
			return;
		}
		Key(EKeys::Escape, true);
	}
	else if (Frame == 12)
	{
		Key(EKeys::Escape, false);
	}
	else if (Frame == 13)
	{
		if (GM->IsWeaponStationOpen() || WeaponSub->GetEquippedWeaponId() != TEXT("MaintPistol"))
		{
			WeaponSmokeFail(TEXT("escape cancel failed"));
			return;
		}
	}
	else if (Frame == 15)
	{
		Key(EKeys::F, true);
	}
	else if (Frame == 16)
	{
		Key(EKeys::F, false);
	}
	else if (Frame == 18)
	{
		if (!GM->IsWeaponStationOpen())
		{
			WeaponSmokeFail(TEXT("station did not reopen (2)"));
			return;
		}
		Key(EKeys::Five, true);
	}
	else if (Frame == 19)
	{
		Key(EKeys::Five, false);
	}
	else if (Frame == 20)
	{
		if (GM->IsWeaponStationOpen() || WeaponSub->GetEquippedWeaponId() != TEXT("Glacier_Lacuna") ||
			!Rifle || Rifle->GetWeaponId() != TEXT("Glacier_Lacuna") || Rifle->GetMagazineSize() != 8)
		{
			WeaponSmokeFail(TEXT("slot-5 selection failed"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Weapon] Smoke PASS"));
		FPlatformMisc::RequestExit(false);
		return;
	}
	else if (Frame > 120)
	{
		WeaponSmokeFail(TEXT("timeout"));
		return;
	}

	World->GetTimerManager().SetTimerForNextTick(
		FTimerDelegate::CreateUObject(this, &UERSmokeDriverSubsystem::TickWeaponSmoke, Frame + 1));
}
#endif
