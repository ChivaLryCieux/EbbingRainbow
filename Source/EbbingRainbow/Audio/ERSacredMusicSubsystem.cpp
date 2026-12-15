// Copyright Epic Games, Inc. All Rights Reserved.

#include "Audio/ERSacredMusicSubsystem.h"

#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Core/ERAssetCatalog.h"
#include "Core/ERLog.h"
#include "Legacy/DroneSystem/RecycleDrone.h"
#include "Legacy/DroneSystem/RecycleEnemyDrone.h"
#include "Legacy/DroneSystem/RecycleGameMode.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Legacy/Hall/HallGameMode.h"
#include "Sanctum/SanctumGameMode.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sound/SoundWave.h"

static TAutoConsoleVariable<float> CVarERMusicVolume(
	TEXT("ER.Music.Volume"),
	0.75f,
	TEXT("Master volume multiplier for EbbingRainbow procedural sacred music (0.0 - 1.5)."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarERMusicMute(
	TEXT("ER.Music.Mute"),
	0,
	TEXT("Mute EbbingRainbow procedural sacred music (0 = unmuted, 1 = muted)."),
	ECVF_Default);

static TWeakObjectPtr<UERSacredMusicSubsystem> GActiveSacredMusicSubsystem;

static const TCHAR* SceneToString(EERSacredMusicScene Scene)
{
	switch (Scene)
	{
	case EERSacredMusicScene::Hall:    return TEXT("Hall");
	case EERSacredMusicScene::Sanctum: return TEXT("Sanctum");
	case EERSacredMusicScene::Recycle: return TEXT("Recycle");
	case EERSacredMusicScene::Legion:  return TEXT("Legion");
	case EERSacredMusicScene::Route:   return TEXT("Route");
	case EERSacredMusicScene::Arena:   return TEXT("Arena");
	default:                           return TEXT("Default");
	}
}

UERSacredMusicSubsystem* UERSacredMusicSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UERSacredMusicSubsystem>() : nullptr;
}

bool UERSacredMusicSubsystem::ShouldCreateSubsystem(UObject* Outer) const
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

void UERSacredMusicSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	GActiveSacredMusicSubsystem = this;
	MusicRng.Initialize(static_cast<int32>(FPlatformTime::Cycles() ^ 0x20261202u));

	CurrentScene = DetectScene(InWorld);
	const bool bNoSoundFlag = FParse::Param(FCommandLine::Get(), TEXT("nosound"));
	bAudioAvailable = !bNoSoundFlag && InWorld.GetAudioDevice().IsValid();

	if (bAudioAvailable)
	{
		LoadMusicAssets(InWorld);
	}
	else
	{
		UE_LOG(LogERAudio, Log, TEXT("[ERMusic] scene=%s audio=muted_or_null (nosound=%d audioDevice=%d)"),
			SceneToString(CurrentScene), bNoSoundFlag ? 1 : 0, InWorld.GetAudioDevice().IsValid() ? 1 : 0);
	}

	// 初始化各情景的基础配乐曲线
	switch (CurrentScene)
	{
	case EERSacredMusicScene::Hall:
		TargetDroneVol = 0.52f;
		TargetWindVol = 0.0f;
		TargetThreatVol = 0.0f;
		TargetExtractVol = 0.0f;
		ScheduleNextChoirPhrase(18.0f, 32.0f);
		HarmonicTimer = 3.5f; // 大厅进入 3.5s 后送出一声极轻微的高空泛音
		break;

	case EERSacredMusicScene::Sanctum:
		TargetDroneVol = 0.44f;
		TargetWindVol = 0.0f;
		TargetThreatVol = 0.0f;
		TargetExtractVol = 0.0f;
		ScheduleNextChoirPhrase(18.0f, 34.0f);
		ScheduleNextHarmonic(22.0f, 40.0f);
		break;

	case EERSacredMusicScene::Recycle:
		TargetDroneVol = 0.14f;
		TargetWindVol = 0.0f;
		TargetThreatVol = 0.0f;
		TargetExtractVol = 0.0f;
		ScheduleNextChoirPhrase(28.0f, 48.0f);
		ScheduleNextHarmonic(30.0f, 50.0f);
		break;

	case EERSacredMusicScene::Legion:
		TargetDroneVol = 0.48f;
		TargetWindVol = 0.25f;
		TargetThreatVol = 0.0f;
		TargetExtractVol = 0.0f;
		ScheduleNextChoirPhrase(20.0f, 36.0f);
		ScheduleNextHarmonic(28.0f, 48.0f);
		break;

	case EERSacredMusicScene::Arena:
		TargetDroneVol = 0.48f;
		TargetWindVol = InWorld.GetMapName().Contains(TEXT("Nature")) ? 0.25f : 0.0f;
		TargetThreatVol = 0.0f;
		TargetExtractVol = 0.0f;
		ScheduleNextChoirPhrase(22.0f, 38.0f);
		ScheduleNextHarmonic(30.0f, 48.0f);
		break;

	case EERSacredMusicScene::Route:
	default:
		TargetDroneVol = 0.48f;
		TargetWindVol = 0.0f;
		TargetThreatVol = 0.0f;
		TargetExtractVol = 0.0f;
		ScheduleNextChoirPhrase(22.0f, 38.0f);
		ScheduleNextHarmonic(30.0f, 50.0f);
		break;
	}

	UE_LOG(LogERAudio, Log, TEXT("[ERMusic] begin scene=%s audio=%s loaded=%d/10"),
		SceneToString(CurrentScene),
		bAudioAvailable ? TEXT("active") : TEXT("muted_or_null"),
		LoadedAssetCount);
}

