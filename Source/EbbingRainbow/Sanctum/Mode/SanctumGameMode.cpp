#include "Sanctum/Mode/SanctumGameMode.h"
#include "Sanctum/Encounter/SanctumEncounter.h"
#include "Campaign/Combat/ERProjectilePoolSubsystem.h"
#include "Campaign/Progression/ERRunSubsystem.h"
#include "Sanctum/Combat/SanctumCharacter.h"
#include "Sanctum/Combat/SanctumEnemy.h"
#include "Sanctum/Mode/SanctumHUD.h"
#include "Core/ERLog.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

ASanctumGameMode::ASanctumGameMode()
{
	DefaultPawnClass = ASanctumCharacter::StaticClass();
	HUDClass = ASanctumHUD::StaticClass();
}

void ASanctumGameMode::BuildFloor(int32 Seed)
{
	if (Stage)
	{
		DestroyAllDrones();
		DestroyAllRelicDrops();
		if (auto* Pool = UERProjectilePoolSubsystem::Get(this)) Pool->DeactivateInFrame(nullptr);
		Stage->Destroy();
	}
	Stage = GetWorld()->SpawnActor<ASanctumEncounter>();
	Stage->Initialize(*this, ER::Sanctum::Generate(Seed), EntryRun);
	Drones = Stage->GetRoomDrones();
}

void ASanctumGameMode::StartPlay()
{
	using namespace ER::Sanctum;
	int32 Seed = UGameplayStatics::GetIntOption(OptionsString, TEXT("SanctumSeed"), 0);
#if !UE_BUILD_SHIPPING
	if (!Seed) FParse::Value(FCommandLine::Get(), TEXT("SanctumSeed="), Seed);
#endif
	if (!Seed) Seed = FMath::Max(1, int32(FPlatformTime::Cycles() & 0x7fffffff));
	LayerSeed = Seed;

	if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		// This map is the standalone Reliquary test scene, not campaign layer 0.
		RunSub->SyncFromLayerEntry(OptionsString, INDEX_NONE, Seed);
	}
	EntryRun = FRun::FromTravel(OptionsString);
	BuildFloor(Seed);
	EntryRun = Stage->Run;
	Super::StartPlay();

	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC) return;

	UE_LOG(LogERWFC, Log, TEXT("[Sanctum] Seed=%d rooms=%d links=%d pawn=%s"),
		Seed, Stage->Floor.Rooms.Num(), Stage->Floor.Links.Num(), *GetNameSafe(PC->GetPawn()));

	if (Stage->Floor.Rooms.IsEmpty())
	{
		bEntered = true;
		PC->SetInputMode(FInputModeGameOnly());
		PC->bShowMouseCursor = false;
	}
	else
	{
		BeginLayerEntry(PC, false);
	}
}

bool ASanctumGameMode::IsCombatActive() const
{
	return Super::IsCombatActive() && Stage != nullptr;
}

float ASanctumGameMode::GetMusicThreatIntensity() const
{
	if (Stage && Stage->IsFinalTrialActive()) return 1.0f;
	if (Stage && Stage->IsTrialActive()) return 0.80f;
	return HasEngagedDrone() ? 0.38f : 0.0f;
}

float ASanctumGameMode::GetMusicObjectiveIntensity() const
{
	return Stage && Stage->IsFinalTrialActive() ? 0.62f : 0.0f;
}

FString ASanctumGameMode::GetPostRewardNotice() const
{
	return FString();
}

void ASanctumGameMode::OnLayerRetryRequested(bool bNewSeed)
{
	if (Stage && !Stage->Floor.Rooms.IsEmpty())
	{
		MountTransitScreen();
	}
	RetryCurrentLayer(bNewSeed);
}

void ASanctumGameMode::OnRewardModalOpened()
{
	if (Stage) Stage->OnRewardModalOpened();
}

void ASanctumGameMode::OnRelicChosen(int32 OptionIndex)
{
	if (Stage) Stage->OnRelicChosen(OptionIndex);
}

void ASanctumGameMode::TickAmbient(float DeltaSeconds)
{
	if (Stage) Stage->TickAmbient(DeltaSeconds);
}

bool ASanctumGameMode::HandleLayerInteract(APlayerController* PC)
{
	return Stage && Stage->HandleLayerInteract(PC);
}

void ASanctumGameMode::TickLayer(APlayerController* PC, float Dt)
{
	// Match the orbital host: room time also stops while the map is held.
	if (!Stage || !IsCombatActive()) return;
	Stage->TickLayer(PC, Dt);
}

void ASanctumGameMode::DestroyAllDrones()
{
	if (Stage)
	{
		for (const TObjectPtr<ASanctumDrone>& DronePtr : Stage->GetRoomDrones())
		{
			if (ASanctumDrone* Drone = DronePtr.Get(); IsValid(Drone))
			{
				Drone->Destroy();
			}
		}
	}
	for (const TObjectPtr<ASanctumDrone>& DronePtr : Drones)
	{
		if (IsValid(DronePtr))
		{
			DronePtr->Destroy();
		}
	}
	Drones.Reset();
}

bool ASanctumGameMode::HasEngagedDrone() const
{
	const auto& List = Stage ? Stage->GetRoomDrones() : Drones;
	for (const TObjectPtr<ASanctumDrone>& DronePtr : List)
	{
		if (const ASanctumDrone* Drone = DronePtr.Get(); IsValid(Drone))
		{
			if (!Drone->IsDead() && Drone->IsEngaged())
			{
				return true;
			}
		}
	}
	return false;
}

void ASanctumGameMode::GatherCombatEnemies(TArray<AActor*>& OutEnemies) const
{
	const auto& List = Stage ? Stage->GetRoomDrones() : Drones;
	for (const TObjectPtr<ASanctumDrone>& DronePtr : List)
	{
		if (IsValid(DronePtr))
		{
			OutEnemies.Add(DronePtr.Get());
		}
	}
}

bool ASanctumGameMode::TryHitEncounterProjectileTarget(AActor* CombatFrame, const FVector& Start, const FVector& End, float Damage)
{
	if (ASanctumEncounter* Trial = GetSanctum(); Trial && GetCombatFrame() == CombatFrame)
	{
		return Trial->TryHitTrialCore(Start, End, FMath::Max(1, FMath::RoundToInt(Damage / 12.f)));
	}
	return false;
}

AActor* ASanctumGameMode::ResolveActorCombatFrame(const AActor* HitActor) const
{
	if (const ASanctumEncounter* Room = HitActor ? Cast<ASanctumEncounter>(HitActor->GetOwner()) : nullptr)
	{
		return Room->GetAttachParentActor() ? const_cast<ASanctumEncounter*>(Room) : nullptr;
	}
	return nullptr;
}
