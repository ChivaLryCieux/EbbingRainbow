#pragma once

#include "CoreMinimal.h"
#include "Audio/ERProceduralAudioBase.h"
#include "OrbitalAudio.generated.h"

enum class EOrbitalSFX : uint8
{
	Thruster = 0,
	GravityEnter,
	GravityExit,
	HullImpact,
	BombThrow,
	SeismicRumble,
	PlanetaryDetonation,
	SkidA,
	SkidB,
	SkidC,
	Count
};

/**
 * 轨道零重力喷气与人工重力切换程序化 DSP 音效子系统，复用 UERProceduralAudioSubsystemBase。
 */
UCLASS()
class EBBINGRAINBOW_API UOrbitalAudioSubsystem : public UERProceduralAudioSubsystemBase
{
	GENERATED_BODY()

public:
	static UOrbitalAudioSubsystem* Get(const UObject* WorldContextObject);

	void PlayThrusterPulse(float Intensity, bool bBoost, bool bBrake);
	void PlayGravityEnter();
	void PlayGravityExit();
	void PlayHullImpact(float Intensity);
	void PlaySkid(const FVector& Contact, float Strength, bool bInside);
	void PlayBombThrow();
	void PlaySeismicRumble();
	void PlayPlanetaryDetonation();

protected:
	virtual bool WantsSpatialAttenuation() const override { return true; }
	int32 NextSkid = 0;
	virtual int32 GetWaveformCount() const override { return static_cast<int32>(EOrbitalSFX::Count); }
	virtual int32 GetSynthesisVersion() const override { return 3; }
	virtual void SynthesizeAll() override;
};
