// Copyright Epic Games, Inc. All Rights Reserved.

#include "DroneSystem/RecycleJunkActor.h"

#include "Core/ERAssetCatalog.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

ARecycleJunkActor::ARecycleJunkActor()
{
	PrimaryActorTick.bCanEverTick = false;

	PhysicsBody = CreateDefaultSubobject<UBoxComponent>(TEXT("PhysicsBody"));
	RootComponent = PhysicsBody;
	PhysicsBody->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	PhysicsBody->SetCollisionObjectType(ECC_WorldDynamic);
	PhysicsBody->SetCollisionResponseToAllChannels(ECR_Ignore);
	PhysicsBody->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	PhysicsBody->SetSimulatePhysics(false);
	PhysicsBody->SetUseCCD(true);
	PhysicsBody->SetLinearDamping(0.12f);
	PhysicsBody->SetAngularDamping(0.22f);

	PickupSphere = CreateDefaultSubobject<USphereComponent>(TEXT("PickupSphere"));
	PickupSphere->SetupAttachment(PhysicsBody);
	PickupSphere->InitSphereRadius(55.0f);
	PickupSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	PickupSphere->SetCollisionObjectType(ECC_WorldDynamic);
	PickupSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	PickupSphere->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(PhysicsBody);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ARecycleJunkActor::InitializeJunk(ERecycleJunkType InType)
{
	JunkType = InType;
	TypeInfo = ERecycleJunkCatalog::GetInfo(InType);
	PickupSphere->SetSphereRadius(TypeInfo.PickupRadius);

	UStaticMesh* StaticMesh = nullptr;
	if (UERAssetCatalog* Catalog = UERAssetCatalog::Get(this))
	{
		StaticMesh = Catalog->LoadAsset<UStaticMesh>(*TypeInfo.MeshPath);
	}
	if (!StaticMesh)
	{
		StaticMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	}
	if (!StaticMesh) { return; }

	Mesh->SetStaticMesh(StaticMesh);
	Mesh->SetRelativeScale3D(FVector(TypeInfo.MeshScale));

	const FBox Box = StaticMesh->GetBoundingBox();
	FVector Extent = Box.GetExtent() * TypeInfo.MeshScale;
	Extent.X = FMath::Max(6.0f, Extent.X);
	Extent.Y = FMath::Max(6.0f, Extent.Y);
	Extent.Z = FMath::Max(6.0f, Extent.Z);
	BodyHalfHeight = Extent.Z;
	PhysicsBody->SetBoxExtent(Extent);
	Mesh->SetRelativeLocation(-Box.GetCenter() * TypeInfo.MeshScale);
	PhysicsBody->SetMassOverrideInKg(NAME_None, FMath::Max(0.1f, TypeInfo.MassKg), true);

	if (UWorld* World = GetWorld(); World && World->IsGameWorld())
	{
		UPhysicalMaterial* RuntimeMaterial = NewObject<UPhysicalMaterial>(this);
		RuntimeMaterial->Friction = 0.72f;
		RuntimeMaterial->Restitution = 0.12f;
		RuntimeMaterial->FrictionCombineMode = EFrictionCombineMode::Max;
		RuntimeMaterial->bOverrideRestitutionCombineMode = true;
		PhysicsBody->SetPhysMaterialOverride(RuntimeMaterial);
	}
}

ARecycleJunkActor* ARecycleJunkActor::SpawnJunk(UWorld* World, ERecycleJunkType Type, const FVector& GroundLocation, float YawDeg)
{
	if (!World) { return nullptr; }
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARecycleJunkActor* Junk = World->SpawnActor<ARecycleJunkActor>(ARecycleJunkActor::StaticClass(),
		GroundLocation, FRotator(0.0f, YawDeg, 0.0f), Params);
	if (!Junk) { return nullptr; }
	Junk->InitializeJunk(Type);
	Junk->PlaceOnGround(GroundLocation);
	return Junk;
}

void ARecycleJunkActor::PlaceOnGround(const FVector& GroundLocation)
{
	SetActorLocation(GroundLocation + FVector(0.0f, 0.0f, BodyHalfHeight + 2.0f));
}

void ARecycleJunkActor::EnablePhysics()
{
	PhysicsBody->SetSimulatePhysics(true);
	PhysicsBody->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	PhysicsBody->SetCollisionObjectType(ECC_PhysicsBody);
	PhysicsBody->SetCollisionResponseToAllChannels(ECR_Block);
	PhysicsBody->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	PhysicsBody->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	PhysicsBody->SetEnableGravity(true);
}

void ARecycleJunkActor::BeginCarry(AActor* Carrier)
{
	bCarried = true;
	CarryingActor = Carrier;
	EnablePhysics();
}

void ARecycleJunkActor::EndCarry()
{
	bCarried = false;
	CarryingActor = nullptr;
	if (PhysicsBody)
	{
		PhysicsBody->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		PhysicsBody->SetSimulatePhysics(true);
	}
}

void ARecycleJunkActor::DropAt(const FVector& GroundLocation)
{
	bCarried = false;
	CarryingActor = nullptr;
	if (PhysicsBody)
	{
		PhysicsBody->SetSimulatePhysics(false);
	}
	PlaceOnGround(GroundLocation);
	EndCarry();
}

void ARecycleJunkActor::ForceDrop()
{
	if (!bCarried) { return; }
	EndCarry();
}

FVector ARecycleJunkActor::GetGrabPoint() const
{
	if (!PhysicsBody) { return GetActorLocation(); }
	return PhysicsBody->GetComponentTransform().TransformPosition(FVector(0.0f, 0.0f, BodyHalfHeight * 0.85f));
}
