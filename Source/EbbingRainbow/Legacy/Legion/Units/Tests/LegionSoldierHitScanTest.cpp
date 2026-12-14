// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Legacy/Legion/Units/LegionSoldierHitScan.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLegionSoldierHitScanTest, "EbbingRainbow.Legion.Units.SoldierHitScan",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLegionSoldierHitScanTest::RunTest(const FString& Parameters)
{
	const FVector Feet = FVector::ZeroVector;
	float T = -1.0f;

	TestTrue(TEXT("horizontal chest shot hits"), LegionHitScan::SegmentVsSoldierCapsule(FVector(-200.0, 0.0, 90.0), FVector(200.0, 0.0, 90.0), Feet, T));
	TestTrue(TEXT("horizontal chest entry T"), FMath::IsNearlyEqual(T, 0.4f, 0.005f));

	TestTrue(TEXT("horizontal shot at radius inner edge hits"), LegionHitScan::SegmentVsSoldierCapsule(FVector(-200.0, 39.0, 90.0), FVector(200.0, 39.0, 90.0), Feet, T));
	TestFalse(TEXT("horizontal shot outside radius misses"), LegionHitScan::SegmentVsSoldierCapsule(FVector(-200.0, 41.0, 90.0), FVector(200.0, 41.0, 90.0), Feet, T));

	TestTrue(TEXT("vertical downward shot hits cap"), LegionHitScan::SegmentVsSoldierCapsule(FVector(0.0, 0.0, 600.0), FVector(0.0, 0.0, -100.0), Feet, T));
	TestTrue(TEXT("vertical downward entry T"), FMath::IsNearlyEqual(T, (600.0f - 205.0f) / 700.0f, 0.005f));

	TestTrue(TEXT("forty five degree shot through capsule hits"), LegionHitScan::SegmentVsSoldierCapsule(FVector(-300.0, 0.0, 400.0), FVector(100.0, 0.0, 0.0), Feet, T));
	const FVector HitPos = FMath::Lerp(FVector(-300.0, 0.0, 400.0), FVector(100.0, 0.0, 0.0), T);
	TestTrue(TEXT("forty five degree hit height inside capsule shell"), HitPos.Z >= 15.0 && HitPos.Z <= 205.0);

	TestTrue(TEXT("both endpoints inside capsule hit"), LegionHitScan::SegmentVsSoldierCapsule(FVector(0.0, 0.0, 80.0), FVector(10.0, 0.0, 90.0), Feet, T));
	TestTrue(TEXT("start inside reports zero entry"), FMath::IsNearlyEqual(T, 0.0f, KINDA_SMALL_NUMBER));

	TestFalse(TEXT("horizontal shot ending before capsule misses"), LegionHitScan::SegmentVsSoldierCapsule(FVector(-300.0, 0.0, 90.0), FVector(-45.0, 0.0, 90.0), Feet, T));

	TestFalse(TEXT("horizontal shot above cap misses"), LegionHitScan::SegmentVsSoldierCapsule(FVector(-200.0, 0.0, 206.0), FVector(200.0, 0.0, 206.0), Feet, T));
	TestTrue(TEXT("horizontal shot through upper cap hits"), LegionHitScan::SegmentVsSoldierCapsule(FVector(-200.0, 0.0, 200.0), FVector(200.0, 0.0, 200.0), Feet, T));

	TestTrue(TEXT("degenerate point inside capsule hits"), LegionHitScan::SegmentVsSoldierCapsule(FVector(0.0, 0.0, 90.0), FVector(0.0, 0.0, 90.0), Feet, T));
	TestTrue(TEXT("degenerate inside entry T zero"), FMath::IsNearlyEqual(T, 0.0f, KINDA_SMALL_NUMBER));
	TestFalse(TEXT("degenerate point outside capsule misses"), LegionHitScan::SegmentVsSoldierCapsule(FVector(100.0, 0.0, 90.0), FVector(100.0, 0.0, 90.0), Feet, T));
	return true;
}

#endif
