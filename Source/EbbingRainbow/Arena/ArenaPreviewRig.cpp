#include "Arena/ArenaPreviewRig.h"
#include "Arena/ArenaEffects.h"
#include "Arena/ArenaLayout.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

namespace
{
	constexpr EObjectFlags GPreviewComponentFlags =
		RF_Transient | RF_DuplicateTransient | RF_TextExportTransient;

	UStaticMesh* PreviewShape(ArenaLayout::EShape Shape)
	{
		switch (Shape)
		{
		case ArenaLayout::EShape::Cylinder: return ArenaFX::LoadBasicShape(TEXT("Cylinder"));
		case ArenaLayout::EShape::Sphere: return ArenaFX::LoadBasicShape(TEXT("Sphere"));
		case ArenaLayout::EShape::Cube:
		default: return ArenaFX::LoadBasicShape(TEXT("Cube"));
		}
	}
}

AArenaPreviewRig::AArenaPreviewRig()
{
	PrimaryActorTick.bCanEverTick = false;
	bIsEditorOnlyActor = true;
	SetCanBeDamaged(false);

	PreviewRoot = CreateDefaultSubobject<USceneComponent>(TEXT("PreviewRoot"));
	PreviewRoot->SetMobility(EComponentMobility::Static);
	SetRootComponent(PreviewRoot);
}

void AArenaPreviewRig::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (UWorld* World = GetWorld())
	{
		if (World->IsGameWorld())
		{
			return;
		}
	}
	BuildEditorPreview();
}

void AArenaPreviewRig::ClearEditorPreview()
{
	for (TObjectPtr<UActorComponent>& Comp : PreviewComponents)
	{
		if (Comp && Comp->IsRegistered())
		{
			Comp->DestroyComponent();
		}
	}
	PreviewComponents.Reset();
}

void AArenaPreviewRig::BuildEditorPreview()
{
	ClearEditorPreview();

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Shared arena geometry through instanced static meshes (one per material + primitive).
	TMap<FString, UInstancedStaticMeshComponent*> Groups;
	for (const ArenaLayout::FPart& Part : ArenaLayout::BuildParts())
	{
		const FString Key = Part.Material.ToString() + TEXT("|") + FString::FromInt(static_cast<int32>(Part.Shape));
		UInstancedStaticMeshComponent* Group = Groups.FindRef(Key);
		if (!Group)
		{
			Group = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, GPreviewComponentFlags);
			Group->bIsEditorOnly = true;
			Group->SetMobility(EComponentMobility::Static);
			Group->SetupAttachment(PreviewRoot);
			Group->SetStaticMesh(PreviewShape(Part.Shape));
			const FString MatName = Part.Material.ToString();
			const FString MatPath = FString::Printf(TEXT("/Game/Arena/Materials/MI_Arena_%s.MI_Arena_%s"), *MatName, *MatName);
			if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, *MatPath))
			{
				Group->SetMaterial(0, Material);
			}
			Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Group->SetCanEverAffectNavigation(false);
			Group->SetCastShadow(false);
			Groups.Add(Key, Group);
			PreviewComponents.Add(Group);
		}
		Group->AddInstance(FTransform(Part.Rotation, Part.Center, Part.Size / 100.f), false);
	}
	for (TPair<FString, UInstancedStaticMeshComponent*>& Pair : Groups)
	{
		if (Pair.Value)
		{
			Pair.Value->RegisterComponent();
		}
	}

	ArenaLayout::BuildPrismGallery(PreviewRoot, PreviewComponents);
	// Static rest-pose Queen, rotated to face the player spawn exactly like the runtime boss.
	static const TCHAR* PartNames[] = {
		TEXT("Body"), TEXT("Carapace"), TEXT("Head"), TEXT("Abdomen"), TEXT("HatchL"), TEXT("HatchR"),
		TEXT("LegFrontL"), TEXT("LegFrontR"), TEXT("LegMidFL"), TEXT("LegMidFR"),
		TEXT("LegMidRL"), TEXT("LegMidRR"), TEXT("LegRearL"), TEXT("LegRearR")
	};
	for (const TCHAR* PartName : PartNames)
	{
		UStaticMesh* Mesh = ArenaFX::LoadQueenMesh(PartName);
		if (!Mesh)
		{
			continue;
		}
		UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this, NAME_None, GPreviewComponentFlags);
		Comp->bIsEditorOnly = true;
		Comp->SetMobility(EComponentMobility::Static);
		Comp->SetupAttachment(PreviewRoot);
		Comp->SetStaticMesh(Mesh);
		Comp->SetRelativeLocationAndRotation(ArenaLayout::QueenOrigin(), FRotator(0.f, 180.f, 0.f));
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCanEverAffectNavigation(false);
		Comp->SetCastShadow(true);
		Comp->RegisterComponent();
		PreviewComponents.Add(Comp);
	}

	// Editor-only lighting so the preview reads without touching the saved world.
	{
		UDirectionalLightComponent* Sun = NewObject<UDirectionalLightComponent>(this, NAME_None, GPreviewComponentFlags);
		Sun->bIsEditorOnly = true;
		Sun->SetMobility(EComponentMobility::Movable);
		Sun->SetupAttachment(PreviewRoot);
		Sun->SetRelativeRotation(FRotator(-38.f, 32.f, 0.f));
		Sun->SetIntensity(4.2f);
		Sun->SetForwardShadingPriority(1);
		Sun->SetLightColor(FLinearColor(1.f, 0.84f, 0.68f));
		Sun->SetCastShadows(true);
		Sun->RegisterComponent();
		PreviewComponents.Add(Sun);

		UDirectionalLightComponent* Fill = NewObject<UDirectionalLightComponent>(this, NAME_None, GPreviewComponentFlags);
		Fill->bIsEditorOnly = true;
		Fill->SetMobility(EComponentMobility::Movable);
		Fill->SetupAttachment(PreviewRoot);
		Fill->SetRelativeRotation(FRotator(-28.f, -142.f, 0.f));
		Fill->SetIntensity(1.25f);
		Fill->SetLightColor(FLinearColor(0.42f, 0.62f, 1.f));
		Fill->SetCastShadows(false);
		Fill->RegisterComponent();
		PreviewComponents.Add(Fill);
	}
}
