#include "Audio/ERProceduralAudioBase.h"
#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWaveProcedural.h"

namespace
{
	/** 进程级 PCM 波形缓存：避免每次切图/PIE 重载在主线程重复合成数十万采样点。 */
	TMap<FName, TArray<TArray<int16>>>& GetSharedWaveformCache()
	{
		static TMap<FName, TArray<TArray<int16>>> Cache;
		return Cache;
	}
}

bool UERProceduralAudioSubsystemBase::ShouldCreateSubsystem(UObject* Outer) const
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

void UERProceduralAudioSubsystemBase::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	const bool bNoSound = FParse::Param(FCommandLine::Get(), TEXT("nosound"));
	const bool bNullRhi = FParse::Param(FCommandLine::Get(), TEXT("nullrhi"));
	bAudioReady = !bNoSound && !bNullRhi && InWorld.GetAudioDevice().IsValid();

	const int32 Count = FMath::Max(0, GetWaveformCount());
	LastPlayTime.Init(-10.0, Count);

	if (!bAudioReady)
	{
		return;
	}

	if (WantsSpatialAttenuation())
	{
		SpatialAttenuation = NewObject<USoundAttenuation>(this);
		SpatialAttenuation->Attenuation.bAttenuate = true;
		SpatialAttenuation->Attenuation.bSpatialize = true;
		SpatialAttenuation->Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
		SpatialAttenuation->Attenuation.AttenuationShape = EAttenuationShape::Sphere;
		SpatialAttenuation->Attenuation.AttenuationShapeExtents = FVector(450.0f, 0.0f, 0.0f);
		SpatialAttenuation->Attenuation.FalloffDistance = 5400.0f;
	}

	const FName ClassKey = GetClass()->GetFName();
	TMap<FName, TArray<TArray<int16>>>& Cache = GetSharedWaveformCache();
	if (const TArray<TArray<int16>>* Cached = Cache.Find(ClassKey); Cached && Cached->Num() == Count)
	{
		Waveforms = *Cached;
	}
	else
	{
		Waveforms.SetNum(Count);
		SynthesizeAll();
		Cache.Add(ClassKey, Waveforms);
	}
}

void UERProceduralAudioSubsystemBase::Deinitialize()
{
	for (FActiveVoice& Voice : ActiveVoices)
	{
		if (UAudioComponent* Comp = Voice.Comp.Get(); IsValid(Comp) && !Comp->IsBeingDestroyed() && Comp->IsPlaying())
		{
			Comp->Stop();
		}
		if (USoundWaveProcedural* Wave = Voice.Wave.Get(); IsValid(Wave) && !Wave->HasAnyFlags(RF_BeginDestroyed | RF_FinishDestroyed))
		{
			Wave->ResetAudio();
		}
	}
	ActiveVoices.Reset();
	FreeWavePool.Reset();
	OwnedWaves.Reset();
	Waveforms.Reset();
	LastPlayTime.Reset();
	SpatialAttenuation = nullptr;
	bAudioReady = false;

	Super::Deinitialize();
}

void UERProceduralAudioSubsystemBase::ReclaimFinishedVoices()
{
	for (int32 I = ActiveVoices.Num() - 1; I >= 0; --I)
	{
		UAudioComponent* Comp = ActiveVoices[I].Comp.Get();
		if (!IsValid(Comp) || !Comp->IsPlaying())
		{
			if (USoundWaveProcedural* Wave = ActiveVoices[I].Wave.Get(); IsValid(Wave) && !Wave->HasAnyFlags(RF_BeginDestroyed | RF_FinishDestroyed))
			{
				Wave->ResetAudio();
				if (OwnedWaves.Contains(Wave))
				{
					FreeWavePool.AddUnique(Wave);
				}
			}
			ActiveVoices.RemoveAtSwap(I, EAllowShrinking::No);
		}
	}
}

USoundWaveProcedural* UERProceduralAudioSubsystemBase::AcquirePooledWave()
{
	while (!FreeWavePool.IsEmpty())
	{
		USoundWaveProcedural* Recycled = FreeWavePool.Pop(EAllowShrinking::No).Get();
		if (IsValid(Recycled))
		{
			Recycled->ResetAudio();
			return Recycled;
		}
	}

	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	if (Wave)
	{
		Wave->SetSampleRate(SampleRate);
		Wave->NumChannels = 1;
		Wave->bLooping = false;
		Wave->SoundGroup = SOUNDGROUP_Effects;
		if (OwnedWaves.Num() < MaxPooledWaves)
		{
			OwnedWaves.Add(Wave);
		}
	}
	return Wave;
}

void UERProceduralAudioSubsystemBase::PlayPCM2D(int32 Index, float Volume, float Pitch, float MinIntervalSec)
{
	PlayInternal(Index, false, FVector::ZeroVector, Volume, Pitch, MinIntervalSec);
}

void UERProceduralAudioSubsystemBase::PlayPCMAtLocation(
	int32 Index, const FVector& Location, float Volume, float Pitch, float MinIntervalSec)
{
	PlayInternal(Index, true, Location, Volume, Pitch, MinIntervalSec);
}

