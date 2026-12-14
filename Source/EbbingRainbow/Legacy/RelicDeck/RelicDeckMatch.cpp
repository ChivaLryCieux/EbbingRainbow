// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/RelicDeck/RelicDeckMatch.h"

#include "Core/ERLog.h"
#include "HAL/PlatformTime.h"

namespace
{
	constexpr int32 RelDirX[4] = { 1, -1, 0, 0 };
	constexpr int32 RelDirY[4] = { 0, 0, 1, -1 };
	constexpr int32 RelDiagX[4] = { -1, 1, -1, 1 };
	constexpr int32 RelDiagY[4] = { -1, -1, 1, 1 };

	int32 ManhattanDist(const FIntPoint& A, const FIntPoint& B)
	{
		return FMath::Abs(A.X - B.X) + FMath::Abs(A.Y - B.Y);
	}

	FIntPoint FindNearestEmptyDeterministic(const FRelicGoBoard& Board, const FIntPoint& Preferred)
	{
		if (FRelicGoBoard::IsInBounds(Preferred) && Board.GetCell(Preferred) == ERelicGoCell::Empty)
		{
			return Preferred;
		}
		FIntPoint Best(-1, -1);
		int32 BestDist = TNumericLimits<int32>::Max();
		for (int32 Y = 0; Y < FRelicGoBoard::Size; ++Y)
		{
			for (int32 X = 0; X < FRelicGoBoard::Size; ++X)
			{
				if (Board.GetCell(X, Y) != ERelicGoCell::Empty) { continue; }
				const FIntPoint P(X, Y);
				const int32 D = ManhattanDist(P, Preferred);
				if (D < BestDist)
				{
					BestDist = D;
					Best = P;
				}
			}
		}
		return Best;
	}

	int32 SelectDeterministicQuadrant(const FRelicGoBoard& Board, int32 PreferredQ)
	{
		const int32 StartQ = ((PreferredQ % 4) + 4) % 4;
		for (int32 Offset = 0; Offset < 4; ++Offset)
		{
			const int32 Q = (StartQ + Offset) % 4;
			TArray<FIntPoint> QCells;
			FRelicGoBoard::GetQuadrantCells(Q, QCells);
			for (const FIntPoint& P : QCells)
			{
				if (FRelicGoBoard::IsRegularStone(Board.GetCell(P)))
				{
					return Q;
				}
			}
		}
		return StartQ;
	}
}

const TArray<FRelicCardDef>& FRelicDeckMatch::GetAllCardDefs()
{
	static const TArray<FRelicCardDef> Defs = {
		{
			FName(TEXT("R-01")), TEXT("R-01"), TEXT("○ // 01"), 1,
			ERelicTargetMode::None, ERelicEffectKind::SingleStone, ERelicGuessCategory::Placement,
			TEXT("命柱坐标定子"), TEXT("在坐标 (己方存活命柱, 敌方存活命柱) 落 1 子（若被占则顺延最近空位）")
		},
		{
			FName(TEXT("R-02")), TEXT("R-02"), TEXT("⁘ // 02"), 1,
			ERelicTargetMode::None, ERelicEffectKind::ScatterThree, ERelicGuessCategory::Placement,
			TEXT("己柱等量连落"), TEXT("在棋盘近中轴按间距优先的确定空位落下【己方存活命柱数】枚己方棋子")
		},
		{
			FName(TEXT("R-03")), TEXT("R-03"), TEXT("⊞ // 03"), 2,
			ERelicTargetMode::None, ERelicEffectKind::SurroundIsolated, ERelicGuessCategory::Capture,
			TEXT("逆风孤子合围"), TEXT("锁定敌方气最少且近天元的 1 颗孤子全邻合围；若己方命柱更少，额外再合围第 2 颗孤子")
		},
		{
			FName(TEXT("R-04")), TEXT("R-04"), TEXT("◩ // 04"), 2,
			ERelicTargetMode::None, ERelicEffectKind::QuadrantFlip, ERelicGuessCategory::Manipulation,
			TEXT("总柱象限翻转"), TEXT("按【(双方存活命柱之和) mod 4】锁定象限（若全空则顺延），将该 4×4 象限普通子黑白反转")
		},
		{
			FName(TEXT("R-05")), TEXT("R-05"), TEXT("⊕ // 05"), 1,
			ERelicTargetMode::None, ERelicEffectKind::DiagonalPair, ERelicGuessCategory::Placement,
			TEXT("差值尖步连落"), TEXT("以 (4 + 己方柱 − 敌方柱, 4) 为锚点落子并向天元走尖步；若双方命柱相等，额外多落 1 个对角子")
		},
		{
			FName(TEXT("R-06")), TEXT("R-06"), TEXT("◈ // 06"), 1,
			ERelicTargetMode::None, ERelicEffectKind::ExecuteAtari, ERelicGuessCategory::Capture,
			TEXT("敌柱定额绝杀"), TEXT("按敌方大块优先顺序在仅剩 1 口气的敌方气眼落子收割（最多【敌方存活命柱数】处）")
		},
		{
			FName(TEXT("R-07")), TEXT("R-07"), TEXT("⇄ // 07"), 1,
			ERelicTargetMode::None, ERelicEffectKind::CenterMirror, ERelicGuessCategory::Manipulation,
			TEXT("己柱天元镜像"), TEXT("按敌子反转为先的确定序选取最多【己方存活命柱 − 1】枚己子（至少 1 枚），向天元中心对称落子或同化")
		},
		{
			FName(TEXT("R-08")), TEXT("R-08"), TEXT("⤢ // 08"), 1,
			ERelicTargetMode::None, ERelicEffectKind::RepulsePulse, ERelicGuessCategory::Manipulation,
			TEXT("顺风斥力强推"), TEXT("锁定能出界/邻敌最多的空位向外推开四邻；若己方命柱更多则推动 2 格，否则推 1 格（出界直伤命柱）")
		},
		{
			FName(TEXT("R-09")), TEXT("R-09"), TEXT("❖ // 09"), 2,
			ERelicTargetMode::None, ERelicEffectKind::HorizontalWall, ERelicGuessCategory::Placement,
			TEXT("总柱定行筑墙"), TEXT("锁定行号【Clamp(双方命柱总数, 1, 7)】，自中线向两侧在空位连续落下至多【己方命柱数】枚己子")
		},
		{
			FName(TEXT("R-10")), TEXT("R-10"), TEXT("⊘ // 10"), 0,
			ERelicTargetMode::None, ERelicEffectKind::SacrificeAssimilate, ERelicGuessCategory::Capture,
			TEXT("逆风裂变同化"), TEXT("自毁邻敌最多的己方 1 子并同化正交全部敌子；若己方命柱不占优（≤ 敌方），额外顺时针同化【柱差 + 1】枚斜邻敌子")
		},
		{
			FName(TEXT("R-11")), TEXT("R-11"), TEXT("◎ // 11"), 1,
			ERelicTargetMode::None, ERelicEffectKind::EchoResonator, ERelicGuessCategory::Manipulation,
			TEXT("逆风谐振回充"), TEXT("下一张非回响协议连续激发 2 次；若当前己方存活命柱少于敌方，额外回复 1 点能量")
		},
		{
			FName(TEXT("R-12")), TEXT("R-12"), TEXT("◫ // 12"), 1,
			ERelicTargetMode::None, ERelicEffectKind::QuadrantRotate, ERelicGuessCategory::Manipulation,
			TEXT("差值象限旋涡"), TEXT("按【(己方柱 − 敌方柱) mod 4】锁定非空象限顺时针旋转 90°；若双方柱数差 ≥ 2，旋转 180°")
		}
	};
	return Defs;
}

const FRelicCardDef* FRelicDeckMatch::FindCardDef(FName CodeId)
{
	for (const FRelicCardDef& Def : GetAllCardDefs())
	{
		if (Def.CodeId == CodeId)
		{
			return &Def;
		}
	}
	return nullptr;
}

const TArray<FRelicEncounterConfig>& FRelicDeckMatch::GetEncounters()
{
	static const TArray<FRelicEncounterConfig> Encounters = {
		{
			1,
			TEXT("校验体 I · 惰性哨兵"),
			{
				{ 0, 1, 1, false, FIntPoint(-1, -1) },
				{ 1, 1, 1, false, FIntPoint(-1, -1) },
				{ 2, 1, 1, false, FIntPoint(-1, -1) }
			},
			{ FIntPoint(2, 2), FIntPoint(6, 6), FIntPoint(4, 2) },
			{ FIntPoint(6, 2), FIntPoint(2, 6) },
			{ FName(TEXT("R-01")), FName(TEXT("R-02")), FName(TEXT("R-05")), FName(TEXT("R-06")), FName(TEXT("R-04")) }
		},
		{
			2,
			TEXT("校验体 II · 象限傀儡"),
			{
				{ 0, 1, 1, false, FIntPoint(-1, -1) },
				{ 1, 1, 1, false, FIntPoint(-1, -1) },
				{ 2, 1, 1, false, FIntPoint(-1, -1) },
				{ 3, 1, 1, true,  FIntPoint(4, 4) }
			},
			{ FIntPoint(4, 3), FIntPoint(3, 4), FIntPoint(2, 2), FIntPoint(6, 6) },
			{ FIntPoint(2, 6), FIntPoint(6, 2) },
			{ FName(TEXT("R-05")), FName(TEXT("R-04")), FName(TEXT("R-03")), FName(TEXT("R-08")), FName(TEXT("R-12")) }
		},
		{
			3,
			TEXT("校验体 III · 黑匣仲裁者"),
			{
				{ 0, 1, 1, false, FIntPoint(-1, -1) },
				{ 1, 1, 1, false, FIntPoint(-1, -1) },
				{ 2, 1, 1, false, FIntPoint(-1, -1) },
				{ 3, 1, 1, true,  FIntPoint(2, 4) },
				{ 4, 1, 1, true,  FIntPoint(6, 4) }
			},
			{ FIntPoint(2, 3), FIntPoint(6, 5), FIntPoint(4, 2), FIntPoint(4, 6) },
			{ FIntPoint(1, 4), FIntPoint(7, 4), FIntPoint(4, 4) },
			{ FName(TEXT("R-11")), FName(TEXT("R-09")), FName(TEXT("R-04")), FName(TEXT("R-07")), FName(TEXT("R-06")), FName(TEXT("R-10")) }
		}
	};
	return Encounters;
}

