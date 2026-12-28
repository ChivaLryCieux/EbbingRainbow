#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "OrbitalTerrainMesh.generated.h"

/** UE 5.9 derives BodySetupGuid from simple shapes and flags only. Procedural
 * triangle providers must supply the rest of the Chaos derived-data key. */
UCLASS()
class UOrbitalTerrainMesh final : public UProceduralMeshComponent
{
	GENERATED_BODY()
public:
	// Caldera outer plates share an origin. Use the original site before fracture.
	FVector PlateSiteDir = FVector::ZeroVector;
	virtual void GetMeshId(FString& OutMeshId) override { OutMeshId = GeometryKey; }
	void IdentifySurface(const TArray<FVector>& Positions, const TArray<int32>& Indices);

private:
	FString GeometryKey;
};
