#pragma once

#include "CoreMinimal.h"

class USceneComponent;
class UOrbitalTerrainMesh;
struct FOrbitalTerrain;

namespace OrbitalCalderaRift
{
	// Authored in metres in a tangent frame. The editor builds before actor scale,
	// the runtime pivot after it. Both use the same frame and relief profile.
	inline constexpr double ReferenceRadius = 264.6;
	inline const FVector Normal(0., -.8, .6);
	inline const FVector Dock(-51., -10., 6.);
	inline const FVector Lookout(26., 10., -13.);
	inline const FVector Vault(-29., 10., -29.);
	inline const FVector Core(0., 0., -ReferenceRadius);
	inline const FQuat Heart = FRotator(16, 18, 9).Quaternion();
	inline constexpr double HeartHalfSize = 41.;
	inline constexpr double WellRadius = 2.8;
	inline const FVector WellLanding(-6., 0., Vault.Z);

	struct FDescent
	{
		TArray<FVector> Path;
		int32 Junctions[3] = {};
	};
	FDescent Descent();
	bool RideWell(const FVector& SitePosition, const FTransform& SiteToWorld, FVector& Velocity, float DeltaSeconds);

	inline FTransform Frame(double RadiusCm)
	{
		return FTransform(FRotationMatrix::MakeFromZX(Normal, FVector::ForwardVector).ToQuat(),
			Normal * RadiusCm, FVector(RadiusCm / ReferenceRadius));
	}

	inline const FVector MonolithDirs[] = {
		FVector(.62, .56, .55).GetSafeNormal(), FVector(-.58, .64, -.50).GetSafeNormal(),
		FVector(.55, -.68, -.49).GetSafeNormal(), FVector(-.52, -.55, .65).GetSafeNormal()
	};
	inline const FVector Breaches[] = {
		Normal, FVector(0, .99, -.11).GetSafeNormal(), FVector(-.22, -.35, -.91).GetSafeNormal(),
		FVector(.60, .54, -.59).GetSafeNormal()
	};
	inline constexpr double ShelfRadii[] = {194., 133., 85.};
	inline const FName ShelfTag(TEXT("CalderaShelf"));

	// A ledge frame is in planet-local metres, with +X following the rim and +Z outward.
	using FLedgeVisitor = TFunctionRef<void(int32 Layer, int32 Sector, const FTransform& Ledge)>;
	void BuildShelves(USceneComponent& Parent, float RadiusCm, bool bPreview, FLedgeVisitor Decorate);
	void BuildCrust(const FOrbitalTerrain& Terrain, UOrbitalTerrainMesh& Mesh, float RadiusCm, int32 Steps);
	void Build(USceneComponent& Parent, float RadiusCm, bool bPreview);
}
