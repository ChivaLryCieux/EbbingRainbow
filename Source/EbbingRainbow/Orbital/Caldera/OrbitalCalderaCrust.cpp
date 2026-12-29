#include "Orbital/Caldera/OrbitalCalderaRift.h"
#include "Orbital/World/OrbitalEditableActors.h"
#include "Orbital/Framework/OrbitalLocalISM.h"
#include "Orbital/World/OrbitalTerrain.h"
#include "Orbital/World/OrbitalTerrainMesh.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace OrbitalCalderaRift
{
namespace
{
	struct FPlate
	{
		FVector Centre;
		double Lift, Width, Tilt, Depth;
		bool bIsAnchor = false;
		bool bIsBreachPlug = false;
		bool bIsBreachHole = false;
	};

	// Shell 0 (Outer Basalt Crust): 29 Voronoi sites.
	// - 6 grounded anchors (-X, +Z, MonolithDirs[0..3]) stay firmly anchored (Lift=0, Tilt=0).
	// - 4 breach plugs (Layer0Breaches[0..3]) blow outward & shrink away during shatter.
	// - 19 surrounding crust slabs blast slightly outward & tilt to expose Layer 1.
	const FPlate Shell0Plates[] = {
		// Anchors (0..5)
		{-FVector::ForwardVector, 0, .94, 0, 44, true, false, false},
		{FVector::UpVector,       0, .88, 0, 36, true, false, false},
		{MonolithDirs[0],         0, .92, 0, 46, true, false, false},
		{MonolithDirs[1],         0, .90, 0, 40, true, false, false},
		{MonolithDirs[2],         0, .87, 0, 36, true, false, false},
		{MonolithDirs[3],         0, .85, 0, 42, true, false, false},
		// Breach plugs (6..9)
		{Layer0Breaches[0], 195., .96, 135., 30., false, true, false},
		{Layer0Breaches[1], 195., .96, 125., 30., false, true, false},
		{Layer0Breaches[2], 195., .96, 140., 30., false, true, false},
		{Layer0Breaches[3], 195., .96, 130., 30., false, true, false},
		// Surrounding blasted slabs (10..28)
		{{1., .04, .05},     -14., .82,  10., 32., false, false, false},
		{{.71, .08, -.70},    36., .78, -14., 38., false, false, false},
		{{-.52, .70, .49},   -10., .86,  11., 34., false, false, false},
		{{.53, -.42, .73},    30., .84,  15., 42., false, false, false},
		{{-.43, -.83, -.36},  18., .91, -11., 44., false, false, false},
		{{.74, .67, -.10},   -12., .92,   9., 36., false, false, false},
		{{.50, -.86, .14},   -14., .77,  12., 30., false, false, false},
		{{-.22, .25, -.94},   26., .80,  16., 38., false, false, false},
		{{-.75, .11, .65},    16., .88, -13., 40., false, false, false},
		{{-.68, .16, -.72},  -13., .82,  -9., 34., false, false, false},
		{{-.01, .65, .76},    42., .76,  17., 36., false, false, false},
		{{-.40, -.89, .23},   28., .79, -15., 38., false, false, false},
		{{.13, .63, -.77},    -8., .91,   8., 42., false, false, false},
		{{.25, .89, .38},     22., .90, -12., 44., false, false, false},
		{{-.82, .58, .05},    34., .78,  15., 32., false, false, false},
		{{-.83, -.49, .26},  -11., .88, -11., 28., false, false, false},
		{{.53, .13, .84},    -12., .80,  10., 36., false, false, false},
		{{.91, -.31, -.28},   14., .84, -10., 40., false, false, false},
		{{.30, -.50, -.81},   46., .76,  17., 34., false, false, false}
	};

	// Each corner is the intersection of two great-circle bisectors. Keep only
	// intersections on this site's side of every other bisector.
	TArray<FVector> CellCorners(const TArray<FVector>& Sites, int32 Index, FVector X, FVector Y)
	{
		const FVector C = Sites[Index];
		TArray<FVector> Corners;
		for (int32 J = 0; J < Sites.Num(); ++J)
		for (int32 K = J + 1; K < Sites.Num(); ++K)
		{
			if (J == Index || K == Index) continue;
			FVector V = (C - Sites[J]) ^ (C - Sites[K]);
			if (!V.Normalize()) continue;
			if ((V | C) < 0.) V = -V;
			if (!Sites.ContainsByPredicate([&](const FVector& S) { return (V | (S - C)) > 1.e-7; }))
				Corners.Add(V);
		}
		Corners.Sort([&](const FVector& A, const FVector& B)
		{
			return FMath::Atan2(A | Y, A | X) < FMath::Atan2(B | Y, B | X);
		});
		return Corners;
	}

	int32 FindEdgeNeighbor(const TArray<FVector>& Sites, int32 SelfIndex, const FVector& MidDir)
	{
		int32 BestIdx = INDEX_NONE;
		double BestDot = -2.0;
		for (int32 J = 0; J < Sites.Num(); ++J)
		{
			if (J == SelfIndex) continue;
			const double D = MidDir | Sites[J];
			if (D > BestDot)
			{
				BestDot = D;
				BestIdx = J;
			}
		}
		return BestIdx;
	}

	struct FCrustMesh
	{
		TArray<FVector> Points, Normals;
		TArray<int32> Indices;
		TArray<FLinearColor> Masks;

		int32 Vertex(const FVector& P, float Height, float Scarp, float Heat = 0.f)
		{
			Masks.Emplace(FMath::Clamp(Height, 0.f, 1.f), Scarp, Heat, 1.f);
			Normals.Add(FVector::ZeroVector);
			return Points.Add(P);
		}

		void Face(int32 A, int32 B, int32 C)
		{
			const FVector N = (Points[C] - Points[A]) ^ (Points[B] - Points[A]);
			Indices.Append({A, B, C});
			Normals[A] += N;
			Normals[B] += N;
			Normals[C] += N;
		}

		void FaceOriented(int32 A, int32 B, int32 C, const FVector& ExpectedNormal)
		{
			FVector N = (Points[C] - Points[A]) ^ (Points[B] - Points[A]);
			if ((N | ExpectedNormal) < 0.)
			{
				Swap(B, C);
				N = -N;
			}
			Indices.Append({A, B, C});
			Normals[A] += N;
			Normals[B] += N;
			Normals[C] += N;
		}

		// Sweep from the top centre out to the rim, down the fault, then back
		// to the bottom centre. Adjacent rings share indices, including the seam.
		void Join(int32 Prev, int32 Next, int32 Count)
		{
			for (int32 I = 0; I < Count; ++I)
			{
				const int32 J = (I + 1) % Count;
				Face(Prev + I, Prev + J, Next + I);
				Face(Prev + J, Next + J, Next + I);
			}
		}

		void Commit(UOrbitalTerrainMesh& Mesh, double Unit, bool bHasCollision)
		{
			for (int32 I = 0; I < Points.Num(); ++I)
			{
				if (!Normals[I].Normalize())
				{
					Normals[I] = Points[I].GetSafeNormal(1e-6, FVector::UpVector);
				}
				const double Slope = Normals[I] | Points[I].GetSafeNormal();
				if (Masks[I].G == 0.f) Masks[I].G = float(FMath::Clamp(5. * (1. - Slope), 0., 1.));
				Points[I] *= Unit;
			}
			Mesh.IdentifySurface(Points, Indices);
			Mesh.bUseAsyncCooking = false;
			Mesh.bUseComplexAsSimpleCollision = true;
			Mesh.CreateMeshSection_LinearColor(0, Points, Indices, Normals, {}, Masks, {}, bHasCollision, false);
		}
	};

	void AppendVoronoiPlate(
		FCrustMesh& Out,
		const FOrbitalTerrain* Terrain,
		const TArray<FVector>& Sites,
		const TArray<bool>& SiteIsBreach,
		int32 PlateIndex,
		const FPlate& Plate,
		double BaseRadiusM,
		int32 Rings,
		double Unit,
		bool bUseFlange,
		int32 SeedSalt)
	{
		const FVector C = Sites[PlateIndex];
		FVector X, Y;
		C.FindBestAxisVectors(X, Y);
		Y = C ^ X;
		const FVector Lean = X * FMath::Cos(PlateIndex * 2.4) + Y * FMath::Sin(PlateIndex * 2.4);
		const TArray<FVector> Corners = CellCorners(Sites, PlateIndex, X, Y);
		if (Corners.Num() < 3) return;

		TArray<bool> EdgeTouchesBreach;
		EdgeTouchesBreach.SetNumZeroed(Corners.Num());
		if (bUseFlange)
		{
			for (int32 E = 0; E < Corners.Num(); ++E)
			{
				const FVector Mid = (Corners[E] + Corners[(E + 1) % Corners.Num()]).GetSafeNormal();
				const int32 Neighbor = FindEdgeNeighbor(Sites, PlateIndex, Mid);
				EdgeTouchesBreach[E] = (Neighbor != INDEX_NONE && SiteIsBreach.IsValidIndex(Neighbor) && SiteIsBreach[Neighbor]);
			}
		}

		FRandomStream Noise(SeedSalt + PlateIndex * 977);
		TArray<FVector> Rim;
		TArray<double> RimFlange;
		for (int32 E = 0; E < Corners.Num(); ++E)
		{
			const FVector A = Corners[E], B = Corners[(E + 1) % Corners.Num()];
			const int32 Samples = FMath::Max(1, FMath::RoundToInt((B - A).Size() * Rings * 2.6));
			const int32 PrevE = (E + Corners.Num() - 1) % Corners.Num();
			const int32 NextE = (E + 1) % Corners.Num();
			for (int32 I = 0; I < Samples; ++I)
			{
				const FVector V = FMath::Lerp(A, B, double(I) / Samples).GetSafeNormal();
				const double Chip = bUseFlange
					? Noise.FRandRange(.95f, 1.f)
					: (Noise.FRandRange(.91f, 1.f) - (Noise.FRand() < .12f ? .085 : 0.));
				Rim.Add((V / FMath::Max(0.2, V | C) - C) * (Plate.Width * Chip));
				if (bUseFlange)
				{
					bool bNearBreach = EdgeTouchesBreach[E];
					if (I == 0) bNearBreach = bNearBreach || EdgeTouchesBreach[PrevE];
					if (I == Samples - 1) bNearBreach = bNearBreach || EdgeTouchesBreach[NextE];
					// Solid-to-solid seams flare underneath so zero exterior pinhole rays leak through.
					// Breach edges stay slightly pulled back so navigation tunnels stay wide and clear.
					RimFlange.Add(bNearBreach ? 0.96 : 1.13);
				}
				else
				{
					RimFlange.Add(1.0);
				}
			}
		}
		const int32 N = Rim.Num();
		if (N < 3) return;

		auto SampleH = [&](const FVector& D) -> double
		{
			return Terrain ? (double(Terrain->Offset(D)) / Unit) : 0.0;
		};
		auto Top = [&](FVector Offset)
		{
			const FVector D = (C + Offset).GetSafeNormal();
			const double H = SampleH(D);
			const double R = BaseRadiusM + H;
			return Out.Vertex(D * R, float(.5 + H / 71.28), 0.f);
		};

		// Centre each site inside a short tangent triangle at its authored height
		// so survey anchor rays never hit a high-valence fan tip.
		const double H0 = SampleH(C);
		const double R0 = BaseRadiusM + H0;
		double Pad = 2.;
		for (const FVector& V : Rim) Pad = FMath::Min(Pad, .45 * V.Size() * R0 / Rings);
		const int32 Centre = Out.Points.Num();
		const FVector Corners2D[] = {X, -.5 * X + .8660254 * Y, -.5 * X - .8660254 * Y};
		for (const FVector& V : Corners2D) Out.Vertex(C * R0 + V * Pad, float(.5 + H0 / 71.28), 0.f);
		Out.Face(Centre, Centre + 2, Centre + 1);
		int32 Last = Out.Points.Num();
		for (const FVector& V : Rim) Top(V / Rings);
		auto Nearest = [&](int32 I)
		{
			int32 Best = 0;
			for (int32 K = 1; K < 3; ++K)
				if ((Rim[I] | Corners2D[K]) > (Rim[I] | Corners2D[Best])) Best = K;
			return Centre + Best;
		};
		for (int32 I = 0; I < N; ++I)
		{
			const int32 J = (I + 1) % N;
			const int32 A = Nearest(I), B = Nearest(J);
			if (A != B) Out.Face(A, B, Last + I);
			Out.Face(B, Last + J, Last + I);
		}
		for (int32 L = 2; L <= Rings; ++L)
		{
			const int32 Next = Out.Points.Num();
			for (const FVector& V : Rim) Top(V * (double(L) / Rings));
			Out.Join(Last, Next, N);
			Last = Next;
		}

		// Recessed oxide seam between rock beds, then a torn, tapering underside.
		const int32 Lip = Last;
		struct FBed { double Depth, Width, Roughness; float Height, Scarp; bool bAllowFlange; float Heat = 0.f; };
		const FBed Beds[] = {
			{.09, 1.,   .012, .36f,  .86f, false},
			{.32, .965, .022, .22f,  .98f, true},
			{.37, .918, .017, .035f, .12f, true, 1.f},
			{.43, .966, .023, .29f,  .90f, true},
			{.74, .89,  .048, .25f,  1.0f, true},
			{1.,  .72,  .09,  .16f,  .95f, false},
			{1.15,.42,  .08,  .12f,  .98f, false}
		};
		for (const FBed& Bed : Beds)
		{
			const int32 Next = Out.Points.Num();
			for (int32 I = 0; I < N; ++I)
			{
				const double Chip = Noise.FRandRange(-1.f, 1.f) * Bed.Roughness;
				const double FlangeScale = (bUseFlange && Bed.bAllowFlange) ? RimFlange[I] : 1.0;
				const double RadialWidth = FMath::Max(0.25, Bed.Width * FlangeScale + Chip);
				const FVector D = (C + Rim[I] * RadialWidth).GetSafeNormal();
				const double R = Out.Points[Lip + I].Size() - Plate.Depth * (Bed.Depth - Chip);
				Out.Vertex(D * R, Bed.Height, Bed.Scarp, Bed.Heat);
			}
			Out.Join(Last, Next, N);
			Last = Next;
		}
		const int32 Base = Out.Vertex(C * (BaseRadiusM - 1.35 * Plate.Depth), .18f, 1.f);
		for (int32 I = 0; I < N; ++I) Out.Face(Last + I, Last + (I + 1) % N, Base);
	}

	// Preview vertices are in actor space, runtime vertices already include the planet scale.
	UMaterialInstanceDynamic* CreateRegolithMID(UObject* Outer, float RadiusCm)
	{
		auto* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_CalderaRegolith.M_CalderaRegolith"));
		if (!Base) return nullptr;
		auto* MID = UMaterialInstanceDynamic::Create(Base, Outer);
		MID->SetScalarParameterValue(TEXT("MetresPerUnit"), float(ReferenceRadius) / RadiusCm);
		return MID;
	}

	UMaterialInstanceDynamic* CreateStrataMID(UObject* Outer, int32 LayerIndex)
	{
		UMaterialInterface* Strata = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_OrbitalStrata.M_OrbitalStrata"));
		if (!Strata) return nullptr;
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Strata, Outer);
		ApplyOrbitalStrataMaterialParams(MID, false);
		if (LayerIndex == 1)
		{
			// Warm ochre-bronze middle mantle with glowing amber seams.
			MID->SetVectorParameterValue(TEXT("Basin"), FLinearColor(.04f, .018f, .012f));
			MID->SetVectorParameterValue(TEXT("Shelf"), FLinearColor(.36f, .20f, .10f));
			MID->SetVectorParameterValue(TEXT("Crown"), FLinearColor(.78f, .60f, .40f));
			MID->SetVectorParameterValue(TEXT("Scarp"), FLinearColor(.11f, .065f, .045f));
			MID->SetVectorParameterValue(TEXT("VeinColor"), FLinearColor(1.0f, .54f, .12f));
			MID->SetScalarParameterValue(TEXT("VeinStrength"), 0.72f);
		}
		else if (LayerIndex == 2)
		{
			// Deep obsidian-indigo inner lithosphere with electric blue-white veins.
			MID->SetVectorParameterValue(TEXT("Basin"), FLinearColor(.012f, .015f, .030f));
			MID->SetVectorParameterValue(TEXT("Shelf"), FLinearColor(.065f, .072f, .11f));
			MID->SetVectorParameterValue(TEXT("Crown"), FLinearColor(.24f, .26f, .38f));
			MID->SetVectorParameterValue(TEXT("Scarp"), FLinearColor(.028f, .032f, .055f));
			MID->SetVectorParameterValue(TEXT("VeinColor"), FLinearColor(.42f, .68f, 1.0f));
			MID->SetScalarParameterValue(TEXT("VeinStrength"), 0.95f);
		}
		return MID;
	}

	TArray<FPlate> BuildInnerSites(int32 LayerIndex)
	{
		TArray<FPlate> OutSites;
		if (LayerIndex == 1)
		{
			// Layer 1: 4 shields behind L0 breaches, 4 open L1 breaches, full-sphere balanced fillers.
			for (const FVector& D : Layer0Breaches)
			{
				OutSites.Add({D, 0.0, 0.96, 0.0, 28.0, false, false, false});
			}
			for (const FVector& D : Layer1Breaches)
			{
				OutSites.Add({D, 0.0, 0.0, 0.0, 0.0, false, false, true});
			}
			// Explicitly seal the mid-span wall between L1B[2] and L2B[2] in the southern hemisphere.
			OutSites.Add({FVector(0.27, -0.71, -0.65).GetSafeNormal(), 0.0, 0.96, 0.0, 28.0, false, false, false});

			const int32 TotalFib = 128;
			const double MinDotLimit = FMath::Cos(FMath::DegreesToRadians(24.0));
			const double BreachDotLimit = FMath::Cos(FMath::DegreesToRadians(20.0));
			FRandomStream Rng(0xC1A1);
			for (int32 I = 0; I < TotalFib; ++I)
			{
				const double Z = 1.0 - (2.0 * I + 1.0) / double(TotalFib);
				const double XY = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z));
				const double Theta = 2.3999632297 * I + 0.55;
				const FVector Dir(XY * FMath::Cos(Theta), XY * FMath::Sin(Theta), Z);
				bool bOk = true;
				for (int32 K = 0; K < OutSites.Num(); ++K)
				{
					const double Limit = OutSites[K].bIsBreachHole ? BreachDotLimit : MinDotLimit;
					if ((Dir | OutSites[K].Centre) > Limit)
					{
						bOk = false;
						break;
					}
				}
				if (bOk)
				{
					OutSites.Add({Dir, 0.0, Rng.FRandRange(0.91f, 0.96f), 0.0, Rng.FRandRange(22.f, 30.f), false, false, false});
				}
			}
		}
		else
		{
			// Layer 2: 4 shields behind L0 breaches, 4 shields behind L1 breaches, 3 open L2 breaches, full-sphere balanced fillers.
			for (const FVector& D : Layer0Breaches)
			{
				OutSites.Add({D, 0.0, 0.96, 0.0, 20.0, false, false, false});
			}
			for (const FVector& D : Layer1Breaches)
			{
				OutSites.Add({D, 0.0, 0.96, 0.0, 20.0, false, false, false});
			}
			for (const FVector& D : Layer2Breaches)
			{
				OutSites.Add({D, 0.0, 0.0, 0.0, 0.0, false, false, true});
			}
			OutSites.Add({FVector(0.27, -0.71, -0.65).GetSafeNormal(), 0.0, 0.96, 0.0, 20.0, false, false, false});

			const int32 TotalFib = 128;
			const double MinDotLimit = FMath::Cos(FMath::DegreesToRadians(24.0));
			const double BreachDotLimit = FMath::Cos(FMath::DegreesToRadians(20.0));
			FRandomStream Rng(0xC2B2);
			for (int32 I = 0; I < TotalFib; ++I)
			{
				const double Z = 1.0 - (2.0 * I + 1.0) / double(TotalFib);
				const double XY = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z));
				const double Theta = 2.3999632297 * I + 1.17;
				const FVector Dir(XY * FMath::Cos(Theta), XY * FMath::Sin(Theta), Z);
				bool bOk = true;
				for (int32 K = 0; K < OutSites.Num(); ++K)
				{
					const double Limit = OutSites[K].bIsBreachHole ? BreachDotLimit : MinDotLimit;
					if ((Dir | OutSites[K].Centre) > Limit)
					{
						bOk = false;
						break;
					}
				}
				if (bOk)
				{
					OutSites.Add({Dir, 0.0, Rng.FRandRange(0.92f, 0.96f), 0.0, Rng.FRandRange(16.f, 22.f), false, false, false});
				}
			}
		}
		return OutSites;
	}
}

