#include "Orbital/Mode/OrbitalAudio.h"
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

	// Thruster (~0.22s): shaped cold-gas / magnetic RCS burst (low rumble + silky mid-jet, zero harsh static)
	{
		TArray<float> Buf = MakeFloatBuffer(0.22f);
		FBiquad LowLP, JetBP, CeilingLP;
		LowLP.SetLowPass(240.0f, 0.85f);
		JetBP.SetBandPass(880.0f, 0.90f);
		CeilingLP.SetLowPass(2400.0f, 0.7071f);
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float U = FMath::Clamp(T / 0.22f, 0.0f, 1.0f);
			const float Env = FMath::Pow(FMath::Sin(PI * U), 0.75f);
			const float White = Rng.FRandRange(-1.0f, 1.0f);
			const float Sample = LowLP.Process(White) * 0.72f + JetBP.Process(White) * 0.42f;
			Buf[I] = CeilingLP.Process(WarmSaturate(Sample, 1.45f, 0.04f)) * Env * 0.54f;
		}
		AddMechThud(Buf, 0.0f, 0.032f, 145.0f, 68.0f, 0.16f, 55.0f, 1.4f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(EOrbitalSFX::Thruster)]);
	}

	// GravityEnter (~0.60s): heavy magnetic-boot clamp thud + warm ascending D-Dorian harmonic lock
	{
		TArray<float> Buf = MakeFloatBuffer(0.60f);
		FBiquad WarmLP;
		WarmLP.SetLowPass(2200.0f, 0.7071f);
		float Ph1 = 0.0f, Ph2 = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Env = FMath::Min(1.0f, T / 0.014f) * FMath::Exp(-T * 4.8f);
			const float F1 = FMath::Lerp(146.83f, 293.66f, FMath::Min(1.0f, T / 0.16f));
			const float F2 = 440.0f;
			Ph1 += 2.0f * PI * F1 / float(SampleRate);
			Ph2 += 2.0f * PI * F2 / float(SampleRate);
			const float Tone = WarmSaturate(0.55f * FMath::Sin(Ph1) + 0.26f * FMath::Sin(Ph2), 1.4f, 0.05f);
			Buf[I] = WarmLP.Process(Tone) * Env * 0.55f;
		}
		AddMechThud(Buf, 0.0f, 0.075f, 130.0f, 48.0f, 0.56f, 30.0f, 2.0f);
		ApplyBrutalistRoomTail(Buf, 0.22f, 0.28f, 1300.0f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(EOrbitalSFX::GravityEnter)]);
	}

	// GravityExit (~0.56s): magnetic unclamp + descending warm depressurization sweep
	{
		TArray<float> Buf = MakeFloatBuffer(0.56f);
		FBiquad AirBP, WarmLP;
		AirBP.SetBandPass(620.0f, 0.85f);
		WarmLP.SetLowPass(1900.0f, 0.7071f);
		float Ph = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Env = FMath::Min(1.0f, T / 0.018f) * FMath::Exp(-T * 4.3f);
			const float Freq = FMath::Lerp(293.66f, 98.0f, FMath::Clamp(T / 0.45f, 0.0f, 1.0f));
			Ph += 2.0f * PI * Freq / float(SampleRate);
			const float Air = AirBP.Process(Rng.FRandRange(-1.0f, 1.0f)) * 0.36f;
			Buf[I] = WarmLP.Process(0.48f * FMath::Sin(Ph) + Air) * Env * 0.52f;
		}
		AddMechThud(Buf, 0.0f, 0.045f, 195.0f, 92.0f, 0.26f, 45.0f, 1.6f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(EOrbitalSFX::GravityExit)]);
	}

	// HullImpact (~0.36s): heavy spacecraft bulkhead contact (saturated sub thud + modal steel resonances)
	{
		TArray<float> Buf = MakeFloatBuffer(0.36f);
		FBiquad ModeA, ModeB, ModeC, ThudBP;
		ModeA.SetBandPass(185.0f, 5.5f);
		ModeB.SetBandPass(312.0f, 6.0f);
		ModeC.SetBandPass(515.0f, 5.0f);
		ThudBP.SetBandPass(360.0f, 0.9f);
		float PhLow = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Attack = FMath::Min(1.0f, T / 0.0025f);
			const float BodyEnv = Attack * FMath::Exp(-T * 10.5f);
			const float Impulse = Rng.FRandRange(-1.0f, 1.0f) * Attack * FMath::Exp(-T * 42.0f);
			const float LowFreq = FMath::Lerp(108.0f, 36.0f, FMath::Clamp(T / 0.14f, 0.0f, 1.0f));
			PhLow += 2.0f * PI * LowFreq / float(SampleRate);
			const float Sub = WarmSaturate(FMath::Sin(PhLow) + 0.32f * FMath::Sin(PhLow * 2.0f), 2.15f, 0.14f) * BodyEnv * 0.72f;
			const float Modes = (ModeA.Process(Impulse) * 1.8f + ModeB.Process(Impulse) * 1.4f + ModeC.Process(Impulse) * 0.9f) * 0.55f;
			const float Grit = ThudBP.Process(Impulse) * 0.65f;
			Buf[I] = (Sub + Modes + Grit) * 0.78f;
		}
		ApplyBrutalistRoomTail(Buf, 0.26f, 0.30f, 1100.0f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(EOrbitalSFX::HullImpact)]);
	}

	// BombThrow (~0.28s): pneumatic ejector clunk + deep air whoosh
	{
		TArray<float> Buf = MakeFloatBuffer(0.28f);
		FBiquad WhooshBP;
		WhooshBP.SetBandPass(420.0f, 1.1f);
		float Ph = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			if ((I & 31) == 0)
			{
				WhooshBP.SetBandPass(FMath::Lerp(680.0f, 190.0f, FMath::Clamp(T / 0.24f, 0.0f, 1.0f)), 1.0f);
			}
			const float Env = FMath::Min(1.0f, T / 0.008f) * FMath::Exp(-T * 12.0f);
			const float Freq = FMath::Lerp(220.0f, 76.0f, FMath::Clamp(T / 0.18f, 0.0f, 1.0f));
			Ph += 2.0f * PI * Freq / float(SampleRate);
			const float Whoosh = WhooshBP.Process(Rng.FRandRange(-1.0f, 1.0f)) * 0.85f;
			Buf[I] = (WarmSaturate(FMath::Sin(Ph), 1.6f, 0.08f) * 0.48f + Whoosh) * Env * 0.66f;
		}
		AddMechThud(Buf, 0.0f, 0.045f, 260.0f, 95.0f, 0.42f, 44.0f, 1.8f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(EOrbitalSFX::BombThrow)]);
	}

	// SeismicRumble (~0.80s): deep tectonic sub-bass groan + rolling bedrock grind
	{
		TArray<float> Buf = MakeFloatBuffer(0.80f);
		FBiquad RockLP;
		RockLP.SetLowPass(210.0f, 0.90f);
		float Ph1 = 0.0f, Ph2 = 0.0f, Ph3 = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Env = FMath::Min(1.0f, T / 0.08f) * FMath::Exp(-T * 2.1f);
			Ph1 += 2.0f * PI * 34.0f / float(SampleRate);
			Ph2 += 2.0f * PI * 51.0f / float(SampleRate);
			Ph3 += 2.0f * PI * 73.42f / float(SampleRate);
			const float Sub = WarmSaturate(0.55f * FMath::Sin(Ph1) + 0.32f * FMath::Sin(Ph2) + 0.20f * FMath::Sin(Ph3), 2.1f, 0.14f);
			const float Grind = RockLP.Process(Rng.FRandRange(-1.0f, 1.0f)) * 1.15f;
			Buf[I] = (Sub * 0.72f + Grind * 0.62f) * Env * 0.85f;
		}
		FinalizePCM(Buf, Waveforms[static_cast<int32>(EOrbitalSFX::SeismicRumble)]);
	}

	// PlanetaryDetonation (~1.90s): massive dual-octave shockwave + cascading tectonic fracture
	{
		TArray<float> Buf = MakeFloatBuffer(1.90f);
		FBiquad ShockBP, RockLP;
		ShockBP.SetBandPass(420.0f, 0.72f);
		RockLP.SetLowPass(950.0f, 0.75f);
		float PhLow = 0.0f, PhSub = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			if ((I & 63) == 0)
			{
				RockLP.SetLowPass(FMath::Lerp(1150.0f, 180.0f, FMath::Clamp(T / 1.35f, 0.0f, 1.0f)), 0.80f);
			}
			const float Attack = FMath::Min(1.0f, T / 0.008f);
			const float BoomEnv = Attack * FMath::Exp(-T * 1.85f);
			const float NoiseEnv = Attack * FMath::Exp(-T * 2.4f);
			const float Freq = FMath::Lerp(90.0f, 24.0f, FMath::Clamp(T / 0.68f, 0.0f, 1.0f));
			PhLow += 2.0f * PI * Freq / float(SampleRate);
			PhSub += 2.0f * PI * (Freq * 0.55f) / float(SampleRate);
			const float N = Rng.FRandRange(-1.0f, 1.0f);
			const float Boom = WarmSaturate(0.68f * FMath::Sin(PhLow) + 0.45f * FMath::Sin(PhSub), 2.35f, 0.16f) * BoomEnv * 0.90f;
			const float Shock = WarmSaturate(ShockBP.Process(N) * 2.2f, 1.8f, 0.08f) * Attack * FMath::Exp(-T * 8.5f) * 0.65f;
			const float Rock = RockLP.Process(N) * NoiseEnv * 0.75f;
			Buf[I] = Boom + Shock + Rock;
		}
		ApplyBrutalistRoomTail(Buf, 0.36f, 0.75f, 950.0f);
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
		const float High = 1.974f * FMath::Cos(2.f * PI * (1520.f - 75.f * Grain) / SampleRate);
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float White = Rng.FRandRange(-1.f, 1.f);
			Bass += .019f * (White - Bass);
			Mid += .33f * (White - Mid);
			Catch = Rng.FRand() < .0023f ? Rng.FRandRange(.4f, 1.f) : Catch * .994f;
			const float Grit = (Mid - Bass) * (.28f + Catch);
			const float Ring = Low * A - .9604f * B + Grit * .007f;
			const float Scrape = High * C - .974169f * D + Grit * .016f;
			B = A;
			A = Ring;
			D = C;
			C = Scrape;
			const float Envelope = FMath::Sin(PI * I / Buf.Num());
			Buf[I] = Envelope * (2.9f * Bass + .55f * Grit + .72f * Ring + .34f * Scrape);
		}
		FBiquad WarmLP;
		WarmLP.SetLowPass(2400.0f, 0.7071f);
		ApplyBiquad(Buf, WarmLP);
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
