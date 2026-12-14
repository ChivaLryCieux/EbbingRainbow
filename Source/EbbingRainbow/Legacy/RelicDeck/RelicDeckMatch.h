// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"
#include "Legacy/RelicDeck/RelicCardTypes.h"
#include "Legacy/RelicDeck/RelicGoBoard.h"

/**
 * 科技考古 9x9 卡牌驱动围棋状态机：
 *  - 纯 C++ 规则与状态驱动（支持大厅 HUD 与无头烟测独立运行）；
 *  - 维护 9x9 围棋棋盘、外围+盘内命柱、抽牌堆 / 手牌 / 弃牌堆、
 *    3 具递进校验体、敌我 100% 同源规则、跨场保留的考古笔记、
 *    分步演播队列以及单步实验回溯快照。
 */
class EBBINGRAINBOW_API FRelicDeckMatch
{
public:
	static constexpr int32 TotalEncounters = 3;
	static constexpr int32 StartingHandSize = 5;
	static constexpr int32 MaxHandSize = 7;

	static const TArray<FRelicCardDef>& GetAllCardDefs();
	static const FRelicCardDef* FindCardDef(FName CodeId);
	static const TArray<FRelicEncounterConfig>& GetEncounters();
	static bool RunSmokeSelfTest(FString& OutSummary);

	void StartNewSeries(bool bKeepNotes = true, int32 Seed = 0);
	void StartEncounter(int32 InEncounterIdx);
	void AdvanceNextEncounter();

	bool IsValidTargetForCard(FName CodeId, bool bActorIsPlayer, FIntPoint Cell, int32 Quadrant) const;
	void GetValidTargetCells(FName CodeId, bool bActorIsPlayer, TArray<FIntPoint>& OutCells) const;

	bool PlayHandCard(int32 HandIndex, FIntPoint TargetCell = FIntPoint(-1, -1), int32 TargetQuadrant = -1);
	bool RewindLastPlay();
	void EndPlayerTurn();

	// 考古笔记读写（跨场保留）
	FRelicCardNote& GetOrCreateNote(FName CodeId);
	const FRelicCardNote* FindNote(FName CodeId) const;
	void SetCardGuessCategory(FName CodeId, ERelicGuessCategory Category);
	void SetCardCustomName(FName CodeId, const FString& Name);
	void SetCardCustomDesc(FName CodeId, const FString& Desc);
	void ClearAllNotes();
	int32 GetAnnotatedCount() const;
	int32 GetDeckCopyCount(FName CodeId) const;

	// 只读状态查询
	ERelicMatchStatus GetStatus() const { return Status; }
	int32 GetEncounterIndex() const { return EncounterIndex; }
	int32 GetTurnNumber() const { return TurnNumber; }
	int32 GetRewindsRemaining() const { return RewindsRemaining; }
	bool CanRewind() const { return Status == ERelicMatchStatus::Playing && RewindsRemaining > 0 && bHasRewindSnapshot; }

	const FRelicGoBoard& GetBoard() const { return Board; }
	const TArray<FRelicBoardAnimStep>& GetLastAnimSteps() const { return LastAnimSteps; }

	const FRelicCombatantState& GetPlayer() const { return Player; }
	const FRelicCombatantState& GetEnemy() const { return Enemy; }
	FName GetEnemyIntentCode() const { return EnemyIntentCode; }
	FIntPoint GetEnemyIntentCell() const { return EnemyIntentTargetCell; }
	int32 GetEnemyIntentQuadrant() const { return EnemyIntentQuadrant; }

	const TArray<FName>& GetDrawPile() const { return DrawPile; }
	const TArray<FName>& GetHand() const { return Hand; }
	const TArray<FName>& GetDiscardPile() const { return DiscardPile; }
	const TArray<FRelicPlayedCardRecord>& GetTurnPlayedCards() const { return TurnPlayedCards; }
	const TArray<FRelicTelemetryEntry>& GetTelemetryLog() const { return TelemetryLog; }
	const TMap<FName, FRelicCardNote>& GetNotes() const { return Notes; }

private:
	struct FRewindSnapshot
	{
		FRelicGoBoard Board;
		FRelicCombatantState Player;
		FRelicCombatantState Enemy;
		TArray<FName> DrawPile;
		TArray<FName> Hand;
		TArray<FName> DiscardPile;
		TArray<FRelicPlayedCardRecord> TurnPlayedCards;
		int32 TurnNumber = 1;
		int32 EnemyPatternCursor = 0;
		FName EnemyIntentCode = NAME_None;
		FIntPoint EnemyIntentTargetCell = FIntPoint(-1, -1);
		int32 EnemyIntentQuadrant = -1;
		FRandomStream Rng;
	};

	void BuildStartingDeck(TArray<FName>& OutDeck) const;
	void ShuffleArray(TArray<FName>& Array);
	int32 DrawCards(int32 Count);
	void MarkCodeSeen(FName CodeId);
	void AppendLog(FName RelatedCodeId, ERelicLogTone Tone, const FString& Message);
	void UpdateEnemyIntentForTurn();
	void SelectEnemyIntentTarget(FName CodeId, FIntPoint& OutCell, int32& OutQuadrant);

	void PushAnimStep(
		ERelicAnimStepKind Kind,
		const TArray<FIntPoint>& HighlightCells,
		int32 HighlightQuadrant,
		const FString& Caption,
		float Duration,
		bool bActorIsPlayer);

	void ApplyDamageToPillars(
		FRelicCombatantState& Target,
		int32 Damage,
		TArray<FIntPoint>& OutShatteredBoardPillars);

	void MarkBoardPillarsShattered(
		FRelicCombatantState& Target,
		const TArray<FIntPoint>& ShatteredCells);

	void ExecuteCardEffect(
		const FRelicCardDef& Def,
		bool bActorIsPlayer,
		bool bIsEchoRepeat,
		FIntPoint TargetCell,
		int32 TargetQuadrant);

	void CheckEndConditions();

	FRandomStream Rng;
	ERelicMatchStatus Status = ERelicMatchStatus::Playing;
	int32 EncounterIndex = 1;
	int32 TurnNumber = 1;
	int32 EnemyPatternCursor = 0;
	int32 RewindsRemaining = 1;
	bool bHasRewindSnapshot = false;

	FRelicGoBoard Board;
	TArray<FRelicBoardAnimStep> LastAnimSteps;

	FRelicCombatantState Player;
	FRelicCombatantState Enemy;
	FName EnemyIntentCode = NAME_None;
	FIntPoint EnemyIntentTargetCell = FIntPoint(-1, -1);
	int32 EnemyIntentQuadrant = -1;

	TArray<FName> DrawPile;
	TArray<FName> Hand;
	TArray<FName> DiscardPile;
	TArray<FRelicPlayedCardRecord> TurnPlayedCards;
	TArray<FRelicTelemetryEntry> TelemetryLog;
	TMap<FName, FRelicCardNote> Notes;
	FRewindSnapshot LastSnapshot;
};
