#pragma once

#include "CoreMinimal.h"
#include "Audio/ERProceduralAudioBase.h"
#include "ERCombatAudio.generated.h"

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
	DroneLock,
	DroneImpact,
	DroneStall,
	Count
};

/**
 * 「无天穹」程序化 DSP 音效子系统（零外部音频资产依赖）。
 * 基于 UERProceduralAudioSubsystemBase 预合成 16-bit PCM 波形并播放 2D / 3D 空间音效。
 */
UCLASS()
class EBBINGRAINBOW_API USanctumAudioSubsystem : public UERProceduralAudioSubsystemBase
{
	GENERATED_BODY()

public:
	static USanctumAudioSubsystem* Get(const UObject* WorldContextObject);

	void PlaySFX2D(ESanctumSFX Kind, float Volume = 1.0f, float Pitch = 1.0f);
	void PlaySFXAtLocation(ESanctumSFX Kind, const FVector& Location, float Volume = 1.0f, float Pitch = 1.0f);

protected:
	virtual int32 GetWaveformCount() const override { return static_cast<int32>(ESanctumSFX::Count); }
	virtual bool WantsSpatialAttenuation() const override { return true; }
	virtual void SynthesizeAll() override;
};
