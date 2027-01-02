#pragma once

#include "CoreMinimal.h"
#include "Orbital/Glacier/OrbitalGlacierSite.h"

class UPrimitiveComponent;
class UOrbitalTerrainMesh;

namespace OrbitalGlacierOcean
{
	// Design metres. Fog tide is relative to the local city, never the water datum.
	inline constexpr double SeaRadiusM = OrbitalGlacierSite::ReferenceRadius - 20.;
	inline const FVector Basin = FVector(.24, -.958, .159).GetSafeNormal();
	inline const FVector Monoliths[] = {
		FVector(.62, .56, .55).GetSafeNormal(), FVector(-.58, .64, -.50).GetSafeNormal(),
		FVector(.55, -.68, -.49).GetSafeNormal(), FVector(-.52, -.55, .65).GetSafeNormal()
	};

	double SculptOffsetM(const FVector& Direction, double HeightM);
	UPrimitiveComponent* Build(UOrbitalTerrainMesh& Terrain, double Radius, bool bPreview);
	void Update(UPrimitiveComponent& Ocean, double Seconds, double Storm);
	double SampleHeightM(const FVector& Direction, double DepthM, double Seconds, double Storm);
}
