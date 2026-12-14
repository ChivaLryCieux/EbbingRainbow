// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once
#include "Legacy/WFC/Temple/TemplePlan.h"

namespace ER::Temple
{
	// Scenery only. No collision, route sockets or contribution to the arena bounds.
	struct FVista
	{
		TArray<FTransform> Limestone, Ink, Spectrum, Suspended;
		FRotator SunAngle;
		FLinearColor SunColor;
		float SunIntensity = 0;
		float Dispersion = 0;
		FVista(int32 Seed, ELayout Layout);
	};
}
