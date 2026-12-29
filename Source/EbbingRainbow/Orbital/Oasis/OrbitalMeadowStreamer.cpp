#include "Orbital/Oasis/OrbitalMeadowStreamer.h"
#include "Core/ERAssetCatalog.h"
#include "Orbital/Framework/OrbitalLocalISM.h"
#include "Orbital/Oasis/OrbitalHabitat.h"
#include "Orbital/Oasis/OrbitalOasisGameplay.h"
#include "Orbital/Oasis/OrbitalOasisHall.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERLog.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "LandscapeGrassType.h"
#include "Materials/MaterialInterface.h"
#include "UObject/SoftObjectPath.h"

namespace
{
	constexpr const TCHAR* GGrassTypePath = TEXT("/Game/MWLandscapeAutoMaterial/Procedurals/LGT_MWAM_Grass.LGT_MWAM_Grass");
	constexpr const TCHAR* GGroundCoverMatPath = TEXT("/Game/Orbital/Foliage/MI_OrbitalGroundCover.MI_OrbitalGroundCover");
	constexpr const TCHAR* GFineGrassMatPath = TEXT("/Game/Orbital/Foliage/MI_OrbitalGrass.MI_OrbitalGrass");

	struct FFallbackVariety
	{
		const TCHAR* AssetPath;
		float DensityPer100m2;
		float MinScale;
		float MaxScale;
		bool bIsFlower;
		bool bUseInMid;
		float MidDensityPer100m2;
	};

	// Mirrors LGT_MWAM_Grass fallback values if the asset fails to load.
	const FFallbackVariety GFallbackVarieties[] = {
		{ TEXT("/Game/Fishermans_Cabin/Meshes/Foliage/Grass/SM_Grass_01.SM_Grass_01"), 30.f, 0.70f, 1.30f, false, false, 0.f },
		{ TEXT("/Game/Fishermans_Cabin/Meshes/Foliage/Grass/SM_Grass_02.SM_Grass_02"), 50.f, 0.70f, 1.30f, false, true,  11.f },
		{ TEXT("/Game/Fishermans_Cabin/Meshes/Foliage/Grass/SM_Grass_03.SM_Grass_03"), 70.f, 0.70f, 1.30f, false, true,  13.f },
		{ TEXT("/Game/Fishermans_Cabin/Meshes/Foliage/Grass/SM_Grass_04.SM_Grass_04"), 26.f, 0.70f, 1.30f, false, true,  8.f },
		{ TEXT("/Game/Fishermans_Cabin/Meshes/Foliage/Grass/SM_Grass_05.SM_Grass_05"), 20.f, 0.80f, 1.40f, false, true,  6.f },
		{ TEXT("/Game/Fishermans_Cabin/Meshes/Foliage/Grass/SM_Grass_06.SM_Grass_06"), 40.f, 0.80f, 1.60f, false, false, 0.f },
		{ TEXT("/Game/Fishermans_Cabin/Meshes/Foliage/Grass/SM_Grass_07.SM_Grass_07"), 30.f, 0.80f, 1.50f, false, false, 0.f },
		{ TEXT("/Game/Fishermans_Cabin/Meshes/Foliage/Flower/SM_Flower_01.SM_Flower_01"), 50.f, 0.80f, 1.50f, true, true, 5.5f },
		{ TEXT("/Game/Fishermans_Cabin/Meshes/Foliage/Flower/SM_Flower_02.SM_Flower_02"), 70.f, 0.80f, 1.50f, true, true, 6.5f },
		{ TEXT("/Game/Fishermans_Cabin/Meshes/Foliage/Flower/SM_Flower_03.SM_Flower_03"), 30.f, 0.80f, 1.50f, true, true, 2.5f },
	};

	const FFallbackVariety GFarVarieties[] = {
		{ TEXT("/Game/Fishermans_Cabin/Meshes/Foliage/Grass/SM_Grass_02.SM_Grass_02"), 3.2f, 2.35f, 3.25f, false, false, 0.f },
		{ TEXT("/Game/Fishermans_Cabin/Meshes/Foliage/Grass/SM_Grass_03.SM_Grass_03"), 3.6f, 2.45f, 3.40f, false, false, 0.f },
		{ TEXT("/Game/Fishermans_Cabin/Meshes/Foliage/Grass/SM_Grass_04.SM_Grass_04"), 2.4f, 2.30f, 3.15f, false, false, 0.f },
		{ TEXT("/Game/Fishermans_Cabin/Meshes/Foliage/Flower/SM_Flower_01.SM_Flower_01"), 2.1f, 2.60f, 3.60f, true, false, 0.f },
		{ TEXT("/Game/Fishermans_Cabin/Meshes/Foliage/Flower/SM_Flower_02.SM_Flower_02"), 2.4f, 2.60f, 3.60f, true, false, 0.f },
	};

	const FFallbackVariety GFineGrassVarieties[] = {
		{ TEXT("/Game/MWLandscapeAutoMaterial/Meshes/Plants/SM_MWAM_GrassA.SM_MWAM_GrassA"), 20.f, 0.85f, 1.35f, false, false, 0.f },
		{ TEXT("/Game/MWLandscapeAutoMaterial/Meshes/Plants/SM_MWAM_GrassB.SM_MWAM_GrassB"), 18.f, 0.85f, 1.35f, false, false, 0.f },
		{ TEXT("/Game/MWLandscapeAutoMaterial/Meshes/Plants/SM_MWAM_GrassC.SM_MWAM_GrassC"), 15.f, 0.85f, 1.35f, false, false, 0.f },
		{ TEXT("/Game/MWLandscapeAutoMaterial/Meshes/Plants/SM_MWAM_GrassD.SM_MWAM_GrassD"), 12.f, 0.85f, 1.35f, false, false, 0.f },
	};

	FORCEINLINE double WrapAngleSigned(double Rad)
	{
		return FMath::Atan2(FMath::Sin(Rad), FMath::Cos(Rad));
	}

	FORCEINLINE double FlowerDriftWeight(int32 Strip, double X, double Y, int32 SpeciesSalt, double PathDist)
	{
		const double Phase = double(Strip) * 2.13 + double(SpeciesSalt) * 1.67;
		const double Wave1 = FMath::Sin(0.055 * X + 0.041 * Y + Phase);
		const double Wave2 = FMath::Cos(0.089 * Y - 0.063 * X + Phase * 0.7);
		const double Wave3 = FMath::Sin(0.145 * X - 0.118 * Y - Phase * 1.2);
		const double Patch = FMath::Clamp(0.5 + 0.28 * Wave1 + 0.19 * Wave2 + 0.10 * Wave3, 0.0, 1.0);
		// Natural ecological bloom drifts + gentle border boost along walking trails.
		const double Drift = 0.22 + 1.55 * FMath::SmoothStep(0.32, 0.82, Patch);
		const double Border = (PathDist >= 0.45 && PathDist <= 2.4) ? 1.35 : 1.0;
		return Drift * Border;
	}

