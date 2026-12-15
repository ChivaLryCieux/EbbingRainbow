#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "SanctumAudio.generated.h"

class UAudioComponent;
class USoundAttenuation;

enum class ESanctumSFX : uint8
{
	RifleShot = 0,
	RifleReloadStart,
	RifleReloadDone,
	HitMarker,
	KeyPickup,
	CubeCharge,
	CubeFire,
	CubeShatter,
	RingWarn,
	RingDetonate,
	DroneCharge,
	DroneFire,
	DroneDestroy,
	PlayerHurt,
	RelicPickup,
	SilverTreeHeal,
	DoorUnlock,
	Victory,
	Count
};

/**
 * 「无天穹」程序化 DSP 音效子系统（零外部音频资产依赖）。
 * 开局在内存中按 D Dorian 调性与物理包络预合成 16-bit PCM 波形，
 * 通过 USoundWaveProcedural 播放 2D / 3D 空间音效；无声或无头测试模式自动静默跳过。
 */
UCLASS()
class EBBINGRAINBOW_API USanctumAudioSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static USanctumAudioSubsystem* Get(const UObject* WorldContextObject);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	void PlaySFX2D(ESanctumSFX Kind, float Volume = 1.0f, float Pitch = 1.0f);
	void PlaySFXAtLocation(ESanctumSFX Kind, const FVector& Location, float Volume = 1.0f, float Pitch = 1.0f);

private:
	void SynthesizeAll();
	void PlayInternal(ESanctumSFX Kind, bool bSpatial, const FVector& Location, float Volume, float Pitch);

	static constexpr int32 SampleRate = 44100;
	static constexpr int32 NumSFXKinds = static_cast<int32>(ESanctumSFX::Count);

	bool bAudioReady = false;
	TArray<TArray<int16>> Waveforms;
	double LastPlayTime[NumSFXKinds] = {};
	TArray<TWeakObjectPtr<UAudioComponent>> ActiveComponents;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> SpatialAttenuation = nullptr;
};
