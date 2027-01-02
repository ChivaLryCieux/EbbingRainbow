#include "Orbital/World/OrbitalBuilder.h"
#include "Orbital/Caldera/OrbitalCalderaFracture.h"
#include "Orbital/Caldera/OrbitalCalderaRift.h"
#include "Orbital/Caldera/OrbitalCalderaShifter.h"
#include "Orbital/World/OrbitalEditableActors.h"
#include "Orbital/Glacier/OrbitalDustRing.h"
#include "Orbital/Glacier/OrbitalGlacierAtmosphere.h"
#include "Orbital/Glacier/OrbitalGlacierSite.h"
#include "Orbital/Glacier/OrbitalGlacierOcean.h"
#include "Orbital/Framework/OrbitalGravityZone.h"
#include "Orbital/Oasis/OrbitalHabitat.h"
#include "Orbital/Oasis/OrbitalOasisHall.h"
#include "Orbital/Oasis/OrbitalMeadowStreamer.h"
#include "Orbital/Structures/OrbitalPillarLinks.h"
#include "Orbital/World/OrbitalSceneBuilder.h"
#include "Orbital/World/OrbitalSolarSystem.h"
#include "Orbital/World/OrbitalTerrain.h"
#include "Orbital/World/OrbitalTerrainMesh.h"
#include "Core/ERLog.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/CommandLine.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
#if !UE_BUILD_SHIPPING
	constexpr float OrbitTestScale = 100.f;
#endif

	FTransform InitialOrbitPose(FOrbitalKeplerOrbit& Orbit, const FVector& Sun)
	{
#if !UE_BUILD_SHIPPING
		if (FParse::Param(FCommandLine::Get(), TEXT("OrbitalScaleTest")))
		{
			// Preserve orbital cruise speeds while exercising real collisions at 100x separation.
			Orbit.SemiMajorAxis *= OrbitTestScale;
			Orbit.OrbitalPeriodSeconds *= OrbitTestScale;
		}
#endif
		return Orbit.EvaluateTransform(0.0, Sun);
	}

	FOrbitalKeplerOrbit MakeDefaultOrbit1Caldera()
	{
		FOrbitalKeplerOrbit Orbit;
		Orbit.OrbitIndex = 1;
		Orbit.SemiMajorAxis = 800000.0;
		Orbit.Eccentricity = 0.05f;
		Orbit.InclinationDeg = 4.0f;
		Orbit.AscendingNodeDeg = 20.f;
		Orbit.ArgPeriapsisDeg = 15.f;
		Orbit.InitialMeanAnomalyDeg = 42.f;
		Orbit.OrbitalPeriodSeconds = 800.f;
		Orbit.AxialSpinDegPerSec = 0.85f;
		Orbit.TiltPitchDeg = 8.f;
		Orbit.TiltRollDeg = 10.f;
		Orbit.bProgradeAttitude = false;
		return Orbit;
	}

	FOrbitalKeplerOrbit MakeDefaultOrbit2Oasis()
	{
		FOrbitalKeplerOrbit Orbit;
		Orbit.OrbitIndex = 2;
		Orbit.SemiMajorAxis = 1550000.0;
		Orbit.Eccentricity = 0.02f;
		Orbit.InclinationDeg = -2.2f;
		Orbit.AscendingNodeDeg = 135.f;
		Orbit.ArgPeriapsisDeg = 85.f;
		Orbit.InitialMeanAnomalyDeg = 0.f;
		Orbit.OrbitalPeriodSeconds = 1700.f;
		Orbit.AxialSpinDegPerSec = 0.45f;
		Orbit.bProgradeAttitude = true;
		Orbit.AttitudeOffset = FRotator(0.f, 0.f, 22.f);
		return Orbit;
	}

	FOrbitalKeplerOrbit MakeDefaultOrbit3Glacier()
	{
		FOrbitalKeplerOrbit Orbit;
		Orbit.OrbitIndex = 3;
		Orbit.SemiMajorAxis = 2325000.0;
		Orbit.Eccentricity = 0.06f;
		Orbit.InclinationDeg = 5.5f;
		Orbit.AscendingNodeDeg = 225.f;
		Orbit.ArgPeriapsisDeg = 195.f;
		Orbit.InitialMeanAnomalyDeg = 115.f;
		Orbit.OrbitalPeriodSeconds = 2800.f;
		Orbit.AxialSpinDegPerSec = -0.65f;
		Orbit.TiltPitchDeg = -10.f;
		Orbit.TiltRollDeg = 12.f;
		Orbit.bProgradeAttitude = false;
		return Orbit;
	}

	FOrbitalKeplerOrbit MakeDefaultOrbit4Meridian()
	{
		FOrbitalKeplerOrbit Orbit;
		Orbit.OrbitIndex = 4;
		Orbit.SemiMajorAxis = 3425000.0;
		Orbit.Eccentricity = 0.03f;
		Orbit.InclinationDeg = -3.5f;
		Orbit.AscendingNodeDeg = 310.f;
		Orbit.ArgPeriapsisDeg = 270.f;
		Orbit.InitialMeanAnomalyDeg = 255.f;
		Orbit.OrbitalPeriodSeconds = 4500.f;
		Orbit.AxialSpinDegPerSec = 0.50f;
		Orbit.bProgradeAttitude = false;
		Orbit.bRadialAttitude = true;
		Orbit.AttitudeOffset = FRotator(0.f, 0.f, 18.f);
		return Orbit;
	}
}

