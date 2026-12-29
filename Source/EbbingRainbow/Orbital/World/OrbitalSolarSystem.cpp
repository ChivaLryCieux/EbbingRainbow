#include "Orbital/World/OrbitalSolarSystem.h"
#include "Environment/ERLightFilaments.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	/**
	 * Keeps any project material authored on the component (normally a Material Instance such as
	 * MI_OrbitalSun) and only falls back to the built-in asset when the slot still holds an engine
	 * default. That way the Details panel owns the look and the star can be re-skinned by swapping
	 * the instance, without touching code.
	 *
	 * A MaterialInstanceDynamic is never a valid parent, so it is skipped here: RebuildVisuals runs
	 * more than once per world (BeginPlay + EnsureRuntimeSun) and must not nest instances.
	 */
	UMaterialInterface* ResolveOrbitalMaterial(UStaticMeshComponent* Comp, const TCHAR* AssetPath, const TCHAR* FallbackPath)
	{
		if (Comp)
		{
			if (UMaterialInterface* Assigned = Comp->GetMaterial(0))
			{
				if (!Assigned->IsA<UMaterialInstanceDynamic>() && Assigned->GetPathName().StartsWith(TEXT("/Game/")))
				{
					return Assigned;
				}
			}
		}

		UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, AssetPath);
		if (!Mat && FallbackPath)
		{
			Mat = LoadObject<UMaterialInterface>(nullptr, FallbackPath);
		}
		return Mat;
	}

	/** Reuses the MID already bound to the component so repeated rebuilds never stack instances. */
	UMaterialInstanceDynamic* GetOrCreateOrbitalMID(UStaticMeshComponent* Comp, UMaterialInterface* Authored, UObject* Outer)
	{
		if (Comp)
		{
			if (UMaterialInstanceDynamic* Existing = Cast<UMaterialInstanceDynamic>(Comp->GetMaterial(0)))
			{
				return Existing;
			}
		}
		return Authored ? UMaterialInstanceDynamic::Create(Authored, Outer) : nullptr;
	}
}

AOrbitalSunActor::AOrbitalSunActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;

	// Persistent editor-visible components: the photosphere and corona are authored in Lvl_Cosmos
	// together with the key light, so the Editor viewport and PIE render the same actor.
	PhotosphereMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PhotosphereMesh"));
	PhotosphereMesh->SetupAttachment(RootComponent);
	PhotosphereMesh->SetMobility(EComponentMobility::Movable);
	PhotosphereMesh->SetRelativeLocation(FVector::ZeroVector);
	PhotosphereMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	PhotosphereMesh->SetCastShadow(false);
	PhotosphereMesh->SetCanEverAffectNavigation(false);

	CoronaMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CoronaMesh"));
	CoronaMesh->SetupAttachment(RootComponent);
	CoronaMesh->SetMobility(EComponentMobility::Movable);
	CoronaMesh->SetRelativeLocation(FVector::ZeroVector);
	CoronaMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	CoronaMesh->SetCastShadow(false);
	CoronaMesh->SetCanEverAffectNavigation(false);
}

AOrbitalSolarPointLight::AOrbitalSolarPointLight(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
	if (PointLightComponent)
	{
		PointLightComponent->SetMobility(EComponentMobility::Movable);
		PointLightComponent->bUseInverseSquaredFalloff = true;
		PointLightComponent->SetIntensityUnits(ELightUnits::Candelas);
		PointLightComponent->SetIntensity(OrbitalLighting::SolarKeyCandelas);
		PointLightComponent->SetAttenuationRadius(OrbitalLighting::SolarKeyAttenuationRadius);
		PointLightComponent->SetSourceRadius(OrbitalLighting::SolarKeySourceRadius);
		PointLightComponent->SetSoftSourceRadius(0.f);
		PointLightComponent->SetUseTemperature(true);
		PointLightComponent->SetTemperature(OrbitalLighting::SolarKeyTemperatureKelvin);
		PointLightComponent->SetLightColor(FLinearColor::White);
		PointLightComponent->SetCastShadows(true);
		PointLightComponent->CastDynamicShadows = true;
		PointLightComponent->SetSpecularScale(1.f);
		PointLightComponent->SetDiffuseScale(1.f);
		PointLightComponent->SetIndirectLightingIntensity(1.f);
	}
}

void AOrbitalSunActor::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	if (!IsTemplate() && GetWorld() && !GetWorld()->IsGameWorld())
		UERLightFilaments::Solar(RootComponent, SunRadius);
}

