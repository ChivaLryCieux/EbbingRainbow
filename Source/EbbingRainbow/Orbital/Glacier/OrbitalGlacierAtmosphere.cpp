#include "Orbital/Glacier/OrbitalGlacierAtmosphere.h"
#include "Orbital/Glacier/OrbitalDustRing.h"
#include "Orbital/Framework/OrbitalLocalISM.h"
#include "Core/ERLog.h"
#include "Components/BoxComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

AOrbitalGlacierAtmosphere::AOrbitalGlacierAtmosphere()
{
	PrimaryActorTick.bCanEverTick = false;
	AtmoBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("AtmoBounds"));
	AtmoBounds->SetMobility(EComponentMobility::Movable);
	AtmoBounds->InitBoxExtent(FVector(OuterRadiusCm + 4000.f));
	AtmoBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AtmoBounds->SetGenerateOverlapEvents(false);
	AtmoBounds->SetCanEverAffectNavigation(false);
	AtmoBounds->SetVisibility(false);
	RootComponent = AtmoBounds;
}

UPostProcessComponent* AOrbitalGlacierAtmosphere::CreateMist(UBoxComponent& Bounds, bool bPreview, UMaterialInstanceDynamic*& OutMist)
{
	OutMist = nullptr;
	auto* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_GlacierAtmosphere.M_GlacierAtmosphere"));
	if (!Base)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Missing Glacier atmosphere material"));
		return nullptr;
	}
	auto* Effect = NewObject<UPostProcessComponent>(Bounds.GetOwner(), NAME_None,
		RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
#if WITH_EDITORONLY_DATA
	Effect->bIsEditorOnly = bPreview;
#endif
	Effect->SetupAttachment(&Bounds);
	Effect->bUnbound = false;
	Effect->BlendRadius = 0.f;
	Effect->Priority = 6.f;
	OutMist = UMaterialInstanceDynamic::Create(Base, Effect);
	Effect->Settings.AddBlendable(OutMist, 1.f);
	Effect->RegisterComponent();
	return Effect;
}

void AOrbitalGlacierAtmosphere::UpdateMist(UMaterialInstanceDynamic& Mist, const FTransform& Planet, const FVector& SunLocation,
	double SurfaceCm, double GroundCm, double OuterCm, const OrbitalGlacierSite::FGlacierTideState& Tide)
{
	using namespace OrbitalGlacierSite;
	const FVector Centre = Planet.GetLocation();
	const double Scale = SurfaceCm / (100. * ReferenceRadius);
	auto SetVec = [&Mist](FName Name, const FVector& V)
	{
		Mist.SetVectorParameterValue(Name, FLinearColor(V.X, V.Y, V.Z));
	};
	SetVec(TEXT("Centre"), Centre);
	SetVec(TEXT("SiteAxis"), Planet.TransformVectorNoScale(SiteNormal));
	SetVec(TEXT("SunDir"), (SunLocation - Centre).GetSafeNormal(1.e-4, FVector::UpVector));
	SetVec(TEXT("Radii"), FVector(GroundCm * .01, GroundCm * .01 + Tide.TideHeightM * Scale, OuterCm * .01));
	SetVec(TEXT("FogParams"), FVector(HighCloudBottomM * Scale, HighCloudTopM * Scale, Tide.StormAlpha));
	Mist.SetScalarParameterValue(TEXT("ShellRadiusM"), float(ShellRadiusCm(SurfaceCm, Tide) * .01));
}

