// Copyright Epic Games, Inc. All Rights Reserved.

#include "DroneSystem/RecycleJunkActor.h"

#include "Core/ERAssetCatalog.h"
#include "Core/ERLog.h"
#include "DroneSystem/RecycleSoundscapeSubsystem.h"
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
	PhysicsBody->OnComponentHit.AddDynamic(this, &ARecycleJunkActor::HandlePhysicsHit);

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
	PhysicsBody->SetNotifyRigidBodyCollision(true);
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
	bHasBeenLiftedOnce = true;
	CarryingActor = Carrier;
	EnablePhysics();
	if (PhysicsBody)
	{
		PhysicsBody->SetLinearDamping(0.22f);
		PhysicsBody->SetAngularDamping(0.85f);
	}
}

void ARecycleJunkActor::EndCarry()
{
	bCarried = false;
	CarryingActor = nullptr;
	if (PhysicsBody)
	{
		PhysicsBody->SetLinearDamping(0.35f);
		PhysicsBody->SetAngularDamping(0.55f);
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

int32 ARecycleJunkActor::GetEstimatedValue() const
{
	if (bShattered)
	{
		return FMath::Max(1, FMath::RoundToInt(TypeInfo.BaseValue * 0.10f));
	}
	return FMath::Max(1, FMath::RoundToInt(TypeInfo.BaseValue * FMath::Lerp(0.25f, 1.0f, Integrity)));
}

FVector ARecycleJunkActor::GetGrabPoint() const
{
	if (!PhysicsBody) { return GetActorLocation(); }
	return PhysicsBody->GetComponentTransform().TransformPosition(GetGrabLocalOffset());
}

void ARecycleJunkActor::HandlePhysicsHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	FVector NormalImpulse, const FHitResult& Hit)
{
	if (!bHasBeenLiftedOnce || bShattered || !GetWorld()) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastImpactDamageTime < 0.18f) { return; }

	const float Mass = FMath::Max(0.5f, PhysicsBody ? PhysicsBody->GetMass() : TypeInfo.MassKg);
	const float ImpactDeltaV = NormalImpulse.Size() / Mass;
	if (ImpactDeltaV > 120.0f)
	{
		if (URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this))
		{
			Soundscape->PlayCargoImpact(Hit.ImpactPoint, FMath::Clamp((ImpactDeltaV - 120.0f) / 600.0f, 0.15f, 1.0f), Mass);
		}
	}
	if (ImpactDeltaV <= TypeInfo.ImpactThresholdSpeed) { return; }

	const float Excess = (ImpactDeltaV - TypeInfo.ImpactThresholdSpeed) / 600.0f;
	const float Damage = FMath::Clamp(Excess * (0.20f + TypeInfo.Fragility * 0.80f), 0.0f, 0.85f);
	if (Damage <= 0.0f) { return; }

	LastImpactDamageTime = Now;
	Integrity = FMath::Clamp(Integrity - Damage, 0.0f, 1.0f);
	if (Integrity <= 0.05f)
	{
		Integrity = 0.0f;
		bShattered = true;
	}

	UE_LOG(LogERRecycle, Log, TEXT("[Recycle] junk impact name=%s dv=%.1f dmg=%.2f integrity=%.2f shattered=%d"),
		*TypeInfo.DisplayName, ImpactDeltaV, Damage, Integrity, bShattered ? 1 : 0);
}