	FORCEINLINE FQuat MakeAlignedRot(const FVector& Up, double SpinRad)
	{
		const FVector Ref = (FMath::Abs(Up.X) < 0.9) ? FVector(1.0, 0.0, 0.0) : FVector(0.0, 1.0, 0.0);
		FVector T1 = Ref - Up * FVector::DotProduct(Ref, Up);
		T1.Normalize();
		const FVector T2 = FVector::CrossProduct(Up, T1);
		const FVector Along = T1 * FMath::Cos(SpinRad) + T2 * FMath::Sin(SpinRad);
		return FRotationMatrix::MakeFromZX(Up, Along).ToQuat();
	}

	FORCEINLINE uint32 HashCellSeed(int32 LayerSalt, const FIntVector& Cell)
	{
		uint32 H = uint32(LayerSalt * 2654435761u);
		H ^= uint32(Cell.X + 17) * 73856093u;
		H ^= uint32(Cell.Y + 4096) * 19349663u;
		H ^= uint32(Cell.Z + 1024) * 83492791u;
		return H;
	}
}

UOrbitalMeadowStreamer::UOrbitalMeadowStreamer()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	// Tick after camera/orbit/character updates so newly spawned/teleported views get immediate foliage.
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

double UOrbitalMeadowStreamer::DistanceToPathMeters(double X, double Y)
{
	const double Main = 62.0 * FMath::Sin(X * 0.007) + 26.0 * FMath::Sin(X * 0.017 + 0.6);
	const double Branch = -115.0 - 56.0 * FMath::Cos(X * 0.009);
	const double Bypass = 135.0 + 41.0 * FMath::Sin(X * 0.011);
	const double D1 = FMath::Abs(Y - Main) - 6.0;
	const double D2 = FMath::Abs(Y - Branch) - 3.0;
	const double D3 = FMath::Abs(Y - Bypass) - 3.0;
	const double D4 = FMath::Abs(FMath::Abs(X) - 530.0 - 33.0 * FMath::Cos(Y * 0.022)) - 4.0;
	const double D5 = FMath::Abs(FMath::Sqrt(X * X + (Y - 15.0) * (Y - 15.0)) - 88.0) - 5.0;
	return FMath::Min(FMath::Min(FMath::Min(D1, D2), FMath::Min(D3, D4)), D5);
}

void UOrbitalMeadowStreamer::BuildSurfaceCache()
{
	if (!SurfaceVertsCm.IsEmpty())
	{
		return;
	}
	SurfaceVertsCm.SetNumUninitialized(NumStrips * VertsPerStrip);
	for (int32 Strip = 0; Strip < NumStrips; ++Strip)
	{
		const double StripBaseAngle = -UE_HALF_PI + double(Strip) * UE_TWO_PI / 3.0;
		for (int32 I = 0; I <= NX; ++I)
		{
			const double X = double(I) * DX - HalfLengthM;
			const double EndEdge = (HalfLengthM - FMath::Abs(X)) / 44.0;
			for (int32 J = 0; J <= NA; ++J)
			{
				const double Y = (double(J) - double(NA) * 0.5) * DA * RadiusM;
				const double A = StripBaseAngle + (double(J) - double(NA) * 0.5) * DA;
				const double SideEdge = double(FMath::Min(J, NA - J)) / 5.0;
				const double Edge = FMath::Min(1.0, FMath::Min(EndEdge, SideEdge));
				const double H = 4.8
					+ 2.5 * FMath::Sin(X * 0.018 + double(Strip) * 4.0) * FMath::Cos(Y * 0.029)
					+ 1.75 * FMath::Sin(Y * 0.052 + X * 0.009 + double(Strip))
					+ 0.6 * FMath::Cos(0.064 * X - 0.08 * Y);
				const double PathFactor = FMath::Clamp(DistanceToPathMeters(X, Y) / 36.0, 0.12, 1.0);
				const double R = RadiusM - H * Edge * PathFactor;
				// FBX mirrors Y in Unreal (exact match to oasis_surface.py plant_frame).
				const int32 Idx = Strip * VertsPerStrip + I * VertStrideX + J;
				SurfaceVertsCm[Idx] = FVector3f(
					float(100.0 * X),
					float(-100.0 * R * FMath::Cos(A)),
					float(100.0 * R * FMath::Sin(A)));
			}
		}
	}
}

void UOrbitalMeadowStreamer::SampleSurfaceStatic(int32 Strip, double X, double Y, FVector& OutLocalPosCm, FVector& OutInwardNormal)
{
	const double HalfWidthM = RadiusM * SectorRad * 0.5;
	const double UFull = (FMath::Clamp(X, -HalfLengthM, HalfLengthM - 1e-4) + HalfLengthM) / DX;
	const double VFull = FMath::Clamp(Y, -HalfWidthM, HalfWidthM - 1e-4) / (DA * RadiusM) + double(NA) * 0.5;
	const int32 I = FMath::Clamp(FMath::FloorToInt(UFull), 0, NX - 1);
	const int32 J = FMath::Clamp(FMath::FloorToInt(VFull), 0, NA - 1);
	const double U = FMath::Clamp(UFull - double(I), 0.0, 1.0);
	const double V = FMath::Clamp(VFull - double(J), 0.0, 1.0);
	const int32 S = FMath::Clamp(Strip, 0, NumStrips - 1);

	auto GridVert = [S](int32 IX, int32 JY) -> FVector
	{
		const double VX = double(IX) * DX - HalfLengthM;
		const double VY = (double(JY) - double(NA) * 0.5) * DA * RadiusM;
		const double A = -UE_HALF_PI + double(S) * UE_TWO_PI / 3.0 + (double(JY) - double(NA) * 0.5) * DA;
		const double EndEdge = (HalfLengthM - FMath::Abs(VX)) / 44.0;
		const double SideEdge = double(FMath::Min(JY, NA - JY)) / 5.0;
		const double Edge = FMath::Min(1.0, FMath::Min(EndEdge, SideEdge));
		const double H = 4.8
			+ 2.5 * FMath::Sin(VX * 0.018 + double(S) * 4.0) * FMath::Cos(VY * 0.029)
			+ 1.75 * FMath::Sin(VY * 0.052 + VX * 0.009 + double(S))
			+ 0.6 * FMath::Cos(0.064 * VX - 0.08 * VY);
		const double PathFactor = FMath::Clamp(DistanceToPathMeters(VX, VY) / 36.0, 0.12, 1.0);
		const double R = RadiusM - H * Edge * PathFactor;
		return FVector(100.0 * VX, -100.0 * R * FMath::Cos(A), 100.0 * R * FMath::Sin(A));
	};

	const FVector A = GridVert(I, J);
	const FVector B = GridVert(I + 1, J + 1);
	const FVector C = (U >= V) ? GridVert(I + 1, J) : GridVert(I, J + 1);

	const double MaxUV = FMath::Max(U, V);
	const double MinUV = FMath::Min(U, V);
	const double DiffUV = FMath::Abs(U - V);
	OutLocalPosCm = A * (1.0 - MaxUV) + B * MinUV + C * DiffUV;

	FVector N = FVector::CrossProduct(C - A, B - A);
	if (!N.Normalize())
	{
		N = FVector(0.0, -OutLocalPosCm.Y, -OutLocalPosCm.Z).GetSafeNormal();
	}
	const FVector OutRadial(0.0, OutLocalPosCm.Y, OutLocalPosCm.Z);
	if (FVector::DotProduct(N, OutRadial) > 0.0)
	{
		N = -N;
	}
	OutInwardNormal = N;
}