void UERProceduralAudioSubsystemBase::PlayInternal(
	int32 Index, bool bSpatial, const FVector& Location, float Volume, float Pitch, float MinIntervalSec)
{
	if (!bAudioReady || Volume <= 0.005f)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (!Waveforms.IsValidIndex(Index) || Waveforms[Index].IsEmpty())
	{
		return;
	}

	if (LastPlayTime.IsValidIndex(Index))
	{
		const double Now = World->GetTimeSeconds();
		if (Now - LastPlayTime[Index] < MinIntervalSec)
		{
			return;
		}
		LastPlayTime[Index] = Now;
	}

	ReclaimFinishedVoices();

	USoundWaveProcedural* Wave = AcquirePooledWave();
	if (!Wave)
	{
		return;
	}

	const TArray<int16>& PCM = Waveforms[Index];
	Wave->Duration = float(PCM.Num()) / float(SampleRate);
	Wave->QueueAudio(reinterpret_cast<const uint8*>(PCM.GetData()), PCM.Num() * sizeof(int16));

	const float ClampedVol = FMath::Clamp(Volume, 0.0f, 1.5f);
	const float ClampedPitch = FMath::Clamp(Pitch, 0.5f, 2.0f);

	UAudioComponent* Comp = nullptr;
	if (bSpatial)
	{
		Comp = UGameplayStatics::SpawnSoundAtLocation(
			World,
			Wave,
			Location,
			FRotator::ZeroRotator,
			ClampedVol,
			ClampedPitch,
			0.0f,
			SpatialAttenuation,
			nullptr,
			true);
	}
	else
	{
		Comp = UGameplayStatics::SpawnSound2D(
			World,
			Wave,
			ClampedVol,
			ClampedPitch,
			0.0f,
			nullptr,
			false,
			true);
		if (Comp)
		{
			Comp->bAllowSpatialization = false;
		}
	}

	if (Comp)
	{
		ActiveVoices.Add({ Comp, Wave });
	}
	else if (OwnedWaves.Contains(Wave))
	{
		Wave->ResetAudio();
		FreeWavePool.AddUnique(Wave);
	}
}

TArray<float> UERProceduralAudioSubsystemBase::MakeFloatBuffer(float DurationSec)
{
	TArray<float> Buf;
	Buf.Init(0.0f, FMath::Max(256, FMath::RoundToInt(DurationSec * SampleRate)));
	return Buf;
}

void UERProceduralAudioSubsystemBase::FinalizePCM(const TArray<float>& MonoFloat, TArray<int16>& OutPCM)
{
	constexpr int32 ZeroTailSamples = 1024;
	OutPCM.SetNumUninitialized(MonoFloat.Num() + ZeroTailSamples);
	for (int32 I = 0; I < MonoFloat.Num(); ++I)
	{
		const float Shaped = FMath::Clamp(FMath::Tanh(MonoFloat[I]), -0.98f, 0.98f);
		OutPCM[I] = static_cast<int16>(Shaped * 31000.0f);
	}
	for (int32 I = MonoFloat.Num(); I < OutPCM.Num(); ++I)
	{
		OutPCM[I] = 0;
	}
}

void UERProceduralAudioSubsystemBase::AddClick(TArray<float>& Buf, float StartSec, float DurSec, float FreqHz, float Gain)
{
	const int32 StartIdx = FMath::Max(0, FMath::RoundToInt(StartSec * SampleRate));
	const int32 EndIdx = FMath::Min(Buf.Num(), StartIdx + FMath::RoundToInt(DurSec * SampleRate));
	float Phase = 0.0f;
	for (int32 I = StartIdx; I < EndIdx; ++I)
	{
		const float T = float(I - StartIdx) / float(SampleRate);
		const float Env = FMath::Exp(-T * 55.0f);
		Phase += 2.0f * PI * FreqHz / float(SampleRate);
		Buf[I] += (FMath::Sin(Phase) + 0.5f * FMath::Sin(Phase * 2.4f)) * Env * Gain;
	}
}

void UERProceduralAudioSubsystemBase::AddChime(
	TArray<float>& Buf,
	float StartSec,
	float DurSec,
	float FreqHz,
	float Gain,
	float DecayRate,
	float ModRatio,
	float ModDepth)
{
	const int32 StartIdx = FMath::Max(0, FMath::RoundToInt(StartSec * SampleRate));
	const int32 EndIdx = FMath::Min(Buf.Num(), StartIdx + FMath::RoundToInt(DurSec * SampleRate));
	const float TwoPi = 2.0f * PI;
	float Phase = 0.0f;
	float ModPhase = 0.0f;
	for (int32 I = StartIdx; I < EndIdx; ++I)
	{
		const float T = float(I - StartIdx) / float(SampleRate);
		const float Attack = FMath::Min(1.0f, T / 0.008f);
		const float Env = Attack * FMath::Exp(-T * DecayRate);
		Phase += TwoPi * FreqHz / float(SampleRate);
		ModPhase += TwoPi * (FreqHz * ModRatio) / float(SampleRate);
		const float Val = FMath::Sin(Phase + ModDepth * FMath::Exp(-T * 8.0f) * FMath::Sin(ModPhase))
			+ 0.28f * FMath::Sin(Phase * 2.0f) * FMath::Exp(-T * (DecayRate * 1.4f));
		Buf[I] += Val * Env * Gain;
	}
}
