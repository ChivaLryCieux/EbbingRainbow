#include "Campaign/Progression/ERRewardSubsystem.h"
#include "Audio/ERCombatAudio.h"
#include "Campaign/World/ERInteractionSubsystem.h"
#include "Campaign/Host/ERLayerGameModeBase.h"
#include "Campaign/Combat/ERProjectilePoolSubsystem.h"
#include "Campaign/Catalogs/ERRelicCatalog.h"
#include "Campaign/Progression/ERRelicDrop.h"
#include "Campaign/Progression/ERRunSubsystem.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

UERRewardSubsystem* UERRewardSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UERRewardSubsystem>() : nullptr;
}

bool UERRewardSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld();
}

void UERRewardSubsystem::Deinitialize()
{
	DestroyAllRelicDrops();
	RewardRollCounter = 0;
	Super::Deinitialize();
}

FERRewardCardRect UERRewardSubsystem::GetRewardCardRect(int32 SlotIndex, float ViewW, float ViewH)
{
	FERRewardCardRect Rect;
	if (ViewW <= 0.f || ViewH <= 0.f)
	{
		return Rect;
	}
	const float S = FMath::Min(ViewW / 1520.f, ViewH / 870.f);
	const float X = ViewW * 0.5f;
	const float Y = ViewH * 0.5f;
	Rect.CenterX = X + (SlotIndex - 1) * 318.f * S;
	Rect.Width = 294.f * S;
	Rect.Height = 161.f * S;
	Rect.Left = Rect.CenterX - 147.f * S;
	Rect.Top = Y - 54.f * S;
	return Rect;
}

int32 UERRewardSubsystem::HitTestRewardCard(float MouseX, float MouseY, float ViewW, float ViewH)
{
	if (ViewW <= 0.f || ViewH <= 0.f)
	{
		return INDEX_NONE;
	}
	for (int32 K = 0; K < 3; ++K)
	{
		if (GetRewardCardRect(K, ViewW, ViewH).Contains(MouseX, MouseY))
		{
			return K;
		}
	}
	return INDEX_NONE;
}

ASanctumRelicDrop* UERRewardSubsystem::SpawnRelicDrop(AERLayerGameModeBase& GM, const FVector& Location)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	SpawnParams.Owner = &GM;
	if (ASanctumRelicDrop* Drop = World->SpawnActor<ASanctumRelicDrop>(Location, FRotator::ZeroRotator, SpawnParams))
	{
		Drop->InitDrop(Location);
		RelicDrops.Add(Drop);
		if (UERInteractionSubsystem* InterSub = UERInteractionSubsystem::Get(this))
		{
			InterSub->InvalidateCache();
		}
		return Drop;
	}
	return nullptr;
}

void UERRewardSubsystem::DestroyRelicDropsFor(AActor* Frame)
{
	RelicDrops.RemoveAll([Frame](const TObjectPtr<ASanctumRelicDrop>& Drop)
	{
		if (!IsValid(Drop)) return true;
		if (Drop->GetOwner() != Frame) return false;
		Drop->Destroy();
		return true;
	});
}

void UERRewardSubsystem::DestroyAllRelicDrops()
{
	for (const TObjectPtr<ASanctumRelicDrop>& DropPtr : RelicDrops)
	{
		if (ASanctumRelicDrop* Drop = DropPtr.Get())
		{
			Drop->Destroy();
		}
	}
	RelicDrops.Reset();
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ASanctumRelicDrop> It(World); It; ++It)
		{
			It->Destroy();
		}
	}
}

bool UERRewardSubsystem::IsLocalDrop(const AERLayerGameModeBase& GM, const ASanctumRelicDrop* Drop) const
{
	const AActor* Frame = GM.GetCombatFrame();
	return IsValid(Drop) && !Drop->IsHidden() && Drop->GetOwner() == (Frame ? Frame : static_cast<const AActor*>(&GM));
}

