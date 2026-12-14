// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/DroneSystem/RecycleJunkActor.h"

#include "Core/ERAssetCatalog.h"
#include "Core/ERLog.h"
#include "Legacy/DroneSystem/RecycleSoundscapeSubsystem.h"
#include "Legacy/DroneSystem/RecycleUpgradeSubsystem.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"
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

	SignalMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SignalMesh"));
	SignalMesh->SetupAttachment(PhysicsBody);
	SignalMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SignalMesh->SetCastShadow(false);
	SignalMesh->SetVisibility(false);

	SignalLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("SignalLight"));
	SignalLight->SetupAttachment(PhysicsBody);
	SignalLight->SetCastShadows(false);
	SignalLight->SetVolumetricScatteringIntensity(0.1f);
	SignalLight->SetVisibility(false);

	RadiationAudioComp = CreateDefaultSubobject<UAudioComponent>(TEXT("RadiationAudioComp"));
	RadiationAudioComp->SetupAttachment(PhysicsBody);
	RadiationAudioComp->bAutoActivate = false;
	RadiationAudioComp->bAllowSpatialization = true;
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
	bUsesCatalogMesh = StaticMesh != nullptr;
	if (!StaticMesh)
	{
		UE_LOG(LogERRecycle, Error, TEXT("[RecycleCatalog] mesh fallback type=%d path=%s"),
			static_cast<int32>(InType), *TypeInfo.MeshPath);
		StaticMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	}
	if (!StaticMesh) { return; }

	Mesh->SetStaticMesh(StaticMesh);
	const FVector EffectiveScale = TypeInfo.GetEffectiveMeshScale();
	Mesh->SetRelativeScale3D(EffectiveScale);
	if (!TypeInfo.MaterialPath.IsEmpty())
	{
		UMaterialInterface* Material = nullptr;
		if (UERAssetCatalog* Catalog = UERAssetCatalog::Get(this))
		{
			Material = Catalog->LoadAsset<UMaterialInterface>(*TypeInfo.MaterialPath);
		}
		if (Material)
		{
			for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
			{
				Mesh->SetMaterial(Slot, Material);
			}
		}
		else
		{
			UE_LOG(LogERRecycle, Warning, TEXT("[RecycleCatalog] material fallback type=%d path=%s"),
				static_cast<int32>(InType), *TypeInfo.MaterialPath);
		}
	}

	const FBox Box = StaticMesh->GetBoundingBox();
	FVector Extent = Box.GetExtent() * EffectiveScale;
	Extent.X = FMath::Max(6.0f, Extent.X);
	Extent.Y = FMath::Max(6.0f, Extent.Y);
	Extent.Z = FMath::Max(6.0f, Extent.Z);
	BodyHalfHeight = Extent.Z;
	PhysicsBody->SetBoxExtent(Extent);
	Mesh->SetRelativeLocation(-Box.GetCenter() * EffectiveScale);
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
	InitializeSignalEffects();
}

void ARecycleJunkActor::InitializeSignalEffects()
{
	if (!SignalMesh || !SignalLight || !RadiationAudioComp) { return; }
	SignalMesh->SetVisibility(false);
	SignalLight->SetVisibility(false);
	RadiationAudioComp->Stop();

	if (TypeInfo.GlowStrength > 0.0f)
	{
		UStaticMesh* StripMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		SignalMesh->SetStaticMesh(StripMesh);
		const float SignalZ = BodyHalfHeight + 1.5f;
		SignalMesh->SetRelativeLocation(FVector(0.0f, 0.0f, SignalZ));
		SignalMesh->SetRelativeScale3D(FVector(0.18f, 0.012f, 0.008f) * TypeInfo.GlowScale);
		SignalLight->SetRelativeLocation(FVector(0.0f, 0.0f, SignalZ + 5.0f));

		UMaterialInterface* EmitBase = nullptr;
		if (UERAssetCatalog* Catalog = UERAssetCatalog::Get(this))
		{
			EmitBase = Catalog->LoadAsset<UMaterialInterface>(TEXT("/Game/WFCKit/Materials/M_WFC_Emissive.M_WFC_Emissive"));
		}
		if (EmitBase)
		{
			SignalMaterial = UMaterialInstanceDynamic::Create(EmitBase, this);
			SignalMaterial->SetVectorParameterValue(TEXT("EmissiveColor"), TypeInfo.GlowColor);
			SignalMaterial->SetScalarParameterValue(TEXT("EmissiveStrength"), TypeInfo.GlowStrength);
			SignalMesh->SetMaterial(0, SignalMaterial);
		}
		else
		{
			UE_LOG(LogERRecycle, Warning, TEXT("[RecycleCatalog] emissive fallback type=%d"), static_cast<int32>(JunkType));
		}
		SignalLight->SetLightColor(TypeInfo.GlowColor);
		SignalLight->SetIntensity(4.0f + TypeInfo.GlowStrength * 5.0f);
		SignalLight->SetAttenuationRadius(TypeInfo.PickupRadius * 2.5f);
		SignalLight->SetSourceRadius(4.0f);
		SignalMesh->SetVisibility(true);
		SignalLight->SetVisibility(true);
	}

	if (TypeInfo.RadiationVolume <= 0.0f || !GetWorld() || !GetWorld()->IsGameWorld()) { return; }
	if (URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this))
	{
		if (Soundscape->IsAudioAvailable() && Soundscape->GetPortalHumSound())
		{
			RadiationAttenuation = NewObject<USoundAttenuation>(this);
			RadiationAttenuation->Attenuation.bAttenuate = true;
			RadiationAttenuation->Attenuation.bSpatialize = true;
			RadiationAttenuation->Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::Logarithmic;
			RadiationAttenuation->Attenuation.AttenuationShapeExtents = FVector(TypeInfo.PickupRadius * 0.6f, 0.0f, 0.0f);
			RadiationAttenuation->Attenuation.FalloffDistance = 950.0f + static_cast<int32>(TypeInfo.Tier) * 150.0f;
			RadiationAudioComp->SetSound(Soundscape->GetPortalHumSound());
			RadiationAudioComp->AttenuationSettings = RadiationAttenuation;
			RadiationAudioComp->SetVolumeMultiplier(TypeInfo.RadiationVolume);
			RadiationAudioComp->SetPitchMultiplier(TypeInfo.RadiationPitch);
			RadiationAudioComp->Play();
		}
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
	return TypeInfo.GetValueAtIntegrity(Integrity, bShattered);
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
	const URecycleUpgradeSubsystem* Upgrades = URecycleUpgradeSubsystem::Get(this);
	const float ThresholdScale = Upgrades ? Upgrades->GetWinchImpactThresholdScale() : 1.0f;
	const float DmgScale = Upgrades ? Upgrades->GetWinchFragileDamageScale() : 1.0f;
	const float EffectiveThreshold = TypeInfo.ImpactThresholdSpeed * ThresholdScale;
	if (ImpactDeltaV <= EffectiveThreshold) { return; }

	const float Excess = (ImpactDeltaV - EffectiveThreshold) / 600.0f;
	const float Damage = FMath::Clamp(Excess * (0.20f + TypeInfo.Fragility * 0.80f) * DmgScale, 0.0f, 0.85f);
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
