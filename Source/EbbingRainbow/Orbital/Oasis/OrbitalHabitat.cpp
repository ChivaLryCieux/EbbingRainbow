#include "Orbital/Oasis/OrbitalHabitat.h"
#include "Core/ERAssetCatalog.h"
#include "Orbital/Structures/OrbitalSatellite.h"
#include "Orbital/Oasis/OrbitalMeadowStreamer.h"
#include "Orbital/Oasis/OrbitalOasisGameplay.h"
#include "Orbital/Oasis/OrbitalOasisHall.h"
#include "Orbital/Structures/OrbitalPillarLinks.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/InstancedSkinnedMeshComponent.h"
#include "Components/LocalFogVolumeComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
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
	RebuildOasisEditorPreview();
}

void AOrbitalHabitat::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyTrussLighting();
	UpdateInteriorHaze();
	RebuildOasisEditorPreview();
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
	ClearOasisEditorPreview();
	ApplyTrussLighting();
	EnsureMovableHierarchy();
	UpdateInteriorLightSignificance();
}

void AOrbitalHabitat::ClearOasisEditorPreview()
{
#if WITH_EDITORONLY_DATA
	for (USceneComponent* Comp : OasisPreviewComponents)
	{
		if (IsValid(Comp)) Comp->DestroyComponent();
	}
	OasisPreviewComponents.Reset();
	for (USceneComponent* Comp : FallbackPillarPreviewComponents)
	{
		if (IsValid(Comp)) Comp->DestroyComponent();
	}
	FallbackPillarPreviewComponents.Reset();
	for (USceneComponent* Comp : PillarLinksPreviewComponents)
	{
		if (IsValid(Comp)) Comp->DestroyComponent();
	}
	PillarLinksPreviewComponents.Reset();
	if (USceneComponent* Comp = MeridianZiplinePreview.Get())
	{
		Comp->DestroyComponent();
	}
	MeridianZiplinePreview.Reset();
#endif
}

