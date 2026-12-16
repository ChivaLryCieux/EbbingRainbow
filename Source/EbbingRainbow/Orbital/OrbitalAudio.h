#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "OrbitalAudio.generated.h"

class UAudioComponent;

enum class EOrbitalSFX : uint8
{
	Thruster = 0,
	GravityEnter,
	GravityExit,
	Count
};

/**
 * Procedural DSP audio for Zero-G jetpack thrusters and artificial gravity transitions.
 * Automatically stays silent in headless/-nosound/-nullrhi runs.
 */
UCLASS()
class EBBINGRAINBOW_API UOrbitalAudioSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UOrbitalAudioSubsystem* Get(const UObject* WorldContextObject);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	void PlayThrusterPulse(float Intensity, bool bBoost, bool bBrake);
	void PlayGravityEnter();
	void PlayGravityExit();

private:
	void SynthesizeAll();
	void Play2D(EOrbitalSFX Kind, float Volume, float Pitch, float MinIntervalSec);

	static constexpr int32 SampleRate = 44100;
	static constexpr int32 NumKinds = static_cast<int32>(EOrbitalSFX::Count);

	bool bAudioReady = false;
	TArray<TArray<int16>> Waveforms;
	double LastPlayTime[NumKinds] = {};
	TArray<TWeakObjectPtr<UAudioComponent>> ActiveComponents;
};