void UOrbitalMeadowStreamer::SampleSurface(int32 Strip, double X, double Y, FVector& OutLocalPosCm, FVector& OutInwardNormal) const
{
	if (SurfaceVertsCm.IsEmpty())
	{
		SampleSurfaceStatic(Strip, X, Y, OutLocalPosCm, OutInwardNormal);
		return;
	}
	const double HalfWidthM = RadiusM * SectorRad * 0.5;
	const double UFull = (FMath::Clamp(X, -HalfLengthM, HalfLengthM - 1e-4) + HalfLengthM) / DX;
	const double VFull = FMath::Clamp(Y, -HalfWidthM, HalfWidthM - 1e-4) / (DA * RadiusM) + double(NA) * 0.5;
	const int32 I = FMath::Clamp(FMath::FloorToInt(UFull), 0, NX - 1);
	const int32 J = FMath::Clamp(FMath::FloorToInt(VFull), 0, NA - 1);
	const double U = FMath::Clamp(UFull - double(I), 0.0, 1.0);
	const double V = FMath::Clamp(VFull - double(J), 0.0, 1.0);

	const int32 Base = FMath::Clamp(Strip, 0, NumStrips - 1) * VertsPerStrip;
	const FVector A(SurfaceVertsCm[Base + I * VertStrideX + J]);
	const FVector B(SurfaceVertsCm[Base + (I + 1) * VertStrideX + (J + 1)]);
	const FVector C(SurfaceVertsCm[Base + (U >= V ? (I + 1) * VertStrideX + J : I * VertStrideX + (J + 1))]);

	const double MaxUV = FMath::Max(U, V);
	const double MinUV = FMath::Min(U, V);
	const double DiffUV = FMath::Abs(U - V);
	OutLocalPosCm = A * (1.0 - MaxUV) + B * MinUV + C * DiffUV;

	FVector N = FVector::CrossProduct(C - A, B - A);
	if (!N.Normalize())
	{
		N = FVector(0.0, -OutLocalPosCm.Y, -OutLocalPosCm.Z).GetSafeNormal();
	}
	const FVector OutRadial(0.0, OutLocalPosCm.Y, OutLocalPosCm.Z);
	if (FVector::DotProduct(N, OutRadial) > 0.0)
	{
		N = -N;
	}
	OutInwardNormal = N;
}

void UOrbitalMeadowStreamer::InitializeForHabitat(AOrbitalHabitat* InHabitat)
{
	if (!InHabitat)
	{
		return;
	}
	Habitat = InHabitat;
	if (bInitialized && !OwnedComponents.IsEmpty())
	{
		return;
	}
	BuildSurfaceCache();
	BuildLayers();
	bInitialized = true;

	FVector CamWorld;
	if (GetCameraWorldLocation(CamWorld))
	{
		RefreshNow(CamWorld);
	}
}

void UOrbitalMeadowStreamer::ConfigureLayerComponent(
	UInstancedStaticMeshComponent* Comp,
	UStaticMesh* Mesh,
	UMaterialInterface* Mat,
	ELayerKind Kind)
{
	USceneComponent* Root = Habitat.IsValid() ? static_cast<USceneComponent*>(Habitat->GetStaticMeshComponent()) : nullptr;
	if (Root)
	{
		Comp->SetupAttachment(Root);
	}
	Comp->SetMobility(EComponentMobility::Movable);
	Comp->SetStaticMesh(Mesh);
	Comp->SetRemoveSwap(); // Tile ownership uses stable instance IDs, never array indices.
	if (Mat)
	{
		for (int32 Slot = 0; Slot < Comp->GetNumMaterials(); ++Slot)
		{
			Comp->SetMaterial(Slot, Mat);
		}
	}
	Comp->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->SetGenerateOverlapEvents(false);
	Comp->SetCanEverAffectNavigation(false);
	Comp->SetCastShadow(false);
	Comp->SetAffectDistanceFieldLighting(false);
	Comp->SetAffectDynamicIndirectLighting(false);
	Comp->SetVisibleInRayTracing(false);
	Comp->SetComponentTickEnabled(false);
	Comp->bNeverDistanceCull = false;

	// CPD 4..7 are the four knots of the masked fade in both orbital foliage
	// materials. Cull only after the last leaf is hidden, including large tufts.
	auto SetRange = [Comp](float Enter, float Full, float Start, float End)
	{
		Comp->SetCustomPrimitiveDataVector4f(4, FVector4f(Enter, Full, Start, End));
		Comp->SetCullDistances(FMath::RoundToInt(Start * 100.f), FMath::RoundToInt((End + 4.f) * 100.f));
	};
	const bool bLocalWind = (Mat != nullptr);
	switch (Kind)
	{
	case ELayerKind::NearGrass:
	case ELayerKind::NearFlower:
		SetRange(0.f, 0.f, MidInnerRadiusMeters, NearRadiusMeters);
		Comp->SetEvaluateWorldPositionOffset(bLocalWind);
		Comp->SetWorldPositionOffsetDisableDistance(Kind == ELayerKind::NearFlower ? 3200 : 3600);
		break;
	case ELayerKind::FineGrass:
		SetRange(0.f, 0.f, .7f * FineGrassRadiusMeters, FineGrassRadiusMeters);
		Comp->SetEvaluateWorldPositionOffset(bLocalWind);
		Comp->SetWorldPositionOffsetDisableDistance(2600);
		break;
	case ELayerKind::MidGrass:
	case ELayerKind::MidFlower:
		SetRange(MidInnerRadiusMeters, NearRadiusMeters, FarInnerRadiusMeters, MidOuterRadiusMeters);
		// Mid horizon fill has zero WPO overhead.
		Comp->SetEvaluateWorldPositionOffset(false);
		Comp->SetWorldPositionOffsetDisableDistance(0);
		break;
	case ELayerKind::FarGrass:
	case ELayerKind::FarFlower:
		// The far layers cover the entire habitat surface while the viewer is inside, so they
		// only fade in from Mid (Enter..Full) and never fade out at a radius: FadeEnd = 0 tells
		// the orbital mask to skip the outer fade. Culling is handled by UpdateStreaming, which
		// clears every meadow layer as soon as the viewer leaves the hull.
		Comp->SetCustomPrimitiveDataVector4f(4, FVector4f(FarInnerRadiusMeters, MidOuterRadiusMeters, 0.f, 0.f));
		Comp->SetCullDistances(HabitatCullStartCm, HabitatCullEndCm);
		// Far macro tufts blend straight into M_OasisMeadow's FH5-style shader with zero WPO overhead.
		Comp->SetEvaluateWorldPositionOffset(false);
		Comp->SetWorldPositionOffsetDisableDistance(0);
		break;
	}
	Comp->RegisterComponent();
}