void AOrbitalHabitat::RefreshPillarLinksPreview()
{
#if WITH_EDITOR
	for (USceneComponent* Comp : PillarLinksPreviewComponents)
	{
		if (IsValid(Comp)) Comp->DestroyComponent();
	}
	PillarLinksPreviewComponents.Reset();
	for (USceneComponent* Comp : FallbackPillarPreviewComponents)
	{
		if (IsValid(Comp)) Comp->DestroyComponent();
	}
	FallbackPillarPreviewComponents.Reset();

	const UWorld* World = GetWorld();
	if (!World || World->IsGameWorld() || IsTemplate() || !GetRootComponent())
	{
		return;
	}

	TArray<AActor*> AttachedActors;
	GetAttachedActors(AttachedActors);
	TArray<AOrbitalEnergyPillar*> PlacedPillars;
	for (AActor* Child : AttachedActors)
	{
		if (AOrbitalEnergyPillar* P = Cast<AOrbitalEnergyPillar>(Child))
		{
			PlacedPillars.Add(P);
		}
	}

	if (PlacedPillars.Num() == OrbitalOasisLayout::PillarCount)
	{
		TArray<FOasisPillarSite> PlacedSites;
		TArray<UStaticMeshComponent*> Tips;
		PlacedSites.Reserve(PlacedPillars.Num());
		Tips.Reserve(PlacedPillars.Num());
		const FTransform HabT = GetActorTransform();
		for (AOrbitalEnergyPillar* P : PlacedPillars)
		{
			P->EnsureEditorPreview();
			const FVector LocalPosCm = HabT.InverseTransformPosition(P->GetActorLocation());
			int32 ProjStrip = 0;
			double XM = 0.0, YM = 0.0;
			OrbitalOasisLayout::ProjectLocalPosToStripMeters(LocalPosCm, ProjStrip, XM, YM);
			PlacedSites.Add({ P->GetStripIndex(), XM, YM });
			Tips.Add(P->GetEmitterTetra());
		}
		for (auto* Links : UOrbitalPillarLinks::CreateForHabitat(GetRootComponent(), this, PlacedSites, Tips, true))
		{
			PillarLinksPreviewComponents.Add(Links);
		}
		return;
	}

	if (!PlacedPillars.IsEmpty())
	{
		return;
	}

	const FOasisMaterials Mats = OrbitalOasisLayout::LoadMaterials(GetTransientPackage());
	UMaterialInstanceDynamic* CoolWhiteMID = nullptr;
	if (Mats.GlowBase)
	{
		CoolWhiteMID = UMaterialInstanceDynamic::Create(Mats.GlowBase, GetTransientPackage());
		CoolWhiteMID->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(0.92f, 0.97f, 1.00f));
		CoolWhiteMID->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(0.66f, 0.84f, 1.00f));
		CoolWhiteMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 5.2f);
		CoolWhiteMID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
	}
	const EObjectFlags PreviewFlags = RF_Transient | RF_DuplicateTransient | RF_TextExportTransient;
	const TArray<FOasisPillarSite>& Sites = OrbitalOasisLayout::GetPillarSites();
	TArray<UStaticMeshComponent*> Tips;
	for (int32 I = 0; I < Sites.Num(); ++I)
	{
		const FOasisPillarSite& S = Sites[I];
		const FTransform LocalPose = OrbitalOasisLayout::ComputePillarFrame(S.Strip, S.XMeters, S.YMeters, FVector::OneVector);
		auto* PillarGroup = NewObject<USceneComponent>(this, NAME_None, PreviewFlags);
		PillarGroup->SetupAttachment(GetRootComponent());
		PillarGroup->SetMobility(EComponentMobility::Movable);
		PillarGroup->SetRelativeTransform(LocalPose);
		PillarGroup->bIsEditorOnly = true;
		PillarGroup->RegisterComponent();
		FallbackPillarPreviewComponents.Add(PillarGroup);

		UStaticMeshComponent* Tetra = nullptr;
		UStaticMeshComponent* Ring = nullptr;
		TArray<UStaticMeshComponent*> PillarGlows;
		TArray<USceneComponent*> AllParts;
		OrbitalOasisLayout::BuildPillarVisuals(this, PillarGroup, I, Mats, true, Tetra, Ring, PillarGlows, CoolWhiteMID, &AllParts);
		for (USceneComponent* Part : AllParts) FallbackPillarPreviewComponents.Add(Part);
		Tips.Add(Tetra);
	}
	for (auto* Links : UOrbitalPillarLinks::CreateForHabitat(GetRootComponent(), this, Sites, Tips, true))
	{
		PillarLinksPreviewComponents.Add(Links);
	}
#endif
}

