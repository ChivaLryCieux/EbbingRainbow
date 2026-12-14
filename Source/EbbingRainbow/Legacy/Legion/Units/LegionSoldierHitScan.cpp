// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/Legion/Units/LegionSoldierHitScan.h"

bool LegionHitScan::SegmentVsSoldierCapsule(const FVector& A, const FVector& B, const FVector& Feet, float& OutEntryT)
{
	OutEntryT = 0.0f;
	const FVector C = Feet + FVector(0.0f, 0.0f, AxisLo);
	const FVector D = Feet + FVector(0.0f, 0.0f, AxisHi);
	const float R = CapsuleRadius;

	if (A.Equals(B, KINDA_SMALL_NUMBER))
	{
		if (FMath::PointDistToSegment(A, C, D) <= R)
		{
			OutEntryT = 0.0f;
			return true;
		}
		return false;
	}

	FVector P1, P2;
	FMath::SegmentDistToSegmentSafe(A, B, C, D, P1, P2);
	if (FVector::DistSquared(P1, P2) > R * R)
	{
		return false;
	}

	if (FMath::PointDistToSegment(A, C, D) <= R)
	{
		OutEntryT = 0.0f;
		return true;
	}

	const FVector AB = B - A;
	const float LenSq = AB.SizeSquared();
	float TC = FMath::Clamp(FVector::DotProduct(P1 - A, AB) / LenSq, 0.0f, 1.0f);
	if (FMath::PointDistToSegment(FMath::Lerp(A, B, TC), C, D) > R)
	{
		// 数值边角兜底: 最近点参数理论上必在胶囊内; 若不成立则按端点/最近点重扫
		if (FMath::PointDistToSegment(B, C, D) <= R) { TC = 1.0f; }
		else { return false; }
	}

	float Lo = 0.0f;
	float Hi = TC;
	for (int32 Iter = 0; Iter < 16; ++Iter)
	{
		const float Mid = (Lo + Hi) * 0.5f;
		if (FMath::PointDistToSegment(FMath::Lerp(A, B, Mid), C, D) <= R)
		{
			Hi = Mid;
		}
		else
		{
			Lo = Mid;
		}
	}
	OutEntryT = Hi;
	return true;
}