void UERSacredMusicSubsystem::Deinitialize()
{
	StopAndDestroyComponent(DroneComp);
	StopAndDestroyComponent(WindComp);
	StopAndDestroyComponent(ThreatComp);
	StopAndDestroyComponent(ExtractComp);

	if (GActiveSacredMusicSubsystem.Get() == this)
	{
		GActiveSacredMusicSubsystem.Reset();
	}

	Super::Deinitialize();
}

TStatId UERSacredMusicSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UERSacredMusicSubsystem, STATGROUP_Tickables);
}

EERSacredMusicScene UERSacredMusicSubsystem::DetectScene(UWorld& InWorld) const
{
	const FString MapName = InWorld.GetMapName();
	if (MapName.Contains(TEXT("Lvl_Sanctum")))
	{
		return EERSacredMusicScene::Sanctum;
	}
	if (MapName.Contains(TEXT("Lvl_Hall")))
	{
		return EERSacredMusicScene::Hall;
	}
	if (MapName.Contains(TEXT("Lvl_Recycle")))
	{
		return EERSacredMusicScene::Recycle;
	}
	if (MapName.Contains(TEXT("Lvl_Legion")))
	{
		return EERSacredMusicScene::Legion;
	}
	if (MapName.Contains(TEXT("Lvl_Route")))
	{
		return EERSacredMusicScene::Route;
	}
	if (MapName.Contains(TEXT("Arena")))
	{
		return EERSacredMusicScene::Arena;
	}

	if (const AGameModeBase* GM = InWorld.GetAuthGameMode())
	{
		if (GM->IsA<ASanctumGameMode>())
		{
			return EERSacredMusicScene::Sanctum;
		}
		if (GM->IsA<AHallGameMode>())
		{
			return EERSacredMusicScene::Hall;
		}
		if (GM->IsA<ARecycleGameMode>())
		{
			return EERSacredMusicScene::Recycle;
		}
	}

	return EERSacredMusicScene::Default;
}