FTransform ComputeShell0PlateTransform(const FShell0PlateAnim& Data, float RadiusCm, float Alpha)
{
	Alpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
	if (Alpha <= 0.0f) return FTransform::Identity;

	const double Unit = double(RadiusCm) / ReferenceRadius;
	const FVector Pivot = Data.SiteDir * double(RadiusCm);

	if (Data.bIsAnchor)
	{
		if (Alpha >= 1.0f || Alpha >= 0.40f) return FTransform::Identity;
		const double Env = (1.0 - Alpha / 0.40);
		const double TremorCm = 42.0 * Unit * Env * FMath::Sin(Alpha * 55.0);
		return FTransform(FQuat::Identity, Data.SiteDir * TremorCm, FVector::OneVector);
	}

	if (Data.bIsBreachPlug)
	{
		const double OutE = FMath::Pow(double(Alpha), 0.75);
		const double ShiftCm = Data.LiftM * Unit * OutE;
		const FQuat Rot(Data.TiltAxis, FMath::DegreesToRadians(Data.TiltDeg * double(Alpha)));
		const double ShrinkT = FMath::Clamp((double(Alpha) - 0.45) / 0.55, 0.0, 1.0);
		const double Scale = FMath::Lerp(1.0, 0.04, ShrinkT * ShrinkT);
		const FVector T = Pivot + Data.SiteDir * ShiftCm - Rot.RotateVector(Pivot * Scale);
		return FTransform(Rot, T, FVector(Scale));
	}

	const double Inv = 1.0 - double(Alpha);
	const double Ease = 1.0 - Inv * Inv * Inv;
	const double ShiftCm = Data.LiftM * Unit * Ease;
	const FQuat Rot(Data.TiltAxis, FMath::DegreesToRadians(Data.TiltDeg * Ease));
	const FVector T = Pivot + Data.SiteDir * ShiftCm - Rot.RotateVector(Pivot);
	return FTransform(Rot, T, FVector::OneVector);
}

