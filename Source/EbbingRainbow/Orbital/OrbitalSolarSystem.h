#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "Engine/PointLight.h"
#include "OrbitalSolarSystem.generated.h"

class AOrbitalGravityZone;
class UOrbitalDetailGrid;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * Lighting profile shared by the editor-authored orbital light rig and the headless smoke checks.
 * The solar-system distances are compressed (1 UU = 1 cm, Oasis orbits at 15.5 km), so the key light
 * is calibrated in candelas against the legacy exposure: 2.25e9 cd gives ~9.36 lx at Oasis rather than
 * the ~127,000 lx of a true 1 AU sun. Everything else is physically based: inverse-square falloff,
 * a 5778 K blackbody tint, and a compact effective emitter within the visible photosphere.
 */
namespace OrbitalLighting
{
	inline constexpr float SolarKeyCandelas = 2.25e9f;
	inline constexpr float SolarKeyAttenuationRadius = 25000000.f;
	inline constexpr float PhotosphereRadius = 225000.f;
	// At Caldera a full-disc source subtends ~33 degrees and loses ground shadows.
	inline constexpr float SolarKeySourceRadius = 60000.f;
	inline constexpr float SolarKeyTemperatureKelvin = 5778.f;

	inline constexpr float HabitatAxialCandelas = 30000.f;
	inline constexpr float HabitatAxialAttenuationRadius = 85000.f;
	inline constexpr float HabitatAxialTemperatureKelvin = 6800.f;
	inline constexpr float HabitatAxialLength = 28000.f;
	inline constexpr float HabitatAxialRadius = 360.f;

	inline constexpr float TargetGlowCandelas = 6.f;
	inline constexpr float LocalLampCandelas = 11.f;

	// Space frames are mostly black; keep the auto-exposure floor high enough that histogram
	// metering cannot open up the few lit pixels and wash out the solar terminator.
	inline constexpr float OrbitalExposureMinEV100 = 2.0f;
	inline constexpr float OrbitalExposureMaxEV100 = 4.0f;
}

UENUM(BlueprintType)
enum class EOrbitalBodyKind : uint8
{
	Sun = 0,
	Planet,
	BarrelStation,
	WheelStation,
	Reliquary,
	Satellite
};

/**
 * Analytical 3D Keplerian ellipse + axial spin configuration for each orbital body.
 */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FOrbitalKeplerOrbit
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Orbit")
	int32 OrbitIndex = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Orbit", meta = (ClampMin = "10000.0"))
	double SemiMajorAxis = 800000.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Orbit", meta = (ClampMin = "0.0", ClampMax = "0.45"))
	float Eccentricity = 0.04f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Orbit", meta = (ClampMin = "-45.0", ClampMax = "45.0"))
	float InclinationDeg = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Orbit")
	float AscendingNodeDeg = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Orbit")
	float ArgPeriapsisDeg = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Orbit")
	float InitialMeanAnomalyDeg = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Orbit", meta = (ClampMin = "10.0"))
	float OrbitalPeriodSeconds = 900.f;

	/** 每模拟秒转过的角度。0 停止自转，负数反转。赤砾星可在 PIE 运行中调节，公转周期保持不变。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Orbit",
		meta = (DisplayName = "自转速率 (°/s)", UIMin = "-5", UIMax = "5", Delta = "0.05"))
	float AxialSpinDegPerSec = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Orbit")
	float TiltPitchDeg = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Orbit")
	float TiltRollDeg = 0.f;

	/** True for spacecraft/stations whose +X axis aligns along orbital prograde tangent. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Orbit")
	bool bProgradeAttitude = false;

	/** True for stations whose +X axis points radially away from the star, so the local -X long truss end always faces the star. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Orbit")
	bool bRadialAttitude = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Orbit")
	FRotator AttitudeOffset = FRotator::ZeroRotator;

	void EvaluatePositionAndVelocity(
		double SimTimeSeconds,
		const FVector& StarCenter,
		FVector& OutPosition,
		FVector& OutVelocity,
		double* OutTangentRate = nullptr) const;

	FTransform EvaluateTransform(double SimTimeSeconds, const FVector& StarCenter,
		FVector* OutVelocity = nullptr, FVector* OutAngularVelocity = nullptr) const;

	void SampleOrbitPath(const FVector& StarCenter, int32 NumSamples, TArray<FVector>& OutPoints) const;
};

/**
 * Optional Outliner component allowing any placed StaticMeshActor (e.g., Meridian) to carry editable orbit parameters.
 */
