// Copyright Epic Games, Inc. All Rights Reserved.

#include "Hall/HallPhysicsPickup.h"

#include "Core/ERAssetCatalog.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

AHallPhysicsPickup::AHallPhysicsPickup()
{
	PrimaryActorTick.bCanEverTick = false;

	PhysicsBox = CreateDefaultSubobject<UBoxComponent>(TEXT("PhysicsBox"));
	RootComponent = PhysicsBox;
	PhysicsBox->SetSimulatePhysics(true);
	PhysicsBox->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	PhysicsBox->SetCollisionObjectType(ECC_PhysicsBody);
	PhysicsBox->SetCollisionResponseToAllChannels(ECR_Block);
	PhysicsBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	PhysicsBox->SetEnableGravity(true);
	PhysicsBox->SetUseCCD(true);
	PhysicsBox->SetLinearDamping(0.05f);
	PhysicsBox->SetAngularDamping(0.1f);
	PhysicsBox->SetNotifyRigidBodyCollision(true);

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(PhysicsBox);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AHallPhysicsPickup::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	InitializeVisuals();
}

void AHallPhysicsPickup::BeginPlay()
{
	Super::BeginPlay();
	InitializeVisuals();
	PhysicsBox->OnComponentHit.AddDynamic(this, &AHallPhysicsPickup::HandlePhysicsBoxHit);

	if (UWorld* World = GetWorld())
	{
		if (World->IsGameWorld())
		{
			UPhysicalMaterial* RuntimeMaterial = NewObject<UPhysicalMaterial>(this);
			RuntimeMaterial->Friction = Friction;
			RuntimeMaterial->Restitution = Restitution;
			RuntimeMaterial->RestitutionCombineMode = EFrictionCombineMode::Max;
			RuntimeMaterial->bOverrideRestitutionCombineMode = true;
			PhysicsBox->SetPhysMaterialOverride(RuntimeMaterial);
		}
	}
}

void AHallPhysicsPickup::InitializeFromType(ERecycleJunkType InType, bool bInFromStash)
{
	JunkType = InType;
	bFromStash = bInFromStash;
	InitializeVisuals();
}

FText AHallPhysicsPickup::GetDisplayName() const
{
	return FText::FromString(ERecycleJunkCatalog::GetInfo(JunkType).DisplayName);
}

void AHallPhysicsPickup::SetHeld(bool bInHeld)
{
	bHeld = bInHeld;
	PhysicsBox->SetCollisionResponseToChannel(ECC_Pawn, bHeld ? ECR_Ignore : ECR_Block);
}

void AHallPhysicsPickup::HandlePhysicsBoxHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	++HitEventCount;
}

void AHallPhysicsPickup::InitializeVisuals()
{
	const FRecycleJunkTypeInfo& TypeInfo = ERecycleJunkCatalog::GetInfo(JunkType);

	UStaticMesh* StaticMesh = OverrideMesh;
	if (!StaticMesh)
	{
		if (UERAssetCatalog* Catalog = UERAssetCatalog::Get(this))
		{
			StaticMesh = Catalog->LoadAsset<UStaticMesh>(*TypeInfo.MeshPath);
		}
	}
	if (!StaticMesh)
	{
		StaticMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	}
	if (!StaticMesh) { return; }

	Mesh->SetStaticMesh(StaticMesh);
	Mesh->SetRelativeScale3D(FVector(TypeInfo.MeshScale));

	const FBox Bounds = StaticMesh->GetBoundingBox();
	FVector Extent = Bounds.GetExtent() * TypeInfo.MeshScale;
	Extent.X = FMath::Max(6.0f, Extent.X);
	Extent.Y = FMath::Max(6.0f, Extent.Y);
	Extent.Z = FMath::Max(6.0f, Extent.Z);
	PhysicsBox->SetBoxExtent(Extent);
	Mesh->SetRelativeLocation(-Bounds.GetCenter() * TypeInfo.MeshScale);
	PhysicsBox->SetMassOverrideInKg(NAME_None, FMath::Max(0.1f, TypeInfo.MassKg), true);
}