void FRelicDeckMatch::BuildStartingDeck(TArray<FName>& OutDeck) const
{
	OutDeck.Reset();
	auto AddCopies = [&OutDeck](const TCHAR* Code, int32 Count)
	{
		const FName Id(Code);
		for (int32 i = 0; i < Count; ++i)
		{
			OutDeck.Add(Id);
		}
	};

	AddCopies(TEXT("R-01"), 3);
	AddCopies(TEXT("R-02"), 2);
	AddCopies(TEXT("R-03"), 1);
	AddCopies(TEXT("R-04"), 1);
	AddCopies(TEXT("R-05"), 2);
	AddCopies(TEXT("R-06"), 1);
	AddCopies(TEXT("R-07"), 1);
	AddCopies(TEXT("R-08"), 1);
	AddCopies(TEXT("R-09"), 1);
	AddCopies(TEXT("R-10"), 1);
	AddCopies(TEXT("R-11"), 1);
	AddCopies(TEXT("R-12"), 1);
}

int32 FRelicDeckMatch::GetDeckCopyCount(FName CodeId) const
{
	TArray<FName> FullDeck;
	BuildStartingDeck(FullDeck);
	int32 Count = 0;
	for (const FName& Id : FullDeck)
	{
		if (Id == CodeId)
		{
			++Count;
		}
	}
	return Count;
}

void FRelicDeckMatch::StartNewSeries(bool bKeepNotes, int32 Seed)
{
	const int32 EffectiveSeed = (Seed != 0)
		? Seed
		: static_cast<int32>(FPlatformTime::Cycles() & 0x7FFFFFFF);
	Rng.Initialize(EffectiveSeed == 0 ? 1337 : EffectiveSeed);

	if (!bKeepNotes)
	{
		Notes.Empty();
	}
	TelemetryLog.Empty();

	Player = FRelicCombatantState();
	Player.Name = TEXT("考古终端 · 07 号作业员");
	StartEncounter(1);
}

void FRelicDeckMatch::StartEncounter(int32 InEncounterIdx)
{
	const TArray<FRelicEncounterConfig>& Encounters = GetEncounters();
	EncounterIndex = FMath::Clamp(InEncounterIdx, 1, Encounters.Num());
	const FRelicEncounterConfig& Cfg = Encounters[EncounterIndex - 1];

	Status = ERelicMatchStatus::Playing;
	TurnNumber = 1;
	EnemyPatternCursor = 0;
	RewindsRemaining = 1;
	bHasRewindSnapshot = false;
	LastAnimSteps.Empty();

	Player.MaxEnergy = 3;
	Player.Energy = Player.MaxEnergy;
	Player.bEchoNextCard = false;
	Player.Pillars = {
		{ 0, 1, 1, false, FIntPoint(-1, -1) },
		{ 1, 1, 1, false, FIntPoint(-1, -1) },
		{ 2, 1, 1, false, FIntPoint(-1, -1) }
	};

	Enemy = FRelicCombatantState();
	Enemy.Name = Cfg.EnemyName;
	Enemy.MaxEnergy = 99;
	Enemy.Energy = 99;
	Enemy.bEchoNextCard = false;
	Enemy.Pillars = Cfg.InitialEnemyPillars;

	// 初始化 9x9 棋盘：先放盘内命柱，再放开局棋子
	Board.Reset();
	for (const FRelicPillarState& P : Enemy.Pillars)
	{
		if (P.bOnBoard && Board.IsInBounds(P.BoardPos))
		{
			Board.SetCell(P.BoardPos, ERelicGoCell::EnemyPillar);
		}
	}
	for (const FIntPoint& P : Cfg.InitialBlackStones)
	{
		if (Board.GetCell(P) == ERelicGoCell::Empty)
		{
			Board.SetCell(P, ERelicGoCell::Black);
		}
	}
	for (const FIntPoint& P : Cfg.InitialWhiteStones)
	{
		if (Board.GetCell(P) == ERelicGoCell::Empty)
		{
			Board.SetCell(P, ERelicGoCell::White);
		}
	}

	Hand.Empty();
	DiscardPile.Empty();
	TurnPlayedCards.Empty();
	BuildStartingDeck(DrawPile);
	ShuffleArray(DrawPile);

	UpdateEnemyIntentForTurn();
	DrawCards(StartingHandSize);

	int32 OnBoardPillars = 0;
	for (const FRelicPillarState& P : Enemy.Pillars)
	{
		if (P.bOnBoard) { ++OnBoardPillars; }
	}
	AppendLog(NAME_None, ERelicLogTone::System, FString::Printf(
		TEXT("已接入第 %d/%d 密室棋盘【%s】（命柱 %d 根，盘内 %d 根）。初始抽取 %d 张协议。"),
		EncounterIndex, TotalEncounters, *Enemy.Name, Enemy.Pillars.Num(), OnBoardPillars, Hand.Num()));
}

void FRelicDeckMatch::AdvanceNextEncounter()
{
	if (Status != ERelicMatchStatus::EncounterWon) { return; }
	if (EncounterIndex < TotalEncounters)
	{
		StartEncounter(EncounterIndex + 1);
	}
}

void FRelicDeckMatch::ShuffleArray(TArray<FName>& Array)
{
	for (int32 i = Array.Num() - 1; i > 0; --i)
	{
		const int32 j = Rng.RandRange(0, i);
		Array.Swap(i, j);
	}
}

void FRelicDeckMatch::MarkCodeSeen(FName CodeId)
{
	if (CodeId.IsNone()) { return; }
	FRelicCardNote& Note = Notes.FindOrAdd(CodeId);
	Note.bSeen = true;
}

int32 FRelicDeckMatch::DrawCards(int32 Count)
{
	int32 Drawn = 0;
	for (int32 i = 0; i < Count; ++i)
	{
		if (Hand.Num() >= MaxHandSize)
		{
			AppendLog(NAME_None, ERelicLogTone::System, TEXT("手牌槽位已满（上限 7 张），多余协议暂停读取。"));
			break;
		}
		if (DrawPile.Num() == 0)
		{
			if (DiscardPile.Num() == 0)
			{
				break;
			}
			DrawPile = MoveTemp(DiscardPile);
			DiscardPile.Empty();
			ShuffleArray(DrawPile);
			AppendLog(NAME_None, ERelicLogTone::System, FString::Printf(
				TEXT("抽牌堆已空，已将弃牌堆 %d 张协议重新洗入抽牌堆。"), DrawPile.Num()));
		}

		const FName CardId = DrawPile.Pop();
		Hand.Add(CardId);
		MarkCodeSeen(CardId);
		++Drawn;
	}
	return Drawn;
}

bool FRelicDeckMatch::IsValidTargetForCard(FName CodeId, bool bActorIsPlayer, FIntPoint Cell, int32 Quadrant) const
{
	const FRelicCardDef* Def = FindCardDef(CodeId);
	if (!Def) { return false; }

	if (Def->TargetMode == ERelicTargetMode::None)
	{
		return true;
	}
	if (Def->TargetMode == ERelicTargetMode::Quadrant)
	{
		return Quadrant >= 0 && Quadrant <= 3;
	}

	// ERelicTargetMode::Cell
	if (!FRelicGoBoard::IsInBounds(Cell))
	{
		return false;
	}

	const ERelicGoCell TargetCell = Board.GetCell(Cell);
	const ERelicGoTeam ActorTeam = bActorIsPlayer ? ERelicGoTeam::Player : ERelicGoTeam::Enemy;
	const ERelicGoCell OwnRegular = FRelicGoBoard::GetRegularStoneForTeam(ActorTeam);

	switch (Def->EffectKind)
	{
	case ERelicEffectKind::CenterMirror:
	case ERelicEffectKind::SacrificeAssimilate:
		return TargetCell == OwnRegular;
	default:
		return TargetCell == ERelicGoCell::Empty;
	}
}

void FRelicDeckMatch::GetValidTargetCells(FName CodeId, bool bActorIsPlayer, TArray<FIntPoint>& OutCells) const
{
	OutCells.Reset();
	const FRelicCardDef* Def = FindCardDef(CodeId);
	if (!Def || Def->TargetMode != ERelicTargetMode::Cell)
	{
		return;
	}

	for (int32 Y = 0; Y < FRelicGoBoard::Size; ++Y)
	{
		for (int32 X = 0; X < FRelicGoBoard::Size; ++X)
		{
			const FIntPoint P(X, Y);
			if (IsValidTargetForCard(CodeId, bActorIsPlayer, P, -1))
			{
				OutCells.Add(P);
			}
		}
	}
}

void FRelicDeckMatch::SelectEnemyIntentTarget(FName CodeId, FIntPoint& OutCell, int32& OutQuadrant)
{
	OutCell = FIntPoint(-1, -1);
	OutQuadrant = -1;
}

void FRelicDeckMatch::UpdateEnemyIntentForTurn()
{
	const TArray<FRelicEncounterConfig>& Encounters = GetEncounters();
	const FRelicEncounterConfig& Cfg = Encounters[FMath::Clamp(EncounterIndex - 1, 0, Encounters.Num() - 1)];
	if (Cfg.ScriptedPattern.Num() == 0)
	{
		EnemyIntentCode = FName(TEXT("R-01"));
	}
	else
	{
		EnemyIntentCode = Cfg.ScriptedPattern[EnemyPatternCursor % Cfg.ScriptedPattern.Num()];
		++EnemyPatternCursor;
	}
	MarkCodeSeen(EnemyIntentCode);
	SelectEnemyIntentTarget(EnemyIntentCode, EnemyIntentTargetCell, EnemyIntentQuadrant);
}

