#pragma once

#include "CoreMinimal.h"

class USceneComponent;
class UOrbitalTerrainMesh;

namespace OrbitalGlacierSite
{
	inline constexpr double ReferenceRadius = 445.5;
	inline constexpr double OuterRadiusM = 810.0;
	inline const FVector SiteNormal = FVector(0.42, -0.58, 0.70).GetSafeNormal();
	inline constexpr double TidePeriodSeconds = 180.0;
	inline constexpr double LowTideHeightM = 10.0;
	inline constexpr double HighTideHeightM = 60.0;
	// Cloud top and the local 10-60 m fog tide are independent. All distances are in design metres.
	inline constexpr double LowShellRadiusM = ReferenceRadius + 231.75;
	inline constexpr double HighShellRadiusM = ReferenceRadius + 246.75;
	inline constexpr double CloudPreviewRadiusM = LowShellRadiusM;
	inline constexpr double StreamerRiseM = 16.0;
	inline constexpr double StreamerBobM = 1.5;
	inline constexpr float MinRingInnerM = float(HighShellRadiusM) + 10.f;
	inline constexpr float MinRingWidthM = 10.f;
	inline constexpr double HighCloudBottomM = 707.25; // radial from planet center
	inline constexpr double HighCloudTopM = 760.25;    // radial from planet center

	// Site-frame anchors (metres; origin sits on local terrain surface, +Z points radially outward).
	inline const FVector CloudPad(-38., 0., 66.);
	inline const FVector MainTower(0., 0., 0.);
	inline const FVector CrossBridgeMid(22., 0., 38.);
	inline const FVector SecondTower(44., 0., 0.);
	inline const FVector CityPlaza(18., 20., 6.);
	inline const FVector LeewardPad(-24., -26., 6.);
	inline const FVector IceRuin(26., -42., 2.);
	inline const FVector AerialIslandA(34., -36., 47.);
	inline const FVector AerialIslandB(56., -18., 54.);

	inline FTransform Frame(double GroundRadiusCm, double ScaleRadiusCm)
	{
		return FTransform(
			FRotationMatrix::MakeFromZX(SiteNormal, FVector::ForwardVector).ToQuat(),
			SiteNormal * GroundRadiusCm,
			FVector(ScaleRadiusCm / ReferenceRadius));
	}

	struct FGlacierTideState
	{
		double CycleTime = 0.0;
		int32 Phase = 0;          // 0 Low [0,60), 1 Rising [60,95), 2 High [95,135), 3 Receding [135,180)
		double TideAlpha = 0.0;   // 0 low tide .. 1 high tide
		double TideHeightM = LowTideHeightM;
		float VerticalFlow = 0.f; // +1 peak updraft, -1 peak downdraft
		float StormAlpha = 0.08f; // 0.08 calm .. 1.0 peak storm
	};

	inline double ShellRadiusCm(double SurfaceCm, const FGlacierTideState& Tide)
	{
		return FMath::Lerp(LowShellRadiusM, HighShellRadiusM, Tide.TideAlpha) * SurfaceCm / ReferenceRadius;
	}

	struct FGlacierAtmosphereSample
	{
		bool bInAtmosphere = false;
		float DensityAlpha = 0.f;
		float DragRate = 0.f;
		float ShelterAlpha = 0.f;
		FVector WindVelocityLocalCm = FVector::ZeroVector;
	};

	FGlacierTideState EvaluateTide(double SimTimeSeconds);

	FGlacierAtmosphereSample SampleAtmosphere(
		const FVector& PlanetLocalCm,
		double SurfaceRadiusCm,
		double GroundRadiusCm,
		double OuterRadiusCm,
		double SimTimeSeconds);

	// Retreat stair waypoints on MainTower (site metres, from Z=6 up to CloudPad).
	TArray<FVector> RetreatStairPath();

	void Build(USceneComponent& Parent, float SurfaceRadiusCm, float GroundRadiusCm, UOrbitalTerrainMesh& Terrain, bool bPreview);
}
