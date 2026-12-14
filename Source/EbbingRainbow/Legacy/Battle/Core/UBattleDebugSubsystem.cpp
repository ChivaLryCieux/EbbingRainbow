// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/Battle/Core/UBattleDebugSubsystem.h"
#include "Core/ERDebug.h"
#include "Core/ERLog.h"
#include "Legacy/Battle/Core/BattleGameMode.h"
#include "Legacy/Battle/Core/BattleManager.h"
#include "Legacy/Battle/Arena/BattleArena.h"
#include "Engine/World.h"
#include "TimerManager.h"

#if !UE_BUILD_SHIPPING
#include "Legacy/Battle/Core/UBattleContext.h"
#include "Legacy/Battle/Player/TacticalCameraPawn.h"
#include "Components/WidgetComponent.h"
#include "Legacy/UI/Battle/ERUnitLabelWidget.h"
#include "Legacy/Battle/Units/BattleUnit.h"
#include "Camera/CameraActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NavigationSystem.h"
#include "UnrealClient.h"

/** 调试：>0 时战斗开始 4 秒后自动判胜，便于验证"战斗→航线图"回环。 */
static TAutoConsoleVariable<int32> CVarAutoWin(
	TEXT("ER.AutoWin"), 0, TEXT("调试：>0 时战斗开始 4 秒后自动判定胜利。"), ECVF_Cheat);

/** 调试：>0 时竞技场就绪后自动拉远镜头截一张图，便于离线检查生成结果。 */
static TAutoConsoleVariable<int32> CVarAutoShot(
	TEXT("ER.AutoShot"), 0, TEXT("调试：>0 时竞技场就绪后自动截图到 Saved/Screenshots。"), ECVF_Cheat);

static int32 CountTempleLabels(UWorld* World)
{
	const UBattleContext* Context = UBattleContext::Get(World);
	if (!Context) return INDEX_NONE;
	int32 Count = 0;
	for (ABattleUnit* Unit : Context->GetUnits())
	{
		if (!IsValid(Unit)) continue;
		TInlineComponentArray<UWidgetComponent*> Widgets(Unit);
		for (UWidgetComponent* Widget : Widgets)
			if (Widget->IsVisible() && Widget->GetWidgetClass() &&
				Widget->GetWidgetClass()->IsChildOf(UERUnitLabelWidget::StaticClass())) ++Count;
	}
	return Count;
}
#endif

void UBattleDebugSubsystem::OnArenaReady(ABattleGameMode* GameMode)
{
#if !UE_BUILD_SHIPPING
	if (!GameMode)
	{
		return;
	}

	int32 SweepCount = 0;
	if (FParse::Param(FCommandLine::Get(),TEXT("nullrhi")) &&
		FParse::Value(FCommandLine::Get(),TEXT("TempleNavSweep="),SweepCount) && SweepCount > 0)
	{
		GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(
			this,&UBattleDebugSubsystem::SweepTempleNavigation,1,FMath::Min(SweepCount,4096),0));
		return;
	}

	if (FParse::Param(FCommandLine::Get(), TEXT("TempleCameraSmoke")))
	{
		GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			APlayerController* PC = GetWorld()->GetFirstPlayerController();
			auto* Camera = PC ? Cast<ATacticalCameraPawn>(PC->GetPawn()) : nullptr;
			const int32 Before = CountTempleLabels(GetWorld());
			if (Camera) Camera->FrameArena();
			const int32 During = CountTempleLabels(GetWorld());
			if (Camera) Camera->ClearFocus();
			GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this,Before,During]()
			{
				const int32 After = CountTempleLabels(GetWorld());
				const bool bPassed = Before == 8 && During == 0 && After == Before;
				UE_LOG(LogERBattle, Log, TEXT("[Temple] Camera %s labels %d/%d/%d"),
					bPassed ? TEXT("PASS") : TEXT("FAIL"),Before,During,After);
				FPlatformMisc::RequestExit(false);
			}));
		}));
	}

	if (FParse::Param(FCommandLine::Get(), TEXT("PieceShot")))
	{
		SchedulePieceShot(GameMode);
	}
	else if (CVarAutoShot.GetValueOnGameThread() > 0 || ER::Debug::IsAutoShot())
	{
		ScheduleAutoShot(GameMode);
	}

	// 自动判胜只服务航线图回环验证; 非航线图战斗 AutoWin 没有意义
	if (GameMode->IsRunBattle())
	{
		const int32 AutoWin = CVarAutoWin.GetValueOnGameThread();
		if (AutoWin > 0)
		{
			ScheduleAutoWin(GameMode, AutoWin);
		}
	}
