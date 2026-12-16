#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "OrbitalGameMode.generated.h"

class AOrbitalStageActor;
class AOrbitalTargetCore;
class UInputMappingContext;

/**
 * GameMode for the /Game/Battle/Maps/Lvl_Orbital custom-gravity & 6DOF Zero-G FPS demo.
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AOrbitalGameMode();

	virtual void StartPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	void ShowToast(const FString& Text, float Duration = 3.0f);
	void NotifyTargetHit();
	void NotifyTargetShattered(AOrbitalTargetCore* Target);
	void ToggleControlsHelp() { bShowControlsHelp = !bShowControlsHelp; }

	AOrbitalStageActor* GetStageActor() const { return StageActor.Get(); }
	const FString& GetToastText() const { return ToastText; }
	float GetToastAlpha() const;
	float GetHitMarkerTimer() const { return HitMarkerTimer; }
	bool ShouldShowControlsHelp() const { return bShowControlsHelp; }
	bool IsCampaign() const { return bCampaign; }

private:
	UPROPERTY()
	TObjectPtr<AOrbitalStageActor> StageActor;

	UPROPERTY()
	TArray<TObjectPtr<UInputMappingContext>> RegisteredInputs;

	FString ToastText;
	float ToastRemaining = 0.f;
	float ToastDuration = 3.f;
	float HitMarkerTimer = 0.f;
	bool bShowControlsHelp = true;
	bool bCampaign = false;
	float ReturnDelay = 0.f;

#if !UE_BUILD_SHIPPING
	void StartViewSmoke();
	void TickOrbitalSmoke(float DeltaSeconds);
	bool bSmokeActive = false;
	int32 SmokePhase = 0;
	float SmokePhaseTime = 0.f;
	int32 SmokeInitialAmmo = 30;
	int32 SmokeFrames = 0;
	float SmokePeakPitchCos = 1.f;
	bool bSmokeSawRoll = false;
	bool bSmokeSawBrake = false;
#endif
};
