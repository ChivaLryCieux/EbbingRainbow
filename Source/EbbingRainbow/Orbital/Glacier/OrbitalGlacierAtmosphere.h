#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Orbital/Glacier/OrbitalGlacierSite.h"
#include "OrbitalGlacierAtmosphere.generated.h"

class UBoxComponent;
class UMaterialInstanceDynamic;
class UOrbitalLocalISM;
class UPostProcessComponent;
class UPrimitiveComponent;
class UStaticMeshComponent;

/**
 * Glacier atmosphere controller:
 * owns the bounded spherical-shell fog post-process, distant storm-eye cloud shell,
 * tidal fog density, ice-crystal airflow streamers, and high-tide storm arcs.
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalGlacierAtmosphere : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalGlacierAtmosphere();

	void Configure(float InSurfaceRadiusCm, float InGroundRadiusCm, float InOuterRadiusCm);
	void BindDustRing(UPrimitiveComponent* Ring, const FVector& SunLocation);
	void BindOcean(UPrimitiveComponent* Surface) { Ocean = Surface; }
	void Update(double SimTimeSeconds, const FVector& SunWorldLocation, const FVector& ViewerWorldLocation);

	OrbitalGlacierSite::FGlacierAtmosphereSample SampleAtWorld(const FVector& WorldPoint, double SimTimeSeconds) const;
	bool HasLocalEffect() const;

	// Runtime and the transient low-tide preview use the same bounded blendable.
	static UPostProcessComponent* CreateMist(UBoxComponent& Bounds, bool bPreview, UMaterialInstanceDynamic*& OutMist);
	static void UpdateMist(UMaterialInstanceDynamic& Mist, const FTransform& Planet, const FVector& SunLocation,
		double SurfaceCm, double GroundCm, double OuterCm, const OrbitalGlacierSite::FGlacierTideState& Tide);

	double GetTideRadiusCm() const
	{
		return GroundRadiusCm + LastTide.TideHeightM * SurfaceRadiusCm / OrbitalGlacierSite::ReferenceRadius;
	}
	double GetCloudShellRadiusCm() const
	{
		return OrbitalGlacierSite::ShellRadiusCm(SurfaceRadiusCm, LastTide);
	}
	float GetSurfaceRadiusCm() const { return SurfaceRadiusCm; }
	float GetGroundRadiusCm() const { return GroundRadiusCm; }
	float GetOuterRadiusCm() const { return OuterRadiusCm; }
	OrbitalGlacierSite::FGlacierTideState GetLastTide() const { return LastTide; }

private:
	TWeakObjectPtr<UPrimitiveComponent> DustRing;
	TWeakObjectPtr<UPrimitiveComponent> Ocean;
	float SurfaceRadiusCm = float(OrbitalGlacierSite::ReferenceRadius * 100.);
	float GroundRadiusCm = SurfaceRadiusCm;
	float OuterRadiusCm = float(OrbitalGlacierSite::OuterRadiusM * 100.);
	double LastCloudShellScale = -1.0;
	OrbitalGlacierSite::FGlacierTideState LastTide;

	UPROPERTY(VisibleAnywhere, Category = "Glacier")
	TObjectPtr<UBoxComponent> AtmoBounds;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UPostProcessComponent> Volume;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UMaterialInstanceDynamic> MistMID;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UStaticMeshComponent> CloudShellMesh;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<USceneComponent> StreamerRoot;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UOrbitalLocalISM> IceStreamers;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UMaterialInstanceDynamic> StreamerMID;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UOrbitalLocalISM> StormArcs;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UMaterialInstanceDynamic> StormArcMID;
};
