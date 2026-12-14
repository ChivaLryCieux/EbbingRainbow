// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/DroneSystem/RecycleSoundscapeSubsystem.h"

#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Core/ERAssetCatalog.h"
#include "Core/ERLog.h"
#include "Legacy/DroneSystem/RecycleGameMode.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"

URecycleSoundscapeSubsystem* URecycleSoundscapeSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<URecycleSoundscapeSubsystem>() : nullptr;
}

bool URecycleSoundscapeSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}
	if (const UWorld* World = Cast<UWorld>(Outer))
	{
		return World->IsGameWorld();
	}
	return false;
}

bool URecycleSoundscapeSubsystem::IsRecycleWorld(const UWorld& InWorld) const
{
	if (InWorld.GetMapName().Contains(TEXT("Lvl_Recycle")))
	{
		return true;
	}
	if (const AGameModeBase* GM = InWorld.GetAuthGameMode())
	{
		return GM->IsA<ARecycleGameMode>();
	}
	return false;
}

void URecycleSoundscapeSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	bIsRecycleScene = IsRecycleWorld(InWorld);
	if (!bIsRecycleScene)
	{
		return;
	}

	SoundRng.Initialize(static_cast<int32>(FPlatformTime::Cycles() ^ 0x20261209u));
	WindElapsed = SoundRng.FRandRange(0.0f, 30.0f);
	NextDistantMechTimer = SoundRng.FRandRange(12.0f, 24.0f);
	NextElegyTimer = SoundRng.FRandRange(16.0f, 26.0f);

	const bool bNoSoundFlag = FParse::Param(FCommandLine::Get(), TEXT("nosound"));
	bAudioAvailable = !bNoSoundFlag && InWorld.GetAudioDevice().IsValid();

	if (bAudioAvailable)
	{
		CreateAttenuations();
		LoadAssets(InWorld);
		if (WindBedAsset)
		{
			WindBedComp = UGameplayStatics::SpawnSound2D(&InWorld, WindBedAsset, 0.01f, 1.0f, 0.0f, nullptr, false, false);
			if (WindBedComp)
			{
				WindBedComp->bAutoDestroy = false;
				WindBedComp->bIsUISound = false;
			}
		}
		if (WindGustAsset)
		{
			WindGustComp = UGameplayStatics::SpawnSound2D(&InWorld, WindGustAsset, 0.01f, 1.0f, 0.0f, nullptr, false, false);
			if (WindGustComp)
			{
				WindGustComp->bAutoDestroy = false;
				WindGustComp->bIsUISound = false;
			}
		}
		if (BgmDesolationAsset)
		{
			BgmDesolationComp = UGameplayStatics::SpawnSound2D(&InWorld, BgmDesolationAsset, 0.02f, 1.0f, 0.0f, nullptr, false, false);
			if (BgmDesolationComp)
			{
				BgmDesolationComp->bAutoDestroy = false;
				BgmDesolationComp->bIsUISound = true;
				BgmDesolationComp->bAllowSpatialization = false;
			}
		}
		if (BgmDreadAsset)
		{
			BgmDreadComp = UGameplayStatics::SpawnSound2D(&InWorld, BgmDreadAsset, 0.001f, 1.0f, 0.0f, nullptr, false, false);
			if (BgmDreadComp)
			{
				BgmDreadComp->bAutoDestroy = false;
				BgmDreadComp->bIsUISound = true;
				BgmDreadComp->bAllowSpatialization = false;
			}
		}
	}

	UE_LOG(LogERRecycle, Log, TEXT("[RecycleAudio] loaded=%d/22 audio=%s"),
		LoadedCount, bAudioAvailable ? TEXT("active") : TEXT("muted_or_null"));
}

void URecycleSoundscapeSubsystem::Deinitialize()
{
	auto StopDestroy = [](TObjectPtr<UAudioComponent>& Comp)
	{
		if (Comp)
		{
			Comp->Stop();
			Comp->DestroyComponent();
			Comp = nullptr;
		}
	};
	StopDestroy(WindBedComp);
	StopDestroy(WindGustComp);
	StopDestroy(BgmDesolationComp);
	StopDestroy(BgmDreadComp);
	Super::Deinitialize();
}

TStatId URecycleSoundscapeSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URecycleSoundscapeSubsystem, STATGROUP_Tickables);
}

