// Copyright Epic Games, Inc. All Rights Reserved.

#include "Sanctum/SanctumDispatchActor.h"

#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERLog.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Legacy/Hall/HallHUD.h"
#include "Legacy/Hall/HallPlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const TCHAR* DefaultDispatchPortraitPath = TEXT("/Game/UI/Textures/T_UI_SanctumDispatchPortrait.T_UI_SanctumDispatchPortrait");
}

ASanctumDispatchActor::ASanctumDispatchActor()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	PlaceholderMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlaceholderMesh"));
	PlaceholderMesh->SetupAttachment(SceneRoot);
	PlaceholderMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	PlaceholderMesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	PlaceholderMesh->SetGenerateOverlapEvents(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshFinder(
		TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMeshFinder.Succeeded())
	{
		PlaceholderMesh->SetStaticMesh(CubeMeshFinder.Object);
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> AshlarMatFinder(
		TEXT("/Game/Sanctum/Art/M_SanctumAshlar.M_SanctumAshlar"));
	if (AshlarMatFinder.Succeeded())
	{
		PlaceholderMaterial = AshlarMatFinder.Object;
	}

	InteractionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("InteractionSphere"));
	InteractionSphere->SetupAttachment(SceneRoot);
	InteractionSphere->SetSphereRadius(InteractionRadius);
	InteractionSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	InteractionSphere->SetGenerateOverlapEvents(false);
	InteractionSphere->SetHiddenInGame(true);

	PortraitTexture = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(DefaultDispatchPortraitPath));

	ApplyPlaceholderTransformAndMaterial();
}

void ASanctumDispatchActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyPlaceholderTransformAndMaterial();
}

void ASanctumDispatchActor::BeginPlay()
{
	Super::BeginPlay();
	ApplyPlaceholderTransformAndMaterial();
}

void ASanctumDispatchActor::ApplyPlaceholderTransformAndMaterial()
{
	const FVector SafeSize(
		FMath::Max(10.0f, PlaceholderSize.X),
		FMath::Max(10.0f, PlaceholderSize.Y),
		FMath::Max(10.0f, PlaceholderSize.Z));

	if (PlaceholderMesh)
	{
		PlaceholderMesh->SetRelativeScale3D(SafeSize / 100.0f);
		PlaceholderMesh->SetRelativeLocation(FVector(0.0f, 0.0f, SafeSize.Z * 0.5f));

		if (PlaceholderMaterial)
		{
			PlaceholderMesh->SetMaterial(0, PlaceholderMaterial);
		}
		else if (UMaterialInterface* BaseShapeMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
		{
			UMaterialInstanceDynamic* FallbackMat = UMaterialInstanceDynamic::Create(BaseShapeMat, this);
			if (FallbackMat)
			{
				FallbackMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.09f, 0.10f, 0.12f, 1.0f));
				PlaceholderMesh->SetMaterial(0, FallbackMat);
			}
		}
	}

	if (InteractionSphere)
	{
		InteractionSphere->SetRelativeLocation(FVector(0.0f, 0.0f, SafeSize.Z * 0.5f));
		InteractionSphere->SetSphereRadius(FMath::Max(40.0f, InteractionRadius));
	}
}

void ASanctumDispatchActor::Interact(AHallPlayerController* RequestingController)
{
	if (!RequestingController)
	{
		return;
	}
	if (AHallHUD* HallHUD = Cast<AHallHUD>(RequestingController->GetHUD()))
	{
		HallHUD->OpenSanctumDispatchPanel(this);
		return;
	}
	UE_LOG(LogERHall, Warning, TEXT("[SanctumDispatch] Interact ignored: owning HUD is not AHallHUD."));
}

bool ASanctumDispatchActor::IsInteractionCandidate(const FVector& ViewLocation, const FVector& ViewForward, float& OutDistanceSq) const
{
	const float HalfHeight = FMath::Max(10.0f, PlaceholderSize.Z) * 0.5f;
	const FVector Center = GetActorLocation() + FVector(0.0f, 0.0f, HalfHeight);
	OutDistanceSq = FVector::DistSquared(ViewLocation, Center);

	const float Radius = FMath::Max(40.0f, InteractionRadius);
	if (OutDistanceSq > FMath::Square(Radius))
	{
		return false;
	}
	if (OutDistanceSq <= FMath::Square(FMath::Max(0.0f, CloseRangeOverride)))
	{
		return true;
	}

	FVector ToActor2D = Center - ViewLocation;
	ToActor2D.Z = 0.0f;
	FVector View2D = ViewForward;
	View2D.Z = 0.0f;
	if (!ToActor2D.Normalize() || !View2D.Normalize())
	{
		return true;
	}
	return FVector::DotProduct(View2D, ToActor2D) >= MinViewDot;
}

UTexture2D* ASanctumDispatchActor::ResolvePortraitTexture() const
{
	if (UTexture2D* Loaded = PortraitTexture.LoadSynchronous())
	{
		return Loaded;
	}
	return LoadObject<UTexture2D>(nullptr, DefaultDispatchPortraitPath);
}
