#include "Orbital/OrbitalAudio.h"
#include "Engine/World.h"

UOrbitalAudioSubsystem* UOrbitalAudioSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UOrbitalAudioSubsystem>() : nullptr;
}

void UOrbitalAudioSubsystem::SynthesizeAll()
{
	Waveforms.SetNum(GetWaveformCount());
	FRandomStream Rng(20261216);

	// Thruster: soft filtered cold-gas hiss
	{
		TArray<float> Buf = MakeFloatBuffer(0.18f);
		float LP = 0.f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Env = FMath::Sin(PI * FMath::Clamp(T / 0.18f, 0.f, 1.f));
			const float White = Rng.FRandRange(-1.f, 1.f);
			LP = FMath::Lerp(LP, White, 0.14f);
			Buf[I] = LP * Env * 0.42f;
		}
		FinalizePCM(Buf, Waveforms[static_cast<int32>(EOrbitalSFX::Thruster)]);
	}

	// GravityEnter: magnetic boot lock warm ascending harmonic chime
	{
		TArray<float> Buf = MakeFloatBuffer(0.55f);
		float Ph1 = 0.f, Ph2 = 0.f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Env = FMath::Min(1.f, T / 0.015f) * FMath::Exp(-T * 5.2f);
			const float F1 = FMath::Lerp(146.83f, 293.66f, FMath::Min(1.f, T / 0.16f));
			const float F2 = 440.0f;
			Ph1 += 2.f * PI * F1 / float(SampleRate);
			Ph2 += 2.f * PI * F2 / float(SampleRate);
			Buf[I] = (0.55f * FMath::Sin(Ph1) + 0.30f * FMath::Sin(Ph2)) * Env * 0.55f;
		}
		FinalizePCM(Buf, Waveforms[static_cast<int32>(EOrbitalSFX::GravityEnter)]);
	}

	// GravityExit: airy depressurization descending tone
	{
		TArray<float> Buf = MakeFloatBuffer(0.52f);
		float Ph = 0.f;
		float LP = 0.f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Env = FMath::Min(1.f, T / 0.02f) * FMath::Exp(-T * 4.5f);
			const float Freq = FMath::Lerp(340.f, 110.f, FMath::Clamp(T / 0.45f, 0.f, 1.f));
			Ph += 2.f * PI * Freq / float(SampleRate);
			LP = FMath::Lerp(LP, Rng.FRandRange(-1.f, 1.f), 0.09f);
			Buf[I] = (0.45f * FMath::Sin(Ph) + 0.25f * LP) * Env * 0.48f;
		}
		FinalizePCM(Buf, Waveforms[static_cast<int32>(EOrbitalSFX::GravityExit)]);
	}

	// HullImpact: low-frequency damped metallic thud for skiff ground/structure contacts
	{
		TArray<float> Buf = MakeFloatBuffer(0.28f);
		float PhLow = 0.f;
		float PhRing = 0.f;
		float LP = 0.f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Attack = FMath::Min(1.f, T / 0.004f);
			const float BodyEnv = Attack * FMath::Exp(-T * 13.f);
			const float NoiseEnv = Attack * FMath::Exp(-T * 38.f);
			const float LowFreq = FMath::Lerp(115.f, 42.f, FMath::Clamp(T / 0.14f, 0.f, 1.f));
			PhLow += 2.f * PI * LowFreq / float(SampleRate);
			PhRing += 2.f * PI * 220.f / float(SampleRate);
			LP = FMath::Lerp(LP, Rng.FRandRange(-1.f, 1.f), 0.22f);
			const float Sample = 0.65f * FMath::Sin(PhLow) * BodyEnv
				+ 0.22f * FMath::Sin(PhRing) * FMath::Exp(-T * 22.f)
				+ 0.35f * LP * NoiseEnv;
			Buf[I] = Sample * 0.62f;
		}
		FinalizePCM(Buf, Waveforms[static_cast<int32>(EOrbitalSFX::HullImpact)]);
	}

	// BombThrow: crisp mechanical eject + air whoosh
	{
		TArray<float> Buf = MakeFloatBuffer(0.22f);
		float Ph = 0.f;
		float LP = 0.f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Env = FMath::Min(1.f, T / 0.008f) * FMath::Exp(-T * 15.f);
			const float Freq = FMath::Lerp(280.f, 95.f, FMath::Clamp(T / 0.16f, 0.f, 1.f));
			Ph += 2.f * PI * Freq / float(SampleRate);
			LP = FMath::Lerp(LP, Rng.FRandRange(-1.f, 1.f), 0.18f);
			Buf[I] = (0.52f * FMath::Sin(Ph) + 0.38f * LP) * Env * 0.58f;
		}
		FinalizePCM(Buf, Waveforms[static_cast<int32>(EOrbitalSFX::BombThrow)]);
	}

	// SeismicRumble: deep sub-bass planetary groan during detonation countdown
	{
		TArray<float> Buf = MakeFloatBuffer(0.65f);
		float Ph1 = 0.f, Ph2 = 0.f;
		float LP = 0.f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Env = FMath::Min(1.f, T / 0.08f) * FMath::Exp(-T * 2.4f);
			Ph1 += 2.f * PI * 38.f / float(SampleRate);
			Ph2 += 2.f * PI * 57.f / float(SampleRate);
			LP = FMath::Lerp(LP, Rng.FRandRange(-1.f, 1.f), 0.05f);
			Buf[I] = (0.55f * FMath::Sin(Ph1) + 0.30f * FMath::Sin(Ph2) + 0.65f * LP) * Env * 0.72f;
		}
		FinalizePCM(Buf, Waveforms[static_cast<int32>(EOrbitalSFX::SeismicRumble)]);
	}

	// PlanetaryDetonation: huge sub-bass boom + cascading rock crackle
	{
		TArray<float> Buf = MakeFloatBuffer(1.65f);
		float PhLow = 0.f;
		float PhSub = 0.f;
		float LP = 0.f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Attack = FMath::Min(1.f, T / 0.012f);
			const float BoomEnv = Attack * FMath::Exp(-T * 2.1f);
			const float NoiseEnv = Attack * FMath::Exp(-T * 3.2f);
			const float Freq = FMath::Lerp(96.f, 26.f, FMath::Clamp(T / 0.65f, 0.f, 1.f));
			PhLow += 2.f * PI * Freq / float(SampleRate);
			PhSub += 2.f * PI * (Freq * 0.55f) / float(SampleRate);
			LP = FMath::Lerp(LP, Rng.FRandRange(-1.f, 1.f), FMath::Lerp(0.35f, 0.06f, FMath::Clamp(T / 1.2f, 0.f, 1.f)));
			const float Sample = 0.68f * FMath::Sin(PhLow) * BoomEnv
				+ 0.42f * FMath::Sin(PhSub) * BoomEnv
				+ 0.58f * LP * NoiseEnv;
			Buf[I] = FMath::Clamp(Sample * 0.85f, -0.98f, 0.98f);
		}
		FinalizePCM(Buf, Waveforms[static_cast<int32>(EOrbitalSFX::PlanetaryDetonation)]);
	}

	// Overlapping grains of rough metal. Noise excites two inharmonic
	// resonances, with irregular stick-slip catches over a low rumble.
	for (int32 Grain = 0; Grain < 3; ++Grain)
	{
		TArray<float> Buf = MakeFloatBuffer(.21f);
		float Bass = 0.f, Mid = 0.f, Catch = 0.f;
		float A = 0.f, B = 0.f, C = 0.f, D = 0.f;
		const float Low = 1.96f * FMath::Cos(2.f * PI * (390.f + 27.f * Grain) / SampleRate);
		const float High = 1.974f * FMath::Cos(2.f * PI * (1780.f - 85.f * Grain) / SampleRate);
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float White = Rng.FRandRange(-1.f, 1.f);
			Bass += .019f * (White - Bass);
			Mid += .33f * (White - Mid);
			Catch = Rng.FRand() < .0023f ? Rng.FRandRange(.4f, 1.f) : Catch * .994f;
			const float Grit = (Mid - Bass) * (.28f + Catch);
			const float Ring = Low * A - .9604f * B + Grit * .007f;
			const float Scrape = High * C - .974169f * D + Grit * .019f;
			B = A;
			A = Ring;
			D = C;
			C = Scrape;
			const float Envelope = FMath::Sin(PI * I / Buf.Num());
			Buf[I] = Envelope * (2.8f * Bass + .55f * Grit + .7f * Ring + .4f * Scrape);
		}
		FinalizePCM(Buf, Waveforms[static_cast<int32>(EOrbitalSFX::SkidA) + Grain]);
	}
}

