#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "InstanceDataTypes.h"
#include "OrbitalMeadowStreamer.generated.h"

class AOrbitalHabitat;
class UOrbitalLocalISM;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;

/**
 * Station-local, camera-centered cylindrical grass & flower streaming component for Oasis.
 *
 * Analogous to UE's LandscapeGrass (which only runs on planar ALandscape): streams deterministic
 * seeded tiles in O'Neill cylinder coordinates (strip, x, y) directly attached to the rotating hull
 * root, keeping full LGT_MWAM_Grass density near the player and overlapping lower-density tiers beyond.
 */
UCLASS(ClassGroup=(Orbital), meta=(BlueprintSpawnableComponent))
class EBBINGRAINBOW_API UOrbitalMeadowStreamer : public UActorComponent
{
	GENERATED_BODY()

public:
	UOrbitalMeadowStreamer();

	void InitializeForHabitat(AOrbitalHabitat* InHabitat);
	void RefreshNow(const FVector& CameraWorldLocation);
	void ClearAllTiles();

	int32 GetActiveNearGrassCount() const;
	int32 GetActiveNearFlowerCount() const;
	int32 GetActiveFineGrassCount() const;
	int32 GetActiveMidGrassCount() const;
	int32 GetActiveMidFlowerCount() const;
	int32 GetActiveFarGrassCount() const;
	int32 GetActiveFarFlowerCount() const;
	int32 GetActiveCellCount() const;
	float GetNearRadiusMeters() const { return NearRadiusMeters; }
	bool IsStreamingActive() const { return bStreamingActive; }
	bool HasLocalWindMaterials() const { return bHasLocalWindMaterials; }
	bool IsViewerInsideHabitat() const { return bViewerInsideHabitat; }
	/** Whole-habitat far tier coverage, used by the orbital smoke test. */
	int32 GetFarBuiltCellCount() const { return FarState.BuiltCells.Num(); }
	int32 GetFarDesiredCellCount() const { return FarState.DesiredCells.Num(); }
	int32 GetWholeHabitatCellCount() const;

	/** Same interior volume the HUD uses for its Oasis lighting mask. Enter uses strict interior bounds,
	 *  exit adds hysteresis so skiff flights grazing the hull never wipe & rebuild all meadow instances. */
	static constexpr double ViewerInsideHalfLengthMeters = 1090.0;
	static constexpr double ViewerInsideRadiusMeters = 460.0;
	static constexpr double ViewerExitHalfLengthMeters = 1170.0;
	static constexpr double ViewerExitRadiusMeters = 520.0;

	/** Instance cull range (cm) for the far layers that cover the whole habitat. The interior
	 *  diagonal is ~1.98 km and the engine scales instance cull distances by r.ViewDistanceScale,
	 *  so keep enough headroom for the lowest quality preset. Leaving the hull clears the layers. */
	static constexpr int32 HabitatCullStartCm = 1000000;
	static constexpr int32 HabitatCullEndCm = 1200000;

	/** Exact cylinder-surface math matching Scripts/Orbital/oasis_surface.py (all inputs/outputs: meters unless noted). */
	static double DistanceToPathMeters(double X, double Y);
	static void SampleSurfaceStatic(int32 Strip, double X, double Y, FVector& OutLocalPosCm, FVector& OutInwardNormal);
	void SampleSurface(int32 Strip, double X, double Y, FVector& OutLocalPosCm, FVector& OutInwardNormal) const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Meadow|Streaming", meta=(ClampMin="20.0", ClampMax="100.0"))
	float NearRadiusMeters = 96.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Meadow|Streaming", meta=(ClampMin="8.0", ClampMax="28.0"))
	float NearTileSizeMeters = 14.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Meadow|Streaming", meta=(ClampMin="0.0", ClampMax="60.0"))
	float FineGrassRadiusMeters = 54.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Meadow|Streaming", meta=(ClampMin="40.0", ClampMax="140.0"))
	float MidInnerRadiusMeters = 68.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Meadow|Streaming", meta=(ClampMin="90.0", ClampMax="260.0"))
	float MidOuterRadiusMeters = 205.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Meadow|Streaming", meta=(ClampMin="16.0", ClampMax="56.0"))
	float MidTileSizeMeters = 28.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Meadow|Streaming", meta=(ClampMin="90.0", ClampMax="240.0"))
	float FarInnerRadiusMeters = 155.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Meadow|Streaming", meta=(ClampMin="28.0", ClampMax="88.0"))
	float FarTileSizeMeters = 44.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Meadow|Streaming", meta=(ClampMin="0.2", ClampMax="2.0"))
	float DensityMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Meadow|Streaming", meta=(ClampMin="1", ClampMax="32"))
	int32 MaxNearTilesPerFrame = 8;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Meadow|Streaming", meta=(ClampMin="1", ClampMax="24"))
	int32 MaxMidTilesPerFrame = 6;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Meadow|Streaming", meta=(ClampMin="1", ClampMax="16"))
	int32 MaxFarTilesPerFrame = 6;

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	enum class ELayerKind : uint8
	{
		NearGrass = 0,
		NearFlower,
		FineGrass,
		MidGrass,
		MidFlower,
		FarGrass,
		FarFlower
	};

