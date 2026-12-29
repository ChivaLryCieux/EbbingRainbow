#include "Orbital/Player/OrbitalSkiff.h"
#include "Orbital/Player/OrbitalSkiffTrail.h"
#include "Orbital/Mode/OrbitalAudio.h"
#include "Orbital/Player/OrbitalCharacter.h"
#include "Orbital/Glacier/OrbitalGlacierAtmosphere.h"
#include "Orbital/Framework/OrbitalGravitySubsystem.h"
#include "Orbital/Framework/OrbitalGravityZone.h"
#include "Orbital/World/OrbitalSceneBuilder.h"
#include "Orbital/World/OrbitalSolarSystem.h"
#include "Components/ArrowComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include <array>

namespace
{
	struct FSkiffSection
	{
		FVector Offset;
		FVector Half;
	};

	constexpr float CanopySeconds = .74f;

	const FName SearchlightTag(TEXT("SkiffSearchlight"));

	// The frame bearing is aft of and above the origin. The FBX is authored
	// closed, so translate the rotating mesh to keep that bearing stationary.
	FTransform VisorPose(float Travel)
	{
		const FVector Pivot(-19.2, 0., 12.);
		const FQuat Pose = FRotator(64.f * FMath::SmoothStep(0.f, 1.f, Travel), 0.f, 0.f).Quaternion();
		return FTransform(Pose, Pivot - Pose.RotateVector(Pivot));
	}

	// Follow the moving crown without permanently enlarging the in-flight hull.
	std::array<FSkiffSection, 11> FlightSections(float Travel)
	{
		const double Lift = VisorPose(Travel).GetLocation().Z;
		return {{
			{{-40,0,-9}, {109,53,133}}, // landing shoes
			{{2,0,Lift*.5}, {132,119,129+Lift*.5}}, // cockpit and visor
			{{-214,0,0}, {91,89,100}},
			{{-14,105,0}, {370,41,127}}, {{-14,-105,0}, {370,41,127}},
			{{17,194,0}, {218,50,122}}, {{17,-194,0}, {218,50,122}},
			{{14,297,0}, {157,55,102}}, {{14,-297,0}, {157,55,102}},
			{{4,406,0}, {101,57,74}}, {{4,-406,0}, {101,57,74}}
		}};
	}

	const FVector ExhaustPorts[] = {
		{-201,-210,66}, {-201,210,66}, {-201,-210,-66}, {-201,210,-66}
	};

	bool AtAccessLane(const FVector& P)
	{
		// Reach the open cockpit from ground level. Preserve the original
		// approach from the Oasis trail between the aft horns as well.
		return FMath::Abs(P.Y) <= 87 && P.Z >= -115 && P.Z <= 100 &&
			((P.X >= 80 && P.X <= 247) || (P.X >= -405 && P.X <= -120));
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
	const FVector& InVelocity,
	AOrbitalGravityZone* InZone)
{
	StageActor = InStage;
	RefBodyIndex = InRefBodyIndex;
	bRefCoRotating = bInCoRotating;
	Velocity = InVelocity;
	ActiveZone = InZone;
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
			else if (Ship->GetAttachParentActor() != nullptr)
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
		/*bThrusting=*/false, Contact, /*bIgnorePawns=*/true);
	Ship->ApplyContact(Contact, GravityDir * GravityMag, Ship->GetAttachParentActor());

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