void URecycleSoundscapeSubsystem::CreateAttenuations()
{
	MechanicalAttenuation = NewObject<USoundAttenuation>(this);
	MechanicalAttenuation->Attenuation.bAttenuate = true;
	MechanicalAttenuation->Attenuation.bSpatialize = true;
	MechanicalAttenuation->Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::Logarithmic;
	MechanicalAttenuation->Attenuation.AttenuationShapeExtents = FVector(250.0f, 0.0f, 0.0f);
	MechanicalAttenuation->Attenuation.FalloffDistance = 4200.0f;

	BeaconAttenuation = NewObject<USoundAttenuation>(this);
	BeaconAttenuation->Attenuation.bAttenuate = true;
	BeaconAttenuation->Attenuation.bSpatialize = true;
	BeaconAttenuation->Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::Logarithmic;
	BeaconAttenuation->Attenuation.AttenuationShapeExtents = FVector(450.0f, 0.0f, 0.0f);
	BeaconAttenuation->Attenuation.FalloffDistance = 6800.0f;

	DistantAttenuation = NewObject<USoundAttenuation>(this);
	DistantAttenuation->Attenuation.bAttenuate = true;
	DistantAttenuation->Attenuation.bSpatialize = true;
	DistantAttenuation->Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::Logarithmic;
	DistantAttenuation->Attenuation.AttenuationShapeExtents = FVector(2000.0f, 0.0f, 0.0f);
	DistantAttenuation->Attenuation.FalloffDistance = 18000.0f;

	PortalAttenuation = NewObject<USoundAttenuation>(this);
	PortalAttenuation->Attenuation.bAttenuate = true;
	PortalAttenuation->Attenuation.bSpatialize = true;
	PortalAttenuation->Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::Logarithmic;
	PortalAttenuation->Attenuation.AttenuationShapeExtents = FVector(700.0f, 0.0f, 0.0f);
	PortalAttenuation->Attenuation.FalloffDistance = 8000.0f;

	EnemyHumAttenuation = NewObject<USoundAttenuation>(this);
	EnemyHumAttenuation->Attenuation.bAttenuate = true;
	EnemyHumAttenuation->Attenuation.bSpatialize = true;
	EnemyHumAttenuation->Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::Logarithmic;
	EnemyHumAttenuation->Attenuation.AttenuationShapeExtents = FVector(350.0f, 0.0f, 0.0f);
	EnemyHumAttenuation->Attenuation.FalloffDistance = 4800.0f;
}