UCLASS(ClassGroup = (Orbital), meta = (BlueprintSpawnableComponent))
class EBBINGRAINBOW_API UOrbitalOrbitComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Orbit")
	FOrbitalKeplerOrbit Orbit;
};

/**
 * Lightweight movable pivot actor owning all attached components/actors for one orbiting body.
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalOrbitPivot : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalOrbitPivot();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Orbital")
	TObjectPtr<UOrbitalDetailGrid> DetailGrid;

	int32 BodyIndex = INDEX_NONE;
};

/**
 * Central star (Languen V / 阑宿五) placed at the solar system origin.
 * Renders a procedural black-red photosphere plus a camera-facing corona / flare billboard and owns
 * the inner gravity / thermal hazard zone. The key light is the separate, editor-authored
 * AOrbitalSolarPointLight attached to this actor.
 */
UCLASS(Blueprintable, Placeable)
class EBBINGRAINBOW_API AOrbitalSunActor : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalSunActor();
	virtual void PostRegisterAllComponents() override;

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void EnsureRuntimeSun();
	float GetHeatAlphaAtLocation(const FVector& WorldPoint) const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Sun", meta = (ClampMin = "5000.0"))
	float SunRadius = OrbitalLighting::PhotosphereRadius;

	/** Outer radius of the corona / flare billboard; the glow reaches exactly zero there. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Sun", meta = (ClampMin = "6000.0"))
	float HaloRadius = 600000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Sun", meta = (ClampMin = "6000.0"))
	float HeatHazardRadius = 300000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Sun", meta = (ClampMin = "10000.0"))
	float GravityOuterRadius = 450000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Sun", meta = (ClampMin = "0.05"))
	float GravityScale = 0.38f;

	/** Tint used by the HUD waypoint marker for Languen V (阑宿五); the rendered star is material driven. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Sun")
	FLinearColor SunColor = FLinearColor(1.0f, 0.28f, 0.10f);

private:
	void RebuildVisuals();

	UPROPERTY(VisibleAnywhere, Category = "Orbital|Sun")
	TObjectPtr<UStaticMeshComponent> PhotosphereMesh;

	/** Camera-facing corona + flare billboard (the plane is rotated in the material's vertex shader). */
	UPROPERTY(VisibleAnywhere, Category = "Orbital|Sun")
	TObjectPtr<UStaticMeshComponent> CoronaMesh;
};

/**
 * Editor-authored key light placed at Languen V (阑宿五). It is a real APointLight Actor in Lvl_Cosmos
 * (not a component created by the PIE builder), using inverse-square falloff in candelas,
 * a 5778 K blackbody tint, and a shadow source smaller than the visible photosphere.
 * Movable geometry casts dynamic shadows from the central star across all orbits.
 */
UCLASS(Blueprintable, Placeable)
class EBBINGRAINBOW_API AOrbitalSolarPointLight : public APointLight
{
	GENERATED_BODY()

public:
	AOrbitalSolarPointLight(const FObjectInitializer& ObjectInitializer);
};

/**
 * Runtime state for one orbiting celestial body.
 */
struct FOrbitalBodyRuntime
{
	int32 BodyIndex = INDEX_NONE;
	EOrbitalBodyKind BodyKind = EOrbitalBodyKind::Planet;
	FString Label;
	FLinearColor AccentColor = FLinearColor::White;
	FOrbitalKeplerOrbit Orbit;

	TObjectPtr<AOrbitalOrbitPivot> Pivot = nullptr;
	TWeakObjectPtr<AActor> PrimaryActor;
	TWeakObjectPtr<AOrbitalGravityZone> PrimaryZone;
	TArray<TWeakObjectPtr<AOrbitalGravityZone>> Zones;

	/** Outer radius (or cylindrical envelope) within which a pilot enters this body's orbital reference frame. */
	float FrameCaptureRadius = 60000.f;
	float CylinderHalfLength = 0.f;
	bool bCylindricalFrame = false;

	FTransform PrevTransform = FTransform::Identity;
	FTransform CurrTransform = FTransform::Identity;
	FVector LinearVelocity = FVector::ZeroVector;
	FVector AngularVelocityWorld = FVector::ZeroVector;

	void SyncCalderaSpin(double FrameStartSeconds);
	void AdvanceKinematics(double SimTimeSeconds, const FVector& StarCenter, double TimeScale);
	void InitializeKinematicsAt(double SimTimeSeconds, const FVector& StarCenter);
	FVector GetVelocityAtPoint(const FVector& WorldPoint, bool bIncludeSpin) const;
	bool ContainsReferencePoint(const FVector& WorldPoint, float ExtraMargin, bool bPrevious = false) const;
};
