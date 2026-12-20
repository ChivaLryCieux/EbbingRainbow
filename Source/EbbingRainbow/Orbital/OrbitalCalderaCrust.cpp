#include "Orbital/OrbitalCalderaRift.h"
#include "Orbital/OrbitalEditableActors.h"
#include "Orbital/OrbitalTerrain.h"
#include "Orbital/OrbitalTerrainMesh.h"
#include "Engine/CollisionProfile.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace OrbitalCalderaRift
{
namespace
{
	struct FPlate
	{
		FVector Centre;
		double Lift, Width, Tilt, Depth;
	};

	// Spherical Voronoi sites. Width is the fraction of the cell retained.
	// Empty cells make real breaches, including the approach to the old gallery.
	const FPlate Plates[] = {
		{-FVector::ForwardVector, 0, .96, 0, 53}, {FVector::UpVector, 0, .87, 0, 36},
		{MonolithDirs[0], 0, .94, 22, 62}, {MonolithDirs[1], 0, .91, -32, 48},
		{MonolithDirs[2], 0, .85, 37, 37}, {MonolithDirs[3], 0, .81, -33, 52},
		{Breaches[0], 0, 0, 0, 0}, {{1,.04,.05}, -23, .80, 34, 34},
		{Breaches[1], 0, 0, 0, 0}, {Breaches[2], 0, 0, 0, 0},
		{{.71,.08,-.70}, 63, .69, -91, 46}, {{-.52,.70,.49}, -18, .84, 51, 35},
		{{.53,-.42,.73}, 55, .83, 96, 53}, {{-.43,-.83,-.36}, 24, .94, -53, 64},
		{{.74,.67,-.10}, -26, .95, 29, 43}, {{.50,-.86,.14}, -34, .72, 48, 35},
		{{-.22,.25,-.94}, 42, .75, 102, 41}, {{-.75,.11,.65}, 22, .90, -64, 49},
		{{-.68,.16,-.72}, -32, .78, -36, 38}, {{-.01,.65,.76}, 77, .56, 124, 39},
		{{-.40,-.89,.23}, 46, .67, -98, 44}, {{.13,.63,-.77}, -12, .94, 24, 51},
		{Breaches[3], 0, 0, 0, 0}, {{.25,.89,.38}, 32, .93, -65, 63},
		{{-.82,.58,.05}, 65, .64, 94, 35}, {{-.83,-.49,.26}, -20, .89, -54, 29},
		{{.53,.13,.84}, -26, .72, 41, 42}, {{.91,-.31,-.28}, 18, .83, -45, 48},
		{{.30,-.50,-.81}, 88, .52, 133, 38}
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

	struct FCrustMesh
	{
		TArray<FVector> Points, Normals;
		TArray<int32> Indices;
		TArray<FLinearColor> Masks;

		int32 Vertex(const FVector& P, float Height, float Scarp)
		{
			Masks.Emplace(FMath::Clamp(Height, 0.f, 1.f), Scarp, 0.f, 1.f);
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

		void Commit(UOrbitalTerrainMesh& Mesh, double Unit)
		{
			for (int32 I = 0; I < Points.Num(); ++I)
			{
				Normals[I].Normalize();
				const double Slope = Normals[I] | Points[I].GetSafeNormal();
				if (Masks[I].G == 0.f) Masks[I].G = float(FMath::Clamp(5. * (1. - Slope), 0., 1.));
				Points[I] *= Unit;
			}
			Mesh.IdentifySurface(Points, Indices);
			Mesh.bUseAsyncCooking = false;
			Mesh.bUseComplexAsSimpleCollision = true;
			Mesh.CreateMeshSection_LinearColor(0, Points, Indices, Normals, {}, Masks, {}, true, false);
		}
	};
}

void BuildCrust(const FOrbitalTerrain& Terrain, UOrbitalTerrainMesh& Mesh, float RadiusCm, int32 Steps)
{
	const double Unit = RadiusCm / ReferenceRadius;
	const int32 Rings = FMath::Clamp(Steps / 7, 5, 16);
	TArray<FVector> Sites;
	for (const FPlate& Plate : Plates) Sites.Add(Plate.Centre.GetSafeNormal());
	FCrustMesh Out;
	for (int32 P = 0; P < Sites.Num(); ++P)
	{
		const FPlate& Plate = Plates[P];
		if (Plate.Width == 0.) continue;
		const FVector C = Sites[P];
		FVector X, Y;
		C.FindBestAxisVectors(X, Y);
		Y = C ^ X;
		const FVector Lean = X * FMath::Cos(P * 2.4) + Y * FMath::Sin(P * 2.4);
		const TArray<FVector> Corners = CellCorners(Sites, P, X, Y);
		check(Corners.Num() >= 3);
		FRandomStream Noise(4611 + P * 977);
		TArray<FVector> Rim;
		for (int32 E = 0; E < Corners.Num(); ++E)
		{
			const FVector A = Corners[E], B = Corners[(E + 1) % Corners.Num()];
			const int32 Samples = FMath::Max(1, FMath::RoundToInt((B - A).Size() * Rings * 2.6));
			for (int32 I = 0; I < Samples; ++I)
			{
				const FVector V = FMath::Lerp(A, B, double(I) / Samples).GetSafeNormal();
				const double Chip = Noise.FRandRange(.91f, 1.f) - (Noise.FRand() < .12f ? .095 : 0.);
				Rim.Add((V / (V | C) - C) * (Plate.Width * Chip));
			}
		}
		const int32 N = Rim.Num();
		auto Top = [&](FVector Offset)
		{
			const FVector D = (C + Offset).GetSafeNormal();
			const double H = Terrain.Offset(D) / Unit;
			const double R = ReferenceRadius + H + Plate.Lift + Plate.Tilt * (Offset | Lean);
			return Out.Vertex(D * R, float(.5 + H / 71.28), 0.f);
		};
		// Never put a survey anchor on a fan of dozens of triangle tips. A ray
		// exactly on that shared vertex can miss the cooked float collider.
		// Centre each site inside a short tangent triangle at its authored height.
		const double H0 = Terrain.Offset(C) / Unit;
		const double R0 = ReferenceRadius + H0 + Plate.Lift;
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

		// Recessed oxide seam between basalt beds, then a torn, tapering underside.
		const int32 Lip = Last;
		struct FBed { double Depth, Width, Roughness; float Height, Scarp; };
		const FBed Beds[] = {
			{.09, 1., .012, .36f, .86f}, {.32, .965, .022, .22f, .98f},
			{.37, .918, .017, .035f, .12f}, {.43, .966, .023, .29f, .9f},
			{.74, .89, .048, .25f, 1.f}, {1., .72, .09, .16f, .95f},
			{1.15, .42, .08, .12f, .98f}
		};
		for (const FBed& Bed : Beds)
		{
			const int32 Next = Out.Points.Num();
			for (int32 I = 0; I < N; ++I)
			{
				const double Chip = Noise.FRandRange(-1.f, 1.f) * Bed.Roughness;
				const FVector D = (C + Rim[I] * (Bed.Width + Chip)).GetSafeNormal();
				const double R = Out.Points[Lip + I].Size() - Plate.Depth * (Bed.Depth - Chip);
				Out.Vertex(D * R, Bed.Height, Bed.Scarp);
			}
			Out.Join(Last, Next, N);
			Last = Next;
		}
		const int32 Base = Out.Vertex(C * (ReferenceRadius + Plate.Lift - 1.35 * Plate.Depth), .18f, 1.f);
		for (int32 I = 0; I < N; ++I) Out.Face(Last + I, Last + (I + 1) % N, Base);
	}
	Out.Commit(Mesh, Unit);
}

namespace
{
	// A broken crescent is sampled along its length and across its width.
	// The two cut faces share their perimeter with the stepped fault walls.
	void ShelfSector(FCrustMesh& Out, FVector Axis, int32 Layer, int32 Sector,
		double Start, double Span, double Reach, FLedgeVisitor Decorate)
	{
		const double Radius = ShelfRadii[Layer];
		const double Depth = Layer == 0 ? 17. : (Layer == 1 ? 10. : 6.);
		const int32 Columns = FMath::CeilToInt(Span / 5.);
		constexpr int32 Width = 5;
		FRandomStream Noise(0x26A1 + 137 * Layer + 523 * Sector);
		const double Skew = Noise.FRandRange(-.25f, .25f);
		// The dock's three sectors leave headroom around the descending gallery.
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
	// Spiral inward around the four original breaches. Three shorter chains
	// continue the strata beneath the intact continents on the far side.
	const FVector Axes[] = {Breaches[0], Breaches[1], Breaches[2], Breaches[3],
		FVector(-.85,.23,-.46).GetSafeNormal(), FVector(-.40,.52,.75).GetSafeNormal(),
		FVector(.91,-.26,.32).GetSafeNormal()};
	struct FPalette { FLinearColor Shelf, Crown, Seam; };
	const FPalette Colours[] = {
		{{.35f,.105f,.044f}, {.74f,.39f,.16f}, {1.f,.27f,.045f}},
		{{.32f,.28f,.23f}, {.78f,.69f,.55f}, {1.f,.58f,.19f}},
		{{.068f,.067f,.093f}, {.27f,.26f,.36f}, {.47f,.61f,1.f}}
	};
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
		const EObjectFlags Flags = bPreview ? RF_Transient | RF_DuplicateTransient | RF_TextExportTransient : RF_Transient;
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
		Out.Commit(*Mesh, RadiusCm / ReferenceRadius);
		if (Strata)
		{
			auto* Material = UMaterialInstanceDynamic::Create(Strata, Mesh);
			ApplyOrbitalStrataMaterialParams(Material, false);
			Material->SetVectorParameterValue(TEXT("Shelf"), Colours[Layer].Shelf);
			Material->SetVectorParameterValue(TEXT("Crown"), Colours[Layer].Crown);
			Material->SetVectorParameterValue(TEXT("VeinColor"), Colours[Layer].Seam);
			Mesh->SetMaterial(0, Material);
		}
		Mesh->RegisterComponent();
	}
}
}
