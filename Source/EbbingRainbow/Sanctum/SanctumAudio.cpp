#include "Sanctum/SanctumAudio.h"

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
	static float MinIntervalFor(ESanctumSFX Kind)
	{
		switch (Kind)
		{
		case ESanctumSFX::RifleShot:  return 0.05f;
		case ESanctumSFX::HitMarker:  return 0.04f;
		case ESanctumSFX::CubeFire:   return 0.05f;
		case ESanctumSFX::DroneFire:  return 0.05f;
		case ESanctumSFX::CubeCharge: return 0.10f;
		case ESanctumSFX::DroneCharge:return 0.10f;
		default:                      return 0.03f;
		}
	}

	static void FinalizeBuffer(const TArray<float>& MonoFloat, TArray<int16>& OutPCM)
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

	static void AddClick(TArray<float>& Buf, int32 SampleRate, float StartSec, float DurSec, float FreqHz, float Gain)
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

	static void AddChime(
		TArray<float>& Buf,
		int32 SampleRate,
		float StartSec,
		float DurSec,
		float FreqHz,
		float Gain,
		float DecayRate,
		float ModRatio = 2.0f,
		float ModDepth = 0.25f)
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
}

USanctumAudioSubsystem* USanctumAudioSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<USanctumAudioSubsystem>() : nullptr;
}

bool USanctumAudioSubsystem::ShouldCreateSubsystem(UObject* Outer) const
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

void USanctumAudioSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	const bool bNoSound = FParse::Param(FCommandLine::Get(), TEXT("nosound"));
	const bool bNullRhi = FParse::Param(FCommandLine::Get(), TEXT("nullrhi"));
	bAudioReady = !bNoSound && !bNullRhi && InWorld.GetAudioDevice().IsValid();

	for (double& TimeVal : LastPlayTime)
	{
		TimeVal = -10.0;
	}

	if (!bAudioReady)
	{
		return;
	}

	SpatialAttenuation = NewObject<USoundAttenuation>(this);
	SpatialAttenuation->Attenuation.bAttenuate = true;
	SpatialAttenuation->Attenuation.bSpatialize = true;
	SpatialAttenuation->Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
	SpatialAttenuation->Attenuation.AttenuationShape = EAttenuationShape::Sphere;
	SpatialAttenuation->Attenuation.AttenuationShapeExtents = FVector(450.0f, 0.0f, 0.0f);
	SpatialAttenuation->Attenuation.FalloffDistance = 5400.0f;

	SynthesizeAll();
}

void USanctumAudioSubsystem::Deinitialize()
{
	for (const TWeakObjectPtr<UAudioComponent>& CompPtr : ActiveComponents)
	{
		if (UAudioComponent* Comp = CompPtr.Get())
		{
			Comp->Stop();
		}
	}
	ActiveComponents.Reset();
	Waveforms.Reset();
	bAudioReady = false;

	Super::Deinitialize();
}

void USanctumAudioSubsystem::PlaySFX2D(ESanctumSFX Kind, float Volume, float Pitch)
{
	PlayInternal(Kind, false, FVector::ZeroVector, Volume, Pitch);
}

void USanctumAudioSubsystem::PlaySFXAtLocation(ESanctumSFX Kind, const FVector& Location, float Volume, float Pitch)
{
	PlayInternal(Kind, true, Location, Volume, Pitch);
}

void USanctumAudioSubsystem::PlayInternal(ESanctumSFX Kind, bool bSpatial, const FVector& Location, float Volume, float Pitch)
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

	const int32 Idx = static_cast<int32>(Kind);
	if (!Waveforms.IsValidIndex(Idx) || Waveforms[Idx].IsEmpty())
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	if (Now - LastPlayTime[Idx] < MinIntervalFor(Kind))
	{
		return;
	}
	LastPlayTime[Idx] = Now;

	ActiveComponents.RemoveAll([](const TWeakObjectPtr<UAudioComponent>& Ptr)
	{
		UAudioComponent* Comp = Ptr.Get();
		return !Comp || !Comp->IsPlaying();
	});

	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(World);
	if (!Wave)
	{
		return;
	}

	const TArray<int16>& PCM = Waveforms[Idx];
	Wave->SetSampleRate(SampleRate);
	Wave->NumChannels = 1;
	Wave->bLooping = false;
	Wave->SoundGroup = SOUNDGROUP_Effects;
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
		ActiveComponents.Add(Comp);
	}
}