void BuildIntactSurface(const FOrbitalTerrain& Terrain, UOrbitalTerrainMesh& Mesh, float RadiusCm, int32 Steps, bool bCreateCollision)
{
	const double Unit = double(RadiusCm) / ReferenceRadius;
	const double CosCut = FMath::Cos(VentCutRadiusM / ReferenceRadius);
	const double VentH = double(Terrain.Offset(VentDir)) / Unit;
	const double VentSurfaceR = ReferenceRadius + VentH;

	FVector VentX, VentY;
	VentDir.FindBestAxisVectors(VentX, VentY);
	VentY = VentDir ^ VentX;

	// Build welded Cube-Sphere excluding quads near the borehole opening.
	TMap<FIntVector, int32> GridIndex;
	FCrustMesh Out;
	auto GetSphereVert = [&](const FIntVector& Key) -> int32
	{
		if (const int32* Found = GridIndex.Find(Key)) return *Found;
		const FVector Dir = FVector(Key).GetSafeNormal();
		const double H = double(Terrain.Offset(Dir)) / Unit;
		const int32 Id = Out.Vertex(Dir * (ReferenceRadius + H), float(.5 + H / 71.28), 0.f);
		GridIndex.Add(Key, Id);
		return Id;
	};

	TSet<uint64> DirectedEdges;
	auto AddDirectedEdge = [&](int32 A, int32 B)
	{
		DirectedEdges.Add((uint64(uint32(A)) << 32) | uint64(uint32(B)));
	};
	auto EmitSphereTri = [&](int32 A, int32 B, int32 C)
	{
		FVector N = (Out.Points[C] - Out.Points[A]) ^ (Out.Points[B] - Out.Points[A]);
		const FVector ExpOut = (Out.Points[A] + Out.Points[B] + Out.Points[C]).GetSafeNormal();
		if ((N | ExpOut) < 0.)
		{
			Swap(B, C);
			N = -N;
		}
		Out.Indices.Append({A, B, C});
		Out.Normals[A] += N;
		Out.Normals[B] += N;
		Out.Normals[C] += N;
		AddDirectedEdge(A, B);
		AddDirectedEdge(B, C);
		AddDirectedEdge(C, A);
	};

	for (int32 Axis = 0; Axis < 3; ++Axis)
	for (int32 Sign : {-1, 1})
	{
		FIntVector Key(0);
		Key[Axis] = Sign * Steps;
		TArray<FIntVector> Keys;
		Keys.SetNumUninitialized((Steps + 1) * (Steps + 1));
		for (int32 J = 0; J <= Steps; ++J)
		for (int32 I = 0; I <= Steps; ++I)
		{
			Key[(Axis + 1) % 3] = 2 * I - Steps;
			Key[(Axis + 2) % 3] = 2 * J - Steps;
			Keys[J * (Steps + 1) + I] = Key;
		}
		for (int32 J = 1; J <= Steps; ++J)
		for (int32 I = 1; I <= Steps; ++I)
		{
			const FIntVector KA = Keys[(J - 1) * (Steps + 1) + (I - 1)];
			const FIntVector KB = Keys[(J - 1) * (Steps + 1) + I];
			const FIntVector KC = Keys[J * (Steps + 1) + I];
			const FIntVector KD = Keys[J * (Steps + 1) + (I - 1)];
			const FVector DA = FVector(KA).GetSafeNormal();
			const FVector DB = FVector(KB).GetSafeNormal();
			const FVector DC = FVector(KC).GetSafeNormal();
			const FVector DD = FVector(KD).GetSafeNormal();
			const FVector DMid = (DA + DB + DC + DD).GetSafeNormal();
			if ((DA | VentDir) >= CosCut || (DB | VentDir) >= CosCut
				|| (DC | VentDir) >= CosCut || (DD | VentDir) >= CosCut
				|| (DMid | VentDir) >= CosCut)
			{
				continue;
			}
			const int32 A = GetSphereVert(KA);
			const int32 B = GetSphereVert(KB);
			const int32 C = GetSphereVert(KC);
			const int32 D = GetSphereVert(KD);
			if (FVector::DistSquared(Out.Points[A], Out.Points[C]) < FVector::DistSquared(Out.Points[B], Out.Points[D]))
			{
				EmitSphereTri(A, B, C);
				EmitSphereTri(A, C, D);
			}
			else
			{
				EmitSphereTri(A, B, D);
				EmitSphereTri(B, C, D);
			}
		}
	}

	// Collect unique boundary vertices of the carved hole and sort CCW around VentDir.
	TSet<int32> BoundarySet;
	for (uint64 EdgeKey : DirectedEdges)
	{
		const int32 A = int32(EdgeKey >> 32);
		const int32 B = int32(EdgeKey & 0xffffffffu);
		const uint64 RevKey = (uint64(uint32(B)) << 32) | uint64(uint32(A));
		if (!DirectedEdges.Contains(RevKey))
		{
			BoundarySet.Add(A);
			BoundarySet.Add(B);
		}
	}
	TArray<int32> OuterLoop = BoundarySet.Array();
	auto AngleOf = [&](const FVector& P) -> double
	{
		return FMath::Atan2(P | VentY, P | VentX);
	};
	OuterLoop.Sort([&](int32 A, int32 B)
	{
		return AngleOf(Out.Points[A]) < AngleOf(Out.Points[B]);
	});

	constexpr int32 RimSegs = 24;
	FRandomStream RockNoise(0xB04E);
	auto MakeRing = [&](double RadiusM, double DepthM, double JitterM, float HeightVal, float ScarpVal, bool bFollowTerrain, float Heat)
	{
		TArray<int32> Ring;
		Ring.Reserve(RimSegs);
		for (int32 I = 0; I < RimSegs; ++I)
		{
			const double Ang = UE_TWO_PI * double(I) / double(RimSegs);
			const FVector Radial = VentX * FMath::Cos(Ang) + VentY * FMath::Sin(Ang);
			const double RMod = RadiusM + RockNoise.FRandRange(-float(JitterM), float(JitterM));
			const FVector SurfDir = (VentDir * VentSurfaceR + Radial * RMod).GetSafeNormal();
			const double BaseH = bFollowTerrain ? (double(Terrain.Offset(SurfDir)) / Unit) : VentH;
			const double RadCm = ReferenceRadius + BaseH + DepthM + RockNoise.FRandRange(-float(JitterM * 0.35), float(JitterM * 0.35));
			const FVector P = VentDir * RadCm + Radial * RMod;
			Ring.Add(Out.Vertex(P, HeightVal, ScarpVal, Heat));
		}
		return Ring;
	};

	const TArray<int32> RimRing = MakeRing(VentRimRadiusM, 2.4, 0.55, 0.56f, 0.35f, true, 0.f);
	// Stitch OuterLoop (sorted CCW) to RimRing (sorted CCW, starting at angle 0).
	if (OuterLoop.Num() >= 3)
	{
		auto Unwrap = [](double Base, double Prev) -> double
		{
			double A = Base;
			while (A < Prev - UE_PI) A += UE_TWO_PI;
			while (A > Prev + UE_PI) A -= UE_TWO_PI;
			return A;
		};
		// Align OuterLoop start index to the vertex closest to angle 0.
		int32 BestStart = 0;
		double BestAbs = 100.0;
		for (int32 I = 0; I < OuterLoop.Num(); ++I)
		{
			const double AbsA = FMath::Abs(AngleOf(Out.Points[OuterLoop[I]]));
			if (AbsA < BestAbs)
			{
				BestAbs = AbsA;
				BestStart = I;
			}
		}
		TArray<int32> RotOuter;
		RotOuter.Reserve(OuterLoop.Num());
		for (int32 I = 0; I < OuterLoop.Num(); ++I)
		{
			RotOuter.Add(OuterLoop[(BestStart + I) % OuterLoop.Num()]);
		}
		const int32 M = RotOuter.Num();
		const int32 N = RimSegs;
		int32 OI = 0, RI = 0;
		double LastOA = AngleOf(Out.Points[RotOuter[0]]);
		double LastRA = 0.0;
		while (OI < M || RI < N)
		{
			const int32 CurO = RotOuter[OI % M];
			const int32 CurR = RimRing[RI % N];
			const int32 NextO = RotOuter[(OI + 1) % M];
			const int32 NextR = RimRing[(RI + 1) % N];
			bool bStepOuter = false;
			if (OI >= M) bStepOuter = false;
			else if (RI >= N) bStepOuter = true;
			else
			{
				const double NextOA = Unwrap(AngleOf(Out.Points[NextO]), LastOA);
				const double NextRA = Unwrap(UE_TWO_PI * double((RI + 1) % N) / double(N), LastRA);
				bStepOuter = (NextOA <= NextRA);
			}
			if (bStepOuter)
			{
				Out.FaceOriented(CurO, NextO, CurR, VentDir);
				LastOA = Unwrap(AngleOf(Out.Points[NextO]), LastOA);
				++OI;
			}
			else
			{
				Out.FaceOriented(CurO, NextR, CurR, VentDir);
				LastRA = Unwrap(UE_TWO_PI * double((RI + 1) % N) / double(N), LastRA);
				++RI;
			}
		}
	}

	// Build crater rim bevel -> throat -> stepped volcanic shaft -> molten pit floor.
	struct FShaftRing { double Radius, Depth, Jitter; float Height, Scarp; bool bFollowTerrain; float Heat = 0.f; };
	const FShaftRing Shaft[] = {
		{ 8.4,   0.5, 0.42, 0.42f, 0.65f, true},
		{ 6.8,  -5.5, 0.35, 0.28f, 0.92f, false},
		{ 6.4, -12.0, 0.32, 0.24f, 0.96f, false},
		{ 5.6, -19.5, 0.28, 0.20f, 0.98f, false},
		{ 5.9, -24.5, 0.24, 0.04f, 0.14f, false, 1.f}, // Glowing recessed magma seam
		{ 5.0, -31.5, 0.26, 0.16f, 0.96f, false},
		{ 4.5, -38.0, 0.20, 0.08f, 0.80f, false}
	};

	TArray<int32> PrevRing = RimRing;
	for (int32 S = 0; S < int32(UE_ARRAY_COUNT(Shaft)); ++S)
	{
		const FShaftRing& Spec = Shaft[S];
		const TArray<int32> NextRing = MakeRing(Spec.Radius, Spec.Depth, Spec.Jitter, Spec.Height, Spec.Scarp, Spec.bFollowTerrain, Spec.Heat);
		for (int32 I = 0; I < RimSegs; ++I)
		{
			const int32 J = (I + 1) % RimSegs;
			const double Ang = UE_TWO_PI * (double(I) + 0.5) / double(RimSegs);
			const FVector RadialOut = VentX * FMath::Cos(Ang) + VentY * FMath::Sin(Ang);
			const FVector ExpectedN = (S == 0)
				? (VentDir * 0.8 - RadialOut * 0.6).GetSafeNormal()
				: (-RadialOut + VentDir * 0.12).GetSafeNormal();
			Out.FaceOriented(PrevRing[I], PrevRing[J], NextRing[I], ExpectedN);
			Out.FaceOriented(PrevRing[J], NextRing[J], NextRing[I], ExpectedN);
		}
		PrevRing = NextRing;
	}

	const int32 FloorCentre = Out.Vertex(VentDir * (VentSurfaceR - 39.5), 0.02f, 0.10f, 1.f);
	for (int32 I = 0; I < RimSegs; ++I)
	{
		const int32 J = (I + 1) % RimSegs;
		Out.FaceOriented(PrevRing[I], PrevRing[J], FloorCentre, VentDir);
	}

	Out.Commit(Mesh, Unit, bCreateCollision);
	if (auto* Surface = CreateRegolithMID(&Mesh, RadiusCm)) Mesh.SetMaterial(0, Surface);
}

