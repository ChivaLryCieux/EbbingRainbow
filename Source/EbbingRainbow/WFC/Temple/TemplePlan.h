// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"

namespace ER::Temple
{
	constexpr int32 Side = 5;
	constexpr int32 Count = Side * Side;
	constexpr int32 West = 10, East = 14, Center = 12;
	// Reserve 1.30 m beyond the 2.10 m landing probes for Recast edge erosion.
	constexpr int32 Pitch = 1500, MinFlight = 560, LandingOffset = 210, MinReach = LandingOffset+130;
	constexpr int32 CandidateCount = 12;
	constexpr float Rise = 240.f;
	enum class ELayout : uint8 { Cloister, Nave, Crossing };
	enum class ERoutes : uint8 { Fork, Braid, Rift };

	// Signed extents around the path junction, +X / +Y / -X / -Y. A setback
	// removes one corner, never any part of the central walking cross.
	struct FFootprint
	{
		int32 Reach[4] = {};
		int32 CutX = 0, CutY = 0;
		int32 Width() const { return Reach[0]+Reach[2]; }
		int32 Depth() const { return Reach[1]+Reach[3]; }
		int32 Area() const { return Width()*Depth()-FMath::Abs(CutX*CutY); }
		int32 Mouth(int32 D) const;
		bool operator==(const FFootprint&) const = default;
	};

	// Facing +X, +Y, -X, -Y. A closed socket can face another closed socket or air.
	struct FTile
	{
		int32 Level = 0;
		int32 Ports = 0;
		bool Open(int32 D) const { return (Ports & (1 << D)) != 0; }
	};

	struct FPlan
	{
		ELayout Layout = ELayout::Cloister;
		ERoutes Routes = ERoutes::Fork;
		// Nonlocal edges cross one air tile. Both the renderer and graph use these endpoints.
		TArray<FIntPoint,TInlineAllocator<4>> Spans;
		FTile Courts[Count];
		FFootprint Footprints[Count];
		int32 Garden = INDEX_NONE;
		int32 Basin = INDEX_NONE;
		int32 Sundial = INDEX_NONE;
		int32 Backtracks = 0;
		int32 Candidate = INDEX_NONE;
		int32 CompositionScore() const;
		bool IsValid() const;
		FVector Location(int32 I) const;
		const TCHAR* Name() const;
		const TCHAR* RouteName() const;
		bool HasExit(int32 I, int32 D) const;
		bool HasRedundantRoute() const;
	};

	int32 Neighbor(int32 I, int32 D);
	bool SolveCandidate(int32 Seed, int32 Index, FPlan& Out);
	bool Solve(int32 Seed, FPlan& Out);
}
