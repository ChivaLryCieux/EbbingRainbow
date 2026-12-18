#pragma once

#include "CoreMinimal.h"
#include "Engine/StaticMeshActor.h"
#include "Orbital/OrbitalSolarSystem.h"
#include "OrbitalHabitat.generated.h"

class UPCGComponent;
class UPointLightComponent;
class UOrbitalMeadowStreamer;

/** The hull, axial lights, static woodland and streamed meadow grass/flowers share one editable frame. */
UCLASS(Placeable)
class EBBINGRAINBOW_API AOrbitalHabitat : public AStaticMeshActor
{
	GENERATED_BODY()

public:
	AOrbitalHabitat();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	void EnsureMovableHierarchy();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Habitat")
	TObjectPtr<UPCGComponent> Woodland;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Habitat")
	TObjectPtr<UOrbitalMeadowStreamer> MeadowStreamer;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Orbital|Orbit")
	bool bUseOrbit = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Orbital|Orbit", meta=(EditCondition="bUseOrbit"))
	FOrbitalKeplerOrbit Orbit;

	/** Toggle interior axial daylight lights off when the player is far outside Oasis to avoid useless point-light shading. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Habitat|Performance", meta=(ClampMin="100000.0"))
	float InteriorLightActiveRadius = 320000.f;

#if WITH_EDITOR
	UFUNCTION(CallInEditor, BlueprintCallable, Category="Habitat")
	void GrowWoodland();
#endif

private:
	void UpdateInteriorLightSignificance();

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPointLightComponent>> AxialLights;

	bool bAxialLightsActive = true;
};
