#include "Orbital/OrbitalSkiff.h"
#include "Orbital/OrbitalCharacter.h"
#include "Components/ArrowComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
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

	constexpr float CanopySeconds = .74f;

	// Stepped envelope of the flying wing, including the landing skids.
	const FSkiffSection Sections[] = {
		{{-30,0,-50}, {380,83,92}},
		{{-70,144,-53}, {338,65,89}}, {{-70,-144,-53}, {338,65,89}},
		{{-116,284,-47}, {256,79,33}}, {{-116,-284,-47}, {256,79,33}},
		{{-192,425,-42}, {176,66,28}}, {{-192,-425,-42}, {176,66,28}},
		{{-270,576,-30}, {123,87,25}}, {{-270,-576,-30}, {123,87,25}},
		{{-60,0,46}, {57,66,47}}
	};

	// Track the moving glass in both flight queries without blocking the pilot on foot.
	auto FlightSections(const TArray<TObjectPtr<UStaticMeshComponent>>& Canopy)
	{
		TArray<FSkiffSection, TInlineAllocator<UE_ARRAY_COUNT(Sections) + 2>> Result;
		Result.Append(Sections, UE_ARRAY_COUNT(Sections));
		for (const UStaticMeshComponent* Pane : Canopy)
		{
			if (const UStaticMesh* Mesh = Pane->GetStaticMesh())
			{
				const FBox Box = Mesh->GetBoundingBox().TransformBy(Pane->GetRelativeTransform());
				Result.Add({Box.GetCenter(), Box.GetExtent()});
			}
		}
		return Result;
	}
}

AOrbitalSkiff::AOrbitalSkiff()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	Hull = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Skiff"));
	SetRootComponent(Hull);
	Hull->SetMobility(EComponentMobility::Movable);
	Hull->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Hull->SetGenerateOverlapEvents(false);
	Hull->SetCanEverAffectNavigation(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Game/Orbital/Skiff/SM_Skiff.SM_Skiff"));
	Hull->SetStaticMesh(Mesh.Object);

	PilotEye = CreateDefaultSubobject<UArrowComponent>(TEXT("PilotEye"));
	PilotEye->SetupAttachment(Hull);
	PilotEye->SetRelativeLocation(FVector(-13, 0, 56));
	PilotEye->SetHiddenInGame(true);
	PilotEye->ArrowSize = .4f;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Glass(TEXT("/Game/Orbital/Skiff/SM_SkiffCanopy.SM_SkiffCanopy"));
	for (int32 I = 0; I < 2; ++I)
	{
		auto* Pane = CreateDefaultSubobject<UStaticMeshComponent>(I ? TEXT("CanopyRight") : TEXT("CanopyLeft"));
		Pane->SetupAttachment(Hull);
		Pane->SetStaticMesh(Glass.Object);
		Pane->SetRelativeScale3D(FVector(1, I ? -1 : 1, 1));
		Pane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Pane->SetGenerateOverlapEvents(false);
		Pane->SetCanEverAffectNavigation(false);
		Pane->SetCastShadow(false);
		Canopy.Add(Pane);
	}
	UpdateCanopyPose();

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

void AOrbitalSkiff::SetCanopyOpen(bool bOpen, bool bImmediate)
{
	bOpening = bOpen;
	const float Target = bOpening ? 1.f : 0.f;
	if (bImmediate)
	{
		CanopyTravel = Target;
		UpdateCanopyPose();
	}
	SetActorTickEnabled(CanopyTravel != Target);
}

void AOrbitalSkiff::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Target = bOpening ? 1.f : 0.f;
	CanopyTravel = FMath::FInterpConstantTo(CanopyTravel, Target, DeltaSeconds, 1.f / CanopySeconds);
	UpdateCanopyPose();
	if (CanopyTravel == Target) SetActorTickEnabled(false);
}

void AOrbitalSkiff::UpdateCanopyPose()
{
	// Separate before clearing the headrest, then sink into the engine shoulders.
	// A single reversible travel coordinate keeps rapid F presses continuous.
	const float Slide = FMath::SmoothStep(0.f, .92f, CanopyTravel);
	const float Split = FMath::SmoothStep(0.f, .56f, CanopyTravel);
	const float Lift = FMath::SmoothStep(0.f, .27f, CanopyTravel);
	const float Stow = FMath::SmoothStep(.67f, 1.f, CanopyTravel);
	for (int32 I = 0; I < Canopy.Num(); ++I)
	{
		Canopy[I]->SetRelativeLocation(FVector(-204.f * Slide, (I ? 93.f : -93.f) * Split, 22.f * Lift - 80.f * Stow));
	}
}

bool AOrbitalSkiff::HasHull() const
{
	return Hull->GetStaticMesh() != nullptr;
}

FVector AOrbitalSkiff::GetPilotEyeOffset() const
{
	// The pilot keeps a unit-scale capsule while the ship retains its authored scale.
	return PilotEye->GetRelativeLocation() * GetActorScale3D();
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
		SetCanopyOpen(true, true);
	}
}

void AOrbitalSkiff::Park(AActor* Host)
{
	if (SeatedPilot)
	{
		SeatedPilot->DestroyComponent();
		SeatedPilot = nullptr;
		SetOwner(nullptr);
	}
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	if (Host)
	{
		AttachToActor(Host, FAttachmentTransformRules::KeepWorldTransform);
	}
	SetJets(FVector::ZeroVector, false);
	Hull->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SetCanopyOpen(true);
}

bool AOrbitalSkiff::CanBoard(const AOrbitalCharacter& Hero) const
{
	const FVector P = GetActorTransform().InverseTransformPosition(Hero.GetActorLocation());
	return HasHull() && bOpening && !Hero.IsPiloting() && P.X >= -130 && P.X <= 100 &&
		FMath::Abs(P.Y) <= 108 && P.Z >= -18 && P.Z <= 215;
}

