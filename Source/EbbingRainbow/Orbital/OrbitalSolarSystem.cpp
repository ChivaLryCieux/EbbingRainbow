#include "Orbital/OrbitalSolarSystem.h"
#include "Environment/ERLightFilaments.h"
#include "Orbital/OrbitalDetailGrid.h"
#include "Orbital/OrbitalEditableActors.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	FQuat BuildOrbitPlaneQuat(float AscendingNodeDeg, float InclinationDeg, float ArgPeriapsisDeg)
	{
		const FQuat QNode(FVector::UpVector, FMath::DegreesToRadians(AscendingNodeDeg));
		const FQuat QInc(FVector::ForwardVector, FMath::DegreesToRadians(InclinationDeg));
		const FQuat QArg(FVector::UpVector, FMath::DegreesToRadians(ArgPeriapsisDeg));
		return (QNode * QInc * QArg).GetNormalized();
	}

	/**
	 * Keeps any project material authored on the component (normally a Material Instance such as
	 * MI_OrbitalSun) and only falls back to the built-in asset when the slot still holds an engine
	 * default. That way the Details panel owns the look and the star can be re-skinned by swapping
	 * the instance, without touching code.
	 *
	 * A MaterialInstanceDynamic is never a valid parent, so it is skipped here: RebuildVisuals runs
	 * more than once per world (BeginPlay + EnsureRuntimeSun) and must not nest instances.
	 */
	UMaterialInterface* ResolveOrbitalMaterial(UStaticMeshComponent* Comp, const TCHAR* AssetPath, const TCHAR* FallbackPath)
	{
		if (Comp)
		{
			if (UMaterialInterface* Assigned = Comp->GetMaterial(0))
			{
				if (!Assigned->IsA<UMaterialInstanceDynamic>() && Assigned->GetPathName().StartsWith(TEXT("/Game/")))
				{
					return Assigned;
				}
			}
		}

		UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, AssetPath);
		if (!Mat && FallbackPath)
		{
			Mat = LoadObject<UMaterialInterface>(nullptr, FallbackPath);
		}
		return Mat;
	}

	/** Reuses the MID already bound to the component so repeated rebuilds never stack instances. */
	UMaterialInstanceDynamic* GetOrCreateOrbitalMID(UStaticMeshComponent* Comp, UMaterialInterface* Authored, UObject* Outer)
	{
		if (Comp)
		{
			if (UMaterialInstanceDynamic* Existing = Cast<UMaterialInstanceDynamic>(Comp->GetMaterial(0)))
			{
				return Existing;
			}
		}
		return Authored ? UMaterialInstanceDynamic::Create(Authored, Outer) : nullptr;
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
		// 子午环站长桁架沿局部 X 轴（长端在 -X）：+X 始终背离恒星，-X 长端始终对准恒星。
		// 只保留绕 X 轴的 Roll 偏移用于滚转相位，Pitch/Yaw 会把桁架轴推离恒星。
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

AOrbitalSunActor::AOrbitalSunActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;

	// Persistent editor-visible components: the photosphere and corona are authored in Lvl_Cosmos
	// together with the key light, so the Editor viewport and PIE render the same actor.
	PhotosphereMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PhotosphereMesh"));
	PhotosphereMesh->SetupAttachment(RootComponent);
	PhotosphereMesh->SetMobility(EComponentMobility::Movable);
	PhotosphereMesh->SetRelativeLocation(FVector::ZeroVector);
	PhotosphereMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	PhotosphereMesh->SetCastShadow(false);
	PhotosphereMesh->SetCanEverAffectNavigation(false);

	CoronaMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CoronaMesh"));
	CoronaMesh->SetupAttachment(RootComponent);
	CoronaMesh->SetMobility(EComponentMobility::Movable);
	CoronaMesh->SetRelativeLocation(FVector::ZeroVector);
	CoronaMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	CoronaMesh->SetCastShadow(false);
	CoronaMesh->SetCanEverAffectNavigation(false);
}

AOrbitalSolarPointLight::AOrbitalSolarPointLight(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
	if (PointLightComponent)
	{
		PointLightComponent->SetMobility(EComponentMobility::Movable);
		PointLightComponent->bUseInverseSquaredFalloff = true;
		PointLightComponent->SetIntensityUnits(ELightUnits::Candelas);
		PointLightComponent->SetIntensity(OrbitalLighting::SolarKeyCandelas);
		PointLightComponent->SetAttenuationRadius(OrbitalLighting::SolarKeyAttenuationRadius);
		PointLightComponent->SetSourceRadius(OrbitalLighting::SolarKeySourceRadius);
		PointLightComponent->SetSoftSourceRadius(0.f);
		PointLightComponent->SetUseTemperature(true);
		PointLightComponent->SetTemperature(OrbitalLighting::SolarKeyTemperatureKelvin);
		PointLightComponent->SetLightColor(FLinearColor::White);
		PointLightComponent->SetCastShadows(true);
		PointLightComponent->CastDynamicShadows = true;
		PointLightComponent->SetSpecularScale(1.f);
		PointLightComponent->SetDiffuseScale(1.f);
		PointLightComponent->SetIndirectLightingIntensity(1.f);
	}
}

void AOrbitalSunActor::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	if (!IsTemplate() && GetWorld() && !GetWorld()->IsGameWorld())
		UERLightFilaments::Solar(RootComponent, SunRadius);
}