void FRelicDeckMatch::AppendLog(FName RelatedCodeId, ERelicLogTone Tone, const FString& Message)
{
	FRelicTelemetryEntry Entry;
	Entry.TurnNumber = TurnNumber;
	Entry.RelatedCodeId = RelatedCodeId;
	Entry.Tone = Tone;
	Entry.Message = FString::Printf(TEXT("[T%d] %s"), TurnNumber, *Message);
	TelemetryLog.Add(MoveTemp(Entry));

	if (TelemetryLog.Num() > 80)
	{
		TelemetryLog.RemoveAt(0, TelemetryLog.Num() - 80);
	}
}

void FRelicDeckMatch::PushAnimStep(
	ERelicAnimStepKind Kind,
	const TArray<FIntPoint>& HighlightCells,
	int32 HighlightQuadrant,
	const FString& Caption,
	float Duration,
	bool bActorIsPlayer)
{
	FRelicBoardAnimStep Step;
	Step.Kind = Kind;
	Step.BoardSnapshot = Board.MakeSnapshot();
	Step.PlayerPillars = Player.Pillars;
	Step.EnemyPillars = Enemy.Pillars;
	Step.HighlightCells = HighlightCells;
	Step.HighlightQuadrant = HighlightQuadrant;
	Step.StepCaption = Caption;
	Step.Duration = Duration;
	Step.bActorIsPlayer = bActorIsPlayer;
	LastAnimSteps.Add(MoveTemp(Step));
}

void FRelicDeckMatch::ApplyDamageToPillars(
	FRelicCombatantState& Target,
	int32 Damage,
	TArray<FIntPoint>& OutShatteredBoardPillars)
{
	int32 Remaining = FMath::Max(0, Damage);
	while (Remaining > 0)
	{
		FRelicPillarState* Chosen = nullptr;

		// 优先消耗外围命柱
		for (FRelicPillarState& P : Target.Pillars)
		{
			if (!P.bOnBoard && P.IsIntact())
			{
				Chosen = &P;
				break;
			}
		}
		// 外围全碎后顺延至盘内命柱
		if (!Chosen)
		{
			for (FRelicPillarState& P : Target.Pillars)
			{
				if (P.bOnBoard && P.IsIntact())
				{
					Chosen = &P;
					break;
				}
			}
		}
		if (!Chosen)
		{
			break;
		}

		const int32 Dealt = FMath::Min(Chosen->HP, Remaining);
		Chosen->HP -= Dealt;
		Remaining -= Dealt;

		if (Chosen->HP <= 0 && Chosen->bOnBoard && Board.IsInBounds(Chosen->BoardPos))
		{
			Board.SetCell(Chosen->BoardPos, ERelicGoCell::Empty);
			OutShatteredBoardPillars.Add(Chosen->BoardPos);
		}
	}
}

void FRelicDeckMatch::MarkBoardPillarsShattered(
	FRelicCombatantState& Target,
	const TArray<FIntPoint>& ShatteredCells)
{
	for (const FIntPoint& Pos : ShatteredCells)
	{
		for (FRelicPillarState& P : Target.Pillars)
		{
			if (P.bOnBoard && P.BoardPos == Pos)
			{
				P.HP = 0;
			}
		}
	}
}

