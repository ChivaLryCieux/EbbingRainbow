#include "Orbital/World/OrbitalBuilder.h"
#include "Orbital/Glacier/OrbitalDustRing.h"
#include "Orbital/World/OrbitalEditableActors.h"
#include "Orbital/Glacier/OrbitalGlacierAtmosphere.h"
#include "Orbital/Framework/OrbitalGravityZone.h"
#include "Orbital/World/OrbitalSceneBuilder.h"
#include "Orbital/World/OrbitalTerrainMesh.h"
#include "Components/PointLightComponent.h"
#include "Core/ERAssetCatalog.h"
#include "Core/ERLog.h"
#include "Engine/CollisionProfile.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace
{
	void BuildAnnulusMesh(UOrbitalTerrainMesh* Proc, float InnerRadius, float OuterRadius, double Half, int32 Segments, bool bCollision)
	{
		if (!Proc)
		{
			return;
		}
		TArray<FVector> Verts;
		TArray<int32> Tris;
		TArray<FVector> Normals;
		TArray<FVector2D> UVs;

		Verts.Reserve((Segments + 1) * 4);
		Normals.Reserve((Segments + 1) * 4);
		UVs.Reserve((Segments + 1) * 4);
		Tris.Reserve(Segments * 24);

		for (int32 I = 0; I <= Segments; ++I)
		{
			const float T = float(I) / float(Segments);
			// Duplicate only the UV seam. Match its positions exactly for collision cooking.
			const double Angle = UE_TWO_PI * double(I % Segments) / Segments;
			const FVector Radial(FMath::Cos(Angle), FMath::Sin(Angle), 0.);
			const FVector Offset = FVector::UpVector * Half;
			Verts.Add(Radial * InnerRadius + Offset);
			Verts.Add(Radial * OuterRadius + Offset);
			Verts.Add(Radial * OuterRadius - Offset);
			Verts.Add(Radial * InnerRadius - Offset);
			Normals.Append({FVector::UpVector, FVector::UpVector, -FVector::UpVector, -FVector::UpVector});
			UVs.Emplace(0.f, T);
			UVs.Emplace(1.f, T);
			UVs.Emplace(1.f, T);
			UVs.Emplace(0.f, T);
		}

		for (int32 I = 0; I < Segments; ++I)
		{
			// Top, outer wall, underside and inner wall share the same closed cross-section.
			for (int32 Side = 0; Side < 4; ++Side)
			{
				const int32 A = I * 4 + Side;
				const int32 B = I * 4 + (Side + 1) % 4;
				Tris.Append({A, A + 4, B, B, A + 4, B + 4});
			}
		}

		if (bCollision)
		{
			Proc->IdentifySurface(Verts, Tris);
		}
		Proc->bUseAsyncCooking = false;
		Proc->bUseComplexAsSimpleCollision = true;
		Proc->CreateMeshSection_LinearColor(0, Verts, Tris, Normals, UVs, {}, {}, bCollision, false);
	}
}

void FOrbitalBuilder::BuildSky()
{
	UWorld* World = Stage.GetWorld();
	if (!World)
	{
		return;
	}

	int32 SkyboxCount = 0;
	int32 SunCount = 0;
	int32 SolarLightCount = 0;
	int32 SkyLightCount = 0;
	int32 UnboundPPCount = 0;
	AOrbitalSunActor* FoundSun = nullptr;

	for (TActorIterator<AOrbitalSkyboxActor> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			(*It)->EnsureRuntimeSky();
			++SkyboxCount;
		}
	}
	for (TActorIterator<AOrbitalSunActor> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			(*It)->EnsureRuntimeSun();
			if (!FoundSun)
			{
				FoundSun = *It;
			}
			++SunCount;
		}
	}
	for (TActorIterator<AOrbitalSolarPointLight> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			Stage.SolarKey = It->PointLightComponent.Get();
			++SolarLightCount;
		}
	}
	for (TActorIterator<ASkyLight> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			++SkyLightCount;
		}
	}
	for (TActorIterator<APostProcessVolume> It(World); It; ++It)
	{
		if (IsValid(*It) && It->bUnbound)
		{
			++UnboundPPCount;
		}
	}

	// The lighting and post-process rig is authored in Lvl_Cosmos (Editor Actors).
	// BuildSky only binds them; it deliberately never spawns replacements in PIE.
	if (SkyboxCount == 0)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Lvl_Cosmos is missing its editor-authored OrbitalSkyboxActor."));
	}
	if (SunCount == 0)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Lvl_Cosmos is missing its editor-authored Languen V (阑宿五) OrbitalSunActor."));
	}
	if (SolarLightCount == 0)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Lvl_Cosmos is missing its editor-authored OrbitalSolarPointLight."));
	}
	if (SkyLightCount == 0)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Lvl_Cosmos is missing its editor-authored SkyLight."));
	}
	if (UnboundPPCount == 0)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Lvl_Cosmos is missing its editor-authored unbound PostProcessVolume."));
	}

	Stage.SunActor = FoundSun;

	if (FoundSun)
	{
		FActorSpawnParameters ZoneParams;
		ZoneParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AOrbitalGravityZone* SunZone = World->SpawnActor<AOrbitalGravityZone>(
			FoundSun->GetActorLocation(), FRotator::ZeroRotator, ZoneParams))
		{
			SunZone->AttachToActor(FoundSun, FAttachmentTransformRules::KeepWorldTransform);
			SunZone->ConfigureSphereZone(
				FoundSun->SunRadius,
				FoundSun->GravityOuterRadius,
				FoundSun->GravityScale,
				1,
				TEXT("阑宿五 | 恒星"),
				FoundSun->SunColor);
			SunZone->SetKeepSixDofOnFoot(true);
			Stage.SunGravityZone = SunZone;
			Stage.Zones.Add(SunZone);
		}
	}
}

