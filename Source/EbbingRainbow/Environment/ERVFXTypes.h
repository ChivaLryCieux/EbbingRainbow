#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Environment/ERPrismVFX.h"
#include "ERVFXTypes.generated.h"

class UNiagaraComponent;

/** Unified atomic Niagara primitives available across environment, enemies and weapons. */
UENUM(BlueprintType)
enum class EERVFXPrimitive : uint8
{
	Pyre       UMETA(DisplayName="Volumetric Plasma Orb (NS_Pyre)"),
	Aurum      UMETA(DisplayName="Flow Refraction Vortex (NS_Aurum)"),
	GlitchBeam UMETA(DisplayName="Glitch Flicker Beam (NS_Zipline)"),
	Mirage     UMETA(DisplayName="Refraction Field (NS_Mirage)"),
	Aureole    UMETA(DisplayName="Radial Charge Ring (NS_Aureole)"),
	Helix      UMETA(DisplayName="Helical Energy Core (NS_Helix)"),
	Lance      UMETA(DisplayName="Axial Energy Beam (NS_Lance)"),
	Cinders    UMETA(DisplayName="Drifting Embers (NS_Cinders)"),
	Petals     UMETA(DisplayName="Fluttering Energy Foils (NS_Petals)"),
	Distortion UMETA(DisplayName="Spatial Rift & Gravity Lens (NS_Distortion)"),
	Detonation UMETA(DisplayName="Layered Volumetric Blast (NS_Detonation)"),
	Plume      UMETA(DisplayName="Lit Volumetric Smoke & Dust (NS_Plume)")
};