void AOrbitalHabitat::RebuildOasisEditorPreview()
{
#if WITH_EDITOR
	ClearOasisEditorPreview();
	const UWorld* World = GetWorld();
	if (!World || World->IsGameWorld() || IsTemplate() || !GetRootComponent())
	{
		return;
	}

	const FOasisMaterials Mats = OrbitalOasisLayout::LoadMaterials(GetTransientPackage());
	UMaterialInstanceDynamic* CoolWhiteMID = nullptr;
	if (Mats.GlowBase)
	{
		CoolWhiteMID = UMaterialInstanceDynamic::Create(Mats.GlowBase, GetTransientPackage());
		CoolWhiteMID->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(0.92f, 0.97f, 1.00f));
		CoolWhiteMID->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(0.66f, 0.84f, 1.00f));
		CoolWhiteMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 5.2f);
		CoolWhiteMID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
	}
	const EObjectFlags PreviewFlags = RF_Transient | RF_DuplicateTransient | RF_TextExportTransient;

	auto MakeGroupRoot = [&](const FTransform& LocalT) -> USceneComponent*
	{
		auto* Group = NewObject<USceneComponent>(this, NAME_None, PreviewFlags);
		Group->SetupAttachment(GetRootComponent());
		Group->SetMobility(EComponentMobility::Movable);
		Group->SetRelativeTransform(LocalT);
		Group->bIsEditorOnly = true;
		Group->RegisterComponent();
		OasisPreviewComponents.Add(Group);
		return Group;
	};

	TArray<USceneComponent*> SubRoots;
	TArray<UStaticMeshComponent*> SubGlows;

	FOrbitalSatellite::Preview(GetRootComponent(), OasisPreviewComponents);

	// 1. Closed iris door preview at local -X mouth
	USceneComponent* DoorGroup = MakeGroupRoot(FTransform(FQuat::Identity, FVector(OrbitalOasisLayout::DoorLocalX, 0.0, 0.0), FVector::OneVector));
	OrbitalOasisLayout::BuildDoorPetals(this, DoorGroup, Mats, true, SubRoots, SubGlows, CoolWhiteMID);
	for (USceneComponent* R : SubRoots) OasisPreviewComponents.Add(R);
	for (UStaticMeshComponent* G : SubGlows) OasisPreviewComponents.Add(G);

	// 2. Energy pillars & laser links preview (binds placed AOrbitalEnergyPillar actors when present)
	RefreshPillarLinksPreview();

	// 3. Orrery boss preview at exact Eye pose on Main Greenway (-600 m)
	FTransform EyeT;
	FVector InwardDir;
	OrbitalOasisLayout::ComputeOrreryPose(FVector::OneVector, EyeT, InwardDir);
	USceneComponent* OrreryGroup = MakeGroupRoot(EyeT);
	UStaticMeshComponent* Core = nullptr;
	TArray<UStaticMeshComponent*> Tetras;
	TArray<UStaticMeshComponent*> OrreryGlows;
	OrbitalOasisLayout::BuildOrreryVisuals(this, OrreryGroup, Mats, true, Core, Tetras, OrreryGlows, CoolWhiteMID);
	if (Core) OasisPreviewComponents.Add(Core);
	for (UStaticMeshComponent* T : Tetras) OasisPreviewComponents.Add(T);
	for (UStaticMeshComponent* G : OrreryGlows) OasisPreviewComponents.Add(G);
	OrbitalOasisLayout::BuildOrreryRingPreview(this, OrreryGroup, Mats, CoolWhiteMID, OasisPreviewComponents);

	// 4. Ruined Landing Pad (0 m) + Main Greenway monumental gates & spires preview (shared geometry with PIE)
	UMaterialInstanceDynamic* AmberMID = nullptr;
	if (Mats.GlowBase)
	{
		AmberMID = UMaterialInstanceDynamic::Create(Mats.GlowBase, GetTransientPackage());
		AmberMID->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(1.00f, 0.56f, 0.12f));
		AmberMID->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(0.82f, 0.34f, 0.04f));
		AmberMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 3.2f);
		AmberMID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
	}
	OrbitalOasisLayout::BuildOasisRuinsPreview(this, GetRootComponent(), Mats, AmberMID ? AmberMID : CoolWhiteMID, OasisPreviewComponents);

	// 5. Meridian wheel-to-wheel radial zipline preview (transient editor-only, shared geometry & NS_Zipline with runtime)
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		if (!IsValid(*It) || !It->ActorHasTag(TEXT("Orbital_Meridian"))) continue;
		TInlineComponentArray<UOrbitalPillarLinks*> OldLinks(*It);
		for (UOrbitalPillarLinks* Comp : OldLinks)
		{
			if (IsValid(Comp)) Comp->DestroyComponent();
		}
		MeridianZiplinePreview = UOrbitalPillarLinks::CreateForMeridian(It->GetRootComponent(), FVector::OneVector, true);
		break;
	}
