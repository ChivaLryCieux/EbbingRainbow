#include "Arena/ArenaGameMode.h"
#include "Arena/ArenaChamber.h"
#include "Arena/ArenaEffects.h"
#include "Arena/ArenaHUD.h"
#include "Arena/ArenaLayout.h"
#include "Arena/ArenaTestDrone.h"
#include "Arena/QueenBoss.h"
#include "Audio/ERCombatAudio.h"
#include "Campaign/ERLayerPlayerController.h"
#include "Campaign/ERRunSubsystem.h"
#include "Campaign/ERWeaponCatalog.h"
#include "Campaign/ERWeaponStation.h"
#include "Campaign/ERWeaponSubsystem.h"
#include "Core/ERLog.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sanctum/SanctumCharacter.h"

AArenaGameMode::AArenaGameMode()
{
	DefaultPawnClass = ASanctumCharacter::StaticClass();
	PlayerControllerClass = AERLayerPlayerController::StaticClass();
	HUDClass = AArenaHUD::StaticClass();
}

void AArenaGameMode::StartPlay()
{
	Super::StartPlay();

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FightStartSeconds = World->GetTimeSeconds();
	LayerSeed = 1;
#if !UE_BUILD_SHIPPING
	FParse::Value(FCommandLine::Get(), TEXT("ArenaSeed="), LayerSeed);
#endif

	if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		RunSub->BeginNewCampaign(LayerSeed);
	}

	// The Arena is the loadout laboratory: every catalog weapon is available at the terminal.
	if (UERWeaponSubsystem* WeaponSub = UERWeaponSubsystem::Get(this))
	{
		const ER::Campaign::FERWeaponCatalog& Catalog = ER::Campaign::FERWeaponCatalog::Get();
		for (const FName& WeaponId : Catalog.GetWeaponIds())
		{
			WeaponSub->UnlockWeapon(WeaponId);
		}
	}

	Chamber = World->SpawnActor<AArenaChamber>(AArenaChamber::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
	if (Chamber)
	{
		Chamber->BuildArena();
	}

	Queen = World->SpawnActor<AQueenBoss>(AQueenBoss::StaticClass(), ArenaLayout::QueenOrigin(), FRotator(0.f, 180.f, 0.f));
	if (Queen)
	{
		Queen->InitializeQueen(ArenaLayout::FloorZ);
	}

	WeaponStation = World->SpawnActor<AERWeaponStation>(AERWeaponStation::StaticClass(),
		ArenaLayout::WeaponStationLocation(), FRotator::ZeroRotator);

	bEntered = true;
	bLayerWon = false;
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		if (AERLayerPlayerController* LayerPC = Cast<AERLayerPlayerController>(PC))
		{
			LayerPC->SetMovementPaused(false);
			LayerPC->SetGameplayInputMode();
		}
	}

	UE_LOG(LogERWFC, Log, TEXT("[Arena] Ready chamberParts=%d boss=%s pawn=%s weapons=%d"),
		Chamber ? Chamber->GetBuiltPartCount() : 0, *GetNameSafe(Queen), *GetNameSafe(World->GetFirstPlayerController() ? World->GetFirstPlayerController()->GetPawn() : nullptr),
		UERWeaponSubsystem::Get(this) ? UERWeaponSubsystem::Get(this)->GetUnlockedWeaponCount() : 0);
}

bool AArenaGameMode::IsCombatActive() const
{
	return Super::IsCombatActive() && Chamber != nullptr && Queen != nullptr;
}

bool AArenaGameMode::IsAutomatedSmoke() const
{
#if !UE_BUILD_SHIPPING
	return Super::IsAutomatedSmoke() || FParse::Param(FCommandLine::Get(), TEXT("ArenaSmoke"));
#else
	return false;
#endif
}

void AArenaGameMode::DestroyAllEnemies()
{
	for (const TObjectPtr<AArenaTestDrone>& Drone : Drones)
	{
		if (IsValid(Drone))
		{
			Drone->Destroy();
		}
	}
	Drones.Reset();
	if (IsValid(Queen))
	{
		Queen->Destroy();
	}
	Queen = nullptr;
}

bool AArenaGameMode::HasEngagedEnemy() const
{
	if (Queen && Queen->IsEnemyEngaged())
	{
		return true;
	}
	for (const TObjectPtr<AArenaTestDrone>& Drone : Drones)
	{
		if (IsValid(Drone) && !Drone->IsDroneDead())
		{
			return true;
		}
	}
	return false;
}

void AArenaGameMode::GatherCombatEnemies(TArray<AActor*>& OutEnemies) const
{
	for (const TObjectPtr<AArenaTestDrone>& Drone : Drones)
	{
		if (IsValid(Drone) && !Drone->IsDroneDead())
		{
			OutEnemies.Add(Drone);
		}
	}
}