void UERSacredMusicSubsystem::LoadMusicAssets(UWorld& InWorld)
{
	if (bAssetsLoaded)
	{
		return;
	}

	UERAssetCatalog* Catalog = UERAssetCatalog::Get(&InWorld);
	if (!Catalog)
	{
		UE_LOG(LogERAudio, Warning, TEXT("[ERMusic] UERAssetCatalog unavailable; cannot load music assets"));
		return;
	}

	LoadedAssetCount = 0;
	auto LoadOne = [&](const TCHAR* Path) -> USoundWave*
	{
		USoundWave* Wave = Catalog->LoadAsset<USoundWave>(Path);
		if (Wave)
		{
			++LoadedAssetCount;
		}
		return Wave;
	};

	DroneBaseAsset = LoadOne(TEXT("/Game/Audio/Music/SW_Sacred_Drone_Base.SW_Sacred_Drone_Base"));
	WindNorthAsset = LoadOne(TEXT("/Game/Audio/Music/SW_Sacred_Wind_North.SW_Sacred_Wind_North"));

	ChoirPhraseAssets.Reset();
	const TCHAR* ChoirPaths[4] = {
		TEXT("/Game/Audio/Music/SW_Sacred_Choir_Phrase_01.SW_Sacred_Choir_Phrase_01"),
		TEXT("/Game/Audio/Music/SW_Sacred_Choir_Phrase_02.SW_Sacred_Choir_Phrase_02"),
		TEXT("/Game/Audio/Music/SW_Sacred_Choir_Phrase_03.SW_Sacred_Choir_Phrase_03"),
		TEXT("/Game/Audio/Music/SW_Sacred_Choir_Phrase_04.SW_Sacred_Choir_Phrase_04"),
	};
	for (const TCHAR* Path : ChoirPaths)
	{
		if (USoundWave* Wave = LoadOne(Path))
		{
			ChoirPhraseAssets.Add(Wave);
		}
	}

	HarmonicAssets.Reset();
	const TCHAR* HarmonicPaths[2] = {
		TEXT("/Game/Audio/Music/SW_Sacred_Harmonics_01.SW_Sacred_Harmonics_01"),
		TEXT("/Game/Audio/Music/SW_Sacred_Harmonics_02.SW_Sacred_Harmonics_02"),
	};
	for (const TCHAR* Path : HarmonicPaths)
	{
		if (USoundWave* Wave = LoadOne(Path))
		{
			HarmonicAssets.Add(Wave);
		}
	}

	ThreatLayerAsset = LoadOne(TEXT("/Game/Audio/Music/SW_Sacred_Threat_Layer.SW_Sacred_Threat_Layer"));
	ExtractPulseAsset = LoadOne(TEXT("/Game/Audio/Music/SW_Sacred_Extract_Pulse.SW_Sacred_Extract_Pulse"));
	bAssetsLoaded = true;
}

void UERSacredMusicSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || DeltaTime <= 0.0f)
	{
		return;
	}

	if (LootAccentCooldown > 0.0f)
	{
		LootAccentCooldown = FMath::Max(0.0f, LootAccentCooldown - DeltaTime);
	}

	if (CurrentScene == EERSacredMusicScene::Recycle)
	{
		UpdateRecycleState(*World, DeltaTime);
	}
	else if (CurrentScene == EERSacredMusicScene::Sanctum)
	{
		UpdateSanctumState(*World, DeltaTime);
	}
	else
	{
		// 非回收关卡允许调试覆盖 Threat / Extract
		ThreatIntensity = (DebugThreatOverride >= 0.0f) ? FMath::Clamp(DebugThreatOverride, 0.0f, 1.0f) : 0.0f;
		ExtractIntensity = (DebugExtractOverride >= 0.0f) ? FMath::Clamp(DebugExtractOverride, 0.0f, 1.0f) : 0.0f;
		TargetThreatVol = ThreatIntensity * 0.62f;
		TargetExtractVol = ExtractIntensity * 0.72f;
	}

	const bool bMuted = (CVarERMusicMute.GetValueOnGameThread() != 0);
	const float MasterVol = bMuted ? 0.0f : FMath::Clamp(CVarERMusicVolume.GetValueOnGameThread(), 0.0f, 1.5f);

	if (bAudioAvailable)
	{
		UpdateLayerComponent(DroneComp, DroneBaseAsset, CurrentDroneVol, TargetDroneVol * MasterVol, 0.85f, DeltaTime);
		UpdateLayerComponent(WindComp, WindNorthAsset, CurrentWindVol, TargetWindVol * MasterVol, 0.75f, DeltaTime);
		UpdateLayerComponent(ThreatComp, ThreatLayerAsset, CurrentThreatVol, TargetThreatVol * MasterVol, 1.45f, DeltaTime);
		UpdateLayerComponent(ExtractComp, ExtractPulseAsset, CurrentExtractVol, TargetExtractVol * MasterVol, 1.25f, DeltaTime);
	}

	// 稀疏生成式乐句调度 (大厅与探索期保持大量留白)
	ChoirTimer -= DeltaTime;
	if (ChoirTimer <= 0.0f)
	{
		if (bAudioAvailable && !bMuted && MasterVol > 0.01f && !bRecycleClosurePlayed)
		{
			const float BasePhraseVol = (CurrentScene == EERSacredMusicScene::Hall) ? 0.42f : ((CurrentScene == EERSacredMusicScene::Recycle) ? 0.36f : 0.50f);
			// 高威胁下稍微避让圣咏人声，给威胁震音留出空间
			const float ThreatDuck = 1.0f - 0.40f * FMath::Clamp(ThreatIntensity, 0.0f, 1.0f);
			if (ChoirPhraseAssets.Num() > 0)
			{
				int32 Pick = MusicRng.RandRange(0, ChoirPhraseAssets.Num() - 1);
				if (ChoirPhraseAssets.Num() > 1 && Pick == LastChoirIndex)
				{
					Pick = (Pick + 1) % ChoirPhraseAssets.Num();
				}
				LastChoirIndex = Pick;
				PlayOneShot2D(ChoirPhraseAssets[Pick], BasePhraseVol * ThreatDuck * MasterVol);
			}
		}

		if (CurrentScene == EERSacredMusicScene::Hall)
		{
			ScheduleNextChoirPhrase(26.0f, 44.0f);
		}
		else if (CurrentScene == EERSacredMusicScene::Recycle)
		{
			ScheduleNextChoirPhrase(28.0f, 48.0f);
		}
		else
		{
			ScheduleNextChoirPhrase(22.0f, 38.0f);
		}
	}

	HarmonicTimer -= DeltaTime;
	if (HarmonicTimer <= 0.0f)
	{
		if (bAudioAvailable && !bMuted && MasterVol > 0.01f && !bRecycleClosurePlayed)
		{
			const float BaseHarmVol = (CurrentScene == EERSacredMusicScene::Hall) ? 0.28f : 0.34f;
			if (HarmonicAssets.Num() > 0)
			{
				int32 Pick = MusicRng.RandRange(0, HarmonicAssets.Num() - 1);
				if (HarmonicAssets.Num() > 1 && Pick == LastHarmonicIndex)
				{
					Pick = (Pick + 1) % HarmonicAssets.Num();
				}
				LastHarmonicIndex = Pick;
				PlayOneShot2D(HarmonicAssets[Pick], BaseHarmVol * MasterVol);
			}
		}

		if (CurrentScene == EERSacredMusicScene::Hall)
		{
			ScheduleNextHarmonic(34.0f, 55.0f);
		}
		else if (CurrentScene == EERSacredMusicScene::Recycle)
		{
			ScheduleNextHarmonic(28.0f, 46.0f);
		}
		else
		{
			ScheduleNextHarmonic(30.0f, 48.0f);
		}
	}
}

