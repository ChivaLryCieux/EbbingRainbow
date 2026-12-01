// Copyright Epic Games, Inc. All Rights Reserved.

#include "DroneSystem/RecycleDepositZone.h"

#include "Core/ERAssetCatalog.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"

ARecycleDepositZone::ARecycleDepositZone()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	BeamMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BeamMesh"));
	BeamMesh->SetupAttachment(Root);
	BeamMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	GroundDisk = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GroundDisk"));
	GroundDisk->SetupAttachment(Root);
	GroundDisk->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	ZoneLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("ZoneLight"));
	ZoneLight->SetupAttachment(Root);
	ZoneLight->SetRelativeLocation(FVector(0.0f, 0.0f, 260.0f));
	ZoneLight->SetIntensity(2400.0f);
	ZoneLight->SetLightColor(FLinearColor(0.15f, 0.85f, 1.0f, 1.0f));
	ZoneLight->SetAttenuationRadius(1400.0f);
}

void ARecycleDepositZone::BeginPlay()
{
	Super::BeginPlay();

	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (!Cylinder && UERAssetCatalog::Get(this))
	{
		Cylinder = UERAssetCatalog::Get(this)->LoadAsset<UStaticMesh>(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	}
	BeamMesh->SetStaticMesh(Cylinder);
	GroundDisk->SetStaticMesh(Cylinder);

	UMaterialInterface* Glow = nullptr;
	if (UERAssetCatalog* Catalog = UERAssetCatalog::Get(this))
	{
		Glow = Catalog->LoadAsset<UMaterialInterface>(TEXT("/Game/Run/Materials/M_Route_Glow.M_Route_Glow"));
	}
	if (Glow)
	{
		UMaterialInstanceDynamic* BeamMat = UMaterialInstanceDynamic::Create(Glow, this);
		BeamMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.20f, 0.90f, 1.35f, 1.0f));
		BeamMat->SetScalarParameterValue(TEXT("Intensity"), 1.15f);
		BeamMat->SetScalarParameterValue(TEXT("Power"), 1.15f);
		BeamMat->SetScalarParameterValue(TEXT("EndFade"), 0.75f);
		BeamMesh->SetMaterial(0, BeamMat);

		UMaterialInstanceDynamic* DiskMat = UMaterialInstanceDynamic::Create(Glow, this);
		DiskMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.15f, 0.75f, 1.1f, 1.0f));
		DiskMat->SetScalarParameterValue(TEXT("Intensity"), 0.9f);
		DiskMat->SetScalarParameterValue(TEXT("Power"), 2.8f);
		GroundDisk->SetMaterial(0, DiskMat);
	}

	InitializeZone(RadiusCm);
}

void ARecycleDepositZone::InitializeZone(float InRadiusCm)
{
	RadiusCm = FMath::Max(100.0f, InRadiusCm);

	// Engine Cylinder: r=50, h=100. 竖直回收光束和地面范围盘共用同一网格。
	const float XY = RadiusCm / 50.0f;
	BeamMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 420.0f));
	BeamMesh->SetRelativeScale3D(FVector(XY * 0.045f, XY * 0.045f, 8.4f));
	GroundDisk->SetRelativeLocation(FVector(0.0f, 0.0f, 6.0f));
	GroundDisk->SetRelativeScale3D(FVector(XY, XY, 0.12f));
	ZoneLight->SetAttenuationRadius(RadiusCm * 1.35f);
}

void ARecycleDepositZone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	VisualTime += DeltaSeconds;
	const float Pulse = 0.5f + 0.5f * FMath::Sin(VisualTime * 2.2f);
	ZoneLight->SetIntensity(1800.0f + 900.0f * Pulse);
}

bool ARecycleDepositZone::ContainsLocation(const FVector& WorldPos) const
{
	const FVector Center = GetActorLocation();
	if (FVector::DistSquared2D(WorldPos, Center) > RadiusCm * RadiusCm) { return false; }
	return FMath::Abs(WorldPos.Z - Center.Z) < 700.0f;
}
