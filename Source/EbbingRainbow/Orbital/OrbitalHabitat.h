#pragma once

#include "CoreMinimal.h"
#include "Engine/StaticMeshActor.h"
#include "Orbital/OrbitalSolarSystem.h"
#include "OrbitalHabitat.generated.h"

class UPCGComponent;

/** The hull, axial lights and locally generated woodland share one editable frame. */
UCLASS(Placeable)
class EBBINGRAINBOW_API AOrbitalHabitat : public AStaticMeshActor
{
	GENERATED_BODY()

public:
	AOrbitalHabitat();

	virtual void BeginPlay() override;
	void EnsureMovableHierarchy();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Habitat")
	TObjectPtr<UPCGComponent> Woodland;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Orbital|Orbit")
	bool bUseOrbit = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Orbital|Orbit", meta=(EditCondition="bUseOrbit"))
	FOrbitalKeplerOrbit Orbit;

#if WITH_EDITOR
	UFUNCTION(CallInEditor, BlueprintCallable, Category="Habitat")
	void GrowWoodland();
#endif
};