void UERSacredMusicSubsystem::UpdateSanctumState(UWorld& World, float DeltaTime)
{
	const ASanctumGameMode* GM = World.GetAuthGameMode<ASanctumGameMode>();
	if (!GM)
	{
		return;
	}

	const bool bFinalTrial = GM->IsFinalTrialActive();
	const bool bTrial = GM->IsTrialActive();
	const bool bEngaged = GM->HasEngagedDrone();

	const float AutoThreat = bFinalTrial ? 1.0f : (bTrial ? 0.80f : (bEngaged ? 0.38f : 0.0f));
	const float AutoExtract = bFinalTrial ? 0.62f : 0.0f;

	const float DesiredThreat = (DebugThreatOverride >= 0.0f) ? FMath::Clamp(DebugThreatOverride, 0.0f, 1.0f) : AutoThreat;
	const float DesiredExtract = (DebugExtractOverride >= 0.0f) ? FMath::Clamp(DebugExtractOverride, 0.0f, 1.0f) : AutoExtract;

	ThreatIntensity = FMath::FInterpTo(ThreatIntensity, DesiredThreat, DeltaTime, 1.4f);
	ExtractIntensity = FMath::FInterpTo(ExtractIntensity, DesiredExtract, DeltaTime, 1.2f);
	TargetThreatVol = ThreatIntensity * 0.62f;
	TargetExtractVol = ExtractIntensity * 0.72f;
	TargetDroneVol = FMath::Lerp(0.44f, 0.56f, ThreatIntensity);
}

void UERSacredMusicSubsystem::UpdateRecycleState(UWorld& World, float DeltaTime)
{
	const ARecycleGameMode* GM = World.GetAuthGameMode<ARecycleGameMode>();
	if (!GM)
	{
		return;
	}

	if (GM->IsMissionFinished())
	{
		TargetDroneVol = 0.12f;
		TargetWindVol = 0.0f;
		ThreatIntensity = FMath::FInterpTo(ThreatIntensity, 0.0f, DeltaTime, 1.8f);
		ExtractIntensity = FMath::FInterpTo(ExtractIntensity, 0.0f, DeltaTime, 1.8f);
		TargetThreatVol = ThreatIntensity * 0.62f;
		TargetExtractVol = ExtractIntensity * 0.72f;

		if (!bRecycleClosurePlayed)
		{
			bRecycleClosurePlayed = true;
			if (HarmonicAssets.Num() > 0)
			{
				const bool bMuted = (CVarERMusicMute.GetValueOnGameThread() != 0);
				const float MasterVol = bMuted ? 0.0f : FMath::Clamp(CVarERMusicVolume.GetValueOnGameThread(), 0.0f, 1.5f);
				if (bAudioAvailable && MasterVol > 0.01f)
				{
					PlayOneShot2D(HarmonicAssets[0], 0.42f * MasterVol);
				}
			}
		}
		return;
	}

	const bool bMissionActive = (GM->GetTimeRemaining() < GM->GetMissionDuration() - KINDA_SMALL_NUMBER);
	if (!bMissionActive)
	{
		TargetDroneVol = 0.12f;
		TargetWindVol = 0.0f;
		TargetThreatVol = 0.0f;
		TargetExtractVol = 0.0f;
		return;
	}

	// 任务开场约 8s 后送出首段神性圣咏，避免盖过冷寂 BGM 开篇
	if (!bRecycleInitialPhraseScheduled)
	{
		bRecycleInitialPhraseScheduled = true;
		ChoirTimer = FMath::Min(ChoirTimer, 8.0f);
		LastObservedSecuredCount = GM->GetSecuredJunkCount();
	}

	// 1) 物资入库泛音点缀 (带 12s 冷却避免连续叮咚)
	const int32 SecuredNow = GM->GetSecuredJunkCount();
	if (SecuredNow > LastObservedSecuredCount)
	{
		LastObservedSecuredCount = SecuredNow;
		if (LootAccentCooldown <= 0.0f)
		{
			TriggerSacredAccent();
			LootAccentCooldown = 12.0f;
		}
	}

	// 2) 敌方无人机威胁检测 (距玩家或正在运货的友方无人机 <= 3500cm)
	float TargetThreat = 0.0f;
	if (DebugThreatOverride >= 0.0f)
	{
		TargetThreat = FMath::Clamp(DebugThreatOverride, 0.0f, 1.0f);
	}
	else
	{
		const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(&World, 0);
		TArray<FVector> ProtectedPoints;
		if (PlayerPawn)
		{
			ProtectedPoints.Add(PlayerPawn->GetActorLocation());
		}
		for (const ARecycleDrone* Drone : GM->GetDrones())
		{
			if (IsValid(Drone) && Drone->IsTransporting())
			{
				ProtectedPoints.Add(Drone->GetActorLocation());
			}
		}

		float NearestDistSq = 3500.0f * 3500.0f;
		if (GM->EnemyDroneCount > 0)
		{
			for (TActorIterator<ARecycleEnemyDrone> It(&World); It; ++It)
			{
				const ARecycleEnemyDrone* Enemy = *It;
				if (!IsValid(Enemy))
				{
					continue;
				}
				const FVector EnemyLoc = Enemy->GetActorLocation();
				for (const FVector& Pt : ProtectedPoints)
				{
					const float DistSq = FVector::DistSquared(EnemyLoc, Pt);
					if (DistSq < NearestDistSq)
					{
						NearestDistSq = DistSq;
					}
				}
			}
		}

		if (NearestDistSq < 3500.0f * 3500.0f)
		{
			const float Dist = FMath::Sqrt(NearestDistSq);
			TargetThreat = FMath::Clamp(1.0f - (Dist - 900.0f) / 2600.0f, 0.0f, 1.0f);
		}
	}
	ThreatIntensity = FMath::FInterpTo(ThreatIntensity, TargetThreat, DeltaTime, 1.6f);

	// 3) 撤离倒计时脉冲 (最后 25s 或 45% 任务时长)
	float TargetExtract = 0.0f;
	if (DebugExtractOverride >= 0.0f)
	{
		TargetExtract = FMath::Clamp(DebugExtractOverride, 0.0f, 1.0f);
	}
	else
	{
		const float Threshold = FMath::Min(25.0f, GM->GetMissionDuration() * 0.45f);
		const float Remaining = GM->GetTimeRemaining();
		if (Threshold > 1.0f && Remaining <= Threshold)
		{
			TargetExtract = FMath::Clamp(1.0f - (Remaining / Threshold), 0.15f, 1.0f);
		}
	}
	ExtractIntensity = FMath::FInterpTo(ExtractIntensity, TargetExtract, DeltaTime, 1.2f);

	TargetDroneVol = FMath::Lerp(0.14f, 0.22f, ExtractIntensity);
	TargetWindVol = 0.0f;
	TargetThreatVol = ThreatIntensity * 0.32f;
	TargetExtractVol = ExtractIntensity * 0.65f;
}