void FRelicDeckMatch::ExecuteCardEffect(
	const FRelicCardDef& Def,
	bool bActorIsPlayer,
	bool bIsEchoRepeat,
	FIntPoint TargetCell,
	int32 TargetQuadrant)
{
	FRelicCombatantState& Actor = bActorIsPlayer ? Player : Enemy;
	FRelicCombatantState& Opponent = bActorIsPlayer ? Enemy : Player;
	const ERelicGoTeam ActorTeam = bActorIsPlayer ? ERelicGoTeam::Player : ERelicGoTeam::Enemy;
	const ERelicGoTeam OppTeam = FRelicGoBoard::GetOpponentTeam(ActorTeam);
	const ERelicGoCell OwnStone = FRelicGoBoard::GetRegularStoneForTeam(ActorTeam);
	const ERelicGoCell OppStone = FRelicGoBoard::GetRegularStoneForTeam(OppTeam);

	const int32 OwnP = Actor.GetIntactPillarCount();
	const int32 OppP = Opponent.GetIntactPillarCount();
	const int32 TotalP = OwnP + OppP;
	const int32 DiffP = OwnP - OppP;
	const int32 AbsDiff = FMath::Abs(DiffP);

	const FString Who = bActorIsPlayer ? TEXT("我方") : TEXT("敌方");
	const FString RepeatTag = bIsEchoRepeat ? TEXT(" [×2]") : TEXT("");
	const ERelicLogTone Tone = bActorIsPlayer ? ERelicLogTone::PlayerAction : ERelicLogTone::EnemyAction;
	const FIntPoint Center(4, 4);

	TArray<FIntPoint> AffectedCells;
	int32 ExtraOutOfBoundsOppDamage = 0;
	int32 SelfOutOfBoundsCount = 0;
	bool bEmptyPulse = false;
	int32 HighlightQuadForEmpty = -1;
	FString ActionSummary;

	switch (Def.EffectKind)
	{
	case ERelicEffectKind::SingleStone:
	{
		const FIntPoint Preferred(FMath::Clamp(OwnP, 1, 7), FMath::Clamp(OppP, 1, 7));
		const FIntPoint Chosen = FRelicGoBoard::IsInBounds(TargetCell) && Board.GetCell(TargetCell) == ERelicGoCell::Empty
			? TargetCell
			: FindNearestEmptyDeterministic(Board, Preferred);

		if (FRelicGoBoard::IsInBounds(Chosen))
		{
			Board.SetCell(Chosen, OwnStone);
			AffectedCells.Add(Chosen);
			ActionSummary = FString::Printf(TEXT("坐标 %s 落子 +1"), *RelicDeckCatalog::FormatCoord(Chosen));
			PushAnimStep(ERelicAnimStepKind::PlaceStones, AffectedCells, -1,
				FString::Printf(TEXT("%s %s%s：%s"), *Who, *Def.CodeText, *RepeatTag, *ActionSummary), 0.28f, bActorIsPlayer);
		}
		else
		{
			bEmptyPulse = true;
		}
		break;
	}
	case ERelicEffectKind::ScatterThree:
	{
		const int32 CountToPlace = FMath::Max(0, OwnP);
		TArray<FIntPoint> ExistingOwn;
		for (int32 Y = 0; Y < FRelicGoBoard::Size; ++Y)
		{
			for (int32 X = 0; X < FRelicGoBoard::Size; ++X)
			{
				if (Board.GetCell(X, Y) == OwnStone)
				{
					ExistingOwn.Add(FIntPoint(X, Y));
				}
			}
		}

		for (int32 k = 0; k < CountToPlace; ++k)
		{
			FIntPoint BestCell(-1, -1);
			bool bBestSeparated = false;
			int32 BestCenterDist = TNumericLimits<int32>::Max();

			for (int32 Y = 0; Y < FRelicGoBoard::Size; ++Y)
			{
				for (int32 X = 0; X < FRelicGoBoard::Size; ++X)
				{
					if (Board.GetCell(X, Y) != ERelicGoCell::Empty) { continue; }
					const FIntPoint P(X, Y);

					bool bSep = true;
					for (const FIntPoint& C : AffectedCells)
					{
						if (ManhattanDist(P, C) < 2)
						{
							bSep = false;
							break;
						}
					}
					if (bSep)
					{
						for (const FIntPoint& E : ExistingOwn)
						{
							if (ManhattanDist(P, E) < 2)
							{
								bSep = false;
								break;
							}
						}
					}

					const int32 CenterDist = ManhattanDist(P, Center);
					const bool bBetter = !FRelicGoBoard::IsInBounds(BestCell)
						|| (bSep != bBestSeparated ? bSep : (CenterDist < BestCenterDist));
					if (bBetter)
					{
						BestCell = P;
						bBestSeparated = bSep;
						BestCenterDist = CenterDist;
					}
				}
			}

			if (!FRelicGoBoard::IsInBounds(BestCell))
			{
				break;
			}
			Board.SetCell(BestCell, OwnStone);
			AffectedCells.Add(BestCell);
		}

		if (AffectedCells.Num() > 0)
		{
			ActionSummary = FString::Printf(TEXT("棋盘多点落子 +%d"), AffectedCells.Num());
			PushAnimStep(ERelicAnimStepKind::PlaceStones, AffectedCells, -1,
				FString::Printf(TEXT("%s %s%s：%s"), *Who, *Def.CodeText, *RepeatTag, *ActionSummary), 0.30f, bActorIsPlayer);
		}
		else
		{
			bEmptyPulse = true;
		}
		break;
	}
	case ERelicEffectKind::SurroundIsolated:
	{
		const int32 MaxTargets = (OwnP < OppP) ? 2 : 1;
		TArray<FIntPoint> SurroundedStones;

		for (int32 Pass = 0; Pass < MaxTargets; ++Pass)
		{
			TArray<FRelicGoGroup> Groups;
			Board.AnalyzeGroups(Groups);
			const FRelicGoGroup* BestIsolated = nullptr;
			int32 BestLibs = TNumericLimits<int32>::Max();
			int32 BestDist = TNumericLimits<int32>::Max();

			for (const FRelicGoGroup& G : Groups)
			{
				if (G.Team == OppTeam && !G.bHasPillar && G.Cells.Num() == 1 && G.Liberties.Num() > 0)
				{
					const int32 Libs = G.Liberties.Num();
					const int32 Dist = ManhattanDist(G.Cells[0], Center);
					const bool bBetter = !BestIsolated
						|| (Libs != BestLibs ? Libs < BestLibs
						: (Dist != BestDist ? Dist < BestDist
						: (G.Cells[0].Y != BestIsolated->Cells[0].Y ? G.Cells[0].Y < BestIsolated->Cells[0].Y : G.Cells[0].X < BestIsolated->Cells[0].X)));
					if (bBetter)
					{
						BestIsolated = &G;
						BestLibs = Libs;
						BestDist = Dist;
					}
				}
			}

			if (!BestIsolated)
			{
				break;
			}

			SurroundedStones.Add(BestIsolated->Cells[0]);
			for (const FIntPoint& Lib : BestIsolated->Liberties)
			{
				if (Board.GetCell(Lib) == ERelicGoCell::Empty)
				{
					Board.SetCell(Lib, OwnStone);
					AffectedCells.Add(Lib);
				}
			}
		}

		if (AffectedCells.Num() > 0)
		{
			ActionSummary = FString::Printf(TEXT("合围 %d 枚孤子，邻格落子 +%d"), SurroundedStones.Num(), AffectedCells.Num());
			PushAnimStep(ERelicAnimStepKind::PlaceStones, AffectedCells, -1,
				FString::Printf(TEXT("%s %s%s：%s"), *Who, *Def.CodeText, *RepeatTag, *ActionSummary), 0.32f, bActorIsPlayer);
		}
		else
		{
			bEmptyPulse = true;
		}
		break;
	}
	case ERelicEffectKind::QuadrantFlip:
	{
		const int32 ChosenQ = (TargetQuadrant >= 0 && TargetQuadrant <= 3)
			? TargetQuadrant
			: SelectDeterministicQuadrant(Board, TotalP);
		HighlightQuadForEmpty = ChosenQ;

		TArray<FIntPoint> QCells;
		FRelicGoBoard::GetQuadrantCells(ChosenQ, QCells);
		for (const FIntPoint& P : QCells)
		{
			const ERelicGoCell C = Board.GetCell(P);
			if (C == ERelicGoCell::White)
			{
				Board.SetCell(P, ERelicGoCell::Black);
				AffectedCells.Add(P);
			}
			else if (C == ERelicGoCell::Black)
			{
				Board.SetCell(P, ERelicGoCell::White);
				AffectedCells.Add(P);
			}
		}

		if (AffectedCells.Num() > 0)
		{
			ActionSummary = FString::Printf(TEXT("%s 极性反转 %d 枚"), *FRelicGoBoard::GetQuadrantName(ChosenQ), AffectedCells.Num());
			PushAnimStep(ERelicAnimStepKind::FlipStones, AffectedCells, ChosenQ,
				FString::Printf(TEXT("%s %s%s：%s"), *Who, *Def.CodeText, *RepeatTag, *ActionSummary), 0.32f, bActorIsPlayer);
		}
		else
		{
			bEmptyPulse = true;
		}
		break;
	}
	case ERelicEffectKind::DiagonalPair:
	{
		const FIntPoint Preferred(FMath::Clamp(4 + DiffP, 1, 7), 4);
		const FIntPoint Anchor = (FRelicGoBoard::IsInBounds(TargetCell) && Board.GetCell(TargetCell) == ERelicGoCell::Empty)
			? TargetCell
			: FindNearestEmptyDeterministic(Board, Preferred);

		if (FRelicGoBoard::IsInBounds(Anchor))
		{
			Board.SetCell(Anchor, OwnStone);
			AffectedCells.Add(Anchor);

			TArray<FIntPoint> DiagCandidates;
			for (int32 d = 0; d < 4; ++d)
			{
				const FIntPoint DP(Anchor.X + RelDiagX[d], Anchor.Y + RelDiagY[d]);
				if (FRelicGoBoard::IsInBounds(DP) && Board.GetCell(DP) == ERelicGoCell::Empty)
				{
					DiagCandidates.Add(DP);
				}
			}
			DiagCandidates.Sort([&Center](const FIntPoint& A, const FIntPoint& B)
			{
				const int32 DA = ManhattanDist(A, Center);
				const int32 DB = ManhattanDist(B, Center);
				if (DA != DB) { return DA < DB; }
				if (A.Y != B.Y) { return A.Y < B.Y; }
				return A.X < B.X;
			});

			const int32 MaxDiags = (OwnP == OppP) ? 2 : 1;
			for (int32 i = 0; i < FMath::Min(MaxDiags, DiagCandidates.Num()); ++i)
			{
				Board.SetCell(DiagCandidates[i], OwnStone);
				AffectedCells.Add(DiagCandidates[i]);
			}

			ActionSummary = FString::Printf(TEXT("%s 等 %d 处落子"), *RelicDeckCatalog::FormatCoord(Anchor), AffectedCells.Num());
			PushAnimStep(ERelicAnimStepKind::PlaceStones, AffectedCells, -1,
				FString::Printf(TEXT("%s %s%s：%s"), *Who, *Def.CodeText, *RepeatTag, *ActionSummary), 0.28f, bActorIsPlayer);
		}
		else
		{
			bEmptyPulse = true;
		}
		break;
	}
	case ERelicEffectKind::ExecuteAtari:
	{
		const int32 MaxHarvest = FMath::Max(1, OppP);
		TArray<FRelicGoGroup> Groups;
		Board.AnalyzeGroups(Groups);

		struct FAtariTarget
		{
			int32 GroupSize = 0;
			FIntPoint MinCell = FIntPoint(9, 9);
			FIntPoint Eye = FIntPoint(-1, -1);
		};
		TArray<FAtariTarget> Targets;
		for (const FRelicGoGroup& G : Groups)
		{
			if (G.Team == OppTeam && G.Liberties.Num() == 1 && G.Cells.Num() > 0)
			{
				FAtariTarget T;
				T.GroupSize = G.Cells.Num();
				T.Eye = G.Liberties[0];
				for (const FIntPoint& C : G.Cells)
				{
					if (C.Y < T.MinCell.Y || (C.Y == T.MinCell.Y && C.X < T.MinCell.X))
					{
						T.MinCell = C;
					}
				}
				Targets.Add(T);
			}
		}
		Targets.Sort([](const FAtariTarget& A, const FAtariTarget& B)
		{
			if (A.GroupSize != B.GroupSize) { return A.GroupSize > B.GroupSize; }
			if (A.MinCell.Y != B.MinCell.Y) { return A.MinCell.Y < B.MinCell.Y; }
			return A.MinCell.X < B.MinCell.X;
		});

		TSet<int32> UsedEyes;
		for (const FAtariTarget& T : Targets)
		{
			const int32 EyeIdx = FRelicGoBoard::ToIndex(T.Eye.X, T.Eye.Y);
			if (!UsedEyes.Contains(EyeIdx) && Board.GetCell(T.Eye) == ERelicGoCell::Empty)
			{
				UsedEyes.Add(EyeIdx);
				Board.SetCell(T.Eye, OwnStone);
				AffectedCells.Add(T.Eye);
				if (AffectedCells.Num() >= MaxHarvest)
				{
					break;
				}
			}
		}

		if (AffectedCells.Num() > 0)
		{
			ActionSummary = FString::Printf(TEXT("填补 %d 处临界气眼"), AffectedCells.Num());
			PushAnimStep(ERelicAnimStepKind::PlaceStones, AffectedCells, -1,
				FString::Printf(TEXT("%s %s%s：%s"), *Who, *Def.CodeText, *RepeatTag, *ActionSummary), 0.30f, bActorIsPlayer);
		}
		else
		{
			bEmptyPulse = true;
		}
		break;
	}
	case ERelicEffectKind::CenterMirror:
	{
		const int32 MaxMirrors = FMath::Max(1, OwnP - 1);
		struct FMirrorSource
		{
			FIntPoint Source;
			FIntPoint Mirror;
			bool bIsEnemy = false;
			int32 CenterDist = 0;
		};
		TArray<FMirrorSource> Candidates;
		for (int32 Y = 0; Y < FRelicGoBoard::Size; ++Y)
		{
			for (int32 X = 0; X < FRelicGoBoard::Size; ++X)
			{
				if (Board.GetCell(X, Y) != OwnStone) { continue; }
				const FIntPoint Src(X, Y);
				const FIntPoint Mirror(8 - X, 8 - Y);
				if (Mirror == Src) { continue; }
				const ERelicGoCell MC = Board.GetCell(Mirror);
				if (MC == ERelicGoCell::Empty || MC == OppStone)
				{
					Candidates.Add({ Src, Mirror, MC == OppStone, ManhattanDist(Src, Center) });
				}
			}
		}
		Candidates.Sort([](const FMirrorSource& A, const FMirrorSource& B)
		{
			if (A.bIsEnemy != B.bIsEnemy) { return A.bIsEnemy; }
			if (A.CenterDist != B.CenterDist) { return A.CenterDist < B.CenterDist; }
			if (A.Source.Y != B.Source.Y) { return A.Source.Y < B.Source.Y; }
			return A.Source.X < B.Source.X;
		});

		bool bAnyFlip = false;
		for (int32 i = 0; i < FMath::Min(MaxMirrors, Candidates.Num()); ++i)
		{
			const FIntPoint Mirror = Candidates[i].Mirror;
			const ERelicGoCell MC = Board.GetCell(Mirror);
			if (MC == ERelicGoCell::Empty || MC == OppStone)
			{
				bAnyFlip |= (MC == OppStone);
				Board.SetCell(Mirror, OwnStone);
				AffectedCells.Add(Mirror);
			}
		}

		if (AffectedCells.Num() > 0)
		{
			ActionSummary = FString::Printf(TEXT("镜像投射 %d 处"), AffectedCells.Num());
			PushAnimStep(bAnyFlip ? ERelicAnimStepKind::FlipStones : ERelicAnimStepKind::PlaceStones,
				AffectedCells, -1,
				FString::Printf(TEXT("%s %s%s：%s"), *Who, *Def.CodeText, *RepeatTag, *ActionSummary), 0.30f, bActorIsPlayer);
		}
		else
		{
			bEmptyPulse = true;
		}
		break;
	}
	case ERelicEffectKind::RepulsePulse:
	{
		const int32 PushDist = (OwnP > OppP) ? 2 : 1;
		FIntPoint PulseOrigin(-1, -1);

		if (FRelicGoBoard::IsInBounds(TargetCell) && Board.GetCell(TargetCell) == ERelicGoCell::Empty)
		{
			PulseOrigin = TargetCell;
		}
		else
		{
			int32 BestOutOpp = -1;
			int32 BestAdjOpp = -1;
			int32 BestAdjReg = 0;
			int32 BestDist = TNumericLimits<int32>::Max();

			for (int32 Y = 0; Y < FRelicGoBoard::Size; ++Y)
			{
				for (int32 X = 0; X < FRelicGoBoard::Size; ++X)
				{
					if (Board.GetCell(X, Y) != ERelicGoCell::Empty) { continue; }
					int32 OutOpp = 0;
					int32 AdjOpp = 0;
					int32 AdjReg = 0;
					for (int32 d = 0; d < 4; ++d)
					{
						const int32 AX = X + RelDirX[d];
						const int32 AY = Y + RelDirY[d];
						const ERelicGoCell AC = Board.GetCell(AX, AY);
						if (!FRelicGoBoard::IsRegularStone(AC)) { continue; }
						++AdjReg;
						if (AC == OppStone)
						{
							++AdjOpp;
							if (!FRelicGoBoard::IsInBounds(AX + RelDirX[d], AY + RelDirY[d]))
							{
								++OutOpp;
							}
						}
					}
					if (AdjReg == 0) { continue; }

					const int32 Dist = ManhattanDist(FIntPoint(X, Y), Center);
					const bool bBetter = !FRelicGoBoard::IsInBounds(PulseOrigin)
						|| (OutOpp != BestOutOpp ? OutOpp > BestOutOpp
						: (AdjOpp != BestAdjOpp ? AdjOpp > BestAdjOpp
						: (AdjReg != BestAdjReg ? AdjReg > BestAdjReg
						: (Dist < BestDist))));
					if (bBetter)
					{
						PulseOrigin = FIntPoint(X, Y);
						BestOutOpp = OutOpp;
						BestAdjOpp = AdjOpp;
						BestAdjReg = AdjReg;
						BestDist = Dist;
					}
				}
			}
		}

		if (FRelicGoBoard::IsInBounds(PulseOrigin) && Board.GetCell(PulseOrigin) == ERelicGoCell::Empty)
		{
			int32 MovedCount = 0;
			for (int32 d = 0; d < 4; ++d)
			{
				FIntPoint Cur(PulseOrigin.X + RelDirX[d], PulseOrigin.Y + RelDirY[d]);
				if (!FRelicGoBoard::IsInBounds(Cur)) { continue; }
				const ERelicGoCell StoneCell = Board.GetCell(Cur);
				if (!FRelicGoBoard::IsRegularStone(StoneCell)) { continue; }

				bool bPushedOut = false;
				FIntPoint Dest = Cur;
				for (int32 step = 0; step < PushDist; ++step)
				{
					const FIntPoint Next(Dest.X + RelDirX[d], Dest.Y + RelDirY[d]);
					if (!FRelicGoBoard::IsInBounds(Next))
					{
						bPushedOut = true;
						break;
					}
					if (Board.GetCell(Next) == ERelicGoCell::Empty)
					{
						Dest = Next;
					}
					else
					{
						break;
					}
				}

				if (bPushedOut)
				{
					Board.SetCell(Cur, ERelicGoCell::Empty);
					AffectedCells.Add(Cur);
					if (StoneCell == OppStone)
					{
						++ExtraOutOfBoundsOppDamage;
					}
					else
					{
						++SelfOutOfBoundsCount;
					}
					++MovedCount;
				}
				else if (Dest != Cur)
				{
					Board.SetCell(Cur, ERelicGoCell::Empty);
					Board.SetCell(Dest, StoneCell);
					AffectedCells.Add(Dest);
					++MovedCount;
				}
			}

			if (MovedCount > 0)
			{
				ActionSummary = FString::Printf(TEXT("%s 推动 %d 枚棋子（距离 %d，出界 %d）"),
					*RelicDeckCatalog::FormatCoord(PulseOrigin), MovedCount, PushDist, ExtraOutOfBoundsOppDamage + SelfOutOfBoundsCount);
				PushAnimStep(ERelicAnimStepKind::MoveStones, AffectedCells, -1,
					FString::Printf(TEXT("%s %s%s：%s"), *Who, *Def.CodeText, *RepeatTag, *ActionSummary), 0.30f, bActorIsPlayer);
			}
			else
			{
				bEmptyPulse = true;
			}
		}
		else
		{
			bEmptyPulse = true;
		}
		break;
	}
	case ERelicEffectKind::HorizontalWall:
	{
		const int32 PreferredY = FMath::Clamp(TotalP, 1, 7);
		const int32 MaxStones = FMath::Max(1, OwnP);
		static constexpr int32 ColOrder[9] = { 4, 3, 5, 2, 6, 1, 7, 0, 8 };

		TArray<int32> RowOrder;
		for (int32 Delta = 0; Delta < FRelicGoBoard::Size; ++Delta)
		{
			if (Delta == 0)
			{
				RowOrder.Add(PreferredY);
			}
			else
			{
				if (PreferredY - Delta >= 0) { RowOrder.Add(PreferredY - Delta); }
				if (PreferredY + Delta < FRelicGoBoard::Size) { RowOrder.Add(PreferredY + Delta); }
			}
		}

		int32 ChosenRow = -1;
		for (const int32 RY : RowOrder)
		{
			for (int32 ci = 0; ci < 9; ++ci)
			{
				if (Board.GetCell(ColOrder[ci], RY) == ERelicGoCell::Empty)
				{
					ChosenRow = RY;
					break;
				}
			}
			if (ChosenRow >= 0) { break; }
		}

		if (ChosenRow >= 0)
		{
			for (int32 ci = 0; ci < 9 && AffectedCells.Num() < MaxStones; ++ci)
			{
				const FIntPoint P(ColOrder[ci], ChosenRow);
				if (Board.GetCell(P) == ERelicGoCell::Empty)
				{
					Board.SetCell(P, OwnStone);
					AffectedCells.Add(P);
				}
			}
			ActionSummary = FString::Printf(TEXT("第 %d 行筑墙落子 +%d"), ChosenRow + 1, AffectedCells.Num());
			PushAnimStep(ERelicAnimStepKind::PlaceStones, AffectedCells, -1,
				FString::Printf(TEXT("%s %s%s：%s"), *Who, *Def.CodeText, *RepeatTag, *ActionSummary), 0.30f, bActorIsPlayer);
		}
		else
		{
			bEmptyPulse = true;
		}
		break;
	}
	case ERelicEffectKind::SacrificeAssimilate:
	{
		FIntPoint ChosenOwn(-1, -1);
		if (FRelicGoBoard::IsInBounds(TargetCell) && Board.GetCell(TargetCell) == OwnStone)
		{
			ChosenOwn = TargetCell;
		}
		else
		{
			int32 BestAdjOpp = -1;
			int32 BestDiagOpp = -1;
			int32 BestDist = TNumericLimits<int32>::Max();
			for (int32 Y = 0; Y < FRelicGoBoard::Size; ++Y)
			{
				for (int32 X = 0; X < FRelicGoBoard::Size; ++X)
				{
					if (Board.GetCell(X, Y) != OwnStone) { continue; }
					int32 AdjOpp = 0;
					for (int32 d = 0; d < 4; ++d)
					{
						if (Board.GetCell(X + RelDirX[d], Y + RelDirY[d]) == OppStone) { ++AdjOpp; }
					}
					int32 DiagOpp = 0;
					for (int32 d = 0; d < 4; ++d)
					{
						if (Board.GetCell(X + RelDiagX[d], Y + RelDiagY[d]) == OppStone) { ++DiagOpp; }
					}
					const int32 Dist = ManhattanDist(FIntPoint(X, Y), Center);
					const bool bBetter = !FRelicGoBoard::IsInBounds(ChosenOwn)
						|| (AdjOpp != BestAdjOpp ? AdjOpp > BestAdjOpp
						: (DiagOpp != BestDiagOpp ? DiagOpp > BestDiagOpp
						: (Dist < BestDist)));
					if (bBetter)
					{
						ChosenOwn = FIntPoint(X, Y);
						BestAdjOpp = AdjOpp;
						BestDiagOpp = DiagOpp;
						BestDist = Dist;
					}
				}
			}
		}

		if (FRelicGoBoard::IsInBounds(ChosenOwn) && Board.GetCell(ChosenOwn) == OwnStone)
		{
			Board.SetCell(ChosenOwn, ERelicGoCell::Empty);
			AffectedCells.Add(ChosenOwn);
			int32 FlippedOpp = 0;
			for (int32 d = 0; d < 4; ++d)
			{
				const FIntPoint Adj(ChosenOwn.X + RelDirX[d], ChosenOwn.Y + RelDirY[d]);
				if (FRelicGoBoard::IsInBounds(Adj) && Board.GetCell(Adj) == OppStone)
				{
					Board.SetCell(Adj, OwnStone);
					AffectedCells.Add(Adj);
					++FlippedOpp;
				}
			}
			if (OwnP <= OppP)
			{
				static constexpr int32 CwDiagX[4] = { -1, 1, 1, -1 };
				static constexpr int32 CwDiagY[4] = { -1, -1, 1, 1 };
				int32 DiagBudget = AbsDiff + 1;
				for (int32 d = 0; d < 4 && DiagBudget > 0; ++d)
				{
					const FIntPoint DiagP(ChosenOwn.X + CwDiagX[d], ChosenOwn.Y + CwDiagY[d]);
					if (FRelicGoBoard::IsInBounds(DiagP) && Board.GetCell(DiagP) == OppStone)
					{
						Board.SetCell(DiagP, OwnStone);
						AffectedCells.Add(DiagP);
						++FlippedOpp;
						--DiagBudget;
					}
				}
			}
			ActionSummary = FString::Printf(TEXT("%s 自毁，同化 %d 枚敌子"),
				*RelicDeckCatalog::FormatCoord(ChosenOwn), FlippedOpp);
			PushAnimStep(ERelicAnimStepKind::FlipStones, AffectedCells, -1,
				FString::Printf(TEXT("%s %s%s：%s"), *Who, *Def.CodeText, *RepeatTag, *ActionSummary), 0.32f, bActorIsPlayer);
		}
		else
		{
			bEmptyPulse = true;
		}
		break;
	}
	case ERelicEffectKind::EchoResonator:
	{
		Actor.bEchoNextCard = true;
		if (OwnP < OppP && Actor.Energy < Actor.MaxEnergy)
		{
			Actor.Energy = FMath::Min(Actor.MaxEnergy, Actor.Energy + 1);
			ActionSummary = TEXT("下张协议双发 (×2) + 逆风回充能量 +1");
		}
		else
		{
			ActionSummary = TEXT("下一张协议将触发双脉冲谐振 (×2)");
		}
		PushAnimStep(ERelicAnimStepKind::HighlightTarget, {}, -1,
			FString::Printf(TEXT("%s %s%s：%s"), *Who, *Def.CodeText, *RepeatTag, *ActionSummary), 0.28f, bActorIsPlayer);
		break;
	}
	case ERelicEffectKind::QuadrantRotate:
	{
		const int32 ChosenQ = (TargetQuadrant >= 0 && TargetQuadrant <= 3)
			? TargetQuadrant
			: SelectDeterministicQuadrant(Board, DiffP);
		HighlightQuadForEmpty = ChosenQ;

		int32 MinX = 0, MinY = 0;
		FRelicGoBoard::GetQuadrantBounds(ChosenQ, MinX, MinY);

		const int32 Rotations = (AbsDiff >= 2) ? 2 : 1;
		int32 LastNonEmptyMoved = 0;
		for (int32 r = 0; r < Rotations; ++r)
		{
			ERelicGoCell Local[4][4];
			for (int32 ly = 0; ly < 4; ++ly)
			{
				for (int32 lx = 0; lx < 4; ++lx)
				{
					Local[ly][lx] = Board.GetCell(MinX + lx, MinY + ly);
				}
			}

			LastNonEmptyMoved = 0;
			AffectedCells.Reset();
			for (int32 ly = 0; ly < 4; ++ly)
			{
				for (int32 lx = 0; lx < 4; ++lx)
				{
					const ERelicGoCell SrcCell = Local[ly][lx];
					if (SrcCell == ERelicGoCell::EnemyPillar)
					{
						continue;
					}
					const int32 DestLX = 3 - ly;
					const int32 DestLY = lx;
					const FIntPoint DestPos(MinX + DestLX, MinY + DestLY);
					if (Board.GetCell(DestPos) == ERelicGoCell::EnemyPillar)
					{
						continue;
					}
					Board.SetCell(DestPos, SrcCell);
					if (SrcCell != ERelicGoCell::Empty)
					{
						AffectedCells.Add(DestPos);
						++LastNonEmptyMoved;
					}
				}
			}
		}

		if (LastNonEmptyMoved > 0)
		{
			ActionSummary = FString::Printf(TEXT("%s %d 枚棋子顺时针旋转 %d°"),
				*FRelicGoBoard::GetQuadrantName(ChosenQ), LastNonEmptyMoved, Rotations * 90);
			PushAnimStep(ERelicAnimStepKind::MoveStones, AffectedCells, ChosenQ,
				FString::Printf(TEXT("%s %s%s：%s"), *Who, *Def.CodeText, *RepeatTag, *ActionSummary), 0.32f, bActorIsPlayer);
		}
		else
		{
			bEmptyPulse = true;
		}
		break;
	}
	}

	if (bEmptyPulse)
	{
		ActionSummary = TEXT("条件未满足，产生空脉冲无地形变更");
		PushAnimStep(ERelicAnimStepKind::EmptyPulse, {}, HighlightQuadForEmpty,
			FString::Printf(TEXT("%s %s%s：%s"), *Who, *Def.CodeText, *RepeatTag, *ActionSummary), 0.24f, bActorIsPlayer);
		AppendLog(Def.CodeId, Tone, FString::Printf(TEXT("%s激发 %s%s -> %s。"), *Who, *Def.CodeText, *RepeatTag, *ActionSummary));
		return;
	}

	// 2. 严格同源结算提子：先提非行动方 0 气块，再提行动方 0 气块
	const FRelicGoCaptureResult Cap = Board.ResolveCaptures(ActorTeam);

	int32 TotalOppDmg = Cap.OpponentCaptureDamage + ExtraOutOfBoundsOppDamage;
	int32 TotalSelfDmg = Cap.SelfCaptureDamage + SelfOutOfBoundsCount;

	if (Cap.CapturedOpponentCells.Num() > 0 || Cap.ShatteredOpponentPillarCells.Num() > 0)
	{
		TArray<FIntPoint> CapHighlights = Cap.CapturedOpponentCells;
		CapHighlights.Append(Cap.ShatteredOpponentPillarCells);

		MarkBoardPillarsShattered(Opponent, Cap.ShatteredOpponentPillarCells);

		const ERelicAnimStepKind StepKind = (Cap.ShatteredOpponentPillarCells.Num() > 0)
			? ERelicAnimStepKind::PillarShatter
			: ERelicAnimStepKind::CaptureStones;

		PushAnimStep(
			StepKind,
			CapHighlights,
			-1,
			FString::Printf(TEXT("提走对方 %d 子%s（命柱损伤 %d）"),
				Cap.CapturedOpponentCells.Num(),
				Cap.ShatteredOpponentPillarCells.Num() > 0 ? TEXT(" + 击碎盘内命柱！") : TEXT(""),
				TotalOppDmg),
			0.34f,
			bActorIsPlayer);
	}

	if (TotalOppDmg > 0)
	{
		TArray<FIntPoint> ShatteredFromDmg;
		ApplyDamageToPillars(Opponent, TotalOppDmg, ShatteredFromDmg);
		const ERelicAnimStepKind DmgStepKind = (ShatteredFromDmg.Num() > 0)
			? ERelicAnimStepKind::PillarShatter
			: ERelicAnimStepKind::PillarDamage;
		PushAnimStep(
			ERelicAnimStepKind::PillarShatter,
			ShatteredFromDmg,
			-1,
			FString::Printf(TEXT("击碎对方 %d 根命柱（剩余存活 %d/%d）"),
				TotalOppDmg, Opponent.GetIntactPillarCount(), Opponent.Pillars.Num()),
			0.34f,
			bActorIsPlayer);
	}

	if (Cap.SelfCapturedCells.Num() > 0 || Cap.ShatteredSelfPillarCells.Num() > 0 || TotalSelfDmg > 0)
	{
		MarkBoardPillarsShattered(Actor, Cap.ShatteredSelfPillarCells);
		TArray<FIntPoint> SelfShatteredFromDmg;
		if (TotalSelfDmg > 0)
		{
			ApplyDamageToPillars(Actor, TotalSelfDmg, SelfShatteredFromDmg);
		}
		TArray<FIntPoint> SelfCapHighlights = Cap.SelfCapturedCells;
		SelfCapHighlights.Append(Cap.ShatteredSelfPillarCells);
		SelfCapHighlights.Append(SelfShatteredFromDmg);

		PushAnimStep(
			ERelicAnimStepKind::CaptureStones,
			SelfCapHighlights,
			-1,
			FString::Printf(TEXT("自身产生无气自提 %d 子（己方命柱损伤 %d）"), Cap.SelfCapturedCells.Num(), TotalSelfDmg),
			0.30f,
			bActorIsPlayer);
	}

	// 3. 写入纯客观差分观测日志（绝不泄露公式文案）
	FString LogMsg = FString::Printf(TEXT("%s激发 %s%s -> %s"), *Who, *Def.CodeText, *RepeatTag, *ActionSummary);
	if (Cap.CapturedOpponentCells.Num() > 0 || ExtraOutOfBoundsOppDamage > 0 || Cap.ShatteredOpponentPillarCells.Num() > 0)
	{
		LogMsg += FString::Printf(TEXT(" | 对方提子 %d · 击碎盘柱 %d · 命柱受损 %d（余 %d/%d HP）"),
			Cap.CapturedOpponentCells.Num(),
			Cap.ShatteredOpponentPillarCells.Num(),
			TotalOppDmg,
			Opponent.GetTotalPillarHP(),
			Opponent.GetTotalPillarMaxHP());
	}
	if (Cap.SelfCapturedCells.Num() > 0 || TotalSelfDmg > 0)
	{
		LogMsg += FString::Printf(TEXT(" | 自身自提 %d · 己柱受损 %d"), Cap.SelfCapturedCells.Num(), TotalSelfDmg);
	}
	AppendLog(Def.CodeId, Tone, LogMsg);
}

