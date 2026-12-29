#include "Orbital/Combat/OrbitalSpiderBoss.h"
#include "Campaign/Combat/ERCombatVFX.h"
#include "Audio/ERCombatAudio.h"
#include "Campaign/Combat/ERProjectile.h"
#include "Campaign/Combat/ERProjectilePoolSubsystem.h"
#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERCollisionChannels.h"
#include "Core/ERLog.h"
#include "Engine/CollisionProfile.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Orbital/Mode/OrbitalGameMode.h"
#include "Orbital/Structures/OrbitalReliquary.h"
#include "Orbital/World/OrbitalSolarSystem.h"

namespace
{
	const FVector GOpticOffsetLocal(1220., 0., 110.);
	const FVector GReactorOffsetLocal(-1950., 0., 820.);
	const FVector GAbdomenOffsetLocal(-1950., 0., 220.);

	constexpr double GCubeFaceHalf = FOrbitalReliquary::Half; // 40000 cm
	constexpr double GFaceClampMax = 38200.;
	constexpr double GEdgeWrapDist = 38000.;
	constexpr double GTrenchLipZ = FOrbitalReliquary::RingHalfHeight + 700.; // 1450 cm (clears 15 m trench + gold lip)

	FQuat BuildBasisFromXZ(const FVector& XDir, const FVector& ZDir)
	{
		const FVector X = XDir.GetSafeNormal();
		FVector Z = ZDir.GetSafeNormal();
		if (X.IsNearlyZero() || Z.IsNearlyZero()) return FQuat::Identity;
		return FRotationMatrix::MakeFromXZ(X, Z).ToQuat().GetNormalized();
	}

	double SpiderSegmentPointDistSq(const FVector& A, const FVector& B, const FVector& P, float MaxFrac, float& OutFrac)
	{
		const FVector Seg = B - A;
		const double LenSq = Seg.SizeSquared();
		OutFrac = (LenSq > 1e-4) ? FMath::Clamp(float(FVector::DotProduct(P - A, Seg) / LenSq), 0.f, MaxFrac) : 0.f;
		const FVector Closest = A + Seg * OutFrac;
		return FVector::DistSquared(Closest, P);
	}
}

AOrbitalSpiderBoss::AOrbitalSpiderBoss()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickGroup = TG_PrePhysics;

	BodyRoot = CreateDefaultSubobject<USceneComponent>(TEXT("BodyRoot"));
	BodyRoot->SetMobility(EComponentMobility::Movable);
	RootComponent = BodyRoot;

	BodyHitSphere = CreateDefaultSubobject<USphereComponent>(TEXT("BodyHitSphere"));
	BodyHitSphere->SetupAttachment(BodyRoot);
	BodyHitSphere->SetMobility(EComponentMobility::Movable);
	BodyHitSphere->InitSphereRadius(1400.f);
	BodyHitSphere->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	BodyHitSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	BodyHitSphere->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	BodyHitSphere->SetCanEverAffectNavigation(false);
	BodyHitSphere->SetGenerateOverlapEvents(false);
}

UStaticMeshComponent* AOrbitalSpiderBoss::AddPart(
	USceneComponent* Parent,
	UStaticMesh* Mesh,
	UMaterialInterface* Mat,
	const FVector& Loc,
	const FVector& SizeCm,
	const FRotator& Rot,
	bool bShadow)
{
	auto* Comp = NewObject<UStaticMeshComponent>(this);
	Comp->SetupAttachment(Parent);
	Comp->SetMobility(EComponentMobility::Movable);
	Comp->SetStaticMesh(Mesh);
	if (Mat) Comp->SetMaterial(0, Mat);
	Comp->SetRelativeLocationAndRotation(Loc, Rot);
	Comp->SetRelativeScale3D(SizeCm * .01);
	Comp->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Comp->SetCanEverAffectNavigation(false);
	Comp->SetGenerateOverlapEvents(false);
	Comp->SetCastShadow(bShadow);
	if (!bShadow)
	{
		Comp->SetAffectDistanceFieldLighting(false);
		Comp->SetVisibleInRayTracing(false);
	}
	Comp->RegisterComponent();
	return Comp;
}

void AOrbitalSpiderBoss::InitializeBoss(AOrbitalOrbitPivot& HostPivot, const FMaterials& InMaterials)
{
	Pivot = &HostPivot;
	AttachToActor(&HostPivot, FAttachmentTransformRules::SnapToTargetNotIncludingScale);

	HP = MaxHP = DefaultMaxHP;
	Phase = 1;
	State = EOrbitalSpiderState::Dormant;
	StateTimer = 0.f;
	AttackCooldown = 2.0f;
	HitFlashTimer = 0.f;
	CollapseAlpha = 0.f;
	FiredVolleys = 0;

	// Dormant perch directly above the -X entrance opening, head-down like an architectural sculpture.
	FaceNormal = FVector(-1., 0., 0.);
	LocalPos = FVector(-GCubeFaceHalf - BodyHeightCm, 0., 13200.);
	BodyLocalQuat = BuildBasisFromXZ(-FVector::UpVector, FaceNormal);
	BodyRoot->SetRelativeLocationAndRotation(LocalPos, BodyLocalQuat);

	AssembleMesh(InMaterials);
	UpdateLegs(0.f, true);
	UpdateEmissives(0.f);
}

