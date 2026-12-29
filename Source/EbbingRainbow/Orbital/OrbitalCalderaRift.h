#pragma once

#include "CoreMinimal.h"

class USceneComponent;
class AOrbitalPlanetActor;
class UMaterialInstanceDynamic;
class UOrbitalTerrainMesh;
struct FOrbitalTerrain;

namespace OrbitalCalderaRift
{
	// Authored in metres in a tangent frame. The editor builds before actor scale,
	// the runtime pivot after it. Both use the same frame and relief profile.
	inline constexpr double ReferenceRadius = 264.6;
	inline const FVector Normal(0., -.8, .6);
	inline const FVector VentDir = Normal;
	inline constexpr double VentCutRadiusM = 16.0;
	inline constexpr double VentRimRadiusM = 11.5;
	inline constexpr double VentOpeningRadiusM = 6.8;
	inline constexpr double VentDepthM = 38.0;
	inline constexpr double VentLatchDepthM = 6.0;
	inline constexpr double VentLatchRadiusM = 10.0;

	inline const FVector Dock(-51., -10., 6.);
	inline const FVector Lookout(26., 10., -13.);
	inline const FVector Vault(-29., 10., -29.);
	inline const FVector Core(0., 0., -ReferenceRadius);
	inline const FQuat Heart = FRotator(16, 18, 9).Quaternion();
	inline constexpr double HeartHalfSize = 41.;
	inline constexpr double WellRadius = 2.8;
	inline const FVector WellLanding(-6., 0., Vault.Z);

	// Four-layer shattered structure: 3 concentric fractured Voronoi shells + tilted cube core.
	inline constexpr double ShellRadii[] = {264.6, 192.0, 128.0};

	// A3 movable tectonic slab & docking bridge (120s cycle, site metres).
	inline constexpr double ShiftCycleSeconds = 120.;
	inline const FVector ShiftSpurEnd(26., -16.6, -13.);
	inline const FVector ShiftTopCenter(26., -21.7, -13.);
	inline const FVector ShiftBottomCenter(26., -22.5, -27.);
	inline constexpr double ShiftBottomYawDeg = 10.;
	inline constexpr double ShiftDeckHalf = 5.;
	inline constexpr double ShiftBridgeLength = 6.;

	inline FTransform ShiftBalconyFrame()
	{
		const FQuat Q(FVector::UpVector, FMath::DegreesToRadians(ShiftBottomYawDeg));
		const FVector BridgeTip = ShiftBottomCenter + Q.RotateVector({ShiftDeckHalf + ShiftBridgeLength, 0., 0.});
		return FTransform(Q, BridgeTip + Q.RotateVector({5.6, 0., 0.}));
	}

	inline TArray<FVector> ShiftDetourPath()
	{
		const FTransform Balcony = ShiftBalconyFrame();
		return {
			Balcony.GetTranslation(),
			{43., -24.5, -27.},   // Balcony south exit
			{43., -36., -20.},    // MidLanding west edge (Ramp 1: 11.5m run, 7m rise)
			{43., -39., -20.},    // MidLanding west center
			{50., -39., -20.},    // MidLanding east center
			{50., -36., -20.},    // MidLanding east edge
			{50., -13., -13.},    // UpperTurn south edge (Ramp 2: 23m run, 7m rise)
			{50., -10., -13.},    // UpperTurn center
			{30., -10., -13.}     // Lookout east edge (flat Ramp 3)
		};
	}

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
	inline const FVector Layer0Breaches[] = {
		Breaches[0], Breaches[1], Breaches[2], Breaches[3]
	};
	// Offset >= 45 deg from every Layer0 breach so Layer0 openings never reveal the core directly.
	inline const FVector Layer1Breaches[] = {
		FVector( 0.76, -0.45,  0.47).GetSafeNormal(),
		FVector(-0.76,  0.42,  0.50).GetSafeNormal(),
		FVector( 0.68, -0.48, -0.55).GetSafeNormal(),
		FVector(-0.82, -0.36, -0.44).GetSafeNormal()
	};
	// Offset >= 44 deg from both Layer0 and Layer1 breaches.
	inline const FVector Layer2Breaches[] = {
		FVector( 0.88,  0.32,  0.35).GetSafeNormal(),
		FVector(-0.18,  0.22,  0.96).GetSafeNormal(),
		FVector(-0.08, -0.94, -0.33).GetSafeNormal()
	};
	inline constexpr double ShelfRadii[] = {192., 128., 85.};
	inline const FName ShelfTag(TEXT("CalderaShelf"));
	inline const FName SolidTag(TEXT("CalderaSolid"));
	inline const FName Shell0Tag(TEXT("CalderaShell0"));
	inline const FName ChapelTag(TEXT("CalderaChapel"));
	inline const FName ChapelGlassTag(TEXT("CalderaChapelGlass"));