void UOrbitalMeadowStreamer::BuildLayers()
{
	AOrbitalHabitat* OwnerHab = Habitat.Get();
	if (!OwnerHab)
	{
		return;
	}
	ClearAllTiles();
	for (UInstancedStaticMeshComponent* OldComp : OwnedComponents)
	{
		if (IsValid(OldComp))
		{
			OldComp->DestroyComponent();
		}
	}
	OwnedComponents.Reset();
	Layers.Reset();

	UMaterialInterface* GroundCoverMat = UERAssetCatalog::Load<UMaterialInterface>(this, GGroundCoverMatPath);
	UMaterialInterface* FineGrassMat = UERAssetCatalog::Load<UMaterialInterface>(this, GFineGrassMatPath);
	bHasLocalWindMaterials = (GroundCoverMat != nullptr);

	auto AddLayer = [&](const FString& Label, UStaticMesh* Mesh, UMaterialInterface* Mat, ELayerKind Kind,
		float Density, float MinS, float MaxS, float Jitter, bool bGrid, bool bRandRot, bool bAlign, int32 Salt)
	{
		if (!Mesh)
		{
			return;
		}
		auto* Comp = NewObject<UOrbitalLocalISM>(OwnerHab, *Label);
		ConfigureLayerComponent(Comp, Mesh, Mat, Kind);
		OwnedComponents.Add(Comp);

		FVarietyLayer Layer;
		Layer.Kind = Kind;
		Layer.Name = Label;
		Layer.Mesh = Mesh;
		Layer.Component = Comp;
		Layer.DensityPer100m2 = Density;
		Layer.MinScale = MinS;
		Layer.MaxScale = MaxS;
		Layer.PlacementJitter = Jitter;
		Layer.bUseGrid = bGrid;
		Layer.bRandomRotation = bRandRot;
		Layer.bAlignToSurface = bAlign;
		Layer.SeedSalt = Salt;
		// SM_Flower_01..03 share the same beds across tiers and M_OasisMeadow.
		Layer.FlowerSpecies = FCString::Atoi(*Mesh->GetName().Right(2));
		Layers.Add(MoveTemp(Layer));
	};

	// Single source of truth: read level 2's LGT_MWAM_Grass when available.
	const ULandscapeGrassType* GrassType = UERAssetCatalog::Load<ULandscapeGrassType>(this, GGrassTypePath);
	if (GrassType && GrassType->GrassVarieties.Num() > 0)
	{
		for (int32 I = 0; I < GrassType->GrassVarieties.Num(); ++I)
		{
			const FGrassVariety& V = GrassType->GrassVarieties[I];
			UStaticMesh* Mesh = V.GrassMesh.Get();
			if (!Mesh)
			{
				continue;
			}
			const FString MeshName = Mesh->GetName();
			const bool bIsFlower = MeshName.StartsWith(TEXT("SM_Flower_"));
			const float Density = FMath::Max(0.f, V.GrassDensity.Default);
			const float MinS = FMath::Max(0.25f, V.ScaleX.Min);
			const float MaxS = FMath::Max(MinS, V.ScaleX.Max);
			AddLayer(
				FString::Printf(TEXT("OasisNear_%s"), *MeshName),
				Mesh,
				GroundCoverMat,
				bIsFlower ? ELayerKind::NearFlower : ELayerKind::NearGrass,
				Density,
				MinS,
				MaxS,
				V.PlacementJitter,
				V.bUseGrid,
				V.RandomRotation,
				V.AlignToSurface,
				1100 + I * 37);
		}
	}
	else
	{
		for (int32 I = 0; I < int32(UE_ARRAY_COUNT(GFallbackVarieties)); ++I)
		{
			const FFallbackVariety& FV = GFallbackVarieties[I];
			UStaticMesh* Mesh = UERAssetCatalog::Load<UStaticMesh>(this, FV.AssetPath);
			if (!Mesh)
			{
				continue;
			}
			AddLayer(
				FString::Printf(TEXT("OasisNear_%s"), *Mesh->GetName()),
				Mesh,
				GroundCoverMat,
				FV.bIsFlower ? ELayerKind::NearFlower : ELayerKind::NearGrass,
				FV.DensityPer100m2,
				FV.MinScale,
				FV.MaxScale,
				1.0f,
				true,
				true,
				true,
				1100 + I * 37);
		}
	}

	// Fine grass silhouette layer close to the camera (level-2 MWAM grass blades with station-local wind).
	for (int32 I = 0; I < int32(UE_ARRAY_COUNT(GFineGrassVarieties)); ++I)
	{
		const FFallbackVariety& FV = GFineGrassVarieties[I];
		UStaticMesh* Mesh = UERAssetCatalog::Load<UStaticMesh>(this, FV.AssetPath);
		if (!Mesh)
		{
			continue;
		}
		AddLayer(
			FString::Printf(TEXT("OasisFine_%s"), *Mesh->GetName()),
			Mesh,
			FineGrassMat,
			ELayerKind::FineGrass,
			FV.DensityPer100m2,
			FV.MinScale,
			FV.MaxScale,
			1.0f,
			true,
			true,
			true,
			2200 + I * 53);
	}

	// Mid horizon fill without WPO or shadows.
	for (int32 I = 0; I < int32(UE_ARRAY_COUNT(GFallbackVarieties)); ++I)
	{
		const FFallbackVariety& FV = GFallbackVarieties[I];
		if (!FV.bUseInMid || FV.MidDensityPer100m2 <= 0.f)
		{
			continue;
		}
		UStaticMesh* Mesh = UERAssetCatalog::Load<UStaticMesh>(this, FV.AssetPath);
		if (!Mesh)
		{
			continue;
		}
		AddLayer(
			FString::Printf(TEXT("OasisMid_%s"), *Mesh->GetName()),
			Mesh,
			GroundCoverMat,
			FV.bIsFlower ? ELayerKind::MidFlower : ELayerKind::MidGrass,
			FV.MidDensityPer100m2,
			FV.bIsFlower ? 1.50f : 1.35f,
			FV.bIsFlower ? 2.20f : 1.80f,
			1.0f,
			true,
			true,
			true,
			3300 + I * 71);
	}

	// Broad scaled clumps and flower patches dissolve into M_OasisMeadow.
	for (int32 I = 0; I < int32(UE_ARRAY_COUNT(GFarVarieties)); ++I)
	{
		const FFallbackVariety& FV = GFarVarieties[I];
		UStaticMesh* Mesh = UERAssetCatalog::Load<UStaticMesh>(this, FV.AssetPath);
		if (!Mesh)
		{
			continue;
		}
		AddLayer(
			FString::Printf(TEXT("OasisFar_%s"), *Mesh->GetName()),
			Mesh,
			GroundCoverMat,
			FV.bIsFlower ? ELayerKind::FarFlower : ELayerKind::FarGrass,
			FV.DensityPer100m2,
			FV.MinScale,
			FV.MaxScale,
			1.0f,
			true,
			true,
			true,
			4400 + I * 97);
	}

	UE_LOG(LogERWFC, Log, TEXT("[Oasis] MeadowStreamer initialized layers=%d localWind=%d"),
		Layers.Num(), bHasLocalWindMaterials ? 1 : 0);
}

