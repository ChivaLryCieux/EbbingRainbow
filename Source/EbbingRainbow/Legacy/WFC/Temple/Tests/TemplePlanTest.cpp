// Copyright Epic Games, Inc. All Rights Reserved.
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Legacy/WFC/Temple/TemplePlan.h"
#include "Legacy/WFC/Temple/TempleVista.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTemplePlanTest, "EbbingRainbow.WFC.Temple.Plan",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTemplePlanTest::RunTest(const FString& Parameters)
{
	using namespace ER::Temple;
	int32 Layouts[3] = {}, Combinations[3][3] = {};
	TSet<FString> Graphs;
	constexpr int32 SampleCount = 4096;
	int32 MinCourts = Count, MaxCourts = 0;
	int32 MinSizes = Count, MinArea = MAX_int32, MaxArea = 0;
	int32 Improved = 0;
	TSet<uint32> Unique;
	for (int32 Seed = 1; Seed <= SampleCount; ++Seed)
	{
		FPlan A, B;
		if (!Solve(Seed,A) || !Solve(Seed,B) || !A.IsValid() ||
			A.Garden != B.Garden || A.Basin != B.Basin || A.Sundial != B.Sundial ||
			A.Routes != B.Routes || A.Spans != B.Spans || A.Layout != B.Layout || A.Backtracks != B.Backtracks || A.Candidate != B.Candidate)
		{
			AddError(FString::Printf(TEXT("Failed solution or replay, seed %d"),Seed));
			return false;
		}
		++Layouts[int32(A.Layout)];
		++Combinations[int32(A.Layout)][int32(A.Routes)];
		FString Graph;
		for (const FTile& Tile : A.Courts) Graph.AppendChar(TEXT("0123456789ABCDEF")[Tile.Ports]);
		// Span order and direction do not change connectivity.
		TArray<int32> Edges;
		for (const FIntPoint& E : A.Spans)
			Edges.Add(FMath::Min(E.X,E.Y)*Count + FMath::Max(E.X,E.Y));
		Edges.Sort();
		for (int32 E : Edges) Graph += FString::Printf(TEXT("/%d"),E);
		Graphs.Add(Graph);
		const FVista Vista(Seed,A.Layout);
		if (Vista.Spectrum.IsEmpty() || Vista.Suspended.IsEmpty() || Vista.Ink.IsEmpty() || Vista.Limestone.IsEmpty())
			return false;
		// AABB each transformed engine cube, including suspended blocks' +/-52 cm WPO.
		const FBox PlayVolume(FVector(0,0,-1000),FVector(7600,7600,2500));
		const FBox Cube(FVector(-50),FVector(50));
		for (const auto* Group : {&Vista.Ink,&Vista.Limestone,&Vista.Spectrum,&Vista.Suspended})
		for (const FTransform& Transform : *Group)
		{
			if (Transform.ContainsNaN() || Transform.GetScale3D().GetMin() <= 0 ||
				PlayVolume.Intersect(Cube.TransformBy(Transform).ExpandBy(52.)))
			{
				AddError(FString::Printf(TEXT("Invalid scenery or scenery intruding on play volume, seed %d"),Seed));
				return false;
			}
		}
		for (int32 K = 0; K < CandidateCount; ++K)
		{
			FPlan Trial;
			if (!SolveCandidate(Seed,K,Trial)) continue;
			if (Trial.Routes != A.Routes || Trial.Layout != A.Layout || Trial.CompositionScore() > A.CompositionScore())
			{
				AddError(FString::Printf(TEXT("Ranking failed, seed %d"),Seed));
				return false;
			}
			if (K == 0 && A.CompositionScore() > Trial.CompositionScore()) ++Improved;
		}
		int32 Occupied = 0, Flights = 0;
		TSet<int32> Areas;
		int32 Smallest = MAX_int32, Largest = 0, Corners = 0;
		uint32 Hash = 0;
		for (int32 I = 0; I < Count; ++I)
		{
			const FTile& T = A.Courts[I];
			const FFootprint& F = A.Footprints[I];
			if (T.Ports != B.Courts[I].Ports || T.Level != B.Courts[I].Level || F != B.Footprints[I])
			{
				AddError(FString::Printf(TEXT("Different tiles on replay, seed %d"),Seed));
				return false;
			}
			if (!T.Ports) continue;
			++Occupied;
			Smallest = FMath::Min(Smallest,F.Area());
			Largest = FMath::Max(Largest,F.Area());
			Areas.Add(F.Area());
			if (F.CutX && F.CutY) ++Corners;
			Hash = HashCombineFast(Hash,uint32(64*I+16*T.Level+T.Ports));
			for (int32 D : {0,1})
				if (T.Open(D) && A.Courts[Neighbor(I,D)].Level != T.Level) ++Flights;
		}
		if (Largest < Smallest*3 || Corners == 0 || Areas.Num() < 5 ||
			A.Footprints[West] != A.Footprints[East])
		{
			AddError(FString::Printf(TEXT("Footprint balance failed on seed %d: %d..%d cm2, %d sizes, %d cuts"),
				Seed,Smallest,Largest,Areas.Num(),Corners));
			return false;
		}
		MinSizes = FMath::Min(MinSizes,Areas.Num());
		MinArea = FMath::Min(MinArea,Smallest);
		MaxArea = FMath::Max(MaxArea,Largest);
		if (Occupied < 10 || Flights < 2)
		{
			AddError(FString::Printf(TEXT("Insufficient circulation, seed %d"),Seed));
			return false;
		}
		Unique.Add(Hash);
		MinCourts = FMath::Min(MinCourts,Occupied);
		MaxCourts = FMath::Max(MaxCourts,Occupied);
	}
	AddInfo(FString::Printf(TEXT("%d replays: Cloister=%d Nave=%d Crossing=%d courts=%d..%d unique=%d"),
		SampleCount,Layouts[0],Layouts[1],Layouts[2],MinCourts,MaxCourts,Unique.Num()));
	AddInfo(FString::Printf(TEXT("Court areas %.2f..%.2f m2; at least %d different areas per seed"),
		MinArea/10000.,MaxArea/10000.,MinSizes));
	AddInfo(FString::Printf(TEXT("Higher composition score than candidate zero: %d/%d"),Improved,SampleCount));
	TestTrue(TEXT("Selection improves some layouts"),Improved > 0);
	for (int32 N : Layouts) TestTrue(TEXT("Layout represented"),N > 250);
	TestTrue(TEXT("Structural variety excluding planting and trim"),Unique.Num() > SampleCount*9/10);
	for (const auto& Row : Combinations)
	{
		AddInfo(FString::Printf(TEXT("Route mix Fork=%d Braid=%d Rift=%d"),Row[0],Row[1],Row[2]));
		for (int32 N : Row) TestTrue(TEXT("Each layout/route pair represented"),N > 300);
	}
	AddInfo(FString::Printf(TEXT("Distinct connection graphs ignoring height and detail: %d"),Graphs.Num()));
	TestTrue(TEXT("Graph diversity"), Graphs.Num() > SampleCount*8/10);
	FPlan Cut;
	Cut.Courts[West].Ports = 1;
	for (int32 I = West+1; I < East; ++I) Cut.Courts[I].Ports = 5;
	Cut.Courts[East].Ports = 4;
	TestFalse(TEXT("Single corridor fails redundancy"),Cut.HasRedundantRoute());
	FPlan Broken;
	if (!SolveCandidate(4,9,Broken)) return false;
	TestTrue(TEXT("Pool moves beyond the northern return stair"),Broken.HasExit(6,3) && Broken.Basin == 1);
	Broken.Basin = 6;
	TestFalse(TEXT("Pool across a stair rejected"),Broken.IsValid());
	if (!Solve(101,Broken)) return false;
	Broken.Spans[0] = Broken.Spans.Last();
	TestFalse(TEXT("Duplicated long bridge rejected"),Broken.IsValid());
	if (!Solve(12,Broken)) return false;
	Broken.Courts[West].Ports ^= 1;
	TestFalse(TEXT("Broken west socket rejected"), Broken.IsValid());
	if (!Solve(6,Broken)) return false;
	Broken.Footprints[Center].Reach[0] = 640;
	Broken.Footprints[Center+1].Reach[2] = 640;
	TestFalse(TEXT("Shortened central stair rejected"), Broken.IsValid());
	return true;
}
#endif
