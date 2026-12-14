// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/DroneSystem/RecycleUpgradeTypes.h"

namespace ERecycleUpgradeCatalog
{
	static const TArray<FRecycleUpgradeDef>& GetDefs()
	{
		static const TArray<FRecycleUpgradeDef> Defs = []()
		{
			TArray<FRecycleUpgradeDef> Out;
			Out.Reserve(ExpectedUpgradeCount);

			{
				FRecycleUpgradeDef D;
				D.Id = ERecycleUpgradeId::TacticalFlashlight;
				D.Tree = ERecycleUpgradeTree::SoloNightGear;
				D.Currency = ERecycleCurrencyTrack::CompanyCoins;
				D.DisplayName = TEXT("战术手电改装");
				D.Summary = TEXT("解锁远射聚光与暗红潜行微光档位");
				D.MaxLevel = 2;
				D.LevelCosts = { 180, 420 };
				D.LevelDescriptions = {
					TEXT("标配冷白光源（照明 48 米）"),
					TEXT("新增远射聚光档（照明 82 米）"),
					TEXT("新增暗红潜行微光档（不暴露位置）")
				};
				Out.Add(MoveTemp(D));
			}
			{
				FRecycleUpgradeDef D;
				D.Id = ERecycleUpgradeId::StealthSuit;
				D.Tree = ERecycleUpgradeTree::SoloNightGear;
				D.Currency = ERecycleCurrencyTrack::CompanyCoins;
				D.DisplayName = TEXT("寒夜潜行服");
				D.Summary = TEXT("提高蹲伏移速、抗激光护甲与声纹降噪");
				D.MaxLevel = 3;
				D.LevelCosts = { 220, 460, 780 };
				D.LevelDescriptions = {
					TEXT("蹲伏移速 310，无护甲减伤"),
					TEXT("蹲伏移速 355，护甲减伤 12%，降噪 12%"),
					TEXT("蹲伏移速 400，护甲减伤 24%，降噪 24%"),
					TEXT("蹲伏移速 440，护甲减伤 35%，降噪 35%")
				};
				Out.Add(MoveTemp(D));
			}
			{
				FRecycleUpgradeDef D;
				D.Id = ERecycleUpgradeId::SonicDecoy;
				D.Tree = ERecycleUpgradeTree::SoloNightGear;
				D.Currency = ERecycleCurrencyTrack::PrivateFunds;
				D.DisplayName = TEXT("便携声波诱饵");
				D.Summary = TEXT("解锁并扩容投掷式声波诱饵（吸引敌方探照灯）");
				D.MaxLevel = 2;
				D.LevelCosts = { 450, 900 };
				D.LevelDescriptions = {
					TEXT("尚未解锁声波诱饵"),
					TEXT("每局携带 1 枚，诱骗敌机 10 秒（半径 45 米）"),
					TEXT("每局携带 2 枚，诱骗敌机 12 秒（半径 55 米）")
				};
				Out.Add(MoveTemp(D));
			}
			{
				FRecycleUpgradeDef D;
				D.Id = ERecycleUpgradeId::DroneFleetCap;
				D.Tree = ERecycleUpgradeTree::DroneFleetWinch;
				D.Currency = ERecycleCurrencyTrack::CompanyCoins;
				D.DisplayName = TEXT("编队扩容");
				D.Summary = TEXT("提升单局出勤回收无人机上限（短缺时受限）");
				D.MaxLevel = 3;
				D.LevelCosts = { 260, 560, 980 };
				D.LevelDescriptions = {
					TEXT("出勤上限 2 架回收无人机"),
					TEXT("出勤上限 3 架回收无人机"),
					TEXT("出勤上限 4 架回收无人机"),
					TEXT("出勤上限 5 架回收无人机")
				};
				Out.Add(MoveTemp(D));
			}
			{
				FRecycleUpgradeDef D;
				D.Id = ERecycleUpgradeId::GyroWinch;
				D.Tree = ERecycleUpgradeTree::DroneFleetWinch;
				D.Currency = ERecycleCurrencyTrack::CompanyCoins;
				D.DisplayName = TEXT("陀螺稳定绞盘");
				D.Summary = TEXT("削弱横风扰动、增强阻尼并提升易碎件抗摔阈值");
				D.MaxLevel = 3;
				D.LevelCosts = { 240, 520, 880 };
				D.LevelDescriptions = {
					TEXT("无稳定阻尼，标准抗摔阈值"),
					TEXT("风扰降至 75%，撞击阈值提升 18%，碎损降至 85%"),
					TEXT("风扰降至 50%，撞击阈值提升 38%，碎损降至 70%"),
					TEXT("风扰降至 28%，撞击阈值提升 60%，碎损降至 55%")
				};
				Out.Add(MoveTemp(D));
			}
			{
				FRecycleUpgradeDef D;
				D.Id = ERecycleUpgradeId::SilentRotors;
				D.Tree = ERecycleUpgradeTree::DroneFleetWinch;
				D.Currency = ERecycleCurrencyTrack::PrivateFunds;
				D.DisplayName = TEXT("黑市消音旋翼");
				D.Summary = TEXT("大幅缩减敌方拦截机对运货无人机的索敌半径");
				D.MaxLevel = 2;
				D.LevelCosts = { 500, 1050 };
				D.LevelDescriptions = {
					TEXT("标准旋翼声纹（100% 索敌半径）"),
					TEXT("低噪桨叶（运货索敌半径降至 74%）"),
					TEXT("黑市无刷消音（运货索敌半径降至 52%）")
				};
				Out.Add(MoveTemp(D));
			}
			{
				FRecycleUpgradeDef D;
				D.Id = ERecycleUpgradeId::NarrowBeamScan;
				D.Tree = ERecycleUpgradeTree::PulseScan;
				D.Currency = ERecycleCurrencyTrack::CompanyCoins;
				D.DisplayName = TEXT("静默窄波束测向");
				D.Summary = TEXT("缩短扫描冷却、扩大探测范围并大幅缩小惊敌半径");
				D.MaxLevel = 3;
				D.LevelCosts = { 200, 440, 760 };
				D.LevelDescriptions = {
					TEXT("冷却 10 秒，探测 85 米，惊敌 75 米"),
					TEXT("冷却 8.5 秒，探测 92 米，惊敌 60 米"),
					TEXT("冷却 7.2 秒，探测 100 米，惊敌 45 米"),
					TEXT("冷却 6.0 秒，探测 110 米，惊敌 30 米")
				};
				Out.Add(MoveTemp(D));
			}
			{
				FRecycleUpgradeDef D;
				D.Id = ERecycleUpgradeId::HallEfficiency;
				D.Tree = ERecycleUpgradeTree::FinanceOps;
				D.Currency = ERecycleCurrencyTrack::CompanyCoins;
				D.DisplayName = TEXT("大厅加工机增效");
				D.Summary = TEXT("提高制氧仪与发电机对回收物资的转化天数倍率");
				D.MaxLevel = 3;
				D.LevelCosts = { 180, 400, 720 };
				D.LevelDescriptions = {
					TEXT("基础加工效率 1.0 倍"),
					TEXT("高压催化效率 1.25 倍"),
					TEXT("闭环精炼效率 1.50 倍"),
					TEXT("超频谐振效率 1.80 倍")
				};
				Out.Add(MoveTemp(D));
			}
			{
				FRecycleUpgradeDef D;
				D.Id = ERecycleUpgradeId::HighLeverage;
				D.Tree = ERecycleUpgradeTree::FinanceOps;
				D.Currency = ERecycleCurrencyTrack::PrivateFunds;
				D.DisplayName = TEXT("高倍信用仓位");
				D.Summary = TEXT("提升私房钱单笔开仓本金上限与融资融券杠杆倍率");
				D.MaxLevel = 2;
				D.LevelCosts = { 600, 1300 };
				D.LevelDescriptions = {
					TEXT("单笔本金上限 500，杠杆 2.0 倍"),
					TEXT("单笔本金上限 900，杠杆 2.75 倍"),
					TEXT("单笔本金上限 1500，杠杆 3.5 倍")
				};
				Out.Add(MoveTemp(D));
			}
			{
				FRecycleUpgradeDef D;
				D.Id = ERecycleUpgradeId::AuditPR;
				D.Tree = ERecycleUpgradeTree::FinanceOps;
				D.Currency = ERecycleCurrencyTrack::PrivateFunds;
				D.DisplayName = TEXT("公关压审服务");
				D.Summary = TEXT("支付私房钱立即降低 35 点证监会稽查怀疑度");
				D.MaxLevel = 0;
				D.bRepeatableService = true;
				D.LevelCosts = { 350 };
				D.LevelDescriptions = {
					TEXT("即刻压降 35 点稽查怀疑度（需当前怀疑度大于 0 点）")
				};
				Out.Add(MoveTemp(D));
			}

			return Out;
		}();
		return Defs;
	}

