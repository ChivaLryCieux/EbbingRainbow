#pragma once

#include "CoreMinimal.h"
#include "Engine/StaticMeshActor.h"
#include "OrbitalHabitat.generated.h"

class UPCGComponent;

/** The hull, axial lights and locally generated woodland share one editable frame. */
UCLASS(Placeable)
class EBBINGRAINBOW_API AOrbitalHabitat : public AStaticMeshActor
{
	GENERATED_BODY()

public:
	AOrbitalHabitat();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Habitat")
	TObjectPtr<UPCGComponent> Woodland;

#if WITH_EDITOR
	UFUNCTION(CallInEditor, BlueprintCallable, Category="Habitat")
	void GrowWoodland();
#endif
};
