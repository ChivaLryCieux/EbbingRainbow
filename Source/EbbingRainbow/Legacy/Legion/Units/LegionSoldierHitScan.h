// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

namespace LegionHitScan
{
	inline constexpr float CapsuleRadius = 40.0f;
	inline constexpr float AxisLo = 15.0f;
	inline constexpr float AxisHi = 165.0f;

	/** 精确线段-vs-竖直士兵胶囊测试; 命中时 OutEntryT 为线段参数 [0,1] 的最早进入点 */
	EBBINGRAINBOW_API bool SegmentVsSoldierCapsule(const FVector& A, const FVector& B, const FVector& Feet, float& OutEntryT);
}
