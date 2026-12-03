// Copyright Epic Games, Inc. All Rights Reserved.

#include "DroneSystem/RecycleDepositZone.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

ARecycleDepositZone::ARecycleDepositZone()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	PlaceholderCube = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlaceholderCube"));
	PlaceholderCube->SetupAttachment(Root);
	PlaceholderCube->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ARecycleDepositZone::BeginPlay()
{
	Super::BeginPlay();

	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	PlaceholderCube->SetStaticMesh(Cube);
	if (UMaterialInterface* PlaceholderMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/DefaultMaterial.DefaultMaterial")))
	{
		PlaceholderCube->SetMaterial(0, PlaceholderMaterial);
	}

	InitializeZone(RadiusCm);
}

void ARecycleDepositZone::InitializeZone(float InRadiusCm)
{
	RadiusCm = FMath::Max(100.0f, InRadiusCm);
	PlaceholderCube->SetRelativeLocation(FVector(0.0f, 0.0f, 200.0f));
	PlaceholderCube->SetRelativeScale3D(FVector(1.2f, 1.2f, 0.8f));
}

bool ARecycleDepositZone::ContainsLocation(const FVector& WorldPos) const
{
	const FVector Center = GetActorLocation();
	if (FVector::DistSquared2D(WorldPos, Center) > RadiusCm * RadiusCm) { return false; }
	return FMath::Abs(WorldPos.Z - Center.Z) < 700.0f;
}
