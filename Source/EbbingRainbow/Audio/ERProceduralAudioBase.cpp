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
	struct FCachedWaveforms
	{
		int32 Version = 0;
		TSharedPtr<const TArray<TArray<int16>>> Waveforms;
	};

	/** 进程级 PCM 波形缓存：避免每次切图/PIE 重载在主线程重复合成数十万采样点。 */
	TMap<FName, FCachedWaveforms>& GetSharedWaveformCache()
	{
		static TMap<FName, FCachedWaveforms> Cache;
		return Cache;
	}
}

void UERProceduralAudioSubsystemBase::FBiquad::SetLowPass(float CutoffHz, float Q)
{
	const float Fc = FMath::Clamp(CutoffHz, 15.0f, SampleRate * 0.45f);
	const float SafeQ = FMath::Clamp(Q, 0.15f, 18.0f);
	const float W0 = 2.0f * PI * Fc / float(SampleRate);
	const float CosW0 = FMath::Cos(W0);
	const float Alpha = FMath::Sin(W0) / (2.0f * SafeQ);
	const float InvA0 = 1.0f / (1.0f + Alpha);
	B0 = ((1.0f - CosW0) * 0.5f) * InvA0;
	B1 = (1.0f - CosW0) * InvA0;
	B2 = B0;
	A1 = (-2.0f * CosW0) * InvA0;
	A2 = (1.0f - Alpha) * InvA0;
}

void UERProceduralAudioSubsystemBase::FBiquad::SetHighPass(float CutoffHz, float Q)
{
	const float Fc = FMath::Clamp(CutoffHz, 15.0f, SampleRate * 0.45f);
	const float SafeQ = FMath::Clamp(Q, 0.15f, 18.0f);
	const float W0 = 2.0f * PI * Fc / float(SampleRate);
	const float CosW0 = FMath::Cos(W0);
	const float Alpha = FMath::Sin(W0) / (2.0f * SafeQ);
	const float InvA0 = 1.0f / (1.0f + Alpha);
	B0 = ((1.0f + CosW0) * 0.5f) * InvA0;
	B1 = (-(1.0f + CosW0)) * InvA0;
	B2 = B0;
	A1 = (-2.0f * CosW0) * InvA0;
	A2 = (1.0f - Alpha) * InvA0;
}

void UERProceduralAudioSubsystemBase::FBiquad::SetBandPass(float CenterHz, float Q)
{
	const float Fc = FMath::Clamp(CenterHz, 20.0f, SampleRate * 0.45f);
	const float SafeQ = FMath::Clamp(Q, 0.20f, 24.0f);
	const float W0 = 2.0f * PI * Fc / float(SampleRate);
	const float CosW0 = FMath::Cos(W0);
	const float Alpha = FMath::Sin(W0) / (2.0f * SafeQ);
	const float InvA0 = 1.0f / (1.0f + Alpha);
	B0 = Alpha * InvA0;
	B1 = 0.0f;
	B2 = -Alpha * InvA0;
	A1 = (-2.0f * CosW0) * InvA0;
	A2 = (1.0f - Alpha) * InvA0;
}

void UERProceduralAudioSubsystemBase::FBiquad::SetPeakEQ(float CenterHz, float Q, float GainDb)
{
	const float Fc = FMath::Clamp(CenterHz, 20.0f, SampleRate * 0.45f);
	const float SafeQ = FMath::Clamp(Q, 0.25f, 18.0f);
	const float A = FMath::Pow(10.0f, GainDb / 40.0f);
	const float W0 = 2.0f * PI * Fc / float(SampleRate);
	const float CosW0 = FMath::Cos(W0);
	const float Alpha = FMath::Sin(W0) / (2.0f * SafeQ);
	const float InvA0 = 1.0f / (1.0f + Alpha / A);
	B0 = (1.0f + Alpha * A) * InvA0;
	B1 = (-2.0f * CosW0) * InvA0;
	B2 = (1.0f - Alpha * A) * InvA0;
	A1 = (-2.0f * CosW0) * InvA0;
	A2 = (1.0f - Alpha / A) * InvA0;
}

