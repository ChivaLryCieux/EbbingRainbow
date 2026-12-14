// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/Legion/Units/LegionUnit.h"

#include "Core/ERAssetCatalog.h"
#include "Core/ERCollisionChannels.h"
#include "Core/ERLog.h"
#include "Legacy/Legion/Core/LegionGameMode.h"
#include "Legacy/Legion/Terrain/LegionTerrainGrid.h"

#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/BlendSpace.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "UObject/ConstructorHelpers.h"
#include "Legacy/Legion/Units/LegionUnitInternal.h"
#include "Legacy/Legion/LegionPerf.h"

#if !UE_BUILD_SHIPPING
namespace LegionLOSProbeRuntime
{
	int32 ShotsByTeam[2] = {};
	int32 BlindByTeam[2] = {};
}
#endif

static void ComputeLegionFireLineEndpoints(const FVector& FromFeet, const FVector& ToFeet, FVector& OutMuzzlePos, FVector& OutAimPos)
{
	const FVector ToVictim = (ToFeet - FromFeet).GetSafeNormal2D();
	OutMuzzlePos = FromFeet + FVector(0.0f, 0.0f, 138.0f) + ToVictim * 45.0f;
	OutAimPos = ToFeet + FVector(0.0f, 0.0f, 118.0f);
}

void ALegionUnit::ApplyPeerSeparation(float DeltaSeconds)
{
	ALegionGameMode* GM = Cast<ALegionGameMode>(GetWorld() ? GetWorld()->GetAuthGameMode() : nullptr);
	if (!GM) { return; }

	FVector Push = FVector::ZeroVector;
	const float MinSep = 680.0f;
	const float MinSepSq = MinSep * MinSep;
	const FVector MyLoc = GetActorLocation();

	auto Accumulate = [&](const TArray<TObjectPtr<ALegionUnit>>& List)
	{
		for (ALegionUnit* Other : List)
		{
			if (!Other || Other == this || Other->IsWiped()) { continue; }
			const FVector Diff = MyLoc - Other->GetActorLocation();
			const float D2 = Diff.SizeSquared2D();
			if (D2 > 1.0f && D2 < MinSepSq)
			{
				const float D = FMath::Sqrt(D2);
				const float Strength = (1.0f - D / MinSep);
				// 同队保持更干净的队列间隔, 异队交战允许稍微贴近
				const float Mul = (Other->GetTeam() == Team) ? 380.0f : 140.0f;
				Push += Diff.GetSafeNormal2D() * (Strength * Mul);
			}
		}
	};
	Accumulate(GM->GetPlayerLegions());
	Accumulate(GM->GetEnemyLegions());

	if (!Push.IsNearlyZero())
	{
		FVector Next = MyLoc + Push * DeltaSeconds;
		const float HalfE = GM->GetBattlefieldHalfExtent();
		const FVector Center = GM->GetDeployCenter();
		Next.X = FMath::Clamp(Next.X, Center.X - HalfE, Center.X + HalfE);
		Next.Y = FMath::Clamp(Next.Y, Center.Y - HalfE, Center.Y + HalfE);
		if (!TerrainGrid || !TerrainGrid->IsBuilt() || TerrainGrid->IsWalkableWorld(Next))
		{
			SetActorLocation(Next);
		}
	}
}

bool ALegionUnit::IsFriendlyBlockingFireLine(int32 SoldierIndex, const FVector2D& AimDir2D, float CheckDist, float& OutClearSideSign) const
{
	OutClearSideSign = (SoldierIndex % 2 == 0) ? 1.0f : -1.0f;
	if (!Soldiers.IsValidIndex(SoldierIndex) || AimDir2D.IsNearlyZero()) { return false; }
	TRACE_CPUPROFILER_EVENT_SCOPE(ER_Legion_FriendlyFireLine);

	const FVector2D SelfXY = Soldiers[SoldierIndex].WorldPosXY;
	const FVector2D RightDir(-AimDir2D.Y, AimDir2D.X);
	bool bBlocked = false;
	int32 LeftDensity = 0;
	int32 RightDensity = 0;

	for (int32 j = 0; j < Soldiers.Num(); ++j)
	{
		if (j == SoldierIndex || !Soldiers[j].bAlive) { continue; }
		const FVector2D Delta = Soldiers[j].WorldPosXY - SelfXY;
		const float Fwd = FVector2D::DotProduct(Delta, AimDir2D);
		const float Lat = FVector2D::DotProduct(Delta, RightDir);
		if (Fwd > 30.0f && Fwd < CheckDist)
		{
			if (FMath::Abs(Lat) < 52.0f)
			{
				bBlocked = true;
			}
			if (FMath::Abs(Lat) < 260.0f)
			{
				if (Lat >= 0.0f) { ++RightDensity; }
				else { ++LeftDensity; }
			}
		}
	}

	if (LeftDensity != RightDensity)
	{
		OutClearSideSign = (RightDensity < LeftDensity) ? 1.0f : -1.0f;
	}
	return bBlocked;
}

bool ALegionUnit::PickConflictFreeStepOffset(int32 SoldierIndex, const FVector2D& HomeWorldXY,
	float MinStepDist, float MaxRadius, const FVector2D& PreferredDir, float DirSpreadRad, FVector2D& OutOffset)
{
	if (!Soldiers.IsValidIndex(SoldierIndex)) { return false; }
	TRACE_CPUPROFILER_EVENT_SCOPE(ER_Legion_StepOffset);
	const FVector2D SelfXY = Soldiers[SoldierIndex].WorldPosXY;
	const bool bHasPref = !PreferredDir.IsNearlyZero();
	const float PrefAng = bHasPref ? FMath::Atan2(PreferredDir.Y, PreferredDir.X) : 0.0f;
	const bool bHasGrid = (TerrainGrid && TerrainGrid->IsBuilt());
	const float RefZ = GetActorLocation().Z;

	constexpr float MinClearanceSq = 124.0f * 124.0f;
	float BestScore = -MAX_FLT;
	bool bFound = false;

	for (int32 Attempt = 0; Attempt < 12; ++Attempt)
	{
		const float Ang = bHasPref
			? (PrefAng + UnitRng.FRandRange(-DirSpreadRad, DirSpreadRad))
			: UnitRng.FRandRange(0.0f, 2.0f * PI);
		const float Rad = UnitRng.FRandRange(MinStepDist * 0.65f, MaxRadius);
		const FVector2D CandOffset(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad);
		const FVector2D CandWorldXY = HomeWorldXY + CandOffset;

		const float StepDist = FVector2D::Distance(SelfXY, CandWorldXY);
		if (StepDist < MinStepDist) { continue; }
		if (bHasGrid && !TerrainGrid->IsWalkableWorld(FVector(CandWorldXY.X, CandWorldXY.Y, RefZ))) { continue; }

		float NearestPeerSq = MAX_FLT;
		if (!IsStepClearOfPeers(SoldierIndex, HomeWorldXY, CandWorldXY, NearestPeerSq)) { continue; }

		const float Score = FMath::Sqrt(FMath::Min(NearestPeerSq, 600.0f * 600.0f)) + StepDist * 0.25f;
		if (Score > BestScore)
		{
			BestScore = Score;
			OutOffset = CandOffset;
			bFound = true;
		}
	}
	return bFound;
}

bool ALegionUnit::IsStepClearOfPeers(int32 SoldierIndex, const FVector2D& HomeWorldXY,
	const FVector2D& CandWorldXY, float& OutNearestPeerSq) const
{
	constexpr float MinClearanceSq = 124.0f * 124.0f;
	OutNearestPeerSq = MAX_FLT;
	for (int32 j = 0; j < Soldiers.Num(); ++j)
	{
		if (j == SoldierIndex || !Soldiers[j].bAlive) { continue; }
		const float D2Pos = FVector2D::DistSquared(CandWorldXY, Soldiers[j].WorldPosXY);
		const float D2Goal = FVector2D::DistSquared(CandWorldXY, HomeWorldXY + Soldiers[j].MoveGoalOffsetXY);
		const float D2 = FMath::Min(D2Pos, D2Goal);
		if (D2 < MinClearanceSq) { return false; }
		OutNearestPeerSq = FMath::Min(OutNearestPeerSq, D2);
	}
	return true;
}

