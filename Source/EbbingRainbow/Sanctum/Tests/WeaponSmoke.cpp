#include "Campaign/Tests/ERSmokeDriverSubsystem.h"

#if !UE_BUILD_SHIPPING
#include "Campaign/ERWeaponCatalog.h"
#include "Campaign/ERWeaponStation.h"
#include "Campaign/ERWeaponSubsystem.h"
#include "Core/ERLog.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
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
// Check both views after one game tick from a fresh equip, including the
// pivot compensation (all of the meshes are authored in grip space).
bool CheckSpin(ASanctumRifle* Rifle, FName MeshName, const FVector& Pivot, double IdleSpeed, bool bBoosted)
{
	TInlineComponentArray<UStaticMeshComponent*> Parts(Rifle);
	FTransform First = FTransform::Identity;
	int32 Count = 0;
	for (const UStaticMeshComponent* Part : Parts)
	{
		if (!Part->GetStaticMesh() || Part->GetStaticMesh()->GetFName() != MeshName)
		{
			continue;
		}
		const FTransform Local = Part->GetRelativeTransform();
		if (Count > 0 && !Local.Equals(First, 1.e-4))
		{
			return false;
		}
		First = Local;
		++Count;
	}
	const double Dt = Rifle->GetWorld()->GetDeltaSeconds();
	const double Degrees = FMath::RadiansToDegrees(First.GetRotation().GetAngle());
	return Count == 2 && First.TransformPosition(Pivot).Equals(Pivot, 1.e-3) && Degrees > 0.0 &&
		(bBoosted ? Degrees > IdleSpeed * Dt * 1.5 : FMath::IsNearlyEqual(Degrees, IdleSpeed * Dt, 1.e-3));
}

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
		if (!Catalog.Validate(Error) || Catalog.GetWeaponCount() < 10 ||
			!Catalog.FindWeapon(TEXT("Fifth_Vesper")) || !Catalog.FindWeapon(TEXT("Fifth_Gnomon")) ||
			!Catalog.FindWeapon(TEXT("Fifth_Censer")))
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
		const FName DefaultId = UERWeaponSubsystem::GetDefaultWeaponId();
		const FERWeaponRow* DefaultRow = Catalog.FindWeapon(DefaultId);
		if (DefaultId != TEXT("Fifth_Vesper") || !DefaultRow || !WeaponSub ||
			WeaponSub->GetUnlockedWeaponCount() != Catalog.GetWeaponCount() ||
			WeaponSub->GetEquippedWeaponId() != DefaultId || !Hero || !Rifle ||
			Rifle->GetWeaponId() != DefaultId || Rifle->GetMagazineSize() != DefaultRow->MagazineSize)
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
		const int32 Total = WeaponSub->GetUnlockedWeaponCount();
		for (int32 Slot = 7; Slot < 10; ++Slot)
		{
			const FERWeaponCardRect Card = UERWeaponSubsystem::GetWeaponCardRect(Slot, Total, 1280.f, 720.f);
			if (Card.Top + Card.Height > 720.f ||
				UERWeaponSubsystem::HitTestWeaponCard(Card.CenterX, Card.CenterY, 1280.f, 720.f, Total) != Slot)
			{
				WeaponSmokeFail(TEXT("reliquary card outside viewport or not selectable"));
				return;
			}
		}
		Key(EKeys::F, true);
	}
	else if (Frame == 21)
	{
		Key(EKeys::F, false);
	}
	else if (Frame == 23)
	{
		Key(EKeys::Zero, true);
	}
	else if (Frame == 24)
	{
		Key(EKeys::Zero, false);
	}
	else if (Frame == 25)
	{
		if (GM->IsWeaponStationOpen() || !Rifle || Rifle->GetWeaponId() != TEXT("Fifth_Censer") ||
			Rifle->GetPelletCount() != 5)
		{
			WeaponSmokeFail(TEXT("slot-10 selection failed"));
			return;
		}
	}
	else if (Frame >= 26 && Frame <= 28)
	{
		const FName NewWeapons[] = { TEXT("Fifth_Vesper"), TEXT("Fifth_Gnomon"), TEXT("Fifth_Censer") };
		const FName WeaponId = NewWeapons[Frame - 26];
		if (!WeaponSub || !Rifle || !WeaponSub->EquipWeapon(WeaponId))
		{
			WeaponSmokeFail(TEXT("reliquary equip failed"));
			return;
		}
		if (Frame == 27)
		{
			TInlineComponentArray<UStaticMeshComponent*> Parts(Rifle);
			int32 FlowParts = 0;
			for (UStaticMeshComponent* Part : Parts)
			{
				UMaterialInterface* Ion = Part->GetMaterialByName(TEXT("Ion"));
				if (Ion && Ion->GetFName() == TEXT("M_GnomonFlow"))
				{
					++FlowParts;
				}
			}
			if (FlowParts != 6)
			{
				WeaponSmokeFail(TEXT("gnomon flow binding missing"));
				return;
			}
		}
		const int32 Before = Rifle->GetBulletCount();
		Rifle->StartFiring();
		Rifle->StopFiring();
		if (Rifle->GetBulletCount() != Before - 1)
		{
			WeaponSmokeFail(FString::Printf(TEXT("shot failed %s"), *WeaponId.ToString()));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Weapon] shot PASS %s ammo=%d"), *WeaponId.ToString(), Rifle->GetBulletCount());
	}
	else if (Frame == 29)
	{
		if (!CheckSpin(Rifle, TEXT("SM_Fifth_Censer_Turbine"), FVector(14.4, 0, 6.1), 96, false) ||
			!WeaponSub->EquipWeapon(TEXT("Fifth_Vesper")))
		{
			WeaponSmokeFail(TEXT("censer turbine motion or switch failed"));
			return;
		}
	}
	else if (Frame == 30 || Frame == 31)
	{
		const FVector Pivot(43.3, 0, 10.3);
		const bool bBoost = Frame == 31;
		if (!CheckSpin(Rifle, TEXT("SM_Fifth_Vesper_OrbitOuter"), Pivot, 18, bBoost) ||
			!CheckSpin(Rifle, TEXT("SM_Fifth_Vesper_OrbitMiddle"), Pivot, 26, bBoost) ||
			!CheckSpin(Rifle, TEXT("SM_Fifth_Vesper_OrbitInner"), Pivot, 36, bBoost))
		{
			WeaponSmokeFail(bBoost ? TEXT("vesper shot boost failed") : TEXT("vesper idle spin failed"));
			return;
		}
		if (!bBoost)
		{
			WeaponSub->EquipWeapon(TEXT("Fifth_Censer"));
			WeaponSub->EquipWeapon(TEXT("Fifth_Vesper"));
			Rifle->StartFiring();
			Rifle->StopFiring();
		}
	}
	else if (Frame == 32)
	{
		UE_LOG(LogERWFC, Log, TEXT("[Weapon] motion PASS turbine, flow bindings, idle orbits and shot boost in both views"));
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
