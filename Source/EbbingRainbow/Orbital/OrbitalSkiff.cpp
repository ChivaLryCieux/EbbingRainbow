#include "Orbital/OrbitalSkiff.h"
#include "Orbital/OrbitalAudio.h"
#include "Orbital/OrbitalCharacter.h"
#include "Orbital/OrbitalGlacierAtmosphere.h"
#include "Orbital/OrbitalGravitySubsystem.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "Orbital/OrbitalSolarSystem.h"
#include "Components/ArrowComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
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

UOrbitalSkiffPhysicsComponent::UOrbitalSkiffPhysicsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UOrbitalSkiffPhysicsComponent::BeginFlight(
	AOrbitalStageActor* InStage,
	int32 InRefBodyIndex,
	bool bInCoRotating,
	const FVector& InVelocity)
{
	StageActor = InStage;
	RefBodyIndex = InRefBodyIndex;
	bRefCoRotating = bInCoRotating;
	Velocity = InVelocity;
	ActiveZone.Reset();
	SettledTime = 0.f;
	ImpactAudioCooldown = 0.f;
	bSimulating = true;

	if (InStage)
	{
		PrimaryComponentTick.AddPrerequisite(InStage, InStage->PrimaryActorTick);
	}
	SetComponentTickEnabled(true);
}

void UOrbitalSkiffPhysicsComponent::StopFlight()
{
	bSimulating = false;
	Velocity = FVector::ZeroVector;
	ActiveZone.Reset();
	SettledTime = 0.f;
	SetComponentTickEnabled(false);
}