void AOrbitalGlacierAtmosphere::Configure(float InSurfaceRadiusCm, float InGroundRadiusCm, float InOuterRadiusCm)
{
	using namespace OrbitalGlacierSite;
	SurfaceRadiusCm = InSurfaceRadiusCm;
	GroundRadiusCm = InGroundRadiusCm;
	OuterRadiusCm = InOuterRadiusCm;
	const double Unit = double(SurfaceRadiusCm) / ReferenceRadius;

	AtmoBounds->SetBoxExtent(FVector(OuterRadiusCm + 4000.f), false);

	auto MakeMID = [this](const TCHAR* Path) -> UMaterialInstanceDynamic*
	{
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, Path);
		if (!Base)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Missing Glacier atmosphere material %s"), Path);
			return nullptr;
		}
		return UMaterialInstanceDynamic::Create(Base, this);
	};

	if (!Volume)
	{
		UMaterialInstanceDynamic* Mist = nullptr;
		Volume = CreateMist(*AtmoBounds, false, Mist);
		MistMID = Mist;
	}

	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));

	if (!CloudShellMesh && Sphere)
	{
		UMaterialInterface* AuthoredCloud = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/MI_GlacierCloudShell.MI_GlacierCloudShell"));
		if (!AuthoredCloud)
		{
			AuthoredCloud = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_GlacierCloudShell.M_GlacierCloudShell"));
		}
		CloudShellMesh = NewObject<UStaticMeshComponent>(this, TEXT("GlacierCloudShell"), RF_Transient | RF_DuplicateTransient);
		CloudShellMesh->SetupAttachment(RootComponent);
		CloudShellMesh->SetMobility(EComponentMobility::Movable);
		CloudShellMesh->SetStaticMesh(Sphere);
		CurrentCloudSeaRadiusCm = float(GroundRadiusCm + LowTideHeightM * Unit);
		CloudShellMesh->SetRelativeScale3D(FVector(GetCloudShellRadiusCm() / 50.));
		CloudShellMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		CloudShellMesh->SetCanEverAffectNavigation(false);
		CloudShellMesh->SetGenerateOverlapEvents(false);
		CloudShellMesh->SetCastShadow(false);
		if (AuthoredCloud)
		{
			// Keep the authored MI directly bound so Details-panel edits apply identically in Editor and PIE.
			CloudShellMesh->SetMaterial(0, AuthoredCloud);
		}
		CloudShellMesh->RegisterComponent();
	}

	if (!CloudSeaMesh && Sphere)
	{
		CloudSeaMID = MakeMID(TEXT("/Game/Orbital/Materials/M_GlacierCloudSea.M_GlacierCloudSea"));
		CloudSeaMesh = NewObject<UStaticMeshComponent>(this, TEXT("GlacierCloudSea"), RF_Transient | RF_DuplicateTransient);
		CloudSeaMesh->SetupAttachment(RootComponent);
		CloudSeaMesh->SetMobility(EComponentMobility::Movable);
		CloudSeaMesh->SetStaticMesh(Sphere);
		const float InnerSeaR = FMath::Max(GroundRadiusCm, CurrentCloudSeaRadiusCm - 150.f);
		CloudSeaMesh->SetRelativeScale3D(FVector(InnerSeaR / 50.f));
		CloudSeaMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		CloudSeaMesh->SetCanEverAffectNavigation(false);
		CloudSeaMesh->SetGenerateOverlapEvents(false);
		CloudSeaMesh->SetCastShadow(false);
		if (CloudSeaMID)
		{
			CloudSeaMID->SetVectorParameterValue(TEXT("SiteAxisLocal"), FLinearColor(SiteNormal.X, SiteNormal.Y, SiteNormal.Z));
			CloudSeaMID->SetVectorParameterValue(TEXT("CloudColor"), FLinearColor(.76f, .89f, .96f));
			CloudSeaMID->SetScalarParameterValue(TEXT("OpacityScale"), .32f);
			CloudSeaMesh->SetMaterial(0, CloudSeaMID);
		}
		CloudSeaMesh->RegisterComponent();
	}

	if (!StreamerRoot && Cube)
	{
		const FTransform Site = Frame(GroundRadiusCm, SurfaceRadiusCm);
		StreamerRoot = NewObject<USceneComponent>(this, TEXT("GlacierStreamerRoot"), RF_Transient | RF_DuplicateTransient);
		StreamerRoot->SetMobility(EComponentMobility::Movable);
		StreamerRoot->SetupAttachment(RootComponent);
		StreamerRoot->SetRelativeTransform(FTransform(Site.GetRotation(), Site.GetTranslation(), FVector::OneVector));
		StreamerRoot->RegisterComponent();

		StreamerMID = MakeMID(TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow"));
		if (StreamerMID)
		{
			StreamerMID->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(.55f, .92f, 1.f));
			StreamerMID->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(.20f, .58f, .90f));
			StreamerMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 2.1f);
			StreamerMID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
		}

		IceStreamers = NewObject<UOrbitalLocalISM>(this, TEXT("GlacierIceStreamers"), RF_Transient | RF_DuplicateTransient);
		IceStreamers->SetMobility(EComponentMobility::Movable);
		IceStreamers->SetupAttachment(StreamerRoot);
		IceStreamers->SetStaticMesh(Cube);
		if (StreamerMID) IceStreamers->SetMaterial(0, StreamerMID);
		IceStreamers->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		IceStreamers->SetCanEverAffectNavigation(false);
		IceStreamers->SetGenerateOverlapEvents(false);
		IceStreamers->SetCastShadow(false);

		FRandomStream Stream(0x61AC1E);
		for (int32 I = 0; I < 36; ++I)
		{
			const double Angle = UE_TWO_PI * double(I) / 36.0 + Stream.FRandRange(-0.12f, 0.12f);
			const double R = Stream.FRandRange(18.f, 78.f) * Unit;
			// Leave room for the 17.5m bob, the crystal tips and the curvature at R=78m.
			const double Z = Stream.FRandRange(14.f, 42.f) * Unit;
			const FVector Pos(R * FMath::Cos(Angle), R * FMath::Sin(Angle), Z);
			const double Len = Stream.FRandRange(2.4f, 6.5f) * Unit / 100.0;
			const double Thick = 0.14 * Unit / 100.0;
			IceStreamers->AddInstance(FTransform(FQuat::Identity, Pos, FVector(Thick, Thick, Len)), false);
		}
		IceStreamers->RegisterComponent();
	}

	if (!StormArcs && Cube)
	{
		const FTransform Site = Frame(GroundRadiusCm, SurfaceRadiusCm);
		StormArcMID = MakeMID(TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow"));
		if (StormArcMID)
		{
			StormArcMID->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(.52f, .90f, 1.f));
			StormArcMID->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(.42f, .38f, 1.f));
			StormArcMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 0.f);
			StormArcMID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
		}
		StormArcs = NewObject<UOrbitalLocalISM>(this, TEXT("GlacierStormArcs"), RF_Transient | RF_DuplicateTransient);
		StormArcs->SetMobility(EComponentMobility::Movable);
		StormArcs->SetupAttachment(RootComponent);
		StormArcs->SetStaticMesh(Cube);
		if (StormArcMID) StormArcs->SetMaterial(0, StormArcMID);
		StormArcs->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		StormArcs->SetCanEverAffectNavigation(false);
		StormArcs->SetGenerateOverlapEvents(false);
		StormArcs->SetCastShadow(false);
		for (int32 I = 0; I < 6; ++I)
		{
			const double Angle = UE_TWO_PI * double(I) / 6.0;
			const FVector SitePos(110. * FMath::Cos(Angle), 110. * FMath::Sin(Angle), 32.);
			const FQuat Q = Site.GetRotation() * FQuat(FVector::UpVector, Angle) * FRotator(14. * (I % 2 ? 1. : -1.), 0., 20.).Quaternion();
			StormArcs->AddInstance(FTransform(Q, Site.TransformPosition(SitePos), FVector(.45, .45, 36.) * Unit / 100.), false);
		}
		StormArcs->RegisterComponent();
	}
}