void AOrbitalSkiff::Board(AOrbitalCharacter& Hero)
{
	Hull->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AttachToActor(&Hero, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	SeatPilot(Hero);
	SetCanopyOpen(false);
}

void AOrbitalSkiff::SeatPilot(AOrbitalCharacter& Hero)
{
	// Keep the first-person view clear of the helmet. Other views see the
	// player's own suit, posed once on boarding, independent of the weapon AnimBP.
	auto* Suit = Hero.GetMesh()->GetSkinnedAsset();
	if (!Suit) return;
	SetOwner(&Hero);
	SeatedPilot = NewObject<UPoseableMeshComponent>(this);
	SeatedPilot->SetupAttachment(Hull);
	SeatedPilot->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SeatedPilot->SetCanEverAffectNavigation(false);
	SeatedPilot->SetOwnerNoSee(true);
	SeatedPilot->SetCastHiddenShadow(true);
	SeatedPilot->SetSkinnedAssetAndUpdate(Suit);
	SeatedPilot->RegisterComponent();

	constexpr auto Space = EBoneSpaces::ComponentSpace;
	const FQuat Facing = FRotator(0,-90,0).Quaternion();
	const FVector Scale = GetActorScale3D();
	const FVector Hip(-20,0,4);
	const FVector Pelvis = SeatedPilot->GetBoneLocationByName(TEXT("pelvis"), Space);
	SeatedPilot->SetRelativeTransform(FTransform(Facing, Hip - Facing.RotateVector(Pelvis) / Scale,
		FVector::OneVector / Scale));

	// Solve in the unscaled skeleton's space so resizing the wing never stretches the pilot.
	auto Reach = [&](FName Root, FName Joint, FName End, FName Tip, FVector Target, FVector Pole, FVector Direction)
	{
		FTransform A = SeatedPilot->GetBoneTransformByName(Root, Space);
		FTransform B = SeatedPilot->GetBoneTransformByName(Joint, Space);
		FTransform C = SeatedPilot->GetBoneTransformByName(End, Space);
		const FVector Upper = B.GetLocation() - A.GetLocation();
		const FVector Lower = C.GetLocation() - B.GetLocation();
		const FVector Axis = SeatedPilot->GetBoneLocationByName(Tip, Space) - C.GetLocation();
		const FVector Delta = Pelvis + Facing.UnrotateVector((Target-Hip)*Scale) - A.GetLocation();
		const double D = FMath::Clamp(Delta.Size(), FMath::Abs(Upper.Size()-Lower.Size())+.01, Upper.Size()+Lower.Size()-.01);
		const FVector Along = Delta.GetSafeNormal();
		const FVector Bend = FVector::VectorPlaneProject(Facing.UnrotateVector(Pole), Along).GetSafeNormal();
		const double X = (D*D + Upper.SizeSquared() - Lower.SizeSquared()) / (2*D);
		const FVector ToJoint = Along*X + Bend*FMath::Sqrt(FMath::Max(0., Upper.SizeSquared()-X*X));
		A.SetRotation(FQuat::FindBetweenNormals(Upper.GetSafeNormal(), ToJoint.GetSafeNormal()) * A.GetRotation());
		B.SetLocation(A.GetLocation()+ToJoint);
		B.SetRotation(FQuat::FindBetweenVectors(Lower, Along*D-ToJoint) * B.GetRotation());
		C.SetLocation(A.GetLocation()+Along*D);
		C.SetRotation(FQuat::FindBetweenVectors(Axis, Facing.UnrotateVector(Direction)) * C.GetRotation());
		SeatedPilot->SetBoneTransformByName(Root, A, Space);
		SeatedPilot->SetBoneTransformByName(Joint, B, Space);
		SeatedPilot->SetBoneTransformByName(End, C, Space);
	};
	for (int32 Side : {-1, 1})
	{
		auto Bone = [Side](const TCHAR* Base) { return FName(*(FString(Base) + (Side < 0 ? TEXT("_l") : TEXT("_r")))); };
		Reach(Bone(TEXT("thigh")), Bone(TEXT("calf")), Bone(TEXT("foot")), Bone(TEXT("ball")),
			{32., Side*15., -35.}, {0., Side*.16, 1.}, {1., 0., .55});
		Reach(Bone(TEXT("upperarm")), Bone(TEXT("lowerarm")), Bone(TEXT("hand")), Bone(TEXT("middle_01")),
			{5., Side*35., 10.}, {-.7, Side*.4, -1.}, {1., Side*.22, .3});
	}
	SeatedPilot->RefreshBoneTransforms();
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
	const FTransform Pose(Rotation, GetActorLocation(), GetActorScale3D());
	for (const auto& Section : FlightSections(Canopy))
	{
		const FVector P = Pose.TransformPosition(Section.Offset);
		const auto Box = FCollisionShape::MakeBox(Section.Half * Pose.GetScale3D().GetAbs());
		if (GetWorld()->OverlapBlockingTestByChannel(P, Rotation, ECC_Pawn, Box, Params))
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
	for (const auto& Section : FlightSections(Canopy))
	{
		const FVector P = GetActorTransform().TransformPosition(Section.Offset);
		FHitResult Hit;
		if (GetWorld()->SweepSingleByChannel(Hit, P, P+Delta, GetActorQuat(), ECC_Pawn,
			FCollisionShape::MakeBox(Section.Half * GetActorScale3D().GetAbs()), Params) && Hit.Time < First.Time && (Hit.Normal | Delta) < -1.e-5)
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
