#include "Sanctum/SanctumRelicDrop.h"
#include "Core/ERAssetCatalog.h"
#include "Core/ERCollisionChannels.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Orbital/OrbitalGravitySubsystem.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr TCHAR GRelicCubeMeshPath[] = TEXT("/Engine/BasicShapes/Cube.Cube");
	constexpr TCHAR GRelicGlowMatPath[] = TEXT("/Game/Voxel/Materials/M_Voxel_Glow.M_Voxel_Glow");
}

ASanctumRelicDrop::ASanctumRelicDrop()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	CubeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CubeMesh"));
	RootComponent = CubeMesh;
	CubeMesh->SetMobility(EComponentMobility::Movable);
	CubeMesh->SetRelativeScale3D(FVector(0.46f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(GRelicCubeMeshPath);
	if (CubeFinder.Succeeded())
	{
		CubeMesh->SetStaticMesh(CubeFinder.Object);
	}

	CubeMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	CubeMesh->SetCollisionObjectType(ECC_PhysicsBody);
	CubeMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	CubeMesh->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	CubeMesh->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	CubeMesh->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
	CubeMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	CubeMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	CubeMesh->SetCollisionResponseToChannel(ER_TRACE_BATTLELOS, ECR_Ignore);
	CubeMesh->SetCanEverAffectNavigation(false);
	CubeMesh->SetCastShadow(true);
	CubeMesh->SetUseCCD(true);
	CubeMesh->SetLinearDamping(0.35f);
	CubeMesh->SetAngularDamping(0.45f);
	CubeMesh->SetEnableGravity(true);
	CubeMesh->SetSimulatePhysics(true);

	BouncePhysMat = CreateDefaultSubobject<UPhysicalMaterial>(TEXT("BouncePhysMat"));
	BouncePhysMat->Restitution = 0.36f;
	BouncePhysMat->Friction = 0.65f;
	BouncePhysMat->RaiseMassToPower = 0.f;

	GlowLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("GlowLight"));
	GlowLight->SetupAttachment(CubeMesh);
	GlowLight->SetMobility(EComponentMobility::Movable);
	GlowLight->SetCastShadows(false);
	GlowLight->SetUseInverseSquaredFalloff(false);
	GlowLight->SetLightFalloffExponent(2.f);
	GlowLight->SetLightColor(FLinearColor(0.90f, 0.92f, 0.97f));
	GlowLight->SetIntensity(1.8f);
	GlowLight->SetAttenuationRadius(360.f);
}

void ASanctumRelicDrop::InitDrop(const FVector& InSafeOrigin)
{
	SafeOrigin = InSafeOrigin;

	if (!BouncePhysMat)
	{
		BouncePhysMat = NewObject<UPhysicalMaterial>(this);
		BouncePhysMat->Restitution = 0.36f;
		BouncePhysMat->Friction = 0.65f;
		BouncePhysMat->RaiseMassToPower = 0.f;
	}
	// These calls resolve physical materials through GEngine, unavailable on the native CDO.
	CubeMesh->SetPhysMaterialOverride(BouncePhysMat);
	CubeMesh->SetMassOverrideInKg(NAME_None, 12.f, true);

	if (!GradientMID)
	{
		UMaterialInterface* GlowBase = nullptr;
		if (UERAssetCatalog* Cat = UERAssetCatalog::Get(this))
		{
			GlowBase = Cat->LoadAsset<UMaterialInterface>(GRelicGlowMatPath);
		}
		if (!GlowBase)
		{
			GlowBase = LoadObject<UMaterialInterface>(nullptr, GRelicGlowMatPath);
		}
		if (GlowBase)
		{
			GradientMID = UMaterialInstanceDynamic::Create(GlowBase, this);
		}
	}
	if (GradientMID)
	{
		GradientMID->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(0.015f, 0.016f, 0.020f, 1.f));
		GradientMID->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(0.94f, 0.95f, 0.97f, 1.f));
		GradientMID->SetVectorParameterValue(TEXT("GradientDir"), FLinearColor(0.55f, 0.35f, 0.85f, 0.f));
		GradientMID->SetScalarParameterValue(TEXT("GradientScale"), 185.f);
		GradientMID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.12f);
		GradientMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 1.35f);
		CubeMesh->SetMaterial(0, GradientMID);
	}

	CubeMesh->SetSimulatePhysics(true);
	CubeMesh->WakeRigidBody();

	const UOrbitalGravitySubsystem* GravSub = UOrbitalGravitySubsystem::Get(GetWorld());
	if (GravSub && !GravSub->GetRegisteredZones().IsEmpty())
	{
		FOrbitalGravitySample Sample;
		const bool bInGravity = GravSub->SampleGravity(InSafeOrigin, Sample) && Sample.bHasGravity;
		if (bInGravity && Sample.SourceZone.IsValid())
		{
			if (AActor* ParentHost = Sample.SourceZone->GetAttachParentActor())
			{
				AttachToOrbitHost(ParentHost);
			}
		}
		else if (UWorld* World = GetWorld())
		{
			for (TActorIterator<AOrbitalStageActor> It(World); It; ++It)
			{
				bool bCoRotate = false;
				const int32 BodyIdx = (*It)->FindReferenceBody(InSafeOrigin, INDEX_NONE, bCoRotate);
				if (AActor* Host = (*It)->GetBodyHostActor(BodyIdx))
				{
					AttachToOrbitHost(Host);
				}
				break;
			}
		}
		CubeMesh->SetEnableGravity(false);
		if (bInGravity)
		{
			CubeMesh->SetLinearDamping(0.35f);
			CubeMesh->SetAngularDamping(0.45f);
			const FVector LocalUp = -Sample.GravityDir.GetSafeNormal();
			FVector TangentA, TangentB;
			LocalUp.FindBestAxisVectors(TangentA, TangentB);
			CubeMesh->SetPhysicsLinearVelocity(
				LocalUp * 240.f +
				TangentA * FMath::FRandRange(-110.f, 110.f) +
				TangentB * FMath::FRandRange(-110.f, 110.f));
			CubeMesh->SetPhysicsAngularVelocityInDegrees(FVector(
				FMath::FRandRange(-180.f, 180.f),
				FMath::FRandRange(-180.f, 180.f),
				FMath::FRandRange(-180.f, 180.f)));
		}
		else
		{
			CubeMesh->SetLinearDamping(1.6f);
			CubeMesh->SetAngularDamping(0.25f);
			CubeMesh->SetPhysicsLinearVelocity(FVector(
				FMath::FRandRange(-35.f, 35.f),
				FMath::FRandRange(-35.f, 35.f),
				FMath::FRandRange(-20.f, 35.f)));
			CubeMesh->SetPhysicsAngularVelocityInDegrees(FVector(24.f, 38.f, 18.f));
		}
		return;
	}

	CubeMesh->SetEnableGravity(true);
	CubeMesh->SetLinearDamping(0.35f);
	CubeMesh->SetAngularDamping(0.45f);
	CubeMesh->SetPhysicsLinearVelocity(FVector(
		FMath::FRandRange(-120.f, 120.f),
		FMath::FRandRange(-120.f, 120.f),
		260.f));
	CubeMesh->SetPhysicsAngularVelocityInDegrees(FVector(
		FMath::FRandRange(-180.f, 180.f),
		FMath::FRandRange(-180.f, 180.f),
		FMath::FRandRange(-180.f, 180.f)));
}