bool UOrbitalMeadowStreamer::GetCameraWorldLocation(FVector& OutWorldLoc) const
{
	const UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return false;
	}
	if (const APlayerController* PC = World->GetFirstPlayerController())
	{
		if (const APawn* Pawn = PC->GetPawn())
		{
			OutWorldLoc = Pawn->GetActorLocation();
			return true;
		}
		FRotator CamRot;
		PC->GetPlayerViewPoint(OutWorldLoc, CamRot);
		return true;
	}
	return false;
}

void UOrbitalMeadowStreamer::ProjectToStrip(const FVector& LocalCm, int32& OutStrip, double& OutX, double& OutY) const
{
	const FVector LocalM = LocalCm * 0.01;
	const double A = FMath::Atan2(-LocalM.Y, -LocalM.Z);
	int32 BestStrip = 0;
	double BestAbs = UE_DOUBLE_BIG_NUMBER;
	double BestDelta = 0.0;
	for (int32 S = 0; S < NumStrips; ++S)
	{
		const double Center = double(S) * UE_TWO_PI / 3.0;
		const double Delta = WrapAngleSigned(A - Center);
		const double AbsD = FMath::Abs(Delta);
		if (AbsD < BestAbs)
		{
			BestAbs = AbsD;
			BestStrip = S;
			BestDelta = Delta;
		}
	}
	OutStrip = BestStrip;
	OutX = LocalM.X;
	OutY = BestDelta * RadiusM;
}

void UOrbitalMeadowStreamer::ComputeDesiredCells(
	const FVector& LocalCm,
	float TileSizeM,
	float MinRadiusM,
	float MaxRadiusM,
	TSet<FIntVector>& OutDesired) const
{
	OutDesired.Reset();
	const double HalfWidthM = RadiusM * SectorRad * 0.5 - 0.6;
	const double LocalX = LocalCm.X * 0.01;
	const double LocalA = FMath::Atan2(-LocalCm.Y, -LocalCm.Z);
	const double MaxPadSq = FMath::Square(double(MaxRadiusM) + double(TileSizeM) * 0.72);
	const double MinInner = FMath::Max(0.0, double(MinRadiusM) - double(TileSizeM) * 0.72);
	const double MinInnerSq = MinInner * MinInner;

	for (int32 Strip = 0; Strip < NumStrips; ++Strip)
	{
		const double StripCenter = double(Strip) * UE_TWO_PI / 3.0;
		const double StripYCenter = WrapAngleSigned(LocalA - StripCenter) * RadiusM;
		if (FMath::Abs(StripYCenter) > HalfWidthM + double(MaxRadiusM) + double(TileSizeM))
		{
			continue;
		}
		const int32 MinIX = FMath::Max(FMath::FloorToInt((-HalfLengthM) / double(TileSizeM)),
			FMath::FloorToInt((LocalX - double(MaxRadiusM)) / double(TileSizeM)));
		const int32 MaxIX = FMath::Min(FMath::FloorToInt((HalfLengthM - 0.01) / double(TileSizeM)),
			FMath::FloorToInt((LocalX + double(MaxRadiusM)) / double(TileSizeM)));
		const int32 MinIY = FMath::Max(FMath::FloorToInt((-HalfWidthM) / double(TileSizeM)),
			FMath::FloorToInt((StripYCenter - double(MaxRadiusM)) / double(TileSizeM)));
		const int32 MaxIY = FMath::Min(FMath::FloorToInt((HalfWidthM - 0.01) / double(TileSizeM)),
			FMath::FloorToInt((StripYCenter + double(MaxRadiusM)) / double(TileSizeM)));

		for (int32 IX = MinIX; IX <= MaxIX; ++IX)
		{
			const double CX = (double(IX) + 0.5) * double(TileSizeM);
			const double DXm = CX - LocalX;
			for (int32 IY = MinIY; IY <= MaxIY; ++IY)
			{
				const double CY = (double(IY) + 0.5) * double(TileSizeM);
				const double DYm = CY - StripYCenter;
				const double DistSq = DXm * DXm + DYm * DYm;
				if (DistSq > MaxPadSq)
				{
					continue;
				}
				if (MinRadiusM > 0.f && DistSq < MinInnerSq)
				{
					continue;
				}
				OutDesired.Add(FIntVector(Strip, IX, IY));
			}
		}
	}
}

void UOrbitalMeadowStreamer::ComputeHabitatCells(float TileSizeM, TSet<FIntVector>& OutDesired) const
{
	// Every tile of the three land strips, independent of the camera position. The clamps mirror
	// ComputeDesiredCells: a cell is kept when its centre can hold a plant inside the land limits.
	OutDesired.Reset();
	const double HalfWidthM = RadiusM * SectorRad * 0.5 - 0.6;
	const int32 MinIX = FMath::FloorToInt((-HalfLengthM) / double(TileSizeM));
	const int32 MaxIX = FMath::FloorToInt((HalfLengthM - 0.01) / double(TileSizeM));
	const int32 MinIY = FMath::FloorToInt((-HalfWidthM) / double(TileSizeM));
	const int32 MaxIY = FMath::FloorToInt((HalfWidthM - 0.01) / double(TileSizeM));
	for (int32 Strip = 0; Strip < NumStrips; ++Strip)
	{
		for (int32 IX = MinIX; IX <= MaxIX; ++IX)
		{
			for (int32 IY = MinIY; IY <= MaxIY; ++IY)
			{
				OutDesired.Add(FIntVector(Strip, IX, IY));
			}
		}
	}
}

int32 UOrbitalMeadowStreamer::GetWholeHabitatCellCount() const
{
	TSet<FIntVector> Cells;
	ComputeHabitatCells(FarTileSizeMeters, Cells);
	return Cells.Num();
}