void UERProceduralAudioSubsystemBase::FBiquad::SetLowShelf(float ShelfHz, float GainDb)
{
	const float Fc = FMath::Clamp(ShelfHz, 25.0f, SampleRate * 0.40f);
	const float A = FMath::Pow(10.0f, GainDb / 40.0f);
	const float W0 = 2.0f * PI * Fc / float(SampleRate);
	const float CosW0 = FMath::Cos(W0);
	const float Alpha = FMath::Sin(W0) * 0.70710678f;
	const float TwoSqrtAAlpha = 2.0f * FMath::Sqrt(A) * Alpha;
	const float A0 = (A + 1.0f) + (A - 1.0f) * CosW0 + TwoSqrtAAlpha;
	const float InvA0 = 1.0f / A0;
	B0 = A * ((A + 1.0f) - (A - 1.0f) * CosW0 + TwoSqrtAAlpha) * InvA0;
	B1 = 2.0f * A * ((A - 1.0f) - (A + 1.0f) * CosW0) * InvA0;
	B2 = A * ((A + 1.0f) - (A - 1.0f) * CosW0 - TwoSqrtAAlpha) * InvA0;
	A1 = -2.0f * ((A - 1.0f) + (A + 1.0f) * CosW0) * InvA0;
	A2 = ((A + 1.0f) + (A - 1.0f) * CosW0 - TwoSqrtAAlpha) * InvA0;
}

void UERProceduralAudioSubsystemBase::FBiquad::SetHighShelf(float ShelfHz, float GainDb)
{
	const float Fc = FMath::Clamp(ShelfHz, 100.0f, SampleRate * 0.42f);
	const float A = FMath::Pow(10.0f, GainDb / 40.0f);
	const float W0 = 2.0f * PI * Fc / float(SampleRate);
	const float CosW0 = FMath::Cos(W0);
	const float Alpha = FMath::Sin(W0) * 0.70710678f;
	const float TwoSqrtAAlpha = 2.0f * FMath::Sqrt(A) * Alpha;
	const float A0 = (A + 1.0f) - (A - 1.0f) * CosW0 + TwoSqrtAAlpha;
	const float InvA0 = 1.0f / A0;
	B0 = A * ((A + 1.0f) + (A - 1.0f) * CosW0 + TwoSqrtAAlpha) * InvA0;
	B1 = -2.0f * A * ((A - 1.0f) + (A + 1.0f) * CosW0) * InvA0;
	B2 = A * ((A + 1.0f) + (A - 1.0f) * CosW0 - TwoSqrtAAlpha) * InvA0;
	A1 = 2.0f * ((A - 1.0f) - (A + 1.0f) * CosW0) * InvA0;
	A2 = ((A + 1.0f) - (A - 1.0f) * CosW0 - TwoSqrtAAlpha) * InvA0;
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
	const int32 Version = GetSynthesisVersion();
	TMap<FName, FCachedWaveforms>& Cache = GetSharedWaveformCache();
	if (const FCachedWaveforms* Cached = Cache.Find(ClassKey);
		Cached && Cached->Version == Version && Cached->Waveforms.IsValid() && Cached->Waveforms->Num() == Count)
	{
		ActiveWaveforms = Cached->Waveforms;
	}
	else
	{
		Waveforms.Reset();
		Waveforms.SetNum(Count);
		SynthesizeAll();
		TSharedPtr<const TArray<TArray<int16>>> Shared = MakeShared<TArray<TArray<int16>>>(MoveTemp(Waveforms));
		Waveforms.Empty();
		ActiveWaveforms = Shared;
		Cache.Add(ClassKey, FCachedWaveforms{ Version, Shared });
	}
}

void UERProceduralAudioSubsystemBase::ForceResynthesize()
{
	const int32 Count = FMath::Max(0, GetWaveformCount());
	LastPlayTime.Init(-10.0, Count);
	Waveforms.Reset();
	Waveforms.SetNum(Count);
	SynthesizeAll();
	TSharedPtr<const TArray<TArray<int16>>> Shared = MakeShared<TArray<TArray<int16>>>(MoveTemp(Waveforms));
	Waveforms.Empty();
	ActiveWaveforms = Shared;
	GetSharedWaveformCache().Add(GetClass()->GetFName(), FCachedWaveforms{ GetSynthesisVersion(), Shared });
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
	ActiveWaveforms.Reset();
	Waveforms.Reset();
	LastPlayTime.Reset();
	SpatialAttenuation = nullptr;
	bAudioReady = false;

	Super::Deinitialize();
}

