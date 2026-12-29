#include "Arena/ArenaChamber.h"
#include "Arena/ArenaEffects.h"
#include "Core/ERAssetCatalog.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

AArenaChamber::AArenaChamber()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SceneRoot->SetMobility(EComponentMobility::Static);
	SetRootComponent(SceneRoot);
}

void AArenaChamber::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (const TObjectPtr<AActor>& EnvActor : EnvironmentActors)
	{
		if (IsValid(EnvActor))
		{
			EnvActor->Destroy();
		}
	}
	EnvironmentActors.Reset();
	CachedMaterials.Reset();
	Super::EndPlay(EndPlayReason);
}

UMaterialInterface* AArenaChamber::LoadArenaMaterial(FName MaterialName)
{
	if (TObjectPtr<UMaterialInterface>* Found = CachedMaterials.Find(MaterialName))
	{
		return Found->Get();
	}
	const FString Name = MaterialName.ToString();
	const FString Path = FString::Printf(TEXT("/Game/Arena/Materials/MI_Arena_%s.MI_Arena_%s"), *Name, *Name);
	UMaterialInterface* Mat = UERAssetCatalog::Load<UMaterialInterface>(this, *Path);
	CachedMaterials.Add(MaterialName, Mat);
	return Mat;
}

UStaticMesh* AArenaChamber::GetShapeMesh(ArenaLayout::EShape Shape)
{
	switch (Shape)
	{
	case ArenaLayout::EShape::Cylinder:
		if (!CylinderMesh)
		{
			CylinderMesh = ArenaFX::LoadBasicShape(TEXT("Cylinder"));
		}
		return CylinderMesh;
	case ArenaLayout::EShape::Sphere:
		if (!SphereMesh)
		{
			SphereMesh = ArenaFX::LoadBasicShape(TEXT("Sphere"));
		}
		return SphereMesh;
	case ArenaLayout::EShape::Cube:
	default:
		if (!CubeMesh)
		{
			CubeMesh = ArenaFX::LoadBasicShape(TEXT("Cube"));
		}
		return CubeMesh;
	}
}

void AArenaChamber::BuildArena()
{
	if (bBuilt)
	{
		return;
	}
	bBuilt = true;
	BuildGeometry();
	BuildLighting();
	ArenaLayout::BuildPrismGallery(SceneRoot, BuiltComponents);
}

void AArenaChamber::BuildGeometry()
{
	const TArray<ArenaLayout::FPart> Parts = ArenaLayout::BuildParts();
	TMap<FString, UInstancedStaticMeshComponent*> InstanceGroups;

	for (const ArenaLayout::FPart& Part : Parts)
	{
		UMaterialInterface* Material = LoadArenaMaterial(Part.Material);
		const FTransform LocalTransform(Part.Rotation, Part.Center, Part.Size / 100.f);

		if (Part.bCollision)
		{
			UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this, NAME_None);
			Mesh->SetMobility(EComponentMobility::Static);
			Mesh->SetupAttachment(SceneRoot);
			Mesh->SetStaticMesh(GetShapeMesh(Part.Shape));
			if (Material)
			{
				Mesh->SetMaterial(0, Material);
			}
			Mesh->SetRelativeTransform(LocalTransform);
			Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Mesh->SetCollisionObjectType(ECC_WorldStatic);
			Mesh->SetCollisionResponseToAllChannels(ECR_Block);
			Mesh->SetCanEverAffectNavigation(false);
			Mesh->SetCastShadow(true);
			AddInstanceComponent(Mesh);
			Mesh->RegisterComponent();
			BuiltComponents.Add(Mesh);
		}
		else
		{
			const FString Key = Part.Material.ToString() + TEXT("|") + FString::FromInt(static_cast<int32>(Part.Shape));
			UInstancedStaticMeshComponent** Found = InstanceGroups.Find(Key);
			UInstancedStaticMeshComponent* Group = Found ? *Found : nullptr;
			if (!Group)
			{
				Group = NewObject<UInstancedStaticMeshComponent>(this, NAME_None);
				Group->SetMobility(EComponentMobility::Static);
				Group->SetupAttachment(SceneRoot);
				Group->SetStaticMesh(GetShapeMesh(Part.Shape));
				if (Material)
				{
					Group->SetMaterial(0, Material);
				}
				Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Group->SetCanEverAffectNavigation(false);
				Group->SetCastShadow(false);
				Group->SetGenerateOverlapEvents(false);
				AddInstanceComponent(Group);
				InstanceGroups.Add(Key, Group);
			}
			Group->AddInstance(LocalTransform, false);
		}
		++BuiltPartCount;
	}

	for (TPair<FString, UInstancedStaticMeshComponent*>& Pair : InstanceGroups)
	{
		if (Pair.Value)
		{
			Pair.Value->RegisterComponent();
			BuiltComponents.Add(Pair.Value);
		}
	}
}