void UOrbitalSkiffPhysicsComponent::TickComponent(
	float DeltaTime,
	ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bSimulating || DeltaTime <= 0.f)
	{
		return;
	}
	AOrbitalSkiff* Ship = Cast<AOrbitalSkiff>(GetOwner());
	if (!Ship || Cast<AOrbitalCharacter>(Ship->GetAttachParentActor()))
	{
		StopFlight();
		return;
	}

	ImpactAudioCooldown = FMath::Max(0.f, ImpactAudioCooldown - DeltaTime);

	FOrbitalGravitySample Sample;
	AOrbitalStageActor* Stage = StageActor.Get();
	if (Stage)
	{
		if (RefBodyIndex != INDEX_NONE)
		{
			if (const FOrbitalBodyRuntime* Body = Stage->GetBody(RefBodyIndex))
			{
				const FTransform& PrevT = Body->PrevTransform;
				const FTransform& CurrT = Body->CurrTransform;
				if (!CurrT.Equals(PrevT, 1e-4f))
				{
					const bool bAttachedToPivot = (Ship->GetAttachParentActor() == Body->Pivot.Get());
					if (bAttachedToPivot)
					{
						if (bRefCoRotating)
						{
							const FQuat DeltaQuat = (CurrT.GetRotation() * PrevT.GetRotation().Inverse()).GetNormalized();
							Velocity = DeltaQuat.RotateVector(Velocity);
						}
					}
					else
					{
						FVector NewLoc = Ship->GetActorLocation() + (CurrT.GetLocation() - PrevT.GetLocation());
						FQuat NewRot = Ship->GetActorQuat();
						if (bRefCoRotating)
						{
							NewLoc = CurrT.TransformPosition(PrevT.InverseTransformPosition(Ship->GetActorLocation()));
							const FQuat DeltaQuat = (CurrT.GetRotation() * PrevT.GetRotation().Inverse()).GetNormalized();
							NewRot = (DeltaQuat * NewRot).GetNormalized();
							Velocity = DeltaQuat.RotateVector(Velocity);
						}
						Ship->SetActorLocationAndRotation(NewLoc, NewRot, false, nullptr, ETeleportType::None);
					}
				}
			}
		}

		bool bNextCoRotate = false;
		const int32 NextBody = Stage->FindReferenceBody(Ship->GetActorLocation(), RefBodyIndex, bNextCoRotate, &Sample, ActiveZone.Get());
		if (NextBody != RefBodyIndex || bNextCoRotate != bRefCoRotating)
		{
			const FVector Loc = Ship->GetActorLocation();
			const FVector OldFrameVel = Stage->GetBodyVelocityAt(RefBodyIndex, Loc, bRefCoRotating);
			const FVector NewFrameVel = Stage->GetBodyVelocityAt(NextBody, Loc, bNextCoRotate);
			Velocity = (Velocity + OldFrameVel) - NewFrameVel;
			RefBodyIndex = NextBody;
			bRefCoRotating = bNextCoRotate;

			if (bRefCoRotating)
			{
				if (AActor* Host = Stage->GetBodyHostActor(RefBodyIndex); Host && Ship->GetAttachParentActor() != Host)
				{
					Ship->AttachToActor(Host, FAttachmentTransformRules::KeepWorldTransform);
				}
			}
			else if (RefBodyIndex == INDEX_NONE && Ship->GetAttachParentActor() != nullptr)
			{
				Ship->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
			}
		}
	}
	else if (const UOrbitalGravitySubsystem* Grav = UOrbitalGravitySubsystem::Get(Ship))
	{
		Grav->SampleGravity(Ship->GetActorLocation(), Sample, ActiveZone.Get());
	}

	ActiveZone = Sample.bHasGravity ? Sample.SourceZone : nullptr;
	const FVector GravityDir = Sample.bHasGravity ? Sample.GravityDir : FVector::ZeroVector;
	const float GravityMag = Sample.bHasGravity ? (Sample.GravityScale * 980.f) : 0.f;
	if (Sample.bHasGravity)
	{
		Velocity += GravityDir * (GravityMag * DeltaTime);
	}

	// Apply Glacier atmospheric drag and wind while drifting unpiloted.
	if (Stage && Stage->GetGlacierAtmosphere())
	{
		const FOrbitalBodyRuntime* Glacier = Stage->FindBodyForActor(Stage->GetGlacierAtmosphere());
		if (Glacier && Glacier->BodyIndex == RefBodyIndex)
		{
			const auto AtmoSample = Stage->GetGlacierAtmosphere()->SampleAtWorld(Ship->GetActorLocation(), Stage->GetSolarSimTime());
			if (AtmoSample.bInAtmosphere && AtmoSample.DragRate > 0.f)
			{
				const FVector WindWorld = Glacier->CurrTransform.TransformVectorNoScale(AtmoSample.WindVelocityLocalCm);
				const FVector RelAir = Velocity - WindWorld;
				const float AirSpeed = RelAir.Size();
				const float HighSpeedBoost = 1.f + FMath::Max(0.f, AirSpeed - 4000.f) / 4000.f;
				const float Factor = FMath::Clamp(AtmoSample.DragRate * HighSpeedBoost * DeltaTime, 0.f, 0.85f);
				Velocity -= RelAir * Factor;
			}
		}
	}

	if (Velocity.SizeSquared() > FMath::Square(100000.f))
	{
		Velocity = Velocity.GetSafeNormal() * 100000.f;
	}

	FSkiffContactResult Contact;
	FVector Delta = Velocity * DeltaTime;
	Ship->ResolveFlightTravel(
		Delta, Velocity, GravityDir, GravityMag, DeltaTime,
		/*bThrusting=*/false, /*bEnableBounce=*/true, Contact, /*bIgnorePawns=*/true);

	if (!Delta.IsNearlyZero())
	{
		Ship->SetActorLocation(Ship->GetActorLocation() + Delta, false, nullptr, ETeleportType::None);
	}

	if (Contact.bHit && Contact.ImpactSpeed > 260.f && ImpactAudioCooldown <= 0.f)
	{
		if (UOrbitalAudioSubsystem* Audio = UOrbitalAudioSubsystem::Get(Ship))
		{
			Audio->PlayHullImpact(FMath::Clamp(Contact.ImpactSpeed / 1800.f, 0.25f, 1.f));
		}
		ImpactAudioCooldown = 0.25f;
	}

	if (Contact.bGrounded)
	{
		const FVector CurrentUp = Ship->GetActorUpVector();
		const float Dot = FVector::DotProduct(CurrentUp, Contact.ImpactNormal);
		if (Dot > 0.45f && Dot < 0.9998f)
		{
			const FQuat TargetQ = (FQuat::FindBetweenNormals(CurrentUp, Contact.ImpactNormal) * Ship->GetActorQuat()).GetNormalized();
			const FQuat NextQ = FMath::QInterpTo(Ship->GetActorQuat(), TargetQ, DeltaTime, 3.5f).GetNormalized();
			if (Ship->AllowsAttitude(NextQ))
			{
				Ship->SetActorRotation(NextQ, ETeleportType::None);
			}
		}

		if (Velocity.Size() < 25.f)
		{
			SettledTime += DeltaTime;
			if (SettledTime >= 0.35f)
			{
				StopFlight();
			}
		}
		else
		{
			SettledTime = 0.f;
		}
	}
	else
	{
		SettledTime = 0.f;
	}
}

AOrbitalSkiff::AOrbitalSkiff()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PhysicsComp = CreateDefaultSubobject<UOrbitalSkiffPhysicsComponent>(TEXT("SkiffPhysics"));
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
	StopUnpilotedFlight();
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
	return bRepaired && HasHull() && bOpening && !Hero.IsPiloting() && P.X >= -130 && P.X <= 100 &&
		FMath::Abs(P.Y) <= 108 && P.Z >= -18 && P.Z <= 215;
}