bool ALegionUnit::HasFireLine(const FVector& FromFeet, const FVector& ToFeet) const
{
	FVector MuzzlePos, AimPos;
	ComputeLegionFireLineEndpoints(FromFeet, ToFeet, MuzzlePos, AimPos);
	FHitResult Hit;
	FCollisionObjectQueryParams ObjParams;
	ObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LegionFireLine), false, this);
	return !(GetWorld() && GetWorld()->LineTraceSingleByObjectType(Hit, MuzzlePos, AimPos, ObjParams, Params));
}

bool ALegionUnit::PickFireLineStep(int32 SoldierIndex, const FVector2D& HomeWorldXY, const FVector& TargetFeet,
	float MaxRadius, int32& LOSBudget, FVector2D& OutOffset, bool& bOutVisible)
{
	if (!Soldiers.IsValidIndex(SoldierIndex)) { return false; }
	const FLegionSoldier& S = Soldiers[SoldierIndex];
	const bool bHasGrid = (TerrainGrid && TerrainGrid->IsBuilt());
	const FVector2D ToTarget2D = FVector2D(TargetFeet.X - S.WorldPosXY.X, TargetFeet.Y - S.WorldPosXY.Y).GetSafeNormal();
	const float BaseAng = FMath::Atan2(ToTarget2D.Y, ToTarget2D.X);
	struct FCand { FVector2D Offset; FVector2D World; FVector Feet; float Score; bool operator<(const FCand& O) const { return Score > O.Score; } };
	TArray<FCand> Cands;
	for (int32 Attempt = 0; Attempt < 10; ++Attempt)
	{
		const float Spread = (Attempt < 7) ? FMath::DegreesToRadians(70.0f) : FMath::DegreesToRadians(150.0f);
		const float Ang = BaseAng + UnitRng.FRandRange(-Spread, Spread);
		const float Rad = UnitRng.FRandRange(80.0f, MaxRadius);
		const FVector2D Offset(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad);
		const FVector2D WorldXY = HomeWorldXY + Offset;
		if (bHasGrid && !TerrainGrid->IsWalkableWorld(FVector(WorldXY.X, WorldXY.Y, GetActorLocation().Z))) { continue; }
		float NearestSq = 0.0f;
		if (!IsStepClearOfPeers(SoldierIndex, HomeWorldXY, WorldXY, NearestSq)) { continue; }
		float CandZ = S.WorldZ;
		if (bHasGrid) { TerrainGrid->SampleHeightBilinear(FVector(WorldXY.X, WorldXY.Y, GetActorLocation().Z), CandZ); }
		const float StepDist = FVector2D::Distance(S.WorldPosXY, WorldXY);
		const float Progress = FVector2D::DotProduct(WorldXY - S.WorldPosXY, ToTarget2D);
		const float Score = (CandZ - S.WorldZ) * 1.0f + Progress * 0.35f - StepDist * 0.15f;
		Cands.Add({Offset, WorldXY, FVector(WorldXY.X, WorldXY.Y, CandZ), Score});
	}
	if (Cands.Num() == 0) { return false; }
	Cands.Sort();
	int32 Tested = 0;
	bOutVisible = false;
	OutOffset = Cands[0].Offset;
	for (const FCand& C : Cands)
	{
		if (Tested >= 3 || LOSBudget <= 0) { break; }
		--LOSBudget; ++Tested;
		if (HasFireLine(C.Feet, TargetFeet))
		{
			OutOffset = C.Offset;
			bOutVisible = true;
			break;
		}
	}
	return true;
}

int32 ALegionUnit::PickSoldierCombatTarget(FLegionSoldier& S, int32 SoldierIndex, ALegionUnit* Foe, bool bForceReselect, FVector& OutTargetFeet, int32& LOSBudget)
{
	if (!Foe || Foe->IsWiped() || Foe->GetAliveCount() <= 0)
	{
		S.AssignedTargetSoldier = INDEX_NONE;
		return INDEX_NONE;
	}

	if (!bForceReselect && S.TargetReselectTimer > 0.0f && S.AssignedTargetSoldier != INDEX_NONE)
	{
		if (Foe->GetAliveSoldierFeet(S.AssignedTargetSoldier, OutTargetFeet))
		{
			return S.AssignedTargetSoldier;
		}
	}

	struct FTargetCand
	{
		int32 Idx = INDEX_NONE;
		FVector Feet = FVector::ZeroVector;
		float Score = MAX_FLT;
		bool bTested = false;
		bool bVisible = false;
		bool operator<(const FTargetCand& Other) const { return Score < Other.Score; }
	};

	const FVector SelfFeet(S.WorldPosXY.X, S.WorldPosXY.Y, S.WorldZ);
	TArray<FTargetCand> Cands;
	for (int32 Attempt = 0; Attempt < 6; ++Attempt)
	{
		const int32 Cand = Foe->PickRandomAliveSoldier();
		if (Cand == INDEX_NONE) { break; }
		FVector Feet;
		if (!Foe->GetAliveSoldierFeet(Cand, Feet)) { continue; }
		const float Dist = FVector2D::Distance(S.WorldPosXY, FVector2D(Feet.X, Feet.Y));
		const float Score = Dist + UnitRng.FRandRange(0.0f, 380.0f);
		Cands.Add({Cand, Feet, Score, false, false});
	}
	if (Cands.Num() == 0)
	{
		S.AssignedTargetSoldier = INDEX_NONE;
		return INDEX_NONE;
	}
	Cands.Sort();

	int32 ChosenPos = 0;
	int32 TestedCount = 0;
	for (int32 C = 0; C < Cands.Num() && TestedCount < 2 && LOSBudget > 0; ++C)
	{
		--LOSBudget;
		++TestedCount;
		Cands[C].bTested = true;
		Cands[C].bVisible = HasFireLine(SelfFeet, Cands[C].Feet);
		if (Cands[C].bVisible)
		{
			ChosenPos = C;
			break;
		}
	}

	const FTargetCand& Chosen = Cands[ChosenPos];
	OutTargetFeet = Chosen.Feet;
	S.AssignedTargetSoldier = Chosen.Idx;
	S.TargetReselectTimer = UnitRng.FRandRange(3.2f, 5.5f);
	if (Chosen.bTested)
	{
		S.bLOSValid = true;
		S.bTargetVisible = Chosen.bVisible;
		S.LOSTargetUnit = Foe;
		S.LOSTargetSoldier = Chosen.Idx;
		S.LOSCheckTimer = UnitRng.FRandRange(0.35f, 0.55f);
	}
	else
	{
		S.bLOSValid = false;
	}
	(void)SoldierIndex;
	return Chosen.Idx;
}

