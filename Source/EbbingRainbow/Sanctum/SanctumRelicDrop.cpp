#include "Sanctum/SanctumRelicDrop.h"
#include "Core/ERCollisionChannels.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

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
	if (UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, GRelicCubeMeshPath))
	{
		CubeMesh->SetStaticMesh(Cube);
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
	CubeMesh->SetLinearDamping(0.35f);
	CubeMesh->SetAngularDamping(0.45f);
	CubeMesh->SetMassOverrideInKg(NAME_None, 18.f, true);
	CubeMesh->SetEnableGravity(true);
	CubeMesh->SetSimulatePhysics(true);

	BouncePhysMat = CreateDefaultSubobject<UPhysicalMaterial>(TEXT("BouncePhysMat"));
	BouncePhysMat->Restitution = 0.36f;
	BouncePhysMat->Friction = 0.65f;
	BouncePhysMat->RaiseMassToPower = 0.f;
	CubeMesh->SetPhysMaterialOverride(BouncePhysMat);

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
	CubeMesh->SetPhysMaterialOverride(BouncePhysMat);

	if (!GradientMID)
	{
		if (UMaterialInterface* GlowBase = LoadObject<UMaterialInterface>(nullptr, GRelicGlowMatPath))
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

	CubeMesh->WakeRigidBody();
	CubeMesh->SetPhysicsLinearVelocity(FVector(
		FMath::FRandRange(-120.f, 120.f),
		FMath::FRandRange(-120.f, 120.f),
		260.f));
	CubeMesh->SetPhysicsAngularVelocityInDegrees(FVector(
		FMath::FRandRange(-180.f, 180.f),
		FMath::FRandRange(-180.f, 180.f),
		FMath::FRandRange(-180.f, 180.f)));
}

void ASanctumRelicDrop::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (GetActorLocation().Z < -3000.f)
	{
		SetActorLocation(SafeOrigin, false, nullptr, ETeleportType::TeleportPhysics);
		if (CubeMesh)
		{
			CubeMesh->SetPhysicsLinearVelocity(FVector::ZeroVector);
			CubeMesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
		}
	}
}