void UERSacredMusicSubsystem::UpdateLayerComponent(
	TObjectPtr<UAudioComponent>& Comp,
	USoundWave* Asset,
	float& CurrentVolume,
	float TargetVolume,
	float InterpSpeed,
	float DeltaTime)
{
	CurrentVolume = FMath::FInterpTo(CurrentVolume, TargetVolume, DeltaTime, InterpSpeed);

	if (!Asset)
	{
		return;
	}

	if (!Comp && TargetVolume > 0.005f)
	{
		UWorld* World = GetWorld();
		if (!World)
		{
			return;
		}
		Comp = UGameplayStatics::SpawnSound2D(World, Asset, FMath::Max(CurrentVolume, 0.001f), 1.0f, 0.0f, nullptr, false, false);
		if (Comp)
		{
			Comp->bIsUISound = true;
			Comp->bAllowSpatialization = false;
		}
	}

	if (Comp)
	{
		if (CurrentVolume < 0.002f && TargetVolume < 0.002f)
		{
			if (Comp->IsPlaying())
			{
				Comp->Stop();
			}
			Comp->DestroyComponent();
			Comp = nullptr;
			CurrentVolume = 0.0f;
		}
		else
		{
			if (!Comp->IsPlaying() && CurrentVolume > 0.003f)
			{
				Comp->Play();
			}
			Comp->SetVolumeMultiplier(FMath::Max(CurrentVolume, 0.001f));
		}
	}
}