void ALegionUnit::UpdateSoldiersMicroAI(float DeltaSeconds, float Now, ALegionGameMode* GM)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(ER_Legion_MicroAI);
	LegionPerf::FScope PerfScope(LegionPerf::Get().MicroAIMs);
	const FVector LegionLoc = GetActorLocation();
	const FVector FwdVec = GetFacingVector();
	const FVector2D Fwd2D(FwdVec.X, FwdVec.Y);
	const bool bBattleStarted = (GM && GM->IsBattleStarted());
	const bool bLegionMoving = (State == ELegionState::Moving);

	// 目标敌团 (优先显式 AttackTarget, 其次自动射程内目标)
	ALegionUnit* PrimaryFoe = AttackTarget.Get();
	if (PrimaryFoe && PrimaryFoe->IsWiped()) { PrimaryFoe = nullptr; }
	ALegionUnit* AutoFoe = CachedFireTarget.Get();
	if (AutoFoe && AutoFoe->IsWiped()) { AutoFoe = nullptr; }
	ALegionUnit* AimFoe = PrimaryFoe ? PrimaryFoe : AutoFoe;

	// 团级自动开火扫描 (战前不扫描、不开火)
	if (bBattleStarted && !bWiped && AliveCount > 0)
	{
		FireScanTimer -= DeltaSeconds;
		if (FireScanTimer <= 0.0f)
		{
			FireScanTimer = 0.35f;
			CachedFireTarget = nullptr;
			const TArray<TObjectPtr<ALegionUnit>>& Foes =
				(Team == ELegionTeam::Player) ? GM->GetEnemyLegions() : GM->GetPlayerLegions();
			const float MaxScanD2 = FMath::Square(ArchetypeStats.EngageRange + 200.0f);
			float BestScore = MAX_FLT;
			for (ALegionUnit* F : Foes)
			{
				if (!F || F->IsWiped()) { continue; }
				const float D2 = FVector::DistSquared2D(LegionLoc, F->GetActorLocation());
				if (D2 > MaxScanD2) { continue; }
				const FVector ScanFrom = LegionLoc + FVector(0.0f, 0.0f, 150.0f);
				const FVector ScanTo = F->GetActorLocation() + FVector(0.0f, 0.0f, 110.0f);
				FHitResult ScanHit;
				FCollisionObjectQueryParams ScanObjParams;
				ScanObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
				FCollisionQueryParams ScanParams(SCENE_QUERY_STAT(LegionFireLine), false, this);
				ScanParams.AddIgnoredActor(F);
				const bool bBlocked = GetWorld() && GetWorld()->LineTraceSingleByObjectType(ScanHit, ScanFrom, ScanTo, ScanObjParams, ScanParams);
				const float Score = D2 * (bBlocked ? 2.25f : 1.0f);
				if (Score < BestScore) { BestScore = Score; CachedFireTarget = F; }
			}
			AutoFoe = CachedFireTarget.Get();
			if (!AimFoe) { AimFoe = AutoFoe; }
		}
	}

	const float Cadence = FMath::Max(0.5f, ArchetypeStats.VolleyInterval);
	constexpr float BulletSpeed = 5200.0f;
	const float MaxTetherRadius = bLegionMoving ? 520.0f : 360.0f;
	const bool bHasGrid = (TerrainGrid && TerrainGrid->IsBuilt());
	// 限制运动学与贴地积分单步时长, 防止截图/GC 卡顿帧引发大跨度瞬移与 Z 跃变
	const float MotionDt = FMath::Min(DeltaSeconds, 0.035f);
	int32 GroundTracesThisTick = 0;
	int32 LOSBudgetThisTick = 12;
	int32 PathRequestsThisTick = 0;
	int32 LOSSamplesThisTick = 0;
	int32 LOSVisibleThisTick = 0;
	for (int32 i = 0; i < Soldiers.Num(); ++i)
	{
		FLegionSoldier& S = Soldiers[i];
		if (!S.bAlive) { continue; }

		// 1. 衰减压制、枪械微后坐力与反应延迟
		S.Suppression = FMath::Max(0.0f, S.Suppression - DeltaSeconds * 0.28f);
		S.FireRecoilAlpha = FMath::Max(0.0f, S.FireRecoilAlpha - DeltaSeconds * 6.0f);
		if (S.TargetReselectTimer > 0.0f) { S.TargetReselectTimer -= DeltaSeconds; }

		if (S.PerceivedAlertness != Alertness)
		{
			S.ReactionDelay -= DeltaSeconds;
			if (S.ReactionDelay <= 0.0f)
			{
				S.PerceivedAlertness = Alertness;
				S.StateTimer = FMath::Min(S.StateTimer, 0.35f);
			}
		}

		// 2. 个体张望偏角刷新 (拉长周期, 彻底消除高频摇头抖动)
		S.GlanceTimer -= DeltaSeconds;
		if (S.GlanceTimer <= 0.0f)
		{
			if (S.PerceivedAlertness == ELegionAlertness::Relaxed)
			{
				S.GlanceTimer = UnitRng.FRandRange(3.0f, 6.5f);
				S.GlanceYawOffset = UnitRng.FRandRange(-36.0f, 36.0f);
			}
			else if (S.PerceivedAlertness == ELegionAlertness::Alert)
			{
				S.GlanceTimer = UnitRng.FRandRange(2.4f, 4.8f);
				S.GlanceYawOffset = UnitRng.FRandRange(-24.0f, 24.0f);
			}
			else
			{
				S.GlanceTimer = 3.0f;
				S.GlanceYawOffset = 0.0f;
			}
		}

		// 3. 微状态机转换 (槽位不再随军团扇面扫视整体旋转, 避免旋转木马拖拽)
		S.StateTimer -= DeltaSeconds;
		const FVector2D HomeWorldXY(LegionLoc.X + S.HomeOffset.X, LegionLoc.Y + S.HomeOffset.Y);

		int32 TargetSoldierIdx = INDEX_NONE;
		FVector TargetFeet = FVector::ZeroVector;
		bool bHasSoldierTarget = false;
		if (bBattleStarted && AimFoe)
		{
			S.LOSForceReselectTimer = FMath::Max(0.0f, S.LOSForceReselectTimer - DeltaSeconds);
			if (S.LOSHoldTimer > 0.0f)
			{
				S.LOSHoldTimer = FMath::Max(0.0f, S.LOSHoldTimer - DeltaSeconds);
				if (S.LOSHoldTimer <= 0.0f) { S.LOSSeekFails = 0; }
			}
			const bool bForceLOSReselect = (S.NoLOSTime > 1.0f && S.LOSForceReselectTimer <= 0.0f);
			TargetSoldierIdx = PickSoldierCombatTarget(S, i, AimFoe, bForceLOSReselect, TargetFeet, LOSBudgetThisTick);
			if (bForceLOSReselect) { S.LOSForceReselectTimer = 1.0f; S.NoLOSTime = 0.0f; }
			bHasSoldierTarget = (TargetSoldierIdx != INDEX_NONE);
		}

		FVector2D AimDir2D = Fwd2D;
		float DistToTarget = MAX_FLT;
		if (bHasSoldierTarget)
		{
			const FVector2D DeltaT = FVector2D(TargetFeet.X, TargetFeet.Y) - S.WorldPosXY;
			DistToTarget = DeltaT.Size();
			if (DistToTarget > 1.0f) { AimDir2D = DeltaT / DistToTarget; }
		}

		bool bTargetVisibleNow = false;
		if (bHasSoldierTarget && DistToTarget <= ArchetypeStats.EngageRange + 400.0f)
		{
			const bool bCacheMatches = (S.LOSTargetUnit.Get() == AimFoe && S.LOSTargetSoldier == TargetSoldierIdx);
			if (!bCacheMatches)
			{
				S.bLOSValid = false;
				S.LOSCheckTimer = 0.0f;
			}
			if (S.LOSCheckTimer <= 0.0f)
			{
				if (LOSBudgetThisTick > 0)
				{
					--LOSBudgetThisTick;
					S.bTargetVisible = HasFireLine(FVector(S.WorldPosXY.X, S.WorldPosXY.Y, S.WorldZ), TargetFeet);
					S.bLOSValid = true;
					S.LOSTargetUnit = AimFoe;
					S.LOSTargetSoldier = TargetSoldierIdx;
					S.LOSCheckTimer = UnitRng.FRandRange(0.35f, 0.55f);
				}
			}
			else
			{
				S.LOSCheckTimer -= DeltaSeconds;
			}
			bTargetVisibleNow = (S.bLOSValid && S.LOSTargetUnit.Get() == AimFoe && S.LOSTargetSoldier == TargetSoldierIdx && S.bTargetVisible);
			if (S.bLOSValid && !bTargetVisibleNow) { S.NoLOSTime += DeltaSeconds; }
			else { S.NoLOSTime = 0.0f; }
			if (bTargetVisibleNow) { S.LOSSeekFails = 0; S.LOSHoldTimer = 0.0f; }
			if (S.bLOSValid && DistToTarget <= ArchetypeStats.EngageRange + 150.0f)
			{
				++LOSSamplesThisTick;
				if (bTargetVisibleNow) { ++LOSVisibleThisTick; }
			}
		}
		else
		{
			S.bLOSValid = false;
			S.NoLOSTime = 0.0f;
		}

		auto EnterPlantedState = [&](ELegionSoldierState NewState, float MinSec, float MaxSec)
		{
			S.SoldierState = NewState;
			S.StateTimer = UnitRng.FRandRange(MinSec, MaxSec);
		};

		auto TryBeginStep = [&](ELegionSoldierState StepState, float MinStepDist, float MaxRadius,
			const FVector2D& PrefDir, float SpreadRad, float MinSec, float MaxSec) -> bool
		{
			FVector2D ChosenOffset = S.MoveGoalOffsetXY;
			if (!PickConflictFreeStepOffset(i, HomeWorldXY, MinStepDist, MaxRadius, PrefDir, SpreadRad, ChosenOffset))
			{
				return false;
			}
			S.SoldierState = StepState;
			S.MoveGoalOffsetXY = ChosenOffset;
			S.TacticalOffsetXY = ChosenOffset;
			const FVector2D StepVec = (HomeWorldXY + ChosenOffset) - S.WorldPosXY;
			if (StepVec.SizeSquared() > 25.0f)
			{
				S.StepFacingYaw = FMath::RadiansToDegrees(FMath::Atan2(StepVec.Y, StepVec.X));
			}
			S.StateTimer = UnitRng.FRandRange(MinSec, MaxSec);
			return true;
		};

		auto TryBeginFireLineStep = [&](float MinSec, float MaxSec) -> bool
		{
			FVector2D ChosenOffset = S.MoveGoalOffsetXY;
			bool bVerifiedVisible = false;
			if (!bHasSoldierTarget || !PickFireLineStep(i, HomeWorldXY, TargetFeet,
				FMath::Max(120.0f, MaxTetherRadius - 60.0f), LOSBudgetThisTick, ChosenOffset, bVerifiedVisible))
			{
				return false;
			}
			S.SoldierState = ELegionSoldierState::SeekingFireLine;
			S.MoveGoalOffsetXY = ChosenOffset;
			S.TacticalOffsetXY = ChosenOffset;
			S.bFireLineStepVerified = bVerifiedVisible;
			const FVector2D StepVec = (HomeWorldXY + ChosenOffset) - S.WorldPosXY;
			if (StepVec.SizeSquared() > 25.0f)
			{
				S.StepFacingYaw = FMath::RadiansToDegrees(FMath::Atan2(StepVec.Y, StepVec.X));
			}
			S.StateTimer = UnitRng.FRandRange(MinSec, MaxSec);
			return true;
		};

		if (bLegionMoving && (!bHasSoldierTarget || DistToTarget > ArchetypeStats.EngageRange * 0.98f))
		{
			S.SoldierState = ELegionSoldierState::FormationMarch;
			S.MoveGoalOffsetXY = FVector2D::ZeroVector;
			S.TacticalOffsetXY = FVector2D::ZeroVector;
		}
		else if (bBattleStarted && S.PerceivedAlertness == ELegionAlertness::Combat && bHasSoldierTarget)
		{
			float ClearSideSign = 1.0f;
			const bool bBlocked = IsFriendlyBlockingFireLine(i, AimDir2D, 340.0f, ClearSideSign);
			const bool bTooFar = (DistToTarget > ArchetypeStats.EngageRange * 0.94f);
			const bool bNoLOS = (S.bLOSValid && S.LOSTargetUnit.Get() == AimFoe && S.LOSTargetSoldier == TargetSoldierIdx && !bTargetVisibleNow);
			const FVector2D SideDir(-AimDir2D.Y, AimDir2D.X);

			if (S.SoldierState != ELegionSoldierState::SeekingFireLine
				&& S.SoldierState != ELegionSoldierState::CombatAimFire
				&& S.SoldierState != ELegionSoldierState::CombatSkirmish)
			{
				if (bBlocked || bTooFar || bNoLOS)
				{
					bool bBeganStep = false;
					if (bNoLOS && !bTooFar)
					{
						bBeganStep = TryBeginFireLineStep(1.4f, 2.6f);
					}
					else
					{
						const FVector2D Pref = bTooFar ? AimDir2D : (SideDir * ClearSideSign + AimDir2D * 0.45f).GetSafeNormal();
						bBeganStep = TryBeginStep(ELegionSoldierState::SeekingFireLine, 80.0f, 240.0f, Pref, 0.55f, 1.4f, 2.4f);
					}
					if (!bBeganStep)
					{
						EnterPlantedState(ELegionSoldierState::CombatAimFire, 1.8f, 3.2f);
					}
				}
				else
				{
					EnterPlantedState(ELegionSoldierState::CombatAimFire, 1.8f, 3.4f);
				}
				S.BurstShotsLeft = UnitRng.RandRange(3, 6);
			}

			if (S.Suppression >= 0.65f && S.SoldierState != ELegionSoldierState::CombatSkirmish)
			{
				// 侧前/侧后斜向滑步避开 ±180 正后方接缝
				const FVector2D Pref = (SideDir * ClearSideSign - AimDir2D * 0.35f).GetSafeNormal();
				if (TryBeginStep(ELegionSoldierState::CombatSkirmish, 85.0f, 240.0f, Pref, 0.50f, 1.4f, 2.3f))
				{
					S.Suppression = 0.25f;
				}
				else
				{
					S.Suppression = 0.25f;
				}
			}
			else if (S.SoldierState == ELegionSoldierState::SeekingFireLine || S.SoldierState == ELegionSoldierState::CombatSkirmish)
			{
				const FVector2D GoalWorldXY = HomeWorldXY + S.MoveGoalOffsetXY;
				if (FVector2D::Distance(S.WorldPosXY, GoalWorldXY) <= 22.0f || S.StateTimer <= 0.0f)
				{
					const bool bWasSeekingFireLine = (S.SoldierState == ELegionSoldierState::SeekingFireLine);
					if (bWasSeekingFireLine)
					{
						S.LOSCheckTimer = 0.0f;
						bool bStillVisible = bTargetVisibleNow;
						if (bHasSoldierTarget && LOSBudgetThisTick > 0)
						{
							--LOSBudgetThisTick;
							bStillVisible = HasFireLine(FVector(S.WorldPosXY.X, S.WorldPosXY.Y, S.WorldZ), TargetFeet);
							S.bLOSValid = true;
							S.bTargetVisible = bStillVisible;
							S.LOSTargetUnit = AimFoe;
							S.LOSTargetSoldier = TargetSoldierIdx;
							S.LOSCheckTimer = UnitRng.FRandRange(0.35f, 0.55f);
						}
						if (!S.bFireLineStepVerified && !bStillVisible) { ++S.LOSSeekFails; }
						if (S.LOSSeekFails >= 2)
						{
							EnterPlantedState(ELegionSoldierState::CombatAimFire, 2.0f, 3.0f);
							S.LOSHoldTimer = S.StateTimer;
						}
						else
						{
							EnterPlantedState(ELegionSoldierState::CombatAimFire, 1.8f, 3.6f);
						}
					}
					else
					{
						EnterPlantedState(ELegionSoldierState::CombatAimFire, 1.8f, 3.6f);
					}
					S.BurstShotsLeft = UnitRng.RandRange(3, 6);
				}
			}
			else if (S.SoldierState == ELegionSoldierState::CombatAimFire && S.NoLOSTime > 0.6f && S.LOSHoldTimer <= 0.0f)
			{
				TryBeginFireLineStep(1.4f, 2.6f);
			}
			else if (S.StateTimer <= 0.0f) // CombatAimFire 结束周期
			{
				if (S.BurstShotsLeft <= 0)
				{
					const float RandSide = (UnitRng.FRand() < 0.5f) ? 1.0f : -1.0f;
					const FVector2D Pref = (SideDir * RandSide - AimDir2D * 0.25f).GetSafeNormal();
					if (TryBeginStep(ELegionSoldierState::CombatSkirmish, 85.0f, 240.0f, Pref, 0.55f, 1.4f, 2.4f))
					{
						S.BurstShotsLeft = UnitRng.RandRange(3, 6);
					}
					else
					{
						EnterPlantedState(ELegionSoldierState::CombatAimFire, 1.6f, 3.0f);
						S.BurstShotsLeft = UnitRng.RandRange(3, 6);
					}
				}
				else if (bBlocked || bTooFar || bNoLOS)
				{
					bool bBeganStep = false;
					if (bNoLOS && !bTooFar)
					{
						bBeganStep = TryBeginFireLineStep(1.4f, 2.6f);
					}
					else
					{
						const FVector2D Pref = bTooFar ? AimDir2D : (SideDir * ClearSideSign + AimDir2D * 0.45f).GetSafeNormal();
						bBeganStep = TryBeginStep(ELegionSoldierState::SeekingFireLine, 80.0f, 240.0f, Pref, 0.55f, 1.4f, 2.4f);
					}
					if (!bBeganStep)
					{
						EnterPlantedState(ELegionSoldierState::CombatAimFire, 1.5f, 2.8f);
					}
				}
				else
				{
					EnterPlantedState(ELegionSoldierState::CombatAimFire, 1.6f, 3.0f);
				}
			}
		}
		else if (S.PerceivedAlertness == ELegionAlertness::Alert || (bBattleStarted && S.PerceivedAlertness == ELegionAlertness::Combat))
		{
			if (S.SoldierState != ELegionSoldierState::AlertScan && S.SoldierState != ELegionSoldierState::AlertPatrolStep)
			{
				if (UnitRng.FRand() < 0.35f)
				{
					if (!TryBeginStep(ELegionSoldierState::AlertPatrolStep, 75.0f, 145.0f, FVector2D::ZeroVector, PI, 1.4f, 2.4f))
					{
						EnterPlantedState(ELegionSoldierState::AlertScan, 2.2f, 4.5f);
					}
				}
				else
				{
					EnterPlantedState(ELegionSoldierState::AlertScan, 2.2f, 4.5f);
				}
			}
			else if (S.SoldierState == ELegionSoldierState::AlertPatrolStep)
			{
				const FVector2D GoalWorldXY = HomeWorldXY + S.MoveGoalOffsetXY;
				if (FVector2D::Distance(S.WorldPosXY, GoalWorldXY) <= 20.0f || S.StateTimer <= 0.0f)
				{
					EnterPlantedState(ELegionSoldierState::AlertScan, 2.4f, 4.8f);
				}
			}
			else if (S.StateTimer <= 0.0f) // AlertScan
			{
				if (UnitRng.FRand() < 0.36f * S.TraitRestlessness)
				{
					if (!TryBeginStep(ELegionSoldierState::AlertPatrolStep, 75.0f, 145.0f, FVector2D::ZeroVector, PI, 1.4f, 2.4f))
					{
						EnterPlantedState(ELegionSoldierState::AlertScan, 2.2f, 4.2f);
					}
				}
				else
				{
					EnterPlantedState(ELegionSoldierState::AlertScan, 2.2f, 4.5f);
				}
			}
		}
		else // Relaxed
		{
			if (S.SoldierState != ELegionSoldierState::RelaxedIdle && S.SoldierState != ELegionSoldierState::RelaxedWander)
			{
				if (UnitRng.FRand() < 0.38f)
				{
					const float MaxR = bBattleStarted ? 150.0f : 110.0f;
					if (!TryBeginStep(ELegionSoldierState::RelaxedWander, 72.0f, MaxR, FVector2D::ZeroVector, PI, 1.6f, 2.8f))
					{
						EnterPlantedState(ELegionSoldierState::RelaxedIdle, 2.5f, 5.5f);
					}
				}
				else
				{
					EnterPlantedState(ELegionSoldierState::RelaxedIdle, 2.5f, 5.5f);
				}
			}
			else if (S.SoldierState == ELegionSoldierState::RelaxedWander)
			{
				const FVector2D GoalWorldXY = HomeWorldXY + S.MoveGoalOffsetXY;
				if (FVector2D::Distance(S.WorldPosXY, GoalWorldXY) <= 18.0f || S.StateTimer <= 0.0f)
				{
					EnterPlantedState(ELegionSoldierState::RelaxedIdle, 2.6f, 5.6f);
				}
			}
			else if (S.StateTimer <= 0.0f) // RelaxedIdle
			{
				if (UnitRng.FRand() < 0.45f * S.TraitRestlessness)
				{
					const float MaxR = bBattleStarted ? 150.0f : 110.0f;
					if (!TryBeginStep(ELegionSoldierState::RelaxedWander, 72.0f, MaxR, FVector2D::ZeroVector, PI, 1.6f, 2.8f))
					{
						EnterPlantedState(ELegionSoldierState::RelaxedIdle, 2.5f, 5.2f);
					}
				}
				else
				{
					EnterPlantedState(ELegionSoldierState::RelaxedIdle, 2.5f, 5.5f);
				}
			}
		}

		// 4. 严格区分「驻立锁脚」vs「有目的迈步」二元运动学
		const bool bPlanted = (S.SoldierState == ELegionSoldierState::RelaxedIdle
			|| S.SoldierState == ELegionSoldierState::AlertScan
			|| S.SoldierState == ELegionSoldierState::CombatAimFire);

		FVector2D DesiredVel = FVector2D::ZeroVector;
		FVector2D TargetWorldXY = HomeWorldXY + S.MoveGoalOffsetXY;
		if (!bPlanted)
		{
			float MaxSoldierSpeed = 120.0f;
			switch (S.SoldierState)
			{
			case ELegionSoldierState::RelaxedWander:   MaxSoldierSpeed = 115.0f; break;
			case ELegionSoldierState::AlertPatrolStep: MaxSoldierSpeed = 135.0f; break;
			case ELegionSoldierState::SeekingFireLine: MaxSoldierSpeed = 215.0f; break;
			case ELegionSoldierState::CombatSkirmish:  MaxSoldierSpeed = 220.0f; break;
			case ELegionSoldierState::FormationMarch:
			{
				MaxSoldierSpeed = MoveSpeed * DirectiveSpeedMul * 1.12f;
				const FVector2D GentleNoise = LegionUnitInternal::SampleWanderNoise(Now, S.NoiseSeedX, S.NoiseSeedY, 0.12f);
				TargetWorldXY = HomeWorldXY + GentleNoise * 38.0f;
				break;
			}
			default: break;
			}

			const FVector2D ToTarget = TargetWorldXY - S.WorldPosXY;
			const float DistToDesired = ToTarget.Size();
			if (DistToDesired > 10.0f)
			{
				const float Ramp = FMath::Clamp((DistToDesired - 10.0f) / 65.0f, 0.25f, 1.0f);
				DesiredVel = (ToTarget / DistToDesired) * (MaxSoldierSpeed * Ramp * S.TraitPlayRate);
			}
			else if (bLegionMoving)
			{
				const float Lag = FVector2D::Distance(HomeWorldXY, S.WorldPosXY);
				if (Lag > 120.0f)
				{
					DesiredVel = (HomeWorldXY - S.WorldPosXY).GetSafeNormal() * MoveSpeed * 1.2f;
				}
			}

			// 仅对移动中士兵施加柔和切向/防重叠绕行 (绝不推挤驻立士兵双脚)
			if (!DesiredVel.IsNearlyZero(10.0f))
			{
				TRACE_CPUPROFILER_EVENT_SCOPE(ER_Legion_LocalAvoidance);
				const FVector2D MoveDir = DesiredVel.GetSafeNormal();
				const FVector2D RightMove(-MoveDir.Y, MoveDir.X);
				constexpr float AvoidRadius = 110.0f;
				constexpr float AvoidSq = AvoidRadius * AvoidRadius;
				for (int32 j = 0; j < Soldiers.Num(); ++j)
				{
					if (j == i || !Soldiers[j].bAlive) { continue; }
					const FVector2D ToPeer = Soldiers[j].WorldPosXY - S.WorldPosXY;
					const float D2 = ToPeer.SizeSquared();
					if (D2 > 1.0f && D2 < AvoidSq)
					{
						const float FwdProj = FVector2D::DotProduct(ToPeer, MoveDir);
						if (FwdProj > -15.0f)
						{
							const float D = FMath::Sqrt(D2);
							const float LatProj = FVector2D::DotProduct(ToPeer, RightMove);
							const float AwaySign = (LatProj >= 0.0f) ? -1.0f : 1.0f;
							DesiredVel += RightMove * (AwaySign * (1.0f - D / AvoidRadius) * 140.0f);
						}
					}
				}
			}
		}

		// 超出编队半径时不瞬移, 改为强制追队速度; 它优先于一切微观状态目标
		if (FVector2D::Distance(S.WorldPosXY, HomeWorldXY) > MaxTetherRadius)
		{
			TargetWorldXY = HomeWorldXY;
			DesiredVel = (HomeWorldXY - S.WorldPosXY).GetSafeNormal()
				* FMath::Max(MoveSpeed * DirectiveSpeedMul * 1.6f, 300.0f);
		}

		// 个体绕行路径: 直线被不可通行地形反复挡住时, 用低迭代上限的栅格 A* 找局部路径
		S.PathCooldown = FMath::Max(0.0f, S.PathCooldown - DeltaSeconds);
		const FVector2D PathGoalNow = TargetWorldXY;
		if (S.PathXY.Num() > 0 && FVector2D::Distance(S.PathGoalXY, PathGoalNow) > 300.0f)
		{
			S.PathXY.Reset();
			S.PathIdx = 0;
		}
		if (S.PathXY.Num() > 0 && !DesiredVel.IsNearlyZero(1.0f))
		{
			while (S.PathIdx < S.PathXY.Num() && FVector2D::Distance(S.WorldPosXY, S.PathXY[S.PathIdx]) <= 70.0f)
			{
				++S.PathIdx;
			}
			if (S.PathIdx >= S.PathXY.Num())
			{
				S.PathXY.Reset();
				S.PathIdx = 0;
			}
			else
			{
				const FVector2D ToWaypoint = S.PathXY[S.PathIdx] - S.WorldPosXY;
				if (!ToWaypoint.IsNearlyZero(1.0f))
				{
					DesiredVel = ToWaypoint.GetSafeNormal() * DesiredVel.Size();
				}
			}
		}
		if (S.PathXY.Num() == 0 && S.DetourTime > 0.35f && S.PathCooldown <= 0.0f && bHasGrid && PathRequestsThisTick < 2)
		{
			++PathRequestsThisTick;
			TArray<FVector> PathWorld;
			const FVector StartWorld(S.WorldPosXY.X, S.WorldPosXY.Y, S.WorldZ);
			const FVector GoalWorld(PathGoalNow.X, PathGoalNow.Y, LegionLoc.Z);
			if (TerrainGrid->FindPath(StartWorld, GoalWorld, PathWorld, 2500))
			{
				const bool bUsefulPath = (PathWorld.Num() >= 2)
					|| (PathWorld.Num() == 1 && FVector2D::Distance(FVector2D(PathWorld[0].X, PathWorld[0].Y), PathGoalNow) > 5.0f);
				if (bUsefulPath)
				{
					S.PathXY.Reset();
					for (const FVector& P : PathWorld) { S.PathXY.Add(FVector2D(P.X, P.Y)); }
					S.PathIdx = 0;
					S.PathGoalXY = PathGoalNow;
					S.PathCooldown = 1.0f;
					S.DetourTime = 0.0f;
				}
				else
				{
					S.PathCooldown = 2.0f;
				}
			}
			else
			{
				S.PathCooldown = 2.0f;
			}
		}

		const float VelInterp = bPlanted ? 11.0f : (bLegionMoving ? 7.5f : 6.0f);
		S.WorldVelXY = FMath::Vector2DInterpTo(S.WorldVelXY, DesiredVel, MotionDt, VelInterp);
		if (bPlanted && DesiredVel.IsNearlyZero(0.5f) && S.WorldVelXY.SizeSquared() < 36.0f)
		{
			S.WorldVelXY = FVector2D::ZeroVector;
		}

		bool bDirectDesiredStepWalkable = true;
		if (!S.WorldVelXY.IsNearlyZero(0.5f))
		{
			const FVector2D FullStep = S.WorldVelXY * MotionDt;
			const float FullStepLen = FullStep.Size();
			const FVector2D DesiredNextXY = S.WorldPosXY + FullStep;
			auto IsStepWalkable = [&](const FVector2D& TestXY)
			{
				return !bHasGrid || TerrainGrid->IsWalkableWorld(FVector(TestXY.X, TestXY.Y, LegionLoc.Z));
			};

			FVector2D AcceptedStep = FVector2D::ZeroVector;
			bool bAcceptedMove = false;
			if (IsStepWalkable(DesiredNextXY))
			{
				AcceptedStep = FullStep;
				bAcceptedMove = true;
			}
			else
			{
				bDirectDesiredStepWalkable = false;
				// 先尝试保留单轴分量的滑步; 若两者皆可走, 取朝当前目标推进更多者
				const FVector2D AxisSteps[2] = { FVector2D(FullStep.X, 0.0f), FVector2D(0.0f, FullStep.Y) };
				float BestProgress = -BIG_NUMBER;
				for (const FVector2D& AxisStep : AxisSteps)
				{
					if (AxisStep.IsNearlyZero(0.01f) || !IsStepWalkable(S.WorldPosXY + AxisStep)) { continue; }
					const float DistBefore = FVector2D::Distance(S.WorldPosXY, TargetWorldXY);
					const float DistAfter = FVector2D::Distance(S.WorldPosXY + AxisStep, TargetWorldXY);
					const float Progress = DistBefore - DistAfter;
					if (Progress > BestProgress)
					{
						BestProgress = Progress;
						AcceptedStep = AxisStep;
						bAcceptedMove = true;
					}
				}

				// 再尝试朝军团中心走等长一步 (军团中心本身沿 A* 可通行路径移动)
				if (!bAcceptedMove && FullStepLen > 0.01f)
				{
					const FVector2D LegionXY(LegionLoc.X, LegionLoc.Y);
					const FVector2D ToLegion = LegionXY - S.WorldPosXY;
					if (!ToLegion.IsNearlyZero(0.01f))
					{
						const FVector2D CenterStep = ToLegion.GetSafeNormal() * FullStepLen;
						if (!CenterStep.IsNearlyZero(0.01f) && IsStepWalkable(S.WorldPosXY + CenterStep))
						{
							AcceptedStep = CenterStep;
							bAcceptedMove = true;
						}
					}
				}
			}

			if (bAcceptedMove)
			{
				S.WorldPosXY += AcceptedStep;
				S.WorldVelXY = AcceptedStep / MotionDt;
				S.BlockedTime = 0.0f;
			}
			else
			{
				S.WorldVelXY = FVector2D::ZeroVector;
				S.BlockedTime += DeltaSeconds;
				if (!bPlanted && S.SoldierState != ELegionSoldierState::FormationMarch)
				{
					EnterPlantedState(S.PerceivedAlertness == ELegionAlertness::Combat
						? ELegionSoldierState::CombatAimFire
						: (S.PerceivedAlertness == ELegionAlertness::Alert ? ELegionSoldierState::AlertScan : ELegionSoldierState::RelaxedIdle),
						2.2f, 4.5f);
				}
			}
		}

		if (!bDirectDesiredStepWalkable)
		{
			S.DetourTime += DeltaSeconds;
		}
		else
		{
			S.DetourTime = FMath::Max(0.0f, S.DetourTime - DeltaSeconds);
		}

		// 最后保险: 长时完全受阻且严重掉队才允许一次可通行点归队, 避免隐形卡死
		if (bHasGrid && S.BlockedTime > 3.0f && FVector2D::Distance(S.WorldPosXY, HomeWorldXY) > 2500.0f)
		{
			const FVector HomeWorld(HomeWorldXY.X, HomeWorldXY.Y, LegionLoc.Z);
			const FVector RejoinWorld = TerrainGrid->ClampToWalkable(HomeWorld);
			float RejoinZ = 0.0f;
			if (TraceGroundZ(RejoinWorld, RejoinZ))
			{
				const float RejoinDist = FVector2D::Distance(S.WorldPosXY, HomeWorldXY);
				S.WorldPosXY = FVector2D(RejoinWorld.X, RejoinWorld.Y);
				S.WorldZ = RejoinZ;
				float RejoinGridZ = 0.0f;
				if (TerrainGrid->SampleHeightBilinear(RejoinWorld, RejoinGridZ))
				{
					S.RayGroundOffset = FMath::Clamp(RejoinZ - RejoinGridZ, -300.0f, 300.0f);
				}
				else
				{
					S.RayGroundOffset = 0.0f;
				}
				S.SmoothedRayOffset = S.RayGroundOffset;
				S.GroundTraceXY = S.WorldPosXY;
				S.bHasGroundTrace = true;
				S.WorldVelXY = FVector2D::ZeroVector;
				S.BlockedTime = 0.0f;
				++RejoinCount;
				UE_LOG(LogERLegion, Log, TEXT("[LegionRejoin] unit=%s idx=%d dist=%.1f"), *Callsign, i, RejoinDist);
			}
		}

		// 5. 单源世界空间贴地 (双线性网格 + 距离触发的高精度射线残差, 驻立死区 + 速度比例垂直限幅)
		float TargetWorldZ = LegionLoc.Z;
		float GridZ = 0.0f;
		float WindowRayZ = 0.0f;
		const FVector SamplePos(S.WorldPosXY.X, S.WorldPosXY.Y, LegionLoc.Z);
		if (bHasGrid && TerrainGrid->SampleHeightBilinear(SamplePos, GridZ))
		{
			const float TraceXYDist = FVector2D::Distance(S.WorldPosXY, S.GroundTraceXY);
			const bool bNeedsTrace = !S.bHasGroundTrace || TraceXYDist > 20.0f;
			const bool bWithinBudget = GroundTracesThisTick < 64;
			const bool bForceTrace = TraceXYDist > 60.0f;
			if (bNeedsTrace && (bWithinBudget || bForceTrace))
			{
				const float ZHigh = FMath::Max(GridZ, S.WorldZ) + 500.0f;
				const float ZLow = FMath::Min(GridZ, S.WorldZ) - 600.0f;
				if (TraceGroundZWindow(S.WorldPosXY, ZHigh, ZLow, WindowRayZ))
				{
					S.RayGroundOffset = FMath::Clamp(WindowRayZ - GridZ, -300.0f, 300.0f);
					S.SmoothedRayOffset = S.RayGroundOffset;
					S.GroundTraceXY = S.WorldPosXY;
					S.bHasGroundTrace = true;
				}
				++GroundTracesThisTick;
			}
			TargetWorldZ = GridZ + S.RayGroundOffset;
		}
		else if (S.bWorldZInitialized)
		{
			TargetWorldZ = S.WorldZ;
		}

		if (!S.bWorldZInitialized)
		{
			S.WorldZ = TargetWorldZ;
			S.bWorldZInitialized = true;
		}
		else
		{
			const float Dz = TargetWorldZ - S.WorldZ;
			const float Speed2DNow = S.WorldVelXY.Size();
			if (bPlanted && Speed2DNow < 4.0f && FMath::Abs(Dz) < 2.5f)
			{
				// 驻立锁脚时屏蔽亚厘米级微小高度残差波动
			}
			else
			{
				const float MaxVz = 200.0f + 2.5f * Speed2DNow;
				const float RawNextZ = FMath::FInterpTo(S.WorldZ, TargetWorldZ, MotionDt, 18.0f);
				S.WorldZ = FMath::Clamp(RawNextZ, S.WorldZ - MaxVz * MotionDt, S.WorldZ + MaxVz * MotionDt);
				S.WorldZ = FMath::Clamp(S.WorldZ, TargetWorldZ - 3.0f, TargetWorldZ + 25.0f);
			}
		}

		S.GroundZ = S.WorldZ - LegionLoc.Z;
		S.LocalOffset = FVector(S.WorldPosXY.X - LegionLoc.X, S.WorldPosXY.Y - LegionLoc.Y, S.GroundZ);

		// 6. 阻尼转向 (休整/警戒用柔和恒定朝向 + 速度限幅, 消除高速震荡摇头)
		float WantYaw = FacingYaw + S.JitterYaw * 0.5f;
		if (S.SoldierState == ELegionSoldierState::RelaxedWander)
		{
			WantYaw = S.StepFacingYaw;
		}
		else if (S.SoldierState == ELegionSoldierState::RelaxedIdle)
		{
			WantYaw = FacingYaw + S.JitterYaw + S.GlanceYawOffset;
		}
		else if (S.SoldierState == ELegionSoldierState::AlertScan || S.SoldierState == ELegionSoldierState::AlertPatrolStep)
		{
			WantYaw = FacingYaw + S.GlanceYawOffset + S.JitterYaw * 0.35f;
		}
		else if ((S.SoldierState == ELegionSoldierState::SeekingFireLine
			|| S.SoldierState == ELegionSoldierState::CombatAimFire
			|| S.SoldierState == ELegionSoldierState::CombatSkirmish) && bHasSoldierTarget)
		{
			WantYaw = FMath::RadiansToDegrees(FMath::Atan2(AimDir2D.Y, AimDir2D.X));
		}
		else if (S.SoldierState == ELegionSoldierState::FormationMarch && S.WorldVelXY.SizeSquared() > 3600.0f)
		{
			WantYaw = FMath::RadiansToDegrees(FMath::Atan2(S.WorldVelXY.Y, S.WorldVelXY.X));
		}

		const float DeltaYaw = FMath::FindDeltaAngleDegrees(S.CurYaw, WantYaw);
		if (FMath::Abs(DeltaYaw) >= 0.35f)
		{
			const float MaxRate = (S.PerceivedAlertness == ELegionAlertness::Combat || bLegionMoving) ? 185.0f : 88.0f;
			const float AngVel = FMath::Clamp(DeltaYaw * 4.8f, -MaxRate, MaxRate);
			S.CurYaw = FRotator::NormalizeAxis(S.CurYaw + AngVel * MotionDt);
		}

		// 7. 记录多帧运动稳定性遥测 (Z 跃变 / Z 方向翻转 / Yaw 方向翻转)
		const float TelZ = S.WorldZ;
		const float TelYaw = S.CurYaw;
		if (!S.bTelPrimed)
		{
			S.PrevTelZ = TelZ;
			S.PrevTelXY = S.WorldPosXY;
			S.PrevTelYaw = TelYaw;
			S.PrevTelAnimDir = S.SmoothedAnimDir;
			S.PrevDeltaZ = 0.0f;
			S.PrevDeltaYaw = 0.0f;
			S.bTelPrimed = true;
		}
		else
		{
			const float DZ = TelZ - S.PrevTelZ;
			const float DYaw = FMath::FindDeltaAngleDegrees(S.PrevTelYaw, TelYaw);
			const float XYStep = FVector2D::Distance(S.WorldPosXY, S.PrevTelXY);
			const float ExcessZ = FMath::Max(0.0f, FMath::Abs(DZ) - 1.2f * XYStep);
			S.MaxFrameJumpZ = FMath::Max(S.MaxFrameJumpZ, ExcessZ);
			S.MaxFrameXYStep = FMath::Max(S.MaxFrameXYStep, XYStep);
			const float SignedExcessZ = ExcessZ > 0.25f ? ((DZ >= 0.0f ? 1.0f : -1.0f) * ExcessZ) : 0.0f;
			if (SignedExcessZ != 0.0f && S.PrevDeltaZ != 0.0f && (SignedExcessZ * S.PrevDeltaZ) < 0.0f)
			{
				++S.ZFlipCount;
			}
			if (FMath::Abs(DYaw) > 1.2f && FMath::Abs(S.PrevDeltaYaw) > 1.2f && (DYaw * S.PrevDeltaYaw) < 0.0f)
			{
				++S.YawFlipCount;
			}
			S.PrevDeltaZ = SignedExcessZ;
			S.PrevDeltaYaw = DYaw;
			S.PrevTelZ = TelZ;
			S.PrevTelXY = S.WorldPosXY;
			S.PrevTelYaw = TelYaw;
			S.PrevTelAnimDir = S.SmoothedAnimDir;
		}

		// 8. 真实弹道独立开火 (需满足射程内、朝向基本对准、非贴脸挡枪线)
		if (bBattleStarted && AimFoe && bHasSoldierTarget && DistToTarget <= ArchetypeStats.EngageRange + 150.0f)
		{
			S.FireTimer -= DeltaSeconds;
			if (S.FireTimer <= 0.0f)
			{
				const float YawDiff = FMath::Abs(FMath::FindDeltaAngleDegrees(S.CurYaw,
					FMath::RadiansToDegrees(FMath::Atan2(AimDir2D.Y, AimDir2D.X))));
				float DummySide = 1.0f;
				const bool bPointBlankBlocked = IsFriendlyBlockingFireLine(i, AimDir2D, 135.0f, DummySide);

				if (YawDiff < 42.0f && !bPointBlankBlocked && bTargetVisibleNow)
				{
					S.FireTimer = Cadence * UnitRng.FRandRange(0.72f, 1.32f);
					S.BurstShotsLeft = FMath::Max(0, S.BurstShotsLeft - 1);

					const FVector MuzzleFeet(S.WorldPosXY.X, S.WorldPosXY.Y, S.WorldZ);
					FVector MuzzlePos, AimPos;
					ComputeLegionFireLineEndpoints(MuzzleFeet, TargetFeet, MuzzlePos, AimPos);
					FVector Dir = (AimPos - MuzzlePos).GetSafeNormal();
					if (!Dir.IsNearlyZero())
					{
#if !UE_BUILD_SHIPPING
						static const bool bLOSProbeRequested = FParse::Param(FCommandLine::Get(), TEXT("LegionLOSProbe"));
						if (bLOSProbeRequested)
						{
							FHitResult LOSHit;
							FCollisionObjectQueryParams LOSObjParams;
							LOSObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
							FCollisionQueryParams LOSParams(SCENE_QUERY_STAT(LegionLOSProbe), false, this);
							const bool bBlockedByTerrain = GetWorld() && GetWorld()->LineTraceSingleByObjectType(LOSHit, MuzzlePos, AimPos, LOSObjParams, LOSParams);
							const int32 TeamIndex = (Team == ELegionTeam::Player) ? 0 : 1;
							++LegionLOSProbeRuntime::ShotsByTeam[TeamIndex];
							if (bBlockedByTerrain) { ++LegionLOSProbeRuntime::BlindByTeam[TeamIndex]; }
						}
#endif
						float HalfAngleDeg = 1.25f;
						if (S.WorldVelXY.SizeSquared() > 1600.0f) { HalfAngleDeg += 1.05f; }
						if (AimFoe->GetLegionState() == ELegionState::Moving) { HalfAngleDeg += 1.35f; }
						Dir = UnitRng.VRandCone(Dir, FMath::DegreesToRadians(HalfAngleDeg));
						GM->SpawnBullet(MuzzlePos, Dir * BulletSpeed, this);
						S.FireRecoilAlpha = 1.0f;
					}
				}
				else
				{
					S.FireTimer = 0.22f; // 很快重测枪线与朝向
				}
			}
		}
	}

	LOSSamples = LOSSamplesThisTick;
	if (LOSSamplesThisTick >= 3)
	{
		const float InstantFraction = (float)LOSVisibleThisTick / (float)LOSSamplesThisTick;
		VisibleFireFraction = FMath::FInterpTo(VisibleFireFraction, InstantFraction, DeltaSeconds, 2.0f);
	}
}

