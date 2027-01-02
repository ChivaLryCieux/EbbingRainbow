// Copyright Epic Games, Inc. All Rights Reserved.

#include "Environment/Architecture/ERMonumentActor.h"

#include "Components/DynamicMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERLog.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Environment/Architecture/ERMonumentBaker.h"
#include "GeometryScript/CollisionFunctions.h"
#include "Materials/MaterialInterface.h"
#include "UDynamicMesh.h"

namespace
{
	const FName MonumentGeneratedTag(TEXT("ERMonumentGenerated"));
	constexpr EObjectFlags TransientComponentFlags =
		RF_Transient | RF_DuplicateTransient | RF_TextExportTransient;

	FName ResolveCollisionProfile(EERMonumentCollisionMode Mode, bool bIsPreviewOnly)
	{
		if (bIsPreviewOnly || Mode == EERMonumentCollisionMode::NoCollision)
		{
			return UCollisionProfile::NoCollision_ProfileName;
		}
		return UCollisionProfile::BlockAll_ProfileName;
	}
}

AERMonumentActor::AERMonumentActor()
{
	PrimaryActorTick.bCanEverTick = false;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("MonumentRoot"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;
}

void AERMonumentActor::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	if (IsTemplate())
	{
		return;
	}
	if (GeneratedStaticComponents.IsEmpty() && GeneratedDynamicComponents.IsEmpty())
	{
		RebuildMonumentVisuals();
	}
}

void AERMonumentActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (!IsTemplate())
	{
		RebuildMonumentVisuals();
	}
}

void AERMonumentActor::BeginPlay()
{
	Super::BeginPlay();
	// Ensure runtime always uses baked Nanite StaticMeshes when available.
	if (HasValidBakedParts() && GeneratedStaticComponents.IsEmpty())
	{
		RebuildMonumentVisuals();
	}
}

#if WITH_EDITOR
void AERMonumentActor::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	if (IsTemplate())
	{
		return;
	}

	const FName PropName = Event.GetPropertyName();
	const bool bIsDisplayOrBakeProp =
		PropName == GET_MEMBER_NAME_CHECKED(AERMonumentActor, DisplayMode)
		|| PropName == GET_MEMBER_NAME_CHECKED(AERMonumentActor, BakeSettings)
		|| PropName == GET_MEMBER_NAME_CHECKED(AERMonumentActor, bAutoPreviewOnShapeEdit);

	// When tweaking shape parameters interactively, switch to live dynamic preview so sliders respond immediately.
	if (!bIsDisplayOrBakeProp && bAutoPreviewOnShapeEdit && Event.ChangeType != EPropertyChangeType::Interactive)
	{
		if (DisplayMode == EERMonumentDisplayMode::BakedStaticMesh)
		{
			DisplayMode = EERMonumentDisplayMode::LiveDynamicPreview;
		}
	}

	// Skip heavy boolean rebuilds while mid-drag if desired; rebuild cleanly on release or discrete edits.
	if (Event.ChangeType != EPropertyChangeType::Interactive)
	{
		RebuildMonumentVisuals();
	}
}

void AERMonumentActor::PostEditUndo()
{
	Super::PostEditUndo();
	if (!IsTemplate())
	{
		RebuildMonumentVisuals();
	}
}
#endif

void AERMonumentActor::BuildMonumentParts_Implementation(
	EERMonumentQualityTier Quality,
	TArray<FERMonumentPartSpec>& OutParts) const
{
	// Base class produces no geometry; concrete C++ or Blueprint monument subclasses populate OutParts.
	(void)Quality;
	OutParts.Reset();
}

bool AERMonumentActor::HasValidBakedParts() const
{
	for (const FERMonumentBakedPart& Part : BakedParts)
	{
		if (Part.StaticMesh != nullptr)
		{
			return true;
		}
	}
	return false;
}

bool AERMonumentActor::ShouldRenderBakedMeshes() const
{
	if (!HasValidBakedParts())
	{
		return false;
	}

	const UWorld* World = GetWorld();
	const bool bIsGameWorld = World && World->IsGameWorld();
	if (bIsGameWorld)
	{
		// In PIE / Packaged game, always prefer baked Nanite/Lumen/Chaos StaticMeshes when present.
		return true;
	}

	return DisplayMode != EERMonumentDisplayMode::LiveDynamicPreview;
}