void FOrbitalBuilder::BuildSolarSystem(int32 Seed)
{
	if (UWorld* World = Stage.GetWorld())
	{
		// Clean up any legacy centrifuge actor preview if still present in an old map copy.
		for (TActorIterator<AOrbitalCentrifugeActor> It(World); It; ++It)
		{
			if (IsValid(*It))
			{
				(*It)->ConsumeForRuntime();
			}
		}
	}

	// Build strictly in inner-to-outer orbital order:
	BuildOrbit1Caldera(Seed);
	BuildOrbit2Oasis(Seed);
	BuildOrbit3Glacier(Seed);
	BuildOrbit4Meridian(Seed);

	const FVector SunLoc = Stage.GetSunLocation();
	AOrbitalReliquaryActor* ReliquaryActor = nullptr;
	if (UWorld* World = Stage.GetWorld())
	{
		for (TActorIterator<AOrbitalReliquaryActor> It(World); It; ++It)
		{
			if (IsValid(*It))
			{
				ReliquaryActor = *It;
				break;
			}
		}
	}
	// Fixed attitude keeps the docking axis stable while the cube revolves.
	FOrbitalKeplerOrbit Fifth = (ReliquaryActor && ReliquaryActor->bUseOrbit)
		? ReliquaryActor->Orbit
		: FOrbitalReliquary::MakeDefaultOrbit();
	const FTransform InitialPose = InitialOrbitPose(Fifth, SunLoc);
	BuildReliquary(Seed, Fifth, InitialPose, ReliquaryActor);

	double Extent = 0.0;
	for (FOrbitalBodyRuntime& Body : Stage.Bodies)
	{
		Body.InitializeKinematicsAt(0.0, SunLoc);
		const double Apoapsis = Body.Orbit.SemiMajorAxis * (1.0 + Body.Orbit.Eccentricity);
		Extent = FMath::Max(Extent, Apoapsis + Body.CylinderHalfLength + Body.FrameCaptureRadius);
	}
	// The default flat-world kill plane can cut through inclined outer orbits.
	if (AWorldSettings* Settings = Stage.GetWorld()->GetWorldSettings())
	{
		Settings->KillZ = FMath::Min(Settings->KillZ, float(SunLoc.Z - Extent - 100000.0));
	}
#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(), TEXT("OrbitalScaleTest")))
	{
		// Keep the test orbits inside the point light's attenuation window. Intensity stays in candelas.
		if (UPointLightComponent* Key = Stage.SolarKey.Get())
		{
			Key->SetAttenuationRadius(OrbitalLighting::SolarKeyAttenuationRadius * OrbitTestScale);
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] ScaleTest %.0fx spacing, system envelope %.1f km"), OrbitTestScale, Extent / 100000.0);
	}
#endif
}