void UOrbitalMeadowStreamer::GenerateCell(const FVarietyLayer& Layer, const FIntVector& CellKey,
	float TileSizeM, TArray<FTransform>& Transforms) const
{
	const int32 Strip = CellKey.X;
	const double X0 = double(CellKey.Y) * double(TileSizeM);
	const double Y0 = double(CellKey.Z) * double(TileSizeM);
	const double TileArea = double(TileSizeM) * double(TileSizeM);
	const int32 FirstNew = Transforms.Num();
	const double RawTarget = double(Layer.DensityPer100m2) * double(DensityMultiplier) * (TileArea / 100.0);
	if (RawTarget <= 0.01)
	{
		return;
	}

	const double HalfWidthM = RadiusM * SectorRad * 0.5 - 0.6;
	const double XLimit = HalfLengthM - 1.0;
	const double YLimit = HalfWidthM - 1.0;
	const bool bIsFlower = (Layer.Kind == ELayerKind::NearFlower || Layer.Kind == ELayerKind::MidFlower || Layer.Kind == ELayerKind::FarFlower);
	const bool bIsFine = (Layer.Kind == ELayerKind::FineGrass);

	FRandomStream Rng(int32(HashCellSeed(Layer.SeedSalt, CellKey)));

	if (Layer.bUseGrid)
	{
		const int32 N = FMath::Max(1, FMath::RoundToInt(FMath::Sqrt(RawTarget)));
		const double CellStep = double(TileSizeM) / double(N);
		const double Jitter = double(FMath::Clamp(Layer.PlacementJitter, 0.f, 1.f));
		for (int32 I = 0; I < N; ++I)
		{
			for (int32 J = 0; J < N; ++J)
			{
				const double X = X0 + (double(I) + 0.5 + (Rng.FRand() - 0.5) * Jitter) * CellStep;
				const double Y = Y0 + (double(J) + 0.5 + (Rng.FRand() - 0.5) * Jitter) * CellStep;
				if (FMath::Abs(X) > XLimit || FMath::Abs(Y) > YLimit)
				{
					continue;
				}
				if (Strip == 0 && OrbitalOasisLayout::IsInsideLandingPadSolidMeters(X, Y))
				{
					continue;
				}
				const double PathDist = DistanceToPathMeters(X, Y);
				if (PathDist < 0.45)
				{
					continue;
				}
				if (bIsFine && PathDist < 1.25)
				{
					continue;
				}
				if (bIsFlower)
				{
					// Probabilistic ecological clustering keeps average density rich while painting natural drifts.
					const double Weight = FlowerDriftWeight(Strip, X, Y, Layer.FlowerSpecies, PathDist);
					if (Weight < 1.0 && Rng.FRand() > Weight)
					{
						continue;
					}
					if (Weight > 1.25 && Rng.FRand() < (Weight - 1.0) * 0.45)
					{
						const double ExtraX = FMath::Clamp(X + (Rng.FRand() - 0.5) * CellStep * 0.85, -XLimit, XLimit);
						const double ExtraY = FMath::Clamp(Y + (Rng.FRand() - 0.5) * CellStep * 0.85, -YLimit, YLimit);
						if (DistanceToPathMeters(ExtraX, ExtraY) >= 0.45
							&& !(Strip == 0 && OrbitalOasisLayout::IsInsideLandingPadSolidMeters(ExtraX, ExtraY)))
						{
							FVector Pos, Up;
							SampleSurface(Strip, ExtraX, ExtraY, Pos, Up);
							const FVector FinalUp = Layer.bAlignToSurface ? Up : FVector(0.0, -Pos.Y, -Pos.Z).GetSafeNormal();
							const double Spin = Layer.bRandomRotation ? (double(Rng.FRand()) * UE_TWO_PI) : 0.0;
							const float S = Rng.FRandRange(Layer.MinScale, Layer.MaxScale);
							Transforms.Emplace(MakeAlignedRot(FinalUp, Spin), Pos - FinalUp * 2.0, FVector(S));
						}
					}
				}
				FVector Pos, Up;
				SampleSurface(Strip, X, Y, Pos, Up);
				const FVector FinalUp = Layer.bAlignToSurface ? Up : FVector(0.0, -Pos.Y, -Pos.Z).GetSafeNormal();
				const double Spin = Layer.bRandomRotation ? (double(Rng.FRand()) * UE_TWO_PI) : 0.0;
				const float S = Rng.FRandRange(Layer.MinScale, Layer.MaxScale);
				Transforms.Emplace(MakeAlignedRot(FinalUp, Spin), Pos - FinalUp * 2.0, FVector(S));
			}
		}
	}
	else
	{
		const int32 Count = FMath::Max(0, FMath::RoundToInt(RawTarget));
		for (int32 K = 0; K < Count; ++K)
		{
			const double X = X0 + double(Rng.FRand()) * double(TileSizeM);
			const double Y = Y0 + double(Rng.FRand()) * double(TileSizeM);
			if (FMath::Abs(X) > XLimit || FMath::Abs(Y) > YLimit || DistanceToPathMeters(X, Y) < 0.45
				|| (Strip == 0 && OrbitalOasisLayout::IsInsideLandingPadSolidMeters(X, Y)))
			{
				continue;
			}
			FVector Pos, Up;
			SampleSurface(Strip, X, Y, Pos, Up);
			const FVector FinalUp = Layer.bAlignToSurface ? Up : FVector(0.0, -Pos.Y, -Pos.Z).GetSafeNormal();
			const double Spin = Layer.bRandomRotation ? (double(Rng.FRand()) * UE_TWO_PI) : 0.0;
			const float S = Rng.FRandRange(Layer.MinScale, Layer.MaxScale);
			Transforms.Emplace(MakeAlignedRot(FinalUp, Spin), Pos - FinalUp * 2.0, FVector(S));
		}
	}
	// Filter after placement so a clearing never changes the rest of a cell's RNG sequence.
	if (const auto* Hall = Habitat.IsValid() ? Habitat->HallBase.Get() : nullptr)
	{
		const FTransform Deck = Hall->GetRootComponent()->GetRelativeTransform();
		const double Reach = 11000. * Deck.GetMaximumAxisScale();
		if (FMath::Abs((X0 + TileSizeM*.5)*100. - Deck.GetLocation().X) > Reach + TileSizeM*50.) return;
		for (int32 I = Transforms.Num() - 1; I >= FirstNew; --I)
			if (Hall->Shape.InClearing(Deck.InverseTransformPosition(Transforms[I].GetLocation()), 50.))
				Transforms.RemoveAtSwap(I, 1, EAllowShrinking::No);
	}
}

void UOrbitalMeadowStreamer::RemoveCell(FVarietyLayer& Layer, const FIntVector& CellKey)
{
	FTileInstances Tile;
	if (Layer.ActiveCells.RemoveAndCopyValue(CellKey, Tile) && !Tile.Ids.IsEmpty())
	{
		if (IsValid(Layer.Component))
		{
			Layer.Component->RemoveInstancesById(Tile.Ids, false);
		}
		Layer.InstanceTotal = FMath::Max(0, Layer.InstanceTotal - Tile.Ids.Num());
	}
}

