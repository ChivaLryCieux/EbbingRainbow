// Copyright Epic Games, Inc. All Rights Reserved.

#include "DroneSystem/RecycleTypes.h"

namespace
{
	constexpr uint8 MakeRegionMask(const ERecycleJunkRegion Region)
	{
		return static_cast<uint8>(1u << static_cast<uint8>(Region));
	}
}

namespace ERecycleJunkCatalog
{
	// Day 1 物资唯一真相源：3 废料 + 4 工业 + 4 禁区精密 + 3 异象圣物。
	// 新增条目即可获得散布、估值、吊运、库存转化和声光能力，无需在玩法层补 switch。
	static const FRecycleJunkTypeInfo GInfos[] =
	{
		{
			.Type = ERecycleJunkType::ScrapTin, .DisplayName = TEXT("废旧金属罐"), .BaseValue = 22,
			.MeshPath = TEXT("/Game/Fishermans_Cabin/Meshes/Metal_Tins/SM_Tin_01_Base.SM_Tin_01_Base"),
			.MeshScale = 1.35f, .PickupRadius = 38.0f, .OxygenDays = 0.2f, .PowerDays = 0.5f,
			.MassKg = 1.5f, .Fragility = 0.15f, .ImpactThresholdSpeed = 360.0f,
			.Tier = ERecycleJunkTier::T1Scrap,
			.RegionMask = static_cast<uint8>(MakeRegionMask(ERecycleJunkRegion::Outskirts) | MakeRegionMask(ERecycleJunkRegion::IndustrialReach)),
			.NaturalSpawnWeight = 1.25f,
		},
		{
			.Type = ERecycleJunkType::CardboardBox, .DisplayName = TEXT("受潮物资箱"), .BaseValue = 15,
			.MeshPath = TEXT("/Game/Fishermans_Cabin/Meshes/Cardboard_Boxes/SM_Cardboard_Boxes_03.SM_Cardboard_Boxes_03"),
			.MeshScale = 1.0f, .PickupRadius = 55.0f, .OxygenDays = 0.8f, .PowerDays = 0.2f,
			.MassKg = 3.0f, .Fragility = 0.45f, .ImpactThresholdSpeed = 280.0f,
			.Tier = ERecycleJunkTier::T1Scrap,
			.RegionMask = static_cast<uint8>(MakeRegionMask(ERecycleJunkRegion::Outskirts) | MakeRegionMask(ERecycleJunkRegion::IndustrialReach)),
			.NaturalSpawnWeight = 1.20f,
		},
		{
			.Type = ERecycleJunkType::FishingGear, .DisplayName = TEXT("旧渔具组件"), .BaseValue = 28,
			.MeshPath = TEXT("/Game/Fishermans_Cabin/Meshes/Fishing_Gear_01/SM_Fishing_Gear_01.SM_Fishing_Gear_01"),
			.MeshScale = 1.0f, .PickupRadius = 58.0f, .OxygenDays = 0.6f, .PowerDays = 0.4f,
			.MassKg = 4.0f, .Fragility = 0.35f, .ImpactThresholdSpeed = 300.0f,
			.Tier = ERecycleJunkTier::T1Scrap,
			.RegionMask = static_cast<uint8>(MakeRegionMask(ERecycleJunkRegion::Outskirts) | MakeRegionMask(ERecycleJunkRegion::IndustrialReach)),
			.NaturalSpawnWeight = 0.85f,
		},
		{
			.Type = ERecycleJunkType::Barrel, .DisplayName = TEXT("密封化工桶"), .BaseValue = 45,
			.MeshPath = TEXT("/Game/Fishermans_Cabin/Meshes/Barrel/SM_Barrel_01.SM_Barrel_01"),
			.MeshScale = 0.85f, .PickupRadius = 62.0f, .OxygenDays = 1.5f, .PowerDays = 1.0f,
			.MassKg = 28.0f, .Fragility = 0.25f, .ImpactThresholdSpeed = 320.0f,
			.Tier = ERecycleJunkTier::T2Industrial, .NaturalSpawnWeight = 1.25f,
			.GlowColor = FLinearColor(0.18f, 0.68f, 0.32f, 1.0f), .GlowStrength = 0.8f, .GlowScale = 0.65f,
		},
		{
			// 保留旧存档中的 MachinePart=4，名称与模型升级为工业散热器。
			.Type = ERecycleJunkType::MachinePart, .DisplayName = TEXT("受损散热器"), .BaseValue = 55,
			.MeshPath = TEXT("/Game/WFCKit/Meshes/Props/SM_prop_pipes.SM_prop_pipes"),
			.MeshScale = 0.90f, .PickupRadius = 55.0f, .OxygenDays = 0.3f, .PowerDays = 1.5f,
			.MassKg = 18.0f, .Fragility = 0.55f, .ImpactThresholdSpeed = 260.0f,
			.Tier = ERecycleJunkTier::T2Industrial, .NaturalSpawnWeight = 1.10f,
		},
		{
			.Type = ERecycleJunkType::IndustrialBattery, .DisplayName = TEXT("工业蓄电池"), .BaseValue = 85,
			.MeshPath = TEXT("/Game/WFCKit/Meshes/Props/SM_prop_crate.SM_prop_crate"),
			.MaterialPath = TEXT("/Game/WFCKit/Materials/MI_WFC_Dark.MI_WFC_Dark"),
			.MeshScale = 0.45f, .PickupRadius = 70.0f, .OxygenDays = 0.0f, .PowerDays = 6.0f,
			.MassKg = 72.0f, .Fragility = 0.60f, .ImpactThresholdSpeed = 175.0f,
			.Tier = ERecycleJunkTier::T2Industrial, .NaturalSpawnWeight = 0.65f,
			.Traits = ERecycleJunkTrait::ExtremelyHeavy | ERecycleJunkTrait::LowFrequencyRadiation,
			.DamagedValueFloor = 0.15f,
			.GlowColor = FLinearColor(0.16f, 0.70f, 0.48f, 1.0f), .GlowStrength = 1.2f,
			.RadiationVolume = 0.025f, .RadiationPitch = 0.55f,
		},
		{
			.Type = ERecycleJunkType::TurretServo, .DisplayName = TEXT("失效炮台伺服"), .BaseValue = 75,
			.MeshPath = TEXT("/Game/SciFiturretasset/Meshes/SM_scifiturret.SM_scifiturret"),
			.MeshScale = 0.25f, .PickupRadius = 75.0f, .OxygenDays = 0.2f, .PowerDays = 2.5f,
			.MassKg = 46.0f, .Fragility = 0.65f, .ImpactThresholdSpeed = 185.0f,
			.Tier = ERecycleJunkTier::T2Industrial, .NaturalSpawnWeight = 0.70f,
			.DamagedValueFloor = 0.15f,
		},
		{
			.Type = ERecycleJunkType::ClockworkRelic, .DisplayName = TEXT("精密齿轮遗珍"), .BaseValue = 120,
			.MeshPath = TEXT("/Game/Fishermans_Cabin/Meshes/Clock/SM_Clock_01.SM_Clock_01"),
			.MeshScale = 0.80f, .PickupRadius = 48.0f, .OxygenDays = 0.5f, .PowerDays = 2.0f,
			.MassKg = 8.0f, .Fragility = 0.85f, .ImpactThresholdSpeed = 170.0f,
			.Tier = ERecycleJunkTier::T3Precision,
			.RegionMask = static_cast<uint8>(MakeRegionMask(ERecycleJunkRegion::IndustrialReach) | MakeRegionMask(ERecycleJunkRegion::ForbiddenGround)),
			.NaturalSpawnWeight = 1.10f,
			.Traits = ERecycleJunkTrait::ExtremelyFragile | ERecycleJunkTrait::LowFrequencyRadiation,
			.DamagedValueFloor = 0.12f, .DamageValueExponent = 0.85f,
			.GlowColor = FLinearColor(0.80f, 0.52f, 0.12f, 1.0f), .GlowStrength = 1.6f, .GlowScale = 0.75f,
			.RadiationVolume = 0.025f, .RadiationPitch = 0.72f,
		},
		{
			.Type = ERecycleJunkType::DroneCore, .DisplayName = TEXT("军用无人机核心"), .BaseValue = 180,
			.MeshPath = TEXT("/Game/AdvancedCompanionDroneSystem/Mesh/Drone/Legacy/SM_LegacySkillGun.SM_LegacySkillGun"),
			.MeshScale = 0.90f, .PickupRadius = 42.0f, .OxygenDays = 1.0f, .PowerDays = 4.0f,
			.MassKg = 12.0f, .Fragility = 0.90f, .ImpactThresholdSpeed = 160.0f,
			.Tier = ERecycleJunkTier::T3Precision,
			.RegionMask = static_cast<uint8>(MakeRegionMask(ERecycleJunkRegion::IndustrialReach) | MakeRegionMask(ERecycleJunkRegion::ForbiddenGround)),
			.NaturalSpawnWeight = 0.85f,
			.Traits = ERecycleJunkTrait::ExtremelyFragile | ERecycleJunkTrait::LowFrequencyRadiation,
			.DamagedValueFloor = 0.10f, .DamageValueExponent = 0.80f,
			.GlowColor = FLinearColor(0.12f, 0.42f, 0.92f, 1.0f), .GlowStrength = 1.9f,
			.RadiationVolume = 0.045f, .RadiationPitch = 0.58f,
		},
		{
			.Type = ERecycleJunkType::EncryptedBlackBox, .DisplayName = TEXT("加密黑匣子"), .BaseValue = 240,
			.MeshPath = TEXT("/Game/LevelPrototyping/Meshes/SM_ChamferCube.SM_ChamferCube"),
			.MaterialPath = TEXT("/Game/WFCKit/Materials/MI_WFC_Dark.MI_WFC_Dark"),
			.MeshScale = 0.48f, .MeshProportion = FVector(1.10f, 0.72f, 0.38f),
			.PickupRadius = 40.0f, .OxygenDays = 0.2f, .PowerDays = 3.0f,
			.MassKg = 32.0f, .Fragility = 0.95f, .ImpactThresholdSpeed = 125.0f,
			.Tier = ERecycleJunkTier::T3Precision,
			.RegionMask = static_cast<uint8>(MakeRegionMask(ERecycleJunkRegion::IndustrialReach) | MakeRegionMask(ERecycleJunkRegion::ForbiddenGround)),
			.NaturalSpawnWeight = 0.65f,
			.Traits = ERecycleJunkTrait::ExtremelyFragile | ERecycleJunkTrait::LowFrequencyRadiation,
			.DamagedValueFloor = 0.08f, .DamageValueExponent = 0.75f,
			.GlowColor = FLinearColor(0.16f, 0.72f, 0.60f, 1.0f), .GlowStrength = 2.0f,
			.RadiationVolume = 0.050f, .RadiationPitch = 0.48f,
		},
		{
			.Type = ERecycleJunkType::OpticalPrismPod, .DisplayName = TEXT("光学棱镜舱"), .BaseValue = 210,
			.MeshPath = TEXT("/Game/FBX_Export/SM_Deco_Pyramid_Tetrahedron_01.SM_Deco_Pyramid_Tetrahedron_01"),
			.MaterialPath = TEXT("/Game/Voxel/Materials/M_Voxel_Glass.M_Voxel_Glass"),
			.MeshScale = 0.12f, .MeshProportion = FVector(1.0f, 1.0f, 1.15f),
			.PickupRadius = 65.0f, .OxygenDays = 0.2f, .PowerDays = 3.5f,
			.MassKg = 24.0f, .Fragility = 1.0f, .ImpactThresholdSpeed = 95.0f,
			.Tier = ERecycleJunkTier::T3Precision,
			.RegionMask = static_cast<uint8>(MakeRegionMask(ERecycleJunkRegion::IndustrialReach) | MakeRegionMask(ERecycleJunkRegion::ForbiddenGround)),
			.NaturalSpawnWeight = 0.60f,
			.Traits = ERecycleJunkTrait::ExtremelyFragile | ERecycleJunkTrait::LowFrequencyRadiation,
			.DamagedValueFloor = 0.06f, .DamageValueExponent = 0.70f,
			.GlowColor = FLinearColor(0.34f, 0.68f, 0.92f, 1.0f), .GlowStrength = 2.2f,
			.RadiationVolume = 0.055f, .RadiationPitch = 0.62f,
		},
		{
			.Type = ERecycleJunkType::IrisObeliskFragment, .DisplayName = TEXT("虹膜校准石碑残片"), .BaseValue = 380,
			.MeshPath = TEXT("/Game/FBX_Export/SM_Column_Quarter_01.SM_Column_Quarter_01"),
			.MaterialPath = TEXT("/Game/WFCKit/Materials/MI_WFC_Dark.MI_WFC_Dark"),
			.MeshScale = 0.12f, .MeshProportion = FVector(0.90f, 0.90f, 1.20f),
			.PickupRadius = 85.0f, .OxygenDays = 1.5f, .PowerDays = 5.0f,
			.MassKg = 118.0f, .Fragility = 0.75f, .ImpactThresholdSpeed = 110.0f,
			.Tier = ERecycleJunkTier::T4Anomaly, .RegionMask = MakeRegionMask(ERecycleJunkRegion::ForbiddenGround),
			.NaturalSpawnWeight = 1.0f,
			.Traits = ERecycleJunkTrait::ExtremelyHeavy | ERecycleJunkTrait::LowFrequencyRadiation | ERecycleJunkTrait::Anomaly,
			.DamagedValueFloor = 0.15f, .DamageValueExponent = 0.90f,
			.GlowColor = FLinearColor(0.10f, 0.66f, 0.74f, 1.0f), .GlowStrength = 3.4f, .GlowScale = 1.55f,
			.RadiationVolume = 0.075f, .RadiationPitch = 0.42f,
		},
		{
			.Type = ERecycleJunkType::StasisRefractionCore, .DisplayName = TEXT("凝滞折射核心"), .BaseValue = 520,
			.MeshPath = TEXT("/Game/LevelPrototyping/Interactable/JumpPad/Assets/Meshes/SM_CircularBand.SM_CircularBand"),
			.MaterialPath = TEXT("/Game/WFCKit/Materials/MI_WFC_Dark.MI_WFC_Dark"),
			.MeshScale = 0.32f, .MeshProportion = FVector(1.0f, 1.0f, 1.10f),
			.PickupRadius = 55.0f, .OxygenDays = 0.5f, .PowerDays = 8.0f,
			.MassKg = 38.0f, .Fragility = 1.0f, .ImpactThresholdSpeed = 85.0f,
			.Tier = ERecycleJunkTier::T4Anomaly, .RegionMask = MakeRegionMask(ERecycleJunkRegion::ForbiddenGround),
			.NaturalSpawnWeight = 0.70f,
			.Traits = ERecycleJunkTrait::ExtremelyFragile | ERecycleJunkTrait::LowFrequencyRadiation | ERecycleJunkTrait::Anomaly,
			.DamagedValueFloor = 0.04f, .DamageValueExponent = 0.65f,
			.GlowColor = FLinearColor(0.14f, 0.76f, 0.84f, 1.0f), .GlowStrength = 4.0f, .GlowScale = 1.15f,
			.RadiationVolume = 0.090f, .RadiationPitch = 0.38f,
		},
		{
			.Type = ERecycleJunkType::UnknownWarpSample, .DisplayName = TEXT("未知折跃样本"), .BaseValue = 600,
			.MeshPath = TEXT("/Game/LevelPrototyping/Interactable/JumpPad/Assets/Meshes/SM_CircularGlow.SM_CircularGlow"),
			.MaterialPath = TEXT("/Game/WFCKit/Materials/MI_WFC_Dark.MI_WFC_Dark"),
			.MeshScale = 0.50f, .MeshProportion = FVector(0.65f, 0.65f, 1.30f),
			.PickupRadius = 70.0f, .OxygenDays = 2.0f, .PowerDays = 6.0f,
			.MassKg = 88.0f, .Fragility = 1.0f, .ImpactThresholdSpeed = 90.0f,
			.Tier = ERecycleJunkTier::T4Anomaly, .RegionMask = MakeRegionMask(ERecycleJunkRegion::ForbiddenGround),
			.NaturalSpawnWeight = 0.45f,
			.Traits = ERecycleJunkTrait::ExtremelyHeavy | ERecycleJunkTrait::ExtremelyFragile | ERecycleJunkTrait::LowFrequencyRadiation | ERecycleJunkTrait::Anomaly,
			.DamagedValueFloor = 0.03f, .DamageValueExponent = 0.60f,
			.GlowColor = FLinearColor(0.12f, 0.72f, 0.82f, 1.0f), .GlowStrength = 4.2f, .GlowScale = 1.35f,
			.RadiationVolume = 0.10f, .RadiationPitch = 0.35f,
		},
	};

