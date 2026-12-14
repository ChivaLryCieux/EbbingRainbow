// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/RelicDeck/RelicGoBoard.h"

namespace
{
	constexpr int32 GoDirX[4] = { 1, -1, 0, 0 };
	constexpr int32 GoDirY[4] = { 0, 0, 1, -1 };
}

FRelicGoBoard::FRelicGoBoard()
{
	Reset();
}

void FRelicGoBoard::Reset()
{
	Cells.Init(ERelicGoCell::Empty, CellCount);
}

bool FRelicGoBoard::IsInBounds(int32 X, int32 Y)
{
	return X >= 0 && X < Size && Y >= 0 && Y < Size;
}

ERelicGoTeam FRelicGoBoard::GetTeam(ERelicGoCell Cell)
{
	switch (Cell)
	{
	case ERelicGoCell::White:
		return ERelicGoTeam::Player;
	case ERelicGoCell::Black:
	case ERelicGoCell::EnemyPillar:
		return ERelicGoTeam::Enemy;
	default:
		return ERelicGoTeam::None;
	}
}

ERelicGoTeam FRelicGoBoard::GetOpponentTeam(ERelicGoTeam Team)
{
	if (Team == ERelicGoTeam::Player) { return ERelicGoTeam::Enemy; }
	if (Team == ERelicGoTeam::Enemy) { return ERelicGoTeam::Player; }
	return ERelicGoTeam::None;
}

ERelicGoCell FRelicGoBoard::GetRegularStoneForTeam(ERelicGoTeam Team)
{
	if (Team == ERelicGoTeam::Player) { return ERelicGoCell::White; }
	if (Team == ERelicGoTeam::Enemy) { return ERelicGoCell::Black; }
	return ERelicGoCell::Empty;
}

bool FRelicGoBoard::IsRegularStone(ERelicGoCell Cell)
{
	return Cell == ERelicGoCell::White || Cell == ERelicGoCell::Black;
}

void FRelicGoBoard::GetQuadrantBounds(int32 QuadrantIdx, int32& OutMinX, int32& OutMinY)
{
	switch (QuadrantIdx)
	{
	case 0: OutMinX = 0; OutMinY = 0; break; // NW
	case 1: OutMinX = 5; OutMinY = 0; break; // NE
	case 2: OutMinX = 0; OutMinY = 5; break; // SW
	case 3: OutMinX = 5; OutMinY = 5; break; // SE
	default: OutMinX = 0; OutMinY = 0; break;
	}
}

void FRelicGoBoard::GetQuadrantCells(int32 QuadrantIdx, TArray<FIntPoint>& OutCells)
{
	OutCells.Reset(16);
	if (QuadrantIdx < 0 || QuadrantIdx > 3) { return; }
	int32 MinX = 0, MinY = 0;
	GetQuadrantBounds(QuadrantIdx, MinX, MinY);
	for (int32 Y = MinY; Y < MinY + 4; ++Y)
	{
		for (int32 X = MinX; X < MinX + 4; ++X)
		{
			OutCells.Add(FIntPoint(X, Y));
		}
	}
}

int32 FRelicGoBoard::GetQuadrantForCell(const FIntPoint& P)
{
	if (!IsInBounds(P) || P.X == 4 || P.Y == 4)
	{
		return -1;
	}
	const int32 Qx = (P.X >= 5) ? 1 : 0;
	const int32 Qy = (P.Y >= 5) ? 2 : 0;
	return Qx + Qy;
}

FString FRelicGoBoard::GetQuadrantName(int32 QuadrantIdx)
{
	switch (QuadrantIdx)
	{
	case 0: return TEXT("西北象限 (A-D / 1-4)");
	case 1: return TEXT("东北象限 (F-I / 1-4)");
	case 2: return TEXT("西南象限 (A-D / 6-9)");
	case 3: return TEXT("东南象限 (F-I / 6-9)");
	default: return TEXT("未知象限");
	}
}

int32 FRelicGoBoard::ComputeGroupCaptureDamage(int32 GroupSize)
{
	if (GroupSize <= 0) { return 0; }
	// 1 命柱 = 1 条命（1 HP）：1-2 子碎 1 柱，3-4 子碎 2 柱，5+ 子碎 3 柱
	return FMath::Clamp((GroupSize + 1) / 2, 1, 3);
}

ERelicGoCell FRelicGoBoard::GetCell(int32 X, int32 Y) const
{
	if (!IsInBounds(X, Y)) { return ERelicGoCell::Empty; }
	return Cells[ToIndex(X, Y)];
}

void FRelicGoBoard::SetCell(int32 X, int32 Y, ERelicGoCell Value)
{
	if (!IsInBounds(X, Y)) { return; }
	Cells[ToIndex(X, Y)] = Value;
}