void UOrbitalMeadowStreamer::UpdateTier(
	FTierState& State,
	const FVector& LocalCm,
	float TileSizeM,
	float MinRadiusM,
	float MaxRadiusM,
	int32 MaxBuildsPerFrame,
	bool bRefresh,
	uint8 TierIndex,
	bool bWholeHabitat)
{
	auto MatchesTier = [TierIndex](ELayerKind Kind) -> bool
	{
		if (TierIndex == 0)
		{
			return Kind == ELayerKind::NearGrass || Kind == ELayerKind::NearFlower;
		}
		if (TierIndex == 1)
		{
			return Kind == ELayerKind::MidGrass || Kind == ELayerKind::MidFlower;
		}
		if (TierIndex == 2) return Kind == ELayerKind::FarGrass || Kind == ELayerKind::FarFlower;
		return Kind == ELayerKind::FineGrass;
	};

	int32 Strip = 0;
	double X = 0.0, Y = 0.0;
	ProjectToStrip(LocalCm, Strip, X, Y);
	const FIntVector CenterCell(
		Strip,
		FMath::FloorToInt(X / double(TileSizeM)),
		FMath::FloorToInt(Y / double(TileSizeM)));

	if (bWholeHabitat && State.bWholeHabitatCompleted && !bRefresh)
	{
		return;
	}

	// Recenter before crossing the fade margin. Include an extra margin for
	// arc vs chord length and reduce the annulus hole when the viewer flies up.
	const FVector CenterM = LocalCm * .01;
	const double Margin = .25 * TileSizeM;
	const bool bReconcile = bRefresh
		|| State.DesiredCells.IsEmpty()
		|| (!bWholeHabitat && FVector::DistSquared(CenterM, State.LastCenterM) >= Margin * Margin);
	bool bRemovedAny = false;
	if (bReconcile)
	{
		State.LastCenterM = CenterM;
		if (bWholeHabitat)
		{
			// The far layers are not camera-centred: every land tile of the habitat stays
			// desired while the viewer is inside, so nothing fades out at a fixed radius.
			ComputeHabitatCells(TileSizeM, State.DesiredCells);
		}
		else
		{
			const double Altitude = RadiusM - FMath::Sqrt(CenterM.Y * CenterM.Y + CenterM.Z * CenterM.Z);
			const double Inner = FMath::Sqrt(FMath::Max(0., FMath::Square(double(MinRadiusM)) - Altitude * Altitude));
			const double Arc = 2. * RadiusM * FMath::Asin(FMath::Clamp(double(MaxRadiusM) / (2. * RadiusM), -1., 1.));
			ComputeDesiredCells(LocalCm, TileSizeM, FMath::Max(0., Inner - Margin), Arc + Margin, State.DesiredCells);
		}

		TArray<FIntVector> ToRemove;
		for (const FIntVector& Existing : State.BuiltCells)
		{
			if (!State.DesiredCells.Contains(Existing))
			{
				ToRemove.Add(Existing);
			}
		}
		bRemovedAny = !ToRemove.IsEmpty();
		if (!ToRemove.IsEmpty() && ToRemove.Num() == State.BuiltCells.Num())
		{
			// Completely disjoint views (teleports between strips) can discard entire batches.
			State.BuiltCells.Reset();
			for (FVarietyLayer& Layer : Layers)
			{
				if (MatchesTier(Layer.Kind)) ClearLayer(Layer);
			}
		}
		else if (!ToRemove.IsEmpty())
		{
			for (const FIntVector& Key : ToRemove)
			{
				State.BuiltCells.Remove(Key);
			}
			// Batch all departing instance IDs per layer into one ISM RemoveInstancesById submission.
			TArray<FPrimitiveInstanceId> LayerRemovals;
			for (FVarietyLayer& Layer : Layers)
			{
				if (!MatchesTier(Layer.Kind)) continue;
				LayerRemovals.Reset();
				for (const FIntVector& Key : ToRemove)
				{
					FTileInstances Tile;
					if (Layer.ActiveCells.RemoveAndCopyValue(Key, Tile) && !Tile.Ids.IsEmpty())
					{
						LayerRemovals.Append(Tile.Ids);
						Layer.InstanceTotal = FMath::Max(0, Layer.InstanceTotal - Tile.Ids.Num());
					}
				}
				if (!LayerRemovals.IsEmpty() && IsValid(Layer.Component))
				{
					Layer.Component->RemoveInstancesById(LayerRemovals, false);
				}
			}
		}

		State.PendingBuild.Reset();
		for (const FIntVector& Desired : State.DesiredCells)
		{
			if (!State.BuiltCells.Contains(Desired))
			{
				State.PendingBuild.Add(Desired);
			}
		}
		// Prioritize closest tiles first so immediate surroundings carpet in instantaneously.
		State.PendingBuild.Sort([&](const FIntVector& A, const FIntVector& B)
		{
			const double DistA = FMath::Square(double(A.Y - CenterCell.Y)) + FMath::Square(double(A.Z - CenterCell.Z)) + (A.X == CenterCell.X ? 0.0 : 100.0);
			const double DistB = FMath::Square(double(B.Y - CenterCell.Y)) + FMath::Square(double(B.Z - CenterCell.Z)) + (B.X == CenterCell.X ? 0.0 : 100.0);
			return DistA > DistB;
		});
	}

	// A teleport invalidates the queue, but never bypasses the per-frame build budget.
	const int32 Budget = FMath::Min(MaxBuildsPerFrame, State.PendingBuild.Num());
	if (bWholeHabitat && State.PendingBuild.IsEmpty() && State.BuiltCells.Num() == State.DesiredCells.Num() && !State.DesiredCells.IsEmpty())
	{
		State.bWholeHabitatCompleted = true;
	}
	if (!bRemovedAny && Budget == 0) return;

	TArray<FIntVector, TInlineAllocator<32>> Keys;
	for (int32 K = 0; K < Budget; ++K)
	{
		const FIntVector Key = State.PendingBuild.Pop(EAllowShrinking::No);
		Keys.Add(Key);
		State.BuiltCells.Add(Key);
	}

	// One ISM submission per variety per frame. Unchanged tiles contribute only a cached box.
	TArray<FTransform> Batch;
	for (FVarietyLayer& Layer : Layers)
	{
		if (!MatchesTier(Layer.Kind) || !IsValid(Layer.Component) || !Layer.Component->GetStaticMesh()) continue;
		Batch.Reset();
		TArray<int32, TInlineAllocator<32>> Counts;
		const FBox MeshBox = Layer.Component->GetStaticMesh()->GetBounds().GetBox();
		const double Pad = (MeshBox.GetCenter().Size() + MeshBox.GetExtent().Size())
			* FMath::Max(FMath::Abs(Layer.MinScale), FMath::Abs(Layer.MaxScale));
		for (const FIntVector& Key : Keys)
		{
			const int32 First = Batch.Num();
			GenerateCell(Layer, Key, TileSizeM, Batch);
			Counts.Add(Batch.Num() - First);
			FTileInstances& Tile = Layer.ActiveCells.Add(Key);
			for (int32 I = First; I < Batch.Num(); ++I) Tile.Bounds += Batch[I].GetLocation();
			if (Tile.Bounds.IsValid) Tile.Bounds = Tile.Bounds.ExpandBy(Pad);
		}
		FBox LocalBox(ForceInit);
		for (const auto& Pair : Layer.ActiveCells) LocalBox += Pair.Value.Bounds;
		Layer.Component->SetTileBounds(LocalBox);
		if (!Batch.IsEmpty())
		{
			const TArray<FPrimitiveInstanceId> Ids = Layer.Component->AddInstancesById(Batch, false, false);
			check(Ids.Num() == Batch.Num());
			Layer.InstanceTotal += Ids.Num();
			int32 Offset = 0;
			for (int32 K = 0; K < Keys.Num(); ++K)
			{
				if (Counts[K] > 0) Layer.ActiveCells.FindChecked(Keys[K]).Ids.Append(Ids.GetData() + Offset, Counts[K]);
				Offset += Counts[K];
			}
		}
	}
	if (bWholeHabitat && State.PendingBuild.IsEmpty() && State.BuiltCells.Num() == State.DesiredCells.Num() && !State.DesiredCells.IsEmpty())
	{
		State.bWholeHabitatCompleted = true;
	}
}