void FRelicDeckMatch::CheckEndConditions()
{
	if (Status != ERelicMatchStatus::Playing) { return; }

	if (Enemy.GetIntactPillarCount() <= 0)
	{
		bHasRewindSnapshot = false;
		if (EncounterIndex >= TotalEncounters)
		{
			Status = ERelicMatchStatus::AllCleared;
			AppendLog(NAME_None, ERelicLogTone::System, FString::Printf(
				TEXT("校验体【%s】3 根命柱全部击碎！全部 3 具密室校验体已破译击穿。"), *Enemy.Name));
		}
		else
		{
			Status = ERelicMatchStatus::EncounterWon;
			AppendLog(NAME_None, ERelicLogTone::System, FString::Printf(
				TEXT("校验体【%s】3 根命柱全部击碎！可携带现有笔记进入第 %d 密室。"),
				*Enemy.Name, EncounterIndex + 1));
		}
	}
	else if (Player.GetIntactPillarCount() <= 0)
	{
		bHasRewindSnapshot = false;
		Status = ERelicMatchStatus::Defeated;
		AppendLog(NAME_None, ERelicLogTone::System, TEXT("作业员 3 根命柱全部崩溃！实验终止（考古笔记已保存，可重新挑战）。"));
	}
}

bool FRelicDeckMatch::PlayHandCard(int32 HandIndex, FIntPoint TargetCell, int32 TargetQuadrant)
{
	if (Status != ERelicMatchStatus::Playing || !Hand.IsValidIndex(HandIndex))
	{
		return false;
	}

	const FName CodeId = Hand[HandIndex];
	const FRelicCardDef* Def = FindCardDef(CodeId);
	if (!Def || Player.Energy < Def->EnergyCost)
	{
		return false;
	}
	if (!IsValidTargetForCard(CodeId, true, TargetCell, TargetQuadrant))
	{
		return false;
	}

	// 1. 先存档至单步回溯快照（包含棋盘、双方命柱与 Rng）
	LastSnapshot.Board = Board;
	LastSnapshot.Player = Player;
	LastSnapshot.Enemy = Enemy;
	LastSnapshot.DrawPile = DrawPile;
	LastSnapshot.Hand = Hand;
	LastSnapshot.DiscardPile = DiscardPile;
	LastSnapshot.TurnPlayedCards = TurnPlayedCards;
	LastSnapshot.TurnNumber = TurnNumber;
	LastSnapshot.EnemyPatternCursor = EnemyPatternCursor;
	LastSnapshot.EnemyIntentCode = EnemyIntentCode;
	LastSnapshot.EnemyIntentTargetCell = EnemyIntentTargetCell;
	LastSnapshot.EnemyIntentQuadrant = EnemyIntentQuadrant;
	LastSnapshot.Rng = Rng;
	bHasRewindSnapshot = true;

	LastAnimSteps.Empty();

	// 2. 扣能量并从手牌移至本回合已用复盘栏（结束回合后再统一进弃牌堆）
	Player.Energy -= Def->EnergyCost;
	Hand.RemoveAt(HandIndex);
	MarkCodeSeen(CodeId);

	// 3. 记录出牌前快照并执行协议逻辑（若已启用回响且非回响自身，则连续激发 2 次）
	const FRelicGoBoardSnapshot PreSnap = Board.MakeSnapshot();
	const bool bTriggerEcho = Player.bEchoNextCard && (Def->EffectKind != ERelicEffectKind::EchoResonator);
	if (bTriggerEcho)
	{
		Player.bEchoNextCard = false;
	}

	ExecuteCardEffect(*Def, true, false, TargetCell, TargetQuadrant);
	if (bTriggerEcho && Enemy.GetIntactPillarCount() > 0 && Player.GetIntactPillarCount() > 0)
	{
		ExecuteCardEffect(*Def, true, true, TargetCell, TargetQuadrant);
	}

	FRelicPlayedCardRecord PlayedRec;
	PlayedRec.CodeId = CodeId;
	PlayedRec.bActorIsPlayer = true;
	PlayedRec.PrePlaySnapshot = PreSnap;
	PlayedRec.PostPlaySnapshot = Board.MakeSnapshot();
	TurnPlayedCards.Add(MoveTemp(PlayedRec));

	CheckEndConditions();
	return true;
}

