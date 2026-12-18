#include "Orbital/OrbitalSkiff.h"
#include "Orbital/OrbitalCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	struct FSkiffSection
	{
		FVector Offset;
		FVector Half;
	};

	// Conservative stepped envelope of the delta wing, including the landing skids.
	const FSkiffSection Sections[] = {
		{{-30,0,-50}, {380,83,92}},
		{{-148,144,-53}, {260,65,89}}, {{-148,-144,-53}, {260,65,89}},
		{{-141,284,-47}, {227,79,33}}, {{-141,-284,-47}, {227,79,33}},
		{{-213,425,-42}, {155,66,28}}, {{-213,-425,-42}, {155,66,28}},
		{{-293,576,-30}, {100,87,25}}, {{-293,-576,-30}, {100,87,25}},
		{{-60,0,46}, {57,66,47}}
	};
}

AOrbitalSkiff::AOrbitalSkiff()
{
	Hull = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Skiff"));
	SetRootComponent(Hull);
	Hull->SetMobility(EComponentMobility::Movable);
	Hull->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Hull->SetGenerateOverlapEvents(false);
	Hull->SetCanEverAffectNavigation(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Game/Orbital/Skiff/SM_Skiff.SM_Skiff"));
	Hull->SetStaticMesh(Mesh.Object);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Heat(TEXT("/Game/Orbital/Meridian/MI_Meridian_Beacon.MI_Meridian_Beacon"));
	for (int32 I = 0; I < 2; ++I)
	{
		auto* Jet = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Exhaust%d"), I));
		Jet->SetupAttachment(Hull);
		Jet->SetStaticMesh(Cone.Object);
		Jet->SetMaterial(0, Heat.Object);
		Jet->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Jet->SetCanEverAffectNavigation(false);
		Jet->SetCastShadow(false);
		Jet->SetRelativeRotation(FRotator(90, 0, 0));
		Jet->SetVisibility(false);
		Jets.Add(Jet);
	}
}

bool AOrbitalSkiff::HasHull() const
{
	return Hull->GetStaticMesh() != nullptr;
}

void AOrbitalSkiff::SetHomeDock(AActor& Host)
{
	HomeDock = &Host;
	DockPose = GetActorTransform().GetRelativeTransform(Host.GetActorTransform());
	Park(&Host);
}

void AOrbitalSkiff::RecallToDock()
{
	if (AActor* Host = HomeDock.Get())
	{
		Park(Host);
		SetActorRelativeTransform(DockPose, false, nullptr, ETeleportType::TeleportPhysics);
	}
}

void AOrbitalSkiff::Park(AActor* Host)
{
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	if (Host)
	{
		AttachToActor(Host, FAttachmentTransformRules::KeepWorldTransform);
	}
	SetJets(FVector::ZeroVector, false);
	Hull->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
}

bool AOrbitalSkiff::CanBoard(const AOrbitalCharacter& Hero) const
{
	const FVector P = GetActorTransform().InverseTransformPosition(Hero.GetActorLocation());
	return HasHull() && !Hero.IsPiloting() && P.X >= -130 && P.X <= 100 &&
		FMath::Abs(P.Y) <= 108 && P.Z >= -18 && P.Z <= 215;
}

void AOrbitalSkiff::Board(AOrbitalCharacter& Hero)
{
	Hull->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AttachToActor(&Hero, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
}

bool AOrbitalSkiff::FindExit(const AOrbitalCharacter& Hero, FVector& OutPosition) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SkiffExit), false, &Hero);
	Params.AddIgnoredActor(this);
	const FCollisionShape Capsule = FCollisionShape::MakeCapsule(Hero.GetSimpleCollisionRadius()+2.f, Hero.GetSimpleCollisionHalfHeight()+2.f);
	for (const FVector& Local : {FVector(0,0,198), FVector(0,140,154), FVector(0,-140,154), FVector(193,0,100)})
	{
		const FVector Target = GetActorTransform().TransformPosition(Local);
		if (!GetWorld()->SweepTestByChannel(GetActorLocation(), Target, GetActorQuat(), ECC_Pawn, Capsule, Params)
			&& !GetWorld()->OverlapBlockingTestByChannel(Target, FQuat::Identity, ECC_Pawn,
				FCollisionShape::MakeSphere(Hero.GetSimpleCollisionHalfHeight()+2.f), Params))
		{
			OutPosition = Target;
			return true;
		}
	}
	return false;
}

bool AOrbitalSkiff::AllowsAttitude(const FQuat& Rotation) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SkiffAttitude), false, this);
	Params.AddIgnoredActor(GetAttachParentActor());
	for (const auto& Section : Sections)
	{
		const FVector P = GetActorLocation() + Rotation.RotateVector(Section.Offset);
		if (GetWorld()->OverlapBlockingTestByChannel(P, Rotation, ECC_Pawn, FCollisionShape::MakeBox(Section.Half), Params))
		{
			return false;
		}
	}
	return true;
}

void AOrbitalSkiff::LimitTravel(FVector& Delta, FVector& Velocity) const
{
	if (Delta.IsNearlyZero()) return;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SkiffFlight), false, this);
	Params.AddIgnoredActor(GetAttachParentActor());
	FHitResult First(1.f);
	for (const auto& Section : Sections)
	{
		const FVector P = GetActorTransform().TransformPosition(Section.Offset);
		FHitResult Hit;
		if (GetWorld()->SweepSingleByChannel(Hit, P, P+Delta, GetActorQuat(), ECC_Pawn,
			FCollisionShape::MakeBox(Section.Half), Params) && Hit.Time < First.Time && (Hit.Normal | Delta) < -1.e-5)
		{
			First = Hit;
		}
	}
	if (First.Time < 1.f)
	{
		Delta *= FMath::Max(0., First.Time - 1. / Delta.Size());
		Velocity = FVector::VectorPlaneProject(Velocity, First.Normal);
	}
}

void AOrbitalSkiff::SetJets(const FVector& Thrust, bool bBoost)
{
	const float Length = bBoost ? 260.f : 110.f;
	for (int32 I = 0; I < Jets.Num(); ++I)
	{
		Jets[I]->SetVisibility(Thrust.X > .01);
		if (Thrust.X > .01)
		{
			Jets[I]->SetRelativeScale3D(FVector(.17f, .80f, Length/100.f));
			Jets[I]->SetRelativeLocation(FVector(-404.f-Length*.5f, I ? 162.f : -162.f, -39.f));
		}
	}
}
