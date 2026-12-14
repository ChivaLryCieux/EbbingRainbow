// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Legacy/RelicDeck/RelicCardTypes.h"

/**
 * 9x9 围棋连通块及其气数分析结果
 */
struct FRelicGoGroup
{
	ERelicGoTeam Team = ERelicGoTeam::None;
	TArray<FIntPoint> Cells;
	TArray<FIntPoint> Liberties;
	bool bHasPillar = false;
};

/**
 * 提子结算汇总（严格先提非行动方，再判行动方自提）
 */
struct FRelicGoCaptureResult
{
	TArray<FIntPoint> CapturedOpponentCells;
	TArray<FIntPoint> ShatteredOpponentPillarCells;
	int32 OpponentCaptureDamage = 0;

	TArray<FIntPoint> SelfCapturedCells;
	TArray<FIntPoint> ShatteredSelfPillarCells;
	int32 SelfCaptureDamage = 0;

	bool HasAnyCapture() const
	{
		return CapturedOpponentCells.Num() > 0
			|| ShatteredOpponentPillarCells.Num() > 0
			|| SelfCapturedCells.Num() > 0
			|| ShatteredSelfPillarCells.Num() > 0;
	}
};

/**
 * 纯 C++ 9x9 围棋规则内核（落子、连通块、气、严格同源提子顺序与象限工具）
 */
class EBBINGRAINBOW_API FRelicGoBoard
{
public:
	static constexpr int32 Size = FRelicGoBoardSnapshot::BoardSize;
	static constexpr int32 CellCount = FRelicGoBoardSnapshot::TotalCells;

	FRelicGoBoard();

	void Reset();

	static bool IsInBounds(int32 X, int32 Y);
	static bool IsInBounds(const FIntPoint& P) { return IsInBounds(P.X, P.Y); }
	static int32 ToIndex(int32 X, int32 Y) { return Y * Size + X; }

	static ERelicGoTeam GetTeam(ERelicGoCell Cell);
	static ERelicGoTeam GetOpponentTeam(ERelicGoTeam Team);
	static ERelicGoCell GetRegularStoneForTeam(ERelicGoTeam Team);
	static bool IsRegularStone(ERelicGoCell Cell);

	/** 四象限工具：0=NW(0..3,0..3), 1=NE(5..8,0..3), 2=SW(0..3,5..8), 3=SE(5..8,5..8) */
	static void GetQuadrantBounds(int32 QuadrantIdx, int32& OutMinX, int32& OutMinY);
	static void GetQuadrantCells(int32 QuadrantIdx, TArray<FIntPoint>& OutCells);
	static int32 GetQuadrantForCell(const FIntPoint& P);
	static FString GetQuadrantName(int32 QuadrantIdx);

	/** 计算单个连通块大小 G 对应的命柱伤害：G + max(0, G - 2) */
	static int32 ComputeGroupCaptureDamage(int32 GroupSize);

	ERelicGoCell GetCell(int32 X, int32 Y) const;
	ERelicGoCell GetCell(const FIntPoint& P) const { return GetCell(P.X, P.Y); }
	void SetCell(int32 X, int32 Y, ERelicGoCell Value);
	void SetCell(const FIntPoint& P, ERelicGoCell Value) { SetCell(P.X, P.Y, Value); }

	/** 统计全盘所有连通块与气数；OutCellGroupIdx 可选输出每格所属 Group 下标 */
	void AnalyzeGroups(TArray<FRelicGoGroup>& OutGroups, TArray<int32>* OutCellGroupIdx = nullptr) const;

	/** 生成带每格气数与叫吃气眼的快照 */
	FRelicGoBoardSnapshot MakeSnapshot() const;

	/** 按「先提非行动方 0 气块 -> 重算 -> 再提行动方 0 气块」结算提子 */
	FRelicGoCaptureResult ResolveCaptures(ERelicGoTeam ActingTeam);

	int32 CountRegularStones(ERelicGoTeam Team) const;

private:
	int32 ResolveTeamZeroLibertyGroups(
		ERelicGoTeam TargetTeam,
		TArray<FIntPoint>& OutCapturedCells,
		TArray<FIntPoint>& OutShatteredPillars);

	TArray<ERelicGoCell> Cells;
};