void AOrbitalSpiderBoss::AssembleMesh(const FMaterials& InMaterials)
{
	auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (!Cube || !Sphere) return;

	UMaterialInterface* GlowBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow"));
	if (GlowBase)
	{
		CoreGlowMID = UMaterialInstanceDynamic::Create(GlowBase, this);
		TrimGlowMID = UMaterialInstanceDynamic::Create(GlowBase, this);
	}
	UMaterialInterface* CoreMat = CoreGlowMID ? static_cast<UMaterialInterface*>(CoreGlowMID) : InMaterials.Amber;
	UMaterialInterface* TrimMat = TrimGlowMID ? static_cast<UMaterialInterface*>(TrimGlowMID) : InMaterials.Violet;

	// Central armored cephalothorax (22 m x 18 m x 7.6 m)
	AddPart(BodyRoot, Cube, InMaterials.Basalt, {0., 0., 0.}, {2200., 1800., 760.});
	AddPart(BodyRoot, Cube, InMaterials.Ivory, {100., 0., 440.}, {1650., 1420., 260.});
	AddPart(BodyRoot, Cube, InMaterials.Basalt, {120., 0., 610.}, {1080., 840., 160.});
	for (double RX : {-520., 0., 520.})
	{
		AddPart(BodyRoot, Cube, InMaterials.Gold, {RX, 0., 200.}, {140., 1980., 160.});
	}
	// Mandibles & brow plates framing the cyclops optic core
	for (double S : {-1., 1.})
	{
		AddPart(BodyRoot, Cube, InMaterials.Ivory, {1200., S * 560., -80.}, {520., 340., 420.});
		AddPart(BodyRoot, Cube, InMaterials.Gold, {1540., S * 420., -280.}, {480., 140., 180.}, FRotator(-24., -S * 14., 0.));
		AddPart(BodyRoot, Cube, TrimMat, {820., S * 840., 260.}, {620., 50., 70.}, FRotator::ZeroRotator, false);
	}
	AddPart(BodyRoot, Cube, InMaterials.Basalt, {1180., 0., 420.}, {420., 960., 180.});

	// Front cyclops optic core (weak point #1)
	OpticMesh = AddPart(BodyRoot, Sphere, CoreMat, GOpticOffsetLocal, {680., 680., 680.}, FRotator::ZeroRotator, false);

	// Rear abdomen / reactor pod (21 m x 22.6 m x 10.8 m)
	AddPart(BodyRoot, Cube, InMaterials.Basalt, {-880., 0., 120.}, {640., 960., 480.}); // waist bridge
	AddPart(BodyRoot, Cube, InMaterials.Basalt, GAbdomenOffsetLocal, {2100., 2260., 1080.});
	for (double S : {-1., 1.})
	{
		AddPart(BodyRoot, Cube, InMaterials.Ivory, {-2000., S * 1080., 300.}, {1680., 260., 820.});
		AddPart(BodyRoot, Cube, InMaterials.Gold, {-2000., S * 1240., 180.}, {1420., 100., 160.});
		AddPart(BodyRoot, Cube, TrimMat, {-1980., S * 1235., 490.}, {1180., 34., 66.}, FRotator::ZeroRotator, false);
	}
	AddPart(BodyRoot, Cube, InMaterials.Gold, {-2980., 0., 220.}, {180., 1420., 620.});

	// Dorsal reactor core (weak point #2)
	ReactorMesh = AddPart(BodyRoot, Cube, CoreMat, GReactorOffsetLocal, {880., 880., 420.}, FRotator(0., 45., 0.), false);

	OpticLight = NewObject<UPointLightComponent>(this);
	OpticLight->SetupAttachment(BodyRoot);
	OpticLight->SetMobility(EComponentMobility::Movable);
	OpticLight->SetRelativeLocation(GOpticOffsetLocal + FVector(420., 0., 0.));
	OpticLight->SetCastShadows(false);
	OpticLight->SetUseInverseSquaredFalloff(false);
	OpticLight->SetIntensity(0.f);
	OpticLight->SetAttenuationRadius(7500.f);
	OpticLight->SetLightColor(FLinearColor(1.f, .38f, .10f));
	OpticLight->SetMaxDrawDistance(140000.f);
	OpticLight->RegisterComponent();

	// Build 6 articulated mechanical legs (3 left, 3 right; alternating tripod groups).
	const struct { FVector Hip; FVector RestFoot; int32 Tripod; } Specs[LegCount] = {
		{ { 720., -960., -80.}, { 2450., -2950., -BodyHeightCm}, 0 }, // L0 front
		{ {   0., -1020., -80.}, {   0., -3650., -BodyHeightCm}, 1 }, // L1 mid
		{ {-760., -960., -80.}, {-2550., -3050., -BodyHeightCm}, 0 }, // L2 rear
		{ { 720.,  960., -80.}, { 2450.,  2950., -BodyHeightCm}, 1 }, // R0 front
		{ {   0.,  1020., -80.}, {   0.,  3650., -BodyHeightCm}, 0 }, // R1 mid
		{ {-760.,  960., -80.}, {-2550.,  3050., -BodyHeightCm}, 1 }  // R2 rear
	};

	Legs.SetNum(LegCount);
	for (int32 I = 0; I < LegCount; ++I)
	{
		FLegRig& Leg = Legs[I];
		Leg.HipLocal = Specs[I].Hip;
		Leg.RestFootBody = Specs[I].RestFoot;
		Leg.TripodGroup = Specs[I].Tripod;

		// Hip socket cap on torso
		AddPart(BodyRoot, Cube, InMaterials.Gold, Leg.HipLocal, {360., 360., 360.});

		Leg.FemurPivot = NewObject<USceneComponent>(this);
		Leg.FemurPivot->SetupAttachment(BodyRoot);
		Leg.FemurPivot->SetMobility(EComponentMobility::Movable);
		Leg.FemurPivot->RegisterComponent();

		// Femur armor running along local +X from 0 to FemurLenCm
		AddPart(Leg.FemurPivot, Cube, InMaterials.Basalt, {FemurLenCm * .5, 0., 0.}, {FemurLenCm, 310., 340.});
		AddPart(Leg.FemurPivot, Cube, InMaterials.Ivory, {FemurLenCm * .48, 0., 190.}, {FemurLenCm * .82, 230., 110.});
		AddPart(Leg.FemurPivot, Cube, TrimMat, {FemurLenCm * .5, 0., 260.}, {FemurLenCm * .58, 48., 38.}, FRotator::ZeroRotator, false);

		Leg.KneePivot = NewObject<USceneComponent>(this);
		Leg.KneePivot->SetupAttachment(BodyRoot);
		Leg.KneePivot->SetMobility(EComponentMobility::Movable);
		Leg.KneePivot->RegisterComponent();

		// Knee joint collar
		AddPart(Leg.KneePivot, Cube, InMaterials.Gold, {0., 0., 0.}, {420., 420., 420.});
		// Tibia tapered blade running along local +X from 0 to TibiaLenCm
		AddPart(Leg.KneePivot, Cube, InMaterials.Basalt, {TibiaLenCm * .48, 0., 0.}, {TibiaLenCm * .96, 250., 260.});
		AddPart(Leg.KneePivot, Cube, InMaterials.Ivory, {TibiaLenCm * .28, 0., 145.}, {TibiaLenCm * .48, 190., 95.});
		AddPart(Leg.KneePivot, Cube, InMaterials.Gold, {TibiaLenCm * .86, 0., 0.}, {320., 320., 320.});

		Leg.FootPad = NewObject<USceneComponent>(this);
		Leg.FootPad->SetupAttachment(BodyRoot);
		Leg.FootPad->SetMobility(EComponentMobility::Movable);
		Leg.FootPad->RegisterComponent();
		LegPivotRefs.Add(Leg.FemurPivot);
		LegPivotRefs.Add(Leg.KneePivot);
		LegPivotRefs.Add(Leg.FootPad);
		AddPart(Leg.FootPad, Cube, InMaterials.Basalt, {0., 0., 60.}, {480., 480., 120.});
		AddPart(Leg.FootPad, Cube, InMaterials.Gold, {0., 0., 130.}, {340., 340., 44.});
	}
}

