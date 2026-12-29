#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrbitalGravityZone.generated.h"

class AOrbitalGravityZone;
class UBoxComponent;

UENUM(BlueprintType)
enum class EOrbitalGravityShape : uint8
{
	DirectionalBox = 0,
	SphericalPoint,
	CentrifugalRing,
	CubeSurface
};

struct FOrbitalGravitySample
{
	bool bHasGravity = false;
	bool bKeepSixDof = false;
	FVector GravityDir = FVector::ZeroVector;
	float GravityScale = 0.f;
	float SurfaceAltitude = 0.f;
	int32 Priority = 0;
	EOrbitalGravityShape Shape = EOrbitalGravityShape::DirectionalBox;
	TWeakObjectPtr<AOrbitalGravityZone> SourceZone;
};

/**
 * Universal orbital gravity field supporting Directional Box (station modules),
 * Spherical Point-Source (landable mini-planets), and Centrifugal Ring (rotating habitats).
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalGravityZone : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalGravityZone();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void ConfigureZone(
		const FVector& InExtent,
		const FVector& InLocalGravityDir,
		float InGravityScale,
		int32 InPriority,
		const FString& InLabel,
		const FLinearColor& InAccent);

	// A regular octagonal cabin in the YZ plane. Direction can change without rotating the volume.
	void SetCabinDown(const FVector& Down) { bOctagonalCabin = true; LocalGravityDir = Down.GetSafeNormal(); }

	void ConfigureSphereZone(
		float InSurfaceRadius,
		float InOuterRadius,
		float InGravityScale,
		int32 InPriority,
		const FString& InLabel,
		const FLinearColor& InAccent,
		bool bInInvertRadial = false);

	// Optional attraction to the midplane of a spherical body's annular belt, in body space.
	void ConfigureDustRing(
		const FVector& LocalNormal,
		float InnerCm,
		float OuterCm,
		float StrengthG,
		float HalfThicknessCm,
		float GravityReachCm);

	// Optional procedural surface height offset query (body-local unit vector -> signed offset in cm).
	void SetSurfaceOffsetProvider(TFunction<float(const FVector&)> InProvider, bool bInHasInteriorRift = false);
	bool HasInteriorRift() const { return bHasInteriorRift; }
	bool IsOctagonalCabin() const { return bOctagonalCabin; }

	void ConfigureRingZone(
		float InInnerRadius,
		float InOuterRadius,
		float InHalfWidth,
		float InGravityScale,
		int32 InPriority,
		const FString& InLabel,
		const FLinearColor& InAccent,
		bool bInInvertRadial = false);

	void ConfigureCubeSurfaceZone(
		float InInnerHalf,
		float InSurfaceHalf,
		float InOuterHalf,
		float InTrenchHalf,
		float InGravityScale,
		int32 InPriority,
		const FString& InLabel,
		const FLinearColor& InAccent,
		float InFalloffStartHalf = -1.f);

	bool SampleGravityAtPoint(const FVector& WorldPoint, FOrbitalGravitySample& OutSample, float BoundaryMargin = 0.f) const;
	bool ContainsWorldPoint(const FVector& WorldPoint) const;
	FVector GetWorldGravityDirection() const;

	void SetKeepSixDofOnFoot(bool bKeep) { bKeepSixDofOnFoot = bKeep; }
	bool ShouldKeepSixDofOnFoot() const { return bKeepSixDofOnFoot; }
	float GetExitHysteresisMargin() const;
	double GetBoundingSphereRadiusSquared() const;

	EOrbitalGravityShape GetShape() const { return Shape; }
	float GetGravityScale() const { return GravityScale; }
	float GetSurfaceRadius() const { return SurfaceRadius; }
	float GetSurfaceRadiusAt(const FVector& LocalUnit) const
	{
		return SurfaceRadius + (SurfaceOffsetProvider ? SurfaceOffsetProvider(LocalUnit) : 0.f);
	}
	float GetSurfaceRadiusAtWorld(const FVector& WorldUnit) const { return GetSurfaceRadiusAt(GetActorQuat().UnrotateVector(WorldUnit)); }
	float GetRingOuterRadius() const { return RingOuterRadius; }
	float GetRingInnerRadius() const { return RingInnerRadius; }
	float GetOuterRadius() const { return OuterRadius; }
	int32 GetPriority() const { return Priority; }
	const FString& GetZoneLabel() const { return ZoneLabel; }
	const FLinearColor& GetAccentColor() const { return AccentColor; }
	const FVector& GetBoxExtent() const { return BoxExtent; }

private:
	bool bOctagonalCabin = false;
	FVector DustNormal = FVector::ZeroVector;
	float DustInner = 0.f;
	float DustOuter = 0.f;
	float DustStrengthG = 0.f;
	float DustHalfThickness = 0.f;
	float DustGravityReach = 0.f;

	TFunction<float(const FVector&)> SurfaceOffsetProvider;
	bool bHasInteriorRift = false;
	void RegisterWithSubsystem();

	UPROPERTY(VisibleAnywhere, Category = "Orbital")
	TObjectPtr<UBoxComponent> VolumeBox;

	UPROPERTY(EditAnywhere, Category = "Orbital")
	EOrbitalGravityShape Shape = EOrbitalGravityShape::DirectionalBox;

	UPROPERTY(EditAnywhere, Category = "Orbital")
	FVector BoxExtent = FVector(900.f, 550.f, 270.f);

	UPROPERTY(EditAnywhere, Category = "Orbital")
	FVector LocalGravityDir = FVector(0.f, 0.f, -1.f);

	UPROPERTY(EditAnywhere, Category = "Orbital")
	float SurfaceRadius = 1500.f;

	UPROPERTY(EditAnywhere, Category = "Orbital")
	float OuterRadius = 3000.f;

	UPROPERTY(EditAnywhere, Category = "Orbital")
	float RingInnerRadius = 1000.f;

	UPROPERTY(EditAnywhere, Category = "Orbital")
	float RingOuterRadius = 1600.f;

	UPROPERTY(EditAnywhere, Category = "Orbital")
	float RingHalfWidth = 400.f;

	UPROPERTY(EditAnywhere, Category = "Orbital")
	float CubeInnerHalf = 37800.f;

	UPROPERTY(EditAnywhere, Category = "Orbital")
	float CubeSurfaceHalf = 40000.f;

	UPROPERTY(EditAnywhere, Category = "Orbital")
	float CubeFalloffStartHalf = 56000.f;

	UPROPERTY(EditAnywhere, Category = "Orbital")
	float CubeOuterHalf = 96000.f;

	UPROPERTY(EditAnywhere, Category = "Orbital")
	float CubeTrenchHalf = 300.f;

	UPROPERTY(EditAnywhere, Category = "Orbital")
	bool bInvertRadial = false;

	UPROPERTY(EditAnywhere, Category = "Orbital")
	bool bKeepSixDofOnFoot = false;

	UPROPERTY(EditAnywhere, Category = "Orbital")
	float GravityScale = 1.25f;

	UPROPERTY(EditAnywhere, Category = "Orbital")
	int32 Priority = 0;

	UPROPERTY(EditAnywhere, Category = "Orbital")
	FString ZoneLabel = TEXT("空域");

	UPROPERTY(EditAnywhere, Category = "Orbital")
	FLinearColor AccentColor = FLinearColor(0.18f, 0.85f, 1.0f);
};
