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
 * rising/falling tidal cloud sea, ice-crystal airflow streamers, and high-tide storm arcs.
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalGlacierAtmosphere : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalGlacierAtmosphere();

	void Configure(float InSurfaceRadiusCm, float InGroundRadiusCm, float InOuterRadiusCm);
	void BindDustRing(UPrimitiveComponent* Ring, const FVector& SunLocation);
	void Update(double SimTimeSeconds, const FVector& SunWorldLocation, const FVector& ViewerWorldLocation);

	OrbitalGlacierSite::FGlacierAtmosphereSample SampleAtWorld(const FVector& WorldPoint, double SimTimeSeconds) const;
	bool HasLocalEffect() const;

	// Runtime and the transient low-tide preview use the same bounded blendable.
	static UPostProcessComponent* CreateMist(UBoxComponent& Bounds, bool bPreview, UMaterialInstanceDynamic*& OutMist);
	static void UpdateMist(UMaterialInstanceDynamic& Mist, const FTransform& Planet, const FVector& SunLocation,
		double SurfaceCm, double GroundCm, double OuterCm, const OrbitalGlacierSite::FGlacierTideState& Tide);

	float GetCurrentCloudSeaRadiusCm() const { return CurrentCloudSeaRadiusCm; }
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
	float SurfaceRadiusCm = 22275.f;
	float GroundRadiusCm = 22275.f;
	float OuterRadiusCm = 43200.f;
	float CurrentCloudSeaRadiusCm = 24275.f;
	double LastCloudShellScale = -1.0;
	float LastCloudSeaScale = -1.f;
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
	TObjectPtr<UMaterialInstanceDynamic> CloudShellMID;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UStaticMeshComponent> CloudSeaMesh;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UMaterialInstanceDynamic> CloudSeaMID;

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