bool AOrbitalSpiderBoss::WakeUp()
{
	if (State != EOrbitalSpiderState::Dormant) return false;
	State = EOrbitalSpiderState::Waking;
	StateTimer = 1.6f;
	AttackCooldown = 2.0f;
	SetActorTickEnabled(true);
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFXAtLocation(ESanctumSFX::CubeCharge, GetOpticWorldLocation(), 1.f, 0.72f);
		Audio->PlaySFX2D(ESanctumSFX::DoorUnlock, 0.85f);
	}
	UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary Spider Boss awakened HP=%.0f"), HP);
	return true;
}

FVector AOrbitalSpiderBoss::GetOpticWorldLocation() const
{
	return BodyRoot ? BodyRoot->GetComponentTransform().TransformPosition(GOpticOffsetLocal) : GetActorLocation();
}

FVector AOrbitalSpiderBoss::GetReactorWorldLocation() const
{
	return BodyRoot ? BodyRoot->GetComponentTransform().TransformPosition(GReactorOffsetLocal) : GetActorLocation();
}

FVector AOrbitalSpiderBoss::GetBodyWorldLocation() const
{
	return BodyRoot ? BodyRoot->GetComponentLocation() : GetActorLocation();
}

FVector AOrbitalSpiderBoss::DominantFaceNormal(const FVector& LocalPoint)
{
	const double Ax = FMath::Abs(LocalPoint.X);
	const double Ay = FMath::Abs(LocalPoint.Y);
	const double Az = FMath::Abs(LocalPoint.Z);
	if (Az >= Ax && Az >= Ay) return FVector(0., 0., LocalPoint.Z >= 0. ? 1. : -1.);
	if (Ax >= Ay) return FVector(LocalPoint.X >= 0. ? 1. : -1., 0., 0.);
	return FVector(0., LocalPoint.Y >= 0. ? 1. : -1., 0.);
}

FVector AOrbitalSpiderBoss::ClampToFaceSurface(const FVector& Pos, const FVector& Normal, float Clearance)
{
	FVector P = Pos;
	const double Plane = GCubeFaceHalf + double(Clearance);
	if (FMath::Abs(Normal.X) > .5)
	{
		P.X = (Normal.X > 0. ? 1. : -1.) * Plane;
		P.Y = FMath::Clamp(P.Y, -GFaceClampMax, GFaceClampMax);
		P.Z = FMath::Clamp(P.Z, -GFaceClampMax, GFaceClampMax);
	}
	else if (FMath::Abs(Normal.Y) > .5)
	{
		P.Y = (Normal.Y > 0. ? 1. : -1.) * Plane;
		P.X = FMath::Clamp(P.X, -GFaceClampMax, GFaceClampMax);
		P.Z = FMath::Clamp(P.Z, -GFaceClampMax, GFaceClampMax);
	}
	else
	{
		P.Z = (Normal.Z > 0. ? 1. : -1.) * Plane;
		P.X = FMath::Clamp(P.X, -GFaceClampMax, GFaceClampMax);
		P.Y = FMath::Clamp(P.Y, -GFaceClampMax, GFaceClampMax);
	}
	return P;
}

