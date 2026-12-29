#include "Orbital/World/OrbitalTerrain.h"
#include "Orbital/Caldera/OrbitalCalderaRift.h"
#include "Core/ERLog.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Orbital/World/OrbitalTerrainMesh.h"
#include "Hash/Blake3.h"

void UOrbitalTerrainMesh::IdentifySurface(const TArray<FVector>& Positions, const TArray<int32>& Indices)
{
	FBlake3 Hash;
	Hash.Update(Positions.GetData(), Positions.Num() * sizeof(FVector));
	Hash.Update(Indices.GetData(), Indices.Num() * sizeof(int32));
	GeometryKey = TEXT("Orbital_") + FGuid::NewGuidFromHash(Hash.Finalize()).ToString();
}

bool FOrbitalTerrain::Load(const TCHAR* FileName, float InRelief, float InRiftRadius)
{
	RiftRadius = InRiftRadius;
	const FString Path = FPaths::ProjectContentDir() / TEXT("Orbital/Heights") / FileName;
	if (!FFileHelper::LoadFileToArray(Data, *Path) || Data.Num() != Width * Height * 2)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Invalid height field %s, using smooth sphere"), *Path);
		Data.Reset();
		return false;
	}
	Relief = InRelief;
	return true;
}

float FOrbitalTerrain::Offset(const FVector& Unit) const
{
	if (Data.IsEmpty()) return 0.f;
	const double X = (.5 + FMath::Atan2(Unit.Y, Unit.X) / UE_TWO_PI) * Width;
	const double Y = FMath::Acos(FMath::Clamp(Unit.Z, -1., 1.)) * (Height - 1) / UE_PI;
	const int32 I = FMath::FloorToInt(X), J = FMath::FloorToInt(Y);
	auto Read = [this](int32 U, int32 V)
	{
		const int32 Idx = (FMath::Clamp(V, 0, Height-1) * Width + (U + Width) % Width) * 2;
		return float(Data[Idx] | (Data[Idx+1] << 8)) / 65535.f;
	};
	const float A = FMath::Lerp(Read(I,J), Read(I+1,J), float(X-I));
	const float B = FMath::Lerp(Read(I,J+1), Read(I+1,J+1), float(X-I));
	return Relief * (2.f * FMath::Lerp(A, B, float(Y-J)) - 1.f);
}

void FOrbitalTerrain::Build(UOrbitalTerrainMesh& Mesh, float Radius, int32 Steps, bool bIce, bool bCreateCollision) const
{
	if (HasRift())
	{
		OrbitalCalderaRift::BuildIntactSurface(*this, Mesh, Radius, Steps, bCreateCollision);
		return;
	}
	// Integer cube coordinates weld all twelve edges and eight corners before displacement.
	TMap<FIntVector, int32> Index;
	TArray<FVector> Positions, Normals;
	TArray<int32> Triangles;
	TArray<FLinearColor> Masks;
	const int32 Count = 6 * Steps * Steps + 2;
	Index.Reserve(Count);
	Positions.Reserve(Count);
	Normals.SetNumZeroed(Count);
	Masks.Reserve(Count);
	Triangles.Reserve(36 * Steps * Steps);
	auto Vertex = [&](FIntVector Key)
	{
		if (const int32* Found = Index.Find(Key)) return *Found;
		const FVector Dir = FVector(Key).GetSafeNormal();
		const float H = Offset(Dir);
		const int32 Id = Positions.Add(Dir * (Radius + H));
		Index.Add(Key, Id);
		const float Frost = bIce ? FMath::SmoothStep(.72f, .96f, float(FMath::Abs(Dir.Z))) : 0.f;
		Masks.Emplace(.5f + .5f * H / FMath::Max(1.f, Relief), 0.f, Frost, 1.f);
		return Id;
	};
	auto Face = [&](int32 A, int32 B, int32 C)
	{
		FVector N = FVector::CrossProduct(Positions[C]-Positions[A], Positions[B]-Positions[A]);
		if ((N | Positions[A]) < 0.)
		{
			Swap(B,C);
			N = -N;
		}
		Triangles.Append({A,B,C});
		Normals[A] += N;
		Normals[B] += N;
		Normals[C] += N;
	};

	for (int32 Axis = 0; Axis < 3; ++Axis)
	for (int32 Sign : {-1, 1})
	{
		FIntVector Key(0);
		Key[Axis] = Sign * Steps;
		TArray<int32> Grid;
		Grid.Reserve((Steps+1)*(Steps+1));
		for (int32 J = 0; J <= Steps; ++J)
		for (int32 I = 0; I <= Steps; ++I)
		{
			Key[(Axis+1)%3] = 2*I - Steps;
			Key[(Axis+2)%3] = 2*J - Steps;
			const int32 P = Grid.Add(Vertex(Key));
			if (!I || !J) continue;
			const int32 A = Grid[P-Steps-2], B = Grid[P-Steps-1], C = Grid[P], D = Grid[P-1];
			// Prefer the shorter diagonal on broken slopes.
			if (FVector::DistSquared(Positions[A], Positions[C]) < FVector::DistSquared(Positions[B], Positions[D]))
			{
				Face(A,B,C);
				Face(A,C,D);
			}
			else
			{
				Face(A,B,D);
				Face(B,C,D);
			}
		}
	}
	check(Positions.Num() == Count);
	for (int32 I = 0; I < Count; ++I)
	{
		Normals[I].Normalize();
		const float CosSlope = Normals[I] | Positions[I].GetSafeNormal();
		Masks[I].G = FMath::Clamp(5.f * (1.f - CosSlope), 0.f, 1.f);
	}
	if (bCreateCollision)
	{
		Mesh.IdentifySurface(Positions, Triangles);
	}
	Mesh.bUseAsyncCooking = false;
	Mesh.bUseComplexAsSimpleCollision = true;
	Mesh.CreateMeshSection_LinearColor(0, Positions, Triangles, Normals, {}, Masks, {}, bCreateCollision, false);
}