void URecycleSoundscapeSubsystem::LoadAssets(UWorld& InWorld)
{
	if (bAssetsLoaded) { return; }
	UERAssetCatalog* Catalog = UERAssetCatalog::Get(&InWorld);
	if (!Catalog) { return; }

	LoadedCount = 0;
	auto LoadOne = [&](const TCHAR* Path) -> USoundWave*
	{
		USoundWave* Wave = Catalog->LoadAsset<USoundWave>(Path);
		if (Wave) { ++LoadedCount; }
		return Wave;
	};

	WindBedAsset        = LoadOne(TEXT("/Game/Audio/Recycle/SW_Recycle_Wind_Bed.SW_Recycle_Wind_Bed"));
	WindGustAsset       = LoadOne(TEXT("/Game/Audio/Recycle/SW_Recycle_Wind_Gust.SW_Recycle_Wind_Gust"));
	DistantMechAsset    = LoadOne(TEXT("/Game/Audio/Recycle/SW_Recycle_Distant_Mech.SW_Recycle_Distant_Mech"));
	CommandConfirmAsset = LoadOne(TEXT("/Game/Audio/Recycle/SW_Recycle_Command_Confirm.SW_Recycle_Command_Confirm"));
	CommandRejectAsset  = LoadOne(TEXT("/Game/Audio/Recycle/SW_Recycle_Command_Reject.SW_Recycle_Command_Reject"));
	DroneRotorAsset     = LoadOne(TEXT("/Game/Audio/Recycle/SW_Recycle_Drone_Rotor.SW_Recycle_Drone_Rotor"));
	WinchSpoolAsset     = LoadOne(TEXT("/Game/Audio/Recycle/SW_Recycle_Winch_Spool.SW_Recycle_Winch_Spool"));
	HookLatchAsset      = LoadOne(TEXT("/Game/Audio/Recycle/SW_Recycle_Hook_Latch.SW_Recycle_Hook_Latch"));
	HookReleaseAsset    = LoadOne(TEXT("/Game/Audio/Recycle/SW_Recycle_Hook_Release.SW_Recycle_Hook_Release"));
	CargoImpactAsset    = LoadOne(TEXT("/Game/Audio/Recycle/SW_Recycle_Cargo_Impact.SW_Recycle_Cargo_Impact"));
	BeaconPulseAsset    = LoadOne(TEXT("/Game/Audio/Recycle/SW_Recycle_Beacon_Pulse.SW_Recycle_Beacon_Pulse"));
	ScanPulseAsset      = LoadOne(TEXT("/Game/Audio/Recycle/SW_Recycle_Scan_Pulse.SW_Recycle_Scan_Pulse"));
	EnemyLockAsset      = LoadOne(TEXT("/Game/Audio/Recycle/SW_Recycle_Enemy_Lock.SW_Recycle_Enemy_Lock"));
	EnemyFireAsset      = LoadOne(TEXT("/Game/Audio/Recycle/SW_Recycle_Enemy_Fire.SW_Recycle_Enemy_Fire"));
	EnemyExplodeAsset   = LoadOne(TEXT("/Game/Audio/Recycle/SW_Recycle_Enemy_Explode.SW_Recycle_Enemy_Explode"));
	ExtractAlarmAsset   = LoadOne(TEXT("/Game/Audio/Recycle/SW_Recycle_Extract_Alarm.SW_Recycle_Extract_Alarm"));
	BgmDesolationAsset  = LoadOne(TEXT("/Game/Audio/Recycle/SW_Recycle_BGM_Desolation.SW_Recycle_BGM_Desolation"));
	BgmDreadAsset       = LoadOne(TEXT("/Game/Audio/Recycle/SW_Recycle_BGM_Dread.SW_Recycle_BGM_Dread"));
	BgmElegyAsset       = LoadOne(TEXT("/Game/Audio/Recycle/SW_Recycle_BGM_Elegy.SW_Recycle_BGM_Elegy"));
	PortalHumAsset      = LoadOne(TEXT("/Game/Audio/Recycle/SW_Recycle_Portal_Hum.SW_Recycle_Portal_Hum"));
	EnemyHumAsset       = LoadOne(TEXT("/Game/Audio/Recycle/SW_Recycle_Enemy_Hum.SW_Recycle_Enemy_Hum"));
	SpottedStingAsset   = LoadOne(TEXT("/Game/Audio/Recycle/SW_Recycle_Spotted_Sting.SW_Recycle_Spotted_Sting"));
	bAssetsLoaded = true;
}

void URecycleSoundscapeSubsystem::Tick(float DeltaTime)
{
	if (!bIsRecycleScene || DeltaTime <= 0.0f) { return; }
	UWorld* World = GetWorld();
	if (!World) { return; }

	UpdateWindField(DeltaTime, *World);
	if (bAudioAvailable)
	{
		UpdateAmbience(DeltaTime, *World);
	}
}

void URecycleSoundscapeSubsystem::UpdateWindField(float DeltaTime, UWorld& World)
{
	WindElapsed += DeltaTime;

	// 多频平滑阵风包络 (12-18s 周期的阵风浪涌)
	const float WaveA = 0.5f + 0.5f * FMath::Sin(WindElapsed * 0.42f);
	const float WaveB = 0.5f + 0.5f * FMath::Sin(WindElapsed * 0.27f + 1.4f);
	const float WaveC = 0.5f + 0.5f * FMath::Sin(WindElapsed * 0.91f + 0.5f);
	const float BaseGust = FMath::Clamp(0.14f + 0.62f * WaveA * WaveB + 0.24f * WaveC * WaveA, 0.08f, 1.0f);
	const float TargetGust = FMath::Clamp(BaseGust + StormPressure * 0.35f, 0.08f, 1.0f);
	GustIntensity = FMath::FInterpTo(GustIntensity, TargetGust, DeltaTime, 1.4f);

	const float WindYaw = WindElapsed * 0.06f;
	const FVector Dir(FMath::Cos(WindYaw), FMath::Sin(WindYaw), 0.0f);
	const float Magnitude = FMath::Lerp(110.0f, 340.0f, GustIntensity);
	CurrentWindVector = Dir * Magnitude;

	if (const APlayerController* PC = World.GetFirstPlayerController())
	{
		const FRotator CamRot = PC->GetControlRotation();
		const FVector CamRight = FRotationMatrix(FRotator(0.0f, CamRot.Yaw, 0.0f)).GetScaledAxis(EAxis::Y);
		const float Lateral = FVector::DotProduct(Dir, CamRight);
		WindScreenDir = FVector2D(FMath::Clamp(Lateral, -1.0f, 1.0f), 0.18f + 0.16f * GustIntensity).GetSafeNormal();
	}
}