bool FRelicDeckMatch::RewindLastPlay()
{
	if (!CanRewind())
	{
		return false;
	}

	Board = LastSnapshot.Board;
	Player = LastSnapshot.Player;
	Enemy = LastSnapshot.Enemy;
	DrawPile = LastSnapshot.DrawPile;
	Hand = LastSnapshot.Hand;
	DiscardPile = LastSnapshot.DiscardPile;
	TurnPlayedCards = LastSnapshot.TurnPlayedCards;
	TurnNumber = LastSnapshot.TurnNumber;
	EnemyPatternCursor = LastSnapshot.EnemyPatternCursor;
	EnemyIntentCode = LastSnapshot.EnemyIntentCode;
	EnemyIntentTargetCell = LastSnapshot.EnemyIntentTargetCell;
	EnemyIntentQuadrant = LastSnapshot.EnemyIntentQuadrant;
	Rng = LastSnapshot.Rng;

	--RewindsRemaining;
	bHasRewindSnapshot = false;
	LastAnimSteps.Empty();

	AppendLog(NAME_None, ERelicLogTone::Rewind, FString::Printf(
		TEXT("【实验回溯】已撤回上一次激发并还原棋盘与命柱状态（观测日志与你的笔记完整保留，剩余回溯 %d 次）。"),
		RewindsRemaining));
	return true;
}