	inline const FName Shell1Tag(TEXT("CalderaShell1"));
	inline const FName Shell2Tag(TEXT("CalderaShell2"));
	inline const FName BreachPlugTag(TEXT("CalderaBreachPlug"));
	inline const FName CoreTag(TEXT("CalderaCore"));
	inline const FName IntactTag(TEXT("CalderaIntact"));
	inline const FName VentTag(TEXT("CalderaVent"));

	struct FShell0PlateAnim
	{
		FVector SiteDir = FVector::UpVector;
		FVector TiltAxis = FVector::ForwardVector;
		double LiftM = 0.0;
		double TiltDeg = 0.0;
		bool bIsAnchor = false;
		bool bIsBreachPlug = false;
	};

	FTransform ComputeShell0PlateTransform(const FShell0PlateAnim& Data, float RadiusCm, float Alpha);

	void BuildIntactSurface(const FOrbitalTerrain& Terrain, UOrbitalTerrainMesh& Mesh, float RadiusCm, int32 Steps, bool bCreateCollision = true);
	void BuildIntactVentDetails(USceneComponent& Parent, const FOrbitalTerrain& Terrain, float RadiusCm, bool bPreview,
		UMaterialInstanceDynamic** OutVentGlowMID = nullptr);
	void BuildShell0Plates(const FOrbitalTerrain& Terrain, USceneComponent& Parent, float RadiusCm, int32 Steps,
		bool bPreview, bool bStartShattered,
		TArray<UOrbitalTerrainMesh*>& OutPlates,
		TArray<FShell0PlateAnim>& OutAnimData,
		TArray<UMaterialInstanceDynamic*>* OutMIDs = nullptr);
	void BuildInnerShellClusters(int32 LayerIndex, USceneComponent& Parent, float RadiusCm, bool bPreview,
		TArray<UOrbitalTerrainMesh*>& OutClusters,
		TArray<FVector>& OutClusterDirs,
		TArray<UMaterialInstanceDynamic*>* OutMIDs = nullptr);
	void BuildCrackWeb(const FOrbitalTerrain& Terrain, USceneComponent& Parent, float RadiusCm, bool bPreview,
		UMaterialInstanceDynamic*& OutCrackMID);
	void BuildShatteredCoreAndDebris(USceneComponent& CoreParent, USceneComponent& DebrisParent, float RadiusCm, bool bPreview);

	// A ledge frame is in planet-local metres, with +X following the rim and +Z outward.
	using FLedgeVisitor = TFunctionRef<void(int32 Layer, int32 Sector, const FTransform& Ledge)>;
	void BuildShelves(USceneComponent& Parent, float RadiusCm, bool bPreview, FLedgeVisitor Decorate);
	void BuildCrust(const FOrbitalTerrain& Terrain, UOrbitalTerrainMesh& Mesh, float RadiusCm, int32 Steps);
	void Build(USceneComponent& Parent, float RadiusCm, bool bPreview);
}
