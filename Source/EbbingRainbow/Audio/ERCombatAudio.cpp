#include "Audio/ERCombatAudio.h"
#include "Core/ERLog.h"
#include "Engine/World.h"
#if !UE_BUILD_SHIPPING
#include "HAL/IConsoleManager.h"
#endif

namespace
{
	static float MinIntervalFor(ESanctumSFX Kind)
	{
		switch (Kind)
		{
		case ESanctumSFX::RifleShot:
		case ESanctumSFX::AutoRifleVar1:
		case ESanctumSFX::AutoRifleVar2:
		case ESanctumSFX::HeavyPistolVar0:
		case ESanctumSFX::HeavyPistolVar1:
		case ESanctumSFX::ScatterCannonVar0:
		case ESanctumSFX::ScatterCannonVar1:
		case ESanctumSFX::RailPrecisionVar0:
		case ESanctumSFX::RailPrecisionVar1:
		case ESanctumSFX::BurstCarbineVar0:
		case ESanctumSFX::BurstCarbineVar1:
		case ESanctumSFX::CrescentPlasmaVar0:
		case ESanctumSFX::CrescentPlasmaVar1:
		case ESanctumSFX::CrescentPlasmaVar2:
			return 0.042f;
		case ESanctumSFX::HitMarker:    return 0.04f;
		case ESanctumSFX::BulletImpact: return 0.055f;
		case ESanctumSFX::CubeFire:     return 0.05f;
		case ESanctumSFX::DroneFire:    return 0.05f;
		case ESanctumSFX::CubeCharge:   return 0.10f;
		case ESanctumSFX::DroneCharge:  return 0.10f;
		case ESanctumSFX::DroneLock:    return 0.35f;
		case ESanctumSFX::DroneImpact:  return 0.07f;
		default:                        return 0.03f;
		}
	}

	static uint8 GWeaponRoundRobin[static_cast<int32>(EWeaponAudioProfile::Count)] = {};

	struct FHeavyShotSpec
	{
		float DurationSec = 0.34f;
		float SubStartHz = 128.0f;
		float SubEndHz = 44.0f;
		float SubSweepRate = 32.0f;
		float SubDecayRate = 18.0f;
		float SubGain = 0.66f;

		float BodyCenterHz = 360.0f;
		float BodyQ = 0.78f;
		float BodyDecayRate = 20.0f;
		float BodyGain = 0.72f;

		// Independent mid-range ballistic bark / punch (700-2200 Hz) so sub-bass never ducks articulation
		float BarkCenterHz = 1180.0f;
		float BarkQ = 0.68f;
		float BarkDecayRate = 28.0f;
		float BarkGain = 0.82f;

		float BlastStartCutoffHz = 5200.0f;
		float BlastEndCutoffHz = 720.0f;
		float BlastSweepRate = 24.0f;
		float BlastDecayRate = 22.0f;
		float BlastGain = 0.76f;

		float MechFreqA = 410.0f;
		float MechFreqB = 890.0f;
		float MechGain = 0.28f;
		float BoltDelaySec = 0.030f;
		float BoltGain = 0.22f;

		float SecondBoomDelaySec = 0.0f; // >0 for multi-pellet shotgun mass
		float RailHumHz = 0.0f;          // >0 for electromagnetic rail resonance
		float RailHumGain = 0.0f;

		float MasterLPHz = 6000.0f;
		float LowShelfDb = 1.8f;
		float HarshCutDb = -1.8f;
		float RoomWet = 0.24f;
		float RoomDecaySec = 0.26f;
		float RoomDampHz = 1950.0f;
		float OutputDrive = 1.32f;
	};

#if !UE_BUILD_SHIPPING
	static FAutoConsoleCommandWithWorld GResynthCmd(
		TEXT("ER.Audio.Resynth"),
		TEXT("Force re-synthesis of procedural combat SFX and log spectral band diagnostics."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(World))
			{
				Audio->DebugResynthesizeAndLog();
			}
		}));

	static FAutoConsoleCommandWithWorldAndArgs GTestWeaponCmd(
		TEXT("ER.Audio.TestWeapon"),
		TEXT("Audition a weapon firing profile: ER.Audio.TestWeapon <0..5> [pitch]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(World))
			{
				const int32 RawIdx = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 0;
				const int32 Clamped = FMath::Clamp(RawIdx, 0, static_cast<int32>(EWeaponAudioProfile::Count) - 1);
				const float Pitch = Args.Num() > 1 ? FMath::Clamp(FCString::Atof(*Args[1]), 0.5f, 2.0f) : 1.0f;
				Audio->PlayWeaponFire(static_cast<EWeaponAudioProfile>(Clamped), 0.90f, Pitch);
			}
		}));
#endif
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

void USanctumAudioSubsystem::PlayWeaponFire(EWeaponAudioProfile Profile, float Volume, float Pitch)
{
	const int32 ProfIdx = FMath::Clamp(static_cast<int32>(Profile), 0, static_cast<int32>(EWeaponAudioProfile::Count) - 1);
	uint8& RR = GWeaponRoundRobin[ProfIdx];
	ESanctumSFX Chosen = ESanctumSFX::RifleShot;

	switch (Profile)
	{
	case EWeaponAudioProfile::AutoRifle:
	{
		static constexpr ESanctumSFX Variants[] = {
			ESanctumSFX::RifleShot, ESanctumSFX::AutoRifleVar1, ESanctumSFX::AutoRifleVar2
		};
		Chosen = Variants[RR % 3];
		RR = static_cast<uint8>((RR + 1) % 3);
		break;
	}
	case EWeaponAudioProfile::HeavyPistol:
		Chosen = (RR % 2 == 0) ? ESanctumSFX::HeavyPistolVar0 : ESanctumSFX::HeavyPistolVar1;
		RR = static_cast<uint8>((RR + 1) % 2);
		break;
	case EWeaponAudioProfile::ScatterCannon:
		Chosen = (RR % 2 == 0) ? ESanctumSFX::ScatterCannonVar0 : ESanctumSFX::ScatterCannonVar1;
		RR = static_cast<uint8>((RR + 1) % 2);
		break;
	case EWeaponAudioProfile::RailPrecision:
		Chosen = (RR % 2 == 0) ? ESanctumSFX::RailPrecisionVar0 : ESanctumSFX::RailPrecisionVar1;
		RR = static_cast<uint8>((RR + 1) % 2);
		break;
	case EWeaponAudioProfile::BurstCarbine:
		Chosen = (RR % 2 == 0) ? ESanctumSFX::BurstCarbineVar0 : ESanctumSFX::BurstCarbineVar1;
		RR = static_cast<uint8>((RR + 1) % 2);
		break;
	case EWeaponAudioProfile::CrescentPlasma:
	{
		static constexpr ESanctumSFX Variants[] = {
			ESanctumSFX::CrescentPlasmaVar0, ESanctumSFX::CrescentPlasmaVar1, ESanctumSFX::CrescentPlasmaVar2
		};
		Chosen = Variants[RR % 3];
		RR = static_cast<uint8>((RR + 1) % 3);
		break;
	}
	default:
		break;
	}

	PlayPCM2D(static_cast<int32>(Chosen), Volume, Pitch, MinIntervalFor(Chosen));
}