ASanctumRelicDrop* UERRewardSubsystem::FindNearestRelicDrop(const AERLayerGameModeBase& GM, const APawn* Pawn) const
{
	if (!Pawn || bRewardOpen || GM.IsLayerWon() || GM.IsPlayerDead())
	{
		return nullptr;
	}
	UWorld* World = GetWorld();
	const FVector Eye = Pawn->GetPawnViewLocation();
	const FVector PawnLoc = Pawn->GetActorLocation();
	const double MaxDistSq = FMath::Square(290.);
	double BestDistSq = MaxDistSq;
	ASanctumRelicDrop* BestDrop = nullptr;

	for (const TObjectPtr<ASanctumRelicDrop>& DropPtr : RelicDrops)
	{
		ASanctumRelicDrop* Drop = DropPtr.Get();
		if (!IsLocalDrop(GM, Drop))
		{
			continue;
		}
		const FVector Target = Drop->GetActorLocation();
		const double DistSq = FVector::DistSquared(PawnLoc, Target);
		if (DistSq > BestDistSq)
		{
			continue;
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ERRelicDrop), false, Pawn);
		Params.AddIgnoredActor(Drop);
		if (World && !World->LineTraceTestByChannel(Eye, Target, ECC_Visibility, Params))
		{
			BestDistSq = DistSq;
			BestDrop = Drop;
		}
	}
	return BestDrop;
}

bool UERRewardSubsystem::NearRelicDrop(const AERLayerGameModeBase& GM, const APawn* Pawn) const
{
	return FindNearestRelicDrop(GM, Pawn) != nullptr;
}

bool UERRewardSubsystem::TryOpenRelicDrop(AERLayerGameModeBase& GM, APlayerController* PC)
{
	ASanctumRelicDrop* Drop = FindNearestRelicDrop(GM, PC ? PC->GetPawn() : nullptr);
	if (!Drop)
	{
		return false;
	}
	RelicDrops.RemoveAll([Drop](const TObjectPtr<ASanctumRelicDrop>& Ptr)
	{
		return !IsValid(Ptr.Get()) || Ptr.Get() == Drop;
	});
	Drop->Destroy();
	if (UERInteractionSubsystem* InterSub = UERInteractionSubsystem::Get(this))
	{
		InterSub->InvalidateCache();
	}

	OpenRewardModal(GM, PC);
	return true;
}

void UERRewardSubsystem::OpenRewardModal(AERLayerGameModeBase& GM, APlayerController* PC)
{
	if (UERProjectilePoolSubsystem* Pool = UERProjectilePoolSubsystem::Get(this))
	{
		Pool->DeactivateInFrame(GM.GetCombatFrame());
	}

	ActiveRewardOptions = {1, 2, 3};
	if (const UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		// 使用独立确定性掉落随机流（遵守 AGENTS.md §3.4，不再依赖系统时钟周期）
		const int32 RollSeed = HashCombine(GM.GetLayerSeed(), 0x52455744 ^ (++RewardRollCounter * 0x9E3779B9));
		FRandomStream RollRng(RollSeed);
		TArray<int32> Rolled = RunSub->RollRelicOptionIndices(3, GM.GetLayerRewardTag(), RollRng);
		if (Rolled.Num() >= 3)
		{
			ActiveRewardOptions = MoveTemp(Rolled);
		}
	}

	bRewardOpen = true;
	HoveredReward = INDEX_NONE;
	GM.OnRewardModalOpenedInternal();
	GM.PauseMovement(true, TEXT("Reward"));
	GM.SetRewardInput(PC, true);
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::RelicPickup, 0.88f);
	}
}

bool UERRewardSubsystem::ApplyRewardSelection(AERLayerGameModeBase& GM, APlayerController* PC, int32 OptionIndex)
{
	bool bApplied = false;
	if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		bApplied = RunSub->ApplyRelicByOption(OptionIndex);
	}
	else
	{
		bApplied = ER::Campaign::FERRelicCatalog::Get().FindRelicByOption(OptionIndex) != nullptr;
	}

	if (!bApplied)
	{
		return false;
	}

	bRewardOpen = false;
	HoveredReward = INDEX_NONE;
	GM.OnRelicChosenInternal(OptionIndex);

	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::RelicPickup, 0.88f);
	}
	GM.SetRewardInput(PC, false);
	GM.PauseMovement(false, TEXT("Reward"));
	const FString PostNotice = GM.GetPostRewardNoticeInternal();
	if (!PostNotice.IsEmpty())
	{
		GM.ShowNotice(PostNotice);
	}
	return true;
}
