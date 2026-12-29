#include "Orbital/Framework/OrbitalKinematics.h"
#include "Orbital/Framework/OrbitalDetailGrid.h"
#include "Components/SceneComponent.h"

namespace
{
	FQuat BuildOrbitPlaneQuat(float AscendingNodeDeg, float InclinationDeg, float ArgPeriapsisDeg)
	{
		const FQuat QNode(FVector::UpVector, FMath::DegreesToRadians(AscendingNodeDeg));
		const FQuat QInc(FVector::ForwardVector, FMath::DegreesToRadians(InclinationDeg));
		const FQuat QArg(FVector::UpVector, FMath::DegreesToRadians(ArgPeriapsisDeg));
		return (QNode * QInc * QArg).GetNormalized();
	}
}

void FOrbitalKeplerOrbit::EvaluatePositionAndVelocity(
	double SimTimeSeconds,
	const FVector& StarCenter,
	FVector& OutPosition,
	FVector& OutVelocity,
	double* OutTangentRate) const
{
	const double Period = FMath::Max(10.0, double(OrbitalPeriodSeconds));
	const double A = FMath::Max(10000.0, SemiMajorAxis);
	const double E = FMath::Clamp(double(Eccentricity), 0.0, 0.45);
	const double MeanMotion = UE_DOUBLE_TWO_PI / Period;

	const double M = FMath::DegreesToRadians(double(InitialMeanAnomalyDeg)) + MeanMotion * FMath::Fmod(SimTimeSeconds, Period);
	// 4 Newton-Raphson iterations solve Kepler's equation M = E - e*sin(E) to machine precision for e < 0.45.
	double EccAnom = M + E * FMath::Sin(M);
	for (int32 Iter = 0; Iter < 4; ++Iter)
	{
		const double SinE = FMath::Sin(EccAnom);
		const double CosE = FMath::Cos(EccAnom);
		const double Err = EccAnom - E * SinE - M;
		const double Deriv = FMath::Max(0.1, 1.0 - E * CosE);
		EccAnom -= Err / Deriv;
	}

	const double CosE = FMath::Cos(EccAnom);
	const double SinE = FMath::Sin(EccAnom);
	const double SqrtOneMinusE2 = FMath::Sqrt(FMath::Max(0.01, 1.0 - E * E));

	const double LocalX = A * (CosE - E);
	const double LocalY = A * SqrtOneMinusE2 * SinE;

	const double EDot = MeanMotion / FMath::Max(0.1, 1.0 - E * CosE);
	// Angular speed of the *velocity* tangent in the orbital plane, not the true anomaly.
	if (OutTangentRate)
	{
		*OutTangentRate = SqrtOneMinusE2 * EDot / (1.0 - FMath::Square(E * CosE));
	}
	const double LocalVX = -A * SinE * EDot;
	const double LocalVY = A * SqrtOneMinusE2 * CosE * EDot;

	const FQuat OrbitQ = BuildOrbitPlaneQuat(AscendingNodeDeg, InclinationDeg, ArgPeriapsisDeg);
	OutPosition = StarCenter + OrbitQ.RotateVector(FVector(LocalX, LocalY, 0.0));
	OutVelocity = OrbitQ.RotateVector(FVector(LocalVX, LocalVY, 0.0));
}

FTransform FOrbitalKeplerOrbit::EvaluateTransform(double SimTimeSeconds, const FVector& StarCenter,
	FVector* OutVelocity, FVector* OutAngularVelocity) const
{
	FVector Pos = FVector::ZeroVector;
	FVector Vel = FVector::ZeroVector;
	double TangentRate = 0.0;
	EvaluatePositionAndVelocity(SimTimeSeconds, StarCenter, Pos, Vel, &TangentRate);
	if (OutVelocity) *OutVelocity = Vel;

	const FQuat OrbitQ = BuildOrbitPlaneQuat(AscendingNodeDeg, InclinationDeg, ArgPeriapsisDeg);
	FQuat BaseRot = FQuat::Identity;

	if (bRadialAttitude)
	{
		// +X always points radially away from the star; keep only Roll offset around the radial axis.
		const FVector Radial = (Pos - StarCenter).GetSafeNormal();
		const FVector OrbitUp = OrbitQ.GetAxisZ().GetSafeNormal();
		if (!Radial.IsNearlyZero())
		{
			BaseRot = FRotationMatrix::MakeFromXZ(Radial, OrbitUp).ToQuat();
		}
		BaseRot = (BaseRot * FRotator(0.f, 0.f, AttitudeOffset.Roll).Quaternion()).GetNormalized();
	}
	else if (bProgradeAttitude)
	{
		const FVector Tangent = Vel.GetSafeNormal();
		const FVector OrbitUp = OrbitQ.GetAxisZ().GetSafeNormal();
		if (!Tangent.IsNearlyZero())
		{
			BaseRot = FRotationMatrix::MakeFromXZ(Tangent, OrbitUp).ToQuat();
		}
		BaseRot = (BaseRot * AttitudeOffset.Quaternion()).GetNormalized();
	}
	else
	{
		const FQuat TiltQ = FRotator(TiltPitchDeg, 0.f, TiltRollDeg).Quaternion();
		BaseRot = (TiltQ * AttitudeOffset.Quaternion()).GetNormalized();
	}

	const bool bAxialAttitude = bProgradeAttitude || bRadialAttitude;
	const FVector SpinAxis = bAxialAttitude ? FVector::ForwardVector : FVector::UpVector;
	const double SpinRate = FMath::DegreesToRadians(double(AxialSpinDegPerSec));
	if (OutAngularVelocity)
	{
		*OutAngularVelocity = BaseRot.RotateVector(SpinAxis) * SpinRate;
		if (bRadialAttitude)
		{
			const FVector RadialVec = Pos - StarCenter;
			const double RadialLenSq = RadialVec.SizeSquared();
			const double RadialRate = (RadialLenSq > 1.0)
				? FVector::DotProduct(FVector::CrossProduct(RadialVec, Vel), OrbitQ.GetAxisZ()) / RadialLenSq
				: 0.0;
			*OutAngularVelocity += OrbitQ.GetAxisZ() * RadialRate;
		}
		else if (bProgradeAttitude)
		{
			*OutAngularVelocity += OrbitQ.GetAxisZ() * TangentRate;
		}
	}
	const double SpinRad = FMath::Fmod(SpinRate * SimTimeSeconds, UE_DOUBLE_TWO_PI);
	const FQuat SpinQ(SpinAxis, SpinRad);

	return FTransform((BaseRot * SpinQ).GetNormalized(), Pos, FVector::OneVector);
}