void ALegionUnit::ConformToTerrain(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	if (!World) { return; }

	// 静止且已收敛的军团跳过 Z 追踪: 地形是静态的, 渐近插值的无限尾迹会让
	// SetActorLocation 每帧微动 0.001cm, 白白级联刷新全团上百个组件 (实测 ~1.2ms/帧)
	const bool bNeedLegionZ = !bGroundConverged
		|| State == ELegionState::Moving
		|| !KnockbackVelocity.IsNearlyZero(8.0f);
	if (bNeedLegionZ)
	{
		const FVector Loc = GetActorLocation();
		float GZ = Loc.Z;
		if (TraceGroundZ(Loc, GZ))
		{
			const float NewZ = (DeltaSeconds > 1.0f || FMath::Abs(GZ - Loc.Z) <= 2.0f) ? GZ
				: FMath::FInterpTo(Loc.Z, GZ, DeltaSeconds, GroundConformSpeed * 1.5f);
			if (NewZ != Loc.Z)
			{
				SetActorLocation(FVector(Loc.X, Loc.Y, NewZ));
			}
			bGroundConverged = (NewZ == GZ);
		}
	}

	// 单兵高度残差由 UpdateSoldiersMicroAI 按移动距离触发刷新; 这里只追踪军团 Actor 中心高度。
}