	const FRecycleJunkTypeInfo& GetInfo(const ERecycleJunkType Type)
	{
		for (const FRecycleJunkTypeInfo& Info : GInfos)
		{
			if (Info.Type == Type) { return Info; }
		}
		return GInfos[0];
	}

	bool IsValidType(const ERecycleJunkType Type)
	{
		// 表格按业务梯队排序，不等于枚举数值顺序；序列化 ID 由显式枚举值固定。
		for (const FRecycleJunkTypeInfo& Info : GInfos)
		{
			if (Info.Type == Type) { return true; }
		}
		return false;
	}

	TArray<ERecycleJunkType> GetAllTypes()
	{
		TArray<ERecycleJunkType> Out;
		Out.Reserve(ExpectedTypeCount);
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

	ERecycleJunkRegion GetRegion(const float Distance01)
	{
		if (Distance01 < 0.35f) { return ERecycleJunkRegion::Outskirts; }
		if (Distance01 < 0.68f) { return ERecycleJunkRegion::IndustrialReach; }
		return ERecycleJunkRegion::ForbiddenGround;
	}
}

float FRecycleJunkTypeInfo::GetSpawnWeight(const float Distance01) const
{
	const uint8 RequiredRegion = MakeRegionMask(ERecycleJunkCatalog::GetRegion(Distance01));
	if ((RegionMask & RequiredRegion) == 0 || NaturalSpawnWeight <= 0.0f) { return 0.0f; }

	// 外圈向禁区的梯队曲线。实际条目权重只负责同梯队内差异。
	const float* TierWeights = nullptr;
	if (Distance01 < 0.35f)
	{
		static constexpr float Weights[] = { 0.66f, 0.25f, 0.09f, 0.00f };
		TierWeights = Weights;
	}
	else if (Distance01 < 0.68f)
	{
		static constexpr float Weights[] = { 0.18f, 0.45f, 0.31f, 0.06f };
		TierWeights = Weights;
	}
	else
	{
		static constexpr float Weights[] = { 0.04f, 0.23f, 0.47f, 0.26f };
		TierWeights = Weights;
	}
	return TierWeights[static_cast<uint8>(Tier)] * NaturalSpawnWeight;
}

int32 FRecycleJunkTypeInfo::GetValueAtIntegrity(const float Integrity, const bool bShattered) const
{
	const float SafeIntegrity = FMath::Clamp(Integrity, 0.0f, 1.0f);
	const float Floor = bShattered ? 0.10f : FMath::Clamp(DamagedValueFloor, 0.0f, 1.0f);
	const float Curve = FMath::Pow(SafeIntegrity, FMath::Max(0.05f, DamageValueExponent));
	return FMath::Max(1, FMath::RoundToInt(BaseValue * FMath::Lerp(Floor, 1.0f, Curve)));
}

namespace ERecycleJunkCatalog
{
	ERecycleJunkType PickNaturalType(FRandomStream& Rng, const float Distance01)
	{
		float TotalWeight = 0.0f;
		for (const FRecycleJunkTypeInfo& Info : GInfos)
		{
			TotalWeight += Info.GetSpawnWeight(Distance01);
		}
		if (TotalWeight <= 0.0f) { return ERecycleJunkType::ScrapTin; }

		float Roll = Rng.FRandRange(0.0f, TotalWeight);
		for (const FRecycleJunkTypeInfo& Info : GInfos)
		{
			Roll -= Info.GetSpawnWeight(Distance01);
			if (Roll <= 0.0f) { return Info.Type; }
		}
		return GInfos[0].Type;
	}

