#include "Orbital/OrbitalGlacierSite.h"
#include "Orbital/OrbitalLocalISM.h"
#include "Core/ERLog.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace OrbitalGlacierSite
{
namespace
{
	double QuinticSmooth(double U)
	{
		U = FMath::Clamp(U, 0.0, 1.0);
		return U * U * U * (10.0 + U * (-15.0 + 6.0 * U));
	}

	struct FBatch
	{
		UStaticMesh* Mesh = nullptr;
		TArray<FTransform> Parts;

		explicit FBatch(const TCHAR* Path = TEXT("/Engine/BasicShapes/Cube.Cube"))
			: Mesh(LoadObject<UStaticMesh>(nullptr, Path)) {}

		void Add(FVector Centre, FVector Size, FQuat Rotation = FQuat::Identity)
		{
			if (!Mesh) return;
			const FBox Bounds = Mesh->GetBoundingBox();
			const FVector Scale = Size / Bounds.GetSize();
			Parts.Emplace(Rotation, Centre - Rotation.RotateVector(Bounds.GetCenter() * Scale), Scale);
		}
	};
}

FGlacierTideState EvaluateTide(double SimTimeSeconds)
{
	double T = FMath::Fmod(SimTimeSeconds, TidePeriodSeconds);
	if (T < 0.0) T += TidePeriodSeconds;

	FGlacierTideState S;
	S.CycleTime = T;

	if (T < 60.0)
	{
		S.Phase = 0;
		S.TideAlpha = 0.0;
		S.VerticalFlow = 0.f;
		S.StormAlpha = 0.08f;
	}
	else if (T < 95.0)
	{
		const double U = (T - 60.0) / 35.0;
		S.Phase = 1;
		S.TideAlpha = QuinticSmooth(U);
		S.VerticalFlow = float(FMath::Sin(UE_DOUBLE_PI * U));
		S.StormAlpha = float(FMath::Lerp(0.08, 0.85, S.TideAlpha));
	}
	else if (T < 135.0)
	{
		const double U = (T - 95.0) / 40.0;
		S.Phase = 2;
		S.TideAlpha = 1.0;
		S.VerticalFlow = 0.f;
		S.StormAlpha = float(0.85 + 0.15 * FMath::Sin(UE_DOUBLE_PI * U));
	}
	else
	{
		const double U = (T - 135.0) / 45.0;
		const double Ease = QuinticSmooth(U);
		S.Phase = 3;
		S.TideAlpha = 1.0 - Ease;
		S.VerticalFlow = -float(FMath::Sin(UE_DOUBLE_PI * U));
		S.StormAlpha = float(FMath::Lerp(0.85, 0.08, Ease));
	}

	S.TideHeightM = FMath::Lerp(LowTideHeightM, HighTideHeightM, S.TideAlpha);
	return S;
}

FGlacierAtmosphereSample SampleAtmosphere(
	const FVector& PlanetLocalCm,
	double SurfaceRadiusCm,
	double GroundRadiusCm,
	double OuterRadiusCm,
	double SimTimeSeconds)
{
	FGlacierAtmosphereSample Out;
	const double DistCm = PlanetLocalCm.Size();
	if (DistCm >= OuterRadiusCm || DistCm < 100.0)
	{
		return Out;
	}

	const double Unit = SurfaceRadiusCm / ReferenceRadius;
	const double OuterBlend = 1.0 - FMath::SmoothStep(OuterRadiusCm - 65.0 * Unit, OuterRadiusCm, DistCm);
	if (OuterBlend <= KINDA_SMALL_NUMBER)
	{
		return Out;
	}

	Out.bInAtmosphere = true;
	Out.DensityAlpha = float(OuterBlend);
	Out.DragRate = float(0.65 * OuterBlend);

	const FTransform Site = Frame(GroundRadiusCm, SurfaceRadiusCm);
	const FVector SiteLocal = Site.InverseTransformPosition(PlanetLocalCm);

	// Sheltered leeward pad & enclosed ice plain ruin.
	const double LeewardDist2D = FVector2D::Distance(FVector2D(SiteLocal.X, SiteLocal.Y), FVector2D(LeewardPad.X, LeewardPad.Y));
	const double LeewardZ = (SiteLocal.Z >= -4.0 && SiteLocal.Z <= 22.0)
		? (1.0 - FMath::SmoothStep(14.0, 22.0, SiteLocal.Z))
		: 0.0;
	const double LeewardShelter = (SiteLocal.Z >= -4.0)
		? (1.0 - FMath::SmoothStep(12.0, 22.0, LeewardDist2D)) * LeewardZ
		: 0.0;

	const double RuinDist2D = FVector2D::Distance(FVector2D(SiteLocal.X, SiteLocal.Y), FVector2D(IceRuin.X, IceRuin.Y));
	const double RuinZ = (SiteLocal.Z >= -4.0 && SiteLocal.Z <= 12.0)
		? (1.0 - FMath::SmoothStep(7.0, 12.0, SiteLocal.Z))
		: 0.0;
	const double RuinShelter = (SiteLocal.Z >= -4.0)
		? (1.0 - FMath::SmoothStep(6.5, 12.0, RuinDist2D)) * RuinZ
		: 0.0;

	Out.ShelterAlpha = float(FMath::Max(LeewardShelter, RuinShelter));

	const FGlacierTideState Tide = EvaluateTide(SimTimeSeconds);
	const FVector Up = PlanetLocalCm / DistCm;
	const FVector Tangent = (SiteNormal ^ Up).GetSafeNormal();
	const double EyeDot = Up | SiteNormal;
	const double EyeFactor = FMath::SmoothStep(0.82, 0.96, EyeDot);

	// Tangential circulation around the storm eye (cm/s).
	const double TangentialSpeedCm = (3.5 + 11.5 * double(Tide.StormAlpha)) * 100.0;
	FVector Wind = Tangent * TangentialSpeedCm;

	// Radial updraft (rising tide) or downdraft (receding tide) inside the eye column.
	const double VertScaleM = Tide.VerticalFlow > 0.f ? 14.0 : 10.0;
	Wind += Up * (VertScaleM * double(Tide.VerticalFlow) * EyeFactor * 100.0);

	// Deterministic bounded gentle turbulence (never touches gameplay RNG).
	const double Phase = SimTimeSeconds * 0.45;
	const double TurbX = FMath::Sin(PlanetLocalCm.Y * 0.00045 + Phase);
	const double TurbY = FMath::Cos(PlanetLocalCm.Z * 0.00041 - Phase * 0.77);
	const double TurbZ = FMath::Sin(PlanetLocalCm.X * 0.00039 + Phase * 0.63);
	Wind += FVector(TurbX, TurbY, TurbZ).GetClampedToMaxSize(1.0) * 150.0;

	Out.WindVelocityLocalCm = Wind * (OuterBlend * (1.0 - double(Out.ShelterAlpha)));
	return Out;
}

TArray<FVector> RetreatStairPath()
{
	// Continuous wraparound exterior staircase hugging MainTower at radius 14.5m from Z=6 to CloudPad (Z=74).
	// Every ramp leg runs strictly edge-to-edge (~36 deg) with zero overlap inside flat landings.
	return {
		{14.5, 14.5, 6.},
		{14.5, 11.4, 6.},
		{14.5, -11.4, 23.},
		{14.5, -14.5, 23.},
		{11.4, -14.5, 23.},
		{-11.4, -14.5, 40.},
		{-14.5, -14.5, 40.},
		{-14.5, -11.4, 40.},
		{-14.5, 11.4, 57.},
		{-14.5, 14.5, 57.},
		{-17.6, 14.5, 57.},
		{-34.9, 14.5, 74.},
		{-38., 14.5, 74.},
		{-38., 11.0, 74.}
	};
}

void Build(USceneComponent& Parent, float SurfaceRadiusCm, float GroundRadiusCm, float OuterRadiusCm, bool bPreview)
{
	AActor* Owner = Parent.GetOwner();
	if (!Owner) return;

	const FTransform Site = Frame(GroundRadiusCm, SurfaceRadiusCm);
	const EObjectFlags Flags = bPreview ? (RF_Transient | RF_DuplicateTransient | RF_TextExportTransient) : RF_Transient;

	auto Install = [&](FBatch& Batch, UMaterialInterface* Material, bool bBlocks)
	{
		if (!Batch.Mesh || Batch.Parts.IsEmpty()) return;
		auto* ISM = NewObject<UOrbitalLocalISM>(Owner, NAME_None, Flags);
#if WITH_EDITORONLY_DATA
		ISM->bIsEditorOnly = bPreview;
#endif
		ISM->ComponentTags.Add(TEXT("GlacierSite"));
		ISM->SetMobility(EComponentMobility::Movable);
		ISM->SetupAttachment(&Parent);
		ISM->SetStaticMesh(Batch.Mesh);
		if (Material) ISM->SetMaterial(0, Material);
		ISM->SetCanEverAffectNavigation(false);
		ISM->SetGenerateOverlapEvents(false);
		ISM->SetCollisionProfileName(bBlocks && !bPreview ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
		ISM->SetAffectDistanceFieldLighting(false);
		ISM->SetVisibleInRayTracing(false);
		ISM->SetCastShadow(bBlocks);
		for (FTransform& Part : Batch.Parts) Part = Part * Site;
		ISM->AddInstances(Batch.Parts, false, false, false);
		ISM->RegisterComponent();
	};

	auto Finish = [Owner](const TCHAR* Path) -> UMaterialInstanceDynamic*
	{
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, Path);
		if (!Base) UE_LOG(LogERWFC, Error, TEXT("[Orbital] Missing Glacier finish %s"), Path);
		return Base ? UMaterialInstanceDynamic::Create(Base, Owner) : nullptr;
	};

	auto* Obsidian = Finish(TEXT("/Game/Orbital/Materials/M_OrbitalAshlar.M_OrbitalAshlar"));
	if (Obsidian)
	{
		Obsidian->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.028f, .042f, .062f));
		Obsidian->SetScalarParameterValue(TEXT("Roughness"), .30f);
	}
	auto* FrostStone = Finish(TEXT("/Game/Orbital/Materials/M_OrbitalPrecast.M_OrbitalPrecast"));
	if (FrostStone) FrostStone->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.68f, .78f, .86f));
	auto* TrimMat = Finish(TEXT("/Game/Orbital/Materials/M_OrbitalInlay.M_OrbitalInlay"));
	if (TrimMat) TrimMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.42f, .64f, .76f));
	auto* CyanGlow = Finish(TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow"));
	if (CyanGlow)
	{
		CyanGlow->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(.22f, .88f, 1.f));
		CyanGlow->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(.06f, .40f, .78f));
		CyanGlow->SetScalarParameterValue(TEXT("EmissiveStrength"), 3.2f);
		CyanGlow->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
	}
	auto* IceRockMat = Finish(TEXT("/Game/RockEnv_Pack/Instancials/Rock/MI_Rock_2.MI_Rock_2"));
	if (IceRockMat)
	{
		IceRockMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.52f, .74f, .88f));
		IceRockMat->SetScalarParameterValue(TEXT("Texture UV"), 4.f);
	}

	FBatch Dark, Pale, Trim, Beacon;
	FBatch IceTall(TEXT("/Game/RockEnv_Pack/Meshes/Cliff_Rocks/SM_Cliff_Rock_4.SM_Cliff_Rock_4"));
	FBatch IceWide(TEXT("/Game/RockEnv_Pack/Meshes/Cliff_Rocks/SM_Cliff_Rock_9.SM_Cliff_Rock_9"));
	FBatch IceSlab(TEXT("/Game/RockEnv_Pack/Meshes/Cliff_Rocks/SM_Cliff_Rock_3.SM_Cliff_Rock_3"));

	auto Ramp = [&](FVector From, FVector To, double Width)
	{
		const FVector D = To - From;
		const FQuat Q = FRotationMatrix::MakeFromXZ(D, FVector::UpVector).ToQuat();
		const FVector Mid = (From + To) * .5;
		Dark.Add(Mid - Q.GetAxisZ() * .7, {D.Size() + .4, Width, 1.4}, Q);
		for (double Side : {-1., 1.})
		{
			Beacon.Add(Mid + Q.RotateVector({0., (Width * .5 - .18) * Side, .04}), {D.Size(), .1, .07}, Q);
		}
	};

	// 1. Cloud-Top Safe Iceberg Pad (Z = 74m, 6m above high tide) + approach gate + skybridge.
	Dark.Add(CloudPad - FVector(0., 0., 2.), {24., 24., 4.});
	IceWide.Add(CloudPad - FVector(0., 0., 14.), {26., 24., 22.});
	IceTall.Add(CloudPad - FVector(0., 0., 28.), {15., 14., 22.});
	for (double SX : {-1., 1.})
	for (double SY : {-1., 1.})
	{
		Beacon.Add(CloudPad + FVector(SX * 10.5, SY * 10.5, .06), {2.2, 2.2, .12});
		Trim.Add(CloudPad + FVector(SX * 11.4, SY * 11.4, -.5), {.8, .8, 3.2});
	}
	for (double Side : {-1., 1.})
	{
		// Tall approach gate pylons framing the -X braking corridor.
		Dark.Add(CloudPad + FVector(-11.2, Side * 8.8, 9.), {1.8, 2.2, 18.});
		Beacon.Add(CloudPad + FVector(-10.2, Side * 8.8, 9.), {.18, .35, 17.2});
		Trim.Add(CloudPad + FVector(-11.2, Side * 8.8, 18.4), {2.4, 2.8, .9});
	}
	// Skybridge connecting CloudPad (+X edge -26) to MainTower upper terrace (-7).
	Dark.Add({-16.5, 0., 73.2}, {19.4, 6.4, 1.6});
	for (double Side : {-1., 1.})
	{
		Beacon.Add({-16.5, Side * 3.0, 74.05}, {19.0, .14, .08});
		Trim.Add({-16.5, Side * 3.2, 72.1}, {19.0, .35, .6});
	}

	// 2. Main Black Tower (Z = -10..104m) with glowing waterline刻度 bars every 8m.
	Dark.Add({0., 0., 47.}, {14., 14., 114.});
	Dark.Add({0., 0., 106.5}, {9.5, 9.5, 5.});
	Beacon.Add({0., 0., 110.5}, {2.6, 2.6, 3.5});
	// Upper landing ring terrace at Z=74m (wraps around tower sides for skybridge + retreat stair).
	Dark.Add({-8.2, 0., 73.2}, {4.4, 10., 1.6});
	for (double Z = 16.; Z <= 88.1; Z += 8.)
	{
		const bool bMajor = FMath::IsNearlyEqual(FMath::Fmod(Z, 24.), 0., 0.1) || FMath::IsNearlyEqual(Z, 72., 0.1);
		const double BarH = bMajor ? .55 : .28;
		const double BarW = bMajor ? 10.6 : 6.4;
		for (int32 D = 0; D < 4; ++D)
		{
			const FQuat Q(FVector::UpVector, D * UE_HALF_PI);
			Beacon.Add(Q.RotateVector({7.08, 0., Z}), {.14, BarW, BarH}, Q);
		}
	}
	// Wraparound retreat staircase (always walkable back to CloudPad even during high tide).
	const TArray<FVector> Stair = RetreatStairPath();
	Dark.Add({14.5, 14.5, 5.2}, {6.2, 6.2, 1.6});
	Dark.Add({14.5, -14.5, 22.2}, {6.2, 6.2, 1.6});
	Dark.Add({-14.5, -14.5, 39.2}, {6.2, 6.2, 1.6});
	Dark.Add({-14.5, 14.5, 56.2}, {6.2, 6.2, 1.6});
	Dark.Add({-38., 14.5, 73.2}, {6.2, 6.2, 1.6}); // north arrival lip flush with CloudPad
	Ramp(Stair[1], Stair[2], 4.4);
	Ramp(Stair[4], Stair[5], 4.4);
	Ramp(Stair[7], Stair[8], 4.4);
	Ramp(Stair[10], Stair[11], 4.4);

	// 3. Cross-Bridge (Z = 38m) & Second Tower (44, 0, Z = -10..60m).
	Dark.Add({22., 0., 37.}, {30.6, 6.4, 2.});
	for (double Side : {-1., 1.})
	{
		Beacon.Add({22., Side * 3.02, 38.05}, {29.6, .16, .09});
		Trim.Add({22., Side * 3.3, 35.6}, {29.6, .4, 1.2});
	}
	for (double X = 12.; X <= 32.1; X += 10.)
	{
		Pale.Add({X, 0., 40.5}, {1.6, 7.6, 5.2});
		Trim.Add({X, 0., 43.3}, {2.0, 8.2, .5});
	}
	Dark.Add({44., 0., 25.}, {14., 14., 70.});
	Pale.Add({44., 0., 37.}, {16., 16., 2.}); // deck lip at Z=38
	Beacon.Add({44., 0., 61.5}, {3.2, 3.2, 2.6});
	for (double Z = 20.; Z <= 52.1; Z += 8.)
	{
		Beacon.Add({36.9, 0., Z}, {.14, 7.4, .32});
	}

	// 4. Sunken City District (Z = 0..32m), colonnades, ice pillars & Long Grand Stair.
	Pale.Add(CityPlaza - FVector(0., 0., 4.), {26., 22., 8.});
	Pale.Add({22., -16., 2.}, {22., 18., 8.});
	// Connect MainTower/CityPlaza to the south block.
	Dark.Add({18., 1., 5.2}, {8., 18., 1.6});
	for (int32 I = 0; I < 4; ++I)
	{
		const double X = 9. + I * 6.;
		Pale.Add({X, 27., 13.}, {2.2, 2.4, 14.});
		Trim.Add({X, 27., 20.4}, {2.6, 2.8, .7});
		Pale.Add({X, -23., 13.}, {2.2, 2.4, 14.});
	}
	Pale.Add({18., 27., 20.9}, {22., 3.2, 1.4});
	Pale.Add({18., -23., 20.9}, {22., 3.2, 1.4});
	Beacon.Add({18., 25.3, 19.6}, {20., .16, .22});
	Beacon.Add({18., -21.3, 19.6}, {20., .16, .22});
	// Grand Stair descending from south city block (18, -24, 6) to ice plain (18, -36, 0).
	Ramp({18., -24., 6.}, {18., -36., 0.}, 6.4);
	// Decorative ice pillars around the sunken city perimeter.
	IceTall.Add({-16., 24., 12.}, {10., 9., 38.}, FRotator(6., 22., -4.).Quaternion());
	IceTall.Add({56., 24., 14.}, {11., 10., 42.}, FRotator(-5., -18., 7.).Quaternion());
	IceTall.Add({58., -24., 10.}, {9., 8., 32.}, FRotator(4., 37., 3.).Quaternion());

	// 5. Leeward Safe Landing Pad (wind-sheltered!) at (-24, -26, 6).
	Dark.Add(LeewardPad - FVector(0., 0., 4.), {22., 22., 8.});
	for (double SX : {-1., 1.})
	for (double SY : {-1., 1.})
	{
		Beacon.Add(LeewardPad + FVector(SX * 9.6, SY * 9.6, .06), {2.0, 2.0, .12});
	}
	// Curved basalt-and-ice windbreak wall on the windward (+X / -Y exposed) side.
	Dark.Add(LeewardPad + FVector(-10.2, 0., 9.), {1.8, 22., 18.});
	IceSlab.Add(LeewardPad + FVector(-12.2, 0., 7.), {4.5, 21., 17.});
	Beacon.Add(LeewardPad + FVector(-9.2, 0., 16.2), {.16, 16., .3});
	// Walkable causeway linking LeewardPad toward the main tower base.
	Ramp(LeewardPad + FVector(10., 8., 0.), {10., -10., 6.}, 5.2);

	// 6. B3 Aerial Branch Icebergs (reachable by Skiff or updraft!).
	for (const FVector& Island : {AerialIslandA, AerialIslandB})
	{
		Dark.Add(Island - FVector(0., 0., 1.5), {14., 14., 3.});
		IceWide.Add(Island - FVector(0., 0., 10.), {16., 15., 14.});
		IceTall.Add(Island - FVector(0., 0., 20.), {9., 9., 14.});
		// Broken stone arch + cyan beacon crown.
		Pale.Add(Island + FVector(-5.2, 0., 5.), {2., 2.4, 10.});
		Pale.Add(Island + FVector(5.2, 0., 3.4), {2., 2.4, 6.8});
		Pale.Add(Island + FVector(-1.8, 0., 10.6), {9.2, 2.8, 1.4});
		Beacon.Add(Island + FVector(0., 0., 12.1), {1.4, 1.4, 1.8});
		for (double Side : {-1., 1.})
		{
			Beacon.Add(Island + FVector(0., Side * 6.4, .06), {11., .16, .08});
		}
	}

	// 7. B3 Enclosed Ice Plain Ruin (roof + walls + wide portal + glowing monolith shard).
	Dark.Add(IceRuin - FVector(0., 0., 2.), {18., 16., 4.}); // solid floor (top at Z=2)
	Dark.Add(IceRuin + FVector(0., 0., 9.8), {19., 17., 1.6}); // solid roof
	Dark.Add(IceRuin + FVector(-8.2, 0., 4.8), {1.6, 16., 9.6}); // -X wall
	Dark.Add(IceRuin + FVector(8.2, 0., 4.8), {1.6, 16., 9.6});  // +X wall
	// Front/back walls with wide 7m central portal.
	for (double SY : {-1., 1.})
	for (double SX : {-1., 1.})
	{
		Pale.Add(IceRuin + FVector(SX * 6.2, SY * 7.2, 4.8), {4.6, 1.6, 9.6});
	}
	Beacon.Add(IceRuin + FVector(0., 0., 3.8), {1.6, 1.6, 3.6});
	Beacon.Add(IceRuin + FVector(0., 7.8, 8.9), {6.4, .16, .22});

	Install(Dark, Obsidian, true);
	Install(Pale, FrostStone, true);
	Install(Trim, TrimMat, false);
	Install(Beacon, CyanGlow, false);
	Install(IceTall, IceRockMat, false);
	Install(IceWide, IceRockMat, false);
	Install(IceSlab, IceRockMat, false);
}
}
