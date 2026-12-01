// Copyright Epic Games, Inc. All Rights Reserved.

#include "Hall/HallGameMode.h"
#include "Core/ERLog.h"
#include "Core/ERDebug.h"
#include "Hall/HallCameraPawn.h"
#include "Hall/HallFirstPersonCharacter.h"
#include "Hall/HallPlayerController.h"
#include "DroneSystem/RecycleStashDisplayActor.h"
#include "DroneSystem/RecycleStashSubsystem.h"
#include "Hall/HallHUD.h"
#include "EngineUtils.h"

AHallGameMode::AHallGameMode()
{
	// 默认复用军团指挥官输入/相机栈的大厅第一人称化身; -HallShowcase 回到旧的 HallCameraPawn 观景模式
	DefaultPawnClass = ER::Debug::IsHallShowcase()
		? AHallCameraPawn::StaticClass()
		: AHallFirstPersonCharacter::StaticClass();
	PlayerControllerClass = AHallPlayerController::StaticClass();
	HUDClass = AHallHUD::StaticClass();
}

AActor* AHallGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	if (ER::Debug::IsHallShowcase())
	{
		// 优先将摆放好的 AHallCameraPawn 作为出生点，这样 SpawnTransform 和 SpawnRotation 会 100% 精确保留其位置与朝向
		if (UWorld* World = GetWorld())
		{
			for (TActorIterator<AHallCameraPawn> It(World); It; ++It)
			{
				if (AHallCameraPawn* ExistingPawn = *It)
				{
					return ExistingPawn;
				}
			}
		}
	}
	return Super::ChoosePlayerStart_Implementation(Player);
}

APawn* AHallGameMode::SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform)
{
	// 观景模式: 如果场景中已经手动摆放了 AHallCameraPawn，优先接管该 Pawn，不再在默认原点重复生成
	if (ER::Debug::IsHallShowcase())
	{
		if (UWorld* World = GetWorld())
		{
			for (TActorIterator<AHallCameraPawn> It(World); It; ++It)
			{
				if (AHallCameraPawn* ExistingPawn = *It)
				{
					UE_LOG(LogERHall, Log, TEXT("[HallGameMode] Possessing manually placed HallCameraPawn at %s"),
						*ExistingPawn->GetActorLocation().ToString());
					return ExistingPawn;
				}
			}
		}
	}
	return Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer, SpawnTransform);
}

void AHallGameMode::StartPlay()
{
	Super::StartPlay();

	// 回收原型的大厅实体仓库: 有库存时在玩家出生点侧后方生成一小堆回收物。
	URecycleStashSubsystem* Stash = URecycleStashSubsystem::Get(this);
	if (!Stash || Stash->GetTotalCount() <= 0) { return; }

	AActor* PlayerStart = FindPlayerStart(nullptr);
	const FTransform StartTransform = PlayerStart ? PlayerStart->GetActorTransform() : FTransform::Identity;
	const FVector Forward = StartTransform.GetRotation().GetForwardVector();
	const FVector Right = StartTransform.GetRotation().GetRightVector();
	FVector Candidate = StartTransform.GetLocation() + Forward * 280.0f + Right * 470.0f + FVector(0.0f, 0.0f, 300.0f);

	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HallRecycleStashGround), false);
	if (GetWorld() && GetWorld()->LineTraceSingleByChannel(Hit, Candidate, Candidate - FVector(0.0f, 0.0f, 1200.0f), ECC_WorldStatic, Params))
	{
		Candidate = Hit.ImpactPoint + FVector(0.0f, 0.0f, 8.0f);
	}
	else if (PlayerStart)
	{
		Candidate = StartTransform.GetLocation();
	}

	FActorSpawnParameters ParamsSpawn;
	ParamsSpawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ARecycleStashDisplayActor* Display = GetWorld()->SpawnActor<ARecycleStashDisplayActor>(
		ARecycleStashDisplayActor::StaticClass(), Candidate, FRotator::ZeroRotator, ParamsSpawn))
	{
		Display->Rebuild();
		UE_LOG(LogERHall, Log, TEXT("[Hall] recycle stash display spawned at %s"), *Candidate.ToString());
	}
}
