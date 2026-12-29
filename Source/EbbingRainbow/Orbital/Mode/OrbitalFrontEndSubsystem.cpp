#include "Orbital/Mode/OrbitalFrontEndSubsystem.h"
#include "Audio/ERCombatAudio.h"
#include "Campaign/Host/ERLayerPlayerController.h"
#include "Campaign/Host/ERModalInputSubsystem.h"
#include "Campaign/Progression/ERRunSubsystem.h"
#include "Core/ERLog.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Orbital/Caldera/OrbitalCalderaFracture.h"
#include "Orbital/Player/OrbitalCharacter.h"
#include "Orbital/Mode/OrbitalGameMode.h"
#include "Orbital/Player/OrbitalJetpackComponent.h"
#include "Orbital/Oasis/OrbitalOasisGameplay.h"
#include "Orbital/Player/OrbitalPlayerController.h"
#include "Orbital/World/OrbitalSceneBuilder.h"
#include "Orbital/Player/OrbitalSkiff.h"
#include "UI/Common/ERUITheme.h"
#include "UI/FrontEnd/ERHallHUD.h"

UOrbitalFrontEndSubsystem* UOrbitalFrontEndSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UOrbitalFrontEndSubsystem>() : nullptr;
}

bool UOrbitalFrontEndSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld();
}

void UOrbitalFrontEndSubsystem::Deinitialize()
{
	Cleanup();
	Super::Deinitialize();
}

void UOrbitalFrontEndSubsystem::Cleanup()
{
	if (FrontEndScreen)
	{
		if (EnterRequestedHandle.IsValid())
		{
			FrontEndScreen->OnEnterRequested.Remove(EnterRequestedHandle);
			EnterRequestedHandle.Reset();
		}
#if !UE_BUILD_SHIPPING
		FrontEndScreen->SetDebugActions({});
#endif
		FrontEndScreen->RemoveFromParent();
		FrontEndScreen = nullptr;
	}
	bFrontEndOpen = false;
	if (bFrontEndPaused)
	{
		bFrontEndPaused = false;
		if (UWorld* World = GetWorld(); World && World->IsPaused())
		{
			UGameplayStatics::SetGamePaused(this, false);
		}
	}
	BoundGameMode.Reset();
}