	if (Ship->IsSpinning())
	{
		Ship->SetActorRotation(Ship->AdvanceImpactSpin(Ship->GetActorQuat(), DeltaTime, Contact.bGrounded, false));
	}
	if (Contact.bGrounded && !Ship->IsSpinning())
	{
		const FVector CurrentUp = Ship->GetActorUpVector();
		const float Dot = FVector::DotProduct(CurrentUp, Contact.GroundNormal);
		if (Dot > 0.45f && Dot < 0.9998f)
		{
			const FQuat TargetQ = (FQuat::FindBetweenNormals(CurrentUp, Contact.GroundNormal) * Ship->GetActorQuat()).GetNormalized();
			const FQuat NextQ = FMath::QInterpTo(Ship->GetActorQuat(), TargetQ, DeltaTime, 3.5f).GetNormalized();
			if (Ship->AllowsAttitude(NextQ))
			{
				Ship->SetActorRotation(NextQ, ETeleportType::None);
			}
		}

		if (Velocity.IsNearlyZero(0.5) && bRefCoRotating && Ship->GetAttachParentActor() && Dot > .9998f)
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
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Heat(TEXT("/Game/Orbital/Skiff/MI_SkiffBeacon.MI_SkiffBeacon"));
	for (int32 I = 0; I < static_cast<int32>(UE_ARRAY_COUNT(ExhaustPorts)); ++I)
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
		WingJets.Add(Jet);
	}
}

void AOrbitalSkiff::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	if (IsTemplate() || !GetWorld() || !Hull) return;
	UpdateCanopyPose();
	RefreshSearchlights();
}

#if WITH_EDITOR
void AOrbitalSkiff::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	RefreshSearchlights();
}

void AOrbitalSkiff::PostEditUndo()
{
	Super::PostEditUndo();
	RefreshSearchlights();
}

void AOrbitalSkiff::PreviewSkid()
{
	if (!GetWorld() || GetWorld()->IsGameWorld() || IsTemplate()) return;
	GetOrCreateTrail()->Emit(GetAttachParentActor(), GetActorTransform().TransformPosition({-40.,0.,-142.}),
		GetActorUpVector(), GetActorForwardVector() * 2500., -GetActorUpVector() * 980., .95f, true, true);
}
#endif

