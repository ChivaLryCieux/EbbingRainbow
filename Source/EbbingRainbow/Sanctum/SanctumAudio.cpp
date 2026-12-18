#include "Sanctum/SanctumAudio.h"
#include "Engine/World.h"

namespace
{
	static float MinIntervalFor(ESanctumSFX Kind)
	{
		switch (Kind)
		{
		case ESanctumSFX::RifleShot:   return 0.05f;
		case ESanctumSFX::HitMarker:   return 0.04f;
		case ESanctumSFX::CubeFire:    return 0.05f;
		case ESanctumSFX::DroneFire:   return 0.05f;
		case ESanctumSFX::CubeCharge:  return 0.10f;
		case ESanctumSFX::DroneCharge: return 0.10f;
		case ESanctumSFX::DroneLock:   return 0.35f;
		case ESanctumSFX::DroneImpact: return 0.07f;
		default:                       return 0.03f;
		}
	}
}

USanctumAudioSubsystem* USanctumAudioSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<USanctumAudioSubsystem>() : nullptr;
}

void USanctumAudioSubsystem::PlaySFX2D(ESanctumSFX Kind, float Volume, float Pitch)
{
	PlayPCM2D(static_cast<int32>(Kind), Volume, Pitch, MinIntervalFor(Kind));
}

void USanctumAudioSubsystem::PlaySFXAtLocation(ESanctumSFX Kind, const FVector& Location, float Volume, float Pitch)
{
	PlayPCMAtLocation(static_cast<int32>(Kind), Location, Volume, Pitch, MinIntervalFor(Kind));
}

