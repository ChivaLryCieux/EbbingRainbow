#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "OrbitalSolarSystem.generated.h"

class AOrbitalGravityZone;
class UOrbitalDetailGrid;
class UPointLightComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EOrbitalBodyKind : uint8
{
	Sun = 0,
	Planet,
	BarrelStation,
	WheelStation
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
	double SemiMajorAxis = 160000.0;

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
	float OrbitalPeriodSeconds = 180.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Orbit")
	float AxialSpinDegPerSec = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Orbit")
	float TiltPitchDeg = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Orbit")
	float TiltRollDeg = 0.f;

	/** True for spacecraft/stations whose +X axis aligns along orbital prograde tangent. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Orbit")
	bool bProgradeAttitude = false;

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
 * Central star (Sol) placed at the solar system origin.
 * Renders an animated photosphere + Fresnel corona, emits true 360-degree radial sunlight,
 * and creates a low-priority inner gravity / thermal hazard zone.
 */
UCLASS(Blueprintable, Placeable)
class EBBINGRAINBOW_API AOrbitalSunActor : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalSunActor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void EnsureRuntimeSun();
	float GetHeatAlphaAtLocation(const FVector& WorldPoint) const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Sun", meta = (ClampMin = "5000.0"))
	float SunRadius = 42000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Sun", meta = (ClampMin = "6000.0"))
	float CoronaRadius = 50500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Sun", meta = (ClampMin = "6000.0"))
	float HeatHazardRadius = 56000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Sun", meta = (ClampMin = "10000.0"))
	float GravityOuterRadius = 84000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Sun", meta = (ClampMin = "0.05"))
	float GravityScale = 0.38f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Sun", meta = (ClampMin = "0.1"))
	float LightIntensity = 9.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Sun", meta = (ClampMin = "100000.0"))
	float LightAttenuationRadius = 2500000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Sun")
	FLinearColor SunColor = FLinearColor(1.0f, 0.62f, 0.16f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Sun")
	FLinearColor LightColor = FLinearColor(1.0f, 0.93f, 0.80f);

	/** Disabled by default: a 25 km movable PointLight cubemap forces 6 full-scene VSM shadow passes every frame over orbiting planets and foliage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Sun")
	bool bCastSolarShadows = false;

private:
	void RebuildVisuals(bool bPreview);
	void ClearMeshes();

	UPROPERTY(VisibleAnywhere, Category = "Orbital|Sun")
	TObjectPtr<UPointLightComponent> SunPointLight;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> PhotosphereMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> CoronaMesh;
};

/**
 * Runtime state for one of the four orbiting celestial bodies.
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

	void AdvanceKinematics(double SimTimeSeconds, const FVector& StarCenter, double TimeScale);
	void InitializeKinematicsAt(double SimTimeSeconds, const FVector& StarCenter);
	FVector GetVelocityAtPoint(const FVector& WorldPoint, bool bIncludeSpin) const;
	bool ContainsReferencePoint(const FVector& WorldPoint, float ExtraMargin, bool bPrevious = false) const;
};
