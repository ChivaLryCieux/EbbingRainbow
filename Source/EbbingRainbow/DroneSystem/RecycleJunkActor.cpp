// Copyright Epic Games, Inc. All Rights Reserved.

#include "DroneSystem/RecycleJunkActor.h"

#include "Core/ERAssetCatalog.h"
#include "Core/ERLog.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

ARecycleJunkActor::ARecycleJunkActor()
{
	PrimaryActorTick.bCanEverTick = false;

	PickupSphere = CreateDefaultSubobject<USphereComponent>(TEXT("PickupSphere"));
	RootComponent = PickupSphere;
	PickupSphere->InitSphereRadius(55.0f);
	PickupSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	PickupSphere->SetCollisionObjectType(ECC_WorldDynamic);
	PickupSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	PickupSphere->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(PickupSphere);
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
	Mesh->SetStaticMesh(StaticMesh);
	Mesh->SetRelativeScale3D(FVector(TypeInfo.MeshScale));

	if (StaticMesh)
	{
		const FBox Box = StaticMesh->GetBoundingBox();
		const FVector Center = Box.GetCenter();
		// 让网格几何中心水平对齐 root, 底面贴到拾取球底部; actor 根点本身放在 地面+Radius。
		Mesh->SetRelativeLocation(FVector(
			-Center.X * TypeInfo.MeshScale,
			-Center.Y * TypeInfo.MeshScale,
			-TypeInfo.PickupRadius - Box.Min.Z * TypeInfo.MeshScale));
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
	SetActorLocation(GroundLocation + FVector(0.0f, 0.0f, TypeInfo.PickupRadius));
}

void ARecycleJunkActor::BeginCarry(AActor* Carrier)
{
	bCarried = true;
	CarryingActor = Carrier;
	SetActorEnableCollision(false);
}

void ARecycleJunkActor::DropAt(const FVector& GroundLocation)
{
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	bCarried = false;
	CarryingActor = nullptr;
	PlaceOnGround(GroundLocation);
	SetActorEnableCollision(true);
}

void ARecycleJunkActor::ForceDrop()
{
	if (!bCarried) { return; }
	FVector Ground = GetActorLocation();
	Ground.Z -= TypeInfo.PickupRadius;
	DropAt(Ground);
}