/** Tri-tone semantic color triad (incandescent core, primary hue, light-absorbing dark shadow/smoke + iridescence). */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FERVFXPaletteColors
{
	GENERATED_BODY()

	/** Incandescent high-temperature core / specular glint highlight. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Palette")
	FLinearColor Core = FLinearColor(1.0f, 0.96f, 0.88f, 1.0f);

	/** Primary mid-tone energy hue. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Palette")
	FLinearColor Primary = FLinearColor::White;

	/** Shadow / smoke / obsidian ink contrast base; Alpha encodes default thin-film iridescence weight [0..1]. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Palette")
	FLinearColor Dark = FLinearColor(0.03f, 0.025f, 0.04f, 0.0f);
};

/** Cross-level color palettes decoupling shader algorithms from faction/theme tinting. */
UENUM(BlueprintType)
enum class EERVFXPalette : uint8
{
	Default       UMETA(DisplayName="Asset Default"),
	Custom        UMETA(DisplayName="Custom Tint"),
	SanctumGold   UMETA(DisplayName="Sanctum Gold"),
	EbbingPrism   UMETA(DisplayName="Ebbing Prism (Monochrome + Iridescent)"),
	VolcanicAmber UMETA(DisplayName="Volcanic Amber"),
	GlacierCyan   UMETA(DisplayName="Glacier Cyan"),
	VoidViolet    UMETA(DisplayName="Void Violet"),
	AlertCrimson  UMETA(DisplayName="Alert Crimson"),
	Monochrome    UMETA(DisplayName="Monochrome")
};

/** Declarative geometric layout kinds compiled into local-space FERPrismSprite batches. */
UENUM(BlueprintType)
enum class EERVFXShapeKind : uint8
{
	Point         UMETA(DisplayName="Single Point / Column"),
	Segment       UMETA(DisplayName="Two-Point Segment"),
	Ring          UMETA(DisplayName="Circular Ring"),
	Arc           UMETA(DisplayName="Circular Arc"),
	CylinderShell UMETA(DisplayName="Cylinder Cage"),
	RadialBurst   UMETA(DisplayName="Radial Cloud / Burst"),
	Cone          UMETA(DisplayName="Directional Cone Spray"),
	BoxVolume     UMETA(DisplayName="Box Ambient Volume")
};

/** Unified visual parameters shared across Prism and GlitchBeam primitives. */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FERVFXParams
{
	GENERATED_BODY()

	/** Sprite / beam width in centimetres (base 144 cm; 7 cm for Cinders). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX", meta=(ClampMin="0.1"))
	float WidthCm = 144.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX")
	EERVFXPalette Palette = EERVFXPalette::Default;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX", meta=(EditCondition="Palette==EERVFXPalette::Custom"))
	FLinearColor CustomTint = FLinearColor::White;

	/** Optional explicit core/dark override when Palette == Custom. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX", meta=(EditCondition="Palette==EERVFXPalette::Custom"))
	bool bUseCustomTriad = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX", meta=(EditCondition="Palette==EERVFXPalette::Custom && bUseCustomTriad"))
	FLinearColor CustomCore = FLinearColor(1.0f, 0.96f, 0.90f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX", meta=(EditCondition="Palette==EERVFXPalette::Custom && bUseCustomTriad"))
	FLinearColor CustomDark = FLinearColor(0.03f, 0.025f, 0.04f, 0.0f);

	/** Emissive intensity multiplier (maps to Brightness on GlitchBeam). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX", meta=(ClampMin="0.0"))
	float Gain = 1.f;

	/** Radial flow polarity (-1 = implode/collapse, 0 = neutral, +1 = explode/outward). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Dynamics", meta=(ClampMin="-1.0", ClampMax="1.0"))
	float Polarity = 1.f;

	/** Primitive-specific mode flag (e.g. Plume: 0=rising column, 1=ground dust ring; Petals: 0=swirl, 1=shatter). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Dynamics", meta=(ClampMin="0.0", ClampMax="4.0"))
	float Mode = 0.f;

	/** Normalized lifecycle progress (< 0 = continuous/looping preview, 0..1 = burst/charge progress). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Dynamics", meta=(ClampMin="-1.0", ClampMax="2.0"))
	float Progress = -1.f;

	/** Optional thin-film iridescence override (< 0 uses palette default, 0..1 overrides). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Dynamics", meta=(ClampMin="-1.0", ClampMax="1.0"))
	float Iridescence = -1.f;

	/** Deterministic per-instance phase/seed offset. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Dynamics")
	float SeedOffset = 0.f;

	/** Lateral glitch tearing strength (used by GlitchBeam, 0..2). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Glitch", meta=(ClampMin="0.0", ClampMax="2.0"))
	float Jitter = 1.f;

	/** Glitch animation cadence multiplier (used by GlitchBeam, 0..3). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Glitch", meta=(ClampMin="0.0", ClampMax="3.0"))
	float Tempo = 1.f;

	/** Optional draw cull distance in centimetres (<= 0 keeps engine default). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX", meta=(ClampMin="0.0"))
	float CullDistance = 0.f;

	FLinearColor ResolveTint() const;
	FERVFXPaletteColors ResolvePaletteColors() const;
	bool HasColorOverride() const;
};

/** Declarative geometric shape specification for recipe layers and Blueprints. */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FERVFXShapeDesc
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Shape")
	EERVFXShapeKind Kind = EERVFXShapeKind::Point;

	/** Local origin for Point/Ring/Arc/Cylinder/Burst, or segment start point for Segment. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Shape")
	FVector Center = FVector::ZeroVector;

	/** Local segment end point when Kind == Segment. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Shape")
	FVector End = FVector(0.0, 0.0, 200.0);

	/** Primary orientation axis (column axis, ring normal, cylinder axis). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Shape")
	FVector Axis = FVector::UpVector;

	/** Optional reference direction in the ring/arc plane (0-degree direction for Arc). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Shape")
	FVector ReferenceDir = FVector::ForwardVector;

	/** Outer radius in centimetres (Ring / Arc / CylinderShell / RadialBurst). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Shape", meta=(ClampMin="0.0"))
	float RadiusCm = 150.f;

	/** Inner radius in centimetres (RadialBurst). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Shape", meta=(ClampMin="0.0"))
	float MinRadiusCm = 24.f;

	/** Sprite/strand height or max burst length in centimetres. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Shape", meta=(ClampMin="0.1"))
	float HeightCm = 144.f;

	/** Minimum burst sprite length in centimetres (RadialBurst). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Shape", meta=(ClampMin="0.1"))
	float MinLengthCm = 8.f;

	/** Element count (Ring/Arc segments, CylinderShell strands, RadialBurst sprites). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Shape", meta=(ClampMin="1", ClampMax="256"))
	int32 Count = 12;

	/** Arc angular span in degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Shape")
	float StartAngleDeg = -45.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Shape")
	float EndAngleDeg = 45.f;

	/** Ring/Arc mode: true connects perimeter edges tangentially; false places outward/axial sprites. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Shape")
	bool bTangential = true;

	/** Cone half-angle in degrees (when Kind == Cone). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Shape", meta=(ClampMin="1.0", ClampMax="89.0"))
	float ConeHalfAngleDeg = 28.f;

	/** Box half-extents in centimetres (when Kind == BoxVolume). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Shape")
	FVector BoxExtentsCm = FVector(160.0, 160.0, 120.0);

	/** Deterministic visual seed for RadialBurst / Cone / BoxVolume (decoupled from gameplay RNG). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Shape")
	int32 Seed = 8346;
};

/** One atomic layer inside a composable multi-layer VFX recipe. */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FERVFXLayerSpec
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX")
	EERVFXPrimitive Primitive = EERVFXPrimitive::Aureole;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX")
	FERVFXShapeDesc Shape;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX")
	FERVFXParams Params;

	/** Optional local offset added to all generated sprite centers in this layer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX")
	FVector LocalOffset = FVector::ZeroVector;

	/** Delay before activating this layer in a timed burst (seconds). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Burst", meta=(ClampMin="0.0"))
	float DelaySeconds = 0.f;

	/** Burst lifetime in seconds (<= 0 means persistent when attached). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Burst", meta=(ClampMin="0.0"))
	float DurationSeconds = 0.f;

	/** Normalized fade-in window [0..1] during a timed burst. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Burst", meta=(ClampMin="0.0", ClampMax="1.0"))
	float FadeInFraction = 0.12f;

	/** Normalized fade-out window [0..1] at the end of a timed burst. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Burst", meta=(ClampMin="0.0", ClampMax="1.0"))
	float FadeOutFraction = 0.35f;

	/** Scale multiplier reached at the end of a timed burst (e.g. > 1 for expanding shockwaves). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Burst", meta=(ClampMin="0.05"))
	float EndScaleMultiplier = 1.f;

	/** Soft-stop linger tail after DurationSeconds (stops spawning and fades residual smoke/petals cleanly). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Burst", meta=(ClampMin="0.0"))
	float TailSeconds = 0.f;

	/** If true, calls Deactivate() instead of hard-killing when entering the tail window. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Burst")
	bool bSoftDeactivate = false;
};

/** Reusable DataAsset defining a multi-layer parametric VFX composition. */
UCLASS(BlueprintType)
class EBBINGRAINBOW_API UERVFXRecipe : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX")
	TArray<FERVFXLayerSpec> Layers;
};

/** Runtime handle owning one or more transient Niagara layers spawned as a single composition. */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FERVFXHandle
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<UNiagaraComponent>> Components;

	bool IsValid() const;
	int32 NumValidComponents() const;
	int32 NumActiveComponents() const;
};
