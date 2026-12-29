#include "Arena/Tests/ArenaSmokeSubsystem.h"

#if !UE_BUILD_SHIPPING
#include "Arena/ArenaChamber.h"
#include "Arena/ArenaEffects.h"
#include "Arena/ArenaGameMode.h"
#include "Arena/ArenaLayout.h"
#include "Arena/ArenaTestDrone.h"
#include "Arena/QueenBoss.h"
#include "Campaign/Progression/ERRunSubsystem.h"
#include "Campaign/Catalogs/ERWeaponCatalog.h"
#include "Campaign/Combat/ERWeaponSubsystem.h"
#include "Core/ERLog.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sanctum/Combat/SanctumCharacter.h"
#include "Sanctum/Combat/SanctumRifle.h"

namespace
{
	constexpr double BootTimeout = 20.0;
	constexpr double IntroTimeout = 9.0;
	constexpr double StompTimeout = 4.0;
	constexpr double MissileTimeout = 14.0;
	constexpr double LaserTimeout = 12.0;
	constexpr double DeathTimeout = 10.0;

	bool CheckMesh(const TCHAR* Name)
	{
		return ArenaFX::LoadQueenMesh(Name) != nullptr;
	}

	bool CheckMaterial(const TCHAR* Path)
	{
		return LoadObject<UMaterialInterface>(nullptr, Path) != nullptr;
	}
}

bool UArenaSmokeSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}
	const UWorld* World = Cast<UWorld>(Outer);
	if (!World || !World->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), TEXT("ArenaSmoke"));
#endif
}

void UArenaSmokeSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(), TEXT("ArenaSmoke")))
	{
		bSmokeActive = true;
		bFinished = false;
		Step = 0;
		StepStart = InWorld.GetTimeSeconds();
		UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke driver start map=%s"), *InWorld.GetMapName());
	}
#endif
}

TStatId UArenaSmokeSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UArenaSmokeSubsystem, STATGROUP_Tickables);
}

void UArenaSmokeSubsystem::Fail(const FString& Reason)
{
	if (bFinished)
	{
		return;
	}
	bFinished = true;
	bSmokeActive = false;
	UE_LOG(LogERWFC, Error, TEXT("[Arena] Smoke FAIL step=%d %s"), Step, *Reason);
	FPlatformMisc::RequestExit(false);
}

void UArenaSmokeSubsystem::Go(int32 NewStep, double Now)
{
	Step = NewStep;
	StepStart = Now;
	bFlagA = false;
	bFlagB = false;
}

void UArenaSmokeSubsystem::MovePlayer(APawn* Player, const FVector& Location) const
{
	if (!Player)
	{
		return;
	}
	Player->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
	if (ACharacter* Character = Cast<ACharacter>(Player))
	{
		if (UCharacterMovementComponent* Move = Character->GetCharacterMovement())
		{
			Move->StopMovementImmediately();
		}
	}
}

void UArenaSmokeSubsystem::KeepAlive(double Now)
{
	if (const UWorld* World = GetWorld())
	{
		if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(World))
		{
			if (!RunSub->IsDead() && RunSub->GetHealth() < 65)
			{
				RunSub->HealToFull();
			}
		}
	}
}

void UArenaSmokeSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
#if UE_BUILD_SHIPPING
	return;