void ASanctumRelicDrop::AttachToOrbitHost(AActor* InHost)
{
	OrbitHost = InHost;
	if (InHost)
	{
		LastHostLocation = InHost->GetActorLocation();
	}
}

void ASanctumRelicDrop::SetRoomAwake(bool bAwake)
{
	if (IsActorTickEnabled() == bAwake || !OrbitHost.IsValid()) return;
	if (bAwake)
	{
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		SafeOrigin += OrbitHost->GetActorLocation() - LastHostLocation;
		LastHostLocation = OrbitHost->GetActorLocation();
		SetActorEnableCollision(true);
		CubeMesh->SetSimulatePhysics(true);
		// The attached kinematic body inherited the deck velocity. Tick already
		// carries that displacement, so restore only the pre-sleep local motion.
		CubeMesh->SetPhysicsLinearVelocity(StoredVelocity);
		CubeMesh->SetPhysicsAngularVelocityInRadians(StoredSpin);
	}
	else
	{
		StoredVelocity = CubeMesh->GetPhysicsLinearVelocity();
		StoredSpin = CubeMesh->GetPhysicsAngularVelocityInRadians();
		CubeMesh->SetSimulatePhysics(false);
		SetActorEnableCollision(false);
		const FVector Now = OrbitHost->GetActorLocation();
		SetActorLocation(GetActorLocation() + Now - LastHostLocation);
		SafeOrigin += Now - LastHostLocation;
		LastHostLocation = Now;
		AttachToActor(OrbitHost.Get(), FAttachmentTransformRules::KeepWorldTransform);
	}
	SetActorHiddenInGame(!bAwake);
	SetActorTickEnabled(bAwake);
}

void ASanctumRelicDrop::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (AActor* Host = OrbitHost.Get())
	{
		const FVector CurrHostLoc = Host->GetActorLocation();
		const FVector HostDelta = CurrHostLoc - LastHostLocation;
		LastHostLocation = CurrHostLoc;
		if (!HostDelta.IsNearlyZero())
		{
			SafeOrigin += HostDelta;
			SetActorLocation(GetActorLocation() + HostDelta, false, nullptr, ETeleportType::TeleportPhysics);
		}
	}

	const UOrbitalGravitySubsystem* GravSub = UOrbitalGravitySubsystem::Get(GetWorld());
	if (GravSub && !GravSub->GetRegisteredZones().IsEmpty())
	{
		CubeMesh->SetEnableGravity(false);
		FOrbitalGravitySample Sample;
		if (GravSub->SampleGravity(GetActorLocation(), Sample) && Sample.bHasGravity)
		{
			CubeMesh->AddForce(Sample.GravityDir * (980.f * Sample.GravityScale), NAME_None, true);
		}
		else if (FVector::DistSquared(GetActorLocation(), SafeOrigin) > FMath::Square(900.f))
		{
			const FVector PullDir = (SafeOrigin - GetActorLocation()).GetSafeNormal();
			CubeMesh->AddForce(PullDir * 240.f, NAME_None, true);
		}
		return;
	}

	if (GetActorLocation().Z < SafeOrigin.Z - 3500.f)
	{
		SetActorLocation(SafeOrigin, false, nullptr, ETeleportType::TeleportPhysics);
		if (CubeMesh)
		{
			CubeMesh->SetPhysicsLinearVelocity(FVector::ZeroVector);
			CubeMesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
		}
	}
}