bool AOrbitalSkiff::CanRepair(const AOrbitalCharacter& Hero) const
{
	const FVector P = GetActorTransform().InverseTransformPosition(Hero.GetActorLocation());
	return !bRepaired && HasHull() && !Hero.IsPiloting() && P.X >= -280 && P.X <= 220 &&
		FMath::Abs(P.Y) <= 220 && P.Z >= -100 && P.Z <= 260;
}

void AOrbitalSkiff::SetRepaired(bool bInRepaired)
{
	bRepaired = bInRepaired;
}

void AOrbitalSkiff::Board(AOrbitalCharacter& Hero)
{
	StopUnpilotedFlight();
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
	if (APawn* ParentPawn = Cast<APawn>(GetAttachParentActor()))
	{
		Params.AddIgnoredActor(ParentPawn);
	}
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

void AOrbitalSkiff::ResolveFlightTravel(
	FVector& Delta,
	FVector& Velocity,
	const FVector& GravityDir,
	float GravityMag,
	float DeltaSeconds,
	bool bThrusting,
	bool bEnableBounce,
	FSkiffContactResult& OutContact,
	bool bIgnorePawns) const
{
	OutContact = FSkiffContactResult();
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(SkiffFlight), false, this);
	if (APawn* ParentPawn = Cast<APawn>(GetAttachParentActor()))
	{
		Params.AddIgnoredActor(ParentPawn);
	}
	if (bIgnorePawns)
	{
		// 仅忽略当前玩家 Pawn（零每帧全图 TActorIterator<APawn>）
		if (const APlayerController* PC = World->GetFirstPlayerController())
		{
			if (const APawn* PlayerPawn = PC->GetPawn())
			{
				Params.AddIgnoredActor(PlayerPawn);
			}
		}
	}

	const auto HullSections = FlightSections(Canopy);
	const FTransform ActorT = GetActorTransform();
	const FQuat Rot = GetActorQuat();
	const FVector AbsScale = GetActorScale3D().GetAbs();

	auto SweepSections = [&](const FVector& Offset, const FVector& Move, FHitResult& OutFirst)
	{
		OutFirst = FHitResult(1.f);
		if (Move.IsNearlyZero(1e-4))
		{
			return false;
		}
		bool bAnyHit = false;
		for (const auto& Section : HullSections)
		{
			const FVector P = ActorT.TransformPosition(Section.Offset) + Offset;
			FHitResult Hit;
			if (World->SweepSingleByChannel(Hit, P, P + Move, Rot, ECC_Pawn,
				FCollisionShape::MakeBox(Section.Half * AbsScale), Params))
			{
				const bool bApproaching = Hit.bStartPenetrating || (Hit.Normal | Move) < -1.e-5;
				if (bApproaching && Hit.Time < OutFirst.Time)
				{
					OutFirst = Hit;
					bAnyHit = true;
				}
			}
		}
		return bAnyHit;
	};

	FVector TotalMove = FVector::ZeroVector;
	if (!Delta.IsNearlyZero())
	{
		FHitResult First;
		if (SweepSections(FVector::ZeroVector, Delta, First))
		{
			const double DeltaLen = FMath::Max(1.0, Delta.Size());
			const float SafeFrac = First.bStartPenetrating
				? 0.f
				: FMath::Max(0.f, First.Time - float(0.5 / DeltaLen));
			TotalMove = Delta * SafeFrac;
			if (First.bStartPenetrating)
			{
				TotalMove += First.Normal * FMath::Clamp(First.PenetrationDepth + 0.5f, 0.5f, 12.f);
			}

			OutContact.bHit = true;
			OutContact.ImpactNormal = First.Normal;
			OutContact.ImpactPoint = First.ImpactPoint;

			const float ApproachSpeed = -float(FVector::DotProduct(Velocity, First.Normal));
			OutContact.ImpactSpeed = FMath::Max(OutContact.ImpactSpeed, ApproachSpeed);

			if (bEnableBounce && ApproachSpeed > 450.f)
			{
				const float Restitution = FMath::GetMappedRangeValueClamped(FVector2D(450.f, 2200.f), FVector2D(0.14f, 0.30f), ApproachSpeed);
				const FVector TangentVel = Velocity + First.Normal * ApproachSpeed;
				const float ScrapeLoss = FMath::GetMappedRangeValueClamped(FVector2D(450.f, 2200.f), FVector2D(0.10f, 0.32f), ApproachSpeed);
				Velocity = TangentVel * (1.f - ScrapeLoss) + First.Normal * (ApproachSpeed * Restitution);
			}
			else if (ApproachSpeed > 0.f)
			{
				Velocity += First.Normal * ApproachSpeed;
			}

			if (!GravityDir.IsNearlyZero()
				&& FVector::DotProduct(First.Normal, -GravityDir) > 0.45f
				&& FVector::DotProduct(Velocity, First.Normal) < 120.f)
			{
				OutContact.bGrounded = true;
				FVector Tangent = FVector::VectorPlaneProject(Velocity, First.Normal);
				const float TanSpeed = Tangent.Size();
				const float FrictionDecel = GravityMag * (bThrusting ? 0.45f : 1.45f);
				if (!bThrusting && TanSpeed <= 40.f)
				{
					Velocity -= Tangent;
				}
				else if (TanSpeed > KINDA_SMALL_NUMBER)
				{
					Velocity -= (Tangent / TanSpeed) * FMath::Min(TanSpeed, FrictionDecel * DeltaSeconds);
				}
			}

			const FVector Slide = FVector::VectorPlaneProject(Delta * (1.f - SafeFrac), First.Normal);
			if (Slide.SizeSquared() > 0.04)
			{
				FHitResult Second;
				const FVector Offset = TotalMove + First.Normal * 0.25f;
				if (SweepSections(Offset, Slide, Second))
				{
					const double SlideLen = FMath::Max(1.0, Slide.Size());
					const float SecondFrac = Second.bStartPenetrating
						? 0.f
						: FMath::Max(0.f, Second.Time - float(0.5 / SlideLen));
					TotalMove += Slide * SecondFrac;
					const float SecondApproach = -float(FVector::DotProduct(Velocity, Second.Normal));
					if (SecondApproach > 0.f)
					{
						Velocity += Second.Normal * SecondApproach;
					}
					OutContact.ImpactSpeed = FMath::Max(OutContact.ImpactSpeed, SecondApproach);
				}
				else
				{
					TotalMove += Slide;
				}
			}
		}
		else
		{
			TotalMove = Delta;
		}
		Delta = TotalMove;
	}

	if (!OutContact.bGrounded && !GravityDir.IsNearlyZero() && !bThrusting)
	{
		FHitResult GroundProbe;
		if (SweepSections(TotalMove, GravityDir * 14.f, GroundProbe)
			&& FVector::DotProduct(GroundProbe.Normal, -GravityDir) > 0.45f
			&& FVector::DotProduct(Velocity, GroundProbe.Normal) < 60.f)
		{
			OutContact.bGrounded = true;
			OutContact.ImpactNormal = GroundProbe.Normal;
		}
	}
}