void FRelicDeckMatch::EndPlayerTurn()
{
	if (Status != ERelicMatchStatus::Playing) { return; }

	LastAnimSteps.Empty();

	// 先将上一轮左栏暂存的己方已用牌归入弃牌堆，并清空左栏旧记录
	for (const FRelicPlayedCardRecord& Rec : TurnPlayedCards)
	{
		if (Rec.bActorIsPlayer && !Rec.CodeId.IsNone())
		{
			DiscardPile.Add(Rec.CodeId);
		}
	}
	TurnPlayedCards.Empty();

	for (const FName& Id : Hand)
	{
		DiscardPile.Add(Id);
	}
	Hand.Empty();
	Player.bEchoNextCard = false;
	bHasRewindSnapshot = false;

	// 敌方回合：与玩家 100% 同源规则激发其协议（同样吃 bEchoNextCard 双发！），并保留到新回合左栏供复盘
	if (const FRelicCardDef* EnemyDef = FindCardDef(EnemyIntentCode))
	{
		MarkCodeSeen(EnemyIntentCode);
		const FRelicGoBoardSnapshot EnemyPreSnap = Board.MakeSnapshot();

		FIntPoint UseCell = EnemyIntentTargetCell;
		int32 UseQuad = EnemyIntentQuadrant;
		if (!IsValidTargetForCard(EnemyIntentCode, false, UseCell, UseQuad))
		{
			SelectEnemyIntentTarget(EnemyIntentCode, UseCell, UseQuad);
		}

		const bool bEnemyEcho = Enemy.bEchoNextCard && (EnemyDef->EffectKind != ERelicEffectKind::EchoResonator);
		if (bEnemyEcho)
		{
			Enemy.bEchoNextCard = false;
		}

		ExecuteCardEffect(*EnemyDef, false, false, UseCell, UseQuad);
		if (bEnemyEcho && Enemy.GetIntactPillarCount() > 0 && Player.GetIntactPillarCount() > 0)
		{
			ExecuteCardEffect(*EnemyDef, false, true, FIntPoint(-1, -1), -1);
		}

		FRelicPlayedCardRecord EnemyRec;
		EnemyRec.CodeId = EnemyIntentCode;
		EnemyRec.bActorIsPlayer = false;
		EnemyRec.PrePlaySnapshot = EnemyPreSnap;
		EnemyRec.PostPlaySnapshot = Board.MakeSnapshot();
		TurnPlayedCards.Add(MoveTemp(EnemyRec));
	}

	CheckEndConditions();
	if (Status != ERelicMatchStatus::Playing)
	{
		return;
	}

	// 新一轮玩家回合：能量回满、抽 5 张牌并推进敌方意图
	++TurnNumber;
	Player.Energy = Player.MaxEnergy;
	UpdateEnemyIntentForTurn();
	DrawCards(StartingHandSize);
}

FRelicCardNote& FRelicDeckMatch::GetOrCreateNote(FName CodeId)
{
	return Notes.FindOrAdd(CodeId);
}

const FRelicCardNote* FRelicDeckMatch::FindNote(FName CodeId) const
{
	return Notes.Find(CodeId);
}

void FRelicDeckMatch::SetCardGuessCategory(FName CodeId, ERelicGuessCategory Category)
{
	if (CodeId.IsNone()) { return; }
	FRelicCardNote& Note = Notes.FindOrAdd(CodeId);
	Note.bSeen = true;
	Note.GuessCategory = Category;
}

void FRelicDeckMatch::SetCardCustomName(FName CodeId, const FString& Name)
{
	if (CodeId.IsNone()) { return; }
	FRelicCardNote& Note = Notes.FindOrAdd(CodeId);
	Note.bSeen = true;
	Note.CustomName = Name;
}

void FRelicDeckMatch::SetCardCustomDesc(FName CodeId, const FString& Desc)
{
	if (CodeId.IsNone()) { return; }
	FRelicCardNote& Note = Notes.FindOrAdd(CodeId);
	Note.bSeen = true;
	Note.CustomDesc = Desc;
}

void FRelicDeckMatch::ClearAllNotes()
{
	for (TPair<FName, FRelicCardNote>& Pair : Notes)
	{
		Pair.Value.GuessCategory = ERelicGuessCategory::Unclassified;
		Pair.Value.CustomName.Empty();
		Pair.Value.CustomDesc.Empty();
	}
}

int32 FRelicDeckMatch::GetAnnotatedCount() const
{
	int32 Count = 0;
	for (const TPair<FName, FRelicCardNote>& Pair : Notes)
	{
		if (Pair.Value.HasAnyAnnotation())
		{
			++Count;
		}
	}
	return Count;
}

