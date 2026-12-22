#include "Orbital/OrbitalHabitat.h"
#include "Orbital/OrbitalMeadowStreamer.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/InstancedSkinnedMeshComponent.h"
#include "Components/LocalFogVolumeComponent.h"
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
		// Shell, truss and opaque deck are sections of a single mesh. Window and
		// spine occlusion is handled by the solar mask, never shadow the emitters from inside.
		Hull->SetCastShadow(false);
	}

	Orbit.OrbitIndex = 2;
	Orbit.SemiMajorAxis = 1550000.0;
	Orbit.Eccentricity = 0.02f;
	Orbit.InclinationDeg = -2.2f;
	Orbit.AscendingNodeDeg = 135.f;
	Orbit.ArgPeriapsisDeg = 85.f;
	Orbit.InitialMeanAnomalyDeg = 0.f;
	Orbit.OrbitalPeriodSeconds = 1700.f;
	Orbit.AxialSpinDegPerSec = 0.45f;
	Orbit.bProgradeAttitude = true;
	Orbit.AttitudeOffset = FRotator(18.f, 0.f, 0.f);

	Woodland = CreateDefaultSubobject<UPCGComponent>(TEXT("Woodland"));
	Woodland->GenerationTrigger = EPCGComponentGenerationTrigger::GenerateOnDemand;

	MeadowStreamer = CreateDefaultSubobject<UOrbitalMeadowStreamer>(TEXT("MeadowStreamer"));

	// Each sphere fits inside both end caps and the curved hull, with +Z pointing
	// towards the truss. No world-height fog or atmosphere is required.
	for (int32 Strip = 0; Strip < 3; ++Strip)
	{
		const double Angle = Strip * UE_TWO_PI / 3.;
		const FVector Up(0., FMath::Sin(Angle), FMath::Cos(Angle));
		for (int32 I = 0; I < 6; ++I)
		{
			auto* Fog = CreateDefaultSubobject<ULocalFogVolumeComponent>(
				*FString::Printf(TEXT("MeadowHaze%d_%d"), Strip, I));
			Fog->SetupAttachment(GetRootComponent());
			Fog->SetRelativeLocation(FVector((I - 2.5) * 26200., 0., 0.) - Up * 23200.);
			Fog->SetRelativeRotation(FRotationMatrix::MakeFromZ(Up).ToQuat());
			Fog->SetRelativeScale3D(FVector(21000. / ULocalFogVolumeComponent::GetBaseVolumeSize()));
			Fog->SetFogStartDistance(2400.f);
			Fog->SetHeightFogFalloff(38.f);
			Fog->SetFogAlbedo(FLinearColor(.25f, .31f, .36f));
			Fog->SetRadialFogExtinction(.016f);
			Fog->SetHeightFogExtinction(.008f);
			HazeVolumes.Add(Fog);
		}
	}

	// Persistent components follow the five collars of the axial truss.
	for (int32 I = -2; I <= 2; ++I)
	{
		auto* Sun = CreateDefaultSubobject<UPointLightComponent>(*FString::Printf(TEXT("AxialLight%d"), I+2));
		Sun->SetupAttachment(GetRootComponent());
		Sun->SetMobility(EComponentMobility::Movable);
		Sun->SetRelativeLocation(FVector(34000.*I, 0, 0));
		Sun->SetCastShadows(true);
		Sun->bUseInverseSquaredFalloff = true;
		Sun->SetIntensityUnits(ELightUnits::Candelas);
		Sun->SetIntensity(OrbitalLighting::HabitatAxialCandelas * AxialStripBrightness);
		Sun->SetAttenuationRadius(OrbitalLighting::HabitatAxialAttenuationRadius);
		Sun->SetUseTemperature(true);
		Sun->SetTemperature(OrbitalLighting::HabitatAxialTemperatureKelvin);
		Sun->SetLightColor(FLinearColor::White);
		Sun->SetSourceRadius(OrbitalLighting::HabitatAxialRadius);
		Sun->SetSoftSourceRadius(0.f);
		AxialLights.Add(Sun);
	}
}

void AOrbitalHabitat::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	ApplyTrussLighting();
}

void AOrbitalHabitat::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyTrussLighting();
	UpdateInteriorHaze();
}

#if WITH_EDITOR
void AOrbitalHabitat::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	const bool bDimmer = Event.GetPropertyName() == GET_MEMBER_NAME_CHECKED(AOrbitalHabitat, AxialStripBrightness);
	Super::PostEditChangeProperty(Event);
	if (bDimmer) ApplyTrussLighting();
	UpdateInteriorHaze();
}
#endif

void AOrbitalHabitat::ApplyTrussLighting()
{
	// Also refresh existing level instances whose serialized lights predate the dimmer.
	if (UStaticMeshComponent* Hull = GetStaticMeshComponent())
	{
		Hull->SetCustomPrimitiveDataFloat(0, AxialStripBrightness);
		Hull->SetCastShadow(false);
	}
	TInlineComponentArray<UPointLightComponent*> Found(this);
	AxialLights.Reset();
	for (UPointLightComponent* Light : Found)
	{
		if (!Light || !Light->GetName().StartsWith(TEXT("AxialLight"))) continue;
		AxialLights.Add(Light);
		Light->SetCastShadows(true);
		Light->SetIntensity(OrbitalLighting::HabitatAxialCandelas * AxialStripBrightness);
		// UE point-light tube tangent is local Z. Align with the cylinder X axis.
		Light->SetRelativeRotation(FRotator(-90., 0., 0.));
		Light->SetSourceLength(OrbitalLighting::HabitatAxialLength);
		Light->SetSourceRadius(OrbitalLighting::HabitatAxialRadius);
		Light->SetAttenuationRadius(OrbitalLighting::HabitatAxialAttenuationRadius);
		Light->SetTemperature(OrbitalLighting::HabitatAxialTemperatureKelvin);
		Light->SetSpecularScale(.25f);
	}
}