void FRelicGoBoard::AnalyzeGroups(TArray<FRelicGoGroup>& OutGroups, TArray<int32>* OutCellGroupIdx) const
{
	OutGroups.Reset();
	if (OutCellGroupIdx)
	{
		OutCellGroupIdx->Init(INDEX_NONE, CellCount);
	}

	TArray<uint8> Visited;
	Visited.Init(0, CellCount);

	TArray<uint8> LibertyStamp;
	LibertyStamp.Init(0, CellCount);
	uint8 CurrentStamp = 0;

	TArray<FIntPoint> Queue;
	Queue.Reserve(32);

	for (int32 Y = 0; Y < Size; ++Y)
	{
		for (int32 X = 0; X < Size; ++X)
		{
			const int32 StartIdx = ToIndex(X, Y);
			if (Visited[StartIdx]) { continue; }

			const ERelicGoTeam Team = GetTeam(Cells[StartIdx]);
			if (Team == ERelicGoTeam::None) { continue; }

			const int32 GroupIdx = OutGroups.Num();
			FRelicGoGroup& Group = OutGroups.AddDefaulted_GetRef();
			Group.Team = Team;

			// 使用递增标记避免为每个连通块清空 81 字节数组
			if (CurrentStamp == 255)
			{
				LibertyStamp.Init(0, CellCount);
				CurrentStamp = 1;
			}
			else
			{
				++CurrentStamp;
			}

			Queue.Reset();
			Queue.Add(FIntPoint(X, Y));
			Visited[StartIdx] = 1;

			for (int32 Head = 0; Head < Queue.Num(); ++Head)
			{
				const FIntPoint Cur = Queue[Head];
				const int32 CurIdx = ToIndex(Cur.X, Cur.Y);
				if (Cells[CurIdx] == ERelicGoCell::EnemyPillar)
				{
					Group.bHasPillar = true;
				}
				Group.Cells.Add(Cur);
				if (OutCellGroupIdx)
				{
					(*OutCellGroupIdx)[CurIdx] = GroupIdx;
				}

				for (int32 d = 0; d < 4; ++d)
				{
					const int32 NX = Cur.X + GoDirX[d];
					const int32 NY = Cur.Y + GoDirY[d];
					if (!IsInBounds(NX, NY)) { continue; }

					const int32 NIdx = ToIndex(NX, NY);
					const ERelicGoCell NCell = Cells[NIdx];
					if (NCell == ERelicGoCell::Empty)
					{
						if (LibertyStamp[NIdx] != CurrentStamp)
						{
							LibertyStamp[NIdx] = CurrentStamp;
							Group.Liberties.Add(FIntPoint(NX, NY));
						}
					}
					else if (!Visited[NIdx] && GetTeam(NCell) == Team)
					{
						Visited[NIdx] = 1;
						Queue.Add(FIntPoint(NX, NY));
					}
				}
			}
		}
	}
}

FRelicGoBoardSnapshot FRelicGoBoard::MakeSnapshot() const
{
	FRelicGoBoardSnapshot Snap;
	Snap.Cells = Cells;
	Snap.CellLiberties.Init(0, CellCount);

	TArray<FRelicGoGroup> Groups;
	TArray<int32> CellGroupIdx;
	AnalyzeGroups(Groups, &CellGroupIdx);

	TSet<int32> SeenAtariEyeIndices;
	for (int32 i = 0; i < CellCount; ++i)
	{
		const int32 GIdx = CellGroupIdx[i];
		if (Groups.IsValidIndex(GIdx))
		{
			Snap.CellLiberties[i] = Groups[GIdx].Liberties.Num();
		}
	}

	for (const FRelicGoGroup& G : Groups)
	{
		if (G.Liberties.Num() == 1)
		{
			const FIntPoint Eye = G.Liberties[0];
			const int32 EyeIdx = ToIndex(Eye.X, Eye.Y);
			if (!SeenAtariEyeIndices.Contains(EyeIdx))
			{
				SeenAtariEyeIndices.Add(EyeIdx);
				Snap.AtariEyes.Add(Eye);
			}
		}
	}

	return Snap;
}

int32 FRelicGoBoard::ResolveTeamZeroLibertyGroups(
	ERelicGoTeam TargetTeam,
	TArray<FIntPoint>& OutCapturedCells,
	TArray<FIntPoint>& OutShatteredPillars)
{
	if (TargetTeam == ERelicGoTeam::None) { return 0; }

	TArray<FRelicGoGroup> Groups;
	AnalyzeGroups(Groups);

	int32 TotalDamage = 0;
	for (const FRelicGoGroup& G : Groups)
	{
		if (G.Team != TargetTeam || G.Liberties.Num() > 0)
		{
			continue;
		}

		int32 RegularCount = 0;
		for (const FIntPoint& P : G.Cells)
		{
			const int32 Idx = ToIndex(P.X, P.Y);
			if (Cells[Idx] == ERelicGoCell::EnemyPillar)
			{
				OutShatteredPillars.Add(P);
			}
			else if (IsRegularStone(Cells[Idx]))
			{
				OutCapturedCells.Add(P);
				++RegularCount;
			}
			Cells[Idx] = ERelicGoCell::Empty;
		}

		// 普通棋子才计算提子伤害；盘内命柱被围死时会直接整根击碎
		TotalDamage += ComputeGroupCaptureDamage(RegularCount);
	}
	return TotalDamage;
}

FRelicGoCaptureResult FRelicGoBoard::ResolveCaptures(ERelicGoTeam ActingTeam)
{
	FRelicGoCaptureResult Result;
	const ERelicGoTeam OpponentTeam = GetOpponentTeam(ActingTeam);

	// 1. 永远先提非行动方 0 气连通块
	if (OpponentTeam != ERelicGoTeam::None)
	{
		Result.OpponentCaptureDamage = ResolveTeamZeroLibertyGroups(
			OpponentTeam,
			Result.CapturedOpponentCells,
			Result.ShatteredOpponentPillarCells);
	}

	// 2. 清除敌子后重算气数，再检查行动方是否仍有 0 气自提块
	if (ActingTeam != ERelicGoTeam::None)
	{
		Result.SelfCaptureDamage = ResolveTeamZeroLibertyGroups(
			ActingTeam,
			Result.SelfCapturedCells,
			Result.ShatteredSelfPillarCells);
	}

	return Result;
}

int32 FRelicGoBoard::CountRegularStones(ERelicGoTeam Team) const
{
	const ERelicGoCell TargetCell = GetRegularStoneForTeam(Team);
	if (TargetCell == ERelicGoCell::Empty) { return 0; }
	int32 Count = 0;
	for (const ERelicGoCell C : Cells)
	{
		if (C == TargetCell) { ++Count; }
	}
	return Count;
}