#endif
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
	if (bMovableHierarchyApplied)
	{
		return;
	}
	bMovableHierarchyApplied = true;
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
	UMaterialInterface* OrbitalLeaves = UERAssetCatalog::Load<UMaterialInterface>(
		this, TEXT("/Game/Orbital/Foliage/MI_OrbitalTreeLeaves.MI_OrbitalTreeLeaves"));
	UMaterialInterface* OrbitalBushLeaves = UERAssetCatalog::Load<UMaterialInterface>(
		this, TEXT("/Game/Orbital/Foliage/MI_OrbitalBushLeaves.MI_OrbitalBushLeaves"));
	UMaterialInterface* OrbitalGrass = UERAssetCatalog::Load<UMaterialInterface>(
		this, TEXT("/Game/Orbital/Foliage/MI_OrbitalGrass.MI_OrbitalGrass"));
	UMaterialInterface* OrbitalGroundCover = UERAssetCatalog::Load<UMaterialInterface>(
		this, TEXT("/Game/Orbital/Foliage/MI_OrbitalGroundCover.MI_OrbitalGroundCover"));

	// Orbit-safe Megaplant copies (LocalPosition noise + station-local instance pivot + gentle local-UV canopy wind).
	TMap<FName, UMaterialInterface*> OrbitalMegaMaterials;
	static const TCHAR* MegaOriginalNames[] = {
		TEXT("MI_Himalayan_Cedar_01_Bark"),
		TEXT("MI_Himalayan_Cedar_01_Foliage"),
		TEXT("MI_Japanese_Cypress_Bark_01"),
		TEXT("MI_Japanese_Cypress_Decorations_01"),
		TEXT("MI_Japanese_Cypress_Foliage_01"),
		TEXT("MI_Black_Alder_Bark_01"),
		TEXT("MI_Black_Alder_Foliage_01"),
		TEXT("MI_Ginkgo_Bark_01"),
		TEXT("MI_Ginkgo_Foliage_01"),
		TEXT("MI_Yoshino_Cherry_01_Bark"),
		TEXT("MI_Yoshino_Cherry_01_Foliage"),
		TEXT("MI_Japanese_Knotweed_01_Foliage"),
	};
	for (const TCHAR* OrigName : MegaOriginalNames)
	{
		FString OrbitalName(OrigName);
		OrbitalName.RemoveFromStart(TEXT("MI_"));
		OrbitalName = TEXT("MI_Orbital_") + OrbitalName;
		const FString AssetPath = FString::Printf(TEXT("/Game/Orbital/Foliage/Megaplant/%s.%s"), *OrbitalName, *OrbitalName);
		if (UMaterialInterface* Loaded = UERAssetCatalog::Load<UMaterialInterface>(this, *AssetPath))
		{
			OrbitalMegaMaterials.Add(FName(OrigName), Loaded);
		}
	}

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
			bool bLocalMegaWind = false;
			const int32 NumMegaSlots = SkinnedFoliage->GetNumMaterials();
			for (int32 Slot = 0; Slot < NumMegaSlots; ++Slot)
			{
				UMaterialInterface* SlotMat = SkinnedFoliage->GetMaterial(Slot);
				if (!SlotMat) continue;
				if (UMaterialInterface* const* Found = OrbitalMegaMaterials.Find(SlotMat->GetFName()))
				{
					SkinnedFoliage->SetMaterial(Slot, *Found);
					SlotMat = *Found;
				}
				const UMaterial* Base = SlotMat->GetMaterial();
				if (Base && Base->GetFName() == TEXT("MA_OrbitalMegaTrees"))
				{
					bLocalMegaWind = true;
				}
			}
			SkinnedFoliage->SetEvaluateWorldPositionOffset(bLocalMegaWind);
			SkinnedFoliage->SetWorldPositionOffsetDisableDistance(bSkShrub ? 2600 : 3000);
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
	bMovableHierarchyApplied = false;
	Woodland->GenerateLocal(true);
}
#endif
