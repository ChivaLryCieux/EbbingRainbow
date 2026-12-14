// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/DroneSystem/RecycleGameMode.h"

#include "Audio/ERSacredMusicSubsystem.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Core/ERLog.h"
#include "Legacy/DroneSystem/RecycleDepositZone.h"
#include "Legacy/DroneSystem/RecycleDrone.h"
#include "Legacy/DroneSystem/RecycleEnemyDrone.h"
#include "Legacy/DroneSystem/RecycleJunkActor.h"
#include "Legacy/DroneSystem/RecycleHUD.h"
#include "Legacy/DroneSystem/RecyclePlayerController.h"
#include "Legacy/DroneSystem/RecycleSoundscapeSubsystem.h"
#include "Legacy/DroneSystem/RecycleStashSubsystem.h"
#include "Legacy/Stock/StockMarketSubsystem.h"
#include "Legacy/Legion/FPS/LegionCommanderCharacter.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Parse.h"
#include "UObject/ConstructorHelpers.h"


bool ARecycleGameMode::AutoCommandNearestJunk()
{
	ARecycleJunkActor* BestJunk = nullptr;
	float BestDistSq = MAX_FLT;
	const FVector Center = GetDepositCenter();
	for (ARecycleJunkActor* Junk : JunkItems)
	{
		if (!Junk || !Junk->IsAvailableForPickup() || IsJunkAssigned(Junk)) { continue; }
		const float D2 = FVector::DistSquared(Junk->GetActorLocation(), Center);
		if (D2 < BestDistSq)
		{
			BestDistSq = D2;
			BestJunk = Junk;
		}
	}
	if (!BestJunk) { return false; }
	const bool bOk = CommandPickup(BestJunk);
	UE_LOG(LogERRecycle, Log, TEXT("[RecycleSmoke] command %s -> %d"), *BestJunk->GetDisplayName(), bOk ? 1 : 0);
	return bOk;
}

void ARecycleGameMode::ApplyRecycleTwilightMood()
{
	UWorld* World = GetWorld();
	if (!World) { return; }

	auto ApplyDarkPostProcess = [](FPostProcessSettings& Settings)
	{
		Settings.bOverride_AutoExposureBias = true;
		Settings.AutoExposureBias = -0.90f;
		Settings.bOverride_AutoExposureMinBrightness = true;
		Settings.AutoExposureMinBrightness = -0.35f;
		Settings.bOverride_AutoExposureMaxBrightness = true;
		Settings.AutoExposureMaxBrightness = 3.5f;
		Settings.bOverride_ColorSaturation = true;
		Settings.ColorSaturation = FVector4(0.66f, 0.70f, 0.78f, 1.0f);
		Settings.bOverride_ColorGain = true;
		Settings.ColorGain = FVector4(0.94f, 0.97f, 1.03f, 1.0f);
		Settings.bOverride_VignetteIntensity = true;
		Settings.VignetteIntensity = 0.62f;
	};

	bool bFoundUnboundPPV = false;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!Actor) { continue; }

		if (ADirectionalLight* Sun = Cast<ADirectionalLight>(Actor))
		{
			if (UDirectionalLightComponent* LC = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
			{
				LC->SetMobility(EComponentMobility::Movable);
				FRotator SunRot = Sun->GetActorRotation();
				SunRot.Pitch = FMath::Clamp(SunRot.Pitch, -9.0f, -5.5f);
				Sun->SetActorRotation(SunRot);
				LC->SetIntensity(FMath::Clamp(LC->Intensity * 0.24f, 0.70f, 1.45f));
				const FLinearColor CoolTwilight = FMath::Lerp(LC->GetLightColor(), FLinearColor(0.50f, 0.64f, 0.88f, 1.0f), 0.55f);
				LC->SetLightColor(CoolTwilight);
			}
		}
		else if (ASkyLight* Sky = Cast<ASkyLight>(Actor))
		{
			if (USkyLightComponent* SC = Sky->GetLightComponent())
			{
				SC->SetMobility(EComponentMobility::Movable);
				SC->SetIntensity(FMath::Clamp(SC->Intensity * 0.22f, 0.14f, 0.25f));
				SC->SetLightColor(FLinearColor(0.40f, 0.50f, 0.68f, 1.0f));
				SC->RecaptureSky();
			}
		}
		else if (AExponentialHeightFog* Fog = Cast<AExponentialHeightFog>(Actor))
		{
			if (UExponentialHeightFogComponent* FC = Fog->GetComponent())
			{
				FC->SetMobility(EComponentMobility::Movable);
				FC->SetVolumetricFog(true);
				FC->SetFogDensity(FMath::Max(FC->FogDensity, 0.020f));
				FC->SetVolumetricFogExtinctionScale(2.0f);
				FC->SetVolumetricFogScatteringDistribution(0.65f);
				FC->SetVolumetricFogDistance(7500.0f);
				FC->SetFogInscatteringColor(FC->FogInscatteringLuminance * FLinearColor(0.20f, 0.23f, 0.30f, 1.0f));
				FC->SetVolumetricFogAlbedo(FColor(150, 170, 195, 255));
			}
		}
		else if (APostProcessVolume* PPV = Cast<APostProcessVolume>(Actor))
		{
			if (PPV->bUnbound)
			{
				bFoundUnboundPPV = true;
			}
			ApplyDarkPostProcess(PPV->Settings);
		}
	}

	if (!bFoundUnboundPPV)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (APostProcessVolume* DarkPPV = World->SpawnActor<APostProcessVolume>(APostProcessVolume::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params))
		{
			DarkPPV->bUnbound = true;
			DarkPPV->Priority = 10.0f;
			ApplyDarkPostProcess(DarkPPV->Settings);
		}
	}

	UE_LOG(LogERRecycle, Log, TEXT("[Recycle] twilight mood applied (volumetric fog + dark EV)"));
}