void OrbitalDustRing::SetEclipse(UPrimitiveComponent& Ring, const FVector& SunLocation, double CloudRadius)
{
	const FVector SunDir = (SunLocation - Ring.GetComponentLocation()).GetSafeNormal(1.e-4, FVector::UpVector);
	const FVector LocalSun = Ring.GetComponentQuat().UnrotateVector(SunDir);
	Ring.SetCustomPrimitiveDataVector4(0, FVector4(LocalSun, CloudRadius));
}

void AOrbitalGlacierAtmosphere::BindDustRing(UPrimitiveComponent* Ring, const FVector& SunLocation)
{
	DustRing = Ring;
	if (Ring) OrbitalDustRing::SetEclipse(*Ring, SunLocation, GetCloudShellRadiusCm());
}

void AOrbitalGlacierAtmosphere::Update(double SimTimeSeconds, const FVector& SunWorldLocation, const FVector& ViewerWorldLocation)
{
	using namespace OrbitalGlacierSite;
	const double Unit = double(SurfaceRadiusCm) / ReferenceRadius;
	LastTide = EvaluateTide(SimTimeSeconds);
	CurrentCloudSeaRadiusCm = float(GroundRadiusCm + LastTide.TideHeightM * Unit);
	const double ShellRadiusCm = GetCloudShellRadiusCm();
	// The planet's shadow is visible from orbit, beyond the local weather cutoff.
	if (UPrimitiveComponent* Ring = DustRing.Get())
	{
		OrbitalDustRing::SetEclipse(*Ring, SunWorldLocation, ShellRadiusCm);
	}

	const FVector Centre = GetActorLocation();
	const double ViewerDistSq = FVector::DistSquared(ViewerWorldLocation, Centre);
	const bool bNearAtmosphere = ViewerDistSq <= FMath::Square(double(OuterRadiusCm) * 4.);

	if (CloudShellMesh)
	{
		// Both sides of the opaque shell share the same ink field and simulation clock.
		const double ShellScale = ShellRadiusCm / 50.;
		if (!FMath::IsNearlyEqual(ShellScale, LastCloudShellScale, 1e-4))
		{
			LastCloudShellScale = ShellScale;
			CloudShellMesh->SetRelativeScale3D(FVector(ShellScale));
		}
		// Slot 0 is time + 1 (zero selects the editor clock), slot 1 is the weather envelope.
		// Preserve the authored MI. Both slots follow pauses and simulation time jumps.
		CloudShellMesh->SetCustomPrimitiveDataVector2(0, FVector2D(1. + SimTimeSeconds, LastTide.StormAlpha));
	}

	// The inner translucent sea is completely occluded from orbit. Keep a buffer for camera offsets.
	const bool bSeeSea = ViewerDistSq <= FMath::Square(ShellRadiusCm + 40. * Unit);
	if (CloudSeaMesh && CloudSeaMesh->IsVisible() != bSeeSea) CloudSeaMesh->SetVisibility(bSeeSea);
	if (IceStreamers && IceStreamers->IsVisible() != bNearAtmosphere) IceStreamers->SetVisibility(bNearAtmosphere);
	if (!bNearAtmosphere)
	{
		if (StormArcs && StormArcs->IsVisible())
		{
			StormArcs->SetVisibility(false);
		}
		return;
	}

	const FVector SunDirWorld = (SunWorldLocation - Centre).GetSafeNormal(1e-4f, FVector::UpVector);
	if (CloudSeaMesh && bSeeSea)
	{
		const float InnerSeaR = FMath::Max(GroundRadiusCm, CurrentCloudSeaRadiusCm - 150.f);
		const float SeaScale = InnerSeaR / 50.f;
		if (!FMath::IsNearlyEqual(SeaScale, LastCloudSeaScale, 1e-4f))
		{
			LastCloudSeaScale = SeaScale;
			CloudSeaMesh->SetRelativeScale3D(FVector(SeaScale));
		}
		if (CloudSeaMID)
		{
			CloudSeaMID->SetScalarParameterValue(TEXT("SimTime"), float(SimTimeSeconds));
			CloudSeaMID->SetScalarParameterValue(TEXT("TideAlpha"), float(LastTide.TideAlpha));
			CloudSeaMID->SetVectorParameterValue(TEXT("SunDirWS"), FLinearColor(SunDirWorld.X, SunDirWorld.Y, SunDirWorld.Z));
		}
	}

	if (MistMID && ViewerDistSq < FMath::Square((OuterRadiusCm + 4000.) * 2.))
	{
		UpdateMist(*MistMID, GetActorTransform(), SunWorldLocation, SurfaceRadiusCm, GroundRadiusCm, OuterRadiusCm, LastTide);
	}

	if (StreamerRoot && IceStreamers)
	{
		// A bounded phase modulation prevents reversals and jumps when the tide turns.
		const double Phase = UE_TWO_PI * LastTide.CycleTime / TidePeriodSeconds;
		const double SwirlDeg = 8. * LastTide.CycleTime - 105. * FMath::Sin(Phase - 0.75);
		const double BobM = StreamerRiseM * LastTide.TideAlpha + FMath::Sin(SimTimeSeconds * 0.6) * StreamerBobM;
		const FTransform Site = Frame(GroundRadiusCm, SurfaceRadiusCm);
		StreamerRoot->SetRelativeLocation(Site.TransformPosition({0., 0., BobM}));
		StreamerRoot->SetRelativeRotation(Site.GetRotation() * FQuat(FVector::UpVector, FMath::DegreesToRadians(SwirlDeg)));
		if (StreamerMID)
		{
			const float Bright = FMath::Lerp(1.2f, 4.2f, FMath::Clamp(FMath::Abs(LastTide.VerticalFlow) + LastTide.StormAlpha * 0.35f, 0.f, 1.f));
			StreamerMID->SetScalarParameterValue(TEXT("EmissiveStrength"), Bright);
		}
	}

	if (StormArcs && StormArcMID)
	{
		const bool bShowArcs = LastTide.StormAlpha > 0.75f;
		StormArcs->SetVisibility(bShowArcs);
		if (bShowArcs)
		{
			const float Pulse = FMath::Max(0.f, float(FMath::Sin(SimTimeSeconds * 3.7) * FMath::Cos(SimTimeSeconds * 1.9)));
			StormArcMID->SetScalarParameterValue(TEXT("EmissiveStrength"), Pulse * 8.5f);
		}
	}
}

OrbitalGlacierSite::FGlacierAtmosphereSample AOrbitalGlacierAtmosphere::SampleAtWorld(const FVector& WorldPoint, double SimTimeSeconds) const
{
	const FVector LocalCm = GetActorTransform().InverseTransformPositionNoScale(WorldPoint);
	return OrbitalGlacierSite::SampleAtmosphere(LocalCm, SurfaceRadiusCm, GroundRadiusCm, OuterRadiusCm, SimTimeSeconds);
}

bool AOrbitalGlacierAtmosphere::HasLocalEffect() const
{
	return Volume && Volume->IsRegistered() && !Volume->bUnbound && MistMID && CloudShellMesh && CloudSeaMesh;
}
