// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "RelicCardTypes.generated.h"

/**
 * 玩家对未知失落科技代号的分类猜测
 */
UENUM(BlueprintType)
enum class ERelicGuessCategory : uint8
{
	Unclassified UMETA(DisplayName = "未归类"),
	Placement    UMETA(DisplayName = "落子类"),
	Capture      UMETA(DisplayName = "围杀类"),
	Manipulation UMETA(DisplayName = "干涉类")
};

/**
 * 校验台当前局状态
 */
UENUM(BlueprintType)
enum class ERelicMatchStatus : uint8
{
	Playing,
	EncounterWon,
	AllCleared,
	Defeated
};

/**
 * 9x9 棋盘交叉点占据状态
 */
UENUM(BlueprintType)
enum class ERelicGoCell : uint8
{
	Empty,
	White,       // 我方棋子
	Black,       // 敌方棋子
	EnemyPillar  // 敌方棋盘内命柱（归属敌方并共享气，免疫翻转/推移/同化，0气整根击碎）
};

/**
 * 棋盘归属阵营
 */
UENUM(BlueprintType)
enum class ERelicGoTeam : uint8
{
	None,
	Player,
	Enemy
};

/**
 * 协议激发时的目标选区模式（作为合理的前置交互线索，不剧透机制）
 */
UENUM(BlueprintType)
enum class ERelicTargetMode : uint8
{
	None,     // 无需选目标，全域自动
	Cell,     // 点选棋盘交叉点
	Quadrant  // 点选 4x4 象限
};

/**
 * 分步演播队列步骤类型
 */
UENUM(BlueprintType)
enum class ERelicAnimStepKind : uint8
{
	HighlightTarget,
	PlaceStones,
	FlipStones,
	MoveStones,
	CaptureStones,
	PillarDamage,
	PillarShatter,
	EmptyPulse
};

/**
 * 失落科技协议的底层真实机理（绝不在战斗 UI 中直接暴露文字描述）
 */
enum class ERelicEffectKind : uint8
{
	SingleStone,          // R-01: 在目标空交叉点落 1 枚己方棋子
	ScatterThree,         // R-02: 随机在棋盘空位分散落下 3 枚己方棋子（曼哈顿距离 >= 2 优先）
	SurroundIsolated,     // R-03: 锁定敌方一颗落单孤子（块大小==1），在其所有空邻格落己方子合围
	QuadrantFlip,         // R-04: 选定 4x4 象限内所有普通棋子黑白翻转（命柱免疫）
	DiagonalPair,         // R-05: 在目标空位落 1 子，并在朝向天元最近的空对角邻格落 1 子（尖步双子）
	ExecuteAtari,         // R-06: 找出所有处于叫吃（仅剩 1 口气）的敌方连通块，填入气眼收割（最多 3 处）
	CenterMirror,         // R-07: 选中己方 1 子，在天元对称点落己方子（若为敌方普通子则翻转）
	RepulsePulse,         // R-08: 选中空位，将上下左右相邻普通棋子各向外推 1 格（出界摧毁）
	HorizontalWall,       // R-09: 以目标空位为中心，在水平三连 (x-1..x+1, y) 空位落己方子
	SacrificeAssimilate,  // R-10: 牺牲选中的己方棋子，将上下左右相邻敌方普通子全部翻转为己方子
	EchoResonator,        // R-11: 本方下一张打出的非回响协议连续激发 2 次
	QuadrantRotate        // R-12: 选定 4x4 象限内所有普通棋子绕象限中心顺时针旋转 90°
};

/**
 * 静态卡牌定义（卡面仅显示 CodeText、SigilText、TargetMode 与 EnergyCost；Official* 仅全通关后可选揭晓）
 */
struct FRelicCardDef
{
	FName CodeId = NAME_None;
	FString CodeText;
	FString SigilText;
	int32 EnergyCost = 1;
	ERelicTargetMode TargetMode = ERelicTargetMode::None;
	ERelicEffectKind EffectKind = ERelicEffectKind::SingleStone;
	ERelicGuessCategory TrueCategory = ERelicGuessCategory::Unclassified;
	FString OfficialName;
	FString OfficialDesc;
};

/**
 * 玩家针对某一代号的考古猜想与自由笔记（跨小局保留）
 */
struct FRelicCardNote
{
	ERelicGuessCategory GuessCategory = ERelicGuessCategory::Unclassified;
	FString CustomName;
	FString CustomDesc;
	bool bSeen = false;

	bool HasAnyAnnotation() const
	{
		return GuessCategory != ERelicGuessCategory::Unclassified
			|| !CustomName.IsEmpty()
			|| !CustomDesc.IsEmpty();
	}
};

/**
 * 空间化命柱状态（外围柱 + 棋盘内柱）
 */