void UOrbitalAudioSubsystem::PlaySkid(const FVector& Contact, float Strength, bool bInside)
{
	const int32 Index = static_cast<int32>(EOrbitalSFX::SkidA) + NextSkid;
	NextSkid = (NextSkid + 1) % 3;
	const float Pitch = .75f + Strength * .42f;
	if (bInside) PlayPCM2D(Index, .62f * Strength, Pitch, .1f);
	else PlayPCMAtLocation(Index, Contact, .9f * Strength, Pitch, .1f);
}

void UOrbitalAudioSubsystem::PlayThrusterPulse(float Intensity, bool bBoost, bool bBrake)
{
	const float Pitch = bBoost ? 1.24f : (bBrake ? 0.82f : 1.0f);
	PlayPCM2D(static_cast<int32>(EOrbitalSFX::Thruster), FMath::Clamp(Intensity * 0.35f, 0.1f, 0.55f), Pitch, 0.11f);
}

void UOrbitalAudioSubsystem::PlayGravityEnter()
{
	PlayPCM2D(static_cast<int32>(EOrbitalSFX::GravityEnter), 0.72f, 1.0f, 0.15f);
}

void UOrbitalAudioSubsystem::PlayGravityExit()
{
	PlayPCM2D(static_cast<int32>(EOrbitalSFX::GravityExit), 0.68f, 1.0f, 0.15f);
}

void UOrbitalAudioSubsystem::PlayHullImpact(float Intensity)
{
	const float Clamped = FMath::Clamp(Intensity, 0.f, 1.f);
	PlayPCM2D(static_cast<int32>(EOrbitalSFX::HullImpact),
		FMath::Clamp(Clamped * 0.78f, 0.18f, 0.85f),
		FMath::Lerp(0.85f, 1.15f, Clamped),
		0.14f);
}

void UOrbitalAudioSubsystem::PlayBombThrow()
{
	PlayPCM2D(static_cast<int32>(EOrbitalSFX::BombThrow), 0.72f, 1.0f, 0.15f);
}

void UOrbitalAudioSubsystem::PlaySeismicRumble()
{
	PlayPCM2D(static_cast<int32>(EOrbitalSFX::SeismicRumble), 0.82f, 0.96f, 0.45f);
}

void UOrbitalAudioSubsystem::PlayPlanetaryDetonation()
{
	PlayPCM2D(static_cast<int32>(EOrbitalSFX::PlanetaryDetonation), 0.95f, 1.0f, 0.50f);
}
