#include "Campaign/Tests/ERSmokeDriverSubsystem.h"

#if !UE_BUILD_SHIPPING
#include "Campaign/Combat/ERProjectile.h"
#include "Campaign/Combat/ERCombatVFX.h"
#include "Campaign/Combat/ERProjectilePoolSubsystem.h"
#include "Campaign/Catalogs/ERWeaponCatalog.h"
#include "Campaign/Combat/ERWeaponStation.h"
#include "Campaign/Combat/ERWeaponSubsystem.h"
#include "Core/ERLog.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemInstanceController.h"
#include "NiagaraEmitterInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Sanctum/Combat/SanctumCharacter.h"
#include "Sanctum/Mode/SanctumGameMode.h"
#include "Sanctum/Combat/SanctumRifle.h"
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

// Activation can be deferred while shader/PSO compilation completes. Sample only
// after a simulation tick, and require actual particle emission from each system.
int32 ParticleCount(UNiagaraComponent* FX)
{
	if (!FX || !FX->IsActive()) return 0;
	auto Instance = FX->GetSystemInstanceController();
	if (!Instance || !Instance->IsValid()) return 0;
	Instance->WaitForConcurrentTickAndFinalize();
	if (!Instance->IsValid()) return 0;
	int32 Count = 0;
	for (const auto& Emitter : Instance->GetSystemInstance_Unsafe()->GetEmitters())
		Count += Emitter->GetTotalSpawnedParticles();
	return Count;
}

int32 SpawnedParticles(USceneComponent* Mount, FName Name)
{
	int32 Result = -1;
	const auto Children = Mount->GetAttachChildren();
	for (USceneComponent* Child : Children)
	{
		auto* FX = Cast<UNiagaraComponent>(Child);
		if (!FX || !FX->GetAsset() || FX->GetAsset()->GetFName() != Name) continue;
		Result = FMath::Max(Result, 0) + ParticleCount(FX);
	}
	return Result;
}

struct FPlumeProbe
{
	TWeakObjectPtr<UNiagaraComponent> Free, Carried;
	FVector Origin, Velocity, LocalOrigin, LocalVelocity;
	int32 Particles = 0;
};

