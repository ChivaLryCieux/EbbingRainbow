#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "OrbitalJetpackComponent.generated.h"

class AOrbitalCharacter;
class AOrbitalGlacierAtmosphere;
class AOrbitalStageActor;
class APlayerController;
class UOrbitalMovementComponent;

/**
 * 轨道 6DOF 喷气推进、燃料、Caldera 引力井与阑宿五热危害组件。
 */
UCLASS(ClassGroup = (Orbital), meta = (BlueprintSpawnableComponent))
class EBBINGRAINBOW_API UOrbitalJetpackComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UOrbitalJetpackComponent();

	void ResetFuel() { JetpackFuel = 1.0f; FuelRegenDelay = 0.f; }
	void ClearAirborneHold() { AirborneHoldTime = 0.f; }
	void MarkCapturedAirborne() { AirborneHoldTime = 0.25f; }
	void ClearCalderaWell() { bRidingCalderaWell = false; }

	void UpdateSolarHazard(AOrbitalCharacter& Owner, AOrbitalStageActor* Stage, float DeltaSeconds);
	void UpdateThrustersAndFuel(
		AOrbitalCharacter& Owner,
		UOrbitalMovementComponent& Move,
		const APlayerController* PC,
		float PendingMoveForward,
		float PendingMoveRight,
		bool bJumpHeld,
		float DeltaSeconds);

	float GetJetpackFuel() const { return JetpackFuel; }
	const FVector& GetLocalThrustAxes() const { return LocalThrustAxes; }
	bool IsThrusterActive() const { return bThrusterActive; }
	bool IsBoostActive() const { return bBoostActive; }
	bool IsRetroBrakeActive() const { return bRetroBrakeActive; }
	float GetSunHeatAlpha() const { return SunHeatAlpha; }

#if !UE_BUILD_SHIPPING
	void SetSmokeControlOverride(bool bEnable, const FVector& InLocalThrust, bool bInBoost, bool bInBrake, float InRollInput);
	float GetSmokeRollInput(bool& bOutActive) const;
#endif

private:
	float JetpackFuel = 1.0f;
	float FuelRegenDelay = 0.f;
	FVector LocalThrustAxes = FVector::ZeroVector;
	bool bThrusterActive = false;
	bool bBoostActive = false;
	bool bRetroBrakeActive = false;
	bool bRidingCalderaWell = false;
	float AirborneHoldTime = 0.f;
	float SunHeatAlpha = 0.f;
	float SunScorchCooldown = 0.f;
	TWeakObjectPtr<const AOrbitalGlacierAtmosphere> CachedGlacierAtmo;
	int32 CachedGlacierBodyIndex = INDEX_NONE;

#if !UE_BUILD_SHIPPING
	bool bSmokeOverride = false;
	FVector SmokeLocalThrust = FVector::ZeroVector;
	bool bSmokeBoost = false;
	bool bSmokeBrake = false;
	float SmokeRollInput = 0.f;
#endif
};
