#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "OrbitalCalderaShifter.generated.h"

class UMaterialInstanceDynamic;
class UOrbitalLocalISM;
class UPrimitiveComponent;

/**
 * Caldera A3 movable tectonic slab & docking bridge.
 * Driven deterministically by orbital simulation time on a 120s C1-continuous cycle.
 */
UCLASS()
class EBBINGRAINBOW_API UOrbitalCalderaShiftComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	struct FShiftState
	{
		double CycleTime = 0.0;
		int32 Phase = 0; // 0 Rest [0,45), 1 Warning [45,55), 2 Descent [55,75), 3 Docked [75,105), 4 Reset [105,120)
		double TravelAlpha = 0.0;
		float WarningProgress = 0.f;
		float DockAlignAlpha = 0.f;
		float DustAlpha = 0.f;
	};

	static FShiftState EvaluateState(double SimTimeSeconds);
	static FTransform EvaluateSlabLocal(double SimTimeSeconds, float RadiusCm);

	void Initialize(USceneComponent& PlanetRoot, float InRadiusCm);
	void Update(double SimTimeSeconds);
	void SnapToTime(double SimTimeSeconds);

	const FTransform& GetPrevLocalTransform() const { return PrevLocalTransform; }
	const FTransform& GetCurrLocalTransform() const { return CurrLocalTransform; }
	bool IsMovingSlabComponent(const UPrimitiveComponent* Comp) const;
	FShiftState GetLastState() const { return LastState; }

private:
	void ApplyVisuals(const FShiftState& State);

	float RadiusCm = 26460.f;
	FTransform SiteTransform = FTransform::Identity;
	FTransform PrevLocalTransform = FTransform::Identity;
	FTransform CurrLocalTransform = FTransform::Identity;
	FShiftState LastState;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> SlabRoot;

	UPROPERTY(Transient)
	TObjectPtr<UOrbitalLocalISM> SlabCollider;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DockLampMID;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> WarningLampMIDs;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> DustRoot;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DustMID;
};