void USanctumAudioSubsystem::SynthesizeAll()
{
	Waveforms.SetNum(GetWaveformCount());
	FRandomStream NoiseRng(0x5A1C70D2);
	auto NextWhite = [&]() -> float { return NoiseRng.FRandRange(-1.0f, 1.0f); };

	// 1. RifleShot (~0.14s): punchy concrete-hall pulse rifle shot
	{
		TArray<float> Buf = MakeFloatBuffer(0.14f);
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
		AddClick(Buf, 0.0f, 0.025f, 1950.0f, 0.30f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::RifleShot)]);
	}

	// 2. RifleReloadStart (~0.18s): mag eject double mechanical click
	{
		TArray<float> Buf = MakeFloatBuffer(0.18f);
		AddClick(Buf, 0.00f, 0.04f, 1180.0f, 0.55f);
		AddClick(Buf, 0.07f, 0.05f, 760.0f, 0.45f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::RifleReloadStart)]);
	}

	// 3. RifleReloadDone (~0.21s): crisp bolt rack + D5 lock chime
	{
		TArray<float> Buf = MakeFloatBuffer(0.21f);
		AddClick(Buf, 0.00f, 0.05f, 920.0f, 0.48f);
		AddClick(Buf, 0.075f, 0.055f, 1520.0f, 0.55f);
		AddChime(Buf, 0.08f, 0.12f, 587.33f, 0.18f, 24.0f, 2.0f, 0.1f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::RifleReloadDone)]);
	}

	// 4. HitMarker (~0.065s): crystalline D6+A6 tick
	{
		TArray<float> Buf = MakeFloatBuffer(0.065f);
		AddChime(Buf, 0.0f, 0.06f, 1174.66f, 0.42f, 65.0f, 1.5f, 0.12f);
		AddChime(Buf, 0.0f, 0.05f, 1760.00f, 0.25f, 75.0f, 2.0f, 0.08f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::HitMarker)]);
	}

	// 5. KeyPickup (~0.95s): sacred golden bell chord (D4-A4-D5-E5)
	{
		TArray<float> Buf = MakeFloatBuffer(0.95f);
		AddChime(Buf, 0.00f, 0.90f, 293.66f, 0.42f, 3.8f, 2.0f, 0.35f);
		AddChime(Buf, 0.03f, 0.88f, 440.00f, 0.34f, 4.2f, 2.0f, 0.30f);
		AddChime(Buf, 0.06f, 0.85f, 587.33f, 0.30f, 4.6f, 3.0f, 0.22f);
		AddChime(Buf, 0.09f, 0.80f, 659.25f, 0.22f, 5.2f, 2.0f, 0.18f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::KeyPickup)]);
	}

	// 6. CubeCharge (~0.52s): rising golden harmonic swell
	{
		TArray<float> Buf = MakeFloatBuffer(0.52f);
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
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::CubeCharge)]);
	}

	// 7. CubeFire (~0.24s): resonant golden barrage pulse
	{
		TArray<float> Buf = MakeFloatBuffer(0.24f);
		float Phase = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Freq = 220.0f + 560.0f * FMath::Exp(-T * 18.0f);
			Phase += 2.0f * PI * Freq / float(SampleRate);
			const float Env = FMath::Exp(-T * 13.0f);
			Buf[I] = (FMath::Sin(Phase) + 0.3f * FMath::Sin(Phase * 2.5f)) * Env * 0.52f;
		}
		AddChime(Buf, 0.0f, 0.18f, 880.0f, 0.25f, 22.0f, 2.0f, 0.2f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::CubeFire)]);
	}

	// 8. CubeShatter (~0.48s): crystalline burst + inharmonic chime shards
	{
		TArray<float> Buf = MakeFloatBuffer(0.48f);
		float LP = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			LP += 0.32f * (NextWhite() - LP);
			Buf[I] += LP * FMath::Exp(-T * 14.0f) * 0.45f;
		}
		AddChime(Buf, 0.00f, 0.42f, 1046.5f, 0.34f, 9.5f, 2.71f, 0.4f);
		AddChime(Buf, 0.02f, 0.38f, 1396.9f, 0.28f, 11.0f, 1.41f, 0.3f);
		AddChime(Buf, 0.05f, 0.35f, 783.99f, 0.30f, 10.0f, 2.0f, 0.25f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::CubeShatter)]);
	}

	// 9. RingWarn (~0.65s): deep ominous pulsing hum (D2 + A2 + D3)
	{
		TArray<float> Buf = MakeFloatBuffer(0.65f);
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
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::RingWarn)]);
	}

	// 10. RingDetonate (~0.55s): concrete-shaking sub drop + metallic ring
	{
		TArray<float> Buf = MakeFloatBuffer(0.55f);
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
		AddChime(Buf, 0.0f, 0.45f, 146.83f, 0.25f, 7.0f, 1.5f, 0.4f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::RingDetonate)]);
	}

	// 11. DroneCharge (~0.38s): ascending servo/plasma sweep
	{
		TArray<float> Buf = MakeFloatBuffer(0.38f);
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
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::DroneCharge)]);
	}

	// 12. DroneFire (~0.18s): sharp plasma zap
	{
		TArray<float> Buf = MakeFloatBuffer(0.18f);
		float Phase = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Freq = 175.0f + 540.0f * FMath::Exp(-T * 24.0f);
			Phase += 2.0f * PI * Freq / float(SampleRate);
			const float Env = FMath::Exp(-T * 19.0f);
			Buf[I] = (FMath::Sin(Phase) + 0.38f * FMath::Sin(Phase * 2.0f)) * Env * 0.48f;
		}
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::DroneFire)]);
	}

	// 13. DroneDestroy (~0.75s): explosive sub punch + descending turbine + debris
	{
		TArray<float> Buf = MakeFloatBuffer(0.75f);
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
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::DroneDestroy)]);
	}

	// 14. PlayerHurt (~0.24s): muted heavy impact thump
	{
		TArray<float> Buf = MakeFloatBuffer(0.24f);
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
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::PlayerHurt)]);
	}

	// 15. RelicPickup (~0.70s): ascending D Dorian arpeggio D5-F5-A5-D6
	{
		TArray<float> Buf = MakeFloatBuffer(0.70f);
		AddChime(Buf, 0.00f, 0.55f, 587.33f, 0.34f, 6.0f, 2.0f, 0.20f);
		AddChime(Buf, 0.06f, 0.55f, 698.46f, 0.30f, 6.0f, 2.0f, 0.18f);
		AddChime(Buf, 0.12f, 0.55f, 880.00f, 0.30f, 5.5f, 2.0f, 0.16f);
		AddChime(Buf, 0.18f, 0.50f, 1174.66f, 0.26f, 5.0f, 2.0f, 0.14f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::RelicPickup)]);
	}

	// 16. SilverTreeHeal (~0.88s): airy warm harmonic swell (D4-F4-A4-C5)
	{
		TArray<float> Buf = MakeFloatBuffer(0.88f);
		AddChime(Buf, 0.00f, 0.85f, 293.66f, 0.30f, 3.2f, 2.0f, 0.10f);
		AddChime(Buf, 0.05f, 0.82f, 349.23f, 0.26f, 3.4f, 2.0f, 0.08f);
		AddChime(Buf, 0.10f, 0.78f, 440.00f, 0.28f, 3.6f, 2.0f, 0.08f);
		AddChime(Buf, 0.16f, 0.72f, 523.25f, 0.22f, 3.8f, 2.0f, 0.06f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::SilverTreeHeal)]);
	}

	// 17. DoorUnlock (~1.25s): deep stone rumble + cathedral gong
	{
		TArray<float> Buf = MakeFloatBuffer(1.25f);
		float LP = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			LP += 0.04f * (NextWhite() - LP);
			const float Env = FMath::Sin(FMath::Min(1.0f, T / 0.15f) * PI * 0.5f) * FMath::Exp(-T * 2.4f);
			Buf[I] += LP * Env * 0.65f;
		}
		AddChime(Buf, 0.02f, 1.20f, 73.42f, 0.50f, 2.2f, 1.5f, 0.30f);
		AddChime(Buf, 0.04f, 1.15f, 110.00f, 0.38f, 2.6f, 2.0f, 0.22f);
		AddChime(Buf, 0.06f, 1.10f, 293.66f, 0.32f, 3.2f, 2.0f, 0.18f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::DoorUnlock)]);
	}

	// 18. Victory (~1.45s): luminous sustained cathedral fifth chord
	{
		TArray<float> Buf = MakeFloatBuffer(1.45f);
		AddChime(Buf, 0.00f, 1.40f, 146.83f, 0.40f, 1.9f, 2.0f, 0.15f);
		AddChime(Buf, 0.03f, 1.38f, 220.00f, 0.34f, 2.1f, 2.0f, 0.12f);
		AddChime(Buf, 0.07f, 1.32f, 293.66f, 0.32f, 2.2f, 2.0f, 0.12f);
		AddChime(Buf, 0.11f, 1.26f, 440.00f, 0.26f, 2.4f, 2.0f, 0.10f);
		AddChime(Buf, 0.16f, 1.20f, 659.25f, 0.22f, 2.6f, 2.0f, 0.08f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::Victory)]);
	}

	// A short sensor doublet precedes the longer weapon charge.
	{
		TArray<float> Buf = MakeFloatBuffer(.31f);
		AddChime(Buf, 0.f, .11f, 610.f, .36f, 32.f, 1.51f, .48f);
		AddChime(Buf, .105f, .19f, 915.f, .39f, 24.f, 1.51f, .32f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::DroneLock)]);
	}
	{
		TArray<float> Buf = MakeFloatBuffer(.21f);
		// Short downward pitch sweep under the metal transient gives the hull weight.
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / SampleRate;
			const float Cycles = 82.f * T + 2.9f * (1.f - FMath::Exp(-55.f * T));
			Buf[I] = .78f * FMath::Sin(2.f * PI * Cycles) * FMath::Exp(-29.f * T);
		}
		AddClick(Buf, 0.f, .035f, 170.f, .65f);
		AddChime(Buf, .002f, .19f, 1240.f, .31f, 25.f, 2.73f, 1.8f);
		AddChime(Buf, .004f, .12f, 2270.f, .22f, 37.f, 1.63f, 1.1f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::DroneImpact)]);
	}
	// Rotor spin-down with interrupted commutation and a short electrical arc.
	{
		TArray<float> Buf = MakeFloatBuffer(.72f);
		float Phase = 0.f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / SampleRate;
			Phase += 2.f * PI * (66.f + 395.f * FMath::Exp(-T * 5.f)) / SampleRate;
			const float Gate = .45f + .55f * FMath::Max(0.f, FMath::Sin(Phase * .11f));
			const float Rotor = FMath::Sin(Phase) + .43f * FMath::Sin(Phase * 2.04f);
			Buf[I] = .48f * Rotor * Gate * FMath::Exp(-T * 4.f) + .36f * NextWhite() * FMath::Exp(-T * 26.f);
		}
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::DroneStall)]);
	}
}