#else
	if (!bSmokeActive || bFinished)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	AArenaGameMode* GM = World->GetAuthGameMode<AArenaGameMode>();
	APlayerController* PC = World->GetFirstPlayerController();
	APawn* Player = PC ? PC->GetPawn() : nullptr;
	UERRunSubsystem* RunSub = UERRunSubsystem::Get(World);
	if (!GM)
	{
		if (Now - StepStart > BootTimeout)
		{
			Fail(TEXT("ArenaGameMode not available (wrong map?)"));
		}
		return;
	}
	AQueenBoss* Queen = GM->GetQueenBoss();
	AArenaChamber* Chamber = GM->GetChamber();

	switch (Step)
	{
	case 0:
	{
		if (Now - StepStart > BootTimeout)
		{
			Fail(TEXT("boot timeout (assets missing or Arena failed to initialize)"));
			return;
		}
		if (!Queen || !Chamber || !GM->GetTestWeaponStation() || !Player || !RunSub)
		{
			return;
		}
		if (Queen->GetAssembledPartCount() < 14 || Chamber->GetBuiltPartCount() < 80)
		{
			return;
		}
		static const TCHAR* MeshNames[] = {
			TEXT("Body"), TEXT("Carapace"), TEXT("Head"), TEXT("Abdomen"), TEXT("HatchL"), TEXT("HatchR"),
			TEXT("LegFrontL"), TEXT("LegFrontR"), TEXT("LegMidFL"), TEXT("LegMidFR"),
			TEXT("LegMidRL"), TEXT("LegMidRR"), TEXT("LegRearL"), TEXT("LegRearR"), TEXT("Missile"), TEXT("MarkerRing")
		};
		for (const TCHAR* MeshName : MeshNames)
		{
			if (!CheckMesh(MeshName))
			{
				Fail(FString::Printf(TEXT("missing Queen mesh %s"), MeshName));
				return;
			}
		}
		for (const TCHAR* MatPath : {
			TEXT("/Game/Arena/Materials/M_Arena_PBR.M_Arena_PBR"),
			TEXT("/Game/Arena/Materials/M_Arena_Additive.M_Arena_Additive"),
			TEXT("/Game/Arena/Materials/MI_Arena_FloorBase.MI_Arena_FloorBase"),
			TEXT("/Game/Arena/Materials/MI_Arena_Ember.MI_Arena_Ember"),
			TEXT("/Game/Arena/Materials/MI_Queen_Core.MI_Queen_Core") })
		{
			if (!CheckMaterial(MatPath))
			{
				Fail(FString::Printf(TEXT("missing material %s"), MatPath));
				return;
			}
		}
		UERWeaponSubsystem* WeaponSub = UERWeaponSubsystem::Get(World);
		const ER::Campaign::FERWeaponCatalog& Catalog = ER::Campaign::FERWeaponCatalog::Get();
		if (!WeaponSub || WeaponSub->GetUnlockedWeaponCount() != Catalog.GetWeaponCount() || Catalog.GetWeaponCount() < 7)
		{
			Fail(FString::Printf(TEXT("weapon loadout not fully unlocked (%d/%d)"),
				WeaponSub ? WeaponSub->GetUnlockedWeaponCount() : -1, Catalog.GetWeaponCount()));
			return;
		}
		if (Queen->GetQueenState() != EQueenState::Dormant || Queen->GetAssembledPartCount() != 14 ||
			FMath::Abs(Queen->GetHP() - Queen->GetMaxHP()) > 1.f || Queen->GetPhase() != 1)
		{
			Fail(TEXT("boss initial state wrong"));
			return;
		}
		if (Player->GetActorLocation().X > ArenaLayout::WakeLineX)
		{
			Fail(TEXT("boss woke before player reached the arena threshold"));
			return;
		}
		BootChamberParts = Chamber->GetBuiltPartCount();
		UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke boot PASS chamberParts=%d components=%d envActors=%d queenParts=%d weapons=%d"),
			BootChamberParts, Chamber->GetRuntimeComponentCount(), Chamber->GetEnvironmentActorCount(),
			Queen->GetAssembledPartCount(), WeaponSub->GetUnlockedWeaponCount());
		Go(1, Now);
		break;
	}

	case 1:
	{
		ASanctumCharacter* Hero = Cast<ASanctumCharacter>(Player);
		UERWeaponSubsystem* WeaponSub = UERWeaponSubsystem::Get(World);
		if (!Hero || !WeaponSub)
		{
			Fail(TEXT("player or weapon subsystem missing"));
			return;
		}
		GM->SpawnTestDrones();
		const auto& Drones = GM->GetTestDrones();
		if (Drones.Num() != 3 || !Drones[0] || !Drones[1] || !Drones[2])
		{
			Fail(FString::Printf(TEXT("drone wave spawn count=%d"), Drones.Num()));
			return;
		}
		const float HP0 = Drones[0]->GetHP();
		FHitResult Hit;
		FPointDamageEvent Probe(50.f, Hit, FVector::ForwardVector, nullptr);
		Drones[0]->TakeDamage(50.f, Probe, nullptr, Player);
		if (FMath::Abs(Drones[0]->GetHP() - (HP0 - 50.f)) > 0.1f)
		{
			Fail(TEXT("test drone did not take projectile-style damage"));
			return;
		}
		FPointDamageEvent Kill(9999.f, Hit, FVector::ForwardVector, nullptr);
		Drones[2]->TakeDamage(9999.f, Kill, nullptr, Player);
		Drones[0]->TakeDamage(9999.f, Kill, nullptr, Player);
		Drones[1]->TakeDamage(9999.f, Kill, nullptr, Player);
		if (GM->GetDronesDefeated() != 3 || !Drones[2]->IsDroneDead())
		{
			Fail(TEXT("test drone kill was not registered"));
			return;
		}
		if (!WeaponSub->EquipWeapon(TEXT("Caldera_Fault")) || !Hero->GetSanctumRifle() ||
			Hero->GetSanctumRifle()->GetWeaponId() != TEXT("Caldera_Fault"))
		{
			Fail(TEXT("Arena could not equip Caldera_Fault through the shared weapon subsystem"));
			return;
		}
		WeaponSub->EquipWeapon(TEXT("Rifle_1"));
		UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke drones+weapons PASS wave=%d defeated=%d equipped=%s"),
			GM->GetWaveIndex(), GM->GetDronesDefeated(), *Hero->GetEquippedWeaponId().ToString());

		const FVector QLoc = Queen->GetActorLocation();
		MovePlayer(Player, FVector(QLoc.X - 760.f, QLoc.Y, 108.f));
		Go(2, Now);
		break;
	}

	case 2:
		if (Now - StepStart > IntroTimeout)
		{
			Fail(FString::Printf(TEXT("intro/stomp windup timeout state=%s"), *Queen->GetStateLabel()));
			return;
		}
		if (Queen->GetQueenState() == EQueenState::StompWindup)
		{
			UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke auto-wake + stomp windup PASS phase=%d"), Queen->GetPhase());
			Go(3, Now);
		}
		break;

	case 3:
		if (Now - StepStart > StompTimeout)
		{
			Fail(FString::Printf(TEXT("stomp impact timeout state=%s"), *Queen->GetStateLabel()));
			return;
		}
		if (Queen->GetQueenState() == EQueenState::StompRecover)
		{
			const int32 HP = RunSub ? RunSub->GetHealth() : -1;
			if (HP >= 100 || HP <= 0)
			{
				Fail(FString::Printf(TEXT("stomp did not damage grounded player inside the ring hp=%d"), HP));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke stomp PASS hp=%d"), HP);
			if (RunSub)
			{
				RunSub->HealToFull();
			}
			MovePlayer(Player, FVector(Queen->GetActorLocation().X - 1650.f, 0.f, 108.f));
			Go(4, Now);
		}
		break;

	case 4:
	{
		if (Now - StepStart > MissileTimeout)
		{
			Fail(FString::Printf(TEXT("missile test timeout state=%s launched=%d active=%d"),
				*Queen->GetStateLabel(), Queen->GetLaunchedMissileCount(), GM->GetActiveMissileCount()));
			return;
		}
		KeepAlive(Now);
		if (!bFlagA)
		{
			if (Queen->GetQueenState() == EQueenState::MissileLaunch && Queen->GetLaunchedMissileCount() > 0 && GM->GetActiveMissileCount() > 0)
			{
				if (!Queen->HasOpenedMissileRack())
				{
					Fail(TEXT("missile salvo started with dorsal rack still closed"));
					return;
				}
				bFlagA = true;
				SeenLaunched = Queen->GetLaunchedMissileCount();
				UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke missile rack PASS open=%.2f inAir=%d launched=%d"),
					Queen->GetMissileRackOpen(), GM->GetActiveMissileCount(), SeenLaunched);
			}
		}
		else if (GM->GetActiveMissileCount() == 0)
		{
			UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke missiles PASS totalLaunched=%d"), Queen->GetLaunchedMissileCount());
			FHitResult Hit;
			FPointDamageEvent Phase2Hit(3300.f, Hit, FVector::UpVector, nullptr);
			Queen->TakeDamage(3300.f, Phase2Hit, nullptr, Player);
			if (Queen->GetPhase() != 2 || Queen->GetQueenState() != EQueenState::Stagger)
			{
				Fail(FString::Printf(TEXT("phase 2 transition wrong phase=%d state=%s hp=%.0f"),
					Queen->GetPhase(), *Queen->GetStateLabel(), Queen->GetHP()));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke phase2 PASS hp=%.0f state=%s"), Queen->GetHP(), *Queen->GetStateLabel());
			if (RunSub)
			{
				RunSub->HealToFull();
			}
			MovePlayer(Player, FVector(Queen->GetActorLocation().X - 1700.f, 0.f, 108.f));
			Go(5, Now);
		}
		break;
	}

	case 5:
		if (Now - StepStart > LaserTimeout)
		{
			Fail(FString::Printf(TEXT("phase2 laser windup timeout state=%s lastAction=%d"), *Queen->GetStateLabel(), static_cast<int32>(Queen->GetLastAction())));
			return;
		}
		KeepAlive(Now);
		if (Queen->GetQueenState() == EQueenState::LaserWindup)
		{
			if (RunSub)
			{
				RunSub->HealToFull();
			}
			MovePlayer(Player, FVector(Queen->GetActorLocation().X - 1450.f, 0.f, 108.f));
			UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke laser windup PASS phase=%d"), Queen->GetPhase());
			Go(6, Now);
		}
		break;

	case 6:
		if (Now - StepStart > LaserTimeout)
		{
			Fail(FString::Printf(TEXT("laser test timeout state=%s hp=%d"), *Queen->GetStateLabel(), RunSub ? RunSub->GetHealth() : -1));
			return;
		}
		if (!bFlagA)
		{
			if (Queen->GetQueenState() == EQueenState::LaserWindup || Queen->GetQueenState() == EQueenState::LaserSweep)
			{
				if (RunSub)
				{
					RunSub->HealToFull();
				}
				bFlagA = true;
			}
			else
			{
				KeepAlive(Now);
			}
		}
		if (bFlagA && !bFlagB && Queen->GetQueenState() == EQueenState::LaserSweep && RunSub && RunSub->GetHealth() < 100)
		{
			bFlagB = true;
			UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke laser damage PASS hp=%d progress=%.2f"),
				RunSub->GetHealth(), Queen->GetLaserProgress());
		}
		if (bFlagA && Queen->GetQueenState() != EQueenState::LaserSweep && Queen->GetQueenState() != EQueenState::LaserWindup)
		{
			if (!bFlagB)
			{
				Fail(TEXT("low laser sweep never damaged the stationary grounded player"));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke laser PASS"));
			if (RunSub)
			{
				RunSub->HealToFull();
			}
			Go(7, Now);
		}
		break;

	case 7:
		if (Now - StepStart > DeathTimeout)
		{
			Fail(FString::Printf(TEXT("boss death/victory timeout state=%s hp=%.0f won=%d"),
				*Queen->GetStateLabel(), Queen->GetHP(), GM->IsLayerWon() ? 1 : 0));
			return;
		}
		if (!bFlagA)
		{
			FHitResult Hit;
			FPointDamageEvent Phase3Hit(3100.f, Hit, FVector::UpVector, nullptr);
			Queen->TakeDamage(3100.f, Phase3Hit, nullptr, Player);
			if (Queen->GetPhase() != 3 || Queen->GetQueenState() != EQueenState::Stagger)
			{
				Fail(FString::Printf(TEXT("phase 3 transition wrong phase=%d state=%s hp=%.0f"),
					Queen->GetPhase(), *Queen->GetStateLabel(), Queen->GetHP()));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke phase3 PASS hp=%.0f"), Queen->GetHP());
			FPointDamageEvent Lethal(99999.f, Hit, FVector::UpVector, nullptr);
			Queen->TakeDamage(99999.f, Lethal, nullptr, Player);
			if (!Queen->IsBossDead())
			{
				Fail(TEXT("boss did not enter Dead state on lethal damage"));
				return;
			}
			bFlagA = true;
		}
		if (GM->IsLayerWon())
		{
			UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke PASS parts=%d fight=%.1fs phase=%d launched=%d defeated=%d weapons=%d"),
				BootChamberParts, GM->GetFightDurationSeconds(), Queen->GetPhase(), Queen->GetLaunchedMissileCount(),
				GM->GetDronesDefeated(), UERWeaponSubsystem::Get(World) ? UERWeaponSubsystem::Get(World)->GetUnlockedWeaponCount() : 0);
			bFinished = true;
			bSmokeActive = false;
			FPlatformMisc::RequestExit(false);
		}
		break;

	default:
		break;
	}
#endif
}
#endif
