#pragma once

#include "CoreMinimal.h"
#include "Containers/ArrayView.h"
#include "Engine/Texture2D.h"
#include "HAL/PlatformTime.h"
#include "Math/RandomStream.h"

namespace ER::Sanctum::Murals
{
	inline TArrayView<const TCHAR* const> GetAssetPaths()
	{
		static const TCHAR* const Paths[] = {
			TEXT("/Game/UI/Textures/T_UI_SanctumDispatchPortrait.T_UI_SanctumDispatchPortrait"),
			TEXT("/Game/Sanctum/Art/Murals/T_SanctumMural_01.T_SanctumMural_01"),
			TEXT("/Game/Sanctum/Art/Murals/T_SanctumMural_02.T_SanctumMural_02"),
			TEXT("/Game/Sanctum/Art/Murals/T_SanctumMural_03.T_SanctumMural_03"),
			TEXT("/Game/Sanctum/Art/Murals/T_SanctumMural_04.T_SanctumMural_04"),
		};
		return MakeArrayView(Paths);
	}

	inline const TCHAR* PickPathForSeed(int32 Seed)
	{
		const TArrayView<const TCHAR* const> Paths = GetAssetPaths();
		FRandomStream Rng(Seed ^ 0x5A1C70B3);
		return Paths[Rng.RandRange(0, Paths.Num() - 1)];
	}

	inline const TCHAR* PickRandomPath()
	{
		const TArrayView<const TCHAR* const> Paths = GetAssetPaths();
		static uint32 Sequence = 0;
		const uint32 Mixed = uint32(FPlatformTime::Cycles64() & 0xFFFFFFFFu) ^ (++Sequence * 0x9E3779B9u);
		FRandomStream Rng(static_cast<int32>(Mixed & 0x7FFFFFFFu));
		return Paths[Rng.RandRange(0, Paths.Num() - 1)];
	}

	inline UTexture2D* LoadMural(const TCHAR* AssetPath)
	{
		if (AssetPath && *AssetPath)
		{
			if (UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, AssetPath))
			{
				return Tex;
			}
		}
		const TArrayView<const TCHAR* const> Paths = GetAssetPaths();
		return Paths.Num() > 0 ? LoadObject<UTexture2D>(nullptr, Paths[0]) : nullptr;
	}
}