void AOrbitalSpiderBoss::SetFaceOrientation(const FVector& TargetForwardInPivot, const FVector& Normal, float DeltaSeconds, bool bImmediate)
{
	FVector Fwd = FVector::VectorPlaneProject(TargetForwardInPivot, Normal).GetSafeNormal();
	if (Fwd.IsNearlyZero())
	{
		Fwd = FVector::VectorPlaneProject(BodyLocalQuat.GetForwardVector(), Normal).GetSafeNormal();
	}
	if (Fwd.IsNearlyZero())
	{
		Fwd = FMath::Abs(Normal.Z) > .9 ? FVector::ForwardVector : -FVector::UpVector;
	}
	const FQuat Desired = BuildBasisFromXZ(Fwd, Normal);
	BodyLocalQuat = bImmediate ? Desired : FMath::QInterpTo(BodyLocalQuat, Desired, DeltaSeconds, 3.8f).GetNormalized();
}

FVector AOrbitalSpiderBoss::ComputeDesiredFootLocal(int32 LegIdx, const FVector& BodyP, const FQuat& BodyQ, const FVector& Normal) const
{
	FVector Foot = BodyP + BodyQ.RotateVector(Legs[LegIdx].RestFootBody);
	// Snap onto the outer cube face basalt surface (39800 cm), keeping legs out of the open equatorial trench.
	const double FootPlane = GCubeFaceHalf - 200.;
	if (FMath::Abs(Normal.X) > .5)
	{
		Foot.X = (Normal.X > 0. ? 1. : -1.) * FootPlane;
		Foot.Y = FMath::Clamp(Foot.Y, -39600., 39600.);
		if (FMath::Abs(Foot.Z) < GTrenchLipZ)
		{
			Foot.Z = (Legs[LegIdx].RestFootBody.X > 0. ? -1. : 1.) * GTrenchLipZ;
		}
		Foot.Z = FMath::Clamp(Foot.Z, -39600., 39600.);
	}
	else if (FMath::Abs(Normal.Y) > .5)
	{
		Foot.Y = (Normal.Y > 0. ? 1. : -1.) * FootPlane;
		Foot.X = FMath::Clamp(Foot.X, -39600., 39600.);
		if (FMath::Abs(Foot.Z) < GTrenchLipZ)
		{
			Foot.Z = (Legs[LegIdx].RestFootBody.X > 0. ? -1. : 1.) * GTrenchLipZ;
		}
		Foot.Z = FMath::Clamp(Foot.Z, -39600., 39600.);
	}
	else
	{
		Foot.Z = (Normal.Z > 0. ? 1. : -1.) * FootPlane;
		Foot.X = FMath::Clamp(Foot.X, -39600., 39600.);
		Foot.Y = FMath::Clamp(Foot.Y, -39600., 39600.);
	}
	return Foot;
}

void AOrbitalSpiderBoss::UpdateLegs(float DeltaSeconds, bool bSnapImmediate)
{
	const FTransform BodyT(BodyLocalQuat, LocalPos);
	const bool bMoving = State == EOrbitalSpiderState::Waking || State == EOrbitalSpiderState::Active;
	const bool bAnyStepping = !bSnapImmediate && Legs.ContainsByPredicate([](const FLegRig& L) { return L.StepAlpha < 1.f; });

	if (!bSnapImmediate && bMoving && !bAnyStepping)
	{
		double MaxDrift = 0.;
		for (int32 I = 0; I < Legs.Num(); ++I)
		{
			if (Legs[I].TripodGroup != ActiveTripod) continue;
			const FVector Desired = ComputeDesiredFootLocal(I, LocalPos, BodyLocalQuat, FaceNormal);
			MaxDrift = FMath::Max(MaxDrift, FVector::Dist(Legs[I].FootLocal, Desired));
		}
		if (MaxDrift > 950.)
		{
			for (int32 I = 0; I < Legs.Num(); ++I)
			{
				if (Legs[I].TripodGroup != ActiveTripod) continue;
				Legs[I].StepStart = Legs[I].FootLocal;
				Legs[I].StepTarget = ComputeDesiredFootLocal(I, LocalPos, BodyLocalQuat, FaceNormal);
				Legs[I].StepAlpha = 0.f;
			}
			ActiveTripod = 1 - ActiveTripod;
		}
	}

	const float StepSpeed = (Phase >= 2) ? 4.4f : 3.2f;
	for (int32 I = 0; I < Legs.Num(); ++I)
	{
		FLegRig& Leg = Legs[I];
		if (bSnapImmediate)
		{
			Leg.FootLocal = ComputeDesiredFootLocal(I, LocalPos, BodyLocalQuat, FaceNormal);
			Leg.StepStart = Leg.StepTarget = Leg.FootLocal;
			Leg.StepAlpha = 1.f;
		}
		else if (Leg.StepAlpha < 1.f)
		{
			Leg.StepAlpha = FMath::Min(1.f, Leg.StepAlpha + DeltaSeconds * StepSpeed);
			const float Eased = FMath::SmoothStep(0.f, 1.f, Leg.StepAlpha);
			const float Arc = FMath::Sin(Leg.StepAlpha * PI) * 850.f;
			Leg.FootLocal = FMath::Lerp(Leg.StepStart, Leg.StepTarget, Eased) + FaceNormal * Arc;
		}

		// Solve 2-bone analytical IK in BodyRoot local space.
		FVector FootBody = BodyT.InverseTransformPosition(Leg.FootLocal);
		if (CollapseAlpha > 0.f)
		{
			const FVector FoldTarget = Leg.HipLocal + FVector(0., FMath::Sign(Leg.RestFootBody.Y) * 1450., -520.);
			FootBody = FMath::Lerp(FootBody, FoldTarget, CollapseAlpha);
		}
		const FVector ToFoot = FootBody - Leg.HipLocal;
		const double RawDist = ToFoot.Size();
		const double MinReach = FMath::Abs(TibiaLenCm - FemurLenCm) + 50.;
		const double MaxReach = FemurLenCm + TibiaLenCm - 120.;
		const double D = FMath::Clamp(RawDist, MinReach, MaxReach);
		const FVector U = (RawDist > 1e-3) ? (ToFoot / RawDist) : FVector(0., FMath::Sign(Leg.RestFootBody.Y), -1.).GetSafeNormal();

		FVector UpHint = FVector::UpVector - U * FVector::DotProduct(FVector::UpVector, U);
		if (UpHint.SizeSquared() < 1e-4)
		{
			UpHint = FVector(0., FMath::Sign(Leg.RestFootBody.Y), 0.) - U * FVector::DotProduct(FVector(0., FMath::Sign(Leg.RestFootBody.Y), 0.), U);
		}
		UpHint.Normalize();

		const double CosAlpha = FMath::Clamp(
			(double(FemurLenCm) * FemurLenCm + D * D - double(TibiaLenCm) * TibiaLenCm) / (2. * FemurLenCm * D), -1., 1.);
		const double SinAlpha = FMath::Sqrt(FMath::Max(0., 1. - CosAlpha * CosAlpha));
		const FVector KneeDir = (U * CosAlpha + UpHint * SinAlpha).GetSafeNormal();
		const FVector KneePos = Leg.HipLocal + KneeDir * FemurLenCm;
		const FVector ActualFoot = KneePos + ((FootBody - KneePos).GetSafeNormal() * TibiaLenCm);
		const FVector TibiaDir = (ActualFoot - KneePos).GetSafeNormal();

		if (Leg.FemurPivot)
		{
			const FVector FemUp = FMath::Abs(KneeDir.Z) > .95 ? FVector::RightVector : FVector::UpVector;
			Leg.FemurPivot->SetRelativeLocationAndRotation(Leg.HipLocal, BuildBasisFromXZ(KneeDir, FemUp));
		}
		if (Leg.KneePivot)
		{
			const FVector TibUp = FMath::Abs(TibiaDir.Z) > .95 ? FVector::RightVector : FVector::UpVector;
			Leg.KneePivot->SetRelativeLocationAndRotation(KneePos, BuildBasisFromXZ(TibiaDir, TibUp));
		}
		if (Leg.FootPad)
		{
			Leg.FootPad->SetRelativeLocationAndRotation(ActualFoot, FQuat::Identity);
		}
	}
}