	const FRecycleUpgradeDef& GetInfo(const ERecycleUpgradeId Id)
	{
		for (const FRecycleUpgradeDef& Def : GetDefs())
		{
			if (Def.Id == Id) { return Def; }
		}
		return GetDefs()[0];
	}

	bool IsValidId(const ERecycleUpgradeId Id)
	{
		for (const FRecycleUpgradeDef& Def : GetDefs())
		{
			if (Def.Id == Id) { return true; }
		}
		return false;
	}

	TArray<ERecycleUpgradeId> GetAllIds()
	{
		TArray<ERecycleUpgradeId> Out;
		Out.Reserve(ExpectedUpgradeCount);
		for (const FRecycleUpgradeDef& Def : GetDefs())
		{
			Out.Add(Def.Id);
		}
		return Out;
	}

	TArray<ERecycleUpgradeId> GetIdsInTree(const ERecycleUpgradeTree Tree)
	{
		TArray<ERecycleUpgradeId> Out;
		for (const FRecycleUpgradeDef& Def : GetDefs())
		{
			if (Def.Tree == Tree)
			{
				Out.Add(Def.Id);
			}
		}
		return Out;
	}

	FString GetTreeDisplayName(const ERecycleUpgradeTree Tree)
	{
		switch (Tree)
		{
		case ERecycleUpgradeTree::SoloNightGear:   return TEXT("单兵暗夜装备");
		case ERecycleUpgradeTree::DroneFleetWinch: return TEXT("无人机编队与绞盘");
		case ERecycleUpgradeTree::PulseScan:       return TEXT("脉冲测向与侦察");
		case ERecycleUpgradeTree::FinanceOps:      return TEXT("经营与金融特权");
		default:                                   return TEXT("未知分支");
		}
	}