void FOrbitalBuilder::BuildOrbit1Caldera(int32 Seed)
{
	AOrbitalPlanetActor* CalderaActor = nullptr;
	if (UWorld* World = Stage.GetWorld())
	{
		for (TActorIterator<AOrbitalPlanetActor> It(World); It; ++It)
		{
			if (IsValid(*It) && !It->bIceWorld)
			{
				CalderaActor = *It;
				break;
			}
		}
	}

	FOrbitalKeplerOrbit Orbit = MakeDefaultOrbit1Caldera();
	float Radius = 26460.f;
	float OuterRadius = 58050.f;
	float Relief = 3564.f;
	int32 Steps = 72;
	float GravityScale = 0.48f;
	int32 Priority = 4;
	FString Label = TEXT("赤砾星");
	FString HeightFile = TEXT("caldera.u16");
	FLinearColor Accent = Hues[Amber];
	int32 ObsCount = 1;

	if (CalderaActor)
	{
		CalderaActor->ConsumeForRuntime();
		Radius = CalderaActor->GetEffectiveRadius();
		OuterRadius = CalderaActor->GetEffectiveOuterRadius();
		Relief = CalderaActor->GetEffectiveRelief();
		Steps = CalderaActor->GetClampedSteps();
		GravityScale = CalderaActor->GravityScale;
		Priority = CalderaActor->GravityPriority;
		Label = CalderaActor->PlanetLabel;
		HeightFile = CalderaActor->HeightFile;
		Accent = CalderaActor->AccentColor;
		ObsCount = FMath::Clamp(CalderaActor->ObservatoryCount, 1, 2);
		if (CalderaActor->bUseOrbit)
		{
			Orbit = CalderaActor->Orbit;
		}
	}

	const FTransform InitT = InitialOrbitPose(Orbit, Stage.GetSunLocation());
	AOrbitalOrbitPivot* Pivot = SpawnPivot(InitT);
	if (!Pivot) return;
	BeginBodyBuild(Pivot);

	if (CalderaActor)
	{
		CalderaActor->SetActorLocationAndRotation(InitT.GetLocation(), InitT.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
	}

	AOrbitalGravityZone* Field = Zone();
	if (!Field) return;
	Field->ConfigureSphereZone(Radius, OuterRadius, GravityScale, Priority, Label, Accent);
	TSharedRef<FOrbitalTerrain> CalderaTerrain = MakeShared<FOrbitalTerrain>();
	CalderaTerrain->Load(*HeightFile, Relief, Radius);
	Field->SetSurfaceOffsetProvider(
		[CalderaTerrain](const FVector& Unit) { return CalderaTerrain->Offset(Unit); },
		CalderaTerrain->HasRift());

	if (auto* Fracture = NewObject<UOrbitalCalderaFractureComponent>(Pivot, TEXT("CalderaFracture")))
	{
		Fracture->SetupAttachment(Pivot->GetRootComponent());
		Fracture->RegisterComponent();
		Fracture->Initialize(*Pivot->GetRootComponent(), *CalderaTerrain, Radius, Steps,
			CalderaActor ? *CalderaActor : *GetDefault<AOrbitalPlanetActor>());
		Stage.CalderaFracture = Fracture;
	}

	for (int32 I = 0; I < ObsCount; ++I)
	{
		const FVector Up = I == 0 ? -FVector::ForwardVector : FVector::UpVector;
		Frame = FTransform(FQuat::FindBetweenNormals(FVector::UpVector, Up), Up * Field->GetSurfaceRadiusAt(Up));
		Observatory(Amber, FRandomStream((Seed ^ 0x7200) + I * 37), I == 0);
	}

	const auto& MonolithDirs = OrbitalCalderaRift::MonolithDirs;
	for (int32 M = 0; M < int32(UE_ARRAY_COUNT(MonolithDirs)); ++M)
	{
		PlanetMonolith(*Field, MonolithDirs[M], Amber, FRandomStream((Seed ^ 0x7400) + M * 53));
	}

	// Accompanying volcanic relay satellite with objective core #2.
	Frame = FTransform(FRotator(0.f, 28.f, -14.f), FVector(Radius + 6200.f, 1400.f, 4400.f));
	Satellite(FRandomStream(Seed ^ 0x5311), true, 0);

	FlushBody(Pivot);

	FOrbitalBodyRuntime Runtime;
	Runtime.BodyIndex = Stage.Bodies.Num();
	Runtime.BodyKind = EOrbitalBodyKind::Planet;
	Runtime.Label = Label;
	Runtime.AccentColor = Accent;
	Runtime.Orbit = Orbit;
	Runtime.Pivot = Pivot;
	Runtime.PrimaryActor = CalderaActor;
	Runtime.PrimaryZone = Field;
	Runtime.Zones.Add(Field);
	Runtime.FrameCaptureRadius = OuterRadius + 6500.f;
	Runtime.bCylindricalFrame = false;
	Runtime.PrevTransform = InitT;
	Runtime.CurrTransform = InitT;
	Stage.Bodies.Add(MoveTemp(Runtime));
}

void FOrbitalBuilder::BuildOrbit2Oasis(int32 Seed)
{
	AOrbitalHabitat* OasisActor = nullptr;
	if (UWorld* World = Stage.GetWorld())
	{
		for (TActorIterator<AOrbitalHabitat> It(World); It; ++It)
		{
			if (IsValid(*It))
			{
				OasisActor = *It;
				break;
			}
		}
	}

	FOrbitalKeplerOrbit Orbit = MakeDefaultOrbit2Oasis();
	if (OasisActor && OasisActor->bUseOrbit)
	{
		Orbit = OasisActor->Orbit;
	}

	const FTransform InitT = InitialOrbitPose(Orbit, Stage.GetSunLocation());
	AOrbitalOrbitPivot* Pivot = SpawnPivot(InitT);
	if (!Pivot) return;
	BeginBodyBuild(Pivot);

	FVector Scale = FVector::OneVector;
	if (OasisActor)
	{
		OasisActor->EnsureMovableHierarchy();
		OasisActor->SetActorLocationAndRotation(
			InitT.GetLocation(), InitT.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
		OasisActor->AttachToActor(Pivot, FAttachmentTransformRules::KeepWorldTransform);
		Scale = OasisActor->GetActorScale3D().GetAbs();
		TArray<AActor*> Children;
		OasisActor->GetAttachedActors(Children);
		for (AActor* Child : Children)
		{
			if (auto* Hall = Cast<AOrbitalOasisHall>(Child))
			{
				OasisActor->HallBase = Hall;
				Hall->PrepareForPlay(*OasisActor);
				break;
			}
		}
		if (OasisActor->MeadowStreamer)
		{
			BuildOasisRuins(*OasisActor->MeadowStreamer, Scale);
		}
	}

	// Capture the outer 180 m cylinder band for radial walking, jumping, Hall roof and ruins;
	// keep a 540 m-diameter central 0G corridor around the daylight truss and -X airlock mouth.
	AOrbitalGravityZone* Field = Zone();
	if (Field)
	{
		Field->Tags.Add(TEXT("Orbital_Oasis"));
		Field->ConfigureRingZone(
			27000. * Scale.Y,
			45400. * Scale.Y,
			91000. * Scale.X,
			0.80f,
			5,
			TEXT("奥尼尔生态筒"),
			Hues[Mint]);
	}

	Frame = FTransform::Identity;
	Target(FVector(-24000.0, 18000.0, 18000.0), Mint);
	Target(FVector(18000.0, -18000.0, 18000.0), Cyan);

	Frame = FTransform(FRotator(0.f, -24.f, 18.f), FVector(-118000.f, 12500.f, 11000.f));
	Satellite(FRandomStream(Seed ^ 0x5322), false, 1);

	FlushBody(Pivot);

	FOrbitalBodyRuntime Runtime;
	Runtime.BodyIndex = Stage.Bodies.Num();
	Runtime.BodyKind = EOrbitalBodyKind::BarrelStation;
	Runtime.Label = TEXT("奥尼尔生态筒");
	Runtime.AccentColor = Hues[Mint];
	Runtime.Orbit = Orbit;
	Runtime.Pivot = Pivot;
	Runtime.PrimaryActor = OasisActor;
	Runtime.PrimaryZone = Field;
	if (Field) Runtime.Zones.Add(Field);
	Runtime.bCylindricalFrame = true;
	Runtime.CylinderHalfLength = 122000.f * float(Scale.X);
	Runtime.FrameCaptureRadius = 64000.f * float(Scale.Y);
	Runtime.PrevTransform = InitT;
	Runtime.CurrTransform = InitT;
	Stage.Bodies.Add(MoveTemp(Runtime));
}

void FOrbitalBuilder::BuildOrbit3Glacier(int32 Seed)
{
	AOrbitalPlanetActor* GlacierActor = nullptr;
	if (UWorld* World = Stage.GetWorld())
	{
		for (TActorIterator<AOrbitalPlanetActor> It(World); It; ++It)
		{
			if (IsValid(*It) && It->bIceWorld)
			{
				GlacierActor = *It;
				break;
			}
		}
	}

	FOrbitalKeplerOrbit Orbit = MakeDefaultOrbit3Glacier();
	float Radius = float(OrbitalGlacierSite::ReferenceRadius * 100.);
	float OuterRadius = float(OrbitalGlacierSite::OuterRadiusM * 100.);
	float Relief = 2484.f;
	int32 Steps = 128;
	float GravityScale = 1.15f;
	int32 Priority = 3;
	FString Label = TEXT("冰川星");
	FString HeightFile = TEXT("glacier.u16");
	FLinearColor Accent = Hues[Cyan];
	bool bHasDust = true;
	const auto* Defaults = GetDefault<AOrbitalPlanetActor>();
	const float DefaultScale = Radius / Defaults->SurfaceRadius;
	float DustIn = Defaults->GetLocalDustInner() * DefaultScale;
	float DustOut = Defaults->GetLocalDustOuter() * DefaultScale;
	FRotator DustRot = Defaults->DustRingRotation;
	int32 ObsCount = 2;

	if (GlacierActor)
	{
		GlacierActor->ConsumeForRuntime();
		Radius = GlacierActor->GetEffectiveRadius();
		OuterRadius = GlacierActor->GetEffectiveOuterRadius();
		Relief = GlacierActor->GetEffectiveRelief();
		Steps = GlacierActor->GetClampedSteps();
		GravityScale = GlacierActor->GravityScale;
		Priority = GlacierActor->GravityPriority;
		Label = GlacierActor->PlanetLabel;
		HeightFile = GlacierActor->HeightFile;
		Accent = GlacierActor->AccentColor;
		bHasDust = GlacierActor->bHasDustRing;
		DustIn = GlacierActor->GetEffectiveDustInner();
		DustOut = GlacierActor->GetEffectiveDustOuter();
		DustRot = GlacierActor->DustRingRotation;
		ObsCount = FMath::Clamp(GlacierActor->ObservatoryCount, 2, 2);
		if (GlacierActor->bUseOrbit)
		{
			Orbit = GlacierActor->Orbit;
		}
	}

	const FTransform InitT = InitialOrbitPose(Orbit, Stage.GetSunLocation());
	AOrbitalOrbitPivot* Pivot = SpawnPivot(InitT);
	if (!Pivot) return;
	BeginBodyBuild(Pivot);

	if (GlacierActor)
	{
		GlacierActor->SetActorLocationAndRotation(InitT.GetLocation(), InitT.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
	}

	AOrbitalGravityZone* Field = Zone();
	if (!Field) return;
	Field->ConfigureSphereZone(Radius, OuterRadius, GravityScale, Priority, Label, Accent);
	TSharedRef<FOrbitalTerrain> GlacierTerrain = MakeShared<FOrbitalTerrain>();
	GlacierTerrain->Load(*HeightFile, Relief);
	GlacierTerrain->PrepareGlacierSite(Radius);
	Field->SetSurfaceOffsetProvider(
		[GlacierTerrain](const FVector& Unit) { return GlacierTerrain->Offset(Unit); },
		GlacierTerrain->HasRift());

	auto* Mesh = NewObject<UOrbitalTerrainMesh>(Pivot);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetupAttachment(Pivot->GetRootComponent());
	Mesh->SetRelativeLocation(FVector::ZeroVector);
	Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Mesh->SetCanEverAffectNavigation(false);
	GlacierTerrain->Build(*Mesh, Radius, Steps, true);
	if (auto* Strata = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_OrbitalStrata.M_OrbitalStrata")))
	{
		auto* Surface = UMaterialInstanceDynamic::Create(Strata, Pivot);
		ApplyOrbitalStrataMaterialParams(Surface, true);
		Mesh->SetMaterial(0, Surface);
	}
	Mesh->RegisterComponent();

	const float GlacierGroundRadius = Field->GetSurfaceRadiusAt(OrbitalGlacierSite::SiteNormal);
	OrbitalGlacierSite::Build(*Pivot->GetRootComponent(), Radius, GlacierGroundRadius, *Mesh, false);
	auto* Ocean = OrbitalGlacierOcean::Build(*Mesh, Radius, false);
	if (UWorld* World = Stage.GetWorld())
	{
		FActorSpawnParameters AtmoParams;
		AtmoParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (auto* Atmo = World->SpawnActor<AOrbitalGlacierAtmosphere>(InitT.GetLocation(), InitT.Rotator(), AtmoParams))
		{
			Atmo->AttachToActor(Pivot, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
			Atmo->Configure(Radius, GlacierGroundRadius, OuterRadius);
			Atmo->BindOcean(Ocean);
			Atmo->Update(0.0, Stage.GetSunLocation(), FVector::ZeroVector);
			Stage.GlacierAtmosphere = Atmo;
		}
	}

	if (bHasDust && DustOut > DustIn + 10.f)
	{
		DustRing(Pivot, FVector::ZeroVector, DustIn, DustOut, Radius, DustRot);
		Field->ConfigureDustRing(
			DustRot.Quaternion().GetAxisZ(),
			DustIn,
			DustOut,
			0.065f,
			float(OrbitalDustRing::HalfThickness(Radius)),
			float(OrbitalDustRing::GravityReach(Radius)));
	}

	for (int32 I = 0; I < ObsCount; ++I)
	{
		const FVector Up = I == 0 ? FVector::UpVector : -FVector::UpVector;
		Frame = FTransform(FQuat::FindBetweenNormals(FVector::UpVector, Up), Up * Field->GetSurfaceRadiusAt(Up));
		Observatory(Cyan, FRandomStream((Seed ^ 0x7100) + I * 37), true);
	}

	const auto& MonolithDirs = OrbitalGlacierOcean::Monoliths;
	for (int32 M = 0; M < int32(UE_ARRAY_COUNT(MonolithDirs)); ++M)
	{
		PlanetMonolith(*Field, MonolithDirs[M], Cyan, FRandomStream((Seed ^ 0x7300) + M * 53));
	}

	Frame = FTransform(FRotator(0.f, 32.f, 22.f), FVector(OuterRadius + 3000.f, 8000.f, 11000.f));
	Satellite(FRandomStream(Seed ^ 0x5333), false, 2);

	FlushBody(Pivot);

	FOrbitalBodyRuntime Runtime;
	Runtime.BodyIndex = Stage.Bodies.Num();
	Runtime.BodyKind = EOrbitalBodyKind::Planet;
	Runtime.Label = Label;
	Runtime.AccentColor = Accent;
	Runtime.Orbit = Orbit;
	Runtime.Pivot = Pivot;
	Runtime.PrimaryActor = GlacierActor;
	Runtime.PrimaryZone = Field;
	Runtime.Zones.Add(Field);
	Runtime.FrameCaptureRadius = (bHasDust ? FMath::Max(OuterRadius, DustOut) : OuterRadius) + 6500.f;
	Runtime.bCylindricalFrame = false;
	Runtime.PrevTransform = InitT;
	Runtime.CurrTransform = InitT;
	Stage.Bodies.Add(MoveTemp(Runtime));
}

void FOrbitalBuilder::BuildOrbit4Meridian(int32 Seed)
{
	AStaticMeshActor* MeridianActor = nullptr;
	if (UWorld* World = Stage.GetWorld())
	{
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
		{
			if (IsValid(*It) && It->ActorHasTag(TEXT("Orbital_Meridian")))
			{
				MeridianActor = *It;
				break;
			}
		}
	}

	FOrbitalKeplerOrbit Orbit = MakeDefaultOrbit4Meridian();
	if (MeridianActor)
	{
		if (const UOrbitalOrbitComponent* OrbitComp = MeridianActor->FindComponentByClass<UOrbitalOrbitComponent>())
		{
			Orbit = OrbitComp->Orbit;
		}
	}
	// 子午环站固定为径向姿态：局部 +X 背离恒星、-X 长桁架端始终对准恒星。
	// 旧地图若保存了 prograde 姿态参数也在此强制覆盖，只保留绕桁架轴的滚转相位与自转速度。
	Orbit.bProgradeAttitude = false;
	Orbit.bRadialAttitude = true;
	Orbit.TiltPitchDeg = 0.f;
	Orbit.TiltRollDeg = 0.f;
	Orbit.AttitudeOffset = FRotator(0.f, 0.f, Orbit.AttitudeOffset.Roll);

	const FTransform InitT = InitialOrbitPose(Orbit, Stage.GetSunLocation());
	AOrbitalOrbitPivot* Pivot = SpawnPivot(InitT);
	if (!Pivot) return;
	BeginBodyBuild(Pivot);

	FVector Scale = FVector::OneVector;
	if (MeridianActor)
	{
		TInlineComponentArray<UOrbitalPillarLinks*> PreviewLinks(MeridianActor);
		for (UOrbitalPillarLinks* Comp : PreviewLinks)
		{
			if (IsValid(Comp))
			{
				Comp->DestroyComponent();
			}
		}
		if (UStaticMeshComponent* Hull = MeridianActor->GetStaticMeshComponent())
		{
			Hull->SetMobility(EComponentMobility::Movable);
			Hull->SetCanEverAffectNavigation(false);
			Hull->SetGenerateOverlapEvents(false);
		}
		MeridianActor->SetActorLocationAndRotation(
			InitT.GetLocation(), InitT.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
		MeridianActor->AttachToActor(Pivot, FAttachmentTransformRules::KeepWorldTransform);
		Scale = MeridianActor->GetActorScale3D().GetAbs();
	}

	Stage.MeridianZiplines = UOrbitalPillarLinks::CreateForMeridian(Pivot->GetRootComponent(), Scale, false);

	TArray<TWeakObjectPtr<AOrbitalGravityZone>> MeridianZones;
	const auto AddDeck = [&](double Roof, double Floor, double HalfWidth, const TCHAR* Name)
	{
		Frame = FTransform::Identity;
		if (AOrbitalGravityZone* Field = Zone())
		{
			Field->ConfigureRingZone(
				Roof * Scale.Y,
				Floor * Scale.Y,
				HalfWidth * Scale.X,
				.86f * Floor / 68600.,
				5,
				Name,
				FLinearColor(0.88f, 0.93f, 1.0f));
			MeridianZones.Add(Field);
		}
	};
	AddDeck(66400., 68600., 2000., TEXT("子午外环"));
	AddDeck(34100., 35300., 1200., TEXT("子午内环"));

	// Three tactical beacon cores around Meridian's wheel & docking spindles.
	Frame = FTransform::Identity;
	Target(FVector(-160000.0, 0.0, 5200.0), Violet);
	Target(FVector(0.0, 50500.0, 0.0), Cyan);
	Target(FVector(88000.0, 0.0, 5200.0), Amber);

	Frame = FTransform(FRotator(0.f, -15.f, 24.f), FVector(-198000.f, 14000.f, 9000.f));
	Satellite(FRandomStream(Seed ^ 0x5344), false, 0);

	FlushBody(Pivot);

	FOrbitalBodyRuntime Runtime;
	Runtime.BodyIndex = Stage.Bodies.Num();
	Runtime.BodyKind = EOrbitalBodyKind::WheelStation;
	Runtime.Label = TEXT("子午环站");
	Runtime.AccentColor = FLinearColor(0.88f, 0.93f, 1.0f);
	Runtime.Orbit = Orbit;
	Runtime.Pivot = Pivot;
	Runtime.PrimaryActor = MeridianActor;
	Runtime.PrimaryZone = MeridianZones.Num() > 0 ? MeridianZones[0] : nullptr;
	Runtime.Zones = MoveTemp(MeridianZones);
	Runtime.bCylindricalFrame = true;
	Runtime.CylinderHalfLength = 190000.f * float(Scale.X);
	Runtime.FrameCaptureRadius = 86000.f * float(Scale.Y);
	Runtime.PrevTransform = InitT;
	Runtime.CurrTransform = InitT;
	Stage.Bodies.Add(MoveTemp(Runtime));
}

// Branch into paired outriggers. Only the parent bears collision.
void FOrbitalBuilder::Rib(FVector Base, double Height, double Width, int32 Depth)
{
	Box(Depth ? Ivory : Gold, Base + FVector(0,0,Height*.5), {Width,Width,Height}, Depth == 2);
	if (!Depth) return;
	Box(Basalt, Base + FVector(0,0,Height*.78), {2.4*Width,.84*Width,.22*Height});
	for (double S : {-1.,1.})
		Rib(Base + FVector(S*Width,0,.84*Height), Height*.59, Width*.48, Depth-1);
}

void FOrbitalBuilder::Satellite(FRandomStream Stream, bool bObjective, int32 Index)
{
	const int32 Archetype = (Index + Stream.RandRange(0, 2)) % 3;
	const EFinish Light = Stream.RandRange(0,1) ? Amber : Cyan;

	if (Archetype == 1)
	{
		// Glass Observation Pod: transparent observation cube framed in stepped brutalist ribs + fractal core.
		Box(Basalt, {0,0,-108}, {226,226,44}, true);
		Box(Ivory, {0,0,108}, {226,226,44}, true);
		Box(Glass, {0,0,0}, {184,184,172}, true);
		Kit(Fractal, {0,0,0}, FVector(1.45), FRotator(0, Stream.FRandRange(0.f,180.f), 20).Quaternion());
		for (double SX : {-1.,1.})
		for (double SY : {-1.,1.})
		{
			Box(Ivory, {SX*96,SY*96,0}, {28,28,184}, true);
			Box(Gold, {SX*106,SY*106,0}, {10,10,174});
		}
		for (double S : {-1.,1.})
		{
			Box(Ivory, {0,S*220,0}, {36,210,36}, true);
			Box(Gold, {0,S*330,0}, {18,90,64});
			Kit(Tetra, {0,S*385,0}, FVector(0.42), FRotator(0, 45*S, 15).Quaternion());
		}
		PanelFace(Basalt, {0,0,-130}, {0,0,-1}, FVector::ForwardVector, -100, -100, 200, 200, 18., 110., Stream);
		Lamp({0,0,0}, Light);
	}
	else if (Archetype == 2)
	{
		// Brutalist Relay Monolith: vertical fluted spire + cantilevered glass/gold wings + arch crown.
		const double H = Stream.FRandRange(340.f, 440.f);
		Box(Basalt, {0,0,-80}, {184,184,130}, true);
		Box(Ivory, {0,0,40}, {132,132,H*.55}, true);
		for (int32 D = 0; D < 4; ++D)
		{
			const FVector N = D % 2 ? FVector(0, D == 1 ? 1 : -1, 0) : FVector(D == 0 ? 1 : -1, 0, 0);
			PanelFlutes(Ivory, N*66 + FVector(0,0,40), N, FVector::UpVector, 108, H*.48, 12., 120., Stream);
		}
		for (double S : {-1.,1.})
		{
			Box(Gold, {S*195,0,20}, {240,28,22});
			Box(Glass, {S*215,0,20}, {190,120,8}, true);
			Box(Light, {S*315,0,20}, {10,110,16});
		}
		Kit(Arch, {0,0,-145}, FVector(0.32), FRotator(180, 90, 0).Quaternion());
		Kit(Tetra, {0,0,40+H*.28+70}, FVector(0.46), FRotator(18, Stream.FRandRange(0.f,180.f), 0).Quaternion());
	}
	else
	{
		// Fractal Solar Array: tiered solar wings + brutalist panel bus + sensor prism.
		const int32 Panels = Stream.RandRange(2,4);
		const double Reach = 116 + 98*Panels;
		Box(Basalt, {}, {216,208,246}, true);
		Box(Gold, {}, {227,221,42});
		Box(Light, {0,0,127}, {128,128,9});
		Box(Glass, {118,0,0}, {14,136,128}, true);
		PanelFace(Ivory, {-108,0,0}, -FVector::ForwardVector, FVector::UpVector, -92, -108, 184, 216, 16., 110., Stream);
		for (double S : {-1.,1.})
		{
			Box(Ivory, {0,S*(Reach+100)*.5,0}, {42,Reach-100,32}, true);
			for (int32 I = 0; I < Panels; ++I)
			{
				const double Y = S*(168+I*98);
				const double Length = 278 - 30*I;
				Box(Basalt, {0,Y,0}, {Length,89,17}, true);
				for (double Edge : {-1.,1.})
				{
					Box(Gold, {0,Y+Edge*43,0}, {Length,4,22});
					for (int32 K = 0; K < 3; ++K)
						Box(Light, {Edge*Length*(.16+.12*K),Y,0}, {3,76,20});
				}
			}
		}
		const FTransform Body = Frame;
		Frame = FTransform(FQuat(FVector::ForwardVector, UE_PI), FVector(0,0,-119)) * Body;
		Rib({}, Stream.RandRange(125,215), 73, 2);
		Frame = Body;
		Kit(Tetra, {0,0,-195}, FVector(0.38));
	}
	if (bObjective) Target({0,0,332}, Light);
}
