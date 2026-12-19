#include "Orbital/OrbitalHabitat.h"
#include "Orbital/OrbitalMeadowStreamer.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/InstancedSkinnedMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "PCGComponent.h"
#include "UObject/SoftObjectPath.h"

AOrbitalHabitat::AOrbitalHabitat()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	PrimaryActorTick.TickInterval = 0.25f;

	if (UStaticMeshComponent* Hull = GetStaticMeshComponent())
	{
		Hull->SetMobility(EComponentMobility::Movable);
		// Prevent the 700k-tri moving cylinder hull from constantly exporting to dynamic RecastNavMesh.
		Hull->SetCanEverAffectNavigation(false);
		Hull->SetGenerateOverlapEvents(false);
	}

	Orbit.OrbitIndex = 2;
	Orbit.SemiMajorAxis = 310000.0;
	Orbit.Eccentricity = 0.02f;
	Orbit.InclinationDeg = -2.2f;
	Orbit.AscendingNodeDeg = 135.f;
	Orbit.ArgPeriapsisDeg = 85.f;
	Orbit.InitialMeanAnomalyDeg = 0.f;
	Orbit.OrbitalPeriodSeconds = 340.f;
	Orbit.AxialSpinDegPerSec = 0.45f;
	Orbit.bProgradeAttitude = true;
	Orbit.AttitudeOffset = FRotator(18.f, 0.f, 0.f);

	Woodland = CreateDefaultSubobject<UPCGComponent>(TEXT("Woodland"));
	Woodland->GenerationTrigger = EPCGComponentGenerationTrigger::GenerateOnDemand;

	MeadowStreamer = CreateDefaultSubobject<UOrbitalMeadowStreamer>(TEXT("MeadowStreamer"));

	// Broad daylight from the axial emitters also reaches the inverted forest.
	for (int32 I = -2; I <= 2; ++I)
	{
		auto* Sun = CreateDefaultSubobject<UPointLightComponent>(*FString::Printf(TEXT("AxialLight%d"), I+2));
		Sun->SetupAttachment(GetRootComponent());
		Sun->SetMobility(EComponentMobility::Movable);
		Sun->SetRelativeLocation(FVector(34000.*I, 0, 0));
		Sun->SetCastShadows(false);
		Sun->bUseInverseSquaredFalloff = true;
		Sun->SetIntensityUnits(ELightUnits::Candelas);
		Sun->SetIntensity(OrbitalLighting::HabitatAxialCandelas);
		Sun->SetAttenuationRadius(OrbitalLighting::HabitatAxialAttenuationRadius);
		Sun->SetUseTemperature(true);
		Sun->SetTemperature(OrbitalLighting::HabitatAxialTemperatureKelvin);
		Sun->SetLightColor(FLinearColor::White);
		Sun->SetSourceRadius(150.f);
		Sun->SetSoftSourceRadius(0.f);
		AxialLights.Add(Sun);
	}
}

void AOrbitalHabitat::BeginPlay()
{
	Super::BeginPlay();
	EnsureMovableHierarchy();
	UpdateInteriorLightSignificance();
}

void AOrbitalHabitat::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateInteriorLightSignificance();
}

void AOrbitalHabitat::UpdateInteriorLightSignificance()
{
	const UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}
	if (AxialLights.IsEmpty())
	{
		TInlineComponentArray<UPointLightComponent*> Found(this);
		for (UPointLightComponent* Light : Found)
		{
			if (Light && Light->GetName().StartsWith(TEXT("AxialLight")))
			{
				AxialLights.Add(Light);
			}
		}
	}
	const APlayerController* PC = World->GetFirstPlayerController();
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return;
	}
	const double DistSq = FVector::DistSquared(Pawn->GetActorLocation(), GetActorLocation());
	const double OnRadSq = FMath::Square(double(InteriorLightActiveRadius));
	const double OffRadSq = FMath::Square(double(InteriorLightActiveRadius) * 1.18);
	const bool bWantActive = bAxialLightsActive ? (DistSq <= OffRadSq) : (DistSq <= OnRadSq);
	if (bWantActive != bAxialLightsActive)
	{
		bAxialLightsActive = bWantActive;
		for (UPointLightComponent* Light : AxialLights)
		{
			if (IsValid(Light))
			{
				Light->SetVisibility(bAxialLightsActive);
			}
		}
	}
}