UProceduralMeshComponent* CreateOrbitalDustRingMesh(
	AActor* Owner,
	USceneComponent* Parent,
	const FVector& LocalPos,
	const FRotator& LocalRot,
	float InnerRadius,
	float OuterRadius,
	float SurfaceRadius,
	int32 Segments,
	bool bTransientPreview)
{
	if (!Owner || !Parent || SurfaceRadius <= 0.f || OuterRadius <= InnerRadius + 10.f)
	{
		return nullptr;
	}
	UMaterialInterface* Base = UERAssetCatalog::Load<UMaterialInterface>(Owner, TEXT("/Game/Orbital/Materials/M_GlacierRing.M_GlacierRing"));
	if (!Base)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Missing M_GlacierRing, retaining collision with default surface"));
	}

	const EObjectFlags Flags = bTransientPreview ? (RF_Transient | RF_DuplicateTransient | RF_TextExportTransient) : RF_NoFlags;
	auto* Dust = NewObject<UOrbitalTerrainMesh>(Owner, NAME_None, Flags);
#if WITH_EDITORONLY_DATA
	if (bTransientPreview)
	{
		Dust->bIsEditorOnly = true;
	}
#endif
	Dust->SetMobility(EComponentMobility::Movable);
	Dust->SetupAttachment(Parent);
	Dust->SetRelativeLocationAndRotation(LocalPos, LocalRot);
	Dust->SetCollisionProfileName(bTransientPreview ? UCollisionProfile::NoCollision_ProfileName : UCollisionProfile::BlockAll_ProfileName);
	Dust->SetGenerateOverlapEvents(false);
	Dust->SetCanEverAffectNavigation(false);
	Dust->SetVisibleInRayTracing(false);
	Dust->ComponentTags.Add(TEXT("OrbitalDustRing"));
	Dust->SetCastShadow(false);
	BuildAnnulusMesh(Dust, InnerRadius, OuterRadius, OrbitalDustRing::HalfThickness(SurfaceRadius),
		FMath::Clamp(Segments, 32, 256), !bTransientPreview);
	if (Base) Dust->SetMaterial(0, Base);
	const double UnitsPerMetre = OrbitalDustRing::UnitsPerMetre(SurfaceRadius);
	Dust->SetCustomPrimitiveDataFloat(4, float(1. / UnitsPerMetre));
	Dust->RegisterComponent();
	if (bTransientPreview && Owner->GetWorld())
	{
		TActorIterator<AOrbitalSunActor> Sun(Owner->GetWorld());
		const FVector SunLocation = Sun ? Sun->GetActorLocation() : FVector::ZeroVector;
		OrbitalDustRing::SetEclipse(*Dust, SunLocation, UnitsPerMetre * OrbitalGlacierSite::CloudPreviewRadiusM);
	}
	return Dust;
}

void FOrbitalBuilder::DustRing(AActor* Owner, FVector LocalCenter, float InnerRadius, float OuterRadius, float SurfaceRadius, FRotator Rotation)
{
	AActor* TargetOwner = Owner ? Owner : static_cast<AActor*>(&Stage);
	auto* Ring = CreateOrbitalDustRingMesh(TargetOwner, TargetOwner->GetRootComponent(), LocalCenter, Rotation,
		InnerRadius, OuterRadius, SurfaceRadius, 192, false);
	if (AOrbitalGlacierAtmosphere* Atmo = Stage.GetGlacierAtmosphere())
	{
		Atmo->BindDustRing(Ring, Stage.GetSunLocation());
	}
}