void AOrbitalSpiderBoss::UpdateMovement(float DeltaSeconds, const FVector& PlayerLocal)
{
	const bool bPlayerInTrench = FMath::Abs(PlayerLocal.Z) <= FOrbitalReliquary::RingHalfHeight + 400. && PlayerLocal.GetAbsMax() < GCubeFaceHalf;
	const FVector PlayerFace = DominantFaceNormal(PlayerLocal);
	const FVector TargetFace = bPlayerInTrench ? PlayerFace : DominantFaceNormal(PlayerLocal);
	const double Speed = (State == EOrbitalSpiderState::Waking) ? 4600. : ((Phase >= 2) ? 2800. : 2000.);

	FVector Goal = LocalPos;
	// Only bridge directly across the trench when already standing on a side face;
	// if on a cap face (±Z), fall through to edge-wrap onto the side face first.
	if (bPlayerInTrench && FMath::Abs(FaceNormal.Z) < 0.5)
	{
		// Bridge cleanly across the equatorial trench mouth facing the player inside the bay.
		if (FMath::Abs(TargetFace.X) > .5)
		{
			Goal = FVector((TargetFace.X > 0. ? 1. : -1.) * (GCubeFaceHalf + BodyHeightCm),
				FMath::Clamp(PlayerLocal.Y, -18000., 18000.), 0.);
		}
		else if (FMath::Abs(TargetFace.Y) > .5)
		{
			Goal = FVector(FMath::Clamp(PlayerLocal.X, -18000., 18000.),
				(TargetFace.Y > 0. ? 1. : -1.) * (GCubeFaceHalf + BodyHeightCm), 0.);
		}
		else
		{
			Goal = ClampToFaceSurface(PlayerLocal, -FVector::ForwardVector, BodyHeightCm);
		}
	}
	else if (FVector::DotProduct(TargetFace, FaceNormal) > .9f)
	{
		Goal = ClampToFaceSurface(PlayerLocal, FaceNormal, BodyHeightCm);
		// Keep a comfortable monumental standoff (~48 m) on the cube face.
		const FVector ToGoal = Goal - LocalPos;
		const double Dist = ToGoal.Size();
		if (Dist < 4200.) Goal = LocalPos;
		else if (Dist > 4800.) Goal = ClampToFaceSurface(LocalPos + ToGoal.GetSafeNormal() * (Dist - 4200.), FaceNormal, BodyHeightCm);
	}
	else
	{
		// Crawl toward the shared edge facing the player's face (picking +Z or +Y if opposite face).
		FVector NextFace = TargetFace;
		if (FVector::DotProduct(TargetFace, FaceNormal) < -.9f)
		{
			NextFace = FMath::Abs(FaceNormal.Z) > .5 ? FVector(-1., 0., 0.) : FVector(0., 0., 1.);
		}
		Goal = ClampToFaceSurface(LocalPos + NextFace * 90000., FaceNormal, BodyHeightCm);
		const double PlanarEdgeDist = FVector::VectorPlaneProject(Goal - LocalPos, FaceNormal).Size();
		if (PlanarEdgeDist < 1800. || (FVector::DotProduct(LocalPos, NextFace) >= GEdgeWrapDist))
		{
			FaceNormal = NextFace;
			LocalPos = ClampToFaceSurface(LocalPos, FaceNormal, BodyHeightCm);
			for (FLegRig& Leg : Legs)
			{
				Leg.StepStart = Leg.FootLocal;
				Leg.StepTarget = ComputeDesiredFootLocal(&Leg - Legs.GetData(), LocalPos, BodyLocalQuat, FaceNormal);
				Leg.StepAlpha = 0.f;
			}
			Goal = LocalPos;
		}
	}

	if (State == EOrbitalSpiderState::Active || State == EOrbitalSpiderState::Waking)
	{
		const FVector Delta = Goal - LocalPos;
		const double Dist = Delta.Size();
		if (Dist > 20.)
		{
			const double Step = FMath::Min(Dist, Speed * double(DeltaSeconds));
			LocalPos += (Delta / Dist) * Step;
		}
	}
	LocalPos = ClampToFaceSurface(LocalPos, FaceNormal, BodyHeightCm);

	const FVector ToPlayer = (PlayerLocal - LocalPos);
	SetFaceOrientation(ToPlayer, FaceNormal, DeltaSeconds, false);
	BodyRoot->SetRelativeLocationAndRotation(LocalPos, BodyLocalQuat);
}

