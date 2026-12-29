#include "Orbital/Structures/OrbitalPillarLinks.h"

#include "CollisionQueryParams.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERAssetCatalog.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Orbital/Oasis/OrbitalHabitat.h"
#include "Orbital/Oasis/OrbitalOasisGameplay.h"
#include "Orbital/Structures/OrbitalReliquary.h"
#include "Orbital/Structures/OrbitalZiplineSubsystem.h"

namespace
{
	template <typename EdgeAdderFn>
	void BuildGroupKruskalMST(TConstArrayView<FVector> GroupNodes, EdgeAdderFn&& AddEdge)
	{
		const int32 N = GroupNodes.Num();
		if (N <= 1) return;
		struct FCand { int32 A; int32 B; double DistSq; };
		TArray<FCand, TInlineAllocator<16>> Cands;
		for (int32 I = 0; I < N; ++I)
		{
			for (int32 J = I + 1; J < N; ++J)
			{
				Cands.Add({ I, J, FVector::DistSquared(GroupNodes[I], GroupNodes[J]) });
			}
		}
		Cands.Sort([](const FCand& L, const FCand& R) { return L.DistSq < R.DistSq; });

		TArray<int32, TInlineAllocator<8>> Root;
		Root.SetNum(N);
		for (int32 I = 0; I < N; ++I) Root[I] = I;
		auto Find = [&Root](int32 X)
		{
			while (Root[X] != X) X = Root[X];
			return X;
		};
		int32 Added = 0;
		for (const FCand& E : Cands)
		{
			const int32 RA = Find(E.A);
			const int32 RB = Find(E.B);
			if (RA == RB) continue;
			Root[RB] = RA;
			AddEdge(E.A, E.B);
			if (++Added == N - 1) break;
		}
	}
}

UOrbitalPillarLinks::UOrbitalPillarLinks(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetMobility(EComponentMobility::Movable);
	SetCanEverAffectNavigation(false);
}

TArray<UOrbitalPillarLinks*> UOrbitalPillarLinks::CreateForHabitat(
	USceneComponent* Parent, AOrbitalHabitat* Habitat,
	TConstArrayView<FOasisPillarSite> Sites,
	TConstArrayView<UStaticMeshComponent*> TipsBySite,
	bool bPreview)
{
	using namespace OrbitalOasisLayout;
	TArray<UOrbitalPillarLinks*> Result;
	if (!Parent || Sites.Num() != PillarCount || TipsBySite.Num() != Sites.Num()) return Result;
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
	Links->StyleSource = Habitat;
	Links->Build();
	Links->RegisterComponent();
	Links->CreateBeams(bPreview);
	if (!bPreview)
	{
		if (UOrbitalZiplineSubsystem* ZipSub = UOrbitalZiplineSubsystem::Get(Links))
		{
			ZipSub->RegisterNetwork(Links);
		}
	}
	Result.Add(Links);
	return Result;
}