void UERSacredMusicSubsystem::StopAndDestroyComponent(TObjectPtr<UAudioComponent>& Comp)
{
	if (Comp)
	{
		if (Comp->IsPlaying())
		{
			Comp->Stop();
		}
		Comp->DestroyComponent();
		Comp = nullptr;
	}
}

void UERSacredMusicSubsystem::ScheduleNextChoirPhrase(float MinDelay, float MaxDelay)
{
	ChoirTimer = MusicRng.FRandRange(MinDelay, MaxDelay);
}

void UERSacredMusicSubsystem::ScheduleNextHarmonic(float MinDelay, float MaxDelay)
{
	HarmonicTimer = MusicRng.FRandRange(MinDelay, MaxDelay);
}

void UERSacredMusicSubsystem::PlayOneShot2D(USoundWave* Asset, float Volume)
{
	UWorld* World = GetWorld();
	if (!World || !Asset || !bAudioAvailable || Volume <= 0.002f)
	{
		return;
	}

	if (UAudioComponent* OneShot = UGameplayStatics::SpawnSound2D(World, Asset, Volume, 1.0f, 0.0f, nullptr, false, true))
	{
		OneShot->bIsUISound = true;
		OneShot->bAllowSpatialization = false;
	}
}

void UERSacredMusicSubsystem::SetMasterMusicVolume(float InVolume)
{
	CVarERMusicVolume->Set(FMath::Clamp(InVolume, 0.0f, 1.5f), ECVF_SetByCode);
}

float UERSacredMusicSubsystem::GetMasterMusicVolume() const
{
	return FMath::Clamp(CVarERMusicVolume.GetValueOnGameThread(), 0.0f, 1.5f);
}

void UERSacredMusicSubsystem::SetMuted(bool bInMuted)
{
	CVarERMusicMute->Set(bInMuted ? 1 : 0, ECVF_SetByCode);
}

bool UERSacredMusicSubsystem::IsMuted() const
{
	return CVarERMusicMute.GetValueOnGameThread() != 0;
}

void UERSacredMusicSubsystem::TriggerSacredAccent()
{
	const bool bMuted = (CVarERMusicMute.GetValueOnGameThread() != 0);
	const float MasterVol = bMuted ? 0.0f : FMath::Clamp(CVarERMusicVolume.GetValueOnGameThread(), 0.0f, 1.5f);
	if (!bAudioAvailable || bMuted || MasterVol <= 0.01f || HarmonicAssets.Num() == 0)
	{
		return;
	}

	int32 Pick = MusicRng.RandRange(0, HarmonicAssets.Num() - 1);
	if (HarmonicAssets.Num() > 1 && Pick == LastHarmonicIndex)
	{
		Pick = (Pick + 1) % HarmonicAssets.Num();
	}
	LastHarmonicIndex = Pick;
	PlayOneShot2D(HarmonicAssets[Pick], 0.36f * MasterVol);
}

void UERSacredMusicSubsystem::TriggerChoirPhrase()
{
	const bool bMuted = (CVarERMusicMute.GetValueOnGameThread() != 0);
	const float MasterVol = bMuted ? 0.0f : FMath::Clamp(CVarERMusicVolume.GetValueOnGameThread(), 0.0f, 1.5f);
	if (!bAudioAvailable || bMuted || MasterVol <= 0.01f || ChoirPhraseAssets.Num() == 0)
	{
		return;
	}

	int32 Pick = MusicRng.RandRange(0, ChoirPhraseAssets.Num() - 1);
	if (ChoirPhraseAssets.Num() > 1 && Pick == LastChoirIndex)
	{
		Pick = (Pick + 1) % ChoirPhraseAssets.Num();
	}
	LastChoirIndex = Pick;
	PlayOneShot2D(ChoirPhraseAssets[Pick], 0.52f * MasterVol);
}

