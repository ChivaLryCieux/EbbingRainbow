#pragma once

#include "CoreMinimal.h"
#include "Orbital/Glacier/OrbitalGlacierSite.h"

class UPrimitiveComponent;

namespace OrbitalDustRing
{
	// M_GlacierRing CPD 0..3. Cloud radius is in the same local units as the ring.
	void SetEclipse(UPrimitiveComponent& Ring, const FVector& SunLocation, double CloudRadius);

	// Resizing the annulus must not stretch its cross-section, gravity or ice textures.
	inline double UnitsPerMetre(double SurfaceRadius) { return SurfaceRadius / OrbitalGlacierSite::ReferenceRadius; }
	inline double HalfThickness(double SurfaceRadius) { return UnitsPerMetre(SurfaceRadius); }
	inline double GravityReach(double SurfaceRadius) { return 35. * UnitsPerMetre(SurfaceRadius); }
}