void URecycleSoundscapeSubsystem::UpdateAmbience(float DeltaTime, UWorld& World)
{
	float SpeedAlpha = 0.0f;
	FVector PlayerPos = FVector::ZeroVector;
	if (const APawn* Player = UGameplayStatics::GetPlayerPawn(&World, 0))
	{
		PlayerPos = Player->GetActorLocation();
		SpeedAlpha = FMath::Clamp(Player->GetVelocity().Size() / 650.0f, 0.0f, 1.0f);
	}

	const float BedVol = 0.42f + 0.16f * GustIntensity + 0.08f * SpeedAlpha;
	if (WindBedComp)
	{
		WindBedComp->SetVolumeMultiplier(BedVol);
	}
	if (WindGustComp)
	{
		WindGustComp->SetVolumeMultiplier(0.06f + 0.56f * GustIntensity);
		WindGustComp->SetPitchMultiplier(0.94f + 0.14f * GustIntensity);
	}

	// 动态压迫感配乐层 (Desolation 冷寂底盘 <-> Dread 探照灯逼近心跳压迫)
	const float DreadSpeed = (TargetDreadIntensity > CurrentDreadIntensity) ? 2.8f : 0.65f;
	CurrentDreadIntensity = FMath::FInterpTo(CurrentDreadIntensity, TargetDreadIntensity, DeltaTime, DreadSpeed);
	if (BgmDesolationComp)
	{
		BgmDesolationComp->SetVolumeMultiplier(FMath::Lerp(0.62f, 0.36f, CurrentDreadIntensity));
	}
	if (BgmDreadComp)
	{
		BgmDreadComp->SetVolumeMultiplier(FMath::Clamp(CurrentDreadIntensity * 0.88f, 0.001f, 0.88f));
		BgmDreadComp->SetPitchMultiplier(FMath::Lerp(0.96f, 1.05f, CurrentDreadIntensity));
	}

	NextElegyTimer -= DeltaTime;
	if (NextElegyTimer <= 0.0f)
	{
		NextElegyTimer = SoundRng.FRandRange(30.0f, 52.0f);
		if (BgmElegyAsset && CurrentDreadIntensity < 0.35f)
		{
			UGameplayStatics::PlaySound2D(&World, BgmElegyAsset, 0.58f, 1.0f);
		}
	}

	NextDistantMechTimer -= DeltaTime;
	if (NextDistantMechTimer <= 0.0f)
	{
		NextDistantMechTimer = SoundRng.FRandRange(20.0f, 42.0f);
		if (DistantMechAsset)
		{
			const float Angle = SoundRng.FRandRange(0.0f, 2.0f * PI);
			const float Dist = SoundRng.FRandRange(6000.0f, 12000.0f);
			const FVector PlayLoc = PlayerPos + FVector(FMath::Cos(Angle) * Dist, FMath::Sin(Angle) * Dist, 450.0f);
			UGameplayStatics::PlaySoundAtLocation(&World, DistantMechAsset, PlayLoc,
				SoundRng.FRandRange(0.45f, 0.70f), SoundRng.FRandRange(0.90f, 1.08f), 0.0f, DistantAttenuation);
		}
	}
}

void URecycleSoundscapeSubsystem::PlayCommandConfirm()
{
	if (!bAudioAvailable || !CommandConfirmAsset || !GetWorld()) { return; }
	UGameplayStatics::PlaySound2D(GetWorld(), CommandConfirmAsset, 0.62f, 1.0f);
}

void URecycleSoundscapeSubsystem::PlayCommandReject()
{
	if (!bAudioAvailable || !CommandRejectAsset || !GetWorld()) { return; }
	UGameplayStatics::PlaySound2D(GetWorld(), CommandRejectAsset, 0.58f, 1.0f);
}

void URecycleSoundscapeSubsystem::PlayHookLatch(const FVector& Location)
{
	if (!bAudioAvailable || !HookLatchAsset || !GetWorld()) { return; }
	UGameplayStatics::PlaySoundAtLocation(GetWorld(), HookLatchAsset, Location, 0.85f, 1.0f, 0.0f, MechanicalAttenuation);
}