void UERProceduralAudioSubsystemBase::ReclaimFinishedVoices(double NowSec)
{
	// 给予新启动语音 80ms 宽限期，避免音频线程刚入队尚未切换 IsPlaying() 时被提前 ResetAudio 引发数据竞争
	constexpr double MinReclaimAgeSec = 0.08;
	for (int32 I = ActiveVoices.Num() - 1; I >= 0; --I)
	{
		const FActiveVoice& Voice = ActiveVoices[I];
		if ((NowSec - Voice.StartTime) < MinReclaimAgeSec)
		{
			continue;
		}
		UAudioComponent* Comp = Voice.Comp.Get();
		if (!IsValid(Comp) || !Comp->IsPlaying())
		{
			if (USoundWaveProcedural* Wave = Voice.Wave.Get(); IsValid(Wave) && !Wave->HasAnyFlags(RF_BeginDestroyed | RF_FinishDestroyed))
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

	if (!ActiveWaveforms.IsValid() || !ActiveWaveforms->IsValidIndex(Index) || (*ActiveWaveforms)[Index].IsEmpty())
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	if (LastPlayTime.IsValidIndex(Index))
	{
		if (Now - LastPlayTime[Index] < MinIntervalSec)
		{
			return;
		}
		LastPlayTime[Index] = Now;
	}

	ReclaimFinishedVoices(Now);

	USoundWaveProcedural* Wave = AcquirePooledWave();
	if (!Wave)
	{
		return;
	}

	const TArray<int16>& PCM = (*ActiveWaveforms)[Index];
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
		ActiveVoices.Add({ Comp, Wave, Now });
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
	const int32 NumSamples = MonoFloat.Num();
	OutPCM.SetNumUninitialized(NumSamples + ZeroTailSamples);

	// 22 Hz DC-block / sub-sonic cleanup preserves headroom and prevents speaker clicks.
	FBiquad DcBlock;
	DcBlock.SetHighPass(22.0f, 0.7071f);
	const int32 FadeOutSamples = FMath::Min(96, NumSamples / 6);

	for (int32 I = 0; I < NumSamples; ++I)
	{
		float Val = DcBlock.Process(MonoFloat[I]);
		if (FadeOutSamples > 0 && I >= NumSamples - FadeOutSamples)
		{
			const float Alpha = float(NumSamples - 1 - I) / float(FadeOutSamples);
			Val *= Alpha;
		}
		const float Shaped = FMath::Clamp(FMath::Tanh(Val), -0.98f, 0.98f);
		OutPCM[I] = static_cast<int16>(Shaped * 31000.0f);
	}
	for (int32 I = NumSamples; I < OutPCM.Num(); ++I)
	{
		OutPCM[I] = 0;
	}
}

float UERProceduralAudioSubsystemBase::WarmSaturate(float X, float Drive, float AsymBias)
{
	const float SafeDrive = FMath::Max(0.1f, Drive);
	const float BiasOffset = AsymBias != 0.0f ? FMath::Tanh(AsymBias) : 0.0f;
	const float Norm = FMath::Max(0.1f, FMath::Tanh(SafeDrive));
	return (FMath::Tanh(X * SafeDrive + AsymBias) - BiasOffset) / Norm;
}

void UERProceduralAudioSubsystemBase::ApplyBiquad(TArray<float>& Buf, FBiquad& Filter)
{
	Filter.Reset();
	for (float& Sample : Buf)
	{
		Sample = Filter.Process(Sample);
	}
}

void UERProceduralAudioSubsystemBase::ApplyBrutalistRoomTail(
	TArray<float>& Buf, float WetMix, float DecaySec, float DampHz)
{
	const int32 N = Buf.Num();
	if (N <= 0 || WetMix <= 0.001f || DecaySec <= 0.01f)
	{
		return;
	}

	// Early concrete-wall reflections (prime-spaced ms taps) give gunfire & impacts physical scale.
	static constexpr int32 ErDelays[] = { 499, 877, 1373, 2089 };
	static constexpr float ErGains[] = { 0.36f, -0.29f, 0.23f, -0.17f };

	// 4 parallel lowpass-damped comb filters + 2 series allpass diffusers (Schroeder hall).
	static constexpr int32 CombLengths[] = { 1117, 1361, 1613, 1907 };
	static constexpr int32 ApLengths[] = { 227, 349 };

	TArray<float> CombBufs[4];
	int32 CombIdx[4] = { 0, 0, 0, 0 };
	float CombLp[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	float CombFb[4];
	for (int32 C = 0; C < 4; ++C)
	{
		CombBufs[C].Init(0.0f, CombLengths[C]);
		const float DelaySec = float(CombLengths[C]) / float(SampleRate);
		CombFb[C] = FMath::Clamp(FMath::Exp(-3.0f * DelaySec / DecaySec), 0.15f, 0.86f);
	}

	TArray<float> ApBufs[2];
	int32 ApIdx[2] = { 0, 0 };
	for (int32 A = 0; A < 2; ++A)
	{
		ApBufs[A].Init(0.0f, ApLengths[A]);
	}

	const float DampAlpha = FMath::Clamp(1.0f - FMath::Exp(-2.0f * PI * DampHz / float(SampleRate)), 0.02f, 0.75f);
	FBiquad WetLP;
	WetLP.SetLowPass(DampHz, 0.7071f);
	FBiquad WetHP;
	WetHP.SetHighPass(85.0f, 0.7071f);

	TArray<float> DryCopy = Buf;
	for (int32 I = 0; I < N; ++I)
	{
		const float In = DryCopy[I];
		float Er = 0.0f;
		for (int32 T = 0; T < 4; ++T)
		{
			const int32 Src = I - ErDelays[T];
			if (Src >= 0)
			{
				Er += DryCopy[Src] * ErGains[T];
			}
		}

		float Diff = 0.0f;
		for (int32 C = 0; C < 4; ++C)
		{
			const int32 Idx = CombIdx[C];
			const float Delayed = CombBufs[C][Idx];
			CombLp[C] += DampAlpha * (Delayed - CombLp[C]);
			CombBufs[C][Idx] = In + CombLp[C] * CombFb[C];
			CombIdx[C] = (Idx + 1) % CombLengths[C];
			Diff += Delayed;
		}
		Diff *= 0.25f;

		for (int32 A = 0; A < 2; ++A)
		{
			const int32 Idx = ApIdx[A];
			const float Delayed = ApBufs[A][Idx];
			const float Out = -0.5f * Diff + Delayed;
			ApBufs[A][Idx] = Diff + 0.5f * Out;
			ApIdx[A] = (Idx + 1) % ApLengths[A];
			Diff = Out;
		}

		const float Wet = WetHP.Process(WetLP.Process(Er * 0.55f + Diff * 0.75f));
		Buf[I] += Wet * WetMix;
	}
}

void UERProceduralAudioSubsystemBase::AddMechThud(
	TArray<float>& Buf,
	float StartSec,
	float DurSec,
	float StartFreqHz,
	float EndFreqHz,
	float Gain,
	float DecayRate,
	float Drive)
{
	const int32 StartIdx = FMath::Max(0, FMath::RoundToInt(StartSec * SampleRate));
	const int32 EndIdx = FMath::Min(Buf.Num(), StartIdx + FMath::RoundToInt(DurSec * SampleRate));
	float Phase = 0.0f;
	for (int32 I = StartIdx; I < EndIdx; ++I)
	{
		const float T = float(I - StartIdx) / float(SampleRate);
		const float Attack = FMath::Min(1.0f, T / 0.0018f);
		const float Freq = EndFreqHz + (StartFreqHz - EndFreqHz) * FMath::Exp(-T * (DecayRate * 1.45f));
		Phase += 2.0f * PI * Freq / float(SampleRate);
		const float Raw = FMath::Sin(Phase) + 0.32f * FMath::Sin(Phase * 2.0f);
		const float Env = Attack * FMath::Exp(-T * DecayRate);
		Buf[I] += WarmSaturate(Raw * Env, Drive, 0.14f) * Gain;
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
