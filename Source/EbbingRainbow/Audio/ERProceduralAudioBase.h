#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ERProceduralAudioBase.generated.h"

class UAudioComponent;
class USoundAttenuation;
class USoundWaveProcedural;

/**
 * 程序化 PCM DSP 音效子系统共通底座：
 * 统一封装游戏世界静音/无头检测、16-bit PCM 缓冲合成工具（Tanh 软削波、Click/Chime）、
 * 节流时间窗与 2D / 3D USoundWaveProcedural 播放生命周期管理。
 */
UCLASS(Abstract)
class EBBINGRAINBOW_API UERProceduralAudioSubsystemBase : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

protected:
	static constexpr int32 SampleRate = 44100;

	/** 2阶 RBJ Biquad 滤波器（Direct Form II Transposed），用于精准塑形频段与滚降刺耳高频。 */
	struct FBiquad
	{
		float B0 = 1.0f, B1 = 0.0f, B2 = 0.0f;
		float A1 = 0.0f, A2 = 0.0f;
		float Z1 = 0.0f, Z2 = 0.0f;

		void Reset() { Z1 = Z2 = 0.0f; }
		void SetLowPass(float CutoffHz, float Q = 0.7071f);
		void SetHighPass(float CutoffHz, float Q = 0.7071f);
		void SetBandPass(float CenterHz, float Q = 1.0f);
		void SetPeakEQ(float CenterHz, float Q, float GainDb);
		void SetLowShelf(float ShelfHz, float GainDb);
		void SetHighShelf(float ShelfHz, float GainDb);

		FORCEINLINE float Process(float X)
		{
			const float Y = B0 * X + Z1;
			Z1 = B1 * X - A1 * Y + Z2;
			Z2 = B2 * X - A2 * Y;
			return Y;
		}
	};

	virtual int32 GetWaveformCount() const { return 0; }
	virtual int32 GetSynthesisVersion() const { return 2; }
	virtual void SynthesizeAll() {}
	virtual bool WantsSpatialAttenuation() const { return false; }

	void ForceResynthesize();
	void PlayPCM2D(int32 Index, float Volume, float Pitch, float MinIntervalSec);
	void PlayPCMAtLocation(int32 Index, const FVector& Location, float Volume, float Pitch, float MinIntervalSec);

	static TArray<float> MakeFloatBuffer(float DurationSec);
	static void FinalizePCM(const TArray<float>& MonoFloat, TArray<int16>& OutPCM);
	static float WarmSaturate(float X, float Drive, float AsymBias = 0.0f);
	static void ApplyBiquad(TArray<float>& Buf, FBiquad& Filter);
	static void ApplyBrutalistRoomTail(TArray<float>& Buf, float WetMix, float DecaySec, float DampHz);
	static void AddClick(TArray<float>& Buf, float StartSec, float DurSec, float FreqHz, float Gain);
	static void AddMechThud(
		TArray<float>& Buf,
		float StartSec,
		float DurSec,
		float StartFreqHz,
		float EndFreqHz,
		float Gain,
		float DecayRate = 32.0f,
		float Drive = 2.0f);
	static void AddChime(
		TArray<float>& Buf,
		float StartSec,
		float DurSec,
		float FreqHz,
		float Gain,
		float DecayRate,
		float ModRatio = 2.0f,
		float ModDepth = 0.25f);

	bool bAudioReady = false;
	/** 仅在 SynthesizeAll() 首次合成时写入；播放期统一从进程级共享只读缓冲 ActiveWaveforms 读取，零切图深拷贝。 */
	TArray<TArray<int16>> Waveforms;

private:
	struct FActiveVoice
	{
		TWeakObjectPtr<UAudioComponent> Comp;
		// ActiveVoices is non-UPROPERTY; use a weak pointer so overflow waves freed by GC never dangle.
		TWeakObjectPtr<USoundWaveProcedural> Wave;
		double StartTime = 0.0;
	};

	void PlayInternal(int32 Index, bool bSpatial, const FVector& Location, float Volume, float Pitch, float MinIntervalSec);
	void ReclaimFinishedVoices(double NowSec);
	USoundWaveProcedural* AcquirePooledWave();

	TSharedPtr<const TArray<TArray<int16>>> ActiveWaveforms;
	TArray<double> LastPlayTime;
	TArray<FActiveVoice> ActiveVoices;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundWaveProcedural>> FreeWavePool;

	UPROPERTY(Transient)
	TSet<TObjectPtr<USoundWaveProcedural>> OwnedWaves;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> SpatialAttenuation = nullptr;

	static constexpr int32 MaxPooledWaves = 64;
};
