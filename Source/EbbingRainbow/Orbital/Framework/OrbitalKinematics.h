#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "OrbitalKinematics.generated.h"

class AOrbitalGravityZone;
class UOrbitalDetailGrid;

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
 * Analytical 3D Keplerian ellipse + axial spin configuration for an orbiting body.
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

	/** 每模拟秒转过的角度。0 停止自转，负数反转。可在 PIE 运行中调节，公转周期保持不变。 */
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

	/** True for stations whose +X axis points radially away from the star. */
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
 * Optional Outliner component allowing any placed actor to carry editable orbit parameters.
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

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Orbital")
	TObjectPtr<UOrbitalDetailGrid> DetailGrid;

	int32 BodyIndex = INDEX_NONE;
};

/**
 * Runtime state for one orbiting celestial body.
 */
struct EBBINGRAINBOW_API FOrbitalBodyRuntime
{
	int32 BodyIndex = INDEX_NONE;
	EOrbitalBodyKind BodyKind = EOrbitalBodyKind::Planet;
	FString Label;
	FLinearColor AccentColor = FLinearColor::White;
	FOrbitalKeplerOrbit Orbit;

	TWeakObjectPtr<AOrbitalOrbitPivot> Pivot;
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

	/** Smoothly rebase runtime axial spin rate at FrameStartSeconds without causing an orientation jump. */
	void RebaseAxialSpinRate(float NewRateDegPerSec, double FrameStartSeconds);
	void AdvanceKinematics(double SimTimeSeconds, const FVector& StarCenter, double TimeScale);
	void InitializeKinematicsAt(double SimTimeSeconds, const FVector& StarCenter);
	FVector GetVelocityAtPoint(const FVector& WorldPoint, bool bIncludeSpin) const;
	bool ContainsReferencePoint(const FVector& WorldPoint, float ExtraMargin, bool bPrevious = false) const;
};
