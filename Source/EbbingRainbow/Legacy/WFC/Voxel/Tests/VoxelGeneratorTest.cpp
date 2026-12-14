// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Legacy/WFC/Voxel/WFC3DArenaGenerator_Voxel.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVoxelGeometricPlanTest, "EbbingRainbow.WFC.Voxel.GeometricPlan",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FVoxelGeometricPlanTest::RunTest(const FString& Parameters)
{
	AWFC3DArenaGenerator_Voxel* Gen = NewObject<AWFC3DArenaGenerator_Voxel>(GetTransientPackage());
	TestNotNull(TEXT("Voxel generator created"), Gen);
	if (!Gen)
	{
		return false;
	}

	// 1. 120 consecutive seeds with ForcedMotif = -1
	int32 MotifCounts[6] = { 0, 0, 0, 0, 0, 0 };
	TSet<uint32> UniqueHashes;
	int32 SuccessCount = 0;

	for (int32 Seed = 1001; Seed <= 1120; ++Seed)
	{
		int32 Motif = -1;
		int32 NonVoid = 0;
		int32 Stairs = 0;
		int32 West = 0;
		int32 East = 0;
		float MaxAdj = 999.0f;
		uint32 Hash = 0;

		const bool bOk = Gen->BuildPlanForTest(
			Seed, -1, Motif, NonVoid, Stairs, West, East, MaxAdj, Hash);
		TestTrue(FString::Printf(TEXT("Seed %d succeeds"), Seed), bOk);
		if (bOk)
		{
			++SuccessCount;
			if (Motif >= 0 && Motif < 6)
			{
				++MotifCounts[Motif];
			}
			TestTrue(FString::Printf(TEXT("Seed %d West>=12 (%d)"), Seed, West), West >= 12);
			TestTrue(FString::Printf(TEXT("Seed %d East>=12 (%d)"), Seed, East), East >= 12);
			TestTrue(FString::Printf(TEXT("Seed %d Stairs>=1 (%d)"), Seed, Stairs), Stairs >= 1);
			TestTrue(FString::Printf(TEXT("Seed %d MaxAdj<=30 (%.1f)"), Seed, MaxAdj), MaxAdj <= 30.0f);
			UniqueHashes.Add(Hash);
		}
	}

	TestEqual(TEXT("All 120 seeds succeed"), SuccessCount, 120);
	for (int32 M = 0; M < 6; ++M)
	{
		TestTrue(FString::Printf(TEXT("Motif %d appears >= 8 times (%d)"), M, MotifCounts[M]),
			MotifCounts[M] >= 8);
	}
	TestTrue(FString::Printf(TEXT("At least 110 unique hashes out of 120 (%d)"), UniqueHashes.Num()),
		UniqueHashes.Num() >= 110);

	// 2. Explicit test of every forced motif (0..5) across 5 seeds each
	int32 ForcedOk = 0;
	for (int32 M = 0; M < 6; ++M)
	{
		for (int32 K = 0; K < 5; ++K)
		{
			const int32 Seed = 5000 + M * 100 + K;
			int32 OutMotif = -1;
			int32 NonVoid = 0;
			int32 Stairs = 0;
			int32 West = 0;
			int32 East = 0;
			float MaxAdj = 999.0f;
			uint32 Hash = 0;
			const bool bOk = Gen->BuildPlanForTest(
				Seed, M, OutMotif, NonVoid, Stairs, West, East, MaxAdj, Hash);
			TestTrue(FString::Printf(TEXT("Forced motif %d seed %d succeeds"), M, Seed), bOk);
			TestEqual(FString::Printf(TEXT("Forced motif %d matches"), M), OutMotif, M);
			if (bOk)
			{
				++ForcedOk;
			}
		}
	}
	TestEqual(TEXT("All 30 forced motif tests succeed"), ForcedOk, 30);

	// 3. Determinism check
	{
		int32 M1 = -1, NV1 = 0, S1 = 0, W1 = 0, E1 = 0;
		int32 M2 = -1, NV2 = 0, S2 = 0, W2 = 0, E2 = 0;
		float A1 = 0.0f, A2 = 0.0f;
		uint32 H1 = 0, H2 = 0;
		TestTrue(TEXT("Determinism run 1"), Gen->BuildPlanForTest(424242, -1, M1, NV1, S1, W1, E1, A1, H1));
		TestTrue(TEXT("Determinism run 2"), Gen->BuildPlanForTest(424242, -1, M2, NV2, S2, W2, E2, A2, H2));
		TestEqual(TEXT("Determinism Motif"), M1, M2);
		TestEqual(TEXT("Determinism NonVoid"), NV1, NV2);
		TestEqual(TEXT("Determinism Stairs"), S1, S2);
		TestEqual(TEXT("Determinism Hash"), H1, H2);
	}

	return true;
}

#endif