void USanctumAudioSubsystem::SynthesizeAll()
{
	Waveforms.SetNum(NumSFXKinds);
	FRandomStream NoiseRng(0x5A1C70D2);
	auto NextWhite = [&]() -> float { return NoiseRng.FRandRange(-1.0f, 1.0f); };

	auto MakeBuf = [](float Seconds) -> TArray<float>
	{
		TArray<float> Buf;
		Buf.Init(0.0f, FMath::Max(256, FMath::RoundToInt(Seconds * SampleRate)));
		return Buf;
	};

	// 1. RifleShot (~0.14s): punchy concrete-hall pulse rifle shot
	{
		TArray<float> Buf = MakeBuf(0.14f);
		float Phase = 0.0f;
		float LP = 0.0f;
		float HPPrev = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float BodyFreq = 52.0f + 135.0f * FMath::Exp(-T * 52.0f);
			Phase += 2.0f * PI * BodyFreq / float(SampleRate);
			const float Punch = FMath::Sin(Phase) * FMath::Exp(-T * 28.0f) * 0.65f;

			const float N = NextWhite();
			LP += 0.24f * (N - LP);
			const float Crack = (LP - HPPrev) * 0.7f;
			HPPrev = LP * 0.65f;
			const float NoiseEnv = FMath::Exp(-T * 36.0f);
			const float Tail = LP * FMath::Exp(-T * 18.0f) * 0.22f;
			Buf[I] = Punch + Crack * NoiseEnv * 0.85f + Tail;
		}
		AddClick(Buf, SampleRate, 0.0f, 0.025f, 1950.0f, 0.30f);
		FinalizeBuffer(Buf, Waveforms[static_cast<int32>(ESanctumSFX::RifleShot)]);
	}

	// 2. RifleReloadStart (~0.18s): mag eject double mechanical click
	{
		TArray<float> Buf = MakeBuf(0.18f);
		AddClick(Buf, SampleRate, 0.00f, 0.04f, 1180.0f, 0.55f);
		AddClick(Buf, SampleRate, 0.07f, 0.05f, 760.0f, 0.45f);
		FinalizeBuffer(Buf, Waveforms[static_cast<int32>(ESanctumSFX::RifleReloadStart)]);
	}

	// 3. RifleReloadDone (~0.21s): crisp bolt rack + D5 lock chime
	{
		TArray<float> Buf = MakeBuf(0.21f);
		AddClick(Buf, SampleRate, 0.00f, 0.05f, 920.0f, 0.48f);
		AddClick(Buf, SampleRate, 0.075f, 0.055f, 1520.0f, 0.55f);
		AddChime(Buf, SampleRate, 0.08f, 0.12f, 587.33f, 0.18f, 24.0f, 2.0f, 0.1f);
		FinalizeBuffer(Buf, Waveforms[static_cast<int32>(ESanctumSFX::RifleReloadDone)]);
	}

	// 4. HitMarker (~0.065s): crystalline D6+A6 tick
	{
		TArray<float> Buf = MakeBuf(0.065f);
		AddChime(Buf, SampleRate, 0.0f, 0.06f, 1174.66f, 0.42f, 65.0f, 1.5f, 0.12f);
		AddChime(Buf, SampleRate, 0.0f, 0.05f, 1760.00f, 0.25f, 75.0f, 2.0f, 0.08f);
		FinalizeBuffer(Buf, Waveforms[static_cast<int32>(ESanctumSFX::HitMarker)]);
	}

	// 5. KeyPickup (~0.95s): sacred golden bell chord (D4-A4-D5-E5)
	{
		TArray<float> Buf = MakeBuf(0.95f);
		AddChime(Buf, SampleRate, 0.00f, 0.90f, 293.66f, 0.42f, 3.8f, 2.0f, 0.35f);
		AddChime(Buf, SampleRate, 0.03f, 0.88f, 440.00f, 0.34f, 4.2f, 2.0f, 0.30f);
		AddChime(Buf, SampleRate, 0.06f, 0.85f, 587.33f, 0.30f, 4.6f, 3.0f, 0.22f);
		AddChime(Buf, SampleRate, 0.09f, 0.80f, 659.25f, 0.22f, 5.2f, 2.0f, 0.18f);
		FinalizeBuffer(Buf, Waveforms[static_cast<int32>(ESanctumSFX::KeyPickup)]);
	}

	// 6. CubeCharge (~0.52s): rising golden harmonic swell
	{
		TArray<float> Buf = MakeBuf(0.52f);
		float Phase = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Alpha = T / 0.52f;
			const float Freq = FMath::Lerp(293.66f, 587.33f, Alpha * Alpha);
			Phase += 2.0f * PI * Freq / float(SampleRate);
			const float Env = FMath::Sin(Alpha * PI) * (0.35f + 0.65f * Alpha);
			Buf[I] = (FMath::Sin(Phase) + 0.35f * FMath::Sin(Phase * 2.0f)) * Env * 0.48f;
		}
		FinalizeBuffer(Buf, Waveforms[static_cast<int32>(ESanctumSFX::CubeCharge)]);
	}

	// 7. CubeFire (~0.24s): resonant golden barrage pulse
	{
		TArray<float> Buf = MakeBuf(0.24f);
		float Phase = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Freq = 220.0f + 560.0f * FMath::Exp(-T * 18.0f);
			Phase += 2.0f * PI * Freq / float(SampleRate);
			const float Env = FMath::Exp(-T * 13.0f);
			Buf[I] = (FMath::Sin(Phase) + 0.3f * FMath::Sin(Phase * 2.5f)) * Env * 0.52f;
		}
		AddChime(Buf, SampleRate, 0.0f, 0.18f, 880.0f, 0.25f, 22.0f, 2.0f, 0.2f);
		FinalizeBuffer(Buf, Waveforms[static_cast<int32>(ESanctumSFX::CubeFire)]);
	}

	// 8. CubeShatter (~0.48s): crystalline burst + inharmonic chime shards
	{
		TArray<float> Buf = MakeBuf(0.48f);
		float LP = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			LP += 0.32f * (NextWhite() - LP);
			Buf[I] += LP * FMath::Exp(-T * 14.0f) * 0.45f;
		}
		AddChime(Buf, SampleRate, 0.00f, 0.42f, 1046.5f, 0.34f, 9.5f, 2.71f, 0.4f);
		AddChime(Buf, SampleRate, 0.02f, 0.38f, 1396.9f, 0.28f, 11.0f, 1.41f, 0.3f);
		AddChime(Buf, SampleRate, 0.05f, 0.35f, 783.99f, 0.30f, 10.0f, 2.0f, 0.25f);
		FinalizeBuffer(Buf, Waveforms[static_cast<int32>(ESanctumSFX::CubeShatter)]);
	}

	// 9. RingWarn (~0.65s): deep ominous pulsing hum (D2 + A2 + D3)
	{
		TArray<float> Buf = MakeBuf(0.65f);
		float P1 = 0.0f, P2 = 0.0f, P3 = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Alpha = T / 0.65f;
			P1 += 2.0f * PI * 73.42f / float(SampleRate);
			P2 += 2.0f * PI * 110.0f / float(SampleRate);
			P3 += 2.0f * PI * (146.83f + 40.0f * Alpha) / float(SampleRate);
			const float Pulse = 0.65f + 0.35f * FMath::Sin(T * 28.0f);
			const float Env = FMath::Sin(Alpha * PI) * Pulse;
			Buf[I] = (0.48f * FMath::Sin(P1) + 0.30f * FMath::Sin(P2) + 0.26f * FMath::Sin(P3)) * Env;
		}
		FinalizeBuffer(Buf, Waveforms[static_cast<int32>(ESanctumSFX::RingWarn)]);
	}

	// 10. RingDetonate (~0.55s): concrete-shaking sub drop + metallic ring
	{
		TArray<float> Buf = MakeBuf(0.55f);
		float Phase = 0.0f;
		float LP = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Freq = 34.0f + 78.0f * FMath::Exp(-T * 14.0f);
			Phase += 2.0f * PI * Freq / float(SampleRate);
			LP += 0.14f * (NextWhite() - LP);
			Buf[I] = FMath::Sin(Phase) * FMath::Exp(-T * 6.5f) * 0.78f
				+ LP * FMath::Exp(-T * 11.0f) * 0.55f;
		}
		AddChime(Buf, SampleRate, 0.0f, 0.45f, 146.83f, 0.25f, 7.0f, 1.5f, 0.4f);
		FinalizeBuffer(Buf, Waveforms[static_cast<int32>(ESanctumSFX::RingDetonate)]);
	}

	// 11. DroneCharge (~0.38s): ascending servo/plasma sweep
	{
		TArray<float> Buf = MakeBuf(0.38f);
		float Phase = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Alpha = T / 0.38f;
			const float Freq = FMath::Lerp(260.0f, 840.0f, Alpha * Alpha);
			Phase += 2.0f * PI * Freq / float(SampleRate);
			const float Env = FMath::Sin(Alpha * PI);
			Buf[I] = (FMath::Sin(Phase) + 0.25f * FMath::Sin(Phase * 3.0f)) * Env * 0.44f;
		}
		FinalizeBuffer(Buf, Waveforms[static_cast<int32>(ESanctumSFX::DroneCharge)]);
	}

	// 12. DroneFire (~0.18s): sharp plasma zap
	{
		TArray<float> Buf = MakeBuf(0.18f);
		float Phase = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Freq = 175.0f + 540.0f * FMath::Exp(-T * 24.0f);
			Phase += 2.0f * PI * Freq / float(SampleRate);
			const float Env = FMath::Exp(-T * 19.0f);
			Buf[I] = (FMath::Sin(Phase) + 0.38f * FMath::Sin(Phase * 2.0f)) * Env * 0.48f;
		}
		FinalizeBuffer(Buf, Waveforms[static_cast<int32>(ESanctumSFX::DroneFire)]);
	}

	// 13. DroneDestroy (~0.75s): explosive sub punch + descending turbine + debris
	{
		TArray<float> Buf = MakeBuf(0.75f);
		float SubPhase = 0.0f;
		float TurbinePhase = 0.0f;
		float LP = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float SubFreq = 40.0f + 95.0f * FMath::Exp(-T * 18.0f);
			SubPhase += 2.0f * PI * SubFreq / float(SampleRate);
			const float TurbFreq = 110.0f + 460.0f * FMath::Exp(-T * 3.8f);
			TurbinePhase += 2.0f * PI * TurbFreq / float(SampleRate);
			LP += 0.18f * (NextWhite() - LP);
			Buf[I] = FMath::Sin(SubPhase) * FMath::Exp(-T * 7.5f) * 0.72f
				+ FMath::Sin(TurbinePhase) * FMath::Exp(-T * 4.5f) * 0.24f
				+ LP * FMath::Exp(-T * 6.5f) * 0.55f;
		}
		FinalizeBuffer(Buf, Waveforms[static_cast<int32>(ESanctumSFX::DroneDestroy)]);
	}

	// 14. PlayerHurt (~0.24s): muted heavy impact thump
	{
		TArray<float> Buf = MakeBuf(0.24f);
		float Phase = 0.0f;
		float LP = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Freq = 42.0f + 85.0f * FMath::Exp(-T * 24.0f);
			Phase += 2.0f * PI * Freq / float(SampleRate);
			LP += 0.09f * (NextWhite() - LP);
			Buf[I] = FMath::Sin(Phase) * FMath::Exp(-T * 14.0f) * 0.80f
				+ LP * FMath::Exp(-T * 18.0f) * 0.45f;
		}
		FinalizeBuffer(Buf, Waveforms[static_cast<int32>(ESanctumSFX::PlayerHurt)]);
	}

	// 15. RelicPickup (~0.70s): ascending D Dorian arpeggio D5-F5-A5-D6
	{
		TArray<float> Buf = MakeBuf(0.70f);
		AddChime(Buf, SampleRate, 0.00f, 0.55f, 587.33f, 0.34f, 6.0f, 2.0f, 0.20f);
		AddChime(Buf, SampleRate, 0.06f, 0.55f, 698.46f, 0.30f, 6.0f, 2.0f, 0.18f);
		AddChime(Buf, SampleRate, 0.12f, 0.55f, 880.00f, 0.30f, 5.5f, 2.0f, 0.16f);
		AddChime(Buf, SampleRate, 0.18f, 0.50f, 1174.66f, 0.26f, 5.0f, 2.0f, 0.14f);
		FinalizeBuffer(Buf, Waveforms[static_cast<int32>(ESanctumSFX::RelicPickup)]);
	}

	// 16. SilverTreeHeal (~0.88s): airy warm harmonic swell (D4-F4-A4-C5)
	{
		TArray<float> Buf = MakeBuf(0.88f);
		AddChime(Buf, SampleRate, 0.00f, 0.85f, 293.66f, 0.30f, 3.2f, 2.0f, 0.10f);
		AddChime(Buf, SampleRate, 0.05f, 0.82f, 349.23f, 0.26f, 3.4f, 2.0f, 0.08f);
		AddChime(Buf, SampleRate, 0.10f, 0.78f, 440.00f, 0.28f, 3.6f, 2.0f, 0.08f);
		AddChime(Buf, SampleRate, 0.16f, 0.72f, 523.25f, 0.22f, 3.8f, 2.0f, 0.06f);
		FinalizeBuffer(Buf, Waveforms[static_cast<int32>(ESanctumSFX::SilverTreeHeal)]);
	}

	// 17. DoorUnlock (~1.25s): deep stone rumble + cathedral gong
	{
		TArray<float> Buf = MakeBuf(1.25f);
		float LP = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			LP += 0.04f * (NextWhite() - LP);
			const float Env = FMath::Sin(FMath::Min(1.0f, T / 0.15f) * PI * 0.5f) * FMath::Exp(-T * 2.4f);
			Buf[I] += LP * Env * 0.65f;
		}
		AddChime(Buf, SampleRate, 0.02f, 1.20f, 73.42f, 0.50f, 2.2f, 1.5f, 0.30f);
		AddChime(Buf, SampleRate, 0.04f, 1.15f, 110.00f, 0.38f, 2.6f, 2.0f, 0.22f);
		AddChime(Buf, SampleRate, 0.06f, 1.10f, 293.66f, 0.32f, 3.2f, 2.0f, 0.18f);
		FinalizeBuffer(Buf, Waveforms[static_cast<int32>(ESanctumSFX::DoorUnlock)]);
	}

	// 18. Victory (~1.45s): luminous sustained cathedral fifth chord
	{
		TArray<float> Buf = MakeBuf(1.45f);
		AddChime(Buf, SampleRate, 0.00f, 1.40f, 146.83f, 0.40f, 1.9f, 2.0f, 0.15f);
		AddChime(Buf, SampleRate, 0.03f, 1.38f, 220.00f, 0.34f, 2.1f, 2.0f, 0.12f);
		AddChime(Buf, SampleRate, 0.07f, 1.32f, 293.66f, 0.32f, 2.2f, 2.0f, 0.12f);
		AddChime(Buf, SampleRate, 0.11f, 1.26f, 440.00f, 0.26f, 2.4f, 2.0f, 0.10f);
		AddChime(Buf, SampleRate, 0.16f, 1.20f, 659.25f, 0.22f, 2.6f, 2.0f, 0.08f);
		FinalizeBuffer(Buf, Waveforms[static_cast<int32>(ESanctumSFX::Victory)]);
	}
}
