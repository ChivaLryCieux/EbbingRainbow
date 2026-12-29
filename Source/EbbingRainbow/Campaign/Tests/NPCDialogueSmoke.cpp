#include "Campaign/Tests/ERSmokeDriverSubsystem.h"

#if !UE_BUILD_SHIPPING
#include "Campaign/Catalogs/ERDialogueCatalog.h"
#include "Campaign/World/ERDialogueSubsystem.h"
#include "Campaign/Host/ERLayerPlayerController.h"
#include "Campaign/World/ERNPCActor.h"
#include "Core/ERLog.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Orbital/Player/OrbitalCharacter.h"
#include "Orbital/Mode/OrbitalGameMode.h"
#include "Orbital/Oasis/OrbitalOasisHall.h"

namespace
{
	FVector GNPCDStartHeroLocal = FVector::ZeroVector;
	FVector GNPCDWanderOriginLocal = FVector::ZeroVector;
	double GNPCDMaxWanderDist = 0.0;
	FVector GNPCDPostCloseHeroLocal = FVector::ZeroVector;
	FVector GNPCDTurnTargetWorld = FVector::ZeroVector;
	bool bGNPCDPressedF = false;
}

void UERSmokeDriverSubsystem::TickNPCDialogueSmoke(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	AOrbitalGameMode* GM = World ? World->GetAuthGameMode<AOrbitalGameMode>() : nullptr;
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	AOrbitalCharacter* Hero = PC ? Cast<AOrbitalCharacter>(PC->GetPawn()) : nullptr;
	UERDialogueSubsystem* DialogueSub = UERDialogueSubsystem::Get(this);
	if (!World || !GM || !PC || !Hero || !DialogueSub)
	{
		return;
	}

	NPCDTime += DeltaSeconds;

	auto Fail = [&](const FString& Reason)
	{
		UE_LOG(LogERWFC, Error, TEXT("[NPCDialogue] Smoke FAIL step=%d: %s"), NPCDStep, *Reason);
		bNPCDialogueSmokeActive = false;
		UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, true);
	};

	auto Key = [PC](const FKey& K, bool bDown)
	{
		PC->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), K,
			bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
	};

	if (NPCDTime > 15.f)
	{
		Fail(FString::Printf(TEXT("timeout in step=%d"), NPCDStep));
		return;
	}

	AERNPCActor* GuideNPC = GM->GetGuideNPC();
	if (!GuideNPC)
	{
		if (NPCDTime > 2.f)
		{
			Fail(TEXT("AOrbitalGameMode did not spawn GuideNPC in Oasis Hall"));
		}
		return;
	}

	const FTransform ParentT = GuideNPC->GetParentSpaceTransform();

	auto ComputeFacingDot = [&](const FVector& TargetWorld) -> float
	{
		const FVector NpcLocal = GuideNPC->GetCurrentLocalLocation();
		const FVector TargetLocal = ParentT.InverseTransformPosition(TargetWorld);
		FVector2D ToTarget(TargetLocal.X - NpcLocal.X, TargetLocal.Y - NpcLocal.Y);
		if (!ToTarget.Normalize())
		{
			return 1.f;
		}
		const float YawRad = FMath::DegreesToRadians(GuideNPC->GetCurrentLocalYaw());
		const FVector2D NpcFwd(FMath::Cos(YawRad), FMath::Sin(YawRad));
		return float(FVector2D::DotProduct(NpcFwd, ToTarget));
	};

	switch (NPCDStep)
	{
	case 0: // 1) 校验目录、挂载、位置与静止不误触
	{
		if (NPCDTime < 0.40f)
		{
			return;
		}
		FString CatErr;
		const auto& Cat = ER::Campaign::FERDialogueCatalog::Get();
		if (!Cat.Validate(CatErr))
		{
			Fail(FString::Printf(TEXT("Catalog validate failed: %s"), *CatErr));
			return;
		}
		const FERDialogueNodeRow* Entry = Cat.FindEntryNode(TEXT("GuideBot_Intro"));
		if (!Entry || Entry->LineText.IsEmpty())
		{
			Fail(TEXT("Missing GuideBot_Intro entry node"));
			return;
		}
		TArray<FERDialogueOption> Opts;
		Entry->ParseOptions(Opts);
		if (Opts.Num() != 2)
		{
			Fail(FString::Printf(TEXT("Expected 2 intro options, got %d"), Opts.Num()));
			return;
		}
		if (!Cast<AOrbitalOasisHall>(GuideNPC->GetAttachParentActor()))
		{
			Fail(TEXT("GuideNPC is not attached to AOrbitalOasisHall"));
			return;
		}
		const FVector HeroLocal = ParentT.InverseTransformPosition(Hero->GetActorLocation());
		const FVector NpcLocal = GuideNPC->GetCurrentLocalLocation();
		const double StartDist = FVector::Dist2D(HeroLocal, NpcLocal);
		if (StartDist > 420.0 || StartDist < 200.0)
		{
			Fail(FString::Printf(TEXT("Unexpected spawn distance=%.1f cm"), StartDist));
			return;
		}
		if (DialogueSub->IsDialogueOpen())
		{
			Fail(TEXT("Passive dialogue triggered before player moved"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[NPCDialogue] Catalog(%s) + spawn(%.1f cm) + idle hold PASS"),
			*Cat.GetSource(), StartDist);

		GNPCDStartHeroLocal = HeroLocal;
		Key(EKeys::W, true);
		NPCDStep = 1;
		NPCDTime = 0.f;
		return;
	}
	case 1: // 2) 往前走一小步，验证被动触发 + 锁输入 + 面向玩家
	{
		// Also push direct movement input to be resilient against headless timing.
		Hero->AddMovementInput(ParentT.TransformVectorNoScale(FVector(1.f, 0.f, 0.f)));
		if (DialogueSub->IsDialogueOpen())
		{
			Key(EKeys::W, false);
			if (DialogueSub->GetActiveNPC() != GuideNPC || DialogueSub->GetActiveOptions().Num() != 2)
			{
				Fail(TEXT("Passive dialogue opened with unexpected NPC/options"));
				return;
			}
			if (!PC->IsMoveInputIgnored() || !PC->IsLookInputIgnored() || !PC->bShowMouseCursor)
			{
				Fail(TEXT("Dialogue open did not lock movement/look and show cursor"));
				return;
			}
			if (!DialogueSub->HasPassiveTriggered(GuideNPC->GetEffectiveNpcId()))
			{
				Fail(TEXT("Passive trigger was not marked triggered"));
				return;
			}
			const float FacingDot = ComputeFacingDot(Hero->GetActorLocation());
			if (FacingDot < 0.85f)
			{
				Fail(FString::Printf(TEXT("GuideNPC did not face player on passive trigger (dot=%.3f)"), FacingDot));
				return;
			}
			const FVector HeroLocal = ParentT.InverseTransformPosition(Hero->GetActorLocation());
			const double StepMoved = FVector::Dist2D(HeroLocal, GNPCDStartHeroLocal);
			UE_LOG(LogERWFC, Log, TEXT("[NPCDialogue] Passive trigger PASS (step=%.1f cm, dot=%.3f)"), StepMoved, FacingDot);

			// 点击/选择选项 0（“是的”）结束对话
			if (!DialogueSub->SelectOption(0, *GM, PC))
			{
				Fail(TEXT("SelectOption(0) failed"));
				return;
			}
			if (DialogueSub->IsDialogueOpen() || PC->IsMoveInputIgnored() || PC->IsLookInputIgnored() || PC->bShowMouseCursor)
			{
				Fail(TEXT("Closing dialogue did not restore controller input mode"));
				return;
			}
			GNPCDPostCloseHeroLocal = HeroLocal;
			NPCDStep = 2;
			NPCDTime = 0.f;
			return;
		}
		if (NPCDTime > 2.5f)
		{
			Key(EKeys::W, false);
			Fail(TEXT("Walking forward did not trigger passive intro dialogue"));
		}
		return;
	}
	case 2: // 3) 确认不重复被动触发，并验证控制器已恢复移动
	{
		Hero->AddMovementInput(ParentT.TransformVectorNoScale(FVector(1.f, 0.f, 0.f)));
		if (DialogueSub->IsDialogueOpen())
		{
			Fail(TEXT("One-shot passive dialogue unexpectedly re-triggered"));
			return;
		}
		if (NPCDTime < 0.35f)
		{
			return;
		}
		const FVector HeroLocal = ParentT.InverseTransformPosition(Hero->GetActorLocation());
		const double MovedAfterClose = FVector::Dist2D(HeroLocal, GNPCDPostCloseHeroLocal);
		if (MovedAfterClose < 20.0)
		{
			Fail(FString::Printf(TEXT("Player could not move after closing dialogue (moved=%.1f cm)"), MovedAfterClose));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[NPCDialogue] Option 1 close + input handover + no re-trigger PASS (moved=%.1f cm)"), MovedAfterClose);

		// 把玩家挪到交互圈外（大厅前方开阔区），验证 NPC 开始在范围内随机游走
		const FVector AwayLocal = GuideNPC->GetHomeLocalLocation() + FVector(460.f, 260.f, 100.f);
		Hero->SetActorLocation(ParentT.TransformPosition(AwayLocal), false, nullptr, ETeleportType::TeleportPhysics);
		Hero->RefreshOrbitalFrameAfterTeleport();
		GNPCDWanderOriginLocal = GuideNPC->GetCurrentLocalLocation();
		GNPCDMaxWanderDist = 0.0;
		NPCDStep = 3;
		NPCDTime = 0.f;
		return;
	}
	case 3: // 4) 验证随机游走且不越界
	{
		const FVector CurLocal = GuideNPC->GetCurrentLocalLocation();
		const double DistFromOrigin = FVector::Dist2D(CurLocal, GNPCDWanderOriginLocal);
		const double DistFromHome = FVector::Dist2D(CurLocal, GuideNPC->GetHomeLocalLocation());
		GNPCDMaxWanderDist = FMath::Max(GNPCDMaxWanderDist, DistFromOrigin);
		if (DistFromHome > double(320.f))
		{
			Fail(FString::Printf(TEXT("NPC wandered outside WanderRadius: distFromHome=%.1f"), DistFromHome));
			return;
		}
		if (GNPCDMaxWanderDist >= 25.0)
		{
			UE_LOG(LogERWFC, Log, TEXT("[NPCDialogue] Wander PASS (moved=%.1f cm, fromHome=%.1f cm)"),
				GNPCDMaxWanderDist, DistFromHome);

			// 把玩家放到 NPC 侧方（垂直于当前朝向，约 170 cm），迫使 NPC 转身看向玩家后按 F 交互
			const float YawRad = FMath::DegreesToRadians(GuideNPC->GetCurrentLocalYaw());
			const FVector SideDir(-FMath::Sin(YawRad), FMath::Cos(YawRad), 0.f);
			const FVector SideLocal = CurLocal + SideDir * 170.f + FVector(0.f, 0.f, 96.f);
			GNPCDTurnTargetWorld = ParentT.TransformPosition(SideLocal);
			Hero->SetActorLocation(GNPCDTurnTargetWorld, false, nullptr, ETeleportType::TeleportPhysics);
			Hero->RefreshOrbitalFrameAfterTeleport();
			bGNPCDPressedF = false;
			NPCDStep = 4;
			NPCDTime = 0.f;
			return;
		}
		if (NPCDTime > 6.5f)
		{
			Fail(FString::Printf(TEXT("NPC did not wander after intro dialogue (maxMoved=%.1f cm)"), GNPCDMaxWanderDist));
		}
		return;
	}
	case 4: // 5) 验证靠近按 F 进入对话 + 转身面向玩家 + 选选项 2（“你好”）退出
	{
		if (!bGNPCDPressedF && NPCDTime >= 0.08f)
		{
			if (!GM->NearNPC(Hero))
			{
				Fail(TEXT("NearNPC returned false beside GuideNPC"));
				return;
			}
			bGNPCDPressedF = true;
			Key(EKeys::F, true);
			return;
		}
		if (bGNPCDPressedF)
		{
			Key(EKeys::F, false);
		}
		if (DialogueSub->IsDialogueOpen())
		{
			const float Dot = ComputeFacingDot(Hero->GetActorLocation());
			if (Dot < 0.85f && NPCDTime < 1.2f)
			{
				return; // 等待 NPC 转身对齐玩家
			}
			if (Dot < 0.85f)
			{
				Fail(FString::Printf(TEXT("NPC failed to turn toward player on F interact (dot=%.3f)"), Dot));
				return;
			}
			if (!DialogueSub->SelectOption(1, *GM, PC))
			{
				Fail(TEXT("SelectOption(1) failed"));
				return;
			}
			if (DialogueSub->IsDialogueOpen() || PC->IsMoveInputIgnored() || PC->bShowMouseCursor)
			{
				Fail(TEXT("Closing F-triggered dialogue did not restore controller"));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[NPCDialogue] F-interact + turn-to-player(dot=%.3f) + option 2 close PASS"), Dot);
			UE_LOG(LogERWFC, Log, TEXT("[NPCDialogue] Smoke PASS"));
			bNPCDialogueSmokeActive = false;
			UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, false);
			return;
		}
		if (NPCDTime > 2.0f)
		{
			Fail(TEXT("Pressing F near GuideNPC did not open dialogue"));
		}
		return;
	}
	default:
		break;
	}
}
#endif