void FOrbitalKeplerOrbit::SampleOrbitPath(const FVector& StarCenter, int32 NumSamples, TArray<FVector>& OutPoints) const
{
	OutPoints.Reset();
	const int32 Count = FMath::Max(16, NumSamples);
	OutPoints.Reserve(Count);

	const double A = FMath::Max(10000.0, SemiMajorAxis);
	const double E = FMath::Clamp(double(Eccentricity), 0.0, 0.45);
	const double SqrtOneMinusE2 = FMath::Sqrt(FMath::Max(0.01, 1.0 - E * E));
	const FQuat OrbitQ = BuildOrbitPlaneQuat(AscendingNodeDeg, InclinationDeg, ArgPeriapsisDeg);

	for (int32 I = 0; I < Count; ++I)
	{
		const double EccAnom = UE_DOUBLE_TWO_PI * double(I) / double(Count);
		const double LocalX = A * (FMath::Cos(EccAnom) - E);
		const double LocalY = A * SqrtOneMinusE2 * FMath::Sin(EccAnom);
		OutPoints.Add(StarCenter + OrbitQ.RotateVector(FVector(LocalX, LocalY, 0.0)));
	}
}

AOrbitalOrbitPivot::AOrbitalOrbitPivot()
{
	PrimaryActorTick.bCanEverTick = false;
	DetailGrid = CreateDefaultSubobject<UOrbitalDetailGrid>(TEXT("DetailGrid"));
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("OrbitRoot"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;
}

void FOrbitalBodyRuntime::RebaseAxialSpinRate(float NewRateDegPerSec, double FrameStartSeconds)
{
	if (NewRateDegPerSec == Orbit.AxialSpinDegPerSec || !FMath::IsFinite(NewRateDegPerSec))
	{
		return;
	}
	// EvaluateTransform uses absolute time. Keep the angle at the start of this
	// step by rebasing only the runtime copy, leaving the authored pose intact.
	const double DeltaDeg = (double(Orbit.AxialSpinDegPerSec) - double(NewRateDegPerSec)) * FrameStartSeconds;
	const FVector Axis = Orbit.bProgradeAttitude || Orbit.bRadialAttitude ? FVector::ForwardVector : FVector::UpVector;
	const FQuat Correction(Axis, FMath::DegreesToRadians(FMath::Fmod(DeltaDeg, 360.0)));
	Orbit.AttitudeOffset = (Orbit.AttitudeOffset.Quaternion() * Correction).Rotator();
	Orbit.AxialSpinDegPerSec = NewRateDegPerSec;
}

void FOrbitalBodyRuntime::AdvanceKinematics(double SimTimeSeconds, const FVector& StarCenter, double TimeScale)
{
	PrevTransform = CurrTransform;
	CurrTransform = Orbit.EvaluateTransform(SimTimeSeconds, StarCenter, &LinearVelocity, &AngularVelocityWorld);
	// Consumers integrate velocity in game seconds, even when the simulation clock is scaled.
	LinearVelocity *= TimeScale;
	AngularVelocityWorld *= TimeScale;
}

void FOrbitalBodyRuntime::InitializeKinematicsAt(double SimTimeSeconds, const FVector& StarCenter)
{
	AdvanceKinematics(SimTimeSeconds, StarCenter, 1.0);
	PrevTransform = CurrTransform;
}

FVector FOrbitalBodyRuntime::GetVelocityAtPoint(const FVector& WorldPoint, bool bIncludeSpin) const
{
	if (!bIncludeSpin)
	{
		return LinearVelocity;
	}
	return LinearVelocity + FVector::CrossProduct(AngularVelocityWorld, WorldPoint - CurrTransform.GetLocation());
}

bool FOrbitalBodyRuntime::ContainsReferencePoint(const FVector& WorldPoint, float ExtraMargin, bool bPrevious) const
{
	const FTransform& Frame = bPrevious ? PrevTransform : CurrTransform;
	if (bCylindricalFrame)
	{
		const FVector Local = Frame.InverseTransformPositionNoScale(WorldPoint);
		if (FMath::Abs(Local.X) > CylinderHalfLength + ExtraMargin)
		{
			return false;
		}
		return FMath::Square(Local.Y) + FMath::Square(Local.Z) <= FMath::Square(double(FrameCaptureRadius) + ExtraMargin);
	}
	return FVector::DistSquared(WorldPoint, Frame.GetLocation()) <= FMath::Square(double(FrameCaptureRadius) + ExtraMargin);
}
