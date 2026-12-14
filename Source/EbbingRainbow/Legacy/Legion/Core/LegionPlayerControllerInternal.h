// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Engine/World.h"
#include "Legacy/Legion/Core/LegionGameMode.h"

namespace ERLegionControllerInternal
{
	inline ALegionGameMode* GetLegionGM(const UWorld* World)
	{
		return World ? Cast<ALegionGameMode>(World->GetAuthGameMode()) : nullptr;
	}
}