void AOrbitalSunActor::RebuildVisuals()
{
	UERLightFilaments::Solar(RootComponent, SunRadius);

	UStaticMesh* SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (!SphereMesh || !PlaneMesh)
	{
		return;
	}

	if (PhotosphereMesh)
	{
		PhotosphereMesh->SetStaticMesh(SphereMesh);
		PhotosphereMesh->SetRelativeLocation(FVector::ZeroVector);
		PhotosphereMesh->SetRelativeScale3D(FVector(FMath::Max(5000.f, SunRadius) / 50.f));
		PhotosphereMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		PhotosphereMesh->SetCastShadow(false);
		PhotosphereMesh->SetCanEverAffectNavigation(false);

		UMaterialInterface* SunMat = ResolveOrbitalMaterial(
			PhotosphereMesh,
			TEXT("/Game/Orbital/Materials/M_OrbitalSun.M_OrbitalSun"),
			TEXT("/Game/Voxel/Materials/M_Voxel_Glow.M_Voxel_Glow"));
		if (SunMat)
		{
			// Keep saved Editor components bound to persistent assets; MIDs are a PIE-only overlay.
			// The authored material (usually a Material Instance) owns every colour and intensity,
			// so tuning the star never needs a rebuild.
			if (GetWorld() && GetWorld()->IsGameWorld())
			{
				if (UMaterialInstanceDynamic* SunMID = GetOrCreateOrbitalMID(PhotosphereMesh, SunMat, this))
				{
					PhotosphereMesh->SetMaterial(0, SunMID);
				}
			}
			else
			{
				PhotosphereMesh->SetMaterial(0, SunMat);
			}
		}
	}

	// Corona + flares: one camera-facing quad. The material repositions the vertices (WPO) from the
	// UVs, so the mesh scale below only sizes the bounds; the visible radius comes from HaloRadius.
	const float EffHalo = FMath::Max(SunRadius * 1.2f, HaloRadius);
	if (CoronaMesh)
	{
		CoronaMesh->SetStaticMesh(PlaneMesh);
		CoronaMesh->SetRelativeLocation(FVector::ZeroVector);
		CoronaMesh->SetRelativeRotation(FRotator::ZeroRotator);
		CoronaMesh->SetRelativeScale3D(FVector(EffHalo / 50.f));
		CoronaMesh->SetBoundsScale(2.f);
		CoronaMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		CoronaMesh->SetCastShadow(false);
		CoronaMesh->SetCanEverAffectNavigation(false);

		UMaterialInterface* CoronaMat = ResolveOrbitalMaterial(
			CoronaMesh,
			TEXT("/Game/Orbital/Materials/M_OrbitalCorona.M_OrbitalCorona"),
			TEXT("/Game/Orbital/Materials/M_OrbitalAtmosphere.M_OrbitalAtmosphere"));
		if (CoronaMat)
		{
			if (GetWorld() && GetWorld()->IsGameWorld())
			{
				if (UMaterialInstanceDynamic* CoronaMID = GetOrCreateOrbitalMID(CoronaMesh, CoronaMat, this))
				{
					// Geometry always follows the actor; everything else comes from the authored instance.
					CoronaMID->SetScalarParameterValue(TEXT("SunRadius"), FMath::Max(5000.f, SunRadius));
					CoronaMID->SetScalarParameterValue(TEXT("HaloRadius"), EffHalo);
					CoronaMID->SetScalarParameterValue(TEXT("HalfSize"), EffHalo * 1.02f);
					CoronaMesh->SetMaterial(0, CoronaMID);
				}
			}
			else
			{
				CoronaMesh->SetMaterial(0, CoronaMat);
			}
		}
	}
}

void AOrbitalSunActor::EnsureRuntimeSun()
{
	RebuildVisuals();
}

void AOrbitalSunActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (HasAnyFlags(RF_ClassDefaultObject) || !GetWorld())
	{
		return;
	}
	RebuildVisuals();
}

void AOrbitalSunActor::BeginPlay()
{
	Super::BeginPlay();
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		RebuildVisuals();
	}
}

void AOrbitalSunActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (PhotosphereMesh && GetWorld() && GetWorld()->IsGameWorld())
	{
		PhotosphereMesh->AddRelativeRotation(FRotator(0.f, DeltaSeconds * 1.4f, 0.f));
	}
}

float AOrbitalSunActor::GetHeatAlphaAtLocation(const FVector& WorldPoint) const
{
	const float Dist = FVector::Dist(WorldPoint, GetActorLocation());
	if (Dist >= HeatHazardRadius)
	{
		return 0.f;
	}
	return FMath::Clamp((HeatHazardRadius - Dist) / FMath::Max(1000.f, HeatHazardRadius - SunRadius), 0.f, 1.f);
}