void BuildShell0Plates(const FOrbitalTerrain& Terrain, USceneComponent& Parent, float RadiusCm, int32 Steps,
	bool bPreview, bool bStartShattered,
	TArray<UOrbitalTerrainMesh*>& OutPlates,
	TArray<FShell0PlateAnim>& OutAnimData,
	TArray<UMaterialInstanceDynamic*>* OutMIDs)
{
	const double Unit = double(RadiusCm) / ReferenceRadius;
	const int32 Rings = FMath::Clamp(Steps / 11, 5, 8);
	constexpr int32 SiteCount = int32(UE_ARRAY_COUNT(Shell0Plates));
	TArray<FVector> Sites;
	TArray<bool> SiteIsBreach;
	Sites.Reserve(SiteCount);
	SiteIsBreach.Reserve(SiteCount);
	for (const FPlate& Plate : Shell0Plates)
	{
		Sites.Add(Plate.Centre.GetSafeNormal());
		SiteIsBreach.Add(false);
	}

	const EObjectFlags Flags = bPreview ? (RF_Transient | RF_DuplicateTransient | RF_TextExportTransient) : RF_Transient;
	AActor* Owner = Parent.GetOwner();
	OutPlates.Reset();
	OutAnimData.Reset();
	if (OutMIDs) OutMIDs->Reset();

	UMaterialInstanceDynamic* SharedMID = CreateRegolithMID(Owner, RadiusCm);
	if (OutMIDs && SharedMID) OutMIDs->Add(SharedMID);

	for (int32 P = 0; P < SiteCount; ++P)
	{
		const FPlate& Plate = Shell0Plates[P];
		if (bStartShattered && Plate.bIsBreachPlug) continue;

		FCrustMesh PlateMeshData;
		AppendVoronoiPlate(PlateMeshData, &Terrain, Sites, SiteIsBreach, P, Plate, ReferenceRadius, Rings, Unit, false, 4611);
		if (PlateMeshData.Points.IsEmpty()) continue;

		auto* Mesh = NewObject<UOrbitalTerrainMesh>(Owner, NAME_None, Flags);
#if WITH_EDITORONLY_DATA
		Mesh->bIsEditorOnly = bPreview;
#endif
		Mesh->ComponentTags.Add(TEXT("CalderaRift"));
		Mesh->ComponentTags.Add(Plate.bIsBreachPlug ? BreachPlugTag : Shell0Tag);
		if (!Plate.bIsBreachPlug) Mesh->ComponentTags.Add(SolidTag);
		Mesh->SetupAttachment(&Parent);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCollisionProfileName((bPreview || Plate.bIsBreachPlug)
			? UCollisionProfile::NoCollision_ProfileName
			: UCollisionProfile::BlockAll_ProfileName);
		Mesh->SetCastShadow(true);
		PlateMeshData.Commit(*Mesh, Unit, !bPreview && !Plate.bIsBreachPlug);
		if (SharedMID) Mesh->SetMaterial(0, SharedMID);

		const FVector SiteDir = Sites[P];
		if (!Plate.bIsBreachPlug) Mesh->PlateSiteDir = SiteDir;
		FVector Ax, Ay;
		SiteDir.FindBestAxisVectors(Ax, Ay);
		const FVector TiltAxis = (Ax * FMath::Cos(P * 2.4) + Ay * FMath::Sin(P * 2.4)).GetSafeNormal();

		FShell0PlateAnim Anim;
		Anim.SiteDir = SiteDir;
		Anim.TiltAxis = TiltAxis;
		Anim.LiftM = Plate.Lift;
		Anim.TiltDeg = Plate.Tilt;
		Anim.bIsAnchor = Plate.bIsAnchor;
		Anim.bIsBreachPlug = Plate.bIsBreachPlug;

		if (bStartShattered)
		{
			Mesh->SetRelativeTransform(ComputeShell0PlateTransform(Anim, RadiusCm, 1.0f));
		}
		Mesh->RegisterComponent();

		OutPlates.Add(Mesh);
		OutAnimData.Add(Anim);
	}
}