void UOrbitalMeadowStreamer::ClearLayer(FVarietyLayer& Layer)
{
	if (Layer.Component)
	{
		Layer.Component->SetTileBounds(FBox(ForceInit));
		if (Layer.InstanceTotal > 0) Layer.Component->ClearInstances();
	}
	Layer.ActiveCells.Reset();
	Layer.InstanceTotal = 0;
}

void UOrbitalMeadowStreamer::ClearAllTiles()
{
	for (FVarietyLayer& Layer : Layers) ClearLayer(Layer);
	NearState = {};
	FineState = {};
	MidState = {};
	FarState = {};
	bStreamingActive = false;
}

void UOrbitalMeadowStreamer::RefreshNow(const FVector& CameraWorldLocation)
{
	AOrbitalHabitat* OwnerHab = Habitat.Get();
	if (!bInitialized || !OwnerHab || !OwnerHab->GetStaticMeshComponent())
	{
		return;
	}
	UpdateStreaming(CameraWorldLocation, 0.f);
}

void UOrbitalMeadowStreamer::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bInitialized || !Habitat.IsValid())
	{
		return;
	}
	FVector CamWorld;
	if (!GetCameraWorldLocation(CamWorld))
	{
		return;
	}
	UpdateStreaming(CamWorld, DeltaTime);
}

void UOrbitalMeadowStreamer::UpdateStreaming(const FVector& CamWorld, float DeltaTime)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Orbital_StreamMeadow);
	const FVector LocalCm = Habitat->GetStaticMeshComponent()->GetComponentTransform().InverseTransformPosition(CamWorld);
	const double RadialM = FMath::Sqrt(LocalCm.Y * LocalCm.Y + LocalCm.Z * LocalCm.Z) * 0.01;
	const double AbsXM = FMath::Abs(LocalCm.X) * 0.01;
	// Enter requires strict interior bounds; exit adds hysteresis so skiff flights grazing
	// the cylinder boundary never wipe and rebuild all 450k+ meadow instances.
	const double HalfLenLimit = bViewerInsideHabitat ? ViewerExitHalfLengthMeters : ViewerInsideHalfLengthMeters;
	const double RadialLimit = bViewerInsideHabitat ? ViewerExitRadiusMeters : ViewerInsideRadiusMeters;
	const bool bInsideHabitat = (AbsXM <= HalfLenLimit) && (RadialM <= RadialLimit);

	if (!bInsideHabitat)
	{
		bViewerInsideHabitat = false;
		if (bStreamingActive)
		{
			ClearAllTiles();
		}
		LastLocalCameraCm = LocalCm;
		bHasLastCamera = true;
		return;
	}
	bViewerInsideHabitat = true;

	const double MoveDistCm = bHasLastCamera ? FVector::Dist(LocalCm, LastLocalCameraCm) : 1.0e9;
	const double SpeedCmPerSec = (DeltaTime > 1e-4f && bHasLastCamera) ? (MoveDistCm / double(DeltaTime)) : 0.0;
	const bool bRefresh = !bStreamingActive || !bHasLastCamera || MoveDistCm > 4500.0;
	// Throttle near-tile build during supersonic skiff flights so traversal never hitches.
	const int32 NearBudget = (!bRefresh && SpeedCmPerSec > 7000.0) ? 2 : MaxNearTilesPerFrame;

	bStreamingActive = true;
	LastLocalCameraCm = LocalCm;
	bHasLastCamera = true;

	UpdateTier(NearState, LocalCm, NearTileSizeMeters, 0.f, NearRadiusMeters, NearBudget, bRefresh, 0, false);
	// Fine grass has a shorter lifetime than the near tile containing it.
	UpdateTier(FineState, LocalCm, NearTileSizeMeters, 0.f, FineGrassRadiusMeters, NearBudget, bRefresh, 3, false);
	UpdateTier(MidState, LocalCm, MidTileSizeMeters, MidInnerRadiusMeters, MidOuterRadiusMeters, MaxMidTilesPerFrame, bRefresh, 1, false);
	// Far grass and flowers fill the entire habitat (not a camera-centered disc), so no
	// viewpoint inside the cylinder has grass clipped at a radius.
	UpdateTier(FarState, LocalCm, FarTileSizeMeters, FarInnerRadiusMeters, 0.f, MaxFarTilesPerFrame, bRefresh, 2, true);
}

void UOrbitalMeadowStreamer::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearAllTiles();
	Super::EndPlay(EndPlayReason);
}

int32 UOrbitalMeadowStreamer::GetActiveNearGrassCount() const
{
	int32 Total = 0;
	for (const FVarietyLayer& L : Layers)
	{
		if (L.Kind == ELayerKind::NearGrass) Total += L.InstanceTotal;
	}
	return Total;
}

int32 UOrbitalMeadowStreamer::GetActiveNearFlowerCount() const
{
	int32 Total = 0;
	for (const FVarietyLayer& L : Layers)
	{
		if (L.Kind == ELayerKind::NearFlower) Total += L.InstanceTotal;
	}
	return Total;
}

int32 UOrbitalMeadowStreamer::GetActiveFineGrassCount() const
{
	int32 Total = 0;
	for (const FVarietyLayer& L : Layers)
	{
		if (L.Kind == ELayerKind::FineGrass) Total += L.InstanceTotal;
	}
	return Total;
}

int32 UOrbitalMeadowStreamer::GetActiveMidGrassCount() const
{
	int32 Total = 0;
	for (const FVarietyLayer& L : Layers)
	{
		if (L.Kind == ELayerKind::MidGrass) Total += L.InstanceTotal;
	}
	return Total;
}

int32 UOrbitalMeadowStreamer::GetActiveMidFlowerCount() const
{
	int32 Total = 0;
	for (const FVarietyLayer& L : Layers)
	{
		if (L.Kind == ELayerKind::MidFlower) Total += L.InstanceTotal;
	}
	return Total;
}

int32 UOrbitalMeadowStreamer::GetActiveFarGrassCount() const
{
	int32 Total = 0;
	for (const FVarietyLayer& L : Layers)
	{
		if (L.Kind == ELayerKind::FarGrass) Total += L.InstanceTotal;
	}
	return Total;
}

int32 UOrbitalMeadowStreamer::GetActiveFarFlowerCount() const
{
	int32 Total = 0;
	for (const FVarietyLayer& L : Layers)
	{
		if (L.Kind == ELayerKind::FarFlower) Total += L.InstanceTotal;
	}
	return Total;
}

int32 UOrbitalMeadowStreamer::GetActiveCellCount() const
{
	return NearState.BuiltCells.Num() + MidState.BuiltCells.Num() + FarState.BuiltCells.Num();
}
