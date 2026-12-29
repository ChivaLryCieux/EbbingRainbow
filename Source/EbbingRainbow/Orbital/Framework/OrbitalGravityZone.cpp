#include "Orbital/Framework/OrbitalGravityZone.h"
#include "Orbital/Framework/OrbitalGravitySubsystem.h"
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
	bOctagonalCabin = false;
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
	DustStrengthG = 0.f;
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

void AOrbitalGravityZone::ConfigureDustRing(
	const FVector& LocalNormal,
	float InnerCm,
	float OuterCm,
	float StrengthG,
	float HalfThicknessCm,
	float GravityReachCm)
{
	DustNormal = LocalNormal.GetSafeNormal();
	DustInner = FMath::Max(SurfaceRadius, InnerCm);
	DustOuter = OuterCm;
	DustHalfThickness = FMath::Max(1.f, HalfThicknessCm);
	DustGravityReach = FMath::Max(1.f, GravityReachCm);
	DustStrengthG = DustOuter > DustInner && !DustNormal.IsNearlyZero() ? StrengthG : 0.f;
}

void AOrbitalGravityZone::SetSurfaceOffsetProvider(TFunction<float(const FVector&)> InProvider, bool bInHasInteriorRift)
{
	SurfaceOffsetProvider = MoveTemp(InProvider);
	bHasInteriorRift = bInHasInteriorRift;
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

void AOrbitalGravityZone::ConfigureCubeSurfaceZone(
	float InInnerHalf,
	float InSurfaceHalf,
	float InOuterHalf,
	float InTrenchHalf,
	float InGravityScale,
	int32 InPriority,
	const FString& InLabel,
	const FLinearColor& InAccent,
	float InFalloffStartHalf)
{
	Shape = EOrbitalGravityShape::CubeSurface;
	CubeInnerHalf = FMath::Max(100.f, InInnerHalf);
	CubeSurfaceHalf = FMath::Max(CubeInnerHalf, InSurfaceHalf);
	CubeOuterHalf = FMath::Max(CubeSurfaceHalf + 100.f, InOuterHalf);
	CubeFalloffStartHalf = (InFalloffStartHalf >= 0.f)
		? FMath::Clamp(InFalloffStartHalf, CubeSurfaceHalf, CubeOuterHalf - 100.f)
		: FMath::Lerp(CubeSurfaceHalf, CubeOuterHalf, 0.35f);
	CubeTrenchHalf = FMath::Max(0.f, InTrenchHalf);
	GravityScale = FMath::Max(0.1f, InGravityScale);
	Priority = InPriority;
	ZoneLabel = InLabel;
	AccentColor = InAccent;

	if (VolumeBox)
	{
		VolumeBox->SetBoxExtent(FVector(CubeOuterHalf), false);
	}
	if (HasActorBegunPlay())
	{
		RegisterWithSubsystem();
	}
}

float AOrbitalGravityZone::GetExitHysteresisMargin() const
{
	switch (Shape)
	{
	case EOrbitalGravityShape::SphericalPoint:
		return 350.f;
	case EOrbitalGravityShape::CentrifugalRing:
	case EOrbitalGravityShape::CubeSurface:
		return 250.f;
	case EOrbitalGravityShape::DirectionalBox:
	default:
		return 150.f;
	}
}

double AOrbitalGravityZone::GetBoundingSphereRadiusSquared() const
{
	// Conservative 1 cm padding per axis. Hysteresis is sampled separately on the preferred zone.
	constexpr double Pad = 1.;
	switch (Shape)
	{
	case EOrbitalGravityShape::DirectionalBox:
		return (BoxExtent + FVector(Pad)).SizeSquared();
	case EOrbitalGravityShape::SphericalPoint:
	{
		double MaxRadiusSq = FMath::Square(OuterRadius + Pad);
		if (DustStrengthG > 0.f)
		{
			const double Half = double(DustHalfThickness);
			const double Reach = double(DustGravityReach);
			const double DustRadiusSq = FMath::Square(DustOuter + 4. * Half + Pad) + FMath::Square(Half + Reach + Pad);
			MaxRadiusSq = FMath::Max(MaxRadiusSq, DustRadiusSq);
		}
		return MaxRadiusSq;
	}
	case EOrbitalGravityShape::CentrifugalRing:
		return FMath::Square(RingOuterRadius + Pad) + FMath::Square(RingHalfWidth + Pad);
	case EOrbitalGravityShape::CubeSurface:
		return 3. * FMath::Square(CubeOuterHalf + Pad);
	default:
		return 0.f;
	}
}

bool AOrbitalGravityZone::SampleGravityAtPoint(const FVector& WorldPoint, FOrbitalGravitySample& OutSample, float BoundaryMargin) const
{
	OutSample = FOrbitalGravitySample();
	const float Margin = FMath::Max(0.f, BoundaryMargin);

	switch (Shape)
	{
	case EOrbitalGravityShape::DirectionalBox:
	{
		const FVector Local = GetActorTransform().InverseTransformPositionNoScale(WorldPoint);
		const double OverX = FMath::Abs(Local.X) - BoxExtent.X;
		const double OverY = FMath::Abs(Local.Y) - BoxExtent.Y;
		const double OverZ = FMath::Abs(Local.Z) - BoxExtent.Z;
		double MaxOver = FMath::Max3(OverX, OverY, OverZ);
		double Altitude = Local.Z + BoxExtent.Z;
		if (bOctagonalCabin)
		{
			MaxOver = FMath::Max(MaxOver, (FMath::Abs(Local.Y) + FMath::Abs(Local.Z)) * UE_DOUBLE_INV_SQRT_2 - BoxExtent.Y);
			if (MaxOver > 0.) return false; // No residual pull beyond the hatch.
			Altitude = TNumericLimits<double>::Max();
			constexpr double D = UE_DOUBLE_INV_SQRT_2;
			static const FVector CabinNormals[] = {
				{0, 1, 0}, {0, D, D}, {0, 0, 1}, {0, -D, D},
				{0, -1, 0}, {0, -D, -D}, {0, 0, -1}, {0, D, -D}
			};
			for (const FVector& N : CabinNormals)
			{
				const double Den = N | LocalGravityDir;
				if (Den > 1.e-6) Altitude = FMath::Min(Altitude, (BoxExtent.Y - (N | Local)) / Den);
			}
			if (Altitude == TNumericLimits<double>::Max())
			{
				Altitude = FMath::Max(0., BoxExtent.Y);
			}
		}
		if (MaxOver > double(Margin))
		{
			return false;
		}
		float EffectiveScale = GravityScale;
		if (MaxOver > 0.0 && Margin > KINDA_SMALL_NUMBER)
		{
			EffectiveScale = GravityScale * FMath::Clamp(1.f - float(MaxOver) / Margin, 0.02f, 1.f);
		}
		OutSample.bHasGravity = true;
		OutSample.bKeepSixDof = bKeepSixDofOnFoot;
		OutSample.GravityDir = GetWorldGravityDirection();
		OutSample.GravityScale = EffectiveScale;
		OutSample.SurfaceAltitude = FMath::Max(0., Altitude);
		OutSample.Priority = Priority;
		OutSample.Shape = Shape;
		OutSample.SourceZone = const_cast<AOrbitalGravityZone*>(this);
		return true;
	}
	case EOrbitalGravityShape::SphericalPoint:
	{
		const FVector ToCenter = GetActorLocation() - WorldPoint;
		const double DistSq = ToCenter.SizeSquared();
		const double EffOuterR = double(OuterRadius) + double(Margin);
		const bool bOutsideSphere = DistSq > EffOuterR * EffOuterR;
		const double Half = double(DustHalfThickness);
		const double Reach = double(DustGravityReach);
		const double HalfDepth = Half + Reach;
		const double RimBlend = 4. * Half;
		if (DistSq < 100.0 || (bOutsideSphere && (DustStrengthG <= 0.f
			|| DistSq > FMath::Square(DustOuter + RimBlend) + FMath::Square(HalfDepth))))
		{
			return false;
		}
		double Weight = 0.;
		double DeckAltitude = 0.;
		FVector DeckDown = FVector::ZeroVector;
		if (DustStrengthG > 0.f && DistSq > FMath::Square(DustInner - RimBlend))
		{
			const FVector Normal = GetActorQuat().RotateVector(DustNormal);
			const double Height = -FVector::DotProduct(ToCenter, Normal);
			if (FMath::Abs(Height) < HalfDepth)
			{
				const double R = FMath::Sqrt(FMath::Max(0., DistSq - Height * Height));
				const double OverRim = FMath::Max(DustInner - R, R - DustOuter);
				DeckAltitude = FMath::Max(0., FMath::Abs(Height) - Half);
				DeckDown = Height >= 0. ? -Normal : Normal;
				// Keep the entire deck and a normal jump aligned to the walking surface.
				// Blend back to the planet only beyond the lip or well above the deck.
				Weight = (1. - FMath::SmoothStep(.5 * Half, RimBlend, OverRim))
					* (1. - FMath::SmoothStep(Reach * .70, Reach, DeckAltitude));
			}
		}
		if (bOutsideSphere && Weight <= 0.) return false;

		// Both sides are co-rotating, walkable ground even outside the atmospheric radius.
		// Avoid a terrain lookup and any inward slide on the inner part of the ring.
		if (Weight >= 1. || bOutsideSphere)
		{
			const float RingScale = float(Weight * DustStrengthG);
			if (RingScale <= 0.f)
			{
				return false;
			}
			OutSample.bHasGravity = true;
			OutSample.bKeepSixDof = bKeepSixDofOnFoot;
			OutSample.GravityDir = DeckDown;
			OutSample.GravityScale = RingScale;
			OutSample.SurfaceAltitude = float(DeckAltitude);
			OutSample.Priority = Priority;
			OutSample.Shape = Shape;
			OutSample.SourceZone = const_cast<AOrbitalGravityZone*>(this);
			return true;
		}

		const float Dist = float(FMath::Sqrt(DistSq));
		const FVector RadialDir = (bInvertRadial ? -ToCenter : ToCenter) / Dist;
		const FVector WorldOut = -ToCenter / Dist;
		const float Ground = GetSurfaceRadiusAt(GetActorQuat().UnrotateVector(WorldOut));
		float EffectiveScale = GravityScale;
		if (bHasInteriorRift)
		{
			// Retain an inward bias on the core and enough jetpack range to climb back out.
			EffectiveScale *= FMath::Lerp(.12f, 1.f, FMath::SmoothStep(.24f, .92f, Dist / SurfaceRadius));
		}
		if (Dist > Ground)
		{
			if (Dist <= OuterRadius)
			{
				const float Alpha = FMath::Clamp(
					(OuterRadius - Dist) / FMath::Max(1.f, OuterRadius - Ground), 0.f, 1.f);
				const float EdgeFade = FMath::SmoothStep(0.0f, 0.15f, Alpha);
				const float CoreCurve = FMath::Lerp(0.20f, 1.0f, FMath::Pow(Alpha, 0.75f));
				EffectiveScale = GravityScale * FMath::Lerp(0.02f, 1.0f, EdgeFade * CoreCurve);
			}
			else
			{
				const float HystAlpha = FMath::Clamp(
					(float(EffOuterR) - Dist) / FMath::Max(1.f, Margin), 0.f, 1.f);
				EffectiveScale = GravityScale * 0.02f * HystAlpha;
			}
		}

		OutSample.bHasGravity = true;
		OutSample.bKeepSixDof = bKeepSixDofOnFoot;
		OutSample.GravityDir = RadialDir;
		OutSample.GravityScale = EffectiveScale;
		OutSample.SurfaceAltitude = FMath::Max(0.f, Dist - Ground);
		if (Weight > 0.)
		{
			const FVector Combined = FMath::Lerp(RadialDir * EffectiveScale, DeckDown * DustStrengthG, Weight);
			OutSample.GravityScale = float(Combined.Size());
			OutSample.GravityDir = Combined.GetSafeNormal(UE_SMALL_NUMBER, RadialDir);
			OutSample.SurfaceAltitude = FMath::Lerp(OutSample.SurfaceAltitude, float(DeckAltitude), float(Weight));
		}
		if (OutSample.GravityScale <= 0.f)
		{
			OutSample = FOrbitalGravitySample();
			return false;
		}
		OutSample.Priority = Priority;
		OutSample.Shape = Shape;
		OutSample.SourceZone = const_cast<AOrbitalGravityZone*>(this);
		return true;
	}
	case EOrbitalGravityShape::CentrifugalRing:
	{
		const FVector Local = GetActorTransform().InverseTransformPositionNoScale(WorldPoint);
		const double OverX = FMath::Abs(Local.X) - double(RingHalfWidth);
		if (OverX > double(Margin))
		{
			return false;
		}
		const double RadialSq = Local.Y * Local.Y + Local.Z * Local.Z;
		const double MinR = FMath::Max(10.0, double(RingInnerRadius) - double(Margin));
		const double MaxR = double(RingOuterRadius) + double(Margin);
		if (RadialSq < MinR * MinR || RadialSq > MaxR * MaxR)
		{
			return false;
		}
		const float RadialDist = float(FMath::Sqrt(RadialSq));
		const float OverInner = RingInnerRadius - RadialDist;
		const float OverOuter = RadialDist - RingOuterRadius;
		const float MaxOver = FMath::Max3(float(OverX), OverInner, OverOuter);

		float EffectiveScale = GravityScale;
		const float RampBand = FMath::Min(FMath::Max(100.f, RingOuterRadius - RingInnerRadius) * 0.18f, 2500.f);
		if (MaxOver <= 0.f)
		{
			const float InnerFade = FMath::SmoothStep(0.f, RampBand, RadialDist - RingInnerRadius);
			EffectiveScale = GravityScale * FMath::Lerp(0.15f, 1.0f, InnerFade);
		}
		else
		{
			EffectiveScale = GravityScale * FMath::Lerp(0.15f, 0.02f, FMath::Clamp(MaxOver / FMath::Max(1.f, Margin), 0.f, 1.f));
		}

		FVector LocalDir = FVector(0.f, Local.Y, Local.Z) / RadialDist;
		if (bInvertRadial)
		{
			LocalDir = -LocalDir;
		}

		OutSample.bHasGravity = true;
		OutSample.bKeepSixDof = bKeepSixDofOnFoot;
		OutSample.GravityDir = GetActorQuat().RotateVector(LocalDir);
		OutSample.GravityScale = EffectiveScale;
		OutSample.SurfaceAltitude = FMath::Max(0.f, RingOuterRadius - RadialDist);
		OutSample.Priority = Priority;
		OutSample.Shape = Shape;
		OutSample.SourceZone = const_cast<AOrbitalGravityZone*>(this);
		return true;
	}
	case EOrbitalGravityShape::CubeSurface:
	{
		const FVector Local = GetActorTransform().InverseTransformPositionNoScale(WorldPoint);
		const double Ax = FMath::Abs(Local.X);
		const double Ay = FMath::Abs(Local.Y);
		const double Az = FMath::Abs(Local.Z);
		const double MaxAxis = FMath::Max3(Ax, Ay, Az);
		if (MaxAxis < double(CubeInnerHalf) || MaxAxis > double(CubeOuterHalf) + double(Margin))
		{
			return false;
		}
		const double HorizMax = FMath::Max(Ax, Ay);
		bool bUseTrenchLipFloor = false;
		double TrenchLipAltitude = -1.0;
		// Keep the open equatorial trench mouth weightless outside the floor deck gravity slabs,
		// except for a tight convex 90-degree corner wrap right around the lower floor lip so walking
		// between the lower outer facade and the corridor floor wraps smoothly instead of dropping into 0G.
		if (CubeTrenchHalf > 0.f && Az <= double(CubeTrenchHalf) && HorizMax >= double(CubeInnerHalf))
		{
			constexpr double LipWrapOutward = 220.;
			constexpr double LipWrapUpward = 350.;
			const double Outward = HorizMax - double(CubeSurfaceHalf);
			const double AboveFloor = Local.Z + double(CubeTrenchHalf);
			if (Outward > 0. && Outward <= LipWrapOutward && AboveFloor >= 0. && AboveFloor <= LipWrapUpward)
			{
				bUseTrenchLipFloor = (AboveFloor > Outward);
				TrenchLipAltitude = bUseTrenchLipFloor ? AboveFloor : Outward;
			}
			else
			{
				return false;
			}
		}
		FVector LocalDir;
		if (bUseTrenchLipFloor)
		{
			LocalDir = FVector(0., 0., -1.);
		}
		else if (Az >= Ax && Az >= Ay)
		{
			LocalDir = FVector(0., 0., Local.Z >= 0. ? -1. : 1.);
		}
		else if (Ax >= Ay)
		{
			LocalDir = FVector(Local.X >= 0. ? -1. : 1., 0., 0.);
		}
		else
		{
			LocalDir = FVector(0., Local.Y >= 0. ? -1. : 1., 0.);
		}
		float EffectiveScale = GravityScale;
		const float FalloffStart = FMath::Clamp(CubeFalloffStartHalf, CubeSurfaceHalf, CubeOuterHalf);
		if (MaxAxis > double(FalloffStart))
		{
			if (MaxAxis >= double(CubeOuterHalf))
			{
				// Gravity has already reached zero smoothly at CubeOuterHalf; exit cleanly to Zero-G
				// instead of reporting bHasGravity=true with GravityScale=0 (which traps pawns in MOVE_Falling).
				return false;
			}
			else
			{
				const float Span = FMath::Max(1.f, CubeOuterHalf - FalloffStart);
				const float T = FMath::Clamp(float(MaxAxis - double(FalloffStart)) / Span, 0.f, 1.f);
				EffectiveScale = GravityScale * (1.f - FMath::SmoothStep(0.f, 1.f, T));
			}
		}
		if (EffectiveScale <= 0.f)
		{
			return false;
		}
		OutSample.bHasGravity = true;
		OutSample.bKeepSixDof = bKeepSixDofOnFoot;
		OutSample.GravityDir = GetActorQuat().RotateVector(LocalDir).GetSafeNormal();
		OutSample.GravityScale = EffectiveScale;
		OutSample.SurfaceAltitude = (TrenchLipAltitude >= 0.0)
			? float(TrenchLipAltitude)
			: FMath::Max(0.f, float(MaxAxis - double(CubeSurfaceHalf)));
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
