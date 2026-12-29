#pragma once

#include "CoreMinimal.h"
#include "Engine/PointLight.h"
#include "GameFramework/Actor.h"
#include "Orbital/Framework/OrbitalKinematics.h"
#include "OrbitalSolarSystem.generated.h"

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