void URecycleSoundscapeSubsystem::PlayHookRelease(const FVector& Location)
{
	if (!bAudioAvailable || !HookReleaseAsset || !GetWorld()) { return; }
	UGameplayStatics::PlaySoundAtLocation(GetWorld(), HookReleaseAsset, Location, 0.78f, 1.0f, 0.0f, MechanicalAttenuation);
}

void URecycleSoundscapeSubsystem::PlayCargoImpact(const FVector& Location, float Intensity01, float MassKg)
{
	if (!bAudioAvailable || !CargoImpactAsset || !GetWorld()) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastImpactSfxTime < 0.15f) { return; }
	LastImpactSfxTime = Now;

	const float Clamped = FMath::Clamp(Intensity01, 0.15f, 1.0f);
	const float Vol = FMath::Lerp(0.35f, 0.95f, Clamped);
	const float MassPitch = FMath::Lerp(1.12f, 0.82f, FMath::Clamp(MassKg / 20.0f, 0.0f, 1.0f));
	UGameplayStatics::PlaySoundAtLocation(GetWorld(), CargoImpactAsset, Location, Vol, MassPitch, 0.0f, MechanicalAttenuation);
}

void URecycleSoundscapeSubsystem::PlayScanPulse()
{
	if (!bAudioAvailable || !ScanPulseAsset || !GetWorld()) { return; }
	UGameplayStatics::PlaySound2D(GetWorld(), ScanPulseAsset, 0.72f, 1.0f);
}

void URecycleSoundscapeSubsystem::PlayExtractAlarm()
{
	if (!bAudioAvailable || !ExtractAlarmAsset || !GetWorld()) { return; }
	UGameplayStatics::PlaySound2D(GetWorld(), ExtractAlarmAsset, 0.80f, 1.0f);
}

void URecycleSoundscapeSubsystem::PlayEnemyLock(const FVector& Location)
{
	if (!bAudioAvailable || !EnemyLockAsset || !GetWorld()) { return; }
	UGameplayStatics::PlaySoundAtLocation(GetWorld(), EnemyLockAsset, Location, 0.85f, 1.0f, 0.0f, BeaconAttenuation);
}

void URecycleSoundscapeSubsystem::PlayEnemyFire(const FVector& Location)
{
	if (!bAudioAvailable || !EnemyFireAsset || !GetWorld()) { return; }
	UGameplayStatics::PlaySoundAtLocation(GetWorld(), EnemyFireAsset, Location, 0.90f, 1.0f, 0.0f, BeaconAttenuation);
}

void URecycleSoundscapeSubsystem::PlayEnemyExplode(const FVector& Location)
{
	if (!bAudioAvailable || !EnemyExplodeAsset || !GetWorld()) { return; }
	UGameplayStatics::PlaySoundAtLocation(GetWorld(), EnemyExplodeAsset, Location, 0.95f, 1.0f, 0.0f, DistantAttenuation);
}

void URecycleSoundscapeSubsystem::PlayHitConfirm(bool bKill)
{
	if (!bAudioAvailable || !CommandConfirmAsset || !GetWorld()) { return; }
	UGameplayStatics::PlaySound2D(GetWorld(), CommandConfirmAsset, bKill ? 0.80f : 0.55f, bKill ? 1.15f : 1.55f);
}

void URecycleSoundscapeSubsystem::PlayFlashlightToggle(bool bTurnOn)
{
	if (!bAudioAvailable || !GetWorld()) { return; }
	USoundWave* ClickAsset = HookReleaseAsset ? HookReleaseAsset.Get() : CommandConfirmAsset.Get();
	if (!ClickAsset) { return; }
	UGameplayStatics::PlaySound2D(GetWorld(), ClickAsset, 0.38f, bTurnOn ? 1.75f : 1.35f);
}

void URecycleSoundscapeSubsystem::PlaySpottedSting()
{
	if (!bAudioAvailable || !SpottedStingAsset || !GetWorld()) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastSpottedStingTime < 5.0f) { return; }
	LastSpottedStingTime = Now;
	UGameplayStatics::PlaySound2D(GetWorld(), SpottedStingAsset, 0.85f, 1.0f);
}

void URecycleSoundscapeSubsystem::PlayPortalDiscoveredElegy()
{
	if (!bAudioAvailable || !BgmElegyAsset || !GetWorld()) { return; }
	UGameplayStatics::PlaySound2D(GetWorld(), BgmElegyAsset, 0.78f, 1.0f);
	NextElegyTimer = SoundRng.FRandRange(32.0f, 48.0f);
}
