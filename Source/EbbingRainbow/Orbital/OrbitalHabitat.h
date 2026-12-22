#pragma once

#include "CoreMinimal.h"
#include "Engine/StaticMeshActor.h"
#include "Orbital/OrbitalSolarSystem.h"
#include "OrbitalHabitat.generated.h"

class UPCGComponent;
class ULocalFogVolumeComponent;
class UPointLightComponent;
class UOrbitalMeadowStreamer;

/** The hull, axial lights, static woodland and streamed meadow grass/flowers share one editable frame. */
UCLASS(Placeable)
class EBBINGRAINBOW_API AOrbitalHabitat : public AStaticMeshActor
{
	GENERATED_BODY()

public:
	AOrbitalHabitat();

	virtual void PostRegisterAllComponents() override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	void EnsureMovableHierarchy();

	/** Use the Hall for both initial deployment and B recall. The Skiff stays on the trail. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Oasis|Base", meta=(DisplayName="Start In Hall"))
	bool bStartInHall = true;

	// Resolved from the level attachment before the first meadow update.
	TWeakObjectPtr<class AOrbitalOasisHall> HallBase;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Habitat")
	TObjectPtr<UPCGComponent> Woodland;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Habitat")
	TObjectPtr<UOrbitalMeadowStreamer> MeadowStreamer;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Orbital|Orbit")
	bool bUseOrbit = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Orbital|Orbit", meta=(EditCondition="bUseOrbit"))
	FOrbitalKeplerOrbit Orbit;

	/** Multiplier for the five truss emitters and their visible strips. Zero turns both off. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Oasis|Lighting", meta=(DisplayName="Axial Strip Brightness", ClampMin="0", ClampMax="8", UIMin="0", UIMax="3"))
	float AxialStripBrightness = 0.5f;

	/** Fraction of stellar direct light passing through the three glazed sectors during play. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Oasis|Lighting", meta=(ClampMin="0", ClampMax="1"))
	float WindowTransmission = 0.52f;

	/** Direct light in open window patches. 1 restores the original transmission curve. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Oasis|Lighting", meta=(ClampMin="1", ClampMax="3"))
	float SunlitGain = 1.65f;

	/** Local aerial perspective over the three land strips. Zero disables the volumes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Oasis|Lighting", meta=(ClampMin="0", ClampMax="3"))
	float InteriorHaze = 1.f;

	void SetLocalSun(const FVector& PositionMeters) { LocalSunMeters = PositionMeters; }

	/** Toggle interior axial daylight lights off when the player is far outside Oasis to avoid useless point-light shading. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Habitat|Performance", meta=(ClampMin="100000.0"))
	float InteriorLightActiveRadius = 320000.f;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;

	UFUNCTION(CallInEditor, BlueprintCallable, Category="Habitat")
	void GrowWoodland();
#endif

private:
	void RebuildOasisEditorPreview();
	void ClearOasisEditorPreview();
	void ApplyTrussLighting();
	void UpdateInteriorLightSignificance();
	void UpdateInteriorHaze();

	UPROPERTY()
	TArray<TObjectPtr<ULocalFogVolumeComponent>> HazeVolumes;

	TArray<float> CachedHazeDays;
	float CachedHazeIntensity = -1.f;
	float CachedHazeStrip = -1.f;
	bool bCachedHazeActive = false;

	FVector LocalSunMeters = FVector::ZeroVector;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPointLightComponent>> AxialLights;

#if WITH_EDITORONLY_DATA
	UPROPERTY(Transient, DuplicateTransient)
	TArray<TObjectPtr<USceneComponent>> OasisPreviewComponents;
#endif

	bool bAxialLightsActive = true;
};