	FString GetCurrencyDisplayName(const ERecycleCurrencyTrack Currency)
	{
		return Currency == ERecycleCurrencyTrack::CompanyCoins ? TEXT("公司公账") : TEXT("私房钱");
	}

	bool ValidateCatalog(FString& OutError)
	{
		const TArray<FRecycleUpgradeDef>& Defs = GetDefs();
		if (Defs.Num() != ExpectedUpgradeCount)
		{
			OutError = FString::Printf(TEXT("upgrade count=%d expected=%d"), Defs.Num(), ExpectedUpgradeCount);
			return false;
		}

		TSet<ERecycleUpgradeId> UniqueIds;
		TSet<ERecycleUpgradeTree> CoveredTrees;
		for (const FRecycleUpgradeDef& Def : Defs)
		{
			if (UniqueIds.Contains(Def.Id))
			{
				OutError = TEXT("duplicate upgrade id");
				return false;
			}
			UniqueIds.Add(Def.Id);
			CoveredTrees.Add(Def.Tree);

			if (Def.DisplayName.IsEmpty() || Def.Summary.IsEmpty())
			{
				OutError = FString::Printf(TEXT("empty display text for %d"), static_cast<int32>(Def.Id));
				return false;
			}
			if (Def.bRepeatableService)
			{
				if (Def.MaxLevel != 0 || Def.LevelCosts.Num() != 1 || Def.LevelCosts[0] <= 0 || Def.LevelDescriptions.Num() != 1)
				{
					OutError = FString::Printf(TEXT("invalid service def for %d"), static_cast<int32>(Def.Id));
					return false;
				}
			}
			else
			{
				if (Def.MaxLevel <= 0 || Def.LevelCosts.Num() != Def.MaxLevel || Def.LevelDescriptions.Num() != Def.MaxLevel + 1)
				{
					OutError = FString::Printf(TEXT("invalid level table for %d"), static_cast<int32>(Def.Id));
					return false;
				}
				for (int32 Cost : Def.LevelCosts)
				{
					if (Cost <= 0)
					{
						OutError = FString::Printf(TEXT("non-positive cost for %d"), static_cast<int32>(Def.Id));
						return false;
					}
				}
			}
		}

		if (CoveredTrees.Num() != ExpectedTreeCount)
		{
			OutError = FString::Printf(TEXT("covered trees=%d expected=%d"), CoveredTrees.Num(), ExpectedTreeCount);
			return false;
		}

		for (int32 Index = 0; Index < ExpectedUpgradeCount; ++Index)
		{
			const ERecycleUpgradeId Candidate = static_cast<ERecycleUpgradeId>(Index);
			if (!IsValidId(Candidate) || static_cast<int32>(GetInfo(Candidate).Id) != Index)
			{
				OutError = FString::Printf(TEXT("missing stable serialization id %d"), Index);
				return false;
			}
		}
		return true;
	}
}