void BuildInnerShellClusters(int32 LayerIndex, USceneComponent& Parent, float RadiusCm, bool bPreview,
	TArray<UOrbitalTerrainMesh*>& OutClusters,
	TArray<FVector>& OutClusterDirs,
	TArray<UMaterialInstanceDynamic*>* OutMIDs)
{
	check(LayerIndex == 1 || LayerIndex == 2);
	const double Unit = double(RadiusCm) / ReferenceRadius;
	const double BaseRadiusM = ShellRadii[LayerIndex];
	const int32 ClusterCount = (LayerIndex == 1) ? 4 : 3;
	const int32 Rings = (LayerIndex == 1) ? 5 : 4;

	TArray<FPlate> SiteSpecs = BuildInnerSites(LayerIndex);
	TArray<FVector> Sites;
	TArray<bool> SiteIsBreach;
	Sites.Reserve(SiteSpecs.Num());
	SiteIsBreach.Reserve(SiteSpecs.Num());
	for (const FPlate& S : SiteSpecs)
	{
		Sites.Add(S.Centre.GetSafeNormal());
		SiteIsBreach.Add(S.bIsBreachHole);
	}

	TArray<FCrustMesh> Clusters;
	TArray<FVector> ClusterSumDir;
	Clusters.SetNum(ClusterCount);
	ClusterSumDir.Init(FVector::ZeroVector, ClusterCount);

	for (int32 P = 0; P < SiteSpecs.Num(); ++P)
	{
		const FPlate& Plate = SiteSpecs[P];
		if (Plate.bIsBreachHole || Plate.Width <= 0.0) continue;

		const FVector C = Sites[P];
		int32 Bucket = 0;
		if (LayerIndex == 1)
		{
			Bucket = ((C.X >= 0.0) ? 2 : 0) + ((C.Y >= 0.0) ? 1 : 0);
		}
		else
		{
			const double Ang = FMath::Atan2(C.Y, C.X) + UE_PI;
			Bucket = FMath::Clamp(int32(Ang / (UE_TWO_PI / 3.0)), 0, 2);
		}

		AppendVoronoiPlate(Clusters[Bucket], nullptr, Sites, SiteIsBreach, P, Plate, BaseRadiusM, Rings, Unit, true,
			(LayerIndex == 1) ? 0x6110 : 0x7220);
		ClusterSumDir[Bucket] += C;
	}

	const EObjectFlags Flags = bPreview ? (RF_Transient | RF_DuplicateTransient | RF_TextExportTransient) : RF_Transient;
	AActor* Owner = Parent.GetOwner();
	UMaterialInstanceDynamic* LayerMID = CreateStrataMID(Owner, LayerIndex);
	if (OutMIDs && LayerMID) OutMIDs->Add(LayerMID);

	OutClusters.Reset();
	OutClusterDirs.Reset();
	const FName LayerTag = (LayerIndex == 1) ? Shell1Tag : Shell2Tag;

	for (int32 B = 0; B < ClusterCount; ++B)
	{
		if (Clusters[B].Points.IsEmpty()) continue;
		auto* Mesh = NewObject<UOrbitalTerrainMesh>(Owner, NAME_None, Flags);
#if WITH_EDITORONLY_DATA
		Mesh->bIsEditorOnly = bPreview;
#endif
		Mesh->ComponentTags.Add(TEXT("CalderaRift"));
		Mesh->ComponentTags.Add(ShelfTag);
		Mesh->ComponentTags.Add(LayerTag);
		Mesh->ComponentTags.Add(SolidTag);
		Mesh->SetupAttachment(&Parent);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCollisionProfileName(bPreview ? UCollisionProfile::NoCollision_ProfileName : UCollisionProfile::BlockAll_ProfileName);
		Mesh->SetCastShadow(true);
		Clusters[B].Commit(*Mesh, Unit, !bPreview);
		if (LayerMID) Mesh->SetMaterial(0, LayerMID);
		Mesh->RegisterComponent();

		OutClusters.Add(Mesh);
		OutClusterDirs.Add(ClusterSumDir[B].GetSafeNormal(1e-6, FVector::UpVector));
	}
}