void AOrbitalSpiderBoss::UpdateAttacks(float DeltaSeconds, const FVector& PlayerWorld, bool bHasLOS)
{
	const auto* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AOrbitalGameMode>() : nullptr;
	if (GM && GM->IsAutomatedSmoke()) return;

	if (State == EOrbitalSpiderState::TelegraphOptic || State == EOrbitalSpiderState::TelegraphDorsal)
	{
		StateTimer -= DeltaSeconds;
		if (StateTimer <= 0.f)
		{
			const bool bDorsal = (State == EOrbitalSpiderState::TelegraphDorsal);
			FireVolley(bDorsal, PlayerWorld);
			State = EOrbitalSpiderState::Active;
			AttackCooldown = (Phase >= 2) ? 2.15f : 3.1f;
		}
		return;
	}

	if (State != EOrbitalSpiderState::Active) return;
	AttackCooldown -= DeltaSeconds;
	if (AttackCooldown <= 0.f && bHasLOS)
	{
		const bool bDorsal = (Phase >= 2) && (VolleyToggle++ % 2 == 1);
		State = bDorsal ? EOrbitalSpiderState::TelegraphDorsal : EOrbitalSpiderState::TelegraphOptic;
		StateTimer = bDorsal ? 0.72f : 0.62f;
		if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
		{
			Audio->PlaySFXAtLocation(ESanctumSFX::CubeCharge,
				bDorsal ? GetReactorWorldLocation() : GetOpticWorldLocation(), 0.92f, bDorsal ? 0.85f : 1.05f);
		}
	}
}

void AOrbitalSpiderBoss::FireVolley(bool bDorsal, const FVector& PlayerWorld)
{
	UERProjectilePoolSubsystem* Pool = UERProjectilePoolSubsystem::Get(this);
	if (!Pool) return;
	const FVector Origin = bDorsal ? GetReactorWorldLocation() : GetOpticWorldLocation();
	const FVector BaseDir = (PlayerWorld - Origin).GetSafeNormal();
	if (BaseDir.IsNearlyZero()) return;
	const FRotator BaseRot = BaseDir.Rotation();
	const FVector SpawnBase = Origin + BaseDir * 520.f;

	auto SpawnOrb = [&](const FVector& Dir, float Speed, float Radius, float Damage, const FLinearColor& Hue)
	{
		if (ASanctumProjectile* Orb = Pool->AcquireProjectile(SpawnBase, Dir.Rotation(), this))
		{
			Orb->InitProjectile(this, false, Dir * Speed, Damage, Radius, Hue, 12.f, FVector((Radius / 50.f) * 1.15f), 5.5f);
		}
	};

	if (bDorsal)
	{
		const FVector2D Pattern[5] = {{0.f, 0.f}, {-8.f, 0.f}, {8.f, 0.f}, {0.f, 6.f}, {0.f, -6.f}};
		for (const FVector2D& Off : Pattern)
		{
			const FVector Dir = (BaseRot + FRotator(Off.Y, Off.X, 0.f)).Vector();
			SpawnOrb(Dir, 2350.f, 62.f, 12.f, FLinearColor(.88f, .32f, 1.f));
		}
	}
	else
	{
		const int32 Count = (Phase >= 2) ? 5 : 3;
		const float HalfSpan = (Phase >= 2) ? 14.f : 10.f;
		for (int32 I = 0; I < Count; ++I)
		{
			const float T = (Count > 1) ? (float(I) / float(Count - 1)) : 0.5f;
			const float YawOff = FMath::Lerp(-HalfSpan, HalfSpan, T);
			const FVector Dir = (BaseRot + FRotator(0.f, YawOff, 0.f)).Vector();
			SpawnOrb(Dir, 2500.f, 56.f, 10.f, FLinearColor(1.f, .46f, .10f));
		}
	}
	++FiredVolleys;
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFXAtLocation(ESanctumSFX::CubeFire, Origin, 0.95f, FMath::FRandRange(0.92f, 1.06f));
	}
}

