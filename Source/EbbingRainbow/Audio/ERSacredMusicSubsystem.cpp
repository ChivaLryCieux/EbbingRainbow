// Copyright Epic Games, Inc. All Rights Reserved.

#include "Audio/ERSacredMusicSubsystem.h"

#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Core/ERAssetCatalog.h"
#include "Core/ERLog.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sound/SoundWave.h"

static TAutoConsoleVariable<float> CVarERMusicVolume(
	TEXT("ER.Music.Volume"),
	0.75f,
	TEXT("Master volume multiplier for EbbingRainbow music (0.0 - 1.5)."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarERMusicMute(
	TEXT("ER.Music.Mute"),
	0,
	TEXT("Mute EbbingRainbow music (0 = unmuted, 1 = muted)."),
	ECVF_Default);

static TWeakObjectPtr<UERSacredMusicSubsystem> GActiveSacredMusicSubsystem;

static const TCHAR* SceneToString(EERSacredMusicScene Scene)
{
	switch (Scene)
	{
	case EERSacredMusicScene::Hall:    return TEXT("Hall");
	case EERSacredMusicScene::Sanctum: return TEXT("Sanctum");
	case EERSacredMusicScene::Nature:  return TEXT("Nature");
	case EERSacredMusicScene::Orbital: return TEXT("Orbital");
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
	const bool bNullRhiFlag = FParse::Param(FCommandLine::Get(), TEXT("nullrhi"));
	bAudioAvailable = !bNoSoundFlag && !bNullRhiFlag && InWorld.GetAudioDevice().IsValid();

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

	case EERSacredMusicScene::Nature:
		TargetDroneVol = 0.38f;
		TargetWindVol = 0.24f;
		TargetThreatVol = 0.0f;
		TargetExtractVol = 0.0f;
		ScheduleNextChoirPhrase(20.0f, 36.0f);
		ScheduleNextHarmonic(24.0f, 44.0f);
		break;

	case EERSacredMusicScene::Orbital:
		TargetDroneVol = 0.32f;
		TargetWindVol = 0.0f;
		TargetThreatVol = 0.0f;
		TargetExtractVol = 0.0f;
		ScheduleNextChoirPhrase(24.0f, 42.0f);
		ScheduleNextHarmonic(16.0f, 32.0f);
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

	UE_LOG(LogERAudio, Log, TEXT("[ERMusic] begin scene=%s audio=%s loaded=%d/%d"),
		SceneToString(CurrentScene),
		bAudioAvailable ? TEXT("active") : TEXT("muted_or_null"),
		LoadedAssetCount, CurrentScene == EERSacredMusicScene::Orbital ? 11 : 10);
}

void UERSacredMusicSubsystem::Deinitialize()
{
	StopAndDestroyComponent(FifthOrbitComp);
	StopAndDestroyComponent(DroneComp);
	StopAndDestroyComponent(WindComp);
	StopAndDestroyComponent(ThreatComp);
	StopAndDestroyComponent(ExtractComp);
	for (const TWeakObjectPtr<UAudioComponent>& AccentPtr : OrbitalAccents)
	{
		if (UAudioComponent* Accent = AccentPtr.Get(); IsValid(Accent))
		{
			Accent->Stop();
			Accent->DestroyComponent();
		}
	}
	OrbitalAccents.Reset();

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
	if (MapName.Contains(TEXT("Lvl_Woodland")))
	{
		return EERSacredMusicScene::Nature;
	}
	if (MapName.Contains(TEXT("Lvl_Cosmos")))
	{
		return EERSacredMusicScene::Orbital;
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
		if (const IERSacredMusicProvider* Provider = Cast<IERSacredMusicProvider>(GM))
		{
			return Provider->GetSacredMusicScene();
		}
		const FString GMName = GM->GetClass()->GetName();
		if (GMName.Contains(TEXT("Hall")))
		{
			return EERSacredMusicScene::Hall;
		}
		if (GMName.Contains(TEXT("Recycle")))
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
	if (CurrentScene == EERSacredMusicScene::Orbital)
	{
		FifthOrbitAsset = LoadOne(TEXT("/Game/Audio/Music/SW_FifthOrbit_Loop.SW_FifthOrbit_Loop"));
		if (!FifthOrbitAsset || !FifthOrbitAsset->bLooping)
		{
			UE_LOG(LogERAudio, Warning, TEXT("[ERMusic] Fifth Orbit loop unavailable, keeping sacred mix"));
			FifthOrbitAsset = nullptr;
		}
	}
	bAssetsLoaded = true;
}

void UERSacredMusicSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || DeltaTime <= 0.0f)
	{
		return;
	}

	if (CurrentScene == EERSacredMusicScene::Sanctum ||
		CurrentScene == EERSacredMusicScene::Nature ||
		CurrentScene == EERSacredMusicScene::Orbital)
	{
		UpdateLayerState(*World, DeltaTime);
	}
	else
	{
		const float DesiredThreat = (DebugThreatOverride >= 0.0f) ? FMath::Clamp(DebugThreatOverride, 0.0f, 1.0f) : ExternalThreat;
		const float DesiredExtract = (DebugExtractOverride >= 0.0f) ? FMath::Clamp(DebugExtractOverride, 0.0f, 1.0f) : ExternalExtract;
		ThreatIntensity = FMath::FInterpTo(ThreatIntensity, DesiredThreat, DeltaTime, 1.4f);
		ExtractIntensity = FMath::FInterpTo(ExtractIntensity, DesiredExtract, DeltaTime, 1.2f);
		TargetThreatVol = ThreatIntensity * 0.62f;
		TargetExtractVol = ExtractIntensity * 0.72f;
	}

	const bool bMuted = (CVarERMusicMute.GetValueOnGameThread() != 0);
	const float MasterVol = bMuted ? 0.0f : FMath::Clamp(CVarERMusicVolume.GetValueOnGameThread(), 0.0f, 1.5f);

	if (bAudioAvailable)
	{
		if (FifthOrbitAsset)
		{
			const float ThemeVol = bPlayFifthOrbit ? FMath::Lerp(0.56f, 0.25f, ThreatIntensity) : 0.0f;
			UpdateLayerComponent(FifthOrbitComp, FifthOrbitAsset, CurrentFifthOrbitVol, ThemeVol * MasterVol, 2.1f, DeltaTime);
		}
		UpdateLayerComponent(DroneComp, DroneBaseAsset, CurrentDroneVol, TargetDroneVol * MasterVol, 0.85f, DeltaTime);
		UpdateLayerComponent(WindComp, WindNorthAsset, CurrentWindVol, TargetWindVol * MasterVol, 0.75f, DeltaTime);
		UpdateLayerComponent(ThreatComp, ThreatLayerAsset, CurrentThreatVol, TargetThreatVol * MasterVol, 1.45f, DeltaTime);
		UpdateLayerComponent(ExtractComp, ExtractPulseAsset, CurrentExtractVol, TargetExtractVol * MasterVol, 1.25f, DeltaTime);
	}

	// 主题曲自带旋律与玻璃泛音，圣匣内才继续计时。
	if (bPlayFifthOrbit)
	{
		return;
	}

	// 稀疏生成式乐句调度 (大厅与探索期保持大量留白)
	ChoirTimer -= DeltaTime;
	if (ChoirTimer <= 0.0f)
	{
		if (bAudioAvailable && !bMuted && MasterVol > 0.01f)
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
		if (bAudioAvailable && !bMuted && MasterVol > 0.01f)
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

void UERSacredMusicSubsystem::UpdateLayerState(UWorld& World, float DeltaTime)
{
	const IERSacredMusicProvider* Provider = Cast<IERSacredMusicProvider>(World.GetAuthGameMode());
	if (!Provider)
	{
		return;
	}

	const float AutoThreat = Provider->GetSacredMusicThreatIntensity();
	const float AutoExtract = Provider->GetSacredMusicObjectiveIntensity();

	const float DesiredThreat = (DebugThreatOverride >= 0.0f) ? FMath::Clamp(DebugThreatOverride, 0.0f, 1.0f) : AutoThreat;
	const float DesiredExtract = (DebugExtractOverride >= 0.0f) ? FMath::Clamp(DebugExtractOverride, 0.0f, 1.0f) : AutoExtract;

	ThreatIntensity = FMath::FInterpTo(ThreatIntensity, DesiredThreat, DeltaTime, 1.4f);
	ExtractIntensity = FMath::FInterpTo(ExtractIntensity, DesiredExtract, DeltaTime, 1.2f);
	TargetThreatVol = ThreatIntensity * 0.62f;
	TargetExtractVol = ExtractIntensity * 0.72f;

	switch (Provider->GetSacredMusicScene())
	{
	case EERSacredMusicScene::Nature:
		TargetDroneVol = FMath::Lerp(0.36f, 0.50f, ThreatIntensity);
		TargetWindVol = FMath::Lerp(0.24f, 0.14f, ThreatIntensity);
		break;
	case EERSacredMusicScene::Orbital:
		if (const bool bExplore = FifthOrbitAsset && !Provider->IsSacredMusicInSubSanctum(); bExplore != bPlayFifthOrbit)
		{
			bPlayFifthOrbit = bExplore;
			UE_LOG(LogERAudio, Log, TEXT("[ERMusic] orbital mix=%s"), bExplore ? TEXT("FifthOrbit") : TEXT("Sacred"));
			if (bExplore)
			{
				for (const auto& Accent : OrbitalAccents)
				{
					if (UAudioComponent* Playing = Accent.Get())
					{
						Playing->FadeOut(1.5f, 0.0f);
					}
				}
				OrbitalAccents.Reset();
			}
		}
		TargetDroneVol = bPlayFifthOrbit ? 0.0f : FMath::Lerp(0.30f, 0.48f, ThreatIntensity);
		if (bPlayFifthOrbit)
		{
			// Keep combat cues, but leave the quiet opening free of the ambient threat bed.
			TargetThreatVol = FMath::Max(0.0f, ThreatIntensity - 0.35f) * 0.62f;
			TargetExtractVol *= 0.5f;
		}
		TargetWindVol = 0.0f;
		break;
	default:
		TargetDroneVol = FMath::Lerp(0.44f, 0.56f, ThreatIntensity);
		TargetWindVol = 0.0f;
		break;
	}
}

void UERSacredMusicSubsystem::SetExternalTelemetry(float InThreat, float InExtract)
{
	ExternalThreat = FMath::Clamp(InThreat, 0.0f, 1.0f);
	ExternalExtract = FMath::Clamp(InExtract, 0.0f, 1.0f);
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
			if (Comp == FifthOrbitComp)
			{
				if (Comp->GetPlayState() != EAudioComponentPlayState::Paused)
				{
					Comp->SetPaused(true);
				}
			}
			else
			{
				StopAndDestroyComponent(Comp);
			}
			CurrentVolume = 0.0f;
		}
		else
		{
			if (Comp == FifthOrbitComp && Comp->GetPlayState() == EAudioComponentPlayState::Paused)
			{
				Comp->SetPaused(false);
			}
			if (!Comp->IsPlaying() && CurrentVolume > 0.003f)
			{
				Comp->Play();
			}
			const float TargetMul = FMath::Max(CurrentVolume, 0.001f);
			if (!FMath::IsNearlyEqual(Comp->VolumeMultiplier, TargetMul, 0.001f))
			{
				Comp->SetVolumeMultiplier(TargetMul);
			}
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
		if (FifthOrbitAsset)
		{
			OrbitalAccents.RemoveAll([](const auto& Accent) { return !Accent.IsValid(); });
			OrbitalAccents.Add(OneShot);
		}
	}
}

void UERSacredMusicSubsystem::SetMasterMusicVolume(float InVolume)
{
	CVarERMusicVolume->Set(FMath::Clamp(InVolume, 0.0f, 1.5f), ECVF_SetByConsole);
}

float UERSacredMusicSubsystem::GetMasterMusicVolume() const
{
	return FMath::Clamp(CVarERMusicVolume.GetValueOnGameThread(), 0.0f, 1.5f);
}

void UERSacredMusicSubsystem::SetMuted(bool bInMuted)
{
	CVarERMusicMute->Set(bInMuted ? 1 : 0, ECVF_SetByConsole);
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
		TEXT("scene=%s audio=%d loaded=%d/%d vol=%.2f mute=%d fifthOrbit=%.2f playing=%d drone=%.2f wind=%.2f threat=%.2f extract=%.2f nextChoir=%.1fs nextHarm=%.1fs"),
		SceneToString(CurrentScene),
		bAudioAvailable ? 1 : 0,
		LoadedAssetCount,
		CurrentScene == EERSacredMusicScene::Orbital ? 11 : 10,
		GetMasterMusicVolume(),
		IsMuted() ? 1 : 0,
		CurrentFifthOrbitVol,
		FifthOrbitComp && FifthOrbitComp->GetPlayState() == EAudioComponentPlayState::Playing ? 1 : 0,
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
