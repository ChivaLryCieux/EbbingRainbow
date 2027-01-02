#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Environment/ERVFXTypes.h"
#include "ERVFXLibrary.generated.h"

class USceneComponent;

/**
 * Top-level unified VFX API:
 *   Primitive (8 local-array Niagara atoms)
 * x Palette   (semantic faction tints / monochrome)
 * x Geometry  (Point / Segment / Polyline / Network / Ring / Arc / CylinderShell / RadialBurst)
 * x Recipe    (multi-layer persistent compositions and timed bursts).
 */
UCLASS()
class EBBINGRAINBOW_API UERVFXLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// ---- Asset & Palette resolution ------------------------------------------------------

	UFUNCTION(BlueprintPure, Category="VFX|Unified")
	static FString ResolvePrimitiveAssetPath(EERVFXPrimitive Primitive);

	UFUNCTION(BlueprintPure, Category="VFX|Unified")
	static FLinearColor ResolvePaletteColor(EERVFXPalette Palette, FLinearColor CustomTint = FLinearColor::White);

	UFUNCTION(BlueprintPure, Category="VFX|Unified")
	static FERVFXPaletteColors ResolvePaletteTriad(EERVFXPalette Palette, FLinearColor CustomTint = FLinearColor::White);

	// ---- Geometry / Shape builders (parent-local cm, deterministic RNG) ------------------

	UFUNCTION(BlueprintPure, Category="VFX|Geometry")
	static TArray<FERPrismSprite> MakePoint(FVector Center, float HeightCm = 144.f, FVector Direction = FVector(0, 0, 1));

	UFUNCTION(BlueprintPure, Category="VFX|Geometry")
	static TArray<FERPrismSprite> MakeSegment(FVector Start, FVector End);

	UFUNCTION(BlueprintPure, Category="VFX|Geometry")
	static TArray<FERPrismSprite> MakePolyline(const TArray<FVector>& Points, bool bClosed = false);

	UFUNCTION(BlueprintPure, Category="VFX|Geometry")
	static TArray<FERPrismSprite> MakeNetwork(
		const TArray<FVector>& Vertices,
		const TArray<int32>& EdgeFromIndices,
		const TArray<int32>& EdgeToIndices);

	UFUNCTION(BlueprintPure, Category="VFX|Geometry")
	static TArray<FERPrismSprite> MakeRing(
		FVector Center,
		FVector Normal,
		float RadiusCm,
		int32 SegmentCount = 16,
		bool bTangential = true,
		float AxialHeightCm = 144.f);

	UFUNCTION(BlueprintPure, Category="VFX|Geometry")
	static TArray<FERPrismSprite> MakeArc(
		FVector Center,
		FVector Normal,
		FVector ReferenceDir,
		float RadiusCm,
		float StartAngleDeg,
		float EndAngleDeg,
		int32 SegmentCount = 12,
		bool bTangential = true,
		float AxialHeightCm = 144.f);

	UFUNCTION(BlueprintPure, Category="VFX|Geometry")
	static TArray<FERPrismSprite> MakeCylinderShell(
		FVector Center,
		FVector Axis,
		float RadiusCm,
		float HeightCm,
		int32 StrandCount = 8);

	UFUNCTION(BlueprintPure, Category="VFX|Geometry")
	static TArray<FERPrismSprite> MakeRadialBurst(
		FVector Center,
		int32 Count = 24,
		float MinRadiusCm = 24.f,
		float MaxRadiusCm = 120.f,
		float MinLengthCm = 6.f,
		float MaxLengthCm = 21.f,
		int32 Seed = 8346);

	UFUNCTION(BlueprintPure, Category="VFX|Geometry")
	static TArray<FERPrismSprite> MakeCone(
		FVector Origin,
		FVector Direction,
		float LengthCm = 260.f,
		float HalfAngleDeg = 28.f,
		int32 Count = 16,
		float MinSpriteLengthCm = 18.f,
		float MaxSpriteLengthCm = 64.f,
		int32 Seed = 8346);

	UFUNCTION(BlueprintPure, Category="VFX|Geometry")
	static TArray<FERPrismSprite> MakeBoxVolume(
		FVector Center,
		FVector HalfExtentsCm,
		FVector Axis = FVector(0, 0, 1),
		int32 Count = 18,
		float MinHeightCm = 28.f,
		float MaxHeightCm = 84.f,
		int32 Seed = 8346);

	UFUNCTION(BlueprintPure, Category="VFX|Geometry")
	static TArray<FERPrismSprite> BuildShape(const FERVFXShapeDesc& Desc);

	/** Return a scaled copy of a sprite array around Pivot (used by expanding bursts). */
	static TArray<FERPrismSprite> ScaleSpritesAround(
		TConstArrayView<FERPrismSprite> Sprites,
		const FVector& Pivot,
		float Scale);

	// ---- Unified Atomic Attach / Update --------------------------------------------------

	/** Attach any of the 8 unified primitives (including GlitchBeam / NS_Zipline). */
	UFUNCTION(BlueprintCallable, Category="VFX|Unified")
	static UNiagaraComponent* AttachPrimitive(
		USceneComponent* Parent,
		EERVFXPrimitive Primitive,
		const TArray<FERPrismSprite>& Sprites,
		const FERVFXParams& Params,
		FName ExtraTag = NAME_None);

	/** Update geometry and parameters of a component created by AttachPrimitive. */
	UFUNCTION(BlueprintCallable, Category="VFX|Unified")
	static bool UpdatePrimitive(
		UNiagaraComponent* Batch,
		const TArray<FERPrismSprite>& Sprites,
		const FERVFXParams& Params);

	// ---- Multi-layer Composable Recipes --------------------------------------------------

	UFUNCTION(BlueprintCallable, Category="VFX|Unified")
	static FERVFXHandle AttachLayers(
		USceneComponent* Parent,
		const TArray<FERVFXLayerSpec>& Layers,
		FName ExtraTag = NAME_None);

	UFUNCTION(BlueprintCallable, Category="VFX|Unified")
	static FERVFXHandle AttachRecipe(
		USceneComponent* Parent,
		const UERVFXRecipe* Recipe,
		FName ExtraTag = NAME_None);

	UFUNCTION(BlueprintCallable, Category="VFX|Unified")
	static bool UpdateHandleLayer(
		UPARAM(ref) FERVFXHandle& Handle,
		int32 LayerIndex,
		const TArray<FERPrismSprite>& Sprites,
		const FERVFXParams& Params);

	UFUNCTION(BlueprintCallable, Category="VFX|Unified")
	static void StopHandle(UPARAM(ref) FERVFXHandle& Handle, bool bDestroyComponents = true);

	// ---- Timed One-Shot Bursts (delegated to UERVFXSubsystem) ----------------------------

	UFUNCTION(BlueprintCallable, Category="VFX|Unified")
	static bool SpawnBurstLayers(
		USceneComponent* Parent,
		const TArray<FERVFXLayerSpec>& Layers,
		FName ExtraTag = NAME_None);

	UFUNCTION(BlueprintCallable, Category="VFX|Unified")
	static bool SpawnBurstRecipe(
		USceneComponent* Parent,
		const UERVFXRecipe* Recipe,
		FName ExtraTag = NAME_None);

	// ---- Built-in Cross-Domain Preset Recipe Builders ------------------------------------

	/** Environment beacon / relic / rift: Flow Vortex + Helical Core + Drifting Embers. */
	UFUNCTION(BlueprintPure, Category="VFX|Presets")
	static TArray<FERVFXLayerSpec> MakeBeaconRecipe(
		EERVFXPalette Palette = EERVFXPalette::SanctumGold,
		float Scale = 1.f);

	/** Enemy / Boss ground telegraph ring + converging ember cloud. */
	UFUNCTION(BlueprintPure, Category="VFX|Presets")
	static TArray<FERVFXLayerSpec> MakeChargeRingRecipe(
		EERVFXPalette Palette = EERVFXPalette::AlertCrimson,
		float RadiusCm = 240.f,
		float DurationSeconds = 0.f);

	/** Directed heavy beam: Axial Lance core + Glitch Flicker sheath + impact-end Embers. */
	UFUNCTION(BlueprintPure, Category="VFX|Presets")
	static TArray<FERVFXLayerSpec> MakeBeamSweepRecipe(
		FVector Start,
		FVector End,
		EERVFXPalette Palette = EERVFXPalette::AlertCrimson,
		float WidthCm = 68.f);

	/** One-shot expanding shockwave burst: Refraction wave + Radial ring + outward Embers. */
	UFUNCTION(BlueprintPure, Category="VFX|Presets")
	static TArray<FERVFXLayerSpec> MakeShockwaveBurstRecipe(
		EERVFXPalette Palette = EERVFXPalette::VolcanicAmber,
		float StartRadiusCm = 90.f,
		float EndRadiusCm = 420.f,
		float DurationSeconds = 0.65f);

	/** Layered AAA detonation: impact-frame blast core + chromatic distortion + billowing smoke + tumbling foils. */
	UFUNCTION(BlueprintPure, Category="VFX|Presets")
	static TArray<FERVFXLayerSpec> MakeDetonationRecipe(
		EERVFXPalette Palette = EERVFXPalette::VolcanicAmber,
		float RadiusCm = 220.f,
		float DurationSeconds = 1.4f);

	/** Imploding gravity singularity / void rift: dark-core chromatic lens + inward foils + swirling mist. */
	UFUNCTION(BlueprintPure, Category="VFX|Presets")
	static TArray<FERVFXLayerSpec> MakeSingularityRecipe(
		EERVFXPalette Palette = EERVFXPalette::EbbingPrism,
		float RadiusCm = 190.f);

	/** Room-scale environmental ambient drift: fluttering energy foils + subtle lit volumetric haze. */
	UFUNCTION(BlueprintPure, Category="VFX|Presets")
	static TArray<FERVFXLayerSpec> MakeAmbientDriftRecipe(
		EERVFXPalette Palette = EERVFXPalette::SanctumGold,
		FVector HalfExtentsCm = FVector(280.0, 280.0, 160.0),
		int32 Count = 6);
};
