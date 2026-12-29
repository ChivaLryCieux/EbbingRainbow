#include "Campaign/World/ERInteractionSubsystem.h"
#include "Campaign/World/ERDialogueSubsystem.h"
#include "Campaign/Host/ERLayerGameModeBase.h"
#include "Campaign/World/ERNPCActor.h"
#include "Campaign/Progression/ERRelicDrop.h"
#include "Campaign/Progression/ERRewardSubsystem.h"
#include "Campaign/Combat/ERWeaponStation.h"
#include "Campaign/Combat/ERWeaponSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

namespace
{
	constexpr double GInteractSnapshotIntervalSec = 0.06;
	constexpr double GInteractPawnMoveThresholdSq = 35.0 * 35.0;
	constexpr double GNpcLosIntervalSec = 0.06;
}

UERInteractionSubsystem* UERInteractionSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UERInteractionSubsystem>() : nullptr;
}

bool UERInteractionSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld();
}

void UERInteractionSubsystem::Deinitialize()
{
	InvalidateCache();
	Super::Deinitialize();
}

void UERInteractionSubsystem::InvalidateCache()
{
	CachedSnapshot = FERInteractableSnapshot();
	CachedPawn.Reset();
	LastSnapshotTime = -10.0;
	LastSnapshotFrame = MAX_uint64;
	NpcLosCache.Reset();
}

const FERInteractableSnapshot& UERInteractionSubsystem::QueryInteractables(
	const AERLayerGameModeBase& GM,
	const APawn* Pawn,
	bool bForceRefresh)
{
	const UWorld* World = GetWorld();
	if (!World || !IsValid(Pawn) || GM.IsLayerWon() || GM.IsPlayerDead())
	{
		CachedSnapshot = FERInteractableSnapshot();
		return CachedSnapshot;
	}

	const double Now = World->GetTimeSeconds();
	const FVector PawnLoc = Pawn->GetActorLocation();
	if (!bForceRefresh && CachedPawn.Get() == Pawn)
	{
		const bool bSameFrame = (LastSnapshotFrame == GFrameCounter);
		const bool bWithinWindow = (Now - LastSnapshotTime) < GInteractSnapshotIntervalSec
			&& FVector::DistSquared(PawnLoc, CachedPawnLoc) < GInteractPawnMoveThresholdSq;
		if (bSameFrame || bWithinWindow)
		{
			// 剔除缓存周期内刚被销毁的目标
			if (!CachedSnapshot.NearestRelicDrop.IsValid())
			{
				CachedSnapshot.NearestRelicDrop.Reset();
			}
			if (!CachedSnapshot.NearestWeaponStation.IsValid())
			{
				CachedSnapshot.NearestWeaponStation.Reset();
			}
			if (!CachedSnapshot.NearestNPC.IsValid())
			{
				CachedSnapshot.NearestNPC.Reset();
			}
			return CachedSnapshot;
		}
	}

	CachedSnapshot = FERInteractableSnapshot();
	CachedPawn = Pawn;
	CachedPawnLoc = PawnLoc;
	LastSnapshotTime = Now;
	LastSnapshotFrame = GFrameCounter;

	if (const UERRewardSubsystem* RewardSub = UERRewardSubsystem::Get(this))
	{
		CachedSnapshot.NearestRelicDrop = RewardSub->FindNearestRelicDrop(GM, Pawn);
	}
	if (const UERWeaponSubsystem* WeaponSub = UERWeaponSubsystem::Get(this))
	{
		CachedSnapshot.NearestWeaponStation = WeaponSub->FindNearestWeaponStation(GM, Pawn);
	}
	if (const UERDialogueSubsystem* DialogueSub = UERDialogueSubsystem::Get(this))
	{
		CachedSnapshot.NearestNPC = DialogueSub->FindNearestInteractableNPC(GM, Pawn);
	}
	return CachedSnapshot;
}

bool UERInteractionSubsystem::IsNPCVisibleCached(const AERNPCActor* NPC, const FVector& CamLoc, const AActor* IgnoreActor)
{
	const UWorld* World = GetWorld();
	if (!World || !IsValid(NPC))
	{
		return false;
	}

	const double Now = World->GetTimeSeconds();
	const TWeakObjectPtr<const AERNPCActor> Key(NPC);
	if (const FLosEntry* Cached = NpcLosCache.Find(Key))
	{
		if ((Now - Cached->LastCheckedTime) < GNpcLosIntervalSec)
		{
			return Cached->bVisible;
		}
	}

	// 顺手清理已失效条目，避免跨阶段累积
	if (NpcLosCache.Num() > 32)
	{
		for (auto It = NpcLosCache.CreateIterator(); It; ++It)
		{
			if (!It.Key().IsValid())
			{
				It.RemoveCurrent();
			}
		}
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(ERNPCMarkerLOS), false, IgnoreActor);
	Params.AddIgnoredActor(NPC);
	const bool bVisible = !World->LineTraceTestByChannel(CamLoc, NPC->GetFocalWorldLocation(), ECC_Visibility, Params);
	NpcLosCache.Add(Key, FLosEntry{ bVisible, Now });
	return bVisible;
}