void CheckWeaponFX(ASanctumCharacter* Hero, int32 Frame, int32 Flash, int32 Sparks, FPlumeProbe Probe)
{
	auto* Rifle = Hero->GetSanctumRifle();
	auto* Mount = CastChecked<USceneComponent>(Rifle->GetDefaultSubobjectByName(TEXT("MuzzlePoint")));
	Flash = FMath::Max(Flash, SpawnedParticles(Mount, TEXT("NS_WeaponFire")));
	Sparks = FMath::Max(Sparks, SpawnedParticles(Hero->GetRootComponent(), TEXT("NS_ImactSparksCharacter")));
	Probe.Particles = FMath::Max(Probe.Particles, ParticleCount(Probe.Free.Get()));
	// Timers run just before tickable subsystems. Two callbacks later, exactly one
	// movement step has elapsed. The hero serves as a translating, rotated deck.
	if (Frame == 2)
	{
		const float Dt = Hero->GetWorld()->GetDeltaSeconds();
		if (!Probe.Free.IsValid() || !Probe.Carried.IsValid() ||
			!Probe.Free->GetComponentLocation().Equals(Probe.Origin + Probe.Velocity*Dt, .1) ||
			!Probe.Carried->GetComponentLocation().Equals(Hero->GetActorTransform().TransformPosition(
				Probe.LocalOrigin + Probe.LocalVelocity*Dt), .1))
		{
			WeaponSmokeFail(TEXT("free or moving-frame muzzle velocity"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Weapon] plume velocity PASS free and carried, no launch-frame integration"));
	}
	if (Frame >= 2 && Flash > 0 && Sparks > 0 && Probe.Particles > 0)
	{
		UE_LOG(LogERWFC, Log, TEXT("[Weapon] Niagara activation PASS muzzle=%d plume=%d impact=%d"), Flash, Probe.Particles, Sparks);
		UE_LOG(LogERWFC, Log, TEXT("[Weapon] Smoke PASS"));
		FPlatformMisc::RequestExit(false);
		return;
	}
	if (Frame >= 240)
	{
		WeaponSmokeFail(FString::Printf(TEXT("Niagara emission or attachment muzzle=%d plume=%d impact=%d"), Flash, Probe.Particles, Sparks));
		return;
	}
	Hero->GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Hero,
		[=]() { CheckWeaponFX(Hero, Frame+1, Flash, Sparks, Probe); }));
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
		auto* VFX = World->GetSubsystem<UERCombatVFX>();
		if (!VFX || !VFX->HasSystems())
		{
			WeaponSmokeFail(TEXT("missing standalone Niagara systems"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Weapon] Niagara assets PASS"));
		FString Error;
		if (!Catalog.Validate(Error) || Catalog.GetWeaponCount() < 10 ||
			!Catalog.FindWeapon(TEXT("Fifth_Vesper")) || !Catalog.FindWeapon(TEXT("Fifth_Gnomon")) ||
			!Catalog.FindWeapon(TEXT("Fifth_Censer")))
		{
			WeaponSmokeFail(FString::Printf(TEXT("catalog invalid count=%d err=%s"), Catalog.GetWeaponCount(), *Error));
			return;
		}
		auto* Table = LoadObject<UDataTable>(nullptr, TEXT("/Game/Weapons/Data/DT_Weapons.DT_Weapons"));
		for (int32 I = 0; I < Catalog.GetWeaponIds().Num(); ++I)
		{
			const FERWeaponRow& Row = Catalog.GetWeapons()[I];
			const FName Id = Catalog.GetWeaponIds()[I];
			const auto* Saved = Table ? Table->FindRow<FERWeaponRow>(Id, TEXT("WeaponSmoke")) : nullptr;
			if (!Saved || Saved->ProjectileStyle != Row.ProjectileStyle || Saved->ProjectileSpeed != Row.ProjectileSpeed)
			{
				WeaponSmokeFail(FString::Printf(TEXT("projectile data not synced for %s"), *Id.ToString()));
				return;
			}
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
		if (!WeaponSub->EquipWeapon(TEXT("Fifth_Vesper")))
		{
			WeaponSmokeFail(TEXT("vesper equip failed"));
			return;
		}
		// Simulate a tap before the controller and movement finish updating this frame.
		Hero->DoStartFiring();
		Hero->DoStopFiring();
		PC->SetControlRotation(FRotator(15., 65., 0.));
		Hero->AddActorWorldOffset(FVector(0., 35., 0.));
	}
	else if (Frame == 26 || Frame == 27)
	{
		ASanctumProjectile* Wave = nullptr;
		for (TActorIterator<ASanctumProjectile> It(World); It; ++It)
		{
			if (It->IsPoolActive() && It->Shooter.Get() == Hero && It->Round == ESanctumRound::Crescent)
			{
				Wave = *It;
				break;
			}
		}
		UMaterialInterface* Mat = Wave ? Wave->Visual->GetMaterial(0) : nullptr;
		if (!Mat || Mat->GetFName() != TEXT("M_VesperWave") || !Wave->Visual->GetStaticMesh() ||
			Wave->Visual->GetStaticMesh()->GetFName() != TEXT("Plane") ||
			Wave->Visual->GetRelativeRotation().IsNearlyZero() || Wave->Radius != 10.f)
		{
			WeaponSmokeFail(TEXT("vesper crescent binding or ballistics"));
			return;
		}
		if (Frame == 26)
		{
			auto* Muzzle = CastChecked<USceneComponent>(Rifle->GetDefaultSubobjectByName(TEXT("MuzzlePoint")));
			auto* Cam = Hero->GetFirstPersonCameraComponent();
			const FTransform Eye = Cam->GetComponentTransform();
			const FVector Tip = Eye.InverseTransformPosition(Muzzle->GetComponentLocation());
			const double Zoom = FMath::Tan(FMath::DegreesToRadians(Cam->FieldOfView * .5)) /
				FMath::Tan(FMath::DegreesToRadians(Cam->FirstPersonFieldOfView * .5));
			// Even a newly spawned actor tick must not integrate orbital velocity twice.
			Wave->Tick(World->GetDeltaSeconds());
			const FVector Shot = Eye.InverseTransformPosition(Wave->GetActorLocation());
			const FVector Aim = (Hero->GetWeaponTargetLocation() - Wave->GetActorLocation()).GetSafeNormal();
			const FVector RelativeVelocity = Wave->Velocity - Hero->GetVelocity();
			if (Rifle->GetBulletCount() != Rifle->GetMagazineSize() - 1 ||
				Wave->Visual->GetRelativeScale3D().Y > .2 ||
				!Shot.Equals(FVector(Tip.X, Tip.Y * Zoom, Tip.Z * Zoom), .1) ||
				!FMath::IsNearlyEqual(RelativeVelocity.Size(), double(Rifle->GetWeaponRow().ProjectileSpeed), .1) ||
				Aim.Dot(RelativeVelocity.GetSafeNormal()) < FMath::Cos(FMath::DegreesToRadians(Rifle->GetWeaponRow().SpreadDeg + .01)))
			{
				WeaponSmokeFail(FString::Printf(TEXT("vesper moving launch tip=%s shot=%s"), *Tip.ToString(), *Shot.ToString()));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Weapon] Vesper turn + strafe PASS tip=%s shot=%s"), *Tip.ToString(), *Shot.ToString());
			Wave->SetActorLocation(FVector(0, 0, 90000));
		}
		else
		{
			const FVector Start = Wave->GetActorLocation();
			Wave->Tick(.08f);
			if (!Wave->IsPoolActive() || Wave->Visual->GetRelativeScale3D().Y < .9 ||
				!Wave->GetActorLocation().Equals(Start + Wave->Velocity * .08f, .01))
			{
				WeaponSmokeFail(TEXT("vesper wave did not expand in flight"));
				return;
			}
			Wave->Deactivate();
			auto* Reused = UERProjectilePoolSubsystem::Get(World)->AcquireProjectile(Start, FRotator::ZeroRotator);
			const FVector Scale(.48, .08, .08);
			Reused->InitProjectile(Hero, true, FVector(6800, 0, 0), 10, 10, FLinearColor::White, 7, Scale, 1);
			if (Reused != Wave || Reused->Visual->GetMaterial(0) == Mat ||
				Reused->Visual->GetStaticMesh() != Reused->SphereMesh ||
				!Reused->Visual->GetRelativeRotation().IsNearlyZero() || !Reused->Visual->GetRelativeScale3D().Equals(Scale))
			{
				WeaponSmokeFail(TEXT("vesper visuals leaked to a standard shot"));
				return;
			}
			Reused->Deactivate();
			UE_LOG(LogERWFC, Log, TEXT("[Weapon] Vesper crescent PASS material, expansion, flight and pool reset"));
		}
	}
	if (Frame == 27 || Frame == 28)
	{
		const FName WeaponId = Frame == 27 ? TEXT("Fifth_Gnomon") : TEXT("Fifth_Censer");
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
	else if (Frame >= 32)
	{
		const int32 Index = Frame - 32;
		if (Index == 0)
		{
			UE_LOG(LogERWFC, Log, TEXT("[Weapon] motion PASS turbine, flow bindings, idle orbits and shot boost in both views"));
			// Clear flight path for testing every catalog entry under actual three-axis movement.
			Hero->SetActorLocation(FVector(0, 0, 90000), false, nullptr, ETeleportType::TeleportPhysics);
			Hero->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
		}
		else
		{
			const auto& Row = Rifle->GetWeaponRow();
			auto* Muzzle = CastChecked<USceneComponent>(Rifle->GetDefaultSubobjectByName(TEXT("MuzzlePoint")));
			FMinimalViewInfo View;
			Hero->GetFirstPersonCameraComponent()->GetCameraView(0.f, View);
			const FVector Tip = View.TransformWorldToFirstPerson(Muzzle->GetComponentLocation(), true);
			const FVector Aim = (Hero->GetWeaponTargetLocation() - Tip).GetSafeNormal();
			const bool bCrescent = Row.ProjectileStyle == EERProjectileStyle::Crescent;
			int32 Count = 0;
			for (TActorIterator<ASanctumProjectile> It(World); It; ++It)
			{
				if (!It->IsPoolActive() || It->Shooter.Get() != Hero || It->SkipMovementFrame != GFrameCounter) continue;
				It->Tick(World->GetDeltaSeconds());
				const FVector Relative = It->Velocity - Hero->GetVelocity();
				if (!It->GetActorLocation().Equals(Tip, .1) ||
					!Relative.Equals(It->GetActorForwardVector() * Row.ProjectileSpeed, .1) ||
					Aim.Dot(Relative.GetSafeNormal()) < FMath::Cos(FMath::DegreesToRadians(Row.SpreadDeg + .01)) ||
					(It->Round == ESanctumRound::Crescent) != bCrescent)
				{
					WeaponSmokeFail(FString::Printf(TEXT("launch mismatch %s pellet=%d"), *Rifle->GetWeaponId().ToString(), Count));
					return;
				}
				++Count;
				It->Deactivate();
			}
			if (Count != Row.PelletCount || Rifle->GetBulletCount() != Rifle->GetMagazineSize() - 1 ||
				Hero->GetVelocity().Size() < 1000.)
			{
				WeaponSmokeFail(FString::Printf(TEXT("moving tap %s pellets=%d"), *Rifle->GetWeaponId().ToString(), Count));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Weapon] shot PASS %s pellets=%d speed=%.0f"), *Rifle->GetWeaponId().ToString(), Count, Row.ProjectileSpeed);
		}

		if (Index < Catalog.GetWeaponCount())
		{
			Rifle->ApplyWeaponDefinition(Catalog.GetWeaponIds()[Index], Catalog.GetWeapons()[Index]);
		}
		else if (Index == Catalog.GetWeaponCount())
		{
			// An unknown ID and a different pellet count must work without weapon-specific code.
			FERWeaponRow Probe = *Catalog.FindWeapon(TEXT("MaintPistol"));
			Probe.ProjectileStyle = EERProjectileStyle::Crescent;
			Probe.PelletCount = 4;
			Probe.ProjectileSpeed = 9200.f;
			Rifle->ApplyWeaponDefinition(TEXT("Smoke_NewWeapon"), Probe);
		}
		else
		{
			if (FApp::CanEverRender())
			{
				auto* Cam = Hero->GetFirstPersonCameraComponent();
				const FVector Ray = Cam->GetForwardVector();
				auto* VFX = World->GetSubsystem<UERCombatVFX>();
				FPlumeProbe Probe;
				Probe.Velocity = Hero->GetVelocity();
				Probe.LocalVelocity = FVector(120., -450., 50.);
				Probe.LocalOrigin = FVector(100., 0., 80.);
				const FTransform Deck = Hero->GetActorTransform();
				VFX->Muzzle(*Cam, Deck.TransformPosition(Probe.LocalOrigin), Ray, .56f,
					Deck.TransformVector(Probe.LocalVelocity), Hero);
				for (const auto& Pair : VFX->Plumes)
				{
					if (Pair.Value.LaunchFrame != GFrameCounter || !Pair.Key.IsValid()) continue;
					if (Pair.Key->GetAttachParent() == Hero->GetRootComponent()) Probe.Carried = Pair.Key;
					else if (!Pair.Key->GetAttachParent())
					{
						Probe.Free = Pair.Key;
						Probe.Origin = Pair.Key->GetComponentLocation();
					}
				}
				Hero->GetCharacterMovement()->Velocity = FVector(5700., 0., 0.);
				VFX->Impact(Cam->GetComponentLocation()+Ray*400., -Ray, Ray, Hero);
				CheckWeaponFX(Hero, 0, -1, -1, Probe);
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Weapon] Smoke PASS"));
			FPlatformMisc::RequestExit(false);
			return;
		}
		Hero->DoStartFiring();
		Hero->DoStopFiring();
		PC->SetControlRotation(FRotator(10., Index * 13., 0.));
		Hero->GetCharacterMovement()->Velocity = FVector(9000., 4800., 3200.);
	}

	World->GetTimerManager().SetTimerForNextTick(
		FTimerDelegate::CreateUObject(this, &UERSmokeDriverSubsystem::TickWeaponSmoke, Frame + 1));
}
#endif