struct FRelicPillarState
{
	int32 PillarIndex = 0;
	int32 HP = 6;
	int32 MaxHP = 6;
	bool bOnBoard = false;
	FIntPoint BoardPos = FIntPoint(-1, -1);

	bool IsIntact() const { return HP > 0; }
};

/**
 * 战斗双方实时数值状态
 */
struct FRelicCombatantState
{
	FString Name;
	int32 Energy = 3;
	int32 MaxEnergy = 3;
	bool bEchoNextCard = false;
	TArray<FRelicPillarState> Pillars;

	int32 GetIntactPillarCount() const
	{
		int32 Count = 0;
		for (const FRelicPillarState& P : Pillars)
		{
			if (P.IsIntact()) { ++Count; }
		}
		return Count;
	}

	int32 GetTotalPillarHP() const
	{
		int32 Sum = 0;
		for (const FRelicPillarState& P : Pillars)
		{
			Sum += FMath::Max(0, P.HP);
		}
		return Sum;
	}

	int32 GetTotalPillarMaxHP() const
	{
		int32 Sum = 0;
		for (const FRelicPillarState& P : Pillars)
		{
			Sum += FMath::Max(0, P.MaxHP);
		}
		return Sum;
	}
};

/**
 * 9x9 棋盘静态视觉快照（含每格所属连通块气数与 1 气叫吃气眼）
 */
struct FRelicGoBoardSnapshot
{
	static constexpr int32 BoardSize = 9;
	static constexpr int32 TotalCells = 81;

	TArray<ERelicGoCell> Cells;
	TArray<int32> CellLiberties;
	TArray<FIntPoint> AtariEyes;

	FRelicGoBoardSnapshot()
	{
		Cells.Init(ERelicGoCell::Empty, TotalCells);
		CellLiberties.Init(0, TotalCells);
	}
};

/**
 * 单步演播快照
 */
struct FRelicBoardAnimStep
{
	ERelicAnimStepKind Kind = ERelicAnimStepKind::PlaceStones;
	FRelicGoBoardSnapshot BoardSnapshot;
	TArray<FRelicPillarState> PlayerPillars;
	TArray<FRelicPillarState> EnemyPillars;
	TArray<FIntPoint> HighlightCells;
	int32 HighlightQuadrant = -1;
	FString StepCaption;
	float Duration = 0.28f;
	bool bActorIsPlayer = true;
};

enum class ERelicLogTone : uint8
{
	PlayerAction,
	EnemyAction,
	System,
	Rewind
};

/**
 * 黑匣子观测日志条目（纯客观现象数据）
 */
struct FRelicTelemetryEntry
{
	int32 TurnNumber = 1;
	FName RelatedCodeId = NAME_None;
	ERelicLogTone Tone = ERelicLogTone::System;
	FString Message;
};

/**
 * 本回合已打出协议记录（暂留于 HUD 左栏，供点击复盘出牌前虚影，结束回合后入弃牌堆）
 */
struct FRelicPlayedCardRecord
{
	FName CodeId = NAME_None;
	bool bActorIsPlayer = true;
	FRelicGoBoardSnapshot PrePlaySnapshot;
	FRelicGoBoardSnapshot PostPlaySnapshot;
};

/**
 * 密室校验体遭遇配置
 */
struct FRelicEncounterConfig
{
	int32 EncounterIndex = 1;
	FString EnemyName;
	TArray<FRelicPillarState> InitialEnemyPillars;
	TArray<FIntPoint> InitialBlackStones;
	TArray<FIntPoint> InitialWhiteStones;
	TArray<FName> ScriptedPattern;
};

namespace RelicDeckCatalog
{
	inline FString GetCategoryDisplayName(ERelicGuessCategory Category)
	{
		switch (Category)
		{
		case ERelicGuessCategory::Placement:    return TEXT("落子类");
		case ERelicGuessCategory::Capture:      return TEXT("围杀类");
		case ERelicGuessCategory::Manipulation: return TEXT("干涉类");
		default:                                return TEXT("未归类");
		}
	}

	inline FString GetTargetModeDisplayName(ERelicTargetMode Mode)
	{
		switch (Mode)
		{
		case ERelicTargetMode::Cell:     return TEXT("选点");
		case ERelicTargetMode::Quadrant: return TEXT("象限");
		default:                         return TEXT("全域");
		}
	}

	inline FString FormatCoord(const FIntPoint& P)
	{
		if (P.X < 0 || P.X >= 9 || P.Y < 0 || P.Y >= 9)
		{
			return TEXT("--");
		}
		const TCHAR ColChar = static_cast<TCHAR>(TEXT('A') + P.X);
		return FString::Printf(TEXT("%c%d"), ColChar, P.Y + 1);
	}
}