UOrbitalPillarLinks* UOrbitalPillarLinks::CreateForMeridian(
	USceneComponent* Parent,
	const FVector& HullScale,
	bool bPreview)
{
	if (!Parent || !Parent->GetOwner()) return nullptr;
	auto* Links = NewObject<UOrbitalPillarLinks>(Parent->GetOwner(), NAME_None,
		RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
#if WITH_EDITORONLY_DATA
	Links->bIsEditorOnly = bPreview;
#endif
	Links->SetupAttachment(Parent);
	Links->BuildMeridian(HullScale);
	Links->RegisterComponent();
	Links->CreateBeams(bPreview);
	Links->SetComponentTickEnabled(false);
	if (!bPreview)
	{
		if (UOrbitalZiplineSubsystem* ZipSub = UOrbitalZiplineSubsystem::Get(Links))
		{
			ZipSub->RegisterNetwork(Links);
		}
	}
	return Links;
}

UOrbitalPillarLinks* UOrbitalPillarLinks::CreateForReliquary(
	USceneComponent* Parent,
	AOrbitalReliquaryActor* StyleSourceReliquary,
	TConstArrayView<FReliquaryPillarLinkNode> Nodes,
	bool bPreview)
{
	if (!Parent || !Parent->GetOwner() || Nodes.Num() != OrbitalReliquaryLayout::PillarCount) return nullptr;
	int32 PerFace[OrbitalReliquaryLayout::NumFaces] = {};
	for (const FReliquaryPillarLinkNode& N : Nodes)
	{
		if (N.FaceIndex < 0 || N.FaceIndex >= OrbitalReliquaryLayout::NumFaces || !IsValid(N.Tip))
		{
			return nullptr;
		}
		++PerFace[N.FaceIndex];
	}
	for (int32 F = 0; F < OrbitalReliquaryLayout::NumFaces; ++F)
	{
		if (PerFace[F] != OrbitalReliquaryLayout::PillarsPerFace) return nullptr;
	}

	auto* Links = NewObject<UOrbitalPillarLinks>(Parent->GetOwner(), NAME_None,
		RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
#if WITH_EDITORONLY_DATA
	Links->bIsEditorOnly = bPreview;
#endif
	Links->SetupAttachment(Parent);
	Links->ReliquaryStyleSource = StyleSourceReliquary;
	Links->RegisterComponent();
	Links->BuildReliquary(Nodes);
	Links->CreateBeams(bPreview);
	if (!bPreview)
	{
		if (UOrbitalZiplineSubsystem* ZipSub = UOrbitalZiplineSubsystem::Get(Links))
		{
			ZipSub->RegisterNetwork(Links);
		}
	}
	return Links;
}

void UOrbitalPillarLinks::BuildMeridian(const FVector& HullScale)
{
	Mode = EOrbitalZiplineMode::MeridianRadial;
	Tips.Reset();
	TipNodes.Reset();
	BendNodes.Reset();
	Edges.Reset();
	IncidentOverheadEdges.Reset();
	IncidentOverheadEdges.SetNum(6);
	OverheadEdgeCount = 3;

	constexpr double InnerR = 34450.0;
	constexpr double OuterR = 68350.0;
	for (int32 I = 0; I < 3; ++I)
	{
		const double AngleRad = FMath::DegreesToRadians(60.0 + 120.0 * double(I));
		const FVector Dir(0.0, FMath::Sin(AngleRad) * HullScale.Y, FMath::Cos(AngleRad) * HullScale.Z);
		const int32 NodeInner = BendNodes.Add(Dir * InnerR);
		const int32 NodeOuter = BendNodes.Add(Dir * OuterR);
		Edges.Add({ NodeInner, NodeOuter, false });
	}
}

void UOrbitalPillarLinks::BuildReliquary(TConstArrayView<FReliquaryPillarLinkNode> Nodes)
{
	using namespace OrbitalReliquaryLayout;
	Mode = EOrbitalZiplineMode::ReliquaryCube;

	const FTransform& Frame = GetAttachParent() ? GetAttachParent()->GetComponentTransform() : GetComponentTransform();
	struct FTipEntry
	{
		UStaticMeshComponent* Tip = nullptr;
		double SortKey = 0.0;
	};
	TArray<FTipEntry> Buckets[NumFaces];
	for (const FReliquaryPillarLinkNode& N : Nodes)
	{
		const FVector LocalTip = Frame.InverseTransformPosition(N.Tip->GetComponentLocation());
		// Sort along the loop direction around X for the 4 side/cap faces (+Z -> +Y -> -Z -> -Y -> +Z).
		// Front (-X) and Back (+X) sort along Y.
		double Key = LocalTip.Y;
		switch (N.FaceIndex)
		{
		case 0: Key =  LocalTip.Y; break;
		case 1: Key =  LocalTip.Y; break;
		case 2: Key = -LocalTip.Z; break; // +Y: +Z edge -> -Z edge
		case 3: Key =  LocalTip.Z; break; // -Y: -Z edge -> +Z edge
		case 4: Key =  LocalTip.Y; break; // +Z: -Y edge -> +Y edge
		case 5: Key = -LocalTip.Y; break; // -Z: +Y edge -> -Y edge
		default: break;
		}
		Buckets[N.FaceIndex].Add({ N.Tip, Key });
	}

	Tips.Reset();
	Tips.Reserve(PillarCount);
	TipNodes.SetNum(PillarCount);
	BendNodes.SetNumZeroed(PillarCount);
	Edges.Reset();
	IncidentOverheadEdges.Reset();
	IncidentOverheadEdges.SetNum(PillarCount);
	OverheadEdgeCount = 0;

	// Taller rise at endpoints clears the 90-degree cube edges by ~28 m while staying inside the 160 m full-G plateau.
	constexpr double RiseCm[PillarsPerFace] = { 7600., 6000., 6600., 7600. };

	for (int32 Face = 0; Face < NumFaces; ++Face)
	{
		Buckets[Face].Sort([](const FTipEntry& A, const FTipEntry& B) { return A.SortKey < B.SortKey; });
		for (int32 Slot = 0; Slot < PillarsPerFace; ++Slot)
		{
			UStaticMeshComponent* Tip = Buckets[Face][Slot].Tip;
			const int32 FlatIdx = Face * PillarsPerFace + Slot;
			Tips.Add(Tip);
			const FVector TipLocal = Frame.InverseTransformPosition(Tip->GetComponentLocation());
			const FVector LiftWorld = Tip->GetAttachParent()
				? Tip->GetAttachParent()->GetComponentTransform().TransformVectorNoScale(FVector(0.0, 0.0, RiseCm[Slot]))
				: (GetFaceOutwardNormal(Face) * RiseCm[Slot]);
			const FVector BendLocal = TipLocal + Frame.InverseTransformVectorNoScale(LiftWorld);
			TipNodes[FlatIdx] = TipLocal;
			BendNodes[FlatIdx] = BendLocal;
		}
	}

	auto AddOverheadEdge = [&](int32 FlatA, int32 FlatB)
	{
		const int32 EdgeIdx = Edges.Add({ FlatA, FlatB, false });
		IncidentOverheadEdges[FlatA].Add(EdgeIdx);
		IncidentOverheadEdges[FlatB].Add(EdgeIdx);
	};

	// Intra-face pairwise links (3 Kruskal MST spans per face = 18 edges).
	for (int32 Face = 0; Face < NumFaces; ++Face)
	{
		const int32 Base = Face * PillarsPerFace;
		BuildGroupKruskalMST(MakeArrayView(&BendNodes[Base], PillarsPerFace),
			[&](int32 A, int32 B) { AddOverheadEdge(Base + A, Base + B); });
	}

	// Cross-face endpoint loop connecting only the 4 non-front/back faces: +Z -> +Y -> -Z -> -Y -> +Z.
	// Front (-X, Face 0) and Back (+X, Face 1) remain intentionally unconnected to other faces.
	static constexpr int32 LoopFaces[4] = { 4, 2, 5, 3 };
	for (int32 K = 0; K < 4; ++K)
	{
		const int32 FaceA = LoopFaces[K];
		const int32 FaceB = LoopFaces[(K + 1) % 4];
		AddOverheadEdge(FaceA * PillarsPerFace + (PillarsPerFace - 1), FaceB * PillarsPerFace);
	}

	OverheadEdgeCount = Edges.Num();
	for (int32 FlatIdx = 0; FlatIdx < PillarCount; ++FlatIdx)
	{
		Edges.Add({ BendNodes.Num() + FlatIdx, FlatIdx, true });
	}
}

void UOrbitalPillarLinks::Build()
{
	using namespace OrbitalOasisLayout;
	Mode = EOrbitalZiplineMode::OasisCylinder;
	// Stagger the bends so near-parallel links can be read from the greenway floor.
	constexpr double RiseCm[] = {4200., 5800., 4600., 5200.};
	static_assert(UE_ARRAY_COUNT(RiseCm) == PillarsPerStrip);
	const FTransform& Frame = GetAttachParent() ? GetAttachParent()->GetComponentTransform() : GetComponentTransform();
	FVector Bends[NumStrips][PillarsPerStrip];
	TipNodes.SetNum(PillarCount);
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
	};

	for (int32 Strip = 0; Strip < NumStrips; ++Strip)
	{
		for (int32 Slot = 0; Slot < PillarsPerStrip; ++Slot)
		{
			const int32 FlatIdx = Strip * PillarsPerStrip + Slot;
			const UStaticMeshComponent* Tip = Tips[FlatIdx].Get();
			if (!Tip) continue;
			const FVector A = Frame.InverseTransformPosition(Tip->GetComponentLocation());
			const FVector Lift = Tip->GetAttachParent()
				? Tip->GetAttachParent()->GetComponentTransform().TransformVectorNoScale(FVector(0, 0, RiseCm[Slot]))
				: FVector(0, 0, RiseCm[Slot]);
			Bends[Strip][Slot] = A + Frame.InverseTransformVectorNoScale(Lift);
			BendNodes[FlatIdx] = Bends[Strip][Slot];
			TipNodes[FlatIdx] = A;
		}
	}

	// Intra-strip nearest-neighbor links (3 MST spans per strip via Kruskal).
	for (int32 Strip = 0; Strip < NumStrips; ++Strip)
	{
		BuildGroupKruskalMST(MakeArrayView(Bends[Strip], PillarsPerStrip),
			[&](int32 A, int32 B) { AddOverheadEdge(Strip, A, Strip, B); });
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
		Edges.Add({ BendNodes.Num() + FlatIdx, FlatIdx, true });
	}
}

void UOrbitalPillarLinks::CreateBeams(bool bPreview)
{
	// Missing or disabled VFX must never disable the traversal graph.
	auto* System = UERAssetCatalog::Load<UNiagaraSystem>(this, TEXT("/Game/Orbital/VFX/NS_Zipline.NS_Zipline"));
	if (!System) return;

	auto* FX = NewObject<UNiagaraComponent>(GetOwner(), NAME_None,
		RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
#if WITH_EDITORONLY_DATA
	FX->bIsEditorOnly = bPreview;
#endif
	FX->SetAutoActivate(false);
	FX->SetAutoDestroy(false);
	FX->SetupAttachment(this);
	FX->SetAsset(System);
	FX->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FX->SetCastShadow(false);
	FX->SetVisibleInRayTracing(false);
	FX->SetCanEverAffectNavigation(false);
	FX->AddTickPrerequisiteComponent(this);
	FX->RegisterComponent();
	Beams = FX;

	// Include tip travel and full sprite width in the moving local BeamBounds.
	FBox BeamBounds(ForceInit);
	for (const FVector& P : BendNodes) BeamBounds += P;
	for (const FVector& P : TipNodes) BeamBounds += P;
	FX->SetSystemFixedBounds(BeamBounds.ExpandBy(300.));
	Centers.SetNum(Edges.Num());
	Axes.SetNum(Edges.Num());
	UpdateBeams(true);
	FX->Activate(true);
}

void UOrbitalPillarLinks::UpdateBeams(bool bInitialize)
{
	UNiagaraComponent* FX = Beams.Get();
	if (!FX) return;
	const AOrbitalHabitat* Habitat = StyleSource.Get();
	const AOrbitalReliquaryActor* Reliquary = ReliquaryStyleSource.Get();
	const FOrbitalZiplineVisuals V = Habitat ? Habitat->ZiplineVisuals
		: (Reliquary ? Reliquary->ZiplineVisuals : FOrbitalZiplineVisuals{});
	const bool bRadial = (Mode == EOrbitalZiplineMode::MeridianRadial);
	const FLinearColor Style = bRadial
		? FLinearColor(0.85f, 1.0f, 1.45f, 1.25f)
		: FLinearColor(FMath::Clamp(V.Jitter, 0.f, 2.f), FMath::Clamp(V.Tempo, 0.f, 3.f),
			FMath::Clamp(V.Brightness, 0.f, 5.f), FMath::Clamp(V.Width, .35f, 1.8f));
	if (bInitialize || !LastStyle.Equals(Style))
	{
		FX->SetVariableLinearColor(TEXT("User.Style"), Style);
		LastStyle = Style;
	}

	if (bRadial && !bInitialize) return;

	// One persistent aligned sprite per edge. The first 15 never move in
	// habitat space. Keep the buffers in edge order for Niagara's ExecIndex.
	bool bChanged = bInitialize;
	for (int32 I = bInitialize ? 0 : OverheadEdgeCount; I < Edges.Num(); ++I)
	{
		const FVector A = GetNodeLocal(Edges[I].NodeA);
		const FVector B = GetNodeLocal(Edges[I].NodeB);
		const FVector Center = (A + B) * .5;
		if (!bInitialize && Centers[I].Equals(Center, .01)) continue;
		Centers[I] = Center;
		// Niagara uses the magnitude as sprite height. The sprite renderer
		// normalizes the alignment vector when constructing the camera-facing quad.
		Axes[I] = B - A;
		bChanged = true;
	}
	if (bChanged)
	{
		using FArrays = UNiagaraDataInterfaceArrayFunctionLibrary;
		FArrays::SetNiagaraArrayPosition(FX, TEXT("User.Centers"), Centers);
		FArrays::SetNiagaraArrayVector(FX, TEXT("User.Axes"), Axes);
	}
}

void UOrbitalPillarLinks::OnComponentDestroyed(bool bDestroyingHierarchy)
{
	if (UOrbitalZiplineSubsystem* ZipSub = UOrbitalZiplineSubsystem::Get(this))
	{
		ZipSub->UnregisterNetwork(this);
	}
	if (UNiagaraComponent* FX = Beams.Get()) FX->DestroyComponent();
	Super::OnComponentDestroyed(bDestroyingHierarchy);
}

FVector UOrbitalPillarLinks::GetNodeLocal(int32 NodeIndex) const
{
	if (NodeIndex >= 0 && NodeIndex < BendNodes.Num())
	{
		return BendNodes[NodeIndex];
	}
	const int32 TipIdx = NodeIndex - BendNodes.Num();
	if (TipNodes.IsValidIndex(TipIdx)) return TipNodes[TipIdx];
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

	const bool bRadial = (Mode == EOrbitalZiplineMode::MeridianRadial);
	FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(OasisZiplineLOS), false, IgnoreActor);
	TraceParams.bReturnFaceIndex = bRadial;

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
			bool bIgnoredGlass = false;
			if (bRadial && TraceHit.GetComponent())
			{
				int32 Section = INDEX_NONE;
				const UMaterialInterface* HitMat = TraceHit.GetComponent()->GetMaterialFromCollisionFaceIndex(TraceHit.FaceIndex, Section);
				bIgnoredGlass = (HitMat && HitMat->GetBlendMode() == BLEND_Translucent);
			}
			if (!bIgnoredGlass && TraceHit.bBlockingHit
				&& TraceHit.Distance < float(Dist) - 250.f
				&& !Cast<AOrbitalEnergyPillar>(TraceHit.GetActor())
				&& !Cast<AOrbitalReliquaryPillar>(TraceHit.GetActor()))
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
		int32 TravelSign = 1;
		if (bRadial)
		{
			TravelSign = (SegT < 0.15f) ? 1 : ((SegT > 0.85f) ? -1 : ((FVector::DotProduct(RayDir, EdgeDir) >= 0.0) ? 1 : -1));
		}
		else
		{
			TravelSign = E.bIsStem ? 1 : ((FVector::DotProduct(RayDir, EdgeDir) >= 0.0) ? 1 : -1);
		}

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

	// 距离显著性裁剪：玩家位于其他星体（>3.5 km）时跳过每帧柱顶微动采样与 Niagara GPU 数组重传
	if (const UWorld* World = GetWorld(); World && World->IsGameWorld())
	{
		if (const APlayerController* PC = World->GetFirstPlayerController())
		{
			if (const APawn* Viewer = PC->GetPawn())
			{
				constexpr double CullDistSq = 350000.0 * 350000.0;
				if (FVector::DistSquared(Viewer->GetActorLocation(), GetComponentLocation()) > CullDistSq)
				{
					return;
				}
			}
		}
	}

	for (int32 I = 0; I < Tips.Num(); ++I)
	{
		const UStaticMeshComponent* Tip = Tips[I].Get();
		if (!Tip)
		{
			SetVisibility(false, true);
			SetComponentTickEnabled(false);
			return;
		}
		TipNodes[I] = GetComponentTransform().InverseTransformPosition(Tip->GetComponentLocation());
	}
	UpdateBeams(false);
}
