// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/DroneSystem/RecycleDepositZone.h"

#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERAssetCatalog.h"
#include "Core/ERLog.h"
#include "Legacy/DroneSystem/RecycleSoundscapeSubsystem.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

ARecycleDepositZone::ARecycleDepositZone()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	PedestalMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PedestalMesh"));
	PedestalMesh->SetupAttachment(Root);
	PedestalMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	LeftPillarMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftPillarMesh"));
	LeftPillarMesh->SetupAttachment(Root);
	LeftPillarMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	RightPillarMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightPillarMesh"));
	RightPillarMesh->SetupAttachment(Root);
	RightPillarMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	LintelMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LintelMesh"));
	LintelMesh->SetupAttachment(Root);
	LintelMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	RiftVeilMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RiftVeilMesh"));
	RiftVeilMesh->SetupAttachment(Root);
	RiftVeilMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RiftVeilMesh->SetCastShadow(false);

	SignalColumnMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SignalColumnMesh"));
	SignalColumnMesh->SetupAttachment(Root);
	SignalColumnMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SignalColumnMesh->SetCastShadow(false);

	BeaconLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("BeaconLight"));
	BeaconLight->SetupAttachment(Root);
	BeaconLight->SetRelativeLocation(FVector(0.0f, 0.0f, 440.0f));
	BeaconLight->SetIntensityUnits(ELightUnits::Candelas);
	BeaconLight->SetLightColor(FLinearColor(0.45f, 0.74f, 0.94f, 1.0f));
	BeaconLight->SetIntensity(1400.0f);
	BeaconLight->SetAttenuationRadius(2600.0f);
	BeaconLight->SetVolumetricScatteringIntensity(2.6f);
	BeaconLight->SetCastShadows(true);

	BeaconAudioComp = CreateDefaultSubobject<UAudioComponent>(TEXT("BeaconAudioComp"));
	BeaconAudioComp->SetupAttachment(Root);
	BeaconAudioComp->SetRelativeLocation(FVector(0.0f, 0.0f, 440.0f));
	BeaconAudioComp->bAutoActivate = false;
	BeaconAudioComp->bAllowSpatialization = true;
}

void ARecycleDepositZone::BeginPlay()
{
	Super::BeginPlay();

	UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* CylinderMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	UMaterialInterface* DarkMat = nullptr;
	UMaterialInterface* EmitBaseMat = nullptr;
	if (UERAssetCatalog* Catalog = UERAssetCatalog::Get(this))
	{
		DarkMat = Catalog->LoadAsset<UMaterialInterface>(TEXT("/Game/WFCKit/Materials/MI_WFC_Dark.MI_WFC_Dark"));
		EmitBaseMat = Catalog->LoadAsset<UMaterialInterface>(TEXT("/Game/WFCKit/Materials/M_WFC_Emissive.M_WFC_Emissive"));
	}
	UMaterialInterface* FallbackMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/DefaultMaterial.DefaultMaterial"));
	if (!DarkMat) { DarkMat = FallbackMat; }

	if (EmitBaseMat)
	{
		RiftVeilMID = UMaterialInstanceDynamic::Create(EmitBaseMat, this);
		SignalSlitMID = UMaterialInstanceDynamic::Create(EmitBaseMat, this);
		if (RiftVeilMID)
		{
			RiftVeilMID->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(0.32f, 0.62f, 0.82f, 1.0f));
			RiftVeilMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 2.2f);
		}
		if (SignalSlitMID)
		{
			SignalSlitMID->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(0.32f, 0.62f, 0.82f, 1.0f));
			SignalSlitMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 1.1f);
		}
	}

	if (CubeMesh)
	{
		PedestalMesh->SetStaticMesh(CubeMesh);
		PedestalMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 25.0f));
		PedestalMesh->SetRelativeScale3D(FVector(5.2f, 2.8f, 0.5f));
		if (DarkMat) { PedestalMesh->SetMaterial(0, DarkMat); }

		LeftPillarMesh->SetStaticMesh(CubeMesh);
		LeftPillarMesh->SetRelativeLocation(FVector(0.0f, -220.0f, 440.0f));
		LeftPillarMesh->SetRelativeScale3D(FVector(0.95f, 1.15f, 8.6f));
		if (DarkMat) { LeftPillarMesh->SetMaterial(0, DarkMat); }

		RightPillarMesh->SetStaticMesh(CubeMesh);
		RightPillarMesh->SetRelativeLocation(FVector(0.0f, 220.0f, 440.0f));
		RightPillarMesh->SetRelativeScale3D(FVector(0.95f, 1.15f, 8.6f));
		if (DarkMat) { RightPillarMesh->SetMaterial(0, DarkMat); }

		LintelMesh->SetStaticMesh(CubeMesh);
		LintelMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 885.0f));
		LintelMesh->SetRelativeScale3D(FVector(1.25f, 5.6f, 1.1f));
		if (DarkMat) { LintelMesh->SetMaterial(0, DarkMat); }

		RiftVeilMesh->SetStaticMesh(CubeMesh);
		RiftVeilMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 445.0f));
		RiftVeilMesh->SetRelativeScale3D(FVector(0.14f, 3.45f, 7.8f));
		if (RiftVeilMID) { RiftVeilMesh->SetMaterial(0, RiftVeilMID); }
		else if (FallbackMat) { RiftVeilMesh->SetMaterial(0, FallbackMat); }
	}

	if (CylinderMesh)
	{
		SignalColumnMesh->SetStaticMesh(CylinderMesh);
		SignalColumnMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 2480.0f));
		SignalColumnMesh->SetRelativeScale3D(FVector(0.09f, 0.09f, 32.0f));
		if (SignalSlitMID) { SignalColumnMesh->SetMaterial(0, SignalSlitMID); }
		else if (FallbackMat) { SignalColumnMesh->SetMaterial(0, FallbackMat); }
	}

	bVisualsBuilt = true;
	InitializeZone(RadiusCm);
	EnsureAudioInitialized();
}

