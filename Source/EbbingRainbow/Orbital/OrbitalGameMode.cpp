#include "Orbital/OrbitalGameMode.h"
#include "Campaign/ERHealthComponent.h"
#include "Campaign/ERRunSubsystem.h"
#include "Orbital/OrbitalCharacter.h"
#include "Orbital/OrbitalGravitySubsystem.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Orbital/OrbitalHUD.h"
#include "Orbital/OrbitalMovementComponent.h"
#include "Orbital/OrbitalPlayerController.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "Sanctum/SanctumAudio.h"
#include "Sanctum/SanctumEnemy.h"
#include "Sanctum/SanctumRelicDrop.h"
#include "Sanctum/SanctumRifle.h"
#include "Camera/CameraComponent.h"
#include "Core/ERLog.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

AOrbitalGameMode::AOrbitalGameMode()
{
	DefaultPawnClass = AOrbitalCharacter::StaticClass();
	PlayerControllerClass = AOrbitalPlayerController::StaticClass();
	HUDClass = AOrbitalHUD::StaticClass();
}

void AOrbitalGameMode::StartPlay()
{
	int32 Seed = UGameplayStatics::GetIntOption(OptionsString, TEXT("SanctumSeed"), 0);
#if !UE_BUILD_SHIPPING
	if (!Seed) FParse::Value(FCommandLine::Get(), TEXT("SanctumSeed="), Seed);
#endif
	if (!Seed) Seed = FMath::Max(1, int32(FPlatformTime::Cycles() & 0x7fffffff));
	LayerSeed = Seed;

	if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		RunSub->SyncFromLayerEntry(OptionsString, 2, Seed);
	}

	if (UWorld* World = GetWorld())
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		StageActor = World->SpawnActor<AOrbitalStageActor>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
		if (StageActor)
		{
			StageActor->BuildOrbitalDemo();
		}
	}

	Super::StartPlay();

	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return;
	}

	bEntered = true;
	PC->SetInputMode(FInputModeGameOnly());
	PC->bShowMouseCursor = false;

	if (AOrbitalCharacter* Hero = Cast<AOrbitalCharacter>(PC->GetPawn()))
	{
		Hero->SetSpawnHome(FVector(-550.f, 0.f, 112.f), FQuat::Identity);
	}

	SpawnOrbitalDrones(Seed);

	bCampaign = UGameplayStatics::HasOption(OptionsString, TEXT("FromNature"));
	if (bCampaign)
	{
		int32 Power = 0, Haste = 0, Health = 100;
		if (const UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
		{
			Power = RunSub->GetPower();
			Haste = RunSub->GetHaste();
			Health = RunSub->GetHealth();
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Campaign power=%d haste=%d hp=%d"), Power, Haste, Health);
	}
}

void AOrbitalGameMode::SpawnOrbitalDrones(int32 Seed)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const int32 Pressure = UERRunSubsystem::Get(this) ? UERRunSubsystem::Get(this)->GetPressure() : 0;
	struct FOrbitalDroneSpec
	{
		FVector Pos;
		EDroneKind Kind;
	};
	const FOrbitalDroneSpec Specs[] = {
		{ FVector(1900.f, 450.f, 760.f), EDroneKind::Concept },
		{ FVector(2850.f, -450.f, 1180.f), EDroneKind::SciFi },
		{ FVector(4250.f, -1850.f, 1520.f), EDroneKind::Concept },
		{ FVector(5750.f, 650.f, 2240.f), EDroneKind::SciFi }
	};
	for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Specs)); ++I)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ASanctumDrone* Drone = World->SpawnActor<ASanctumDrone>(Specs[I].Pos, FRotator::ZeroRotator, Params))
		{
			Drone->InitDrone(Specs[I].Kind, Specs[I].Pos, 1100.f, 1100.f, INDEX_NONE, Seed ^ (0x5011 + I * 97), Pressure);
			Drone->SetZeroGMode(true);
			Drones.Add(Drone);
		}
	}
}

bool AOrbitalGameMode::IsCombatActive() const
{
	return Super::IsCombatActive() && StageActor != nullptr;
}

float AOrbitalGameMode::GetMusicThreatIntensity() const
{
	if (HasEngagedDrone())
	{
		return 0.72f;
	}
	if (StageActor && StageActor->GetTotalTargetCount() > 0)
	{
		const float RemainRatio = 1.f - float(StageActor->GetShatteredCount()) / float(StageActor->GetTotalTargetCount());
		return 0.15f + 0.20f * RemainRatio;
	}
	return 0.12f;
}

float AOrbitalGameMode::GetMusicObjectiveIntensity() const
{
	if (StageActor && StageActor->GetTotalTargetCount() > 0)
	{
		const float Ratio = float(StageActor->GetShatteredCount()) / float(StageActor->GetTotalTargetCount());
		return Ratio >= 0.70f ? 0.65f : Ratio * 0.35f;
	}
	return 0.f;
}

void AOrbitalGameMode::TickVictoryTransition(float DeltaSeconds)
{
	if (ReturnDelay > 0.f)
	{
		ReturnDelay -= DeltaSeconds;
		if (ReturnDelay <= 0.f)
		{
			ReturnToHall();
		}
	}
}

void AOrbitalGameMode::TickLayer(APlayerController* PC, float Dt)
{
	if (!IsCombatActive())
	{
		return;
	}

	FVector LastDeadLoc = FVector::ZeroVector;
	bool bKilledAny = false;
	for (int32 I = Drones.Num() - 1; I >= 0; --I)
	{
		ASanctumDrone* Drone = Drones[I];
		if (IsValid(Drone) && !Drone->IsDead())
		{
			continue;
		}
		if (Drone && Drone->IsDead())
		{
			LastDeadLoc = Drone->GetActorLocation();
			++DroneKills;
			bKilledAny = true;
		}
		Drones.RemoveAtSwap(I);
	}

	if (bKilledAny && (DroneKills == 2 || DroneKills == 4))
	{
		if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
		{
			RunSub->AddPressure(1);
		}
		SpawnRelicDrop(LastDeadLoc);
		if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
		{
			Audio->PlaySFX2D(ESanctumSFX::RelicPickup, 0.88f);
		}
	}
}

void AOrbitalGameMode::NotifyTargetHit()
{
	NotifyHitFeedback();
}

void AOrbitalGameMode::NotifyTargetShattered(AOrbitalTargetCore* Target)
{
	if (StageActor)
	{
		const int32 Done = StageActor->GetShatteredCount();
		const int32 Total = StageActor->GetTotalTargetCount();
		if (Target && (Done == 3 || Done == 6) && !IsAutomatedSmoke())
		{
			SpawnRelicDrop(Target->GetActorLocation());
		}
		if (bCampaign && Total > 0 && Done == Total)
		{
			bLayerWon = true;
			ReturnDelay = 4.f;
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Campaign complete cores=%d"), Done);
			return;
		}
	}
}