void AOrbitalSunActor::RebuildVisuals()
{
	UERLightFilaments::Solar(RootComponent, SunRadius);

	UStaticMesh* SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (!SphereMesh || !PlaneMesh)
	{
		return;
	}

	if (PhotosphereMesh)
	{
		PhotosphereMesh->SetStaticMesh(SphereMesh);
		PhotosphereMesh->SetRelativeLocation(FVector::ZeroVector);
		PhotosphereMesh->SetRelativeScale3D(FVector(FMath::Max(5000.f, SunRadius) / 50.f));
		PhotosphereMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		PhotosphereMesh->SetCastShadow(false);
		PhotosphereMesh->SetCanEverAffectNavigation(false);

		UMaterialInterface* SunMat = ResolveOrbitalMaterial(
			PhotosphereMesh,
			TEXT("/Game/Orbital/Materials/M_OrbitalSun.M_OrbitalSun"),
			TEXT("/Game/Voxel/Materials/M_Voxel_Glow.M_Voxel_Glow"));
		if (SunMat)
		{
			// Keep saved Editor components bound to persistent assets; MIDs are a PIE-only overlay.
			// The authored material (usually a Material Instance) owns every colour and intensity,
			// so tuning the star never needs a rebuild.
			if (GetWorld() && GetWorld()->IsGameWorld())
			{
				if (UMaterialInstanceDynamic* SunMID = GetOrCreateOrbitalMID(PhotosphereMesh, SunMat, this))
				{
					PhotosphereMesh->SetMaterial(0, SunMID);
				}
			}
			else
			{
				PhotosphereMesh->SetMaterial(0, SunMat);
			}
		}
	}

	// Corona + flares: one camera-facing quad. The material repositions the vertices (WPO) from the
	// UVs, so the mesh scale below only sizes the bounds; the visible radius comes from HaloRadius.
	const float EffHalo = FMath::Max(SunRadius * 1.2f, HaloRadius);
	if (CoronaMesh)
	{
		CoronaMesh->SetStaticMesh(PlaneMesh);
		CoronaMesh->SetRelativeLocation(FVector::ZeroVector);
		CoronaMesh->SetRelativeRotation(FRotator::ZeroRotator);
		CoronaMesh->SetRelativeScale3D(FVector(EffHalo / 50.f));
		CoronaMesh->SetBoundsScale(2.f);
		CoronaMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		CoronaMesh->SetCastShadow(false);
		CoronaMesh->SetCanEverAffectNavigation(false);

		UMaterialInterface* CoronaMat = ResolveOrbitalMaterial(
			CoronaMesh,
			TEXT("/Game/Orbital/Materials/M_OrbitalCorona.M_OrbitalCorona"),
			TEXT("/Game/Orbital/Materials/M_OrbitalAtmosphere.M_OrbitalAtmosphere"));
		if (CoronaMat)
		{
			if (GetWorld() && GetWorld()->IsGameWorld())
			{
				if (UMaterialInstanceDynamic* CoronaMID = GetOrCreateOrbitalMID(CoronaMesh, CoronaMat, this))
				{
					// Geometry always follows the actor; everything else comes from the authored instance.
					CoronaMID->SetScalarParameterValue(TEXT("SunRadius"), FMath::Max(5000.f, SunRadius));
					CoronaMID->SetScalarParameterValue(TEXT("HaloRadius"), EffHalo);
					CoronaMID->SetScalarParameterValue(TEXT("HalfSize"), EffHalo * 1.02f);
					CoronaMesh->SetMaterial(0, CoronaMID);
				}
			}
			else
			{
				CoronaMesh->SetMaterial(0, CoronaMat);
			}
		}
	}
}

void AOrbitalSunActor::EnsureRuntimeSun()
{
	RebuildVisuals();
}

void AOrbitalSunActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (HasAnyFlags(RF_ClassDefaultObject) || !GetWorld())
	{
		return;
	}
	RebuildVisuals();
}

void AOrbitalSunActor::BeginPlay()
{
	Super::BeginPlay();
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		RebuildVisuals();
	}
}

void AOrbitalSunActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (PhotosphereMesh && GetWorld() && GetWorld()->IsGameWorld())
	{
		PhotosphereMesh->AddRelativeRotation(FRotator(0.f, DeltaSeconds * 1.4f, 0.f));
	}
}

float AOrbitalSunActor::GetHeatAlphaAtLocation(const FVector& WorldPoint) const
{
	const float Dist = FVector::Dist(WorldPoint, GetActorLocation());
	if (Dist >= HeatHazardRadius)
	{
		return 0.f;
	}
	return FMath::Clamp((HeatHazardRadius - Dist) / FMath::Max(1000.f, HeatHazardRadius - SunRadius), 0.f, 1.f);
}

void FOrbitalBodyRuntime::SyncCalderaSpin(double FrameStartSeconds)
{
	if (BodyKind != EOrbitalBodyKind::Planet) return;
	const auto* Planet = Cast<AOrbitalPlanetActor>(PrimaryActor.Get());
	if (!Planet || Planet->bIceWorld || !Planet->bUseOrbit) return;
	const float Rate = Planet->Orbit.AxialSpinDegPerSec;
	if (Rate == Orbit.AxialSpinDegPerSec || !FMath::IsFinite(Rate)) return;

	// EvaluateTransform uses absolute time. Keep the angle at the start of this
	// step by rebasing only the runtime copy, leaving the authored pose intact.
	const double DeltaDeg = (double(Orbit.AxialSpinDegPerSec) - double(Rate)) * FrameStartSeconds;
	const FVector Axis = Orbit.bProgradeAttitude || Orbit.bRadialAttitude ? FVector::ForwardVector : FVector::UpVector;
	const FQuat Correction(Axis, FMath::DegreesToRadians(FMath::Fmod(DeltaDeg, 360.0)));
	Orbit.AttitudeOffset = (Orbit.AttitudeOffset.Quaternion() * Correction).Rotator();
	Orbit.AxialSpinDegPerSec = Rate;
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
