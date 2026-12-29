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
	BulletImpact,
	AutoRifleVar1,
	AutoRifleVar2,
	HeavyPistolVar0,
	HeavyPistolVar1,
	ScatterCannonVar0,
	ScatterCannonVar1,
	RailPrecisionVar0,
	RailPrecisionVar1,
	BurstCarbineVar0,
	BurstCarbineVar1,
	CrescentPlasmaVar0,
	CrescentPlasmaVar1,
	CrescentPlasmaVar2,
	Count
};

/** 玩家武器声学分类：按枪械结构、弹丸数与能量形式匹配厚重的科幻开火波形与轮循变体。 */
enum class EWeaponAudioProfile : uint8
{
	AutoRifle = 0,
	HeavyPistol,
	ScatterCannon,
	RailPrecision,
	BurstCarbine,
	CrescentPlasma,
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
	void PlayWeaponFire(EWeaponAudioProfile Profile, float Volume = 0.85f, float Pitch = 1.0f);

#if !UE_BUILD_SHIPPING
	void DebugResynthesizeAndLog();
#endif

protected:
	virtual int32 GetWaveformCount() const override { return static_cast<int32>(ESanctumSFX::Count); }
	virtual int32 GetSynthesisVersion() const override { return 4; }
	virtual bool WantsSpatialAttenuation() const override { return true; }
	virtual void SynthesizeAll() override;

private:
	uint8 WeaponRoundRobin[static_cast<int32>(EWeaponAudioProfile::Count)] = {};
};