#if !UE_BUILD_SHIPPING
void UOrbitalFrontEndSubsystem::PopulateDebugActions(AOrbitalGameMode& GM)
{
	if (!FrontEndScreen)
	{
		return;
	}

	TWeakObjectPtr<AOrbitalGameMode> WeakGM(&GM);
	TWeakObjectPtr<UOrbitalFrontEndSubsystem> WeakSelf(this);
	TArray<UERHallHUD::FERFrontEndDebugAction> DebugActions;

	// 1. Toggle God Mode (invincibility and unlimited suit fuel)
	{
		UERHallHUD::FERFrontEndDebugAction Act;
		Act.Id = TEXT("ToggleGodMode");
		Act.LabelProvider = [WeakGM]() -> FText
		{
			const AOrbitalGameMode* Mode = WeakGM.Get();
			const UERRunSubsystem* RunSub = Mode ? UERRunSubsystem::Get(Mode) : nullptr;
			return (RunSub && RunSub->IsGodMode()) ? INVTEXT("关闭无敌与无限体力") : INVTEXT("开启无敌与无限体力");
		};
		Act.ActiveProvider = [WeakGM]() -> bool
		{
			const AOrbitalGameMode* Mode = WeakGM.Get();
			const UERRunSubsystem* RunSub = Mode ? UERRunSubsystem::Get(Mode) : nullptr;
			return RunSub && RunSub->IsGodMode();
		};
		Act.Action = [WeakGM]()
		{
			AOrbitalGameMode* Mode = WeakGM.Get();
			if (UERRunSubsystem* RunSub = Mode ? UERRunSubsystem::Get(Mode) : nullptr)
			{
				const bool bNext = !RunSub->IsGodMode();
				RunSub->SetGodMode(bNext);
				if (bNext)
				{
					if (auto* Hero = Cast<AOrbitalCharacter>(UGameplayStatics::GetPlayerPawn(Mode, 0)))
					{
						if (auto* Jet = Hero->GetJetpackComponent()) Jet->ResetFuel();
					}
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Debug GodMode -> %s"), bNext ? TEXT("ON") : TEXT("OFF"));
			}
		};
		DebugActions.Add(MoveTemp(Act));
	}

	// 2. Summon Oasis Orrery Boss
	{
		UERHallHUD::FERFrontEndDebugAction Act;
		Act.Id = TEXT("SummonOasisBoss");
		Act.LabelProvider = []() { return INVTEXT("召唤生态筒 Boss"); };
		Act.ActiveProvider = [WeakGM]() -> bool
		{
			const AOrbitalGameMode* Mode = WeakGM.Get();
			const AOrbitalStageActor* Stage = Mode ? Mode->GetStageActor() : nullptr;
			const AOrbitalOasisBoss* Boss = Stage ? Stage->GetOasisTrial().GetBoss() : nullptr;
			return IsValid(Boss) && Boss->IsEnemyEngaged();
		};
		Act.Action = [WeakGM, WeakSelf]()
		{
			AOrbitalGameMode* Mode = WeakGM.Get();
			if (AOrbitalStageActor* Stage = Mode ? Mode->GetStageActor() : nullptr)
			{
				Stage->GetOasisTrialMutable().ForceSummonBoss(Mode);
				if (UOrbitalFrontEndSubsystem* Self = WeakSelf.Get()) Self->EnterOrbitalFromFrontEnd();
			}
		};
		DebugActions.Add(MoveTemp(Act));
	}

	// 3. Complete Oasis Trial
	{
		UERHallHUD::FERFrontEndDebugAction Act;
		Act.Id = TEXT("CompleteOasisTrial");
		Act.LabelProvider = [WeakGM]() -> FText
		{
			const AOrbitalGameMode* Mode = WeakGM.Get();
			const AOrbitalStageActor* Stage = Mode ? Mode->GetStageActor() : nullptr;
			return (Stage && Stage->GetOasisTrial().IsComplete())
				? INVTEXT("生态筒已通过")
				: INVTEXT("直接通过生态筒");
		};
		Act.ActiveProvider = [WeakGM]() -> bool
		{
			const AOrbitalGameMode* Mode = WeakGM.Get();
			const AOrbitalStageActor* Stage = Mode ? Mode->GetStageActor() : nullptr;
			return Stage && Stage->GetOasisTrial().IsComplete();
		};
		Act.Action = [WeakGM, WeakSelf]()
		{
			AOrbitalGameMode* Mode = WeakGM.Get();
			if (AOrbitalStageActor* Stage = Mode ? Mode->GetStageActor() : nullptr)
			{
				Stage->GetOasisTrialMutable().ForceCompleteTrial(Mode);
				if (UOrbitalFrontEndSubsystem* Self = WeakSelf.Get()) Self->EnterOrbitalFromFrontEnd();
			}
		};
		DebugActions.Add(MoveTemp(Act));
	}

	// 4. Repair Skiff immediately
	{
		UERHallHUD::FERFrontEndDebugAction Act;
		Act.Id = TEXT("RepairSkiff");
		Act.LabelProvider = [WeakGM]() -> FText
		{
			const AOrbitalGameMode* Mode = WeakGM.Get();
			const AOrbitalSkiff* Ship = Mode ? Mode->GetSkiff() : nullptr;
			return (Ship && Ship->IsRepaired()) ? INVTEXT("飞船已修复") : INVTEXT("直接修复飞船");
		};
		Act.ActiveProvider = [WeakGM]() -> bool
		{
			const AOrbitalGameMode* Mode = WeakGM.Get();
			const AOrbitalSkiff* Ship = Mode ? Mode->GetSkiff() : nullptr;
			return Ship && Ship->IsRepaired();
		};
		Act.Action = [WeakGM, WeakSelf]()
		{
			AOrbitalGameMode* Mode = WeakGM.Get();
			if (AOrbitalSkiff* Ship = Mode ? Mode->GetSkiff() : nullptr)
			{
				Ship->SetRepaired(true);
				if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(Mode))
				{
					Audio->PlaySFX2D(ESanctumSFX::DoorUnlock, 0.95f, 1.08f);
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Debug RepairSkiff -> repaired"));
				if (UOrbitalFrontEndSubsystem* Self = WeakSelf.Get()) Self->EnterOrbitalFromFrontEnd();
			}
		};
		DebugActions.Add(MoveTemp(Act));
	}

	// 5. Toggle Caldera borehole detonation / intact reset
	{
		UERHallHUD::FERFrontEndDebugAction Act;
		Act.Id = TEXT("ToggleCalderaShatter");
		Act.LabelProvider = [WeakGM]() -> FText
		{
			const AOrbitalGameMode* Mode = WeakGM.Get();
			const AOrbitalStageActor* Stage = Mode ? Mode->GetStageActor() : nullptr;
			const UOrbitalCalderaFractureComponent* Frac = Stage ? Stage->GetCalderaFracture() : nullptr;
			return (Frac && Frac->GetState() != ECalderaFractureState::Intact)
				? INVTEXT("复原赤砾星")
				: INVTEXT("引爆赤砾星");
		};
		Act.ActiveProvider = [WeakGM]() -> bool
		{
			const AOrbitalGameMode* Mode = WeakGM.Get();
			const AOrbitalStageActor* Stage = Mode ? Mode->GetStageActor() : nullptr;
			const UOrbitalCalderaFractureComponent* Frac = Stage ? Stage->GetCalderaFracture() : nullptr;
			return Frac && Frac->GetState() == ECalderaFractureState::Shattered;
		};
		Act.Action = [WeakGM, WeakSelf]()
		{
			AOrbitalGameMode* Mode = WeakGM.Get();
			const AOrbitalStageActor* Stage = Mode ? Mode->GetStageActor() : nullptr;
			if (UOrbitalCalderaFractureComponent* Frac = Stage ? Stage->GetCalderaFracture() : nullptr)
			{
				if (Frac->GetState() == ECalderaFractureState::Intact)
				{
					Frac->TriggerDetonation(nullptr, false);
				}
				else
				{
					Frac->ResetToIntact();
				}
				if (UOrbitalFrontEndSubsystem* Self = WeakSelf.Get()) Self->EnterOrbitalFromFrontEnd();
			}
		};
		DebugActions.Add(MoveTemp(Act));
	}

	FrontEndScreen->SetDebugActions(MoveTemp(DebugActions));
}
#endif

void UOrbitalFrontEndSubsystem::ShowFrontEnd(AOrbitalGameMode& GM, APlayerController* PC, bool bFromPause)
{
	if (!PC)
	{
		return;
	}
	BoundGameMode = &GM;
	if (!FrontEndScreen)
	{
		TSubclassOf<UUserWidget> WidgetClass = UERHallHUD::StaticClass();
		if (const UERUISettings* UISettings = UERUISettings::Get())
		{
			if (!UISettings->HallHUDWidgetClass.IsNull())
			{
				if (UClass* Loaded = UISettings->HallHUDWidgetClass.LoadSynchronous())
				{
					WidgetClass = Loaded;
				}
			}
		}
		FrontEndScreen = CreateWidget<UERHallHUD>(PC, WidgetClass);
		if (!FrontEndScreen)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Failed to create Hall front-end widget; entering gameplay directly"));
			GM.SetEnteredFromFrontEnd(true);
			GM.PauseMovement(false, TEXT("FrontEnd"));
			if (AERLayerPlayerController* LayerPC = Cast<AERLayerPlayerController>(PC))
			{
				LayerPC->SetGameplayInputMode();
			}
			return;
		}
		FrontEndScreen->SetLayerFrontEndMode(true);
		EnterRequestedHandle = FrontEndScreen->OnEnterRequested.AddUObject(
			this, &UOrbitalFrontEndSubsystem::EnterOrbitalFromFrontEnd);
#if !UE_BUILD_SHIPPING
		PopulateDebugActions(GM);
#endif
		FrontEndScreen->AddToViewport(50);
	}

	bFrontEndOpen = true;
	bFrontEndPaused = bFromPause;
	GM.SetEnteredFromFrontEnd(false);
	FrontEndScreen->SetVisibility(ESlateVisibility::Visible);
	FrontEndScreen->ShowTitleMenu();
#if !UE_BUILD_SHIPPING
	FrontEndScreen->SetDebugPanelVisible(bFromPause);
#endif
	if (AOrbitalPlayerController* OrbPC = Cast<AOrbitalPlayerController>(PC))
	{
		OrbPC->UnregisterCombatInputs();
		// 暂停菜单使用具名 Token 且保留速度（bStopMovement=false），不清空零重力或飞船飞行惯性。
		OrbPC->SetFrontEndInputMode(!bFromPause);
	}
	else if (AERLayerPlayerController* LayerPC = Cast<AERLayerPlayerController>(PC))
	{
		LayerPC->UnregisterCombatInputs();
		LayerPC->SetMovementPaused(true, TEXT("FrontEnd"), !bFromPause);
		LayerPC->SetModalInputMode(true);
	}
	else
	{
		GM.PauseMovement(true, TEXT("FrontEnd"), !bFromPause);
	}
	// 开局标题不暂停世界，让生态筒流送与轨道在背景里继续预热；Esc 暂停菜单才真正冻结时间。
	if (bFromPause)
	{
		UGameplayStatics::SetGamePaused(this, true);
	}
}

