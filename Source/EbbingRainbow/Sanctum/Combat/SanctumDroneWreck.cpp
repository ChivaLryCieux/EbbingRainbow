#include "Sanctum/Combat/SanctumEnemy.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERAssetCatalog.h"
#include "Engine/StaticMesh.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

void ASanctumDrone::LoadWreckMeshes()
{
	// All fragments use the live body's pivot, axes and centimetre scale.
	const TCHAR* Model = Kind == EDroneKind::Concept ? TEXT("Rod") : TEXT("Orb");
	for (int32 I = 0; I < 6; ++I)
	{
		const FString Name = FString::Printf(TEXT("SM_%s_%d"), Model, I);
		const FString Path = FString::Printf(TEXT("/Game/Sanctum/Art/Wrecks/%s.%s"), *Name, *Name);
		UStaticMesh* Mesh = UERAssetCatalog::Load<UStaticMesh>(this, *Path);
		if (!Mesh)
		{
			WreckMeshes.Reset();
			return;
		}
		WreckMeshes.Add(Mesh);
	}
}

void ASanctumDrone::BreakApart()
{
	bBreakupPending = false;
	const FTransform Pose = GetActorTransform();
	const FVector Travel = BodySphere->GetPhysicsLinearVelocity();
	const FVector Spin = BodySphere->GetPhysicsAngularVelocityInRadians();
	ConceptMesh->SetVisibility(false);
	SciFiMesh->SetVisibility(false);
	for (int32 I = 0; I < WreckMeshes.Num(); ++I)
	{
		UStaticMesh* Mesh = WreckMeshes[I];
		auto* Piece = NewObject<UStaticMeshComponent>(this);
		WreckPieces.Add(Piece);
		Piece->SetMobility(EComponentMobility::Movable);
		Piece->SetStaticMesh(Mesh);
		Piece->SetCanEverAffectNavigation(false);
		Piece->SetGenerateOverlapEvents(false);
		Piece->SetCollisionResponseToAllChannels(ECR_Ignore);
		if (I == 0)
		{
			// The central section stays on the original rigid body with the smoke vent.
			Piece->SetupAttachment(BodySphere);
			Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Piece->RegisterComponent();
			VentOffset = Mesh->GetBounds().Origin;
			continue;
		}

		// Separate bodies collide with architecture, never with the player or bullets.
		Piece->SetCollisionObjectType(ECC_PhysicsBody);
		Piece->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
		Piece->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		Piece->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		Piece->SetWorldTransform(Pose);
		Piece->SetPhysMaterialOverride(BouncePhysMat);
		Piece->SetLinearDamping(.35f);
		Piece->SetAngularDamping(.62f);
		Piece->RegisterComponent();
		Piece->SetSimulatePhysics(true);
		const FVector Arm = Pose.TransformVector(Mesh->GetBounds().Origin);
		const FVector Outward = (Arm.GetSafeNormal() + Rng.VRand() * .42f).GetSafeNormal();
		Piece->SetPhysicsLinearVelocity(Travel + Spin.Cross(Arm) + Outward * Rng.FRandRange(250.f, 510.f)
			+ FVector(0, 0, 125));
		Piece->SetPhysicsAngularVelocityInRadians(Spin + Rng.VRand() * Rng.FRandRange(5.f, 13.f));
	}
}