bool ALegionUnit::TraceGroundZ(const FVector& XY, float& OutZ) const
{
	FHitResult Hit;
	FCollisionObjectQueryParams ObjParams;
	ObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
	FCollisionQueryParams P(SCENE_QUERY_STAT(LegionGround), false, this);
	const FVector A(XY.X, XY.Y, GroundTraceHeight);
	const FVector B(XY.X, XY.Y, -GroundTraceHeight);
	if (GetWorld() && GetWorld()->LineTraceSingleByObjectType(Hit, A, B, ObjParams, P))
	{
		if (Hit.GetActor() && Hit.GetActor()->GetClass() && Hit.GetActor()->GetClass()->GetName().Contains(TEXT("Pickup")))
		{
			return false;
		}
		OutZ = Hit.Location.Z;
		return true;
	}
	return false;
}

bool ALegionUnit::TraceGroundZWindow(const FVector2D& XY, float ZHigh, float ZLow, float& OutZ) const
{
	FHitResult Hit;
	FCollisionObjectQueryParams ObjParams;
	ObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
	FCollisionQueryParams P(SCENE_QUERY_STAT(LegionGroundWindow), false, this);
	const FVector A(XY.X, XY.Y, ZHigh);
	const FVector B(XY.X, XY.Y, ZLow);
	if (GetWorld() && GetWorld()->LineTraceSingleByObjectType(Hit, A, B, ObjParams, P))
	{
		if (!Hit.GetActor() || !Hit.GetActor()->GetClass() || !Hit.GetActor()->GetClass()->GetName().Contains(TEXT("Pickup")))
		{
			OutZ = Hit.Location.Z;
			return true;
		}
	}
	return TraceGroundZ(FVector(XY.X, XY.Y, 0.0f), OutZ);
}