void AOrbitalHabitat::BeginPlay()
{
	Super::BeginPlay();
	ApplyTrussLighting();
	EnsureMovableHierarchy();
	UpdateInteriorLightSignificance();
}

void AOrbitalHabitat::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateInteriorLightSignificance();
	UpdateInteriorHaze();
}

void AOrbitalHabitat::UpdateInteriorHaze()
{
	const bool bActive = bAxialLightsActive && InteriorHaze > 0.f;
	const bool bGlobalChanged = (bActive != bCachedHazeActive)
		|| !FMath::IsNearlyEqual(InteriorHaze, CachedHazeIntensity, 1e-3f)
		|| !FMath::IsNearlyEqual(AxialStripBrightness, CachedHazeStrip, 1e-3f)
		|| CachedHazeDays.Num() != HazeVolumes.Num();

	if (!bActive)
	{
		if (bGlobalChanged)
		{
			for (ULocalFogVolumeComponent* Fog : HazeVolumes)
			{
				if (IsValid(Fog))
				{
					Fog->SetVisibility(false);
				}
			}
			bCachedHazeActive = false;
			CachedHazeIntensity = InteriorHaze;
			CachedHazeStrip = AxialStripBrightness;
		}
		return;
	}

	if (CachedHazeDays.Num() != HazeVolumes.Num())
	{
		CachedHazeDays.Init(-1.f, HazeVolumes.Num());
	}

	for (int32 I = 0; I < HazeVolumes.Num(); ++I)
	{
		ULocalFogVolumeComponent* Fog = HazeVolumes[I];
		if (!IsValid(Fog)) continue;
		if (!Fog->IsVisible())
		{
			Fog->SetVisibility(true);
		}

		// Analytic local fog does not scatter the stellar point light. Sample
		// window visibility at the volume centre, softened over its footprint.
		const FVector P = Fog->GetRelativeLocation() * .01;
		const FVector D = (LocalSunMeters - P).GetSafeNormal();
		const double A = FMath::Max(1.e-7, D.Y*D.Y + D.Z*D.Z);
		const double B = P.Y*D.Y + P.Z*D.Z;
		const double T = (FMath::Sqrt(B*B + A*(450.*450. - P.Y*P.Y - P.Z*P.Z)) - B) / A;
		const FVector Hit = P + T*D;
		const double C = -Hit.Z / 450.;
		const double Pane = (1. - FMath::SmoothStep(-.98, .98, C*(4.*C*C - 3.)))
			* (1. - FMath::SmoothStep(690., 1070., FMath::Abs(Hit.X)));
		// Quantize to avoid recreating render proxies for imperceptible changes.
		const float Day = LocalSunMeters.IsNearlyZero() ? 0.f :
			FMath::RoundToFloat(64.f * FMath::Clamp(float(Pane) * WindowTransmission * SunlitGain, 0.f, 1.f)) / 64.f;
		if (!bGlobalChanged && FMath::IsNearlyEqual(Day, CachedHazeDays[I], 1e-4f))
		{
			continue;
		}
		CachedHazeDays[I] = Day;
		const float Density = FMath::Sqrt(InteriorHaze * (.23f + .77f * Day));
		Fog->SetRadialFogExtinction(.016f * Density);
		Fog->SetHeightFogExtinction(.008f * Density);
		const float Strip = .003f * AxialStripBrightness;
		Fog->SetFogEmissive(FLinearColor(.76f*Strip + .33f*Day, .9f*Strip + .30f*Day, Strip + .23f*Day));
	}
	bCachedHazeActive = true;
	CachedHazeIntensity = InteriorHaze;
	CachedHazeStrip = AxialStripBrightness;
}

void AOrbitalHabitat::UpdateInteriorLightSignificance()
{
	const UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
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
			SkinnedFoliage->SetCastShadow(!bSkShrub);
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
		// Runtime meadow batches own both their material fade and their cull distances.
		if (bIsGroundCover && Foliage->GetName().StartsWith(TEXT("Oasis"))) continue;

		Foliage->SetComponentTickEnabled(false);
		Foliage->bNeverDistanceCull = false;
		// Critical for orbiting PCG foliage: enable conservative bounds so revolution transforms
		// the component box once instead of walking all PerInstanceSMData on the GameThread every frame.
		Foliage->SetUseConservativeBounds(true);

		if (bIsGroundCover)
		{
			Foliage->SetCastShadow(false);
			Foliage->SetAffectDynamicIndirectLighting(false);
			if (MeshName.StartsWith(TEXT("SM_MWAM_Grass")))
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
			Foliage->SetWorldPositionOffsetDisableDistance(2600);
		}
		else
		{
			// The canopy shader eases to rest at 22 m before the hard WPO cutoff.
			Foliage->SetCastShadow(true);
			Foliage->SetCullDistances(220000, 260000);
			Foliage->SetWorldPositionOffsetDisableDistance(2600);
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
		Foliage->SetEvaluateWorldPositionOffset(bLocalWind);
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