void AERMonumentActor::DestroyGeneratedComponents()
{
	for (TObjectPtr<UStaticMeshComponent>& Comp : GeneratedStaticComponents)
	{
		if (Comp)
		{
			Comp->DestroyComponent();
		}
	}
	GeneratedStaticComponents.Reset();

	for (TObjectPtr<UDynamicMeshComponent>& Comp : GeneratedDynamicComponents)
	{
		if (Comp)
		{
			Comp->DestroyComponent();
		}
	}
	GeneratedDynamicComponents.Reset();

	// Clean up any leftover transient tagged components after undo/reinstancing.
	TInlineComponentArray<UPrimitiveComponent*> Prims(this);
	for (UPrimitiveComponent* Prim : Prims)
	{
		if (Prim && Prim->ComponentHasTag(MonumentGeneratedTag))
		{
			Prim->DestroyComponent();
		}
	}
}

void AERMonumentActor::RebuildMonumentVisuals()
{
	if (IsTemplate() || !RootComponent)
	{
		return;
	}

	DestroyGeneratedComponents();

	if (ShouldRenderBakedMeshes())
	{
		SpawnBakedStaticMeshComponents();
	}
	else
	{
		SpawnLiveDynamicMeshComponents(EERMonumentQualityTier::Preview);
	}

	OnMonumentRebuilt();
}

void AERMonumentActor::SpawnBakedStaticMeshComponents()
{
	const UWorld* World = GetWorld();
	const bool bIsGameWorld = World && World->IsGameWorld();

	for (const FERMonumentBakedPart& Part : BakedParts)
	{
		if (!Part.StaticMesh)
		{
			continue;
		}

		UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this, NAME_None, TransientComponentFlags);
		Comp->ComponentTags.Add(MonumentGeneratedTag);
		if (!Part.PartName.IsNone())
		{
			Comp->ComponentTags.Add(Part.PartName);
		}
		Comp->SetupAttachment(RootComponent);
		Comp->SetMobility(EComponentMobility::Movable);
		Comp->SetRelativeTransform(Part.RelativeTransform);
		Comp->SetStaticMesh(Part.StaticMesh);
		Comp->SetCastShadow(Part.bCastShadow);
		Comp->SetAffectDistanceFieldLighting(Part.bAffectDistanceFieldLighting);
		Comp->SetVisibleInRayTracing(Part.bVisibleInRayTracing);
		Comp->SetGenerateOverlapEvents(false);
		Comp->SetCanEverAffectNavigation(false);
		Comp->SetCollisionProfileName(ResolveCollisionProfile(Part.CollisionMode, !bIsGameWorld));
		Comp->RegisterComponent();

		GeneratedStaticComponents.Add(Comp);
	}
}

void AERMonumentActor::SpawnLiveDynamicMeshComponents(EERMonumentQualityTier Quality)
{
	TArray<FERMonumentPartSpec> Parts;
	BuildMonumentParts(Quality, Parts);
	if (Parts.IsEmpty())
	{
		return;
	}

	const UWorld* World = GetWorld();
	const bool bIsGameWorld = World && World->IsGameWorld();

	for (const FERMonumentPartSpec& Part : Parts)
	{
		if (!Part.VisualMesh || Part.VisualMesh->GetTriangleCount() == 0)
		{
			continue;
		}

		UDynamicMeshComponent* Comp = NewObject<UDynamicMeshComponent>(this, NAME_None, TransientComponentFlags);
#if WITH_EDITORONLY_DATA
		// Preview meshes never persist to .umap; in editor worlds mark editor-only when intended as preview.
		Comp->bIsEditorOnly = !bIsGameWorld && HasValidBakedParts();
#endif
		Comp->ComponentTags.Add(MonumentGeneratedTag);
		if (!Part.PartName.IsNone())
		{
			Comp->ComponentTags.Add(Part.PartName);
		}
		Comp->SetupAttachment(RootComponent);
		Comp->SetMobility(EComponentMobility::Movable);
		Comp->SetRelativeTransform(Part.RelativeTransform);
		Comp->SetCastShadow(Part.bCastShadow);
		Comp->SetAffectDistanceFieldLighting(Part.bAffectDistanceFieldLighting);
		Comp->SetVisibleInRayTracing(Part.bVisibleInRayTracing);
		Comp->SetGenerateOverlapEvents(false);
		Comp->SetCanEverAffectNavigation(false);
		Comp->SetTangentsType(EDynamicMeshComponentTangentsMode::ExternallyProvided);

		if (UDynamicMesh* TargetCompMesh = Comp->GetDynamicMesh())
		{
			Part.VisualMesh->ProcessMesh([TargetCompMesh](const UE::Geometry::FDynamicMesh3& SrcMesh)
			{
				TargetCompMesh->SetMesh(SrcMesh);
			});
		}

		TArray<UMaterialInterface*> MaterialSet;
		MaterialSet.Reserve(Part.Materials.Num());
		for (const FERMonumentMaterialSlot& Slot : Part.Materials)
		{
			MaterialSet.Add(Slot.Material.Get());
		}
		if (!MaterialSet.IsEmpty())
		{
			Comp->ConfigureMaterialSet(MaterialSet, true);
		}

		const bool bNeedRuntimeCollision = bIsGameWorld && (Part.CollisionMode != EERMonumentCollisionMode::NoCollision);
		Comp->SetCollisionProfileName(ResolveCollisionProfile(Part.CollisionMode, !bNeedRuntimeCollision));
		if (bNeedRuntimeCollision)
		{
			if (Part.CollisionMode == EERMonumentCollisionMode::ComplexAsSimple)
			{
				Comp->SetComplexAsSimpleCollisionEnabled(true, true);
			}
			else
			{
				UDynamicMesh* ColSource = (Part.CollisionMode == EERMonumentCollisionMode::CustomCollisionMesh && Part.CollisionMesh)
					? Part.CollisionMesh.Get()
					: Part.VisualMesh.Get();
				FGeometryScriptCollisionFromMeshOptions HullOpts;
				HullOpts.bEmitTransaction = false;
				HullOpts.Method = EGeometryScriptCollisionGenerationMethod::ConvexHulls;
				HullOpts.MaxConvexHullsPerMesh = FMath::Clamp(Part.MaxConvexHulls, 1, 64);
				HullOpts.ConvexHullTargetFaceCount = FMath::Clamp(Part.ConvexHullTargetFaceCount, 8, 64);
				UGeometryScriptLibrary_CollisionFunctions::SetDynamicMeshCollisionFromMesh(ColSource, Comp, HullOpts);
			}
		}

		Comp->RegisterComponent();
		GeneratedDynamicComponents.Add(Comp);
	}
}

