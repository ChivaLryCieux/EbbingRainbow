#include "Orbital/OrbitalPillarLinks.h"

#include "CollisionQueryParams.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Orbital/OrbitalOasisGameplay.h"

namespace
{
	// Each quad expands about its centreline in M_OrbitalPillarLinks.
	// UV0 = strand metres and signed side, UV1 = seed and remaining metres.
	// A negative remaining length selects a free grain and encodes its size.
	struct FLinkBatch
	{
		TArray<FVector> Points, Axes;
		TArray<FVector2D> UV, Data;
		TArray<FProcMeshTangent> Tangents;
		TArray<int32> Indices;

		void Quad(const FVector& A, const FVector& B, const FVector& Axis, const FVector& Tangent,
			double Start, double End, double Length, double Seed)
		{
			const int32 Base = Points.Num();
			for (int32 Corner = 0; Corner < 4; ++Corner)
			{
				const double X = Corner < 2 ? Start : End;
				Points.Add(Corner < 2 ? A : B);
				Axes.Add(Axis);
				Tangents.Emplace(Tangent, false);
				UV.Emplace(X, (Corner & 1) ? 1.0 : -1.0);
				Data.Emplace(Seed, Length < 0.0 ? Length : Length - X);
			}
			Indices.Append({Base, Base+1, Base+2, Base+2, Base+1, Base+3});
		}

		void Submit(UOrbitalPillarLinks& Mesh, int32 Section)
		{
			Mesh.CreateMeshSection_LinearColor(Section, Points, Indices, Axes, UV, Data, {}, {}, {}, Tangents, false);
		}
	};
}

UOrbitalPillarLinks::UOrbitalPillarLinks(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetMobility(EComponentMobility::Movable);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	SetCastShadow(false);
	SetVisibleInRayTracing(false);
	SetBoundsScale(1.05f);
}