bool FRelicDeckMatch::RunSmokeSelfTest(FString& OutSummary)
{
	// 1. 独立验证围棋结算铁律：同时 0 气时先提非行动方，行动方存活
	{
		FRelicGoBoard B;
		// 构造角部自杀反杀：黑子在 (0,0) 缺一口气 (1,0)，白子在 (0,1) 且 (0,2) 为黑子包围
		// 在 (1,0) 放黑，(0,1) 放黑，(1,1) 放白... 构造最简场景：
		// 黑在 (0,0)，白在 (1,0) 和 (0,1) 围死 (0,0) 但白自身被黑在 (2,0)(1,1)(0,2) 围住
		B.SetCell(0, 0, ERelicGoCell::Black);
		B.SetCell(2, 0, ERelicGoCell::Black);
		B.SetCell(1, 1, ERelicGoCell::Black);
		B.SetCell(0, 2, ERelicGoCell::Black);
		B.SetCell(1, 0, ERelicGoCell::White);
		B.SetCell(0, 1, ERelicGoCell::White);
		// 白 (1,0) 仅剩 (0,0) 气；白 (0,1) 仅剩 (0,0) 气；现在假设白刚落子 (0,1)，形成双 0 气
		// 严格按行动方 Player 结算：先提黑 (0,0)，白 (1,0)(0,1) 立即重获 (0,0) 这口气而存活！
		const FRelicGoCaptureResult Cap = B.ResolveCaptures(ERelicGoTeam::Player);
		if (Cap.CapturedOpponentCells.Num() != 1
			|| Cap.SelfCapturedCells.Num() != 0
			|| B.GetCell(0, 0) != ERelicGoCell::Empty
			|| B.GetCell(1, 0) != ERelicGoCell::White
			|| B.GetCell(0, 1) != ERelicGoCell::White)
		{
			OutSummary = TEXT("Go capture priority test failed (acting team should capture opponent first)");
			return false;
		}
	}

	// 2. 验证盘内命柱被四面合围后整根击碎清除
	{
		FRelicGoBoard B;
		B.SetCell(4, 4, ERelicGoCell::EnemyPillar);
		B.SetCell(3, 4, ERelicGoCell::White);
		B.SetCell(5, 4, ERelicGoCell::White);
		B.SetCell(4, 3, ERelicGoCell::White);
		B.SetCell(4, 5, ERelicGoCell::White);
		const FRelicGoCaptureResult Cap = B.ResolveCaptures(ERelicGoTeam::Player);
		if (Cap.ShatteredOpponentPillarCells.Num() != 1
			|| Cap.ShatteredOpponentPillarCells[0] != FIntPoint(4, 4)
			|| B.GetCell(4, 4) != ERelicGoCell::Empty)
		{
			OutSummary = TEXT("Board EnemyPillar shatter-on-zero-liberty test failed");
			return false;
		}
	}

	// 3. 验证全部协议均改为点击即触发 + 100% 确定性命柱联动（零随机）
	for (const FRelicCardDef& Def : GetAllCardDefs())
	{
		if (Def.TargetMode != ERelicTargetMode::None)
		{
			OutSummary = FString::Printf(TEXT("Card %s still requires targeting"), *Def.CodeId.ToString());
			return false;
		}
	}

	// 验证 R-01/R-02/R-03/R-04/R-12/R-11 与 1-HP 命柱破碎联动
	{
		FRelicDeckMatch TestM;
		TestM.StartNewSeries(false, 42);
		const FRelicCardDef* D01 = FindCardDef(FName(TEXT("R-01")));
		const FRelicCardDef* D02 = FindCardDef(FName(TEXT("R-02")));
		const FRelicCardDef* D03 = FindCardDef(FName(TEXT("R-03")));
		const FRelicCardDef* D04 = FindCardDef(FName(TEXT("R-04")));
		const FRelicCardDef* D11 = FindCardDef(FName(TEXT("R-11")));
		const FRelicCardDef* D12 = FindCardDef(FName(TEXT("R-12")));
		if (!D01 || !D02 || !D03 || !D04 || !D11 || !D12)
		{
			OutSummary = TEXT("Missing expected card defs R-01/R-02/R-03/R-04/R-11/R-12");
			return false;
		}

		// R-01 在 (3, 3) 确定落 1 子（己 3 柱、敌 3 柱）
		TestM.ExecuteCardEffect(*D01, true, false, FIntPoint(-1, -1), -1);
		if (TestM.GetBoard().GetCell(3, 3) != ERelicGoCell::White)
		{
			OutSummary = TEXT("R-01 deterministic (OwnP=3, OppP=3) placement failed");
			return false;
		}

		// R-02 按 OwnP=3 落 3 子
		const int32 PreWhite = TestM.GetBoard().CountRegularStones(ERelicGoTeam::Player);
		TestM.ExecuteCardEffect(*D02, true, false, FIntPoint(-1, -1), -1);
		if (TestM.GetBoard().CountRegularStones(ERelicGoTeam::Player) != PreWhite + 3 || TestM.GetLastAnimSteps().Num() == 0)
		{
			OutSummary = TEXT("R-02 OwnP=3 deterministic placement failed");
			return false;
		}

		// R-03 合围敌方孤子 -> 提子并立刻击碎敌方 1 根命柱（1 HP = 1 柱：3 -> 2）
		const int32 PreEnemyPillars = TestM.GetEnemy().GetIntactPillarCount();
		TestM.ExecuteCardEffect(*D03, true, false, FIntPoint(-1, -1), -1);
		if (TestM.GetEnemy().GetIntactPillarCount() != PreEnemyPillars - 1)
		{
			OutSummary = FString::Printf(TEXT("R-03 did not shatter 1-HP enemy pillar (%d -> %d)"),
				PreEnemyPillars, TestM.GetEnemy().GetIntactPillarCount());
			return false;
		}

		TestM.ExecuteCardEffect(*D04, true, false, FIntPoint(-1, -1), -1);
		TestM.ExecuteCardEffect(*D12, true, false, FIntPoint(-1, -1), -1);
		TestM.ExecuteCardEffect(*D11, true, false, FIntPoint(-1, -1), -1);
		if (!TestM.GetPlayer().bEchoNextCard)
		{
			OutSummary = TEXT("R-11 echo flag failed");
			return false;
		}
	}

	// 验证不同随机种子下，同序列出牌的棋盘与命柱结果完全确定一致
	{
		FRelicDeckMatch DetA, DetB;
		DetA.StartNewSeries(false, 111);
		DetB.StartNewSeries(false, 999);
		const TCHAR* Codes[] = { TEXT("R-01"), TEXT("R-02"), TEXT("R-04"), TEXT("R-05"), TEXT("R-08"), TEXT("R-12") };
		for (const TCHAR* Code : Codes)
		{
			if (const FRelicCardDef* D = FindCardDef(FName(Code)))
			{
				DetA.ExecuteCardEffect(*D, true, false, FIntPoint(-1, -1), -1);
				DetB.ExecuteCardEffect(*D, true, false, FIntPoint(-1, -1), -1);
			}
		}
		if (DetA.GetBoard().MakeSnapshot().Cells != DetB.GetBoard().MakeSnapshot().Cells
			|| DetA.GetEnemy().GetIntactPillarCount() != DetB.GetEnemy().GetIntactPillarCount()
			|| DetA.GetPlayer().GetIntactPillarCount() != DetB.GetPlayer().GetIntactPillarCount())
		{
			OutSummary = TEXT("Determinism check failed across different seeds");
			return false;
		}
	}

	FRelicDeckMatch M;
	M.StartNewSeries(false, 2026);

	if (M.GetHand().Num() != StartingHandSize || M.GetDrawPile().Num() != 11)
	{
		OutSummary = FString::Printf(TEXT("Unexpected initial piles hand=%d draw=%d"), M.GetHand().Num(), M.GetDrawPile().Num());
		return false;
	}

	// 找到第一张能量足够的手牌直接点击触发
	int32 PlayIdx = INDEX_NONE;
	for (int32 i = 0; i < M.GetHand().Num(); ++i)
	{
		const FRelicCardDef* Def = FindCardDef(M.GetHand()[i]);
		if (Def && M.GetPlayer().Energy >= Def->EnergyCost)
		{
			PlayIdx = i;
			break;
		}
	}

	if (PlayIdx == INDEX_NONE)
	{
		OutSummary = TEXT("No playable hand card on Turn 1");
		return false;
	}

	const FName FirstCard = M.GetHand()[PlayIdx];
	const int32 PreEnergy = M.GetPlayer().Energy;
	const FRelicGoBoardSnapshot PreSnap = M.GetBoard().MakeSnapshot();

	if (!M.PlayHandCard(PlayIdx) || M.GetLastAnimSteps().Num() == 0)
	{
		OutSummary = FString::Printf(TEXT("Failed to play initial hand card %s"), *FirstCard.ToString());
		return false;
	}
	if (M.GetTurnPlayedCards().Num() != 1 || M.GetDiscardPile().Num() != 0 || !M.GetTurnPlayedCards()[0].bActorIsPlayer)
	{
		OutSummary = FString::Printf(TEXT("Expected 1 pending played card and 0 discards before EndTurn, got played=%d discard=%d"),
			M.GetTurnPlayedCards().Num(), M.GetDiscardPile().Num());
		return false;
	}

	M.SetCardGuessCategory(FirstCard, ERelicGuessCategory::Placement);
	M.SetCardCustomName(FirstCard, TEXT("待定测试协议"));
	M.SetCardCustomDesc(FirstCard, TEXT("围棋烟测填入的原理解析"));

	if (!M.CanRewind() || !M.RewindLastPlay())
	{
		OutSummary = TEXT("RewindLastPlay failed");
		return false;
	}

	if (M.GetHand().Num() != StartingHandSize
		|| M.GetPlayer().Energy != PreEnergy
		|| M.GetRewindsRemaining() != 0
		|| M.GetTurnPlayedCards().Num() != 0
		|| M.GetBoard().MakeSnapshot().Cells != PreSnap.Cells)
	{
		OutSummary = TEXT("Rewind did not restore board/hand/energy state");
		return false;
	}

	const FRelicCardNote* KeptNote = M.FindNote(FirstCard);
	if (!KeptNote || KeptNote->GuessCategory != ERelicGuessCategory::Placement || KeptNote->CustomName != TEXT("待定测试协议"))
	{
		OutSummary = TEXT("Player annotations lost after Rewind");
		return false;
	}

	// 再打一张牌并结束回合，验证己方牌进弃牌堆且仅敌方本回合出牌留在左栏
	M.PlayHandCard(PlayIdx);
	M.EndPlayerTurn();
	if (M.GetStatus() == ERelicMatchStatus::Playing
		&& (M.GetTurnNumber() != 2
			|| M.GetHand().Num() != StartingHandSize
			|| M.GetDiscardPile().Num() < StartingHandSize
			|| M.GetTurnPlayedCards().Num() != 1
			|| M.GetTurnPlayedCards()[0].bActorIsPlayer))
	{
		OutSummary = FString::Printf(TEXT("Turn 2 transition unexpected turn=%d hand=%d discard=%d played=%d"),
			M.GetTurnNumber(), M.GetHand().Num(), M.GetDiscardPile().Num(), M.GetTurnPlayedCards().Num());
		return false;
	}

	OutSummary = FString::Printf(
		TEXT("turn=%d playerPillars=%d enemyPillars=%d(%d/%dHP) animSteps=%d notes=%d"),
		M.GetTurnNumber(),
		M.GetPlayer().GetIntactPillarCount(),
		M.GetEnemy().GetIntactPillarCount(),
		M.GetEnemy().GetTotalPillarHP(),
		M.GetEnemy().GetTotalPillarMaxHP(),
		M.GetLastAnimSteps().Num(),
		M.GetAnnotatedCount());
	UE_LOG(LogERHall, Log, TEXT("[RelicDeckSmoke] Logic self-test OK: %s"), *OutSummary);
	return true;
}