void BuildCrackWeb(const FOrbitalTerrain& Terrain, USceneComponent& Parent, float RadiusCm, bool bPreview,
	UMaterialInstanceDynamic*& OutCrackMID)
{
	OutCrackMID = nullptr;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* GlowBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow"));
	if (!Cube || !GlowBase) return;

	AActor* Owner = Parent.GetOwner();
	const double Unit = double(RadiusCm) / ReferenceRadius;
	OutCrackMID = UMaterialInstanceDynamic::Create(GlowBase, Owner);
	OutCrackMID->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(1.0f, 0.48f, 0.08f));
	OutCrackMID->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(1.0f, 0.18f, 0.02f));
	OutCrackMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 0.0f);
	OutCrackMID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.25f);

	constexpr int32 SiteCount = int32(UE_ARRAY_COUNT(Shell0Plates));
	TArray<FVector> Sites;
	Sites.Reserve(SiteCount);
	for (const FPlate& P : Shell0Plates) Sites.Add(P.Centre.GetSafeNormal());

	TArray<FTransform> Segs;
	const FBox Bounds = Cube->GetBoundingBox();
	const FVector InvBox = FVector::OneVector / Bounds.GetSize();

	// Trace Voronoi seam borders across the sphere, denser near the borehole.
	for (int32 P = 0; P < SiteCount; ++P)
	{
		const FVector C = Sites[P];
		const bool bNearVent = (C | VentDir) > -0.25;
		if (!bNearVent && (P % 2 != 0)) continue;

		FVector X, Y;
		C.FindBestAxisVectors(X, Y);
		Y = C ^ X;
		const TArray<FVector> Corners = CellCorners(Sites, P, X, Y);
		for (int32 E = 0; E < Corners.Num(); ++E)
		{
			const FVector A = Corners[E];
			const FVector B = Corners[(E + 1) % Corners.Num()];
			const int32 Sub = bNearVent ? 5 : 3;
			for (int32 S = 0; S < Sub; ++S)
			{
				const FVector D0 = FMath::Lerp(A, B, double(S) / Sub).GetSafeNormal();
				const FVector D1 = FMath::Lerp(A, B, double(S + 1) / Sub).GetSafeNormal();
				const FVector P0 = D0 * (double(RadiusCm) + double(Terrain.Offset(D0)) + 1.15 * Unit);
				const FVector P1 = D1 * (double(RadiusCm) + double(Terrain.Offset(D1)) + 1.15 * Unit);
				const FVector Delta = P1 - P0;
				const double Len = Delta.Size();
				if (Len < 1.0) continue;
				const FVector Up = (D0 + D1).GetSafeNormal();
				const FQuat Q = FRotationMatrix::MakeFromXZ(Delta / Len, Up).ToQuat();
				const double WidthM = bNearVent ? 2.1 : 1.4;
				const FVector SizeCm(Len + 0.8 * Unit, WidthM * Unit, 1.8 * Unit);
				const FVector Scale = SizeCm * InvBox;
				const FVector Mid = (P0 + P1) * 0.5;
				Segs.Emplace(Q, Mid - Q.RotateVector(Bounds.GetCenter() * Scale), Scale);
			}
		}
	}

	if (Segs.IsEmpty()) return;
	const EObjectFlags Flags = bPreview ? (RF_Transient | RF_DuplicateTransient | RF_TextExportTransient) : RF_Transient;
	auto* ISM = NewObject<UOrbitalLocalISM>(Owner, TEXT("CalderaCrackWeb"), Flags);
