#include "Orbital/OrbitalGravityZone.h"
#include "Orbital/OrbitalGravitySubsystem.h"
#include "Components/BoxComponent.h"
#include "Engine/CollisionProfile.h"

AOrbitalGravityZone::AOrbitalGravityZone()
{
	PrimaryActorTick.bCanEverTick = false;

	VolumeBox = CreateDefaultSubobject<UBoxComponent>(TEXT("VolumeBox"));
	VolumeBox->SetMobility(EComponentMobility::Movable);
	RootComponent = VolumeBox;
	VolumeBox->InitBoxExtent(BoxExtent);
	VolumeBox->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	VolumeBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	VolumeBox->SetGenerateOverlapEvents(false);
	VolumeBox->SetCanEverAffectNavigation(false);
}

void AOrbitalGravityZone::BeginPlay()
{
	Super::BeginPlay();
	RegisterWithSubsystem();
}

void AOrbitalGravityZone::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UOrbitalGravitySubsystem* Sub = UOrbitalGravitySubsystem::Get(this))
	{
		Sub->UnregisterZone(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AOrbitalGravityZone::RegisterWithSubsystem()
{
	if (UOrbitalGravitySubsystem* Sub = UOrbitalGravitySubsystem::Get(this))
	{
		Sub->RegisterZone(this);
	}
}

void AOrbitalGravityZone::ConfigureZone(
	const FVector& InExtent,
	const FVector& InLocalGravityDir,
	float InGravityScale,
	int32 InPriority,
	const FString& InLabel,
	const FLinearColor& InAccent)
{
	Shape = EOrbitalGravityShape::DirectionalBox;
	BoxExtent = InExtent;
	LocalGravityDir = InLocalGravityDir.GetSafeNormal();
	if (LocalGravityDir.IsNearlyZero())
	{
		LocalGravityDir = FVector(0.f, 0.f, -1.f);
	}
	GravityScale = FMath::Max(0.1f, InGravityScale);
	Priority = InPriority;
	ZoneLabel = InLabel;
	AccentColor = InAccent;

	if (VolumeBox)
	{
		VolumeBox->SetBoxExtent(BoxExtent, false);
	}
	if (HasActorBegunPlay())
	{
		RegisterWithSubsystem();
	}
}

void AOrbitalGravityZone::ConfigureSphereZone(
	float InSurfaceRadius,
	float InOuterRadius,
	float InGravityScale,
	int32 InPriority,
	const FString& InLabel,
	const FLinearColor& InAccent,
	bool bInInvertRadial)
{
	Shape = EOrbitalGravityShape::SphericalPoint;
	SurfaceRadius = FMath::Max(100.f, InSurfaceRadius);
	OuterRadius = FMath::Max(SurfaceRadius + 100.f, InOuterRadius);
	bInvertRadial = bInInvertRadial;
	GravityScale = FMath::Max(0.1f, InGravityScale);
	Priority = InPriority;
	ZoneLabel = InLabel;
	AccentColor = InAccent;

	if (VolumeBox)
	{
		VolumeBox->SetBoxExtent(FVector(OuterRadius), false);
	}
	if (HasActorBegunPlay())
	{
		RegisterWithSubsystem();
	}
}

void AOrbitalGravityZone::ConfigureRingZone(
	float InInnerRadius,
	float InOuterRadius,
	float InHalfWidth,
	float InGravityScale,
	int32 InPriority,
	const FString& InLabel,
	const FLinearColor& InAccent,
	bool bInInvertRadial)
{
	Shape = EOrbitalGravityShape::CentrifugalRing;
	RingInnerRadius = FMath::Max(50.f, InInnerRadius);
	RingOuterRadius = FMath::Max(RingInnerRadius + 50.f, InOuterRadius);
	RingHalfWidth = FMath::Max(50.f, InHalfWidth);
	bInvertRadial = bInInvertRadial;
	GravityScale = FMath::Max(0.1f, InGravityScale);
	Priority = InPriority;
	ZoneLabel = InLabel;
	AccentColor = InAccent;

	if (VolumeBox)
	{
		VolumeBox->SetBoxExtent(FVector(RingHalfWidth, RingOuterRadius, RingOuterRadius), false);
	}
	if (HasActorBegunPlay())
	{
		RegisterWithSubsystem();
	}
}

bool AOrbitalGravityZone::SampleGravityAtPoint(const FVector& WorldPoint, FOrbitalGravitySample& OutSample) const
{
	OutSample = FOrbitalGravitySample();

	switch (Shape)
	{
	case EOrbitalGravityShape::DirectionalBox:
	{
		const FVector Local = GetActorTransform().InverseTransformPositionNoScale(WorldPoint);
		if (FMath::Abs(Local.X) > BoxExtent.X
			|| FMath::Abs(Local.Y) > BoxExtent.Y
			|| FMath::Abs(Local.Z) > BoxExtent.Z)
		{
			return false;
		}
		OutSample.bHasGravity = true;
		OutSample.GravityDir = GetWorldGravityDirection();
		OutSample.GravityScale = GravityScale;
		OutSample.SurfaceAltitude = FMath::Max(0.f, Local.Z + BoxExtent.Z);
		OutSample.Priority = Priority;
		OutSample.Shape = Shape;
		OutSample.SourceZone = const_cast<AOrbitalGravityZone*>(this);
		return true;
	}
	case EOrbitalGravityShape::SphericalPoint:
	{
		const FVector ToCenter = GetActorLocation() - WorldPoint;
		const double DistSq = ToCenter.SizeSquared();
		const double OuterR = double(OuterRadius);
		if (DistSq > OuterR * OuterR || DistSq < 100.0)
		{
			return false;
		}
		const float Dist = float(FMath::Sqrt(DistSq));
		const FVector RadialDir = (bInvertRadial ? -ToCenter : ToCenter) / Dist;
		const FVector WorldOut = -ToCenter / Dist;
		const float Ground = GetSurfaceRadiusAt(GetActorQuat().UnrotateVector(WorldOut));
		float EffectiveScale = GravityScale;
		if (Terrain.HasRift())
		{
			// Retain an inward bias on the core and enough jetpack range to climb back out.
			EffectiveScale *= FMath::Lerp(.12f, 1.f, FMath::SmoothStep(.24f, .92f, Dist / SurfaceRadius));
		}
		if (Dist > Ground)
		{
			const float Alpha = FMath::Clamp(
				(OuterRadius - Dist) / FMath::Max(1.f, OuterRadius - Ground), 0.f, 1.f);
			EffectiveScale = GravityScale * FMath::Lerp(0.30f, 1.0f, FMath::Pow(Alpha, 0.75f));
		}

		OutSample.bHasGravity = true;
		OutSample.GravityDir = RadialDir;
		OutSample.GravityScale = EffectiveScale;
		OutSample.SurfaceAltitude = FMath::Max(0.f, Dist - Ground);
		OutSample.Priority = Priority;
		OutSample.Shape = Shape;
		OutSample.SourceZone = const_cast<AOrbitalGravityZone*>(this);
		return true;
	}
	case EOrbitalGravityShape::CentrifugalRing:
	{
		const FVector Local = GetActorTransform().InverseTransformPositionNoScale(WorldPoint);
		if (FMath::Abs(Local.X) > RingHalfWidth)
		{
			return false;
		}
		const double RadialSq = Local.Y * Local.Y + Local.Z * Local.Z;
		const double MinR = FMath::Max(10.0, double(RingInnerRadius));
		const double MaxR = double(RingOuterRadius);
		if (RadialSq < MinR * MinR || RadialSq > MaxR * MaxR)
		{
			return false;
		}
		const float RadialDist = float(FMath::Sqrt(RadialSq));
		FVector LocalDir = FVector(0.f, Local.Y, Local.Z) / RadialDist;
		if (bInvertRadial)
		{
			LocalDir = -LocalDir;
		}

		OutSample.bHasGravity = true;
		OutSample.GravityDir = GetActorQuat().RotateVector(LocalDir);
		OutSample.GravityScale = GravityScale;
		OutSample.SurfaceAltitude = FMath::Max(0.f, RingOuterRadius - RadialDist);
		OutSample.Priority = Priority;
		OutSample.Shape = Shape;
		OutSample.SourceZone = const_cast<AOrbitalGravityZone*>(this);
		return true;
	}
	default:
		return false;
	}
}

bool AOrbitalGravityZone::ContainsWorldPoint(const FVector& WorldPoint) const
{
	FOrbitalGravitySample Sample;
	return SampleGravityAtPoint(WorldPoint, Sample);
}

FVector AOrbitalGravityZone::GetWorldGravityDirection() const
{
	return GetActorQuat().RotateVector(LocalGravityDir).GetSafeNormal();
}