void AOrbitalHabitat::EnsureMovableHierarchy()
{
	if (UStaticMeshComponent* Hull = GetStaticMeshComponent())
	{
		Hull->SetMobility(EComponentMobility::Movable);
		Hull->SetCanEverAffectNavigation(false);
		Hull->SetGenerateOverlapEvents(false);
	}

	// Station-local wind variants built by Scripts/Orbital/build_orbital_foliage_wind.py.
	// The stock foliage materials drive wind from absolute world position, which re-samples the wind field every
	// frame while the station orbits (~57 m/s) and makes leaves/grass jitter. The orbital variants sample the same
	// wind in component-local space so the sway travels with the hull.
	UMaterialInterface* OrbitalLeaves = Cast<UMaterialInterface>(
		FSoftObjectPath(TEXT("/Game/Orbital/Foliage/MI_OrbitalTreeLeaves.MI_OrbitalTreeLeaves")).TryLoad());
	UMaterialInterface* OrbitalBushLeaves = Cast<UMaterialInterface>(
		FSoftObjectPath(TEXT("/Game/Orbital/Foliage/MI_OrbitalBushLeaves.MI_OrbitalBushLeaves")).TryLoad());
	UMaterialInterface* OrbitalGrass = Cast<UMaterialInterface>(
		FSoftObjectPath(TEXT("/Game/Orbital/Foliage/MI_OrbitalGrass.MI_OrbitalGrass")).TryLoad());
	UMaterialInterface* OrbitalGroundCover = Cast<UMaterialInterface>(
		FSoftObjectPath(TEXT("/Game/Orbital/Foliage/MI_OrbitalGroundCover.MI_OrbitalGroundCover")).TryLoad());

	USceneComponent* Root = GetStaticMeshComponent();
	TInlineComponentArray<USceneComponent*> Comps(this);
	for (USceneComponent* Comp : Comps)
	{
		if (!Comp) continue;
		if (Comp->Mobility != EComponentMobility::Movable)
		{
			Comp->SetMobility(EComponentMobility::Movable);
		}
		UInstancedStaticMeshComponent* Foliage = Cast<UInstancedStaticMeshComponent>(Comp);
		UInstancedSkinnedMeshComponent* SkinnedFoliage = Cast<UInstancedSkinnedMeshComponent>(Comp);
		if (!Foliage && !SkinnedFoliage)
		{
			continue;
		}
		// All PCG trees/shrubs and Megaplant skinned meshes ride the hull root so continuous orbit never leaves them behind.
		if (Root && Comp->GetAttachParent() != Root)
		{
			Comp->AttachToComponent(Root, FAttachmentTransformRules::KeepWorldTransform);
		}
		// Critical performance flags for orbiting foliage: never dirty dynamic NavMesh, Lumen SDF, or RT TLAS.
		UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(Comp);
		Prim->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Prim->SetGenerateOverlapEvents(false);
		Prim->SetCanEverAffectNavigation(false);
		Prim->SetAffectDistanceFieldLighting(false);
		Prim->SetVisibleInRayTracing(false);

		if (SkinnedFoliage)
		{
			SkinnedFoliage->SetComponentTickEnabled(false);
			const FString SkName = SkinnedFoliage->GetSkinnedAsset() ? SkinnedFoliage->GetSkinnedAsset()->GetName() : FString();
			const bool bSkShrub = SkName.Contains(TEXT("Shrub_"));
			if (bSkShrub)
			{
				SkinnedFoliage->SetCullDistances(50000, 75000);
			}
			else
			{
				// Cylinder diagonal is ~1.98 km: keep 100% of trees visible everywhere inside Oasis, cull in deep space.
				SkinnedFoliage->SetCullDistances(220000, 260000);
			}
			continue;
		}

		const FString MeshName = Foliage->GetStaticMesh() ? Foliage->GetStaticMesh()->GetName() : FString();
		const bool bIsGroundCover = MeshName.StartsWith(TEXT("SM_Grass_"))
			|| MeshName.StartsWith(TEXT("SM_Flower_"))
			|| MeshName.StartsWith(TEXT("SM_MWAM_Grass"));
		const bool bIsBush = MeshName.StartsWith(TEXT("SM_Bush_"));
		const bool bIsMidTier = Foliage->GetName().StartsWith(TEXT("OasisMid_"));
		const bool bIsFarTier = Foliage->GetName().StartsWith(TEXT("OasisFar_"));

		Foliage->SetComponentTickEnabled(false);
		Foliage->bNeverDistanceCull = false;

		if (bIsGroundCover)
		{
			Foliage->SetCastShadow(false);
			Foliage->SetAffectDynamicIndirectLighting(false);
			if (bIsFarTier)
			{
				Foliage->SetCullDistances(21500, 26800);
				Foliage->SetEvaluateWorldPositionOffset(false);
				Foliage->SetWorldPositionOffsetDisableDistance(0);
			}
			else if (bIsMidTier)
			{
				Foliage->SetCullDistances(11500, 15200);
				Foliage->SetEvaluateWorldPositionOffset(false);
				Foliage->SetWorldPositionOffsetDisableDistance(0);
			}
			else if (MeshName.StartsWith(TEXT("SM_MWAM_Grass")))
			{
				Foliage->SetCullDistances(2600, 3800);
				Foliage->SetWorldPositionOffsetDisableDistance(2600);
			}
			else if (MeshName.StartsWith(TEXT("SM_Flower_")))
			{
				Foliage->SetCullDistances(4800, 6600);
				Foliage->SetWorldPositionOffsetDisableDistance(3200);
			}
			else
			{
				Foliage->SetCullDistances(5600, 7400);
				Foliage->SetWorldPositionOffsetDisableDistance(3600);
			}
		}
		else if (bIsBush)
		{
			Foliage->SetCastShadow(false);
			Foliage->SetAffectDynamicIndirectLighting(false);
			Foliage->SetCullDistances(50000, 75000);
			Foliage->SetWorldPositionOffsetDisableDistance(5000);
		}
		else
		{
			// Trees: visible across the entire 1.76 km x 900 m cylinder diagonal, freeze WPO past 75 m.
			Foliage->SetCastShadow(true);
			Foliage->SetCullDistances(220000, 260000);
			Foliage->SetWorldPositionOffsetDisableDistance(7500);
		}

		bool bLocalWind = false;
		const int32 NumSlots = Foliage->GetNumMaterials();
		for (int32 Slot = 0; Slot < NumSlots; ++Slot)
		{
			UMaterialInterface* Mat = Foliage->GetMaterial(Slot);
			const UMaterial* Base = Mat ? Mat->GetMaterial() : nullptr;
			const FName BaseName = Base ? Base->GetFName() : NAME_None;
			if (BaseName == TEXT("M_Foliage") && Mat->GetName() == TEXT("MI_Ground_Cover") && OrbitalGroundCover)
			{
				Foliage->SetMaterial(Slot, OrbitalGroundCover);
				bLocalWind = true;
			}
			else if (BaseName == TEXT("M_Foliage") && Mat->GetName() == TEXT("MI_Bush_Leaves") && OrbitalBushLeaves)
			{
				Foliage->SetMaterial(Slot, OrbitalBushLeaves);
				bLocalWind = true;
			}
			else if (BaseName == TEXT("M_Foliage") && OrbitalLeaves)
			{
				Foliage->SetMaterial(Slot, OrbitalLeaves);
				bLocalWind = true;
			}
			else if (BaseName == TEXT("MTL_MWAM_CoverFoliage_MASTER") && OrbitalGrass)
			{
				Foliage->SetMaterial(Slot, OrbitalGrass);
				bLocalWind = true;
			}
			else if (BaseName == TEXT("M_OrbitalFoliage") || BaseName == TEXT("MTL_OrbitalCoverFoliage"))
			{
				bLocalWind = true;
			}
		}
		// Fallback: if the orbital variants are unavailable, freeze WPO instead of leaving world-space wind jitter.
		Foliage->SetEvaluateWorldPositionOffset(bLocalWind && !bIsMidTier && !bIsFarTier);
	}

	if (MeadowStreamer && GetWorld() && GetWorld()->IsGameWorld())
	{
		MeadowStreamer->InitializeForHabitat(this);
	}
}

#if WITH_EDITOR
void AOrbitalHabitat::GrowWoodland()
{
	if (!Woodland)
	{
		return;
	}
	Woodland->CleanupLocalImmediate(true, true);
	TInlineComponentArray<UInstancedStaticMeshComponent*> OldISMs(this);
	for (UInstancedStaticMeshComponent* ISM : OldISMs)
	{
		if (ISM)
		{
			ISM->DestroyComponent();
		}
	}
	TInlineComponentArray<UInstancedSkinnedMeshComponent*> OldSkinned(this);
	for (UInstancedSkinnedMeshComponent* Skinned : OldSkinned)
	{
		if (Skinned)
		{
			Skinned->DestroyComponent();
		}
	}
	Woodland->GenerateLocal(true);
}
#endif