void AOrbitalSpiderBoss::UpdateEmissives(float DeltaSeconds)
{
	if (HitFlashTimer > 0.f) HitFlashTimer = FMath::Max(0.f, HitFlashTimer - DeltaSeconds);
	const float FlashAlpha = HitFlashTimer / 0.14f;

	FLinearColor CoreCol(.18f, .10f, .28f);
	float CoreStrength = 0.22f;
	FLinearColor TrimCol(.34f, .20f, .62f);
	float TrimStrength = 0.18f;
	float LightIntensity = 0.f;

	if (State == EOrbitalSpiderState::Waking)
	{
		const float Alpha = 1.f - FMath::Clamp(StateTimer / 1.6f, 0.f, 1.f);
		CoreCol = FMath::Lerp(CoreCol, FLinearColor(1.f, .36f, .08f), Alpha);
		CoreStrength = FMath::Lerp(0.22f, 8.f, Alpha);
		TrimCol = FMath::Lerp(TrimCol, FLinearColor(1.f, .48f, .12f), Alpha);
		TrimStrength = FMath::Lerp(0.18f, 3.8f, Alpha);
		LightIntensity = 12.f * Alpha;
	}
	else if (State == EOrbitalSpiderState::Active)
	{
		CoreCol = (Phase >= 2) ? FLinearColor(1.f, .16f, .12f) : FLinearColor(1.f, .38f, .08f);
		CoreStrength = (Phase >= 2) ? 9.f : 6.5f;
		TrimCol = (Phase >= 2) ? FLinearColor(1.f, .25f, .18f) : FLinearColor(1.f, .52f, .12f);
		TrimStrength = 3.6f;
		LightIntensity = 12.f;
	}
	else if (State == EOrbitalSpiderState::TelegraphOptic || State == EOrbitalSpiderState::TelegraphDorsal)
	{
		const float Pulse = 0.5f + 0.5f * FMath::Sin(GetWorld() ? GetWorld()->GetTimeSeconds() * 28.f : 0.f);
		CoreCol = FMath::Lerp(FLinearColor(1.f, .40f, .06f), FLinearColor(1.f, .95f, .78f), Pulse);
		CoreStrength = 12.f + 6.f * Pulse;
		TrimCol = FLinearColor(1.f, .72f, .22f);
		TrimStrength = 6.f;
		LightIntensity = 20.f;
	}
	else if (State == EOrbitalSpiderState::Dead)
	{
		CoreCol = FLinearColor(.08f, .10f, .12f);
		CoreStrength = 0.f;
		TrimCol = FLinearColor(.12f, .28f, .24f);
		TrimStrength = 0.f;
		LightIntensity = 0.f;
	}

	if (FlashAlpha > 0.f)
	{
		CoreCol = FMath::Lerp(CoreCol, FLinearColor::White, FlashAlpha);
		CoreStrength += 10.f * FlashAlpha;
	}
	const bool bChanged = !CoreCol.Equals(CachedCoreCol, 1e-3f)
		|| !FMath::IsNearlyEqual(CoreStrength, CachedCoreStrength, 1e-2f)
		|| !FMath::IsNearlyEqual(LightIntensity, CachedLightIntensity, 1e-2f);
	if (!bChanged)
	{
		return;
	}
	CachedCoreCol = CoreCol;
	CachedCoreStrength = CoreStrength;
	CachedLightIntensity = LightIntensity;

	if (CoreGlowMID)
	{
		CoreGlowMID->SetVectorParameterValue(TEXT("ColorA"), CoreCol);
		CoreGlowMID->SetVectorParameterValue(TEXT("ColorB"), CoreCol * .65f);
		CoreGlowMID->SetScalarParameterValue(TEXT("EmissiveStrength"), CoreStrength);
		CoreGlowMID->SetScalarParameterValue(TEXT("FlowSpeed"), State == EOrbitalSpiderState::Dormant ? 0.f : 0.5f);
	}
	if (TrimGlowMID)
	{
		TrimGlowMID->SetVectorParameterValue(TEXT("ColorA"), TrimCol);
		TrimGlowMID->SetVectorParameterValue(TEXT("ColorB"), TrimCol * .6f);
		TrimGlowMID->SetScalarParameterValue(TEXT("EmissiveStrength"), TrimStrength);
		TrimGlowMID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
	}
	if (OpticLight)
	{
		OpticLight->SetIntensity(LightIntensity);
		OpticLight->SetLightColor(CoreCol);
	}
}

void AOrbitalSpiderBoss::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (State == EOrbitalSpiderState::Dormant)
	{
		SetActorTickEnabled(false);
		return;
	}
	if (State == EOrbitalSpiderState::Dead)
	{
		if (CollapseAlpha < 1.f)
		{
			CollapseAlpha = FMath::Min(1.f, CollapseAlpha + DeltaSeconds * 0.75f);
			LocalPos = ClampToFaceSurface(LocalPos, FaceNormal, FMath::Lerp(BodyHeightCm, 540.f, CollapseAlpha));
			BodyRoot->SetRelativeLocationAndRotation(LocalPos, BodyLocalQuat);
			UpdateLegs(DeltaSeconds, false);
		}
		UpdateEmissives(DeltaSeconds);
		if (CollapseAlpha >= 1.f && HitFlashTimer <= 0.f)
		{
			SetActorTickEnabled(false);
		}
		return;
	}

	AOrbitalOrbitPivot* Host = Pivot.Get();
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Host || !Player) return;

	const FVector PlayerWorld = Player->GetActorLocation();
	const FVector PlayerLocal = Host->GetActorTransform().InverseTransformPositionNoScale(PlayerWorld);

	if (State == EOrbitalSpiderState::Waking)
	{
		StateTimer -= DeltaSeconds;
		UpdateMovement(DeltaSeconds, PlayerLocal);
		UpdateLegs(DeltaSeconds, false);
		UpdateEmissives(DeltaSeconds);
		if (StateTimer <= 0.f)
		{
			State = EOrbitalSpiderState::Active;
		}
		return;
	}

	UpdateMovement(DeltaSeconds, PlayerLocal);
	UpdateLegs(DeltaSeconds, false);
	const FVector PlayerAim = PlayerWorld + Player->GetActorUpVector() * 45.;
	bool bHasLOS = false;
	// 仅在攻击冷却接近结束时执行 650m 视线射线，避免冷却期每帧空跑长距离射线。
	if (State == EOrbitalSpiderState::Active && AttackCooldown <= DeltaSeconds + 0.1f)
	{
		const FVector OpticPos = GetOpticWorldLocation();
		if (FVector::DistSquared(PlayerWorld, OpticPos) < FMath::Square(65000.f))
		{
			FCollisionQueryParams LOSParams(SCENE_QUERY_STAT(SpiderLOS), false, this);
			LOSParams.AddIgnoredActor(Player);
			if (UWorld* World = GetWorld())
			{
				bHasLOS = !World->LineTraceTestByChannel(OpticPos, PlayerAim, ECC_Visibility, LOSParams);
			}
		}
	}
	UpdateAttacks(DeltaSeconds, PlayerAim, bHasLOS);
	UpdateEmissives(DeltaSeconds);
}