float AArenaGameMode::GetMusicThreatIntensity() const
{
	if (Queen && Queen->IsEnemyEngaged())
	{
		return 0.95f;
	}
	for (const TObjectPtr<AArenaTestDrone>& Drone : Drones)
	{
		if (IsValid(Drone) && !Drone->IsDroneDead())
		{
			return 0.42f;
		}
	}
	return 0.f;
}

void AArenaGameMode::SpawnTestDrones()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	for (const TObjectPtr<AArenaTestDrone>& OldDrone : Drones)
	{
		if (IsValid(OldDrone))
		{
			OldDrone->Destroy();
		}
	}
	Drones.Reset();
	++WaveIndex;

	struct FDroneSpec
	{
		FVector Home;
		float HP;
		float Damage;
		float Interval;
		bool bHeavy;
	};
	const FDroneSpec Specs[3] = {
		{ FVector(-2350.f, -1150.f, 0.f), 140.f, 6.f, 2.0f, false },
		{ FVector(-2180.f, 0.f, 0.f), 220.f, 9.f, 1.65f, true },
		{ FVector(-2350.f, 1150.f, 0.f), 140.f, 6.f, 1.85f, false },
	};
	for (int32 I = 0; I < 3; ++I)
	{
		const FVector SpawnLoc = Specs[I].Home + FVector(0.f, 0.f, 430.f);
		if (AArenaTestDrone* Drone = World->SpawnActor<AArenaTestDrone>(AArenaTestDrone::StaticClass(), SpawnLoc, FRotator::ZeroRotator))
		{
			Drone->InitDrone(I, Specs[I].Home, Specs[I].HP, Specs[I].Damage, Specs[I].Interval, Specs[I].bHeavy);
			Drones.Add(Drone);
		}
	}
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::RelicPickup, 0.85f, 0.92f);
	}
	UE_LOG(LogERWFC, Log, TEXT("[Arena] Drone wave %d spawned count=%d"), WaveIndex, Drones.Num());
}

void AArenaGameMode::NotifyTestDroneDestroyed(AArenaTestDrone* Drone)
{
	++DronesDefeated;
	UE_LOG(LogERWFC, Log, TEXT("[Arena] Test drone destroyed total=%d"), DronesDefeated);
}

void AArenaGameMode::OnQueenDefeated(AQueenBoss* Boss)
{
	if (bQueenDefeatRecorded)
	{
		return;
	}
	bQueenDefeatRecorded = true;
	DefeatSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	bLayerWon = true;
	for (const TObjectPtr<AArenaTestDrone>& Drone : Drones)
	{
		if (IsValid(Drone))
		{
			Drone->Destroy();
		}
	}
	Drones.Reset();
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::Victory, 0.9f);
	}
	UE_LOG(LogERWFC, Log, TEXT("[Arena] Victory fightTime=%.1fs dronesDestroyed=%d"),
		GetFightDurationSeconds(), DronesDefeated);
}

bool AArenaGameMode::IsNearDroneConsole(const APawn* Pawn) const
{
	return Pawn && FVector::Dist2D(Pawn->GetActorLocation(), ArenaLayout::DroneConsoleBaseLocation()) <= 315.f;
}

double AArenaGameMode::GetFightDurationSeconds() const
{
	if (DefeatSeconds > 0.0)
	{
		return FMath::Max(0.0, DefeatSeconds - FightStartSeconds);
	}
	const UWorld* World = GetWorld();
	return World ? FMath::Max(0.0, World->GetTimeSeconds() - FightStartSeconds) : 0.0;
}

int32 AArenaGameMode::GetActiveMissileCount() const
{
	int32 Count = 0;
	if (const UWorld* World = GetWorld())
	{
		for (TActorIterator<AArenaMissile> It(World); It; ++It)
		{
			if (IsValid(*It) && It->IsDangerous())
			{
				++Count;
			}
		}
	}
	return Count;
}

void AArenaGameMode::RetryArena()
{
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true, TEXT("ResetRun=1"));
}

void AArenaGameMode::OnLayerRetryRequested(bool bNewSeed)
{
	RetryArena();
}

void AArenaGameMode::TickVictoryTransition(float DeltaSeconds)
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return;
	}
	if (PC->WasInputKeyJustPressed(EKeys::R) || PC->WasInputKeyJustPressed(EKeys::Enter) || PC->WasInputKeyJustPressed(EKeys::N))
	{
		RetryArena();
	}
	else if (PC->WasInputKeyJustPressed(EKeys::H) || PC->WasInputKeyJustPressed(EKeys::Escape))
	{
		ReturnToHall();
	}
}

bool AArenaGameMode::HandleLayerInteract(APlayerController* PC)
{
	if (!PC)
	{
		return false;
	}
	const APawn* Pawn = PC->GetPawn();
	if (!Pawn || !IsNearDroneConsole(Pawn))
	{
		return false;
	}
	SpawnTestDrones();
	return true;
}