	struct FTileInstances
	{
		TArray<FPrimitiveInstanceId> Ids;
		FBox Bounds = FBox(ForceInit);
	};

	struct FVarietyLayer
	{
		ELayerKind Kind = ELayerKind::NearGrass;
		FString Name;
		TWeakObjectPtr<UStaticMesh> Mesh;
		TObjectPtr<UOrbitalLocalISM> Component = nullptr;
		float DensityPer100m2 = 30.f;
		float MinScale = 0.8f;
		float MaxScale = 1.3f;
		float PlacementJitter = 1.0f;
		bool bUseGrid = true;
		bool bRandomRotation = true;
		bool bAlignToSurface = true;
		int32 SeedSalt = 0;
		int32 FlowerSpecies = 0;
		TMap<FIntVector, FTileInstances> ActiveCells;
		int32 InstanceTotal = 0;
	};

	struct FTierState
	{
		TSet<FIntVector> BuiltCells;
		TArray<FIntVector> PendingBuild;
		TSet<FIntVector> DesiredCells;
		FVector LastCenterM = FVector::ZeroVector;
		bool bWholeHabitatCompleted = false;
	};

	void BuildSurfaceCache();
	void BuildLayers();
	void ConfigureLayerComponent(UInstancedStaticMeshComponent* Comp, UStaticMesh* Mesh, UMaterialInterface* Mat, ELayerKind Kind);
	bool GetCameraWorldLocation(FVector& OutWorldLoc) const;
	void ProjectToStrip(const FVector& LocalCm, int32& OutStrip, double& OutX, double& OutY) const;
	void ComputeDesiredCells(
		const FVector& LocalCm,
		float TileSizeM,
		float MinRadiusM,
		float MaxRadiusM,
		TSet<FIntVector>& OutDesired) const;
	void ComputeHabitatCells(float TileSizeM, TSet<FIntVector>& OutDesired) const;
	void GenerateCell(const FVarietyLayer& Layer, const FIntVector& CellKey, float TileSizeM, TArray<FTransform>& Transforms) const;
	static void ClearLayer(FVarietyLayer& Layer);
	void RemoveCell(FVarietyLayer& Layer, const FIntVector& CellKey);
	void UpdateStreaming(const FVector& CamWorld, float DeltaTime);
	void UpdateTier(
		FTierState& State,
		const FVector& LocalCm,
		float TileSizeM,
		float MinRadiusM,
		float MaxRadiusM,
		int32 MaxBuildsPerFrame,
		bool bRefresh,
		uint8 TierIndex,
		bool bWholeHabitat);

	static constexpr double RadiusM = 450.0;
	static constexpr double HalfLengthM = 880.0;
	static constexpr double SectorRad = UE_PI / 3.0;
	static constexpr int32 NX = 176;
	static constexpr int32 NA = 80;
	static constexpr double DX = (2.0 * HalfLengthM) / double(NX);
	static constexpr double DA = SectorRad / double(NA);
	static constexpr int32 NumStrips = 3;
	static constexpr int32 VertStrideX = NA + 1;
	static constexpr int32 VertsPerStrip = (NX + 1) * (NA + 1);

	TWeakObjectPtr<AOrbitalHabitat> Habitat;
	TArray<FVector3f> SurfaceVertsCm;
	TArray<FVarietyLayer> Layers;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> OwnedComponents;

	FTierState NearState;
	FTierState FineState;
	FTierState MidState;
	FTierState FarState;

	FVector LastLocalCameraCm = FVector::ZeroVector;
	bool bHasLastCamera = false;
	bool bInitialized = false;
	bool bStreamingActive = false;
	bool bViewerInsideHabitat = false;
	bool bHasLocalWindMaterials = false;
};