void AERMonumentActor::RebuildLivePreview()
{
	DisplayMode = EERMonumentDisplayMode::LiveDynamicPreview;
	RebuildMonumentVisuals();
}

void AERMonumentActor::BakeMonumentToStaticMeshes()
{
#if WITH_EDITOR
	UERMonumentBakeLibrary::BakeMonumentActor(this);
#else
	UE_LOG(LogEbbingRainbow, Warning, TEXT("[Monument] BakeMonumentToStaticMeshes is editor-only."));
#endif
}

void AERMonumentActor::BakeAndExportActorBlueprint()
{
#if WITH_EDITOR
	FERMonumentBakeResult Result = UERMonumentBakeLibrary::BakeMonumentActor(this);
	if (!Result.bSuccess)
	{
		return;
	}
	FString BpPath;
	FString Error;
	if (UERMonumentBakeLibrary::ExportMonumentActorBlueprint(this, BpPath, Error))
	{
		LastBakeSummary = FString::Printf(TEXT("%s | BP=%s"), *Result.Summary, *BpPath);
		MarkPackageDirty();
	}
	else
	{
		UE_LOG(LogEbbingRainbow, Error, TEXT("[Monument] Export blueprint failed: %s"), *Error);
	}
#else
	UE_LOG(LogEbbingRainbow, Warning, TEXT("[Monument] BakeAndExportActorBlueprint is editor-only."));
#endif
}

void AERMonumentActor::ClearBakedReferences()
{
#if WITH_EDITOR
	Modify();
#endif
	BakedParts.Reset();
	LastBakeSummary.Empty();
	DisplayMode = EERMonumentDisplayMode::LiveDynamicPreview;
	RebuildMonumentVisuals();
#if WITH_EDITOR
	MarkPackageDirty();
#endif
}

TArray<FERMonumentMaterialSlot> AERMonumentActor::BuildStandardSolidMaterials() const
{
	TArray<FERMonumentMaterialSlot> Slots;
	Slots.Reserve(4);

	auto AddSlot = [&Slots](FName Name, UMaterialInterface* Mat)
	{
		FERMonumentMaterialSlot Slot;
		Slot.SlotName = Name;
		Slot.Material = Mat;
		Slots.Add(Slot);
	};

	AddSlot(TEXT("Concrete"), ConcreteMaterial.Get());
	AddSlot(TEXT("Recess"), RecessMaterial ? RecessMaterial.Get() : ConcreteMaterial.Get());
	AddSlot(TEXT("Bronze"), BronzeMaterial.Get());
	AddSlot(TEXT("Emissive"), EmissiveMaterial.Get());
	return Slots;
}

TArray<FERMonumentMaterialSlot> AERMonumentActor::BuildStandardGlassMaterials() const
{
	TArray<FERMonumentMaterialSlot> Slots;
	FERMonumentMaterialSlot Slot;
	Slot.SlotName = TEXT("Glass");
	Slot.Material = GlassMaterial.Get();
	Slots.Add(Slot);
	return Slots;
}