void AOrbitalSpiderBoss::ApplyDamageInternal(float Amount, bool bCrit, const FVector& HitWorldLoc)
{
	if (State == EOrbitalSpiderState::Dormant || State == EOrbitalSpiderState::Dead || Amount <= 0.f) return;

	const float FinalDmg = bCrit ? (Amount * 2.f) : Amount;
	HP = FMath::Max(0.f, HP - FinalDmg);
	HitFlashTimer = 0.14f;
	if (Phase == 1 && HP <= MaxHP * 0.55f)
	{
		Phase = 2;
		AttackCooldown = FMath::Min(AttackCooldown, 0.8f);
	}
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::HitMarker, bCrit ? 0.95f : 0.72f);
	}
	if (AOrbitalGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AOrbitalGameMode>() : nullptr)
	{
		GM->NotifyHitFeedback();
	}

	if (HP <= 0.f)
	{
		State = EOrbitalSpiderState::Dead;
		CollapseAlpha = 0.f;
		if (BodyHitSphere) BodyHitSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		UpdateEmissives(0.f);
		if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
		{
			Audio->PlaySFXAtLocation(ESanctumSFX::CubeShatter, HitWorldLoc, 1.f, 0.65f);
			Audio->PlaySFX2D(ESanctumSFX::DoorUnlock, 1.f);
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary Spider Boss defeated"));
		OnDefeated.ExecuteIfBound();
	}
}

float AOrbitalSpiderBoss::TakeDamage(
	float DamageAmount,
	const FDamageEvent& DamageEvent,
	AController* EventInstigator,
	AActor* DamageCauser)
{
	if (State == EOrbitalSpiderState::Dormant || State == EOrbitalSpiderState::Dead || DamageAmount <= 0.f) return 0.f;
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	ApplyDamageInternal(DamageAmount, false, GetBodyWorldLocation());
	return FMath::Max(Applied, DamageAmount);
}

bool AOrbitalSpiderBoss::TryHitInRestFrame(
	const FTransform& PrevPivotT,
	const FTransform& CurrPivotT,
	const FVector& Start,
	const FVector& End,
	float Radius,
	float Damage,
	AActor* ShooterActor,
	AActor* ProjectileActor,
	float MaxFraction)
{
	if (!BodyRoot || State == EOrbitalSpiderState::Dormant || State == EOrbitalSpiderState::Dead || Damage <= 0.f) return false;
	const FVector RelStart = PrevPivotT.Equals(CurrPivotT, 1e-4f)
		? Start
		: CurrPivotT.TransformPosition(PrevPivotT.InverseTransformPosition(Start));
	const FTransform BodyT = BodyRoot->GetComponentTransform();

	struct FHitZone { FVector LocalCenter; float HitRadius; bool bCrit; };
	const FHitZone Zones[4] = {
		{ GOpticOffsetLocal,    520.f,  true  },
		{ GReactorOffsetLocal,  560.f,  true  },
		{ FVector::ZeroVector, 1050.f,  false },
		{ GAbdomenOffsetLocal, 1150.f,  false }
	};

	bool bHitAny = false;
	bool bCrit = false;
	float BestFrac = MaxFraction + 1e-4f;
	FVector BestPt = End;
	for (const FHitZone& Z : Zones)
	{
		const FVector Center = BodyT.TransformPosition(Z.LocalCenter);
		float Frac = 0.f;
		const double DistSq = SpiderSegmentPointDistSq(RelStart, End, Center, MaxFraction, Frac);
		if (DistSq > FMath::Square(Z.HitRadius + Radius)) continue;
		// Exposed glowing weak points take precedence whenever the shot intersects them cleanly.
		const bool bPrefer = !bHitAny
			|| (Z.bCrit && !bCrit)
			|| (Z.bCrit == bCrit && Frac < BestFrac);
		if (bPrefer)
		{
			bHitAny = true;
			bCrit = Z.bCrit;
			BestFrac = Frac;
			BestPt = FMath::Lerp(RelStart, End, Frac);
		}
	}
	if (!bHitAny) return false;
	// 墙体遮挡校验：防止在圣匣背面或隔着玄武岩外壳穿墙命中静系弱点。
	if (UWorld* World = GetWorld())
	{
		FCollisionQueryParams OcclParams(SCENE_QUERY_STAT(SpiderRestHitLOS), false, this);
		if (ShooterActor) OcclParams.AddIgnoredActor(ShooterActor);
		if (ProjectileActor) OcclParams.AddIgnoredActor(ProjectileActor);
		if (World->LineTraceTestByChannel(RelStart, BestPt, ER_TRACE_BATTLELOS, OcclParams))
		{
			return false;
		}
		if (auto* VFX = World->GetSubsystem<UERCombatVFX>())
		{
			VFX->Impact(BestPt, RelStart - End, End - RelStart, GetAttachParentActor());
		}
	}
	ApplyDamageInternal(Damage, bCrit, BestPt);
	return true;
}