#if !UE_BUILD_SHIPPING
void USanctumAudioSubsystem::DebugResynthesizeAndLog()
{
	ForceResynthesize();
	auto LogBandStats = [this](const TCHAR* Name, ESanctumSFX Kind)
	{
		const int32 Idx = static_cast<int32>(Kind);
		if (!Waveforms.IsValidIndex(Idx) || Waveforms[Idx].IsEmpty()) return;
		const TArray<int16>& PCM = Waveforms[Idx];
		FBiquad LowF, MidF, HighF;
		LowF.SetLowPass(320.0f, 0.7071f);
		MidF.SetBandPass(1000.0f, 0.65f);
		HighF.SetHighPass(2800.0f, 0.7071f);
		double Peak = 0.0, SumSq = 0.0, ELo = 0.0, EMid = 0.0, EHi = 0.0;
		for (int16 S : PCM)
		{
			const float X = float(S) / 32767.0f;
			Peak = FMath::Max(Peak, double(FMath::Abs(X)));
			SumSq += X * X;
			const float L = LowF.Process(X);
			const float M = MidF.Process(X);
			const float H = HighF.Process(X);
			ELo += L * L;
			EMid += M * M;
			EHi += H * H;
		}
		const double Etot = FMath::Max(1e-9, ELo + EMid + EHi);
		const double Rms = FMath::Sqrt(SumSq / FMath::Max(1, PCM.Num()));
		UE_LOG(LogERWFC, Display,
			TEXT("[Audio] %-18s dur=%.2fs peak=%.2f rms=%.3f bands(Lo<320Hz=%.0f%% Mid=%.0f%% Hi>2.8kHz=%.0f%%)"),
			Name, float(PCM.Num()) / float(SampleRate), Peak, Rms,
			100.0 * ELo / Etot, 100.0 * EMid / Etot, 100.0 * EHi / Etot);
	};

	LogBandStats(TEXT("AutoRifle"), ESanctumSFX::RifleShot);
	LogBandStats(TEXT("HeavyPistol"), ESanctumSFX::HeavyPistolVar0);
	LogBandStats(TEXT("ScatterCannon"), ESanctumSFX::ScatterCannonVar0);
	LogBandStats(TEXT("RailPrecision"), ESanctumSFX::RailPrecisionVar0);
	LogBandStats(TEXT("BurstCarbine"), ESanctumSFX::BurstCarbineVar0);
	LogBandStats(TEXT("CrescentPlasma"), ESanctumSFX::CrescentPlasmaVar0);
	LogBandStats(TEXT("ReloadStart"), ESanctumSFX::RifleReloadStart);
	LogBandStats(TEXT("ReloadDone"), ESanctumSFX::RifleReloadDone);
	LogBandStats(TEXT("HitMarker"), ESanctumSFX::HitMarker);
	LogBandStats(TEXT("BulletImpact"), ESanctumSFX::BulletImpact);
	LogBandStats(TEXT("DroneFire"), ESanctumSFX::DroneFire);
	LogBandStats(TEXT("RingDetonate"), ESanctumSFX::RingDetonate);
}
#endif

