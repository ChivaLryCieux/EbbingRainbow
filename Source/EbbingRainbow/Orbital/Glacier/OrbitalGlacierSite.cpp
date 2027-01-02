#include "Orbital/Glacier/OrbitalGlacierSite.h"
#include "Orbital/Glacier/OrbitalGlacierOcean.h"
#include "Orbital/Framework/OrbitalLocalISM.h"
#include "Orbital/World/OrbitalTerrainMesh.h"
#include "Core/ERLog.h"
#include "Components/InstancedSkinnedMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/SkeletalMesh.h"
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

		// Foliage meshes have a root pivot, often well off the centre of the crown.
		void Plant(FVector Root, FVector Up, double Yaw, double Height)
		{
			if (!Mesh) return;
			const double Scale = Height / Mesh->GetBoundingBox().Max.Z;
			const FQuat Q = FQuat::FindBetweenNormals(FVector::UpVector, Up) * FQuat(FVector::UpVector, Yaw);
			Parts.Emplace(Q, Root - Up * (Height * .016), FVector(Scale));
		}
	};

	struct FTreeBatch
	{
		USkeletalMesh* Mesh;
		TArray<FTransform> Parts;
		FLinearColor LeafTint;

		FTreeBatch(const TCHAR* Species, const TCHAR* Variant, FLinearColor Tint) : LeafTint(Tint)
		{
			const FString Path = FString::Printf(TEXT("/Game/Megaplant_Library/Tree_%s/Tree_%s_01/Tree_%s_01_%s.Tree_%s_01_%s"),
				Species, Species, Species, Variant, Species, Variant);
			Mesh = LoadObject<USkeletalMesh>(nullptr, *Path);
			if (!Mesh) UE_LOG(LogERWFC, Error, TEXT("[Orbital] Missing Glacier Megaplant %s"), *Path);
		}

		void Plant(FVector Root, FVector Radial, double Yaw, double Height, double Spread)
		{
			if (!Mesh) return;
			const FBox Box = Mesh->GetBounds().GetBox();
			if (Box.Max.Z <= 0.) return;
			// Account for asymmetric branching and the broad, low cherry crowns at ebb.
			const FVector Extent = Box.Min.GetAbs().ComponentMax(Box.Max.GetAbs());
			const double Reach = Extent.Size2D() * Spread * Height / Box.Max.Z;
			const double Top = FMath::Sqrt(FMath::Max(0., FMath::Square(LowShellRadiusM - 6.) - FMath::Square(Reach)));
			Height = FMath::Min(Height, Top - Radial.Size());
			if (Height <= 3.) return;
			const FVector Up = Radial.GetSafeNormal();
			const FQuat Q = FQuat::FindBetweenNormals(FVector::UpVector, Up) * FQuat(FVector::UpVector, Yaw);
			Parts.Emplace(Q, Root - Up * (Height * .016), FVector(Spread, Spread, 1.) * (Height / Box.Max.Z));
		}
	};

	struct FGrove
	{
		// The same Nanite trees as Oasis. Reserve broad cherries for the lower storey.
		FTreeBatch Trees[7] = {
			{TEXT("Black_Alder"), TEXT("A"), {.060f, .39f, .93f}},
			{TEXT("Black_Alder"), TEXT("C"), {.046f, .33f, .82f}},
			{TEXT("Black_Alder"), TEXT("D"), {.075f, .43f, .97f}},
			{TEXT("Ginkgo"), TEXT("A"), {.066f, .49f, .95f}},
			{TEXT("Ginkgo"), TEXT("B"), {.090f, .53f, .92f}},
			{TEXT("Yoshino_Cherry"), TEXT("A"), {.12f, .58f, .94f}},
			{TEXT("Yoshino_Cherry"), TEXT("B"), {.08f, .47f, .86f}}
		};
		FBatch Shrubs{TEXT("/Game/Fishermans_Cabin/Meshes/Foliage/Bush/SM_Bush_06.SM_Bush_06")};
		FBatch Grass{TEXT("/Game/Fishermans_Cabin/Meshes/Foliage/Grass/SM_Grass_03.SM_Grass_03")};
		FBatch Flowers{TEXT("/Game/Fishermans_Cabin/Meshes/Foliage/Flower/SM_Flower_01.SM_Flower_01")};

		void Populate(const FProcMeshSection& Ground, const FTransform& Site)
		{
			// Site metres. Frame the colonnades, the foot of the grand stair and the
			// ruin portal. Keep the -X approach and the channel between the towers open.
			struct FAnchor { double X, Y, Height, YawDegrees; };
			const FAnchor Anchors[] = {
				{-35., 34., 71., -42.}, {-8., 42., 39., -90.}, {34., 44., 92., -126.},
				{58., 36., 41., 160.}, {76., 9., 138., 176.}, {-56., -36., 54., 25.},
				{-24., -52., 36., 68.}, {-4., -43., 60., 43.}, {43., -62., 49., 140.},
				{71., -46., 86., 152.}, {-13., 27., 18., 70.}, {39., 21., 23., 105.},
				{4., -30., 16., -25.}, {44., -35., 20., 54.}, {-43., 18., 24., 12.}
			};
			bool Planted[UE_ARRAY_COUNT(Anchors)] = {};
			const FVector Centre = Site.InverseTransformPosition(FVector::ZeroVector);
			FRandomStream Canopy(0xB10E59), Understory(0x1CE59);
			FRandomStream Species(0xA1DE59);
			auto Tree = [&](FVector Root, double Height, double Yaw)
			{
				const int32 Pick = Height > 50. ? Species.RandRange(0, 2) :
					Height > 25. ? Species.RandRange(0, 4) : Species.RandRange(3, 6);
				const double Spread = Canopy.FRandRange(.90f, 1.12f);
				if ((Root - Centre).Size() < OrbitalGlacierOcean::SeaRadiusM + 2.) return;
				const double Width = Height > 80. ? .69 : (Pick >= 5 ? .76 : 1.);
				Trees[Pick].Plant(Root, Root - Centre, Yaw, Height, Spread * Width);
			};
			const auto& Indices = Ground.ProcIndexBuffer;
			auto Point = [&](int32 I) { return Site.InverseTransformPosition(Ground.ProcVertexBuffer[Indices[I]].Position); };
			for (int32 I = 0; I < Indices.Num(); I += 3)
			{
				const FVector A = Point(I), B = Point(I + 1), C = Point(I + 2);
				const FVector Mid = (A + B + C) / 3.;
				const FVector Up = (Mid - Centre).GetSafeNormal();
				const FVector Cross = (C - A) ^ (B - A);
				const FVector Normal = Cross.GetSafeNormal();
				const bool bCity = Mid.SizeSquared() < FMath::Square(105.);
				if (bCity && Normal.Z > .1)
				{
					// Project onto the actual triangles, including in the collision-free editor preview.
					for (int32 J = 0; J < int32(UE_ARRAY_COUNT(Anchors)); ++J)
					{
						const FAnchor& T = Anchors[J];
						if (Planted[J]) continue;
						const FVector D = FVector(T.X, T.Y, 0.) - A;
						const double U = ((C - A) ^ D).Z / Cross.Z;
						const double V = (D ^ (B - A)).Z / Cross.Z;
						if (U < 0. || V < 0. || U + V > 1.) continue;
						Tree(A + U * (B - A) + V * (C - A), T.Height, FMath::DegreesToRadians(T.YawDegrees));
						Planted[J] = true;
					}
				}
				if ((Normal | Up) < .74) continue;
				if (FMath::Max3((A - Centre).Size(), (B - Centre).Size(), (C - Centre).Size())
					<= OrbitalGlacierOcean::SeaRadiusM + .8) continue;
				// The plains quadrupled in area. Keep the city dense and spread distant stands over the larger globe.
				const double Noise = FMath::PerlinNoise3D((Mid - Centre) * .035);
				const double Patch = FMath::SmoothStep(bCity ? -.22 : .28, bCity ? .25 : .55, Noise);
				if (Patch <= 0.) continue;
				const double Area = .5 * Cross.Size();
				auto Sample = [&](FRandomStream& Stream)
				{
					const double U = FMath::Sqrt(double(Stream.FRand()));
					return FMath::Lerp(A, FMath::Lerp(B, C, double(Stream.FRand())), U);
				};
				if (!bCity && Canopy.FRand() < Area * Patch * .0025)
				{
					const FVector Root = Sample(Canopy);
					const double Height = Canopy.FRandRange(12.f, 48.f);
					Tree(Root, Height, Canopy.FRand() * UE_TWO_PI);
				}
				const double GrassBand = FMath::SmoothStep(-.32f, .46f, FMath::PerlinNoise3D(Mid * .12));
				const int32 Count = FMath::FloorToInt(Area * Patch * (bCity ? 1.24 : .10) + Understory.FRand());
				for (int32 K = 0; K < Count; ++K)
				{
					const FVector Root = Sample(Understory);
					if ((Root - Centre).Size() < OrbitalGlacierOcean::SeaRadiusM + .8) continue;
					const double Yaw = Understory.FRand() * UE_TWO_PI;
					const float Choice = Understory.FRand();
					if (Choice < .075f)
					{
						// No tall shrubs through the stairs, decks or landing surfaces.
						if (FMath::Abs(Root.X) < 42. && FMath::Abs(Root.Y) < 30. && Root.Z > -20.) continue;
						Shrubs.Plant(Root, Up, Yaw, Understory.FRandRange(1.2f, 4.6f));
					}
					else if (Choice < .135f) Flowers.Plant(Root, Normal, Yaw, Understory.FRandRange(.3f, .62f));
					else Grass.Plant(Root, Normal, Yaw, Understory.FRandRange(.29f, .52f) + .26 * GrassBand);
				}
			}

			// Narrow drifts on the exposed plaza lips make the blue understory visible from the stairs.
			for (double Y : {10., 29.5, -24.})
			for (int32 I = 0; I < 34; ++I)
			{
				const double X = (Y < 0. ? 23. : 20.) + Understory.FRandRange(0.f, 7.f);
				const FVector P(X, Y + Understory.FRandRange(-.48f, .48f), CityPlaza.Z);
				FBatch& Batch = (I % 6 == 0) ? Flowers : Grass;
				const double Height = Understory.FRandRange(.21f, .42f);
				Batch.Plant(P, FVector::UpVector, Understory.FRand() * UE_TWO_PI, Height);
			}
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
	// Wrap around MainTower, with a shallower final ramp to the landing pad.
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
		{-34.9, 14.5, CloudPad.Z},
		{-38., 14.5, CloudPad.Z},
		{-38., 11.0, CloudPad.Z}
	};
}