void ARecycleDepositZone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bAudioInitialized)
	{
		EnsureAudioInitialized();
	}

	PulsePhase += DeltaSeconds;
	const float Period = bExtractionHoldActive ? 0.85f : 3.2f;
	const float Wave = 0.5f + 0.5f * FMath::Sin(PulsePhase * (2.0f * PI / Period));
	const FLinearColor PortalCol = bExtractionHoldActive
		? FLinearColor(0.78f, 0.92f, 1.0f, 1.0f)
		: FLinearColor(0.32f, 0.62f, 0.82f, 1.0f);

	if (BeaconLight)
	{
		BeaconLight->SetLightColor(PortalCol);
		BeaconLight->SetIntensity(bExtractionHoldActive
			? FMath::Lerp(3200.0f, 5800.0f, Wave)
			: FMath::Lerp(1100.0f, 1850.0f, Wave));
	}
	if (RiftVeilMID)
	{
		RiftVeilMID->SetVectorParameterValue(TEXT("EmissiveColor"), PortalCol);
		RiftVeilMID->SetScalarParameterValue(TEXT("EmissiveStrength"),
			bExtractionHoldActive ? FMath::Lerp(6.5f, 13.0f, Wave) : FMath::Lerp(1.8f, 3.2f, Wave));
	}
	if (SignalSlitMID)
	{
		SignalSlitMID->SetVectorParameterValue(TEXT("EmissiveColor"), PortalCol);
		SignalSlitMID->SetScalarParameterValue(TEXT("EmissiveStrength"),
			bExtractionHoldActive ? FMath::Lerp(3.2f, 5.5f, Wave) : FMath::Lerp(0.9f, 1.5f, Wave));
	}
	if (SignalColumnMesh)
	{
		const float ColumnRadius = bExtractionHoldActive
			? FMath::Lerp(0.14f, 0.24f, Wave)
			: FMath::Lerp(0.07f, 0.11f, Wave);
		SignalColumnMesh->SetRelativeScale3D(FVector(ColumnRadius, ColumnRadius, 32.0f));
	}
}

void ARecycleDepositZone::SetExtractionHoldActive(bool bActive)
{
	bExtractionHoldActive = bActive;
	if (BeaconAudioComp && BeaconAudioComp->IsPlaying())
	{
		BeaconAudioComp->SetPitchMultiplier(bActive ? 1.22f : 1.0f);
		BeaconAudioComp->SetVolumeMultiplier(bActive ? 1.0f : 0.85f);
	}
}