#if WITH_EDITORONLY_DATA
	ISM->bIsEditorOnly = bPreview;
#endif
	ISM->ComponentTags.Add(TEXT("CalderaRift"));
	ISM->SetMobility(EComponentMobility::Movable);
	ISM->SetupAttachment(&Parent);
	ISM->SetStaticMesh(Cube);
	ISM->SetMaterial(0, OutCrackMID);
	ISM->SetCanEverAffectNavigation(false);
	ISM->SetGenerateOverlapEvents(false);
	ISM->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	ISM->SetAffectDistanceFieldLighting(false);
	ISM->SetVisibleInRayTracing(false);
	ISM->SetCastShadow(false);
	ISM->AddInstances(Segs, false, false, false);
	ISM->RegisterComponent();
}

void BuildCrust(const FOrbitalTerrain& Terrain, UOrbitalTerrainMesh& Mesh, float RadiusCm, int32 Steps)
{
	// Legacy entry point kept for compatibility; runtime Caldera now builds IntactSurface or Shell0..2.
	BuildIntactSurface(Terrain, Mesh, RadiusCm, Steps);
}

namespace
{
	// A broken crescent is sampled along its length and across its width.
	void ShelfSector(FCrustMesh& Out, FVector Axis, int32 Layer, int32 Sector,
		double Start, double Span, double Reach, FLedgeVisitor Decorate)
	{
		const double Radius = ShelfRadii[Layer];
		const double Depth = Layer == 0 ? 17. : (Layer == 1 ? 10. : 6.);
		const int32 Columns = FMath::CeilToInt(Span / 5.);
		constexpr int32 Width = 5;
		FRandomStream Noise(0x26A1 + 137 * Layer + 523 * Sector);
		const double Skew = Noise.FRandRange(-.25f, .25f);
		const double Gallery = Sector < 3 ? (Layer == 2 ? .073 : (Layer == 1 ? .042 : 0.)) : 0.;
		const double Lip = (Layer == 0 ? .255 : (Layer == 1 ? .185 : .145)) + Gallery + Noise.FRandRange(-.03f, .035f);
		FVector X, Y;
		Axis.FindBestAxisVectors(X, Y);
		Y = Axis ^ X;
		const int32 Top = Out.Points.Num();
		const int32 Count = (Columns + 1) * Width;
		const int32 Bottom = Top + Count;
		TArray<double> Thickness;
		for (int32 I = 0; I <= Columns; ++I)
		{
			const double T = double(I) / Columns;
			const double Angle = FMath::DegreesToRadians(Start + Span * T);
			const FVector Tangent = X * FMath::Cos(Angle) + Y * FMath::Sin(Angle);
			const double End = FMath::Square(2. * T - 1.);
			const double Inner = Lip + .028 * FMath::Sin(Angle * 6.) + .04 * End + Noise.FRandRange(-.016f, .016f);
			const double Outer = Reach - .045 * End + Noise.FRandRange(-.025f, .025f);
			const double Fault = Noise.FRandRange(.78f, 1.17f);
			for (int32 J = 0; J < Width; ++J)
			{
				const double U = double(J) / (Width - 1);
				const double Polar = FMath::Lerp(Inner, Outer, U);
				const FVector Up = Axis * FMath::Cos(Polar) + Tangent * FMath::Sin(Polar);
				const double Relief = Skew * (2. * T - 1.) + .08 * FMath::Sin(Angle * 4.)
					+ .09 * (U - .5) + Noise.FRandRange(-.035f, .035f);
				const FVector P = Up * (Radius + Depth * Relief);
				Out.Vertex(P, float(.52 + Relief), 0.f);
				Thickness.Add(Depth * Fault * (.78 + .22 * U));
				if (I == Columns / 2 && J == 1)
				{
					const FQuat Q = FRotationMatrix::MakeFromZX(Up, Axis ^ Tangent).ToQuat();
					Decorate(Layer, Sector, FTransform(Q, P));
				}
			}
		}
		for (int32 K = 0; K < Count; ++K)
		{
			const FVector P = Out.Points[Top + K];
			Out.Vertex(P - P.GetSafeNormal() * Thickness[K], .18f, .94f);
		}
		for (int32 I = 0; I < Columns; ++I)
		for (int32 J = 0; J < Width - 1; ++J)
		{
			const int32 A = Top + Width * I + J;
			const int32 B = A + Count;
			Out.Face(A, A + Width, A + 1);
			Out.Face(A + 1, A + Width, A + Width + 1);
			Out.Face(B, B + 1, B + Width);
			Out.Face(B + 1, B + Width + 1, B + Width);
		}
		TArray<int32> Rim;
		for (int32 J = 0; J < Width - 1; ++J) Rim.Add(J);
		for (int32 I = 0; I < Columns; ++I) Rim.Add(I * Width + Width - 1);
		for (int32 J = Width - 1; J > 0; --J) Rim.Add(Columns * Width + J);
		for (int32 I = Columns; I > 0; --I) Rim.Add(I * Width);
		TArray<int32> Last;
		for (int32 K : Rim) Last.Add(Top + K);
		const FVector Centre = Out.Points[Top + (Columns / 2) * Width + 2];
		for (int32 Bed = 1; Bed <= 4; ++Bed)
		{
			TArray<int32> Next;
			for (int32 K : Rim)
			{
				if (Bed == 4) { Next.Add(Bottom + K); continue; }
				const double Fraction = Bed == 1 ? .21 : (Bed == 2 ? .39 : .56);
				const FVector P = Out.Points[Top + K];
				const FVector Inset = FVector::VectorPlaneProject(Centre - P, P.GetSafeNormal()).GetSafeNormal();
				const double Notch = Bed == 2 ? .12 : .015;
				const FVector Cut = FMath::Lerp(P, Out.Points[Bottom + K], Fraction)
					+ Inset * Depth * (Notch + Noise.FRandRange(-.02f, .02f));
				Next.Add(Out.Vertex(Cut, Bed == 2 ? .035f : .34f, Bed == 2 ? .15f : .92f));
			}
			for (int32 I = 0; I < Rim.Num(); ++I)
			{
				const int32 J = (I + 1) % Rim.Num();
				Out.Face(Last[I], Last[J], Next[I]);
				Out.Face(Last[J], Next[J], Next[I]);
			}
			Last = MoveTemp(Next);
		}
	}
}

