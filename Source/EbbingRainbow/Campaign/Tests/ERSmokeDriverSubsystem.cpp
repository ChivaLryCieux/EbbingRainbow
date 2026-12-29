#include "Campaign/Tests/ERSmokeDriverSubsystem.h"
#include "Core/ERLog.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Orbital/Mode/OrbitalGameMode.h"
#include "Orbital/Oasis/OrbitalOasisHall.h"
#include "EngineUtils.h"
#include "Sanctum/Mode/NatureGameMode.h"
#include "Sanctum/Mode/SanctumGameMode.h"
#include "TimerManager.h"

bool UERSmokeDriverSubsystem::ShouldCreateSubsystem(UObject* Outer) const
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
	const TCHAR* Cmd = FCommandLine::Get();
	return FParse::Param(Cmd, TEXT("SanctumSmoke")) ||
		FParse::Param(Cmd, TEXT("SanctumDroneSmoke")) ||
		FParse::Param(Cmd, TEXT("SanctumInputSmoke")) ||
		FParse::Param(Cmd, TEXT("WeaponSmoke")) ||
		FParse::Param(Cmd, TEXT("InventorySmoke")) ||
		FParse::Param(Cmd, TEXT("CampaignSmoke")) ||
		FParse::Param(Cmd, TEXT("OrbitalSmoke")) ||
		FParse::Param(Cmd, TEXT("OrbitalFrontEndSmoke")) ||
		FParse::Param(Cmd, TEXT("NPCDialogueSmoke")) ||
		FParse::Param(Cmd, TEXT("ViewSmoke"));
#endif
}

void UERSmokeDriverSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

#if !UE_BUILD_SHIPPING
	const TCHAR* Cmd = FCommandLine::Get();
	const bool bNullRhi = FParse::Param(Cmd, TEXT("nullrhi"));
	const bool bVFXTest = FParse::Param(Cmd, TEXT("RenderOffscreen")) && FParse::Param(Cmd, TEXT("RenderVFX"));

	if (InWorld.GetAuthGameMode<ASanctumGameMode>())
	{
		if (FParse::Param(Cmd, TEXT("SanctumDroneSmoke")) && bNullRhi)
		{
			InWorld.GetTimerManager().SetTimerForNextTick(
				FTimerDelegate::CreateUObject(this, &UERSmokeDriverSubsystem::TickDroneSmoke, 0));
		}
		else if (FParse::Param(Cmd, TEXT("SanctumSmoke")))
		{
			InWorld.GetTimerManager().SetTimerForNextTick(this, &UERSmokeDriverSubsystem::RunSanctumSmoke);
		}
		else if (FParse::Param(Cmd, TEXT("SanctumInputSmoke")) && (bNullRhi || bVFXTest))
		{
			InWorld.GetTimerManager().SetTimerForNextTick(
				FTimerDelegate::CreateUObject(this, &UERSmokeDriverSubsystem::TickSanctumInputSmoke, 0, 0));
		}
		else if (FParse::Param(Cmd, TEXT("WeaponSmoke")) && (bNullRhi || bVFXTest))
		{
			InWorld.GetTimerManager().SetTimerForNextTick(
				FTimerDelegate::CreateUObject(this, &UERSmokeDriverSubsystem::TickWeaponSmoke, 0));
		}
		else if (FParse::Param(Cmd, TEXT("InventorySmoke")) && bNullRhi)
		{
			InWorld.GetTimerManager().SetTimerForNextTick(
				FTimerDelegate::CreateUObject(this, &UERSmokeDriverSubsystem::TickInventorySmoke, 0));
		}
		return;
	}

	if (InWorld.GetAuthGameMode<ANatureGameMode>())
	{
		if (FParse::Param(Cmd, TEXT("CampaignSmoke")) && bNullRhi)
		{
			InWorld.GetTimerManager().SetTimerForNextTick(
				FTimerDelegate::CreateUObject(this, &UERSmokeDriverSubsystem::TickCampaignSmoke, 0));
		}
		return;
	}

	if (InWorld.GetAuthGameMode<AOrbitalGameMode>())
	{
		if (FParse::Param(Cmd, TEXT("ViewSmoke")) && bNullRhi)
		{
			InWorld.GetTimerManager().SetTimerForNextTick(this, &UERSmokeDriverSubsystem::StartOrbitalViewSmoke);
		}
		if (FParse::Param(Cmd, TEXT("OrbitalSmoke")))
		{
			// Simulate an authoring adjustment before the stage resolves its attachments.
			if (FParse::Param(Cmd, TEXT("HallOffsetTest")))
			{
				for (TActorIterator<AOrbitalOasisHall> It(&InWorld); It; ++It)
				{
					It->AddActorLocalOffset({230., 115., 0.});
					It->AddActorLocalRotation(FRotator(0., 1.25, 0.));
					UE_LOG(LogERWFC, Log, TEXT("[Orbital] Hall offset applied in play world"));
				}
			}
			bOrbitalSmokeActive = true;
			SmokePhase = 0;
			SmokePhaseTime = 0.f;
			SmokeInitialAmmo = 30;
			SmokeFrames = 0;
			SmokePeakPitchCos = 1.f;
			bSmokeSawRoll = false;
			bSmokeSawBrake = false;
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Smoke started"));
		}
		if (FParse::Param(Cmd, TEXT("OrbitalFrontEndSmoke")))
		{
			bOrbitalFrontEndSmokeActive = true;
			OrbFrontEndStep = 0;
			OrbFrontEndTime = 0.f;
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Front-end smoke started"));
		}
		if (FParse::Param(Cmd, TEXT("NPCDialogueSmoke")))
		{
			bNPCDialogueSmokeActive = true;
			NPCDStep = 0;
			NPCDTime = 0.f;
			UE_LOG(LogERWFC, Log, TEXT("[NPCDialogue] Smoke started"));
		}
	}
#endif
}

void UERSmokeDriverSubsystem::Deinitialize()
{
#if !UE_BUILD_SHIPPING
	bOrbitalSmokeActive = false;
	bOrbitalFrontEndSmokeActive = false;
	bNPCDialogueSmokeActive = false;
#endif
	Super::Deinitialize();
}

void UERSmokeDriverSubsystem::Tick(float DeltaTime)
{
#if !UE_BUILD_SHIPPING
	if (bOrbitalSmokeActive)
	{
		TickOrbitalSmoke(DeltaTime);
	}
	if (bOrbitalFrontEndSmokeActive)
	{
		TickOrbitalFrontEndSmoke(DeltaTime);
	}
	if (bNPCDialogueSmokeActive)
	{
		TickNPCDialogueSmoke(DeltaTime);
	}
#endif
}

TStatId UERSmokeDriverSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UERSmokeDriverSubsystem, STATGROUP_Tickables);
}