void ARecycleDepositZone::InitializeZone(float InRadiusCm)
{
	RadiusCm = FMath::Max(100.0f, InRadiusCm);
	if (bVisualsBuilt)
	{
		RebuildPerimeterPylons();
	}
}

void ARecycleDepositZone::RebuildPerimeterPylons()
{
	for (UStaticMeshComponent* Pylon : PerimeterPylons)
	{
		if (Pylon) { Pylon->DestroyComponent(); }
	}
	PerimeterPylons.Reset();

	UWorld* World = GetWorld();
	if (!World) { return; }

	UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!CubeMesh) { return; }

	UMaterialInterface* DarkMat = nullptr;
	if (UERAssetCatalog* Catalog = UERAssetCatalog::Get(this))
	{
		DarkMat = Catalog->LoadAsset<UMaterialInterface>(TEXT("/Game/WFCKit/Materials/MI_WFC_Dark.MI_WFC_Dark"));
	}
	if (!DarkMat)
	{
		DarkMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/DefaultMaterial.DefaultMaterial"));
	}

	const FVector Center = GetActorLocation();
	constexpr int32 NumPylons = 8;
	for (int32 i = 0; i < NumPylons; ++i)
	{
		const float Angle = (2.0f * PI * i) / NumPylons;
		const FVector OffsetXY(FMath::Cos(Angle) * RadiusCm, FMath::Sin(Angle) * RadiusCm, 0.0f);
		FVector PylonWorld = Center + OffsetXY;

		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(RecycleBeaconPylonGround), false);
		Params.AddIgnoredActor(this);
		if (World->LineTraceSingleByChannel(Hit, PylonWorld + FVector(0.0f, 0.0f, 2000.0f),
			PylonWorld - FVector(0.0f, 0.0f, 2500.0f), ECC_WorldStatic, Params))
		{
			PylonWorld.Z = Hit.ImpactPoint.Z;
		}

		UStaticMeshComponent* Pylon = NewObject<UStaticMeshComponent>(this);
		Pylon->SetupAttachment(Root);
		Pylon->SetStaticMesh(CubeMesh);
		Pylon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Pylon->SetRelativeScale3D(FVector(0.28f, 0.28f, 1.65f));
		if (DarkMat) { Pylon->SetMaterial(0, DarkMat); }
		Pylon->RegisterComponent();
		Pylon->SetWorldLocation(PylonWorld + FVector(0.0f, 0.0f, 82.0f));
		PerimeterPylons.Add(Pylon);
	}

	UE_LOG(LogERRecycle, Log, TEXT("[Recycle] deposit beacon initialized radius=%.0f pylons=%d"),
		RadiusCm, PerimeterPylons.Num());
}

void ARecycleDepositZone::EnsureAudioInitialized()
{
	if (bAudioInitialized) { return; }
	URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this);
	if (!Soundscape) { return; }
	if (!Soundscape->IsAudioAvailable())
	{
		bAudioInitialized = true;
		return;
	}
	USoundWave* PortalSound = Soundscape->GetPortalHumSound()
		? Soundscape->GetPortalHumSound()
		: Soundscape->GetBeaconPulseSound();
	if (!PortalSound) { return; }

	bAudioInitialized = true;
	if (BeaconAudioComp)
	{
		BeaconAudioComp->SetSound(PortalSound);
		BeaconAudioComp->AttenuationSettings = Soundscape->GetPortalAttenuation()
			? Soundscape->GetPortalAttenuation()
			: Soundscape->GetBeaconAttenuation();
		BeaconAudioComp->SetVolumeMultiplier(0.85f);
		BeaconAudioComp->Play();
	}
}

bool ARecycleDepositZone::ContainsLocation(const FVector& WorldPos) const
{
	const FVector Center = GetActorLocation();
	if (FVector::DistSquared2D(WorldPos, Center) > RadiusCm * RadiusCm) { return false; }
	return FMath::Abs(WorldPos.Z - Center.Z) < 700.0f;
}