void USanctumAudioSubsystem::SynthesizeAll()
{
	Waveforms.SetNum(GetWaveformCount());
	FRandomStream NoiseRng(0x5A1C70D2);
	auto NextWhite = [&]() -> float { return NoiseRng.FRandRange(-1.0f, 1.0f); };

	// Heavy multi-layer kinetic/coil/rail firearm synthesizer:
	// 1) Saturated sub-bass chest thump (harmonic-enriched so it punches on all speakers)
	// 2) Resonant low-mid ballistic body (160-650 Hz meat)
	// 3) Steep 24dB/oct downward-sweeping lowpass muzzle blast (tight attack, zero brittle fizz)
	// 4) Damped low-mid metallic breech/chamber modes + post-ignition bolt cycle (no shrill clicks)
	// 5) Brutalist concrete hall early reflections + dark damped tail
	auto SynthHeavyShot = [&](const FHeavyShotSpec& Spec, int32 VariantIndex, ESanctumSFX TargetSlot)
	{
		FRandomStream LocalRng(0x71E9A3B1 + static_cast<int32>(TargetSlot) * 7919 + VariantIndex * 3571);
		auto LocalWhite = [&]() -> float { return LocalRng.FRandRange(-1.0f, 1.0f); };
		const float VarDetune = 1.0f + (VariantIndex == 1 ? 0.024f : (VariantIndex == 2 ? -0.022f : 0.0f));

		TArray<float> Buf = MakeFloatBuffer(Spec.DurationSec);

		FBiquad BodyBP, BarkBP, BlastLP;
		BodyBP.SetBandPass(Spec.BodyCenterHz * VarDetune, Spec.BodyQ);
		BarkBP.SetBandPass(Spec.BarkCenterHz * VarDetune, Spec.BarkQ);
		BlastLP.SetLowPass(Spec.BlastStartCutoffHz, 0.78f);

		FBiquad RailBP;
		if (Spec.RailHumHz > 0.0f)
		{
			RailBP.SetBandPass(Spec.RailHumHz * 4.2f, 1.35f);
		}

		float SubPhase = 0.0f;
		float Sub2Phase = 0.0f;
		float MechPhaseA = 0.0f;
		float MechPhaseB = 0.0f;
		float RailPhaseA = 0.0f;
		float RailPhaseB = 0.0f;
		float PinkState = 0.0f;

		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Attack = FMath::Min(1.0f, T / 0.0007f);

			// Update sweeping muzzle-blast 2-pole lowpass every 16 samples (~0.36ms)
			if ((I & 15) == 0)
			{
				const float Cutoff = Spec.BlastEndCutoffHz
					+ (Spec.BlastStartCutoffHz - Spec.BlastEndCutoffHz) * FMath::Exp(-T * Spec.BlastSweepRate);
				BlastLP.SetLowPass(Cutoff * VarDetune, 0.78f);
			}

			// 1. Tight, saturated sub-bass chest punch (gets out of the way cleanly so mids punch through)
			const float SubFreq = (Spec.SubEndHz
				+ (Spec.SubStartHz - Spec.SubEndHz) * FMath::Exp(-T * Spec.SubSweepRate)) * VarDetune;
			SubPhase += 2.0f * PI * SubFreq / float(SampleRate);
			const float SubWave = FMath::Sin(SubPhase)
				+ 0.34f * FMath::Sin(SubPhase * 2.0f)
				+ 0.14f * FMath::Sin(SubPhase * 3.0f);
			const float SubEnv = Attack * FMath::Exp(-T * Spec.SubDecayRate);
			float SubOut = WarmSaturate(SubWave * SubEnv, 1.85f, 0.12f) * Spec.SubGain;

			// Optional micro-delayed secondary boom for wide multi-pellet shotgun heft
			if (Spec.SecondBoomDelaySec > 0.0f && T >= Spec.SecondBoomDelaySec)
			{
				const float T2 = T - Spec.SecondBoomDelaySec;
				const float Sub2Freq = Spec.SubEndHz * 0.92f + (Spec.SubStartHz * 0.85f) * FMath::Exp(-T2 * (Spec.SubSweepRate * 0.9f));
				Sub2Phase += 2.0f * PI * Sub2Freq / float(SampleRate);
				const float Sub2Env = FMath::Min(1.0f, T2 / 0.002f) * FMath::Exp(-T2 * (Spec.SubDecayRate * 0.85f));
				SubOut += WarmSaturate(FMath::Sin(Sub2Phase) + 0.30f * FMath::Sin(Sub2Phase * 2.0f), 1.7f, 0.10f)
					* Sub2Env * (Spec.SubGain * 0.44f);
			}

			// 2. Low-mid ballistic body ("meat", 240-650 Hz)
			const float White = LocalWhite();
			PinkState = 0.84f * PinkState + 0.16f * White;
			const float RichNoise = 0.62f * White + 0.38f * PinkState * 2.2f;
			const float BodyFilt = BodyBP.Process(RichNoise);
			const float BodyEnv = Attack * FMath::Exp(-T * Spec.BodyDecayRate);
			const float BodyOut = WarmSaturate(BodyFilt * 2.4f, 1.75f, 0.08f) * BodyEnv * Spec.BodyGain;

			// 3. Fierce mid-range ballistic bark / kinetic crack (700-2200 Hz, independent of sub)
			const float BarkFilt = BarkBP.Process(White);
			const float BarkEnv = Attack * FMath::Exp(-T * Spec.BarkDecayRate);
			const float BarkOut = WarmSaturate(BarkFilt * 2.6f, 1.7f, 0.06f) * BarkEnv * Spec.BarkGain;

			// 4. Sweeping muzzle blast (decisive shockfront darkening into a heavy roar)
			const float BlastFilt = BlastLP.Process(White);
			const float BlastEnv = Attack * FMath::Exp(-T * Spec.BlastDecayRate);
			const float BlastTail = BlastFilt * FMath::Exp(-T * (Spec.BlastDecayRate * 0.42f)) * 0.20f;
			const float BlastOut = (BlastFilt * BlastEnv + BlastTail) * Spec.BlastGain;

			// 5. Damped metallic breech/chamber modes (focused mid-register, NO piercing 2k+ sine ping)
			const float MechFreqA = Spec.MechFreqA * VarDetune * (0.90f + 0.10f * FMath::Exp(-T * 65.0f));
			const float MechFreqB = Spec.MechFreqB * VarDetune;
			MechPhaseA += 2.0f * PI * MechFreqA / float(SampleRate);
			MechPhaseB += 2.0f * PI * MechFreqB / float(SampleRate);
			const float MechEnv = Attack * FMath::Exp(-T * 48.0f);
			const float MechOut = (0.58f * FMath::Sin(MechPhaseA) + 0.42f * FMath::Sin(MechPhaseB))
				* MechEnv * Spec.MechGain;

			// 6. Optional electromagnetic rail discharge resonance
			float RailOut = 0.0f;
			if (Spec.RailHumHz > 0.0f && Spec.RailHumGain > 0.0f)
			{
				const float RfA = Spec.RailHumHz * VarDetune * (1.0f + 1.45f * FMath::Exp(-T * 18.0f));
				const float RfB = Spec.RailHumHz * 2.495f * VarDetune * (1.0f + 0.85f * FMath::Exp(-T * 15.0f));
				RailPhaseA += 2.0f * PI * RfA / float(SampleRate);
				RailPhaseB += 2.0f * PI * RfB / float(SampleRate);
				const float RailEnv = FMath::Min(1.0f, T / 0.003f) * FMath::Exp(-T * 9.5f);
				const float RailOsc = 0.50f * FMath::Sin(RailPhaseA) + 0.50f * FMath::Sin(RailPhaseB + 0.65f * FMath::Sin(RailPhaseA));
				const float RailShear = RailBP.Process(White) * FMath::Exp(-T * 18.0f) * 1.15f;
				RailOut = (WarmSaturate(RailOsc, 1.65f, 0.06f) * RailEnv + RailShear) * Spec.RailHumGain;
			}

			Buf[I] = SubOut + BodyOut + BarkOut + BlastOut + MechOut + RailOut;
		}

		// Heavy post-ignition mechanical bolt / recoil buffer thud
		if (Spec.BoltGain > 0.01f)
		{
			const float JitterDelay = Spec.BoltDelaySec + (VariantIndex == 1 ? 0.003f : (VariantIndex == 2 ? -0.002f : 0.0f));
			AddMechThud(Buf, JitterDelay, 0.048f, 290.0f * VarDetune, 102.0f, Spec.BoltGain, 48.0f, 1.65f);
		}

		// Master dark-sci-fi EQ shaping: gentle low support + subtle upper harshness control + clean ceiling
		FBiquad LowShelf, HarshCut, MasterLP;
		LowShelf.SetLowShelf(165.0f, Spec.LowShelfDb);
		HarshCut.SetPeakEQ(4100.0f, 0.85f, Spec.HarshCutDb);
		MasterLP.SetLowPass(Spec.MasterLPHz, 0.7071f);
		for (float& S : Buf)
		{
			S = MasterLP.Process(HarshCut.Process(LowShelf.Process(S)));
		}

		ApplyBrutalistRoomTail(Buf, Spec.RoomWet, Spec.RoomDecaySec, Spec.RoomDampHz);

		for (float& S : Buf)
		{
			S = WarmSaturate(S, Spec.OutputDrive, 0.04f) * 0.90f;
		}

		FinalizePCM(Buf, Waveforms[static_cast<int32>(TargetSlot)]);
	};

	// --- WEAPON PROFILE 0: AutoRifle (Rifle_1 无天穹) — 3 round-robin variants ---
	{
		FHeavyShotSpec S;
		S.DurationSec = 0.33f;
		S.SubStartHz = 126.0f;
		S.SubEndHz = 45.0f;
		S.SubSweepRate = 32.0f;
		S.SubDecayRate = 19.0f;
		S.SubGain = 0.64f;
		S.BodyCenterHz = 350.0f;
		S.BodyQ = 0.78f;
		S.BodyDecayRate = 21.0f;
		S.BodyGain = 0.74f;
		S.BarkCenterHz = 1150.0f;
		S.BarkQ = 0.66f;
		S.BarkDecayRate = 28.0f;
		S.BarkGain = 0.90f;
		S.BlastStartCutoffHz = 5200.0f;
		S.BlastEndCutoffHz = 680.0f;
		S.BlastSweepRate = 24.0f;
		S.BlastDecayRate = 22.0f;
		S.BlastGain = 0.78f;
		S.MechFreqA = 410.0f;
		S.MechFreqB = 860.0f;
		S.MechGain = 0.26f;
		S.BoltDelaySec = 0.028f;
		S.BoltGain = 0.20f;
		S.MasterLPHz = 5800.0f;
		S.LowShelfDb = 1.6f;
		S.HarshCutDb = -2.0f;
		S.RoomWet = 0.25f;
		S.RoomDecaySec = 0.24f;
		S.RoomDampHz = 1850.0f;
		S.OutputDrive = 1.32f;

		SynthHeavyShot(S, 0, ESanctumSFX::RifleShot);
		SynthHeavyShot(S, 1, ESanctumSFX::AutoRifleVar1);
		SynthHeavyShot(S, 2, ESanctumSFX::AutoRifleVar2);
	}

	// --- WEAPON PROFILE 1: HeavyPistol (MaintPistol / Oasis_Sluice) — 2 variants ---
	{
		FHeavyShotSpec S;
		S.DurationSec = 0.35f;
		S.SubStartHz = 148.0f;
		S.SubEndHz = 52.0f;
		S.SubSweepRate = 36.0f;
		S.SubDecayRate = 20.0f;
		S.SubGain = 0.62f;
		S.BodyCenterHz = 420.0f;
		S.BodyQ = 0.85f;
		S.BodyDecayRate = 22.0f;
		S.BodyGain = 0.76f;
		S.BarkCenterHz = 1380.0f;
		S.BarkQ = 0.70f;
		S.BarkDecayRate = 30.0f;
		S.BarkGain = 0.96f;
		S.BlastStartCutoffHz = 5600.0f;
		S.BlastEndCutoffHz = 780.0f;
		S.BlastSweepRate = 25.0f;
		S.BlastDecayRate = 24.0f;
		S.BlastGain = 0.80f;
		S.MechFreqA = 470.0f;
		S.MechFreqB = 980.0f;
		S.MechGain = 0.30f;
		S.BoltDelaySec = 0.036f;
		S.BoltGain = 0.24f;
		S.MasterLPHz = 6200.0f;
		S.LowShelfDb = 1.4f;
		S.HarshCutDb = -1.6f;
		S.RoomWet = 0.26f;
		S.RoomDecaySec = 0.26f;
		S.RoomDampHz = 2000.0f;
		S.OutputDrive = 1.35f;

		SynthHeavyShot(S, 0, ESanctumSFX::HeavyPistolVar0);
		SynthHeavyShot(S, 1, ESanctumSFX::HeavyPistolVar1);
	}

	// --- WEAPON PROFILE 2: ScatterCannon (Caldera_Fault 错层 / Fifth_Censer 香炉) — 2 variants ---
	{
		FHeavyShotSpec S;
		S.DurationSec = 0.50f;
		S.SubStartHz = 108.0f;
		S.SubEndHz = 34.0f;
		S.SubSweepRate = 22.0f;
		S.SubDecayRate = 12.5f;
		S.SubGain = 0.74f;
		S.BodyCenterHz = 275.0f;
		S.BodyQ = 0.70f;
		S.BodyDecayRate = 13.5f;
		S.BodyGain = 0.88f;
		S.BarkCenterHz = 960.0f;
		S.BarkQ = 0.62f;
		S.BarkDecayRate = 18.0f;
		S.BarkGain = 0.96f;
		S.BlastStartCutoffHz = 4800.0f;
		S.BlastEndCutoffHz = 540.0f;
		S.BlastSweepRate = 16.0f;
		S.BlastDecayRate = 14.5f;
		S.BlastGain = 0.92f;
		S.MechFreqA = 320.0f;
		S.MechFreqB = 640.0f;
		S.MechGain = 0.28f;
		S.BoltDelaySec = 0.052f;
		S.BoltGain = 0.26f;
		S.SecondBoomDelaySec = 0.0055f;
		S.MasterLPHz = 5400.0f;
		S.LowShelfDb = 2.6f;
		S.HarshCutDb = -2.2f;
		S.RoomWet = 0.34f;
		S.RoomDecaySec = 0.40f;
		S.RoomDampHz = 1700.0f;
		S.OutputDrive = 1.45f;

		SynthHeavyShot(S, 0, ESanctumSFX::ScatterCannonVar0);
		SynthHeavyShot(S, 1, ESanctumSFX::ScatterCannonVar1);
	}

	// --- WEAPON PROFILE 3: RailPrecision (Glacier_Lacuna 缺口 / Fifth_Gnomon 晷针) — 2 variants ---
	{
		FHeavyShotSpec S;
		S.DurationSec = 0.54f;
		S.SubStartHz = 158.0f;
		S.SubEndHz = 36.0f;
		S.SubSweepRate = 25.0f;
		S.SubDecayRate = 13.0f;
		S.SubGain = 0.72f;
		S.BodyCenterHz = 370.0f;
		S.BodyQ = 0.80f;
		S.BodyDecayRate = 15.0f;
		S.BodyGain = 0.74f;
		S.BarkCenterHz = 1320.0f;
		S.BarkQ = 0.68f;
		S.BarkDecayRate = 21.0f;
		S.BarkGain = 0.94f;
		S.BlastStartCutoffHz = 6000.0f;
		S.BlastEndCutoffHz = 740.0f;
		S.BlastSweepRate = 18.0f;
		S.BlastDecayRate = 16.5f;
		S.BlastGain = 0.80f;
		S.MechFreqA = 440.0f;
		S.MechFreqB = 920.0f;
		S.MechGain = 0.26f;
		S.BoltDelaySec = 0.046f;
		S.BoltGain = 0.22f;
		S.RailHumHz = 146.83f; // D3 magnetic rail harmonic core
		S.RailHumGain = 0.52f;
		S.MasterLPHz = 6400.0f;
		S.LowShelfDb = 2.2f;
		S.HarshCutDb = -1.6f;
		S.RoomWet = 0.35f;
		S.RoomDecaySec = 0.44f;
		S.RoomDampHz = 2000.0f;
		S.OutputDrive = 1.40f;

		SynthHeavyShot(S, 0, ESanctumSFX::RailPrecisionVar0);
		SynthHeavyShot(S, 1, ESanctumSFX::RailPrecisionVar1);
	}

	// --- WEAPON PROFILE 4: BurstCarbine (Meridian_Spoke 辐条 / Fifth_Echo 回声框) — 2 variants ---
	{
		FHeavyShotSpec S;
		S.DurationSec = 0.36f;
		S.SubStartHz = 118.0f;
		S.SubEndHz = 42.0f;
		S.SubSweepRate = 28.0f;
		S.SubDecayRate = 17.5f;
		S.SubGain = 0.66f;
		S.BodyCenterHz = 330.0f;
		S.BodyQ = 0.84f;
		S.BodyDecayRate = 19.0f;
		S.BodyGain = 0.80f;
		S.BarkCenterHz = 1080.0f;
		S.BarkQ = 0.68f;
		S.BarkDecayRate = 25.0f;
		S.BarkGain = 0.90f;
		S.BlastStartCutoffHz = 5000.0f;
		S.BlastEndCutoffHz = 640.0f;
		S.BlastSweepRate = 22.0f;
		S.BlastDecayRate = 20.0f;
		S.BlastGain = 0.78f;
		S.MechFreqA = 375.0f;
		S.MechFreqB = 780.0f;
		S.MechGain = 0.26f;
		S.BoltDelaySec = 0.030f;
		S.BoltGain = 0.20f;
		S.SecondBoomDelaySec = 0.004f;
		S.RailHumHz = 110.0f; // A2 magnetic chamber resonance
		S.RailHumGain = 0.28f;
		S.MasterLPHz = 5600.0f;
		S.LowShelfDb = 2.0f;
		S.HarshCutDb = -2.0f;
		S.RoomWet = 0.28f;
		S.RoomDecaySec = 0.28f;
		S.RoomDampHz = 1800.0f;
		S.OutputDrive = 1.35f;

		SynthHeavyShot(S, 0, ESanctumSFX::BurstCarbineVar0);
		SynthHeavyShot(S, 1, ESanctumSFX::BurstCarbineVar1);
	}

	// --- WEAPON PROFILE 5: CrescentPlasma (Fifth_Vesper 夕祷) — 3 variants ---
	// Dark void-energy crescent wave: tight D-Dorian sub-thump + swirling FM plasma ribbon + mid air shear
	for (int32 V = 0; V < 3; ++V)
	{
		const ESanctumSFX Slot = (V == 0) ? ESanctumSFX::CrescentPlasmaVar0
			: (V == 1 ? ESanctumSFX::CrescentPlasmaVar1 : ESanctumSFX::CrescentPlasmaVar2);
		FRandomStream LocalRng(0x9C441023 + V * 4127);
		auto LocalWhite = [&]() -> float { return LocalRng.FRandRange(-1.0f, 1.0f); };
		const float Detune = 1.0f + (V == 1 ? 0.028f : (V == 2 ? -0.025f : 0.0f));

		TArray<float> Buf = MakeFloatBuffer(0.30f);
		FBiquad ShearBP, PlasmaLP, LowShelf, MasterLP;
		ShearBP.SetBandPass(1150.0f * Detune, 0.80f);
		PlasmaLP.SetLowPass(3200.0f, 0.90f);
		LowShelf.SetLowShelf(165.0f, 1.8f);
		MasterLP.SetLowPass(5400.0f, 0.7071f);

		float SubPh = 0.0f;
		float CarPh = 0.0f;
		float ModPh = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Attack = FMath::Min(1.0f, T / 0.0018f);
			if ((I & 15) == 0)
			{
				const float Cut = 580.0f + 2800.0f * FMath::Exp(-T * 20.0f);
				PlasmaLP.SetLowPass(Cut * Detune, 1.0f);
			}

			// Tight D-Dorian resonant magnetic core pulse
			const float SubF = (56.0f + 118.0f * FMath::Exp(-T * 28.0f)) * Detune;
			SubPh += 2.0f * PI * SubF / float(SampleRate);
			const float Sub = WarmSaturate(FMath::Sin(SubPh) + 0.34f * FMath::Sin(SubPh * 2.0f), 1.75f, 0.12f)
				* Attack * FMath::Exp(-T * 17.5f) * 0.62f;

			// Warm swirling FM crescent ribbon (rich mid harmonics)
			const float CarF = (220.0f + 260.0f * FMath::Exp(-T * 18.0f)) * Detune;
			const float ModF = 330.0f * Detune;
			CarPh += 2.0f * PI * CarF / float(SampleRate);
			ModPh += 2.0f * PI * ModF / float(SampleRate);
			const float ModIndex = 1.65f * FMath::Exp(-T * 15.0f);
			const float RibbonRaw = FMath::Sin(CarPh + ModIndex * FMath::Sin(ModPh))
				+ 0.35f * FMath::Sin(CarPh * 1.5f);
			const float Ribbon = PlasmaLP.Process(WarmSaturate(RibbonRaw, 1.55f, 0.05f))
				* Attack * FMath::Exp(-T * 14.5f) * 0.66f;

			// Focused air-shear plasma whoosh
			const float Shear = WarmSaturate(ShearBP.Process(LocalWhite()) * 2.2f, 1.5f, 0.04f)
				* Attack * FMath::Exp(-T * 21.0f) * 0.78f;

			Buf[I] = Sub + Ribbon + Shear;
		}
		AddMechThud(Buf, 0.0f, 0.030f, 380.0f * Detune, 140.0f, 0.24f, 54.0f, 1.55f);

		for (float& S : Buf)
		{
			S = MasterLP.Process(LowShelf.Process(S));
		}
		ApplyBrutalistRoomTail(Buf, 0.25f, 0.25f, 1800.0f);
		for (float& S : Buf)
		{
			S = WarmSaturate(S, 1.28f, 0.04f) * 0.88f;
		}
		FinalizePCM(Buf, Waveforms[static_cast<int32>(Slot)]);
	}

	// 2. RifleReloadStart (~0.32s): heavy magnetic cell release clunk + steel slide + pneumatic vent
	{
		TArray<float> Buf = MakeFloatBuffer(0.32f);
		FBiquad SlideBP, LatchBP, VentLP;
		SlideBP.SetBandPass(1350.0f, 1.25f);
		LatchBP.SetBandPass(2100.0f, 1.8f);
		VentLP.SetLowPass(2400.0f, 0.7071f);

		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float N = NextWhite();
			float Latch = 0.0f;
			if (T < 0.030f)
			{
				Latch = LatchBP.Process(N) * FMath::Exp(-T * 85.0f) * 0.65f;
			}
			float Slide = 0.0f;
			if (T >= 0.032f && T <= 0.155f)
			{
				const float U = (T - 0.032f) / 0.123f;
				Slide = SlideBP.Process(N) * FMath::Sin(U * PI) * 0.62f;
			}
			float Vent = 0.0f;
			if (T >= 0.105f)
			{
				const float Tv = T - 0.105f;
				Vent = VentLP.Process(N) * FMath::Min(1.0f, Tv / 0.014f) * FMath::Exp(-Tv * 14.0f) * 0.30f;
			}
			Buf[I] = Latch + Slide + Vent;
		}
		AddMechThud(Buf, 0.00f, 0.055f, 360.0f, 125.0f, 0.56f, 46.0f, 1.75f);
		AddMechThud(Buf, 0.088f, 0.070f, 235.0f, 84.0f, 0.48f, 36.0f, 1.85f);
		ApplyBrutalistRoomTail(Buf, 0.18f, 0.18f, 1700.0f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::RifleReloadStart)]);
	}

	// 3. RifleReloadDone (~0.38s): weighty mag seat + steel bolt rack slam + warm D4 magnetic lock hum
	{
		TArray<float> Buf = MakeFloatBuffer(0.38f);
		FBiquad RackBP, SnapBP;
		RackBP.SetBandPass(1450.0f, 1.25f);
		SnapBP.SetBandPass(2250.0f, 1.6f);

		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float N = NextWhite();
			if (T >= 0.095f && T <= 0.185f)
			{
				const float U = (T - 0.095f) / 0.09f;
				Buf[I] += RackBP.Process(N) * FMath::Sin(U * PI) * 0.68f;
			}
			if (T >= 0.115f && T <= 0.155f)
			{
				const float Ts = T - 0.115f;
				Buf[I] += SnapBP.Process(N) * FMath::Exp(-Ts * 90.0f) * 0.65f;
			}
		}
		AddMechThud(Buf, 0.00f, 0.065f, 260.0f, 86.0f, 0.56f, 38.0f, 1.85f);
		AddMechThud(Buf, 0.115f, 0.068f, 440.0f, 145.0f, 0.62f, 44.0f, 1.95f);
		AddChime(Buf, 0.135f, 0.22f, 293.66f, 0.22f, 16.0f, 2.0f, 0.08f);
		FBiquad LP;
		LP.SetLowPass(4800.0f, 0.7071f);
		ApplyBiquad(Buf, LP);
		ApplyBrutalistRoomTail(Buf, 0.20f, 0.20f, 1800.0f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::RifleReloadDone)]);
	}

	// 4. HitMarker (~0.085s): crisp-yet-weighty tactile impact confirm (cuts through gunfire without shrillness)
	{
		TArray<float> Buf = MakeFloatBuffer(0.085f);
		FBiquad TickBP;
		TickBP.SetBandPass(1650.0f, 1.5f);
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			Buf[I] = TickBP.Process(NextWhite()) * FMath::Exp(-T * 95.0f) * 0.70f;
		}
		AddMechThud(Buf, 0.0f, 0.036f, 320.0f, 130.0f, 0.42f, 65.0f, 1.6f);
		AddChime(Buf, 0.0f, 0.062f, 783.99f, 0.30f, 52.0f, 1.5f, 0.10f);
		AddChime(Buf, 0.002f, 0.048f, 1174.66f, 0.20f, 68.0f, 2.0f, 0.06f);
		FBiquad LP;
		LP.SetLowPass(4200.0f, 0.7071f);
		ApplyBiquad(Buf, LP);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::HitMarker)]);
	}

	// 5. KeyPickup (~1.05s): warm sacred cathedral bell chord (D3-D4-A4-D5-E5)
	{
		TArray<float> Buf = MakeFloatBuffer(1.05f);
		AddChime(Buf, 0.00f, 1.00f, 146.83f, 0.34f, 3.0f, 2.0f, 0.18f);
		AddChime(Buf, 0.01f, 0.96f, 293.66f, 0.36f, 3.6f, 2.0f, 0.24f);
		AddChime(Buf, 0.04f, 0.92f, 440.00f, 0.28f, 4.0f, 2.0f, 0.20f);
		AddChime(Buf, 0.08f, 0.88f, 587.33f, 0.24f, 4.5f, 3.0f, 0.14f);
		AddChime(Buf, 0.12f, 0.82f, 659.25f, 0.16f, 5.2f, 2.0f, 0.12f);
		FBiquad LP;
		LP.SetLowPass(3800.0f, 0.7071f);
		ApplyBiquad(Buf, LP);
		ApplyBrutalistRoomTail(Buf, 0.34f, 0.55f, 1800.0f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::KeyPickup)]);
	}

	// 6. CubeCharge (~0.60s): deep monolithic harmonic energy swell
	{
		TArray<float> Buf = MakeFloatBuffer(0.60f);
		FBiquad SwellLP;
		SwellLP.SetLowPass(420.0f, 1.2f);
		float Phase1 = 0.0f, Phase2 = 0.0f, SubPh = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Alpha = T / 0.60f;
			if ((I & 31) == 0)
			{
				SwellLP.SetLowPass(320.0f + 1600.0f * Alpha * Alpha, 1.35f);
			}
			const float Freq = FMath::Lerp(146.83f, 293.66f, Alpha * Alpha);
			Phase1 += 2.0f * PI * Freq / float(SampleRate);
			Phase2 += 2.0f * PI * (Freq * 1.498f) / float(SampleRate);
			SubPh += 2.0f * PI * 73.42f / float(SampleRate);
			const float Env = FMath::Sin(Alpha * PI) * (0.30f + 0.70f * Alpha);
			const float Osc = 0.50f * FMath::Sin(SubPh) + 0.45f * FMath::Sin(Phase1) + 0.30f * FMath::Sin(Phase2)
				+ 0.18f * FMath::Sin(Phase1 * 2.0f) + 0.10f * NextWhite();
			Buf[I] = SwellLP.Process(WarmSaturate(Osc, 1.65f, 0.08f)) * Env * 0.62f;
		}
		ApplyBrutalistRoomTail(Buf, 0.30f, 0.35f, 1400.0f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::CubeCharge)]);
	}

	// 7. CubeFire (~0.34s): resonant monolith energy lance pulse
	{
		TArray<float> Buf = MakeFloatBuffer(0.34f);
		FBiquad BurstLP;
		BurstLP.SetLowPass(2200.0f, 0.9f);
		float Phase = 0.0f, SubPh = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			if ((I & 15) == 0)
			{
				BurstLP.SetLowPass(340.0f + 1900.0f * FMath::Exp(-T * 16.0f), 0.95f);
			}
			const float SubF = 54.0f + 120.0f * FMath::Exp(-T * 20.0f);
			const float Freq = 146.83f + 340.0f * FMath::Exp(-T * 16.0f);
			SubPh += 2.0f * PI * SubF / float(SampleRate);
			Phase += 2.0f * PI * Freq / float(SampleRate);
			const float Attack = FMath::Min(1.0f, T / 0.002f);
			const float Sub = WarmSaturate(FMath::Sin(SubPh), 2.0f, 0.12f) * Attack * FMath::Exp(-T * 11.5f) * 0.62f;
			const float Tone = WarmSaturate(FMath::Sin(Phase) + 0.32f * FMath::Sin(Phase * 2.0f), 1.6f, 0.05f)
				* Attack * FMath::Exp(-T * 12.5f) * 0.50f;
			const float Noise = BurstLP.Process(NextWhite()) * Attack * FMath::Exp(-T * 17.0f) * 0.42f;
			Buf[I] = Sub + Tone + Noise;
		}
		AddChime(Buf, 0.0f, 0.22f, 440.0f, 0.18f, 18.0f, 2.0f, 0.16f);
		ApplyBrutalistRoomTail(Buf, 0.30f, 0.30f, 1450.0f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::CubeFire)]);
	}

	// 8. CubeShatter (~0.62s): heavy stone/crystalline implosion + dark glass shards
	{
		TArray<float> Buf = MakeFloatBuffer(0.62f);
		FBiquad CrunchBP, DebrisLP;
		CrunchBP.SetBandPass(760.0f, 0.85f);
		DebrisLP.SetLowPass(2600.0f, 0.7071f);
		float SubPh = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float SubF = 36.0f + 98.0f * FMath::Exp(-T * 16.0f);
			SubPh += 2.0f * PI * SubF / float(SampleRate);
			const float N = NextWhite();
			const float Attack = FMath::Min(1.0f, T / 0.0025f);
			const float Sub = WarmSaturate(FMath::Sin(SubPh), 2.1f, 0.14f) * Attack * FMath::Exp(-T * 9.0f) * 0.68f;
			const float Crunch = CrunchBP.Process(N) * Attack * FMath::Exp(-T * 13.0f) * 0.72f;
			const float Sparkle = DebrisLP.Process(N) * FMath::Exp(-T * 18.0f) * 0.28f;
			Buf[I] = Sub + Crunch + Sparkle;
		}
		AddChime(Buf, 0.00f, 0.45f, 523.25f, 0.26f, 8.5f, 2.71f, 0.32f);
		AddChime(Buf, 0.025f, 0.42f, 783.99f, 0.22f, 10.0f, 1.41f, 0.26f);
		AddChime(Buf, 0.055f, 0.38f, 392.00f, 0.26f, 9.0f, 2.0f, 0.20f);
		FBiquad LP;
		LP.SetLowPass(3800.0f, 0.7071f);
		ApplyBiquad(Buf, LP);
		ApplyBrutalistRoomTail(Buf, 0.34f, 0.44f, 1500.0f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::CubeShatter)]);
	}

	// 9. RingWarn (~0.75s): deep ominous brutalist brass/sub horn (D2 + A2 + D3)
	{
		TArray<float> Buf = MakeFloatBuffer(0.75f);
		FBiquad HornLP;
		HornLP.SetLowPass(680.0f, 1.15f);
		float P1 = 0.0f, P2 = 0.0f, P3 = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Alpha = T / 0.75f;
			P1 += 2.0f * PI * 73.42f / float(SampleRate);
			P2 += 2.0f * PI * 110.0f / float(SampleRate);
			P3 += 2.0f * PI * (146.83f + 24.0f * Alpha) / float(SampleRate);
			const float Pulse = 0.68f + 0.32f * FMath::Sin(T * 24.0f);
			const float Env = FMath::Sin(Alpha * PI) * Pulse;
			const float Raw = 0.56f * FMath::Sin(P1) + 0.34f * FMath::Sin(P2) + 0.26f * FMath::Sin(P3)
				+ 0.14f * FMath::Sin(P1 * 3.0f);
			Buf[I] = HornLP.Process(WarmSaturate(Raw, 2.0f, 0.12f)) * Env * 0.85f;
		}
		ApplyBrutalistRoomTail(Buf, 0.32f, 0.42f, 1100.0f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::RingWarn)]);
	}

	// 10. RingDetonate (~0.78s): concrete-shaking pressure shockwave + dark metallic monolith groan
	{
		TArray<float> Buf = MakeFloatBuffer(0.78f);
		FBiquad CrackBP, RumbleLP;
		CrackBP.SetBandPass(520.0f, 0.75f);
		RumbleLP.SetLowPass(420.0f, 0.80f);
		float Phase = 0.0f, Sub2 = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Attack = FMath::Min(1.0f, T / 0.002f);
			const float Freq = 29.0f + 78.0f * FMath::Exp(-T * 13.0f);
			Phase += 2.0f * PI * Freq / float(SampleRate);
			Sub2 += 2.0f * PI * (Freq * 1.5f) / float(SampleRate);
			const float N = NextWhite();
			const float Boom = WarmSaturate(FMath::Sin(Phase) + 0.35f * FMath::Sin(Sub2), 2.35f, 0.16f)
				* Attack * FMath::Exp(-T * 5.2f) * 0.90f;
			const float Shock = WarmSaturate(CrackBP.Process(N) * 2.4f, 1.9f, 0.08f)
				* Attack * FMath::Exp(-T * 17.0f) * 0.68f;
			const float Rumble = RumbleLP.Process(N) * Attack * FMath::Exp(-T * 6.2f) * 0.75f;
			Buf[I] = Boom + Shock + Rumble;
		}
		AddChime(Buf, 0.0f, 0.56f, 110.0f, 0.24f, 5.8f, 1.5f, 0.35f);
		ApplyBrutalistRoomTail(Buf, 0.36f, 0.52f, 1050.0f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::RingDetonate)]);
	}

	// 11. DroneCharge (~0.45s): industrial servo/capacitor spool-up through rising resonant filter
	{
		TArray<float> Buf = MakeFloatBuffer(0.45f);
		FBiquad ResBP;
		ResBP.SetBandPass(240.0f, 2.2f);
		float Ph1 = 0.0f, Ph2 = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Alpha = T / 0.45f;
			if ((I & 31) == 0)
			{
				ResBP.SetBandPass(FMath::Lerp(220.0f, 920.0f, Alpha * Alpha), 2.1f);
			}
			const float F1 = FMath::Lerp(155.0f, 480.0f, Alpha * Alpha);
			Ph1 += 2.0f * PI * F1 / float(SampleRate);
			Ph2 += 2.0f * PI * (F1 * 1.015f) / float(SampleRate);
			const float SawLike = FMath::Sin(Ph1) + 0.5f * FMath::Sin(Ph2 * 2.0f) + 0.28f * FMath::Sin(Ph1 * 3.0f);
			const float Env = FMath::Sin(Alpha * PI) * (0.35f + 0.65f * Alpha);
			const float Pulse = 0.80f + 0.20f * FMath::Sin(T * 58.0f);
			Buf[I] = (ResBP.Process(WarmSaturate(SawLike, 1.8f, 0.10f) + 0.20f * NextWhite()) * 1.4f
				+ 0.25f * FMath::Sin(Ph1)) * Env * Pulse * 0.56f;
		}
		ApplyBrutalistRoomTail(Buf, 0.22f, 0.26f, 1300.0f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::DroneCharge)]);
	}

	// 12. DroneFire (~0.26s): dark weighty electromagnetic plasma bolt (stays heavy even pitched up to 1.6x)
	{
		TArray<float> Buf = MakeFloatBuffer(0.26f);
		FBiquad SnapLP, BodyBP, BiteBP;
		SnapLP.SetLowPass(3400.0f, 0.85f);
		BodyBP.SetBandPass(340.0f, 0.85f);
		BiteBP.SetBandPass(1150.0f, 0.80f);
		float SubPh = 0.0f, ZapPh = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			if ((I & 15) == 0)
			{
				SnapLP.SetLowPass(480.0f + 2900.0f * FMath::Exp(-T * 22.0f), 0.85f);
			}
			const float Attack = FMath::Min(1.0f, T / 0.0012f);
			const float SubF = 52.0f + 98.0f * FMath::Exp(-T * 28.0f);
			const float ZapF = 110.0f + 310.0f * FMath::Exp(-T * 22.0f);
			SubPh += 2.0f * PI * SubF / float(SampleRate);
			ZapPh += 2.0f * PI * ZapF / float(SampleRate);

			const float N = NextWhite();
			const float Sub = WarmSaturate(FMath::Sin(SubPh) + 0.30f * FMath::Sin(SubPh * 2.0f), 1.75f, 0.12f)
				* Attack * FMath::Exp(-T * 19.0f) * 0.56f;
			const float Bolt = WarmSaturate(FMath::Sin(ZapPh) + 0.38f * FMath::Sin(ZapPh * 2.0f), 1.65f, 0.06f)
				* Attack * FMath::Exp(-T * 18.0f) * 0.52f;
			const float Body = BodyBP.Process(N) * Attack * FMath::Exp(-T * 19.0f) * 0.65f;
			const float Bite = BiteBP.Process(N) * Attack * FMath::Exp(-T * 25.0f) * 0.68f;
			const float Arc = SnapLP.Process(N) * Attack * FMath::Exp(-T * 24.0f) * 0.52f;
			Buf[I] = Sub + Bolt + Body + Bite + Arc;
		}
		FBiquad LP;
		LP.SetLowPass(4800.0f, 0.7071f);
		ApplyBiquad(Buf, LP);
		ApplyBrutalistRoomTail(Buf, 0.22f, 0.22f, 1650.0f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::DroneFire)]);
	}

	// 13. DroneDestroy (~0.90s): heavy mechanical explosion + descending turbine + metallic shrapnel
	{
		TArray<float> Buf = MakeFloatBuffer(0.90f);
		FBiquad BlastBP, RumbleLP;
		BlastBP.SetBandPass(540.0f, 0.75f);
		RumbleLP.SetLowPass(380.0f, 0.75f);
		float SubPhase = 0.0f;
		float TurbinePhase = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Attack = FMath::Min(1.0f, T / 0.002f);
			const float SubFreq = 32.0f + 92.0f * FMath::Exp(-T * 15.0f);
			SubPhase += 2.0f * PI * SubFreq / float(SampleRate);
			const float TurbFreq = 72.0f + 320.0f * FMath::Exp(-T * 3.8f);
			TurbinePhase += 2.0f * PI * TurbFreq / float(SampleRate);
			const float N = NextWhite();
			const float Boom = WarmSaturate(FMath::Sin(SubPhase) + 0.34f * FMath::Sin(SubPhase * 2.0f), 2.3f, 0.16f)
				* Attack * FMath::Exp(-T * 5.8f) * 0.85f;
			const float Blast = WarmSaturate(BlastBP.Process(N) * 2.2f, 1.85f, 0.08f)
				* Attack * FMath::Exp(-T * 11.0f) * 0.68f;
			const float Rumble = RumbleLP.Process(N) * Attack * FMath::Exp(-T * 5.2f) * 0.70f;
			const float Turb = WarmSaturate(FMath::Sin(TurbinePhase) + 0.35f * FMath::Sin(TurbinePhase * 2.03f), 1.5f, 0.0f)
				* FMath::Exp(-T * 4.2f) * 0.24f;
			Buf[I] = Boom + Blast + Rumble + Turb;
		}
		// Dark metallic hull debris knocks
		AddMechThud(Buf, 0.09f, 0.06f, 440.0f, 195.0f, 0.22f, 38.0f, 1.6f);
		AddMechThud(Buf, 0.19f, 0.05f, 330.0f, 150.0f, 0.18f, 36.0f, 1.6f);
		ApplyBrutalistRoomTail(Buf, 0.34f, 0.50f, 1150.0f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::DroneDestroy)]);
	}

	// 14. PlayerHurt (~0.30s): visceral muted armor thump + chest pressure dip
	{
		TArray<float> Buf = MakeFloatBuffer(0.30f);
		FBiquad ArmorBP, LowLP;
		ArmorBP.SetBandPass(460.0f, 0.95f);
		LowLP.SetLowPass(320.0f, 0.7071f);
		float Phase = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Attack = FMath::Min(1.0f, T / 0.002f);
			const float Freq = 38.0f + 86.0f * FMath::Exp(-T * 22.0f);
			Phase += 2.0f * PI * Freq / float(SampleRate);
			const float N = NextWhite();
			const float Thump = WarmSaturate(FMath::Sin(Phase) + 0.32f * FMath::Sin(Phase * 2.0f), 2.2f, 0.15f)
				* Attack * FMath::Exp(-T * 12.0f) * 0.85f;
			const float Crunch = ArmorBP.Process(N) * Attack * FMath::Exp(-T * 26.0f) * 0.62f;
			const float SubNoise = LowLP.Process(N) * Attack * FMath::Exp(-T * 14.0f) * 0.45f;
			Buf[I] = Thump + Crunch + SubNoise;
		}
		FBiquad LP;
		LP.SetLowPass(2200.0f, 0.7071f);
		ApplyBiquad(Buf, LP);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::PlayerHurt)]);
	}

	// 15. RelicPickup (~0.68s): warm refined D Dorian harmonic arpeggio (D4-F4-A4-D5; stays velvety even at 1.38x pitch)
	{
		TArray<float> Buf = MakeFloatBuffer(0.68f);
		AddChime(Buf, 0.00f, 0.56f, 293.66f, 0.34f, 5.5f, 2.0f, 0.14f);
		AddChime(Buf, 0.055f, 0.54f, 349.23f, 0.30f, 5.5f, 2.0f, 0.12f);
		AddChime(Buf, 0.11f, 0.52f, 440.00f, 0.30f, 5.2f, 2.0f, 0.12f);
		AddChime(Buf, 0.165f, 0.48f, 587.33f, 0.24f, 5.0f, 2.0f, 0.10f);
		FBiquad LP;
		LP.SetLowPass(3400.0f, 0.7071f);
		ApplyBiquad(Buf, LP);
		ApplyBrutalistRoomTail(Buf, 0.24f, 0.36f, 1650.0f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::RelicPickup)]);
	}

	// 16. SilverTreeHeal (~0.95s): warm luminous D Dorian choir-bell swell (D3-D4-F4-A4-C5)
	{
		TArray<float> Buf = MakeFloatBuffer(0.95f);
		AddChime(Buf, 0.00f, 0.90f, 146.83f, 0.26f, 2.8f, 2.0f, 0.08f);
		AddChime(Buf, 0.02f, 0.88f, 293.66f, 0.28f, 3.2f, 2.0f, 0.08f);
		AddChime(Buf, 0.07f, 0.84f, 349.23f, 0.24f, 3.4f, 2.0f, 0.06f);
		AddChime(Buf, 0.12f, 0.80f, 440.00f, 0.25f, 3.6f, 2.0f, 0.06f);
		AddChime(Buf, 0.18f, 0.74f, 523.25f, 0.18f, 3.9f, 2.0f, 0.05f);
		FBiquad LP;
		LP.SetLowPass(3200.0f, 0.7071f);
		ApplyBiquad(Buf, LP);
		ApplyBrutalistRoomTail(Buf, 0.34f, 0.55f, 1750.0f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::SilverTreeHeal)]);
	}

	// 17. DoorUnlock (~1.40s): monumental concrete/stone rumble + heavy lock clunk + cathedral D2 gong
	{
		TArray<float> Buf = MakeFloatBuffer(1.40f);
		FBiquad StoneLP, GrindBP;
		StoneLP.SetLowPass(190.0f, 0.85f);
		GrindBP.SetBandPass(135.0f, 1.4f);
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float N = NextWhite();
			const float Env = FMath::Sin(FMath::Min(1.0f, T / 0.16f) * PI * 0.5f) * FMath::Exp(-T * 2.1f);
			Buf[I] += (StoneLP.Process(N) * 0.95f + GrindBP.Process(N) * 0.55f) * Env;
		}
		AddMechThud(Buf, 0.01f, 0.14f, 125.0f, 44.0f, 0.55f, 16.0f, 2.1f);
		AddChime(Buf, 0.03f, 1.32f, 73.42f, 0.52f, 2.0f, 1.5f, 0.26f);
		AddChime(Buf, 0.05f, 1.26f, 110.00f, 0.36f, 2.4f, 2.0f, 0.18f);
		AddChime(Buf, 0.08f, 1.18f, 293.66f, 0.26f, 3.0f, 2.0f, 0.14f);
		ApplyBrutalistRoomTail(Buf, 0.40f, 0.68f, 1300.0f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::DoorUnlock)]);
	}

	// 18. Victory (~1.65s): grand cathedral D Dorian fifth chord with deep hall bloom
	{
		TArray<float> Buf = MakeFloatBuffer(1.65f);
		AddChime(Buf, 0.00f, 1.58f, 146.83f, 0.42f, 1.7f, 2.0f, 0.14f);
		AddChime(Buf, 0.04f, 1.54f, 220.00f, 0.34f, 1.9f, 2.0f, 0.12f);
		AddChime(Buf, 0.08f, 1.48f, 293.66f, 0.30f, 2.1f, 2.0f, 0.10f);
		AddChime(Buf, 0.13f, 1.40f, 440.00f, 0.24f, 2.3f, 2.0f, 0.08f);
		AddChime(Buf, 0.19f, 1.32f, 659.25f, 0.18f, 2.6f, 2.0f, 0.06f);
		FBiquad LP;
		LP.SetLowPass(3600.0f, 0.7071f);
		ApplyBiquad(Buf, LP);
		ApplyBrutalistRoomTail(Buf, 0.42f, 0.75f, 1650.0f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::Victory)]);
	}

	// 19. DroneLock (~0.34s): dark industrial radar-lock doublet (no shrill high beep)
	{
		TArray<float> Buf = MakeFloatBuffer(0.34f);
		AddMechThud(Buf, 0.00f, 0.03f, 240.0f, 120.0f, 0.24f, 60.0f, 1.5f);
		AddChime(Buf, 0.00f, 0.11f, 392.0f, 0.36f, 28.0f, 1.51f, 0.30f);
		AddMechThud(Buf, 0.11f, 0.03f, 300.0f, 150.0f, 0.24f, 60.0f, 1.5f);
		AddChime(Buf, 0.11f, 0.20f, 587.33f, 0.38f, 22.0f, 1.51f, 0.22f);
		FBiquad LP;
		LP.SetLowPass(3000.0f, 0.7071f);
		ApplyBiquad(Buf, LP);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::DroneLock)]);
	}

	// 20. DroneImpact (~0.26s): heavy metallic hull impact with damped low-mid modal steel rings
	{
		TArray<float> Buf = MakeFloatBuffer(0.26f);
		FBiquad HullBP;
		HullBP.SetBandPass(580.0f, 1.2f);
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Cycles = 72.0f * T + 2.6f * (1.0f - FMath::Exp(-48.0f * T));
			const float Sub = WarmSaturate(FMath::Sin(2.0f * PI * Cycles), 2.1f, 0.14f) * FMath::Exp(-22.0f * T) * 0.76f;
			const float Impact = HullBP.Process(NextWhite()) * FMath::Exp(-34.0f * T) * 0.65f;
			Buf[I] = Sub + Impact;
		}
		AddMechThud(Buf, 0.0f, 0.045f, 190.0f, 75.0f, 0.50f, 40.0f, 1.9f);
		AddChime(Buf, 0.002f, 0.20f, 440.0f, 0.26f, 20.0f, 2.73f, 0.85f);
		AddChime(Buf, 0.004f, 0.16f, 820.0f, 0.20f, 28.0f, 1.63f, 0.65f);
		FBiquad LP;
		LP.SetLowPass(3200.0f, 0.7071f);
		ApplyBiquad(Buf, LP);
		ApplyBrutalistRoomTail(Buf, 0.22f, 0.24f, 1250.0f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::DroneImpact)]);
	}

	// 21. DroneStall (~0.80s): heavy rotor spin-down with sputtering electrical arc (filtered, no raw static)
	{
		TArray<float> Buf = MakeFloatBuffer(0.80f);
		FBiquad ArcBP;
		ArcBP.SetBandPass(1150.0f, 1.25f);
		float Phase = 0.0f;
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			Phase += 2.0f * PI * (52.0f + 315.0f * FMath::Exp(-T * 4.6f)) / float(SampleRate);
			const float Gate = 0.42f + 0.58f * FMath::Max(0.0f, FMath::Sin(Phase * 0.11f));
			const float Rotor = WarmSaturate(FMath::Sin(Phase) + 0.45f * FMath::Sin(Phase * 2.04f), 1.75f, 0.10f);
			const float Arc = ArcBP.Process(NextWhite()) * FMath::Exp(-T * 20.0f) * 0.72f;
			Buf[I] = 0.54f * Rotor * Gate * FMath::Exp(-T * 3.6f) + Arc;
		}
		ApplyBrutalistRoomTail(Buf, 0.22f, 0.30f, 1200.0f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::DroneStall)]);
	}

	// 22. BulletImpact (~0.22s): heavy 3D surface strike (concrete/metal thud + slag grit + dark bounce)
	{
		TArray<float> Buf = MakeFloatBuffer(0.22f);
		FBiquad GritBP, TailLP;
		GritBP.SetBandPass(740.0f, 0.90f);
		TailLP.SetLowPass(1500.0f, 0.75f);
		for (int32 I = 0; I < Buf.Num(); ++I)
		{
			const float T = float(I) / float(SampleRate);
			const float Attack = FMath::Min(1.0f, T / 0.0012f);
			const float N = NextWhite();
			const float Grit = WarmSaturate(GritBP.Process(N) * 2.2f, 1.8f, 0.08f) * Attack * FMath::Exp(-T * 34.0f) * 0.65f;
			const float Dust = TailLP.Process(N) * Attack * FMath::Exp(-T * 18.0f) * 0.35f;
			Buf[I] = Grit + Dust;
		}
		AddMechThud(Buf, 0.0f, 0.065f, 165.0f, 52.0f, 0.66f, 34.0f, 2.0f);
		ApplyBrutalistRoomTail(Buf, 0.24f, 0.20f, 1150.0f);
		FinalizePCM(Buf, Waveforms[static_cast<int32>(ESanctumSFX::BulletImpact)]);
	}
}