	const TCHAR* GetTierShortLabel(const ERecycleJunkTier Tier)
	{
		switch (Tier)
		{
		case ERecycleJunkTier::T1Scrap:      return TEXT("T1");
		case ERecycleJunkTier::T2Industrial: return TEXT("T2");
		case ERecycleJunkTier::T3Precision:  return TEXT("T3");
		case ERecycleJunkTier::T4Anomaly:    return TEXT("T4");
		default:                             return TEXT("??");
		}
	}

	bool ValidateCatalog(FString& OutError)
	{
		constexpr int32 ExpectedTierCounts[] = { 3, 4, 4, 3 };
		int32 TierCounts[] = { 0, 0, 0, 0 };
		TSet<ERecycleJunkType> UniqueTypes;
		int32 MinValue = MAX_int32;
		int32 MaxValue = 0;

		for (const FRecycleJunkTypeInfo& Info : GInfos)
		{
			if (UniqueTypes.Contains(Info.Type)) { OutError = TEXT("duplicate type"); return false; }
			UniqueTypes.Add(Info.Type);
			++TierCounts[static_cast<uint8>(Info.Tier)];
			MinValue = FMath::Min(MinValue, Info.BaseValue);
			MaxValue = FMath::Max(MaxValue, Info.BaseValue);
			if (Info.DisplayName.IsEmpty() || Info.MeshPath.IsEmpty() || Info.PickupRadius <= 0.0f || Info.MassKg <= 0.0f)
			{
				OutError = FString::Printf(TEXT("invalid common fields for %d"), static_cast<int32>(Info.Type));
				return false;
			}
			if (Info.GetValueAtIntegrity(1.0f, false) != Info.BaseValue || Info.GetValueAtIntegrity(0.0f, true) <= 0)
			{
				OutError = FString::Printf(TEXT("invalid value curve for %d"), static_cast<int32>(Info.Type));
				return false;
			}
			float RegionWeightSum = 0.0f;
			for (const float Distance : { 0.15f, 0.52f, 0.92f })
			{
				RegionWeightSum += Info.GetSpawnWeight(Distance);
			}
			if (RegionWeightSum <= 0.0f)
			{
				OutError = FString::Printf(TEXT("no legal spawn region for %d"), static_cast<int32>(Info.Type));
				return false;
			}
		}

		if (UniqueTypes.Num() != ExpectedTypeCount || MinValue != 15 || MaxValue != 600)
		{
			OutError = FString::Printf(TEXT("catalog count/value range mismatch: types=%d min=%d max=%d"), UniqueTypes.Num(), MinValue, MaxValue);
			return false;
		}
		// 表格按业务梯队排序，不等于枚举数值顺序；这里逐个稳定序列化 ID 反查，防止重排或漏配。
		for (int32 Index = 0; Index < ExpectedTypeCount; ++Index)
		{
			const ERecycleJunkType Candidate = static_cast<ERecycleJunkType>(Index);
			if (!IsValidType(Candidate) || static_cast<int32>(GetInfo(Candidate).Type) != Index)
			{
				OutError = FString::Printf(TEXT("catalog does not cover stable serialization ID %d"), Index);
				return false;
			}
		}
		for (int32 Index = 0; Index < 4; ++Index)
		{
			if (TierCounts[Index] != ExpectedTierCounts[Index])
			{
				OutError = FString::Printf(TEXT("tier %d count=%d expected=%d"), Index + 1, TierCounts[Index], ExpectedTierCounts[Index]);
				return false;
			}
		}
		return true;
	}
}