void Build(USceneComponent& Parent, float SurfaceRadiusCm, float GroundRadiusCm, UOrbitalTerrainMesh& Terrain, bool bPreview)
{
	AActor* Owner = Parent.GetOwner();
	if (!Owner) return;

	const FTransform Site = Frame(GroundRadiusCm, SurfaceRadiusCm);
	const EObjectFlags Flags = bPreview ? (RF_Transient | RF_DuplicateTransient | RF_TextExportTransient) : RF_Transient;

	auto Prepare = [&](UPrimitiveComponent* Component, bool bBlocks)
	{
#if WITH_EDITORONLY_DATA
		Component->bIsEditorOnly = bPreview;
#endif
		Component->ComponentTags.Add(TEXT("GlacierSite"));
		Component->SetMobility(EComponentMobility::Movable);
		Component->SetupAttachment(&Parent);
		Component->SetCanEverAffectNavigation(false);
		Component->SetGenerateOverlapEvents(false);
		Component->SetCollisionProfileName(bBlocks && !bPreview ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
		Component->SetAffectDistanceFieldLighting(false);
		Component->SetVisibleInRayTracing(false);
		Component->SetCastShadow(bBlocks);
	};
	const double Unit = SurfaceRadiusCm * Parent.GetComponentScale().X / ReferenceRadius;
	auto Install = [&](FBatch& Batch, TConstArrayView<UMaterialInterface*> Materials, bool bBlocks, int32 CullM = 0)
	{
		if (!Batch.Mesh || Batch.Parts.IsEmpty()) return;
		auto* ISM = NewObject<UOrbitalLocalISM>(Owner, NAME_None, Flags);
		Prepare(ISM, bBlocks);
		ISM->SetStaticMesh(Batch.Mesh);
		for (int32 I = 0; I < Materials.Num(); ++I)
		{
			if (Materials[I]) ISM->SetMaterial(I, Materials[I]);
		}
		if (CullM)
		{
			ISM->ComponentTags.Add(TEXT("GlacierGrove"));
			ISM->SetCullDistances(0, FMath::RoundToInt(CullM * Unit));
		}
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

	// 1. Cloud-Top Safe Iceberg Pad (6m above high tide) + approach gate + skybridge.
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
		// Low pylons framing the -X braking corridor.
		Dark.Add(CloudPad + FVector(-11.2, Side * 8.8, 2.), {1.8, 2.2, 4.});
		Beacon.Add(CloudPad + FVector(-10.2, Side * 8.8, 2.), {.18, .35, 3.6});
		Trim.Add(CloudPad + FVector(-11.2, Side * 8.8, 4.2), {2.4, 2.8, .5});
	}
	// Skybridge connecting CloudPad (+X edge -26) to MainTower upper terrace (-7).
	Dark.Add({-16.5, 0., CloudPad.Z - .8}, {19.4, 6.4, 1.6});
	for (double Side : {-1., 1.})
	{
		Beacon.Add({-16.5, Side * 3.0, CloudPad.Z + .05}, {19.0, .14, .08});
		Trim.Add({-16.5, Side * 3.2, CloudPad.Z - 1.9}, {19.0, .35, .6});
	}

	// 2. Main Black Tower with a low stepped crown and waterline bars every 8m.
	Dark.Add({0., 0., 30.}, {14., 14., 80.});
	Dark.Add({0., 0., 71.}, {9.5, 9.5, 2.});
	Beacon.Add({0., 0., 73.}, {2.6, 2.6, 2.});
	Dark.Add({-8.2, 0., CloudPad.Z - .8}, {4.4, 10., 1.6});
	for (double Z = 16.; Z <= 64.; Z += 8.)
	{
		const bool bMajor = FMath::IsNearlyEqual(FMath::Fmod(Z, 24.), 0., 0.1);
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
	Dark.Add({-38., 14.5, CloudPad.Z - .8}, {6.2, 6.2, 1.6}); // north arrival lip flush with CloudPad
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
	// Descend from the south block directly through the ruin's north portal.
	Ramp({IceRuin.X, -25., CityPlaza.Z}, IceRuin + FVector(0., 8., 0.), 5.6);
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

	Install(Dark, {Obsidian}, true);
	Install(Pale, {FrostStone}, true);
	Install(Trim, {TrimMat}, false);
	Install(Beacon, {CyanGlow}, false);
	Install(IceTall, {IceRockMat}, false);
	Install(IceWide, {IceRockMat}, false);
	Install(IceSlab, {IceRockMat}, false);

	if (const auto* Ground = Terrain.GetProcMeshSection(0))
	{
		FGrove Grove;
		Grove.Populate(*Ground, Site);
		auto Pigment = [&](const TCHAR* Path, FLinearColor Tint, float Fill)
		{
			auto* Mat = Finish(Path);
			if (Mat)
			{
				Mat->SetVectorParameterValue(TEXT("Tint"), Tint);
				Mat->SetScalarParameterValue(TEXT("Fill"), Fill);
			}
			return Mat;
		};
		for (FTreeBatch& Batch : Grove.Trees)
		{
			if (!Batch.Mesh || Batch.Parts.IsEmpty()) continue;
			auto* Trees = NewObject<UInstancedSkinnedMeshComponent>(Owner, NAME_None, Flags);
			Prepare(Trees, false);
			Trees->ComponentTags.Add(TEXT("GlacierGrove"));
			Trees->SetSkinnedAssetAndUpdate(Batch.Mesh);
			Trees->SetComponentTickEnabled(false);
			Trees->SetCastShadow(true);
			Trees->SetCullDistances(0, FMath::RoundToInt(205. * Unit));
			Trees->SetEvaluateWorldPositionOffset(true);
			Trees->SetWorldPositionOffsetDisableDistance(FMath::RoundToInt(30. * Unit));
			// Keep the species' own normal maps, leaf masks and local wind. Never edit Oasis MIs.
			for (int32 Slot = 0; Slot < Trees->GetNumMaterials(); ++Slot)
			{
				const auto* Source = Trees->GetMaterial(Slot);
				if (!Source) continue;
				const FString Name = Source->GetName().Replace(TEXT("MI_"), TEXT("MI_Orbital_"));
				const FString Path = FString::Printf(TEXT("/Game/Orbital/Foliage/Megaplant/%s.%s"), *Name, *Name);
				if (auto* Mat = Finish(*Path))
				{
					const bool bLeaves = Name.Contains(TEXT("Foliage"));
					const FLinearColor Tint = bLeaves ? Batch.LeafTint : FLinearColor(.16f, .28f, .37f);
					Mat->SetVectorParameterValue(TEXT("BaseColor Tint"), Tint);
					if (bLeaves)
					{
						Mat->SetVectorParameterValue(TEXT("BaseColor Tint Leaves"), Tint);
						Mat->SetVectorParameterValue(TEXT("BaseColor Noise Tint"), Tint);
						Mat->SetVectorParameterValue(TEXT("Translucency Tint"), Tint);
						Mat->SetVectorParameterValue(TEXT("Translucency Tint Leaves"), Tint);
						Mat->SetVectorParameterValue(TEXT("Season Color 1"), Tint);
						Mat->SetVectorParameterValue(TEXT("Season Color 2"), FLinearColor(.16f, .63f, 1.f));
					}
					Trees->SetMaterial(Slot, Mat);
				}
			}
			for (FTransform& Part : Batch.Parts) Part = Part * Site;
			TArray<int32> Poses;
			Poses.SetNumZeroed(Batch.Parts.Num());
			Trees->AddInstances(Batch.Parts, Poses, false, false);
			Trees->RegisterComponent();
		}
		const TCHAR* Meadow = TEXT("/Game/Orbital/Materials/M_GlacierMeadow.M_GlacierMeadow");
		auto* Bark = Pigment(TEXT("/Game/Orbital/Materials/M_GlacierTwigs.M_GlacierTwigs"), {.021f, .089f, .13f}, .32f);
		auto* Bush = Pigment(TEXT("/Game/Orbital/Materials/M_GlacierShrub.M_GlacierShrub"), {.015f, .24f, .46f}, .49f);
		auto* Blade = Pigment(Meadow, {.012f, .39f, .74f}, .65f);
		auto* Bloom = Pigment(Meadow, {.54f, .90f, 1.f}, 1.48f);
		Install(Grove.Shrubs, {Bush, Bark}, false, 115);
		Install(Grove.Grass, {Blade}, false, 68);
		Install(Grove.Flowers, {Bloom}, false, 60);
	}
}
}