void UOrbitalFrontEndSubsystem::EnterOrbitalFromFrontEnd()
{
	if (!bFrontEndOpen)
	{
		return;
	}
	bFrontEndOpen = false;
	bFrontEndPaused = false;
	if (UGameplayStatics::IsGamePaused(this))
	{
		UGameplayStatics::SetGamePaused(this, false);
	}
	if (FrontEndScreen)
	{
		FrontEndScreen->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (AOrbitalGameMode* GM = BoundGameMode.Get())
	{
		GM->SetEnteredFromFrontEnd(true);
		GM->PauseMovement(false, TEXT("FrontEnd"));
	}
	if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		if (AERLayerPlayerController* LayerPC = Cast<AERLayerPlayerController>(PC))
		{
			LayerPC->RegisterCombatInputs();
			LayerPC->SetGameplayInputMode();
		}
	}
}

void UOrbitalFrontEndSubsystem::HandleEscapeRequest(AOrbitalGameMode& GM, AOrbitalPlayerController* PC)
{
	if (bFrontEndOpen)
	{
		if (FrontEndScreen && FrontEndScreen->IsSettingsPanelOpen())
		{
			FrontEndScreen->CloseSettingsPanel();
			return;
		}
		if (bFrontEndPaused)
		{
			EnterOrbitalFromFrontEnd();
		}
		return;
	}
	if (UERModalInputSubsystem* ModalSub = UERModalInputSubsystem::Get(this))
	{
		if (ModalSub->HandleEscape(GM, PC) || ModalSub->WasEscapeConsumedThisFrame(this))
		{
			return;
		}
	}
	if (GM.IsMapOpen())
	{
		GM.SetMapOpen(false);
		return;
	}
	if (!GM.IsEntered() || GM.IsLayerWon() || GM.IsPlayerDead() || GM.IsRewardOpen()
		|| GM.IsWeaponStationOpen() || GM.IsInventoryOpen() || GM.IsDialogueOpen())
	{
		return;
	}
	ShowFrontEnd(GM, PC, true);
}