void BuildShelves(USceneComponent& Parent, float RadiusCm, bool bPreview, FLedgeVisitor Decorate)
{
	const FVector Axes[] = {Breaches[0], Breaches[1], Breaches[2], Breaches[3],
		FVector(-.85,.23,-.46).GetSafeNormal(), FVector(-.40,.52,.75).GetSafeNormal(),
		FVector(.91,-.26,.32).GetSafeNormal()};
	auto* Strata = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_OrbitalStrata.M_OrbitalStrata"));
	for (int32 Layer = 0; Layer < int32(UE_ARRAY_COUNT(ShelfRadii)); ++Layer)
	{
		FCrustMesh Out;
		for (int32 K = 0; K < int32(UE_ARRAY_COUNT(Axes)); ++K)
		{
			const double Reach = (K == 1 || K == 3) ? .431 : .535;
			const double A = 31. + 137. * K + 67. * Layer;
			const double Span = 87. + 11. * ((K + Layer) % 4);
			ShelfSector(Out, Axes[K], Layer, K * 3, A, Span, Reach, Decorate);
			ShelfSector(Out, Axes[K], Layer, K * 3 + 1, A + Span + 14., 62., Reach - .028, Decorate);
			if (K < 4) ShelfSector(Out, Axes[K], Layer, K * 3 + 2, A + 236., 47. + K * 7., Reach, Decorate);
		}
		const EObjectFlags Flags = bPreview ? (RF_Transient | RF_DuplicateTransient | RF_TextExportTransient) : RF_Transient;
		auto* Mesh = NewObject<UOrbitalTerrainMesh>(Parent.GetOwner(), NAME_None, Flags);
#if WITH_EDITORONLY_DATA
		Mesh->bIsEditorOnly = bPreview;
#endif
		Mesh->ComponentTags.Add(TEXT("CalderaRift"));
		Mesh->ComponentTags.Add(ShelfTag);
		Mesh->SetupAttachment(&Parent);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCollisionProfileName(bPreview ? UCollisionProfile::NoCollision_ProfileName : UCollisionProfile::BlockAll_ProfileName);
		Out.Commit(*Mesh, RadiusCm / ReferenceRadius, !bPreview);
		if (Strata)
		{
			auto* Material = CreateStrataMID(Mesh, Layer);
			Mesh->SetMaterial(0, Material);
		}
		Mesh->RegisterComponent();
	}
}
}
