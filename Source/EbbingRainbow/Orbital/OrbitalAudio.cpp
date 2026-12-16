#include "Orbital/OrbitalAudio.h"
#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sound/SoundWaveProcedural.h"

namespace
{
	void FinalizeOrbitalPCM(const TArray<float>& MonoFloat, TArray<int16>& OutPCM)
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
}

UOrbitalAudioSubsystem* UOrbitalAudioSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UOrbitalAudioSubsystem>() : nullptr;
}

bool UOrbitalAudioSubsystem::ShouldCreateSubsystem(UObject* Outer) const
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

void UOrbitalAudioSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	const bool bNoSound = FParse::Param(FCommandLine::Get(), TEXT("nosound"));
	const bool bNullRhi = FParse::Param(FCommandLine::Get(), TEXT("nullrhi"));
	bAudioReady = !bNoSound && !bNullRhi && InWorld.GetAudioDevice().IsValid();

	for (double& TimeVal : LastPlayTime)
	{
		TimeVal = -10.0;
	}

	if (bAudioReady)
	{
		SynthesizeAll();
	}
}

void UOrbitalAudioSubsystem::Deinitialize()
{
	for (TWeakObjectPtr<UAudioComponent>& WeakComp : ActiveComponents)
	{
		if (UAudioComponent* Comp = WeakComp.Get())
		{
			Comp->Stop();
		}
	}
	ActiveComponents.Reset();
	Waveforms.Reset();
	bAudioReady = false;
	Super::Deinitialize();
}

void UOrbitalAudioSubsystem::SynthesizeAll()
{
	Waveforms.SetNum(NumKinds);
	FRandomStream Rng(20261216);

	// Thruster: soft filtered cold-gas hiss
	{
		const int32 NumSamples = FMath::RoundToInt(0.18f * SampleRate);
		TArray<float> Buf;
		Buf.SetNumZeroed(NumSamples);
		float LP = 0.f;
		for (int32 I = 0; I < NumSamples; ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Env = FMath::Sin(PI * FMath::Clamp(T / 0.18f, 0.f, 1.f));
			const float White = Rng.FRandRange(-1.f, 1.f);
			LP = FMath::Lerp(LP, White, 0.14f);
			Buf[I] = LP * Env * 0.42f;
		}
		FinalizeOrbitalPCM(Buf, Waveforms[static_cast<int32>(EOrbitalSFX::Thruster)]);
	}

	// GravityEnter: magnetic boot lock warm ascending harmonic chime
	{
		const int32 NumSamples = FMath::RoundToInt(0.55f * SampleRate);
		TArray<float> Buf;
		Buf.SetNumZeroed(NumSamples);
		float Ph1 = 0.f, Ph2 = 0.f;
		for (int32 I = 0; I < NumSamples; ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Env = FMath::Min(1.f, T / 0.015f) * FMath::Exp(-T * 5.2f);
			const float F1 = FMath::Lerp(146.83f, 293.66f, FMath::Min(1.f, T / 0.16f));
			const float F2 = 440.0f;
			Ph1 += 2.f * PI * F1 / float(SampleRate);
			Ph2 += 2.f * PI * F2 / float(SampleRate);
			Buf[I] = (0.55f * FMath::Sin(Ph1) + 0.30f * FMath::Sin(Ph2)) * Env * 0.55f;
		}
		FinalizeOrbitalPCM(Buf, Waveforms[static_cast<int32>(EOrbitalSFX::GravityEnter)]);
	}

	// GravityExit: airy depressurization descending tone
	{
		const int32 NumSamples = FMath::RoundToInt(0.52f * SampleRate);
		TArray<float> Buf;
		Buf.SetNumZeroed(NumSamples);
		float Ph = 0.f;
		float LP = 0.f;
		for (int32 I = 0; I < NumSamples; ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Env = FMath::Min(1.f, T / 0.02f) * FMath::Exp(-T * 4.5f);
			const float Freq = FMath::Lerp(340.f, 110.f, FMath::Clamp(T / 0.45f, 0.f, 1.f));
			Ph += 2.f * PI * Freq / float(SampleRate);
			LP = FMath::Lerp(LP, Rng.FRandRange(-1.f, 1.f), 0.09f);
			Buf[I] = (0.45f * FMath::Sin(Ph) + 0.25f * LP) * Env * 0.48f;
		}
		FinalizeOrbitalPCM(Buf, Waveforms[static_cast<int32>(EOrbitalSFX::GravityExit)]);
	}
}

void UOrbitalAudioSubsystem::PlayThrusterPulse(float Intensity, bool bBoost, bool bBrake)
{
	const float Pitch = bBoost ? 1.24f : (bBrake ? 0.82f : 1.0f);
	Play2D(EOrbitalSFX::Thruster, FMath::Clamp(Intensity * 0.35f, 0.1f, 0.55f), Pitch, 0.11f);
}

void UOrbitalAudioSubsystem::PlayGravityEnter()
{
	Play2D(EOrbitalSFX::GravityEnter, 0.72f, 1.0f, 0.15f);
}

void UOrbitalAudioSubsystem::PlayGravityExit()
{
	Play2D(EOrbitalSFX::GravityExit, 0.68f, 1.0f, 0.15f);
}

void UOrbitalAudioSubsystem::Play2D(EOrbitalSFX Kind, float Volume, float Pitch, float MinIntervalSec)
{
	UWorld* World = GetWorld();
	if (!bAudioReady || !World)
	{
		return;
	}

	const int32 Idx = static_cast<int32>(Kind);
	if (!Waveforms.IsValidIndex(Idx) || Waveforms[Idx].IsEmpty())
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	if (Now - LastPlayTime[Idx] < MinIntervalSec)
	{
		return;
	}
	LastPlayTime[Idx] = Now;

	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	if (!Wave)
	{
		return;
	}
	Wave->SetSampleRate(SampleRate);
	Wave->NumChannels = 1;
	Wave->Duration = float(Waveforms[Idx].Num()) / float(SampleRate);
	Wave->SoundGroup = SOUNDGROUP_Effects;
	Wave->QueueAudio(reinterpret_cast<const uint8*>(Waveforms[Idx].GetData()), Waveforms[Idx].Num() * sizeof(int16));

	if (UAudioComponent* Comp = UGameplayStatics::SpawnSound2D(World, Wave, Volume, Pitch, 0.f, nullptr, false, true))
	{
		ActiveComponents.RemoveAll([](const TWeakObjectPtr<UAudioComponent>& W) { return !W.IsValid(); });
		ActiveComponents.Add(Comp);
	}
}