void ARecycleGameMode::DiscoverPortal()
{
	if (bPortalDiscovered) { return; }
	bPortalDiscovered = true;
	PortalPingRemaining = 0.0f;

	if (URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this))
	{
		Soundscape->PlayPortalDiscoveredElegy();
	}
	if (UERSacredMusicSubsystem* Sacred = UERSacredMusicSubsystem::Get(this))
	{
		Sacred->TriggerSacredAccent();
	}

	const FVector PortalCenter = GetDepositCenter();
	for (ARecycleDrone* Drone : Drones)
	{
		if (IsValid(Drone) && Drone->GetState() == ERecycleDroneState::EscortingCargo)
		{
			Drone->RedirectToPortal(PortalCenter);
		}
	}

	SetCommandFeedback(TEXT("已发现折跃传送门 · 无人机转运入库，抵达后按 E 启动折跃稳定"));
	UE_LOG(LogERRecycle, Log, TEXT("[Recycle] portal discovered at %s"), *PortalCenter.ToCompactString());
}

void ARecycleGameMode::NotifyPlayerGunshot(const FVector& ShotLocation)
{
	if (!bMissionStarted || bMissionFinished) { return; }
	constexpr float GunshotAlertRadiusSq = 5500.0f * 5500.0f;
	for (ARecycleEnemyDrone* Enemy : EnemyDrones)
	{
		if (IsValid(Enemy) && FVector::DistSquared(Enemy->GetActorLocation(), ShotLocation) <= GunshotAlertRadiusSq)
		{
			Enemy->AlertToLocation(ShotLocation);
		}
	}
}

void ARecycleGameMode::UpdatePortalDiscoveryAndDread(float DeltaSeconds)
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const ARecyclePlayerController* PC = Cast<ARecyclePlayerController>(UGameplayStatics::GetPlayerController(this, 0));

	if (!bPortalDiscovered && DepositZone && Player)
	{
		const FVector PlayerPos = Player->GetActorLocation();
		const FVector PortalPos = DepositZone->GetActorLocation();
		const float Dist2D = FVector::Dist2D(PlayerPos, PortalPos);
		bool bLookingAtPortal = false;
		if (PC && Dist2D <= 4200.0f)
		{
			FVector ViewLoc;
			FRotator ViewRot;
			PC->GetPlayerViewPoint(ViewLoc, ViewRot);
			const FVector ToPortalDir = ((PortalPos + FVector(0.0f, 0.0f, 440.0f)) - ViewLoc).GetSafeNormal();
			bLookingAtPortal = (FVector::DotProduct(ViewRot.Vector(), ToPortalDir) > 0.78f);
		}
		if (Dist2D <= 2800.0f || bLookingAtPortal)
		{
			DiscoverPortal();
		}
	}

	float NearestDist = 100000.0f;
	bool bAnyInSearchlight = false;
	bool bAnyLockingPlayer = false;
	bool bAnyInvestigatingNear = false;

	if (Player)
	{
		const FVector PlayerPos = Player->GetActorLocation();
		for (ARecycleEnemyDrone* Enemy : EnemyDrones)
		{
			if (!IsValid(Enemy)) { continue; }
			const float Dist = FVector::Dist(Enemy->GetActorLocation(), PlayerPos);
			NearestDist = FMath::Min(NearestDist, Dist);
			if (Enemy->IsPlayerInSearchlight()) { bAnyInSearchlight = true; }
			if ((Enemy->GetEnemyState() == ERecycleEnemyState::Locking || Enemy->GetEnemyState() == ERecycleEnemyState::Attacking)
				&& Enemy->GetCurrentTarget() == Player)
			{
				bAnyLockingPlayer = true;
			}
			if (Enemy->GetEnemyState() == ERecycleEnemyState::Investigate && Dist <= 4200.0f)
			{
				bAnyInvestigatingNear = true;
			}
		}
	}

	if (bAnyLockingPlayer)
	{
		PlayerStealthState = ERecycleStealthState::Locked;
	}
	else if (bAnyInSearchlight)
	{
		PlayerStealthState = ERecycleStealthState::SearchlightExposed;
	}
	else if (PC && PC->IsFlashlightExposing())
	{
		PlayerStealthState = ERecycleStealthState::FlashlightExposed;
	}
	else
	{
		PlayerStealthState = ERecycleStealthState::Hidden;
	}

	float TargetDread = FMath::Clamp(1.0f - (NearestDist - 900.0f) / 3600.0f, 0.0f, 0.68f);
	if (bAnyInvestigatingNear)
	{
		TargetDread = FMath::Min(0.85f, TargetDread + 0.25f);
	}
	if (bAnyInSearchlight)
	{
		TargetDread = FMath::Max(TargetDread, 0.90f);
	}
	if (bAnyLockingPlayer || Phase == ERecycleMissionPhase::ExtractionHold)
	{
		TargetDread = 1.0f;
	}

	CurrentDreadIntensity = FMath::FInterpTo(CurrentDreadIntensity, TargetDread, DeltaSeconds, 2.0f);
	if (URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this))
	{
		Soundscape->SetDreadIntensity(CurrentDreadIntensity);
	}
}