#endif
}

#if !UE_BUILD_SHIPPING
void UBattleDebugSubsystem::SweepTempleNavigation(int32 First, int32 Last, int32 Failed)
{
	UWorld* World = GetWorld();
	const auto* Mode = World->GetAuthGameMode<ABattleGameMode>();
	ABattleArena* Arena = Mode ? Mode->GetArena() : nullptr;
	auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!Arena || !Nav)
	{
		UE_LOG(LogERBattle,Error,TEXT("[Temple] Navigation sweep needs a live arena and navigation system"));
		FPlatformMisc::RequestExit(false);
		return;
	}
	// No fallback seed. Yield regularly so destroyed components can be collected.
	const int32 End = FMath::Min(First+7,Last);
	for (int32 Seed = First; Seed <= End; ++Seed)
	{
		if (Arena->TryBuildAndValidate(Nav,Seed)) continue;
		++Failed;
		UE_LOG(LogERBattle,Warning,TEXT("[Temple] Navigation rejected seed %d"),Seed);
	}
	if (End < Last)
	{
		if (End%64 == 0 && GEngine) GEngine->ForceGarbageCollection(true);
		World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(
			this,&UBattleDebugSubsystem::SweepTempleNavigation,End+1,Last,Failed));
		return;
	}
	UE_LOG(LogERBattle,Log,TEXT("[Temple] Navigation sweep %d/%d"),Last-Failed,Last);
	FPlatformMisc::RequestExit(false);
}

void UBattleDebugSubsystem::ScheduleAutoShot(ABattleGameMode* GameMode)
{
	UWorld* World = GetWorld();
	ABattleArena* Arena = GameMode->GetArena();
	if (!World || !Arena)
	{
		return;
	}

	const FVector Center = Arena->GetActorLocation() + FVector(3800.0f, 3800.0f, 0.0f);
	World->GetTimerManager().SetTimer(AutoShotTimerHandle, FTimerDelegate::CreateWeakLambda(
		this, [this, World, Center]()
		{
			// 临时俯瞰相机: 比战术镜头看得全, 便于离线检查整场构图
			// -AutoShotTop 用正俯机位评估平面构图/破碎外壳剪影
			const bool bTop = ER::Debug::IsAutoShotTop();
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride =
				ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ACameraActor* ShotCam = World->SpawnActor<ACameraActor>(
				ACameraActor::StaticClass(),
				Center + FVector(0.0f, 0.0f, bTop ? 10000.0f : 5600.0f),
				bTop ? FRotator(-90.0f, 0.0f, 0.0f)
					 : FRotator(-58.0f, -32.0f, 0.0f),
				Params);
			if (ShotCam)
			{
				if (APlayerController* PC = World->GetFirstPlayerController())
				{
					PC->SetViewTargetWithBlend(ShotCam, 0.0f);
				}
				ShotCamera = ShotCam;
			}

			World->GetTimerManager().SetTimer(AutoShotTimerHandle, FTimerDelegate::CreateWeakLambda(
				this, [this, World]()
				{
					if (ER::Debug::IsShowNav())
					{
						if (APlayerController* PC2 = World->GetFirstPlayerController())
						{
							PC2->ConsoleCommand(TEXT("show Navigation"));
						}
					}
					FScreenshotRequest::RequestScreenshot(true);
					UE_LOG(LogERBattle, Log, TEXT("[Battle] AutoShot: 已请求截图。"));
				}), 2.5f, false);
		}), 1.5f, false);
}