void AOrbitalSkiff::LimitTravel(FVector& Delta, FVector& Velocity) const
{
	FSkiffContactResult Contact;
	ResolveFlightTravel(Delta, Velocity, FVector::ZeroVector, 0.f, 0.f, false, false, Contact, false);
}

bool AOrbitalSkiff::IsNearWalkableSurface(const FVector& GravityDir, float MaxDistCm) const
{
	UWorld* World = GetWorld();
	if (!World || GravityDir.IsNearlyZero())
	{
		return false;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SkiffWalkableProbe), false, this);
	if (const APlayerController* PC = World->GetFirstPlayerController())
	{
		if (const APawn* PlayerPawn = PC->GetPawn())
		{
			Params.AddIgnoredActor(PlayerPawn);
		}
	}
	const FVector Dir = GravityDir.GetSafeNormal() * MaxDistCm;
	const FTransform ActorT = GetActorTransform();
	const FQuat Rot = GetActorQuat();
	const FVector AbsScale = GetActorScale3D().GetAbs();
	for (const auto& Section : FlightSections(Canopy))
	{
		const FVector P = ActorT.TransformPosition(Section.Offset);
		FHitResult Hit;
		if (World->SweepSingleByChannel(Hit, P, P + Dir, Rot, ECC_Pawn,
			FCollisionShape::MakeBox(Section.Half * AbsScale), Params)
			&& FVector::DotProduct(Hit.Normal, -GravityDir.GetSafeNormal()) > 0.40f)
		{
			return true;
		}
	}
	return false;
}

void AOrbitalSkiff::BeginUnpilotedFlight(AOrbitalStageActor* InStage, int32 InRefBodyIndex, bool bInCoRotating, const FVector& InVelocity)
{
	if (PhysicsComp)
	{
		PhysicsComp->BeginFlight(InStage, InRefBodyIndex, bInCoRotating, InVelocity);
	}
}

void AOrbitalSkiff::StopUnpilotedFlight()
{
	if (PhysicsComp)
	{
		PhysicsComp->StopFlight();
	}
}

FVector AOrbitalSkiff::GetUnpilotedVelocity() const
{
	return PhysicsComp ? PhysicsComp->GetVelocity() : FVector::ZeroVector;
}

bool AOrbitalSkiff::IsSimulatingUnpiloted() const
{
	return PhysicsComp && PhysicsComp->IsSimulating();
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