void AOrbitalSkiff::RefreshSearchlights()
{
	if (IsTemplate() || !GetWorld() || !Hull) return;
	TInlineComponentArray<USpotLightComponent*> Existing(this);
	bool bFound = false;
	for (USpotLightComponent* Beam : Existing)
	{
		if (!Beam->ComponentHasTag(SearchlightTag)) continue;
		Beam->SetIntensity(Beam->GetRelativeLocation().Z > 0 ? UpperSearchlightIntensity : LowerSearchlightIntensity);
		bFound = true;
	}
	if (bFound) return;

	// Each source sits just outside the midpoint of a leading-edge slit
	// in model_skiff.py. Positions follow hull scale, light range stays in cm.
	for (int32 Side : {-1, 1})
	{
		for (int32 Tier : {-1, 1})
		{
			auto* Beam = NewObject<USpotLightComponent>(this, NAME_None,
				RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
#if WITH_EDITOR
			Beam->bIsEditorOnly = !GetWorld()->IsGameWorld();
#endif
			Beam->ComponentTags.Add(SearchlightTag);
			Beam->SetupAttachment(Hull);
			Beam->SetMobility(EComponentMobility::Movable);
			Beam->SetRelativeLocation(FVector(177., Side * 240., Tier * 78.));
			Beam->SetRelativeRotation(FRotator(Tier > 0 ? -13. : -6., -Side * 3., 0.));
			Beam->SetIntensityUnits(ELightUnits::Candelas);
			Beam->SetIntensity(Tier > 0 ? UpperSearchlightIntensity : LowerSearchlightIntensity);
			Beam->SetLightColor(FLinearColor(.94f, .97f, 1.f));
			Beam->SetAttenuationRadius(1000.f);
			Beam->SetInnerConeAngle(8.f);
			Beam->SetOuterConeAngle(18.f);
			Beam->SetSourceRadius(4.f);
			Beam->SetCastShadows(true);
			Beam->SetIndirectLightingIntensity(0.f);
			Beam->SetVolumetricScatteringIntensity(0.f);
			Beam->SetMaxDrawDistance(18000.f);
			Beam->RegisterComponent();
		}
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
	// Both mirrored halves turn about the same bearing. A single travel
	// coordinate also lets a second F reverse a partial opening smoothly.
	const FTransform Pose = VisorPose(CanopyTravel);
	for (UStaticMeshComponent* Pane : Canopy)
	{
		Pane->SetRelativeLocationAndRotation(Pose.GetLocation(), Pose.GetRotation());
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
	ImpactSpin = FVector::ZeroVector;
	if (Trail.IsValid()) Trail->ResetTrail();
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
	const bool bAtSeat = P.X >= -130 && P.X <= 100 && FMath::Abs(P.Y) <= 108 && P.Z >= -18 && P.Z <= 215;
	return bRepaired && HasHull() && bOpening && !Hero.IsPiloting() && (bAtSeat || AtAccessLane(P));
}

bool AOrbitalSkiff::CanRepair(const AOrbitalCharacter& Hero) const
{
	const FVector P = GetActorTransform().InverseTransformPosition(Hero.GetActorLocation());
	const bool bNearHull = P.X >= -280 && P.X <= 220 && FMath::Abs(P.Y) <= 220 && P.Z >= -100 && P.Z <= 260;
	return !bRepaired && HasHull() && !Hero.IsPiloting() && (bNearHull || AtAccessLane(P));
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
	USkeletalMeshComponent* HeroMesh = Hero.GetMesh();
	auto* Suit = HeroMesh ? HeroMesh->GetSkinnedAsset() : nullptr;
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
		const double UpperLen = Upper.Size();
		const double LowerLen = Lower.Size();
		const double MinLen = FMath::Abs(UpperLen - LowerLen) + 0.01;
		const double MaxLen = UpperLen + LowerLen - 0.01;
		if (UpperLen <= 1e-3 || LowerLen <= 1e-3 || MaxLen <= MinLen)
		{
			return;
		}
		const FVector Axis = SeatedPilot->GetBoneLocationByName(Tip, Space) - C.GetLocation();
		const FVector Delta = Pelvis + Facing.UnrotateVector((Target-Hip)*Scale) - A.GetLocation();
		const double D = FMath::Clamp(Delta.Size(), MinLen, MaxLen);
		if (D <= 1e-3)
		{
			return;
		}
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
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SkiffExit), false, &Hero);
	Params.AddIgnoredActor(this);
	const FCollisionShape Capsule = FCollisionShape::MakeCapsule(Hero.GetSimpleCollisionRadius()+2.f, Hero.GetSimpleCollisionHalfHeight()+2.f);
	for (const FVector& Local : {FVector(192,0,-34), FVector(242,0,25), FVector(0,0,230), FVector(0,155,230), FVector(0,-155,230)})
	{
		const FVector Target = GetActorTransform().TransformPosition(Local);
		if (!World->SweepTestByChannel(GetActorLocation(), Target, GetActorQuat(), ECC_Pawn, Capsule, Params)
			&& !World->OverlapBlockingTestByChannel(Target, FQuat::Identity, ECC_Pawn,
				FCollisionShape::MakeSphere(Hero.GetSimpleCollisionHalfHeight()+2.f), Params))
		{
			OutPosition = Target;
			return true;
		}
	}
	return false;
}

UOrbitalSkiffTrail* AOrbitalSkiff::GetOrCreateTrail()
{
	if (!Trail.IsValid())
	{
		auto* Debris = NewObject<UOrbitalSkiffTrail>(this, NAME_None,
			RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
#if WITH_EDITOR
		const UWorld* World = GetWorld();
		Debris->bIsEditorOnly = (!World || !World->IsGameWorld());
#endif
		Debris->RegisterComponent();
		Trail = Debris;
	}
	return Trail.Get();
}

void AOrbitalSkiff::ApplyContact(const FSkiffContactResult& Contact, const FVector& Gravity, AActor* SurfaceFrame)
{
	UWorld* World = GetWorld();
	if (!Contact.bHit || !World) return;
	ImpactSpin = (ImpactSpin + Contact.AngularImpulse).GetClampedToMaxSize(3.6);
	const double Now = World->GetTimeSeconds();
	const double Speed = Contact.SlideVelocity.Size();
	const bool bSkid = Contact.bGrounded && Speed > 125.;
	const bool bStrike = Contact.ImpactSpeed > 420.f && Now >= NextStrike;
	if (!bSkid && !bStrike) return;

	const float Strength = FMath::Clamp(float(FMath::Sqrt(Speed / 3300.)), .12f, 1.f);
	if (bSkid && Now >= NextSkidSound)
	{
		if (auto* Audio = UOrbitalAudioSubsystem::Get(this))
		{
			Audio->PlaySkid(Contact.GroundPoint, Strength, Cast<AOrbitalCharacter>(GetAttachParentActor()) != nullptr);
		}
		NextSkidSound = Now + .095;
	}
	if (bStrike)
	{
		const bool bFloor = Contact.bGrounded && (Contact.GroundNormal | Contact.ImpactNormal) > .9;
		GetOrCreateTrail()->Emit(SurfaceFrame, Contact.ImpactPoint, Contact.ImpactNormal,
			FVector::VectorPlaneProject(Contact.SlideVelocity, Contact.ImpactNormal), Gravity,
			FMath::Min(1.f, Contact.ImpactSpeed / 1750.f), bFloor, true);
		NextStrike = Now + .14;
	}
	if (bSkid && Now >= NextDebris)
	{
		GetOrCreateTrail()->Emit(SurfaceFrame, Contact.GroundPoint, Contact.GroundNormal,
			Contact.SlideVelocity, Gravity, Strength, true, false);
		NextDebris = Now + FMath::Lerp(.078, .026, double(Strength));
	}
}

FQuat AOrbitalSkiff::AdvanceImpactSpin(const FQuat& Attitude, float Dt, bool bGrounded, bool bStabilize)
{
	// Integrate body-space angular velocity so orbital carry and pilot
	// handoffs preserve the direction of rotation. Check the entire span.
	const double Damping = bGrounded ? 4.8 : (bStabilize ? 4. : (GetOwner() ? 1.35 : .65));
	const double Decay = FMath::Exp(-Damping * Dt);
	const double Angle = ImpactSpin.Size() * (1. - Decay) / Damping;
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(Angle / .025), 1, 32);
	const FQuat Increment(ImpactSpin.GetSafeNormal(), Angle / Steps);
	FQuat Pose = Attitude;
	for (int32 I = 0; I < Steps; ++I)
	{
		const FQuat Next = (Pose * Increment).GetNormalized();
		if (!AllowsAttitude(Next))
		{
			ImpactSpin = FVector::ZeroVector;
			return Pose;
		}
		Pose = Next;
	}
	ImpactSpin *= Decay;
	if (!IsSpinning()) ImpactSpin = FVector::ZeroVector;
	return Pose;
}

bool AOrbitalSkiff::AllowsAttitude(const FQuat& Rotation) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return true;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SkiffAttitude), false, this);
	if (APawn* ParentPawn = Cast<APawn>(GetAttachParentActor()))
	{
		Params.AddIgnoredActor(ParentPawn);
	}
	const FVector Loc = GetActorLocation();
	const FVector AbsScale = GetActorScale3D().GetAbs();
	// Conservative bounding sphere containing all 11 FlightSections (max corner <= 482cm unscaled).
	const float CoarseRadius = 560.f * float(AbsScale.GetMax());
	if (!World->OverlapBlockingTestByChannel(Loc, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(CoarseRadius), Params))
	{
		return true;
	}
	const FTransform Pose(Rotation, Loc, GetActorScale3D());
	for (const auto& Section : FlightSections(CanopyTravel))
	{
		const FVector P = Pose.TransformPosition(Section.Offset);
		const auto Box = FCollisionShape::MakeBox(Section.Half * AbsScale);
		if (World->OverlapBlockingTestByChannel(P, Rotation, ECC_Pawn, Box, Params))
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

	const FTransform ActorT = GetActorTransform();
	const FQuat Rot = GetActorQuat();
	const FVector AbsScale = GetActorScale3D().GetAbs();

	const auto Sections = FlightSections(CanopyTravel);
	const float CoarseRadius = 560.f * float(AbsScale.GetMax());
	const FCollisionShape CoarseSphere = FCollisionShape::MakeSphere(CoarseRadius);
	FVector WingArm = FVector::ZeroVector;
	auto SweepSections = [&](const FVector& Offset, const FVector& Move, FHitResult& OutFirst)
	{
		OutFirst = FHitResult(1.f);
		WingArm = FVector::ZeroVector;
		if (Move.IsNearlyZero(1e-4))
		{
			return false;
		}
		// Single broadphase sphere sweep eliminates 11 narrow-phase box sweeps in open space.
		const FVector Center = ActorT.GetLocation() + Offset;
		if (!World->SweepTestByChannel(Center, Center + Move, FQuat::Identity, ECC_Pawn, CoarseSphere, Params))
		{
			return false;
		}
		bool bAnyHit = false;
		bool bBalanced = false;
		const double Tie = .6 / Move.Size();
		for (const auto& Section : Sections)
		{
			const FVector P = ActorT.TransformPosition(Section.Offset) + Offset;
			FHitResult Hit;
			if (World->SweepSingleByChannel(Hit, P, P + Move, Rot, ECC_Pawn,
				FCollisionShape::MakeBox(Section.Half * AbsScale), Params))
			{
				const bool bApproaching = Hit.bStartPenetrating || (Hit.Normal | Move) < -1.e-5;
				if (!bApproaching || Hit.Time >= 1.f) continue;
				const bool bSameFace = bAnyHit && FMath::Abs(Hit.Time - OutFirst.Time) <= Tie
					&& (Hit.Normal | OutFirst.Normal) > .98;
				if (bSameFace && WingArm.Y * Section.Offset.Y <= 0.) bBalanced = true;
				if (Hit.Time < OutFirst.Time)
				{
					if (!bSameFace) bBalanced = false;
					// Sweep time gives the centre at impact, not the start of
					// this frame. Blend toward the section centre to reject
					// arbitrary box corners on broad planar contacts.
					const FVector R = Rot.UnrotateVector(Hit.ImpactPoint - ActorT.GetLocation() - Offset - Move * Hit.Time);
					WingArm = Section.Offset.Y == 0. ? FVector::ZeroVector
						: FMath::Lerp(Section.Offset * AbsScale, R, .65);
					OutFirst = Hit;
					bAnyHit = true;
				}
			}
		}
		if (bBalanced) WingArm = FVector::ZeroVector;
		return bAnyHit;
	};

	// Remove only inward momentum. The normal impulse also limits how much
	// speed a grazing strike can scrub off along the structure.
	auto ResolveContact = [&](const FHitResult& Hit)
	{
		const FVector N = Hit.Normal;
		const double Into = -(Velocity | N);
		if (Into < -1.e-4) return; // depenetrating while already separating
		const double Impulse = FMath::Max(0., Into);
		const FVector Incoming = Velocity;
		if (!OutContact.bHit || Impulse > OutContact.ImpactSpeed)
		{
			OutContact.ImpactSpeed = float(Impulse);
			OutContact.ImpactNormal = N;
			OutContact.ImpactPoint = Hit.ImpactPoint;
		}
		OutContact.bHit = true;
		Velocity += N * Impulse;

		const double Support = -(GravityDir | N);
		const bool bFloor = Support > .45 && GravityMag > 0.f;
		const double Load = bFloor ? GravityMag * Support * DeltaSeconds : 0.;
		const double Speed = Velocity.Size();
		double Loss = FMath::Max(0., Impulse - Load) * (bFloor ? .42 : .28);
		if (bFloor && !OutContact.bGrounded)
		{
			OutContact.bGrounded = true;
			OutContact.GroundNormal = N;
			OutContact.GroundPoint = Hit.ImpactPoint;
			// Count weight once per step even across several adjacent hull
			// contacts. Fast belly slides dissipate extra energy under load.
			const double Scrub = bThrusting ? .65 : 1.65 + FMath::Min(6., Speed / 650.);
			Loss += Load * Scrub;
		}
		if (Speed > 0.)
		{
			Velocity *= FMath::Max(0., 1. - Loss / Speed);
		}
		if (Impulse > 350. && !Hit.bStartPenetrating && !WingArm.IsNearlyZero())
		{
			// r x delta-v divided by the squared radii of gyration.
			// Include scrape drag, so an oblique tip strike can also roll the hull.
			const FVector Torque = WingArm ^ Rot.UnrotateVector(Velocity - Incoming);
			const double Scale = FMath::Max(.1, AbsScale.GetMax());
			const FVector Inertia = FVector(52000., 36500., 79000.) * FMath::Square(Scale);
			const double Coupling = .33 * FMath::Clamp((Impulse - 350.) / 600., 0., 1.);
			OutContact.AngularImpulse += Torque / Inertia * Coupling;
		}
	};

	FVector TotalMove = FVector::ZeroVector;
	FVector Step = Delta;
	FVector FirstPlane = FVector::ZeroVector;
	double Remaining = DeltaSeconds;
	for (int32 Pass = 0; Pass < 3 && !Step.IsNearlyZero(); ++Pass)
	{
		FHitResult Hit;
		if (!SweepSections(TotalMove, Step, Hit))
		{
			TotalMove += Step;
			break;
		}
		if (Hit.bStartPenetrating)
		{
			TotalMove += Hit.Normal * FMath::Clamp(Hit.PenetrationDepth + .25f, .25f, 12.f);
		}
		else
		{
			TotalMove += Step * FMath::Max(0., Hit.Time - .25 / Step.Size());
		}
		ResolveContact(Hit);
		if (Pass == 0)
		{
			FirstPlane = Hit.Normal;
		}
		else if ((Velocity | FirstPlane) < 0.)
		{
			// At a wall/floor junction only the common edge is free.
			const FVector Edge = (FirstPlane ^ Hit.Normal).GetSafeNormal();
			Velocity = Edge * (Velocity | Edge);
		}
		Remaining *= 1. - Hit.Time;
		Step = Velocity * Remaining;
	}
	Delta = TotalMove;

	// Bridge only the sweep clearance. In weak gravity or at high frame
	// rates the fall in one step may be much smaller than this gap.
	if (!OutContact.bGrounded && GravityMag > 0.f && !GravityDir.IsNearlyZero())
	{
		FHitResult Support;
		if (SweepSections(TotalMove, GravityDir * .65, Support)
			&& -(Support.Normal | GravityDir) > .45 && (Velocity | Support.Normal) <= 0.)
		{
			ResolveContact(Support);
		}
	}
	if (OutContact.bHit)
	{
		const FVector N = OutContact.bGrounded ? OutContact.GroundNormal : OutContact.ImpactNormal;
		OutContact.SlideVelocity = FVector::VectorPlaneProject(Velocity, N);
	}
}

void AOrbitalSkiff::LimitTravel(FVector& Delta, FVector& Velocity) const
{
	FSkiffContactResult Contact;
	ResolveFlightTravel(Delta, Velocity, FVector::ZeroVector, 0.f, 0.f, false, Contact, false);
}

void AOrbitalSkiff::BeginUnpilotedFlight(AOrbitalStageActor* InStage, int32 InRefBodyIndex, bool bInCoRotating,
	const FVector& InVelocity, AOrbitalGravityZone* InZone)
{
	if (PhysicsComp)
	{
		PhysicsComp->BeginFlight(InStage, InRefBodyIndex, bInCoRotating, InVelocity, InZone);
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
	for (int32 I = 0; I < WingJets.Num(); ++I)
	{
		WingJets[I]->SetVisibility(Thrust.X > .01);
		if (Thrust.X > .01)
		{
			WingJets[I]->SetRelativeScale3D(FVector(.28f, .36f, Length/100.f));
			WingJets[I]->SetRelativeLocation(ExhaustPorts[I] - FVector::ForwardVector * (Length * .5f));
		}
	}
}
