// Copyright Epic Games, Inc. All Rights Reserved.

#include "DroneSystem/RecycleTypes.h"

namespace ERecycleJunkCatalog
{
	static const FRecycleJunkTypeInfo GInfos[] =
	{
		{ ERecycleJunkType::ScrapTin,       TEXT("废旧金属罐"),   12,  TEXT("/Game/Fishermans_Cabin/Meshes/Metal_Tins/SM_Tin_01_Base.SM_Tin_01_Base"),             1.35f, 38.0f, 0.3f, 0.5f,  1.5f, 0.15f, 360.0f },
		{ ERecycleJunkType::CardboardBox,   TEXT("受潮纸箱"),     10,  TEXT("/Game/Fishermans_Cabin/Meshes/Cardboard_Boxes/SM_Cardboard_Boxes_03.SM_Cardboard_Boxes_03"), 1.00f, 55.0f, 0.8f, 0.2f,  3.0f, 0.45f, 280.0f },
		{ ERecycleJunkType::Barrel,         TEXT("密封废料桶"),   24,  TEXT("/Game/Fishermans_Cabin/Meshes/Barrel/SM_Barrel_01.SM_Barrel_01"),                     0.85f, 62.0f, 1.5f, 1.0f, 20.0f, 0.25f, 320.0f },
		{ ERecycleJunkType::FishingGear,    TEXT("旧渔具组件"),   18,  TEXT("/Game/Fishermans_Cabin/Meshes/Fishing_Gear_01/SM_Fishing_Gear_01.SM_Fishing_Gear_01"), 1.00f, 58.0f, 0.6f, 0.4f,  4.0f, 0.35f, 300.0f },
		{ ERecycleJunkType::MachinePart,    TEXT("损坏机械件"),   35,  TEXT("/Game/Fishermans_Cabin/Meshes/Deskfan/SM_Deskfan_01.SM_Deskfan_01"),                  0.90f, 55.0f, 0.3f, 1.5f, 12.0f, 0.55f, 260.0f },
		{ ERecycleJunkType::ClockworkRelic, TEXT("齿轮遗珍"),     80,  TEXT("/Game/Fishermans_Cabin/Meshes/Clock/SM_Clock_01.SM_Clock_01"),                        0.80f, 48.0f, 0.5f, 2.0f,  6.5f, 0.85f, 210.0f },
		{ ERecycleJunkType::DroneCore,      TEXT("无人机核心"),  120,  TEXT("/Game/AdvancedCompanionDroneSystem/Mesh/Drone/Legacy/SM_LegacySkillGun.SM_LegacySkillGun"), 0.90f, 42.0f, 1.0f, 4.0f,  9.0f, 0.90f, 200.0f },
	};

	const FRecycleJunkTypeInfo& GetInfo(ERecycleJunkType Type)
	{
		for (const FRecycleJunkTypeInfo& Info : GInfos)
		{
			if (Info.Type == Type) { return Info; }
		}
		return GInfos[0];
	}

	TArray<ERecycleJunkType> GetAllTypes()
	{
		TArray<ERecycleJunkType> Out;
		for (const FRecycleJunkTypeInfo& Info : GInfos)
		{
			Out.Add(Info.Type);
		}
		return Out;
	}

	int32 GetTotalValue(const TMap<ERecycleJunkType, int32>& Counts)
	{
		int32 Sum = 0;
		for (const TPair<ERecycleJunkType, int32>& Pair : Counts)
		{
			Sum += GetInfo(Pair.Key).BaseValue * Pair.Value;
		}
		return Sum;
	}
}
