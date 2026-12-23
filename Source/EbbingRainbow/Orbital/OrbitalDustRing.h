#pragma once

#include "CoreMinimal.h"

class UPrimitiveComponent;

namespace OrbitalDustRing
{
	// M_GlacierRing CPD 0..3. Cloud radius is in the same local units as the ring.
	void SetEclipse(UPrimitiveComponent& Ring, const FVector& SunLocation, double CloudRadius);

	// All dimensions use the same units as the mesh. At 560 m the slab is 2 m thick.
	inline double HalfThickness(double OuterRadius) { return OuterRadius / 560.; }
	inline double GravityReach(double OuterRadius) { return 35. * HalfThickness(OuterRadius); }
}
