#pragma once

#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "OrbitalLocalISM.generated.h"

/** Moving batches share one rigid frame. Keep the engine's invalidation on instance edits,
 * but cache the union in component space so revolution never walks the instance array. */
UCLASS()
class UOrbitalLocalISM : public UInstancedStaticMeshComponent
{
	GENERATED_BODY()

public:
	// Optional for streamed batches whose owner already tracks exact membership by tile.
	void SetTileBounds(const FBox& InLocalBounds) { TileBounds = InLocalBounds; }

	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override
	{
		if (TileBounds.IsValid)
		{
			FBoxSphereBounds Result = FBoxSphereBounds(TileBounds).TransformBy(LocalToWorld);
			Result.BoxExtent *= BoundsScale;
			Result.SphereRadius *= BoundsScale;
			return Result;
		}
		return Super::CalcBounds(FTransform::Identity).TransformBy(LocalToWorld);
	}

private:
	FBox TileBounds = FBox(ForceInit);
};