void UBattleDebugSubsystem::SchedulePieceShot(ABattleGameMode* GameMode)
{
	UWorld* World = GetWorld();
	if (!World || !GameMode)
	{
		return;
	}

	World->GetTimerManager().SetTimer(PieceShotTimerHandle, FTimerDelegate::CreateWeakLambda(
		this, [this, World, GameMode]()
		{
			const TArray<ABattleUnit*>& Units = GameMode->GetPlayerUnits();
			if (Units.Num() == 0)
			{
				return;
			}

			// 找平地基准点: 以 Units[0] 为基准沿 +Y 排开 4 个棋子面向 +X (避开 -Y 高台)
			UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
			FVector Base = Units[0]->GetActorLocation();
			for (int32 i = 0; i < Units.Num(); ++i)
			{
				ABattleUnit* U = Units[i];
				if (!U) { continue; }
				FVector Desired(Base.X, Base.Y + (i - 1.0f) * 240.0f, Base.Z);
				if (NavSys)
				{
					FNavLocation NavLoc;
					if (NavSys->ProjectPointToNavigation(Desired, NavLoc, FVector(180.0f, 180.0f, 350.0f)))
					{
						Desired = NavLoc.Location + FVector(0.0f, 0.0f, U->GetCapsuleHalfHeight() + 2.0f);
					}
				}
				U->SetActorLocation(Desired, false, nullptr, ETeleportType::TeleportPhysics);
				U->SetActorRotation(FRotator::ZeroRotator);

				const USkeletalMeshComponent* SkelComp = U->GetMesh();
				const USkeletalMesh* SkelAsset = SkelComp ? SkelComp->GetSkeletalMeshAsset() : nullptr;
				UE_LOG(LogERBattle, Log, TEXT("[PieceShot] Unit[%d] %s mesh=%s loc=%s"),
					i, *U->Stats.DisplayName,
					SkelAsset ? *SkelAsset->GetName() : TEXT("NONE"),
					*Desired.ToCompactString());
			}

			// 3/4 近景摄像机: 位于 +X 前方开放视野
			const FVector RowCenter = Base + FVector(0.0f, 120.0f, 0.0f);
			const FVector Focus = RowCenter + FVector(90.0f, 0.0f, 70.0f);
			const FVector CamPos = RowCenter + FVector(740.0f, 220.0f, 210.0f);
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ACameraActor* Cam = World->SpawnActor<ACameraActor>(
				ACameraActor::StaticClass(), CamPos, (Focus - CamPos).Rotation(), Params);
			if (Cam)
			{
				if (APlayerController* PC = World->GetFirstPlayerController())
				{
					PC->SetViewTargetWithBlend(Cam, 0.0f);
					PC->ConsoleCommand(TEXT("r.MotionBlurQuality 0"), false);
				}
				ShotCamera = Cam;
			}

			World->GetTimerManager().SetTimer(PieceShotTimerHandle, FTimerDelegate::CreateWeakLambda(
				this, [this, World, GameMode]()
				{
					FScreenshotRequest::RequestScreenshot(TEXT("PieceShowcase_Idle"), false, false);
					UE_LOG(LogERBattle, Log, TEXT("[PieceShot] 已请求 Idle 截图。"));

					// 随即令 4 枚棋子沿 +X 迈步移动, 0.45s 后无动态模糊截取 Move 动作
					for (ABattleUnit* U : GameMode->GetPlayerUnits())
					{
						if (U)
						{
							U->MoveTo(U->GetActorLocation() + FVector(380.0f, 0.0f, 0.0f));
						}
					}

					World->GetTimerManager().SetTimer(PieceShotTimerHandle, FTimerDelegate::CreateWeakLambda(
						this, []()
						{
							FScreenshotRequest::RequestScreenshot(TEXT("PieceShowcase_Move"), false, false);
							UE_LOG(LogERBattle, Log, TEXT("[PieceShot] 已请求 Move 截图。"));
						}), 0.45f, false);
				}), 2.8f, false);
		}), 0.8f, false);
}

void UBattleDebugSubsystem::ScheduleAutoWin(ABattleGameMode* GameMode, int32 AutoWin)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	World->GetTimerManager().SetTimer(AutoWinTimerHandle, FTimerDelegate::CreateWeakLambda(
		this, [this, GameMode, World, AutoWin]()
		{
			UE_LOG(LogERBattle, Log, TEXT("[Battle] ER.AutoWin 触发，自动判胜。"));
			// 走和作弊按钮完全相同的路径: 管理器判胜负 -> GameMode 结算 -> 结算面板
			if (UBattleManager* Manager = GameMode->GetBattleManager())
			{
				Manager->DebugKillAllEnemies();
			}
			else
			{
				GameMode->HandleBattleFinished(true);
			}

			// ER.AutoWin 2 = 连"点结算面板返回"也自动做一遍, 用于无头验证完整回环
			if (AutoWin > 1)
			{
				World->GetTimerManager().SetTimer(AutoReturnTimerHandle, FTimerDelegate::CreateWeakLambda(
					this, [GameMode]()
					{
						UE_LOG(LogERBattle, Log, TEXT("[Battle] ER.AutoWin=2: 自动点击结算返回。"));
						GameMode->ReturnFromBattle();
					}), 2.5f, false);
			}
		}), 4.0f, false);
}
#endif
