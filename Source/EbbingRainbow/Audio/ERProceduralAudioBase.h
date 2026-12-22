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

	virtual int32 GetWaveformCount() const { return 0; }
	virtual void SynthesizeAll() {}
	virtual bool WantsSpatialAttenuation() const { return false; }

	void PlayPCM2D(int32 Index, float Volume, float Pitch, float MinIntervalSec);
	void PlayPCMAtLocation(int32 Index, const FVector& Location, float Volume, float Pitch, float MinIntervalSec);

	static TArray<float> MakeFloatBuffer(float DurationSec);
	static void FinalizePCM(const TArray<float>& MonoFloat, TArray<int16>& OutPCM);
	static void AddClick(TArray<float>& Buf, float StartSec, float DurSec, float FreqHz, float Gain);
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
	TArray<TArray<int16>> Waveforms;

private:
	struct FActiveVoice
	{
		TWeakObjectPtr<UAudioComponent> Comp;
		// ActiveVoices is non-UPROPERTY; use a weak pointer so overflow waves freed by GC never dangle.
		TWeakObjectPtr<USoundWaveProcedural> Wave;
	};

	void PlayInternal(int32 Index, bool bSpatial, const FVector& Location, float Volume, float Pitch, float MinIntervalSec);
	void ReclaimFinishedVoices();
	USoundWaveProcedural* AcquirePooledWave();

	TArray<double> LastPlayTime;
	TArray<FActiveVoice> ActiveVoices;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundWaveProcedural>> FreeWavePool;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundWaveProcedural>> OwnedWaves;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> SpatialAttenuation = nullptr;

	static constexpr int32 MaxPooledWaves = 64;
};