void UERSacredMusicSubsystem::SetDebugThreatOverride(float InValue)
{
	DebugThreatOverride = InValue;
}

void UERSacredMusicSubsystem::SetDebugExtractOverride(float InValue)
{
	DebugExtractOverride = InValue;
}

FString UERSacredMusicSubsystem::GetDebugStatusString() const
{
	return FString::Printf(
		TEXT("scene=%s audio=%d loaded=%d/10 vol=%.2f mute=%d drone=%.2f wind=%.2f threat=%.2f extract=%.2f nextChoir=%.1fs nextHarm=%.1fs"),
		SceneToString(CurrentScene),
		bAudioAvailable ? 1 : 0,
		LoadedAssetCount,
		GetMasterMusicVolume(),
		IsMuted() ? 1 : 0,
		CurrentDroneVol,
		CurrentWindVol,
		CurrentThreatVol,
		CurrentExtractVol,
		ChoirTimer,
		HarmonicTimer);
}

// ---------------------------------------------------------------------------
// 调试控制台命令
// ---------------------------------------------------------------------------
#if !UE_BUILD_SHIPPING
static FAutoConsoleCommand GERMusicStatusCmd(
	TEXT("ER.Music.Status"),
	TEXT("Print current procedural sacred music subsystem state."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		if (UERSacredMusicSubsystem* Sub = GActiveSacredMusicSubsystem.Get())
		{
			UE_LOG(LogERAudio, Log, TEXT("[ERMusic] %s"), *Sub->GetDebugStatusString());
		}
		else
		{
			UE_LOG(LogERAudio, Warning, TEXT("[ERMusic] No active UERSacredMusicSubsystem."));
		}
	}));

static FAutoConsoleCommand GERMusicTriggerPhraseCmd(
	TEXT("ER.Music.TriggerPhrase"),
	TEXT("Trigger one sacred choir phrase immediately."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		if (UERSacredMusicSubsystem* Sub = GActiveSacredMusicSubsystem.Get())
		{
			Sub->TriggerChoirPhrase();
			UE_LOG(LogERAudio, Log, TEXT("[ERMusic] Triggered choir phrase."));
		}
	}));

static FAutoConsoleCommand GERMusicTriggerHarmonicCmd(
	TEXT("ER.Music.TriggerHarmonic"),
	TEXT("Trigger one bowed glass / sanctum bell harmonic accent immediately."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		if (UERSacredMusicSubsystem* Sub = GActiveSacredMusicSubsystem.Get())
		{
			Sub->TriggerSacredAccent();
			UE_LOG(LogERAudio, Log, TEXT("[ERMusic] Triggered harmonic accent."));
		}
	}));

static FAutoConsoleCommand GERMusicSetThreatCmd(
	TEXT("ER.Music.SetThreat"),
	TEXT("ER.Music.SetThreat <0..1|-1> : override threat music intensity (-1 resets to auto)."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		if (UERSacredMusicSubsystem* Sub = GActiveSacredMusicSubsystem.Get())
		{
			const float Val = Args.Num() > 0 ? FCString::Atof(*Args[0]) : -1.0f;
			Sub->SetDebugThreatOverride(Val);
			UE_LOG(LogERAudio, Log, TEXT("[ERMusic] DebugThreatOverride = %.2f"), Val);
		}
	}));

static FAutoConsoleCommand GERMusicSetExtractCmd(
	TEXT("ER.Music.SetExtract"),
	TEXT("ER.Music.SetExtract <0..1|-1> : override extraction pulse intensity (-1 resets to auto)."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		if (UERSacredMusicSubsystem* Sub = GActiveSacredMusicSubsystem.Get())
		{
			const float Val = Args.Num() > 0 ? FCString::Atof(*Args[0]) : -1.0f;
			Sub->SetDebugExtractOverride(Val);
			UE_LOG(LogERAudio, Log, TEXT("[ERMusic] DebugExtractOverride = %.2f"), Val);
		}
	}));
#endif // !UE_BUILD_SHIPPING