TArray<UOrbitalPillarLinks*> UOrbitalPillarLinks::CreateForHabitat(
	USceneComponent* Parent,
	TConstArrayView<FOasisPillarSite> Sites,
	TConstArrayView<UStaticMeshComponent*> TipsBySite,
	bool bPreview)
{
	using namespace OrbitalOasisLayout;
	TArray<UOrbitalPillarLinks*> Result;
	if (!Parent || Sites.Num() != PillarCount || TipsBySite.Num() != Sites.Num()) return Result;
	UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/Orbital/Materials/M_OrbitalPillarLinks.M_OrbitalPillarLinks"));
	if (!Material) return Result;

	const FTransform& Frame = Parent->GetComponentTransform();
	struct FTipEntry
	{
		UStaticMeshComponent* Tip = nullptr;
		double LocalX = 0.0;
	};
	TArray<FTipEntry> Buckets[NumStrips];
	for (int32 I = 0; I < Sites.Num(); ++I)
	{
		const int32 Strip = Sites[I].Strip;
		if (Strip < 0 || Strip >= NumStrips || !IsValid(TipsBySite[I])) continue;
		const double LocalX = Frame.InverseTransformPosition(TipsBySite[I]->GetComponentLocation()).X;
		Buckets[Strip].Add({ TipsBySite[I], LocalX });
	}

	TArray<TWeakObjectPtr<UStaticMeshComponent>> OrderedTips;
	OrderedTips.Reserve(PillarCount);
	for (int32 Strip = 0; Strip < NumStrips; ++Strip)
	{
		if (Buckets[Strip].Num() != PillarsPerStrip) return Result;
		Buckets[Strip].Sort([](const FTipEntry& A, const FTipEntry& B) { return A.LocalX < B.LocalX; });
		for (const FTipEntry& Entry : Buckets[Strip])
		{
			OrderedTips.Add(Entry.Tip);
		}
	}

	auto* Links = NewObject<UOrbitalPillarLinks>(Parent->GetOwner(), NAME_None,
		RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
#if WITH_EDITORONLY_DATA
	Links->bIsEditorOnly = bPreview;
#endif
	Links->SetupAttachment(Parent);
	Links->Tips = MoveTemp(OrderedTips);
	Links->SetMaterial(0, Material);
	Links->SetMaterial(1, Material);
	Links->Build();
	Links->RegisterComponent();
	Result.Add(Links);
	return Result;
}

void UOrbitalPillarLinks::Build()
{
	using namespace OrbitalOasisLayout;
	// Stagger the bends so near-parallel links can be read from the greenway floor.
	constexpr double RiseCm[] = {4200., 5800., 4600., 5200.};
	static_assert(UE_ARRAY_COUNT(RiseCm) == PillarsPerStrip);
	const FTransform& Frame = GetAttachParent()->GetComponentTransform();
	FRandomStream Stream(0x3A548);
	FLinkBatch Uprights, Canopy;
	FVector Bends[NumStrips][PillarsPerStrip];
	auto Strand = [&](const FVector& A, const FVector& B, bool bUpright)
	{
		const FVector Axis = (B - A).GetSafeNormal();
		FVector U, V;
		Axis.FindBestAxisVectors(U, V);
		const double Metres = FVector::Distance(A, B) * 0.01;
		const double Seed = Stream.FRandRange(0.f, 32.f);
		// Short spans limit foreshortening errors from packed vertex normals.
		const int32 Steps = bUpright ? 1 : FMath::Max(1, FMath::CeilToInt(Metres / 16.0));
		for (int32 I = 0; I < Steps; ++I)
		{
			const double S = double(I) / Steps, E = double(I + 1) / Steps;
			(bUpright ? Uprights : Canopy).Quad(FMath::Lerp(A, B, S), FMath::Lerp(A, B, E),
				Axis, U, S * Metres, E * Metres, Metres, Seed);
		}
		// Sparse, real off-axis flecks provide parallax outside the denser shader grains.
		for (double D = 0.75; D < Metres - 0.65; D += Stream.FRandRange(0.55f, 2.0f))
		{
			const double Angle = Stream.FRand() * UE_TWO_PI;
			const double Radius = 12.0 + 74.0 * FMath::Square(Stream.FRand());
			const FVector P = A + Axis * (D * 100.) + Radius * (U * FMath::Cos(Angle) + V * FMath::Sin(Angle));
			const double Size = Stream.FRandRange(1.6f, 5.6f);
			Canopy.Quad(P, P, Axis, U, -1., 1., -Size, Stream.FRand());
		}
	};

	BendNodes.Reset();
	BendNodes.SetNumZeroed(PillarCount);
	Edges.Reset();
	IncidentOverheadEdges.Reset();
	IncidentOverheadEdges.SetNum(PillarCount);
	OverheadEdgeCount = 0;

	auto AddOverheadEdge = [&](int32 StripA, int32 SlotA, int32 StripB, int32 SlotB)
	{
		const int32 FlatA = StripA * PillarsPerStrip + SlotA;
		const int32 FlatB = StripB * PillarsPerStrip + SlotB;
		const int32 EdgeIdx = Edges.Add({ FlatA, FlatB, false });
		IncidentOverheadEdges[FlatA].Add(EdgeIdx);
		IncidentOverheadEdges[FlatB].Add(EdgeIdx);
		Strand(Bends[StripA][SlotA], Bends[StripB][SlotB], false);
	};

	for (int32 Strip = 0; Strip < NumStrips; ++Strip)
	{
		for (int32 Slot = 0; Slot < PillarsPerStrip; ++Slot)
		{
			const int32 FlatIdx = Strip * PillarsPerStrip + Slot;
			const UStaticMeshComponent* Tip = Tips[FlatIdx].Get();
			const FVector A = Frame.InverseTransformPosition(Tip->GetComponentLocation());
			const FVector Lift = Tip->GetAttachParent()->GetComponentTransform().TransformVector(FVector(0, 0, RiseCm[Slot]));
			Bends[Strip][Slot] = A + Frame.InverseTransformVector(Lift);
			BendNodes[FlatIdx] = Bends[Strip][Slot];
			Strand(A, Bends[Strip][Slot], true);
		}
	}

	// Intra-strip nearest-neighbor links (3 MST spans per strip via Kruskal).
	struct FEdge
	{
		int32 A = 0;
		int32 B = 0;
		double DistSq = 0.0;
	};
	for (int32 Strip = 0; Strip < NumStrips; ++Strip)
	{
		TArray<FEdge> CandEdges;
		CandEdges.Reserve(6);
		for (int32 I = 0; I < PillarsPerStrip; ++I)
		{
			for (int32 J = I + 1; J < PillarsPerStrip; ++J)
			{
				CandEdges.Add({ I, J, FVector::DistSquared(Bends[Strip][I], Bends[Strip][J]) });
			}
		}
		CandEdges.Sort([](const FEdge& L, const FEdge& R) { return L.DistSq < R.DistSq; });

		int32 Root[PillarsPerStrip];
		for (int32 I = 0; I < PillarsPerStrip; ++I) Root[I] = I;
		auto Find = [&Root](int32 X)
		{
			while (Root[X] != X) X = Root[X];
			return X;
		};
		int32 Added = 0;
		for (const FEdge& E : CandEdges)
		{
			const int32 RA = Find(E.A);
			const int32 RB = Find(E.B);
			if (RA == RB) continue;
			Root[RB] = RA;
			AddOverheadEdge(Strip, E.A, Strip, E.B);
			if (++Added == PillarsPerStrip - 1) break;
		}
	}

	// Cross-strip endpoint links: form closed triangles at the -X and +X ends of the cylinder.
	const int32 EndSlots[2] = { 0, PillarsPerStrip - 1 };
	for (int32 EndSlot : EndSlots)
	{
		for (int32 Strip = 0; Strip < NumStrips; ++Strip)
		{
			const int32 NextStrip = (Strip + 1) % NumStrips;
			AddOverheadEdge(Strip, EndSlot, NextStrip, EndSlot);
		}
	}

	OverheadEdgeCount = Edges.Num();
	for (int32 FlatIdx = 0; FlatIdx < PillarCount; ++FlatIdx)
	{
		Edges.Add({ PillarCount + FlatIdx, FlatIdx, true });
	}

	Uprights.Submit(*this, 0);
	Canopy.Submit(*this, 1);
	Stems = MoveTemp(Uprights.Points);
}

FVector UOrbitalPillarLinks::GetNodeLocal(int32 NodeIndex) const
{
	if (NodeIndex >= 0 && NodeIndex < BendNodes.Num())
	{
		return BendNodes[NodeIndex];
	}
	const int32 TipIdx = NodeIndex - OrbitalOasisLayout::PillarCount;
	if (TipIdx >= 0 && (4 * TipIdx) < Stems.Num())
	{
		return Stems[4 * TipIdx];
	}
	return FVector::ZeroVector;
}

bool UOrbitalPillarLinks::GetEdgeEndpointsLocal(
	int32 EdgeIndex,
	FVector& OutA,
	FVector& OutB,
	int32& OutNodeA,
	int32& OutNodeB,
	bool& OutIsStem) const
{
	if (!Edges.IsValidIndex(EdgeIndex))
	{
		return false;
	}
	const FOrbitalZiplineEdge& E = Edges[EdgeIndex];
	OutNodeA = E.NodeA;
	OutNodeB = E.NodeB;
	OutIsStem = E.bIsStem;
	OutA = GetNodeLocal(E.NodeA);
	OutB = GetNodeLocal(E.NodeB);
	return true;
}

int32 UOrbitalPillarLinks::ChooseNextOverheadEdge(
	int32 ArrivedNode,
	int32 PrevEdgeIndex,
	const FVector& LookDirLocal,
	int32& OutTravelSign) const
{
	if (!IncidentOverheadEdges.IsValidIndex(ArrivedNode))
	{
		return INDEX_NONE;
	}
	int32 BestEdgeIdx = INDEX_NONE;
	int32 BestSign = 1;
	double BestDot = -2.0;
	const bool bHasLook = !LookDirLocal.IsNearlyZero();

	for (int32 CandIdx : IncidentOverheadEdges[ArrivedNode])
	{
		if (CandIdx == PrevEdgeIndex || !Edges.IsValidIndex(CandIdx)) continue;
		const FOrbitalZiplineEdge& E = Edges[CandIdx];
		const int32 Sign = (E.NodeA == ArrivedNode) ? 1 : -1;
		if (!bHasLook)
		{
			OutTravelSign = Sign;
			return CandIdx;
		}
		const FVector A = GetNodeLocal(E.NodeA);
		const FVector B = GetNodeLocal(E.NodeB);
		const FVector Dir = ((Sign > 0) ? (B - A) : (A - B)).GetSafeNormal();
		const double Dot = FVector::DotProduct(LookDirLocal, Dir);
		if (Dot > BestDot)
		{
			BestDot = Dot;
			BestEdgeIdx = CandIdx;
			BestSign = Sign;
		}
	}
	if (BestEdgeIdx != INDEX_NONE)
	{
		OutTravelSign = BestSign;
	}
	return BestEdgeIdx;
}

bool UOrbitalPillarLinks::FindAimedZipline(
	const FVector& CamLocWorld,
	const FVector& CamForwardWorld,
	const AActor* IgnoreActor,
	FOrbitalZiplineHit& OutHit,
	float MaxRangeCm,
	float MaxAimAngleDeg) const
{
	UWorld* World = GetWorld();
	if (Edges.IsEmpty() || !IsRegistered() || !World)
	{
		return false;
	}

	const FTransform& NetT = GetComponentTransform();
	const FVector RayOrigin = NetT.InverseTransformPosition(CamLocWorld);
	const FVector RayDir = NetT.InverseTransformVectorNoScale(CamForwardWorld).GetSafeNormal();
	if (RayDir.IsNearlyZero())
	{
		return false;
	}
	const FVector RayEnd = RayOrigin + RayDir * double(MaxRangeCm);

	float BestScore = TNumericLimits<float>::Max();
	bool bFound = false;

	FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(OasisZiplineLOS), false, IgnoreActor);

	for (int32 EdgeIdx = 0; EdgeIdx < Edges.Num(); ++EdgeIdx)
	{
		const FOrbitalZiplineEdge& E = Edges[EdgeIdx];
		const FVector A = GetNodeLocal(E.NodeA);
		const FVector B = GetNodeLocal(E.NodeB);
		FVector RayPt, SegPt;
		FMath::SegmentDistToSegment(RayOrigin, RayEnd, A, B, RayPt, SegPt);

		const FVector ToSeg = SegPt - RayOrigin;
		const double Dist = ToSeg.Size();
		if (Dist < 150.0 || Dist > double(MaxRangeCm))
		{
			continue;
		}
		const double CosAngle = FVector::DotProduct(ToSeg / Dist, RayDir);
		const double AngleDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(CosAngle, -1.0, 1.0)));
		if (AngleDeg > double(MaxAimAngleDeg))
		{
			continue;
		}

		const float Score = float(AngleDeg) + (float(Dist) / MaxRangeCm) * 2.5f + (E.bIsStem ? 1.0f : 0.f);
		if (Score >= BestScore)
		{
			continue;
		}

		const FVector WorldPt = NetT.TransformPosition(SegPt);
		FHitResult TraceHit;
		if (World->LineTraceSingleByChannel(TraceHit, CamLocWorld, WorldPt, ECC_Visibility, TraceParams))
		{
			if (TraceHit.bBlockingHit
				&& TraceHit.Distance < float(Dist) - 250.f
				&& !Cast<AOrbitalEnergyPillar>(TraceHit.GetActor()))
			{
				continue;
			}
		}

		const FVector EdgeVec = B - A;
		const double EdgeLenSq = EdgeVec.SizeSquared();
		const float SegT = (EdgeLenSq > 1e-4)
			? FMath::Clamp(float(FVector::DotProduct(SegPt - A, EdgeVec) / EdgeLenSq), 0.f, 1.f)
			: 0.f;
		const FVector EdgeDir = EdgeVec.GetSafeNormal();
		const int32 TravelSign = E.bIsStem ? 1 : ((FVector::DotProduct(RayDir, EdgeDir) >= 0.0) ? 1 : -1);

		OutHit.Network = const_cast<UOrbitalPillarLinks*>(this);
		OutHit.EdgeIndex = EdgeIdx;
		OutHit.SegmentT = SegT;
		OutHit.LocalPoint = SegPt;
		OutHit.WorldPoint = WorldPt;
		OutHit.TravelSign = TravelSign;
		OutHit.ChosenTravelDirLocal = EdgeDir * double(TravelSign);
		OutHit.bIsStem = E.bIsStem;
		OutHit.DistanceCm = float(Dist);
		OutHit.AimAngleDeg = float(AngleDeg);

		BestScore = Score;
		bFound = true;
	}

	return bFound;
}

void UOrbitalPillarLinks::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	// Only the four launch points bob. Keep all overhead spans and grain buffers static.
	for (int32 I = 0; I < Tips.Num(); ++I)
	{
		const UStaticMeshComponent* Tip = Tips[I].Get();
		if (!Tip)
		{
			SetVisibility(false);
			SetComponentTickEnabled(false);
			return;
		}
		Stems[4*I] = Stems[4*I + 1] = GetComponentTransform().InverseTransformPosition(Tip->GetComponentLocation());
	}
	UpdateMeshSection_LinearColor(0, Stems, {}, {}, {}, {}, false);
}