void AArenaChamber::BuildLighting()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Open-roof proving ground: real sky atmosphere plus a low warm sun.
	if (ASkyAtmosphere* Atmosphere = World->SpawnActor<ASkyAtmosphere>(ASkyAtmosphere::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator))
	{
		EnvironmentActors.Add(Atmosphere);
	}

	if (ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(),
		FVector(0.f, 0.f, 1600.f), FRotator(-26.f, 32.f, 0.f)))
	{
		EnvironmentActors.Add(Sun);
		if (UDirectionalLightComponent* SunComp = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			SunComp->SetMobility(EComponentMobility::Movable);
			SunComp->SetIntensity(4.2f);
			SunComp->SetLightColor(FLinearColor(1.f, 0.83f, 0.68f));
			SunComp->SetAtmosphereSunLight(true);
			SunComp->SetCastShadows(true);
			SunComp->SetDynamicShadowDistanceMovableLight(14000.f);
		}
	}

	if (ASkyLight* Sky = World->SpawnActor<ASkyLight>(ASkyLight::StaticClass(), FVector(0.f, 0.f, 600.f), FRotator::ZeroRotator))
	{
		EnvironmentActors.Add(Sky);
		if (USkyLightComponent* SkyComp = Sky->GetLightComponent())
		{
			SkyComp->SetMobility(EComponentMobility::Movable);
			SkyComp->SetRealTimeCapture(false);
			SkyComp->SetIntensity(0.9f);
			SkyComp->SetLightColor(FLinearColor(0.72f, 0.82f, 1.f));
			SkyComp->SetLowerHemisphereColor(FLinearColor(0.016f, 0.022f, 0.034f));
			SkyComp->RecaptureSky();
		}
	}

	if (AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(AExponentialHeightFog::StaticClass(), FVector(0.f, 0.f, 80.f), FRotator::ZeroRotator))
	{
		EnvironmentActors.Add(Fog);
		if (UExponentialHeightFogComponent* FogComp = Fog->GetComponent())
		{
			FogComp->SetFogDensity(0.009f);
			FogComp->SetFogHeightFalloff(0.24f);
			FogComp->SetFogInscatteringColor(FLinearColor(0.022f, 0.040f, 0.085f));
		}
	}

	if (APostProcessVolume* Post = World->SpawnActor<APostProcessVolume>(APostProcessVolume::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator))
	{
		EnvironmentActors.Add(Post);
		Post->bUnbound = true;
		Post->BlendWeight = 1.f;
		Post->Settings.bOverride_BloomIntensity = true;
		Post->Settings.BloomIntensity = 1.05f;
		Post->Settings.bOverride_VignetteIntensity = true;
		Post->Settings.VignetteIntensity = 0.40f;
		Post->Settings.bOverride_AutoExposureBias = true;
		Post->Settings.AutoExposureBias = -0.35f;
		Post->Settings.bOverride_SceneFringeIntensity = true;
		Post->Settings.SceneFringeIntensity = 0.18f;
		Post->Settings.bOverride_FilmGrainIntensity = true;
		Post->Settings.FilmGrainIntensity = 0.10f;
	}

	// Four movable spot lights ring the pad: warm from the staging side, cool from behind the Queen.
	const FVector CornerLocations[4] = {
		FVector(-3220.f, -2820.f, 840.f), FVector(-3220.f, 2820.f, 840.f),
		FVector(3280.f, -2820.f, 840.f), FVector(3280.f, 2820.f, 840.f)
	};
	for (int32 I = 0; I < 4; ++I)
	{
		USpotLightComponent* Spot = NewObject<USpotLightComponent>(this, NAME_None);
		Spot->SetMobility(EComponentMobility::Movable);
		Spot->SetupAttachment(SceneRoot);
		Spot->SetRelativeLocation(CornerLocations[I]);
		Spot->SetRelativeRotation((FVector(300.f, 0.f, 150.f) - CornerLocations[I]).Rotation());
		Spot->SetUseInverseSquaredFalloff(false);
		Spot->SetLightFalloffExponent(2.0f);
		Spot->SetIntensity(I < 2 ? 15.f : 18.f);
		Spot->SetLightColor(I < 2 ? FLinearColor(1.f, 0.66f, 0.36f) : FLinearColor(0.48f, 0.68f, 1.f));
		Spot->SetAttenuationRadius(5600.f);
		Spot->SetInnerConeAngle(20.f);
		Spot->SetOuterConeAngle(46.f);
		Spot->SetCastShadows(false);
		AddInstanceComponent(Spot);
		Spot->RegisterComponent();
		BuiltComponents.Add(Spot);
	}
}
