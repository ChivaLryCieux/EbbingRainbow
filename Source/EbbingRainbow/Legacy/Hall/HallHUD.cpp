// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/Hall/HallHUD.h"
#include "Core/ERLog.h"
#include "EngineUtils.h"
#include "Legacy/Hall/HallDiegeticScreenActor.h"
#include "Legacy/Hall/HallPlayerController.h"
#include "Legacy/Campaign/GalacticCampaignSubsystem.h"
#include "Legacy/DroneSystem/RecycleStashSubsystem.h"
#include "Legacy/Run/RunSubsystem.h"
#include "Legacy/Stock/StockMarketSubsystem.h"
#include "Legacy/UI/Campaign/ERGalaCommandPanel.h"
#include "UI/FrontEnd/ERHallHUD.h"
#include "Legacy/UI/Hall/ERPersonnelPanel.h"
#include "Legacy/UI/RelicDeck/ERRelicDeckPanel.h"
#include "Legacy/UI/Stock/ERStockMarketPanel.h"
#include "UI/Common/ERUITheme.h"
#include "Legacy/RelicDeck/RelicDeckMatch.h"
#include "Legacy/RelicDeck/RelicGoBoardActor.h"
#include "Legacy/RelicDeck/RelicPillarActor.h"
#include "Legacy/Hall/SanctumCharacterSelectActor.h"
#include "Legacy/Hall/SanctumCharacterSelectPanel.h"
#include "Legacy/Hall/SanctumDispatchActor.h"
#include "Legacy/Hall/SanctumDispatchPanel.h"
#include "Engine/Texture2D.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "UnrealClient.h"

AHallHUD::AHallHUD()
{
}

void AHallHUD::BeginPlay()
{
	Super::BeginPlay();

	if (APlayerController* PC = GetOwningPlayerController())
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
		HallWidget = CreateWidget<UERHallHUD>(PC, WidgetClass);
		if (HallWidget)
		{
			BindHallWidgetFrontEnd(PC);
			HallWidget->AddToViewport(10);
			if (AHallPlayerController* HallPC = Cast<AHallPlayerController>(PC))
			{
				if (HallPC->IsFirstPersonActive()) { HallWidget->EnterFirstPersonMode(); }
				else { HallWidget->ShowTitleMenu(); }
			}
		}
	}

#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(), TEXT("-HallShot")))
	{
		if (UWorld* World = GetWorld())
		{
			FTimerHandle Tmp;
			World->GetTimerManager().SetTimer(Tmp, []()
			{
				FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / TEXT("HallShot"), true, true);
			}, 1.5f, false);
		}
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("-GalaShot")))
	{
		if (UWorld* World = GetWorld())
		{
			int32 GalaTab = 0;
			FParse::Value(FCommandLine::Get(), TEXT("GalaTab="), GalaTab);
			TWeakObjectPtr<AHallHUD> Self(this);
			FTimerHandle T1, T2;
			World->GetTimerManager().SetTimer(T1, [Self, GalaTab]()
			{
				if (Self.IsValid()) { Self->OpenGalacticPanel(GalaTab); }
			}, 1.2f, false);
			World->GetTimerManager().SetTimer(T2, []()
			{
				FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / TEXT("GalaShot"), true, true);
			}, 1.8f, false);
		}
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("StockShot")))
	{
		if (UWorld* World = GetWorld())
		{
			TWeakObjectPtr<AHallHUD> Self(this);
			FTimerHandle T1, T2, T3, T4, T5, T6, TExit;
			World->GetTimerManager().SetTimer(T1, [Self]()
			{
				if (!Self.IsValid()) { return; }
				AHallPlayerController* HallPC = Cast<AHallPlayerController>(Self->GetOwningPlayerController());
				UWorld* W = Self->GetWorld();
				if (!HallPC || !W) { return; }
				HallPC->EnterFirstPerson();
				for (TActorIterator<AHallDiegeticScreenActor> It(W); It; ++It)
				{
					AHallDiegeticScreenActor* Screen = *It;
					if (!Screen) { continue; }
					const FVector TargetPos = Screen->GetActorTransform().TransformPosition(FVector(0.8f, 0.0f, Screen->ScreenCenterHeightCm));
					const FVector EyePos = HallPC->GetPawn()
						? HallPC->GetPawn()->GetActorLocation() + FVector(0.0f, 0.0f, 64.0f)
						: Screen->GetActorLocation() + Screen->GetActorForwardVector() * 380.0f + FVector(0.0f, 0.0f, 150.0f);
					HallPC->SetControlRotation((TargetPos - EyePos).Rotation());
					break;
				}
			}, 0.8f, false);
			World->GetTimerManager().SetTimer(T2, []()
			{
				FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / TEXT("StockShot_World.png"), true, false);
			}, 1.6f, false);
			World->GetTimerManager().SetTimer(T3, [Self]()
			{
				if (!Self.IsValid()) { return; }
				AHallPlayerController* HallPC = Cast<AHallPlayerController>(Self->GetOwningPlayerController());
				UWorld* W = Self->GetWorld();
				if (!HallPC || !W) { return; }
				for (TActorIterator<AHallDiegeticScreenActor> It(W); It; ++It)
				{
					if (AHallDiegeticScreenActor* Screen = *It)
					{
						HallPC->EnterDiegeticScreen(Screen);
						break;
					}
				}
			}, 2.0f, false);
			World->GetTimerManager().SetTimer(T4, []()
			{
				FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / TEXT("StockShot_Overview.png"), true, false);
			}, 2.7f, false);
			World->GetTimerManager().SetTimer(T5, [Self]()
			{
				if (!Self.IsValid() || !Self->GetWorld()) { return; }
				for (TActorIterator<AHallDiegeticScreenActor> It(Self->GetWorld()); It; ++It)
				{
					if (AHallDiegeticScreenActor* Screen = *It)
					{
						if (UERStockMarketPanel* Panel = Screen->GetStockPanel())
						{
							Panel->OpenCompanyDetail(2);
						}
						break;
					}
				}
			}, 3.1f, false);
			World->GetTimerManager().SetTimer(T6, []()
			{
				FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / TEXT("StockShot_Kline_Iris.png"), true, false);
			}, 3.6f, false);
			World->GetTimerManager().SetTimer(TExit, []()
			{
				FPlatformMisc::RequestExit(false);
			}, 4.2f, false);
		}
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("RelicDeckSmoke")))
	{
		FString SmokeSummary;
		const bool bLogicOk = FRelicDeckMatch::RunSmokeSelfTest(SmokeSummary);
		OpenRelicDeckPanel();
		const bool bOpenOk = IsRelicDeckPanelOpen()
			&& RelicDeckPanel != nullptr
			&& RelicDeckPanel->GetMatch().GetHand().Num() == FRelicDeckMatch::StartingHandSize;
		CloseRelicDeckPanel();
		const bool bCloseOk = !IsRelicDeckPanelOpen();

		if (UWorld* World = GetWorld())
		{
			FTimerHandle CheckTimer;
			World->GetTimerManager().SetTimer(CheckTimer, [this, bLogicOk, bOpenOk, bCloseOk, SmokeSummary]()
			{
				bool bBoard3DOk = false;
				bool bHudLinkOk = false;
				bool bPillarsOk = false;
				bool bGhostOk = false;
				int32 BoardStonesAfterTest = -1;
				int32 PillarCount = 0;
				int32 ShatterShards = 0;
				if (UWorld* W = GetWorld())
				{
					ARelicGoBoardActor* BoardActor = nullptr;
					for (TActorIterator<ARelicGoBoardActor> It(W); It; ++It)
					{
						BoardActor = *It;
						break;
					}
					if (BoardActor)
					{
						const bool bInitialLoaded = BoardActor->GetActiveStoneCount() > 0;
						BoardActor->SandboxQuadrantFlip(0);
						BoardActor->SandboxQuadrantRotate(0);

						FRelicGoBoard TestBoard;
						TestBoard.SetCell(4, 4, ERelicGoCell::EnemyPillar);
						TestBoard.SetCell(3, 4, ERelicGoCell::White);
						TestBoard.SetCell(5, 4, ERelicGoCell::White);
						TestBoard.SetCell(4, 3, ERelicGoCell::White);
						TestBoard.SetCell(4, 5, ERelicGoCell::White);
						const FRelicGoBoardSnapshot GhostPreSnap = TestBoard.MakeSnapshot();
						TestBoard.ResolveCaptures(ERelicGoTeam::Player);
						const FRelicGoBoardSnapshot GhostPostSnap = TestBoard.MakeSnapshot();
						BoardActor->SyncFromBoardSnapshot(GhostPostSnap, {}, true);
						BoardStonesAfterTest = BoardActor->GetActiveStoneCount();
						bBoard3DOk = bInitialLoaded && (BoardStonesAfterTest == 4);

						BoardActor->SetGhostBoardPreview(&GhostPreSnap, &GhostPostSnap);
						const bool bGhostEntered = BoardActor->IsGhostPreviewActive();
						BoardActor->SetGhostBoardPreview(nullptr);
						const bool bGhostExited = !BoardActor->IsGhostPreviewActive() && (BoardActor->GetActiveStoneCount() == 4);
						bGhostOk = bGhostEntered && bGhostExited;

						TArray<FRelicPillarState> IntactPP = {
							{ 0, 1, 1, false, FIntPoint(-1, -1) },
							{ 1, 1, 1, false, FIntPoint(-1, -1) },
							{ 2, 1, 1, false, FIntPoint(-1, -1) }
						};
						TArray<FRelicPillarState> IntactEP = {
							{ 0, 1, 1, false, FIntPoint(-1, -1) },
							{ 1, 1, 1, false, FIntPoint(-1, -1) },
							{ 2, 1, 1, false, FIntPoint(-1, -1) }
						};
						BoardActor->SyncPillarActors(IntactPP, IntactEP, false);

						TArray<FRelicPillarState> TestPP = {
							{ 0, 1, 1, false, FIntPoint(-1, -1) },
							{ 1, 1, 1, false, FIntPoint(-1, -1) },
							{ 2, 0, 1, false, FIntPoint(-1, -1) }
						};
						TArray<FRelicPillarState> TestEP = {
							{ 0, 0, 1, false, FIntPoint(-1, -1) },
							{ 1, 1, 1, false, FIntPoint(-1, -1) },
							{ 2, 1, 1, true,  FIntPoint(4, 4) }
						};
						BoardActor->SyncPillarActors(TestPP, TestEP, true);

						int32 PlayerCubeCount = 0;
						int32 EnemyCubeCount = 0;
						bool bHiddenOnBoardVerified = false;
						bool bShatterBurstVerified = false;
						for (TActorIterator<ARelicPillarActor> PIt(W); PIt; ++PIt)
						{
							if (const ARelicPillarActor* PActor = *PIt)
							{
								++PillarCount;
								if (PActor->OwnerTeam == ERelicGoTeam::Player)
								{
									++PlayerCubeCount;
								}
								else if (PActor->OwnerTeam == ERelicGoTeam::Enemy)
								{
									++EnemyCubeCount;
									if (PActor->PillarSlotIndex == 0 && PActor->IsShattered() && PActor->GetActiveShardCount() > 0)
									{
										ShatterShards = PActor->GetActiveShardCount();
										bShatterBurstVerified = true;
									}
									if (PActor->PillarSlotIndex == 2 && PActor->IsHiddenForBoard())
									{
										bHiddenOnBoardVerified = true;
									}
								}
							}
						}
						bPillarsOk = (BoardActor->GetBoundPillarCount() == 6)
							&& (PlayerCubeCount == 3)
							&& (EnemyCubeCount == 3)
							&& bHiddenOnBoardVerified
							&& bShatterBurstVerified;

						OpenRelicDeckPanelFor3DBoard(BoardActor);
						const bool bLinkedOpen = IsRelicDeckPanelOpen()
							&& RelicDeckPanel != nullptr
							&& RelicDeckPanel->Is3DBoardMode()
							&& BoardActor->IsHUDControlled();
						CloseRelicDeckPanel();
						const bool bLinkedClose = !IsRelicDeckPanelOpen() && !BoardActor->IsHUDControlled();
						bHudLinkOk = bLinkedOpen && bLinkedClose;
					}
				}

				if (bLogicOk && bOpenOk && bCloseOk && bBoard3DOk && bHudLinkOk && bPillarsOk && bGhostOk)
				{
					UE_LOG(LogERHall, Log, TEXT("[RelicDeckSmoke] PASS %s uiOpen=%d uiClose=%d board3D=1 hudLink=1 stones=%d pillars=%d ghost=1 shatterShards=%d"),
						*SmokeSummary, (int32)bOpenOk, (int32)bCloseOk, BoardStonesAfterTest, PillarCount, ShatterShards);
				}
				else
				{
					UE_LOG(LogERHall, Error, TEXT("[RelicDeckSmoke] FAIL logic=%d open=%d close=%d board3D=%d hudLink=%d pillarsOk=%d ghostOk=%d stones=%d pillars=%d shatterShards=%d summary=%s"),
						(int32)bLogicOk, (int32)bOpenOk, (int32)bCloseOk, (int32)bBoard3DOk, (int32)bHudLinkOk, (int32)bPillarsOk, (int32)bGhostOk, BoardStonesAfterTest, PillarCount, ShatterShards, *SmokeSummary);
				}
			}, 0.05f, false);

			FTimerHandle ExitTimer;
			World->GetTimerManager().SetTimer(ExitTimer, []()
			{
				FPlatformMisc::RequestExit(false);
			}, 0.30f, false);
		}
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("SanctumDispatchSmoke")))
	{
		if (UWorld* World = GetWorld())
		{
			TWeakObjectPtr<AHallHUD> Self(this);
			FTimerHandle CheckTimer;
			World->GetTimerManager().SetTimer(CheckTimer, [Self]()
			{
				if (!Self.IsValid()) { return; }
				UWorld* W = Self->GetWorld();
				AHallPlayerController* HallPC = Cast<AHallPlayerController>(Self->GetOwningPlayerController());
				if (!W || !HallPC)
				{
					UE_LOG(LogERHall, Error, TEXT("[SanctumDispatchSmoke] FAIL missing world or HallPlayerController"));
					FPlatformMisc::RequestExit(false);
					return;
				}

				HallPC->EnterFirstPerson();

				ASanctumDispatchActor* DispatchActor = nullptr;
				for (TActorIterator<ASanctumDispatchActor> It(W); It; ++It)
				{
					DispatchActor = *It;
					break;
				}

				UTexture2D* PortraitTex = DispatchActor ? DispatchActor->ResolvePortraitTexture() : nullptr;
				const int32 TexW = PortraitTex ? (PortraitTex->GetSizeX() > 0 ? PortraitTex->GetSizeX() : PortraitTex->GetImportedSize().X) : 0;
				const int32 TexH = PortraitTex ? (PortraitTex->GetSizeY() > 0 ? PortraitTex->GetSizeY() : PortraitTex->GetImportedSize().Y) : 0;

				bool bCandidateOk = false;
				bool bPromptOk = false;
				if (DispatchActor && HallPC->GetPawn())
				{
					const FVector TargetCenter = DispatchActor->GetActorLocation() + FVector(0.0f, 0.0f, DispatchActor->PlaceholderSize.Z * 0.5f);
					const FVector StandLoc = DispatchActor->GetActorLocation() + DispatchActor->GetActorForwardVector() * 200.0f + FVector(0.0f, 0.0f, 92.0f);
					HallPC->GetPawn()->SetActorLocation(StandLoc, false, nullptr, ETeleportType::TeleportPhysics);

					FVector EyeLoc = FVector::ZeroVector;
					FRotator EyeRot = FRotator::ZeroRotator;
					HallPC->GetPlayerViewPoint(EyeLoc, EyeRot);
					const FRotator LookRot = (TargetCenter - EyeLoc).Rotation();
					HallPC->SetControlRotation(LookRot);

					float DistSq = 0.0f;
					bCandidateOk = DispatchActor->IsInteractionCandidate(EyeLoc, LookRot.Vector(), DistSq);
					bPromptOk = !DispatchActor->GetInteractionPrompt().IsEmpty();

					DispatchActor->Interact(HallPC);
				}

				USanctumDispatchPanel* Panel = Self->GetSanctumDispatchPanel();
				const bool bOpenedOk = Self->IsSanctumDispatchPanelOpen()
					&& HallPC->IsAnyHallPanelOpen()
					&& HallPC->bShowMouseCursor
					&& Panel != nullptr
					&& Panel->HasValidLayout()
					&& Panel->GetBoundPortraitTexture() != nullptr;

				Self->CloseSanctumDispatchPanel();
				const bool bClosedOk = !Self->IsSanctumDispatchPanelOpen()
					&& !HallPC->IsAnyHallPanelOpen()
					&& !HallPC->bShowMouseCursor;

				if (DispatchActor && PortraitTex && TexW > 0 && TexH > 0 && bCandidateOk && bPromptOk && bOpenedOk && bClosedOk)
				{
					UE_LOG(LogERHall, Log, TEXT("[SanctumDispatchSmoke] PASS portrait=%dx%d candidate=%d opened=%d closed=%d"),
						TexW, TexH, (int32)bCandidateOk, (int32)bOpenedOk, (int32)bClosedOk);
				}
				else
				{
					UE_LOG(LogERHall, Error, TEXT("[SanctumDispatchSmoke] FAIL actor=%d tex=%dx%d candidate=%d prompt=%d opened=%d closed=%d"),
						DispatchActor != nullptr, TexW, TexH, (int32)bCandidateOk, (int32)bPromptOk, (int32)bOpenedOk, (int32)bClosedOk);
				}

				FPlatformMisc::RequestExit(false);
			}, 0.15f, false);
		}
	}
#endif
}

void AHallHUD::BindHallWidgetFrontEnd(APlayerController* PC)
{
	if (!HallWidget || !PC)
	{
		return;
	}
	UGalacticCampaignSubsystem* Campaign = UGalacticCampaignSubsystem::Get(this);
	TWeakObjectPtr<AHallHUD> WeakHud(this);
	TWeakObjectPtr<APlayerController> WeakPC(PC);

	HallWidget->CanContinueProvider = [Campaign]()
	{
		return Campaign && Campaign->CanContinueCampaign();
	};
	HallWidget->SaveNoticeProvider = [Campaign]()
	{
		return Campaign ? Campaign->GetSaveNotice() : FText::GetEmpty();
	};
	HallWidget->ContinueAction = [Campaign]()
	{
		return Campaign && Campaign->ContinueLatestCampaign();
	};
	HallWidget->NewGameAction = [Campaign]()
	{
		return Campaign && Campaign->StartNewCampaign(2026);
	};
	HallWidget->LoadSlotAction = [Campaign](int32 SlotIndex)
	{
		return Campaign && Campaign->LoadCampaignFromSlot(SlotIndex);
	};
	HallWidget->LoadSlotsProvider = [Campaign](TArray<UERHallHUD::FERFrontEndLoadSlot>& OutSlots)
	{
		if (!Campaign)
		{
			return;
		}
		TArray<FGalacticCampaignSaveSlotInfo> Infos = Campaign->GetSaveSlotInfos();
		Infos.Sort([](const FGalacticCampaignSaveSlotInfo& A, const FGalacticCampaignSaveSlotInfo& B)
		{
			return A.Generation > B.Generation;
		});
		for (const FGalacticCampaignSaveSlotInfo& Info : Infos)
		{
			if (!Info.bValid)
			{
				continue;
			}
			FString TimeText = TEXT("时间未知");
			if (Info.SavedAtUnixTime > 0)
			{
				TimeText = FDateTime::FromUnixTimestamp(Info.SavedAtUnixTime).ToString(TEXT("%Y-%m-%d %H:%M"));
			}
			UERHallHUD::FERFrontEndLoadSlot Slot;
			Slot.SlotIndex = Info.SlotIndex;
			Slot.Label = FString::Printf(TEXT("检查点 %s · 第 %02d 周期 · %d 银河币 · 世代 %lld · %s"),
				Info.SlotIndex == 0 ? TEXT("A") : TEXT("B"), Info.CycleIndex, Info.Credits, Info.Generation, *TimeText);
			OutSlots.Add(MoveTemp(Slot));
		}
	};
	HallWidget->ResourceTextProvider = [WeakHud](UERHallHUD::FERFrontEndResourceReadout& Out)
	{
		AHallHUD* HUD = WeakHud.Get();
		URecycleStashSubsystem* Stash = HUD ? URecycleStashSubsystem::Get(HUD) : nullptr;
		if (!Stash)
		{
			return;
		}
		const float O2 = Stash->GetResourceDays(ERecycleResourceKind::Oxygen);
		const float PW = Stash->GetResourceDays(ERecycleResourceKind::Power);
		Out.OxygenText = FString::Printf(TEXT("氧气  %.1f 天"), O2);
		Out.PowerText = FString::Printf(TEXT("电量  %.1f 天"), PW);
		Out.CoinsText = FString::Printf(TEXT("公账  %d"), Stash->GetCoins());
		if (const UStockMarketSubsystem* Market = UStockMarketSubsystem::Get(HUD))
		{
			Out.CoinsText += FString::Printf(TEXT(" · 私房钱 %d"), Market->GetPrivateFunds());
			const FERStockPosition& Pos = Market->GetActivePosition();
			if (Pos.Type == EERStockPositionType::Long) { Out.CoinsText += TEXT(" [做多]"); }
			else if (Pos.Type == EERStockPositionType::Short) { Out.CoinsText += TEXT(" [做空]"); }
		}
		Out.bOxygenLow = O2 < 1.0f;
		Out.bPowerLow = PW < 1.0f;
	};
	HallWidget->OnEnterRequested.AddLambda([WeakHud, WeakPC]()
	{
		APlayerController* Controller = WeakPC.Get();
		AHallHUD* HUD = WeakHud.Get();
		if (!HUD || !Controller)
		{
			return;
		}
		if (AHallPlayerController* HallPC = Cast<AHallPlayerController>(Controller))
		{
			HallPC->EnterFirstPerson();
			return;
		}
		if (UERHallHUD* Widget = HUD->GetHallWidget())
		{
			Widget->EnterFirstPersonMode();
		}
	});
	HallWidget->OnSettingsRequested.AddLambda([WeakHud]()
	{
		if (AHallHUD* HUD = WeakHud.Get())
		{
			HUD->OpenGalacticPanel(3, true);
		}
	});
	HallWidget->OnLaunchRouteRequested.AddLambda([WeakHud]()
	{
		AHallHUD* HUD = WeakHud.Get();
		UWorld* World = HUD ? HUD->GetWorld() : nullptr;
		UERHallHUD* Widget = HUD ? HUD->GetHallWidget() : nullptr;
		if (!World || !Widget)
		{
			return;
		}
		if (UGameInstance* GameInstance = World->GetGameInstance())
		{
			if (URunSubsystem* Run = GameInstance->GetSubsystem<URunSubsystem>())
			{
				if (!Run->HasActiveRun())
				{
					Run->StartNewRandomRun();
				}
			}
		}
		UE_LOG(LogERHall, Log, TEXT("[Hall] Launching Route Map (%s)..."), *Widget->RouteLevelName.ToString());
		UGameplayStatics::OpenLevel(World, Widget->RouteLevelName, true, Widget->RouteLevelOptions);
	});

	if (Campaign && !CampaignUpdatedHandle.IsValid())
	{
		CampaignUpdatedHandle = Campaign->OnCampaignUpdated.AddUObject(this, &AHallHUD::HandleCampaignUpdated);
	}
}

void AHallHUD::HandleCampaignUpdated()
{
	if (HallWidget)
	{
		HallWidget->RefreshFrontEndState();
	}
}

void AHallHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (CampaignUpdatedHandle.IsValid())
	{
		if (UGalacticCampaignSubsystem* Campaign = UGalacticCampaignSubsystem::Get(this))
		{
			Campaign->OnCampaignUpdated.Remove(CampaignUpdatedHandle);
		}
		CampaignUpdatedHandle.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

void AHallHUD::ToggleZenMode()
{
	if (HallWidget)
	{
		HallWidget->ToggleZenMode();
	}
}

void AHallHUD::OpenPersonnelPanel()
{
	APlayerController* PC = GetOwningPlayerController();
	if (!PC)
	{
		return;
	}

	if (!PersonnelPanel)
	{
		TSubclassOf<UUserWidget> PanelClass = UERPersonnelPanel::StaticClass();
		if (const UERUISettings* UISettings = UERUISettings::Get())
		{
			if (!UISettings->PersonnelPanelWidgetClass.IsNull())
			{
				if (UClass* Loaded = UISettings->PersonnelPanelWidgetClass.LoadSynchronous())
				{
					PanelClass = Loaded;
				}
			}
		}

		PersonnelPanel = CreateWidget<UERPersonnelPanel>(PC, PanelClass);
		if (!PersonnelPanel)
		{
			UE_LOG(LogERHall, Error, TEXT("[Hall] Failed to create personnel panel widget (%s)."), *PanelClass->GetName());
			return;
		}
		PersonnelPanel->OnPanelClosed.AddUniqueDynamic(this, &AHallHUD::HandlePersonnelPanelClosed);
		PersonnelPanel->AddToViewport(20);
	}

	if (PersonnelPanel->IsPanelOpen())
	{
		return;
	}

	// 大厅是 FP 漫游时点不到 Dock, 能点到按钮说明光标已释放; 仍然记录真实状态以便还原
	bCursorWasVisibleBeforePanel = PC->bShowMouseCursor;
	ApplyPanelInputMode(true);
	PersonnelPanel->OpenPanel();

	UE_LOG(LogERHall, Log, TEXT("[Hall] Personnel panel opened."));
}

void AHallHUD::ClosePersonnelPanel()
{
	if (!PersonnelPanel || !PersonnelPanel->IsPanelOpen())
	{
		return;
	}
	PersonnelPanel->ClosePanel();
	ApplyPanelInputMode(false);
}

bool AHallHUD::IsPersonnelPanelOpen() const
{
	return PersonnelPanel && PersonnelPanel->IsPanelOpen();
}

void AHallHUD::HandlePersonnelPanelClosed()
{
	// 退场动画已结束: 面板自行 Collapsed, 这里只保证输入状态正确
	ApplyPanelInputMode(false);
	UE_LOG(LogERHall, Log, TEXT("[Hall] Personnel panel closed."));
}

void AHallHUD::OpenGalacticPanel(int32 InitialTab, bool bSettingsOnlyMode)
{
	APlayerController* PC = GetOwningPlayerController();
	if (!PC) { return; }

	if (!GalacticPanel)
	{
		GalacticPanel = CreateWidget<UERGalaCommandPanel>(PC, UERGalaCommandPanel::StaticClass());
		if (!GalacticPanel)
		{
			UE_LOG(LogERHall, Error, TEXT("[Hall] Failed to create GalacticPanel."));
			return;
		}
		GalacticPanel->OnPanelClosed.AddUniqueDynamic(this, &AHallHUD::HandleGalacticPanelClosed);
		GalacticPanel->AddToViewport(25);
	}

	if (!GalacticPanel->IsPanelOpen())
	{
		bCursorWasVisibleBeforePanel = PC->bShowMouseCursor;
		ApplyPanelInputMode(true);
	}
	GalacticPanel->OpenPanel(InitialTab, bSettingsOnlyMode);
	UE_LOG(LogERHall, Log, TEXT("[Hall] Galactic Command Panel opened (tab=%d, settingsOnly=%d)."), InitialTab, (int32)bSettingsOnlyMode);
}

void AHallHUD::CloseGalacticPanel()
{
	if (!GalacticPanel || !GalacticPanel->IsPanelOpen()) { return; }
	GalacticPanel->ClosePanel();
	ApplyPanelInputMode(false);
}

bool AHallHUD::IsGalacticPanelOpen() const
{
	return GalacticPanel && GalacticPanel->IsPanelOpen();
}

void AHallHUD::HandleGalacticPanelClosed()
{
	ApplyPanelInputMode(false);
	UE_LOG(LogERHall, Log, TEXT("[Hall] Galactic Command Panel closed."));
}

void AHallHUD::OpenRelicDeckPanel()
{
	APlayerController* PC = GetOwningPlayerController();
	if (!PC) { return; }

	if (!RelicDeckPanel)
	{
		RelicDeckPanel = CreateWidget<UERRelicDeckPanel>(PC, UERRelicDeckPanel::StaticClass());
		if (!RelicDeckPanel)
		{
			UE_LOG(LogERHall, Error, TEXT("[Hall] Failed to create RelicDeckPanel."));
			return;
		}
		RelicDeckPanel->OnPanelClosed.AddUniqueDynamic(this, &AHallHUD::HandleRelicDeckPanelClosed);
		RelicDeckPanel->AddToViewport(28);
	}

	if (!RelicDeckPanel->IsPanelOpen())
	{
		bRelicDeckWas3DMode = false;
		bCursorWasVisibleBeforePanel = PC->bShowMouseCursor;
		ApplyPanelInputMode(true);
		RelicDeckPanel->OpenPanel();
		UE_LOG(LogERHall, Log, TEXT("[Hall] RelicDeck Panel opened."));
	}
}

void AHallHUD::OpenRelicDeckPanelFor3DBoard(ARelicGoBoardActor* Board)
{
	APlayerController* PC = GetOwningPlayerController();
	if (!PC || !Board) { return; }

	if (!RelicDeckPanel)
	{
		RelicDeckPanel = CreateWidget<UERRelicDeckPanel>(PC, UERRelicDeckPanel::StaticClass());
		if (!RelicDeckPanel)
		{
			UE_LOG(LogERHall, Error, TEXT("[Hall] Failed to create RelicDeckPanel for 3D board."));
			return;
		}
		RelicDeckPanel->OnPanelClosed.AddUniqueDynamic(this, &AHallHUD::HandleRelicDeckPanelClosed);
		RelicDeckPanel->AddToViewport(28);
	}

	bRelicDeckWas3DMode = true;
	RelicDeckPanel->OpenPanelFor3DBoard(Board);
	UE_LOG(LogERHall, Log, TEXT("[Hall] RelicDeck Panel opened in 3D board mode (%s)."), *Board->GetName());
}

void AHallHUD::CloseRelicDeckPanel()
{
	if (!RelicDeckPanel || !RelicDeckPanel->IsPanelOpen()) { return; }
	RelicDeckPanel->ClosePanel();
}

bool AHallHUD::IsRelicDeckPanelOpen() const
{
	return RelicDeckPanel && RelicDeckPanel->IsPanelOpen();
}

bool AHallHUD::IsPointerOverRelicDeckHUD() const
{
	return RelicDeckPanel && RelicDeckPanel->IsPointerOverHUD();
}

void AHallHUD::HandleRelicDeckPanelClosed()
{
	const bool bWas3D = bRelicDeckWas3DMode;
	bRelicDeckWas3DMode = false;
	if (bWas3D)
	{
		if (AHallPlayerController* HallPC = Cast<AHallPlayerController>(GetOwningPlayerController()))
		{
			if (HallPC->IsInDiegeticGoBoard())
			{
				HallPC->ExitDiegeticGoBoard();
			}
		}
	}
	else
	{
		ApplyPanelInputMode(false);
	}
	UE_LOG(LogERHall, Log, TEXT("[Hall] RelicDeck Panel closed."));
}

void AHallHUD::OpenSanctumDispatchPanel(ASanctumDispatchActor* SourceActor)
{
	APlayerController* PC = GetOwningPlayerController();
	if (!PC) { return; }

	if (!SanctumDispatchPanel)
	{
		SanctumDispatchPanel = CreateWidget<USanctumDispatchPanel>(PC, USanctumDispatchPanel::StaticClass());
		if (!SanctumDispatchPanel)
		{
			UE_LOG(LogERHall, Error, TEXT("[Hall] Failed to create SanctumDispatchPanel."));
			return;
		}
		SanctumDispatchPanel->OnPanelClosed.AddUniqueDynamic(this, &AHallHUD::HandleSanctumDispatchClosed);
		SanctumDispatchPanel->OnDepartConfirmed.AddUniqueDynamic(this, &AHallHUD::HandleSanctumDispatchConfirmed);
		SanctumDispatchPanel->AddToViewport(35);
	}

	if (SanctumDispatchPanel->IsPanelOpen())
	{
		return;
	}

	if (SourceActor)
	{
		SanctumDispatchPanel->ConfigureFromActor(SourceActor);
	}

	bCursorWasVisibleBeforePanel = PC->bShowMouseCursor;
	if (HallWidget)
	{
		HallWidget->SetDiegeticFocusMode(true);
	}
	ApplyPanelInputMode(true);
	SanctumDispatchPanel->OpenPanel();
	UE_LOG(LogERHall, Log, TEXT("[Hall] Sanctum Dispatch Panel opened."));
}

void AHallHUD::CloseSanctumDispatchPanel()
{
	if (!SanctumDispatchPanel || !SanctumDispatchPanel->IsPanelOpen())
	{
		return;
	}

	SanctumDispatchPanel->ClosePanel();
	ApplyPanelInputMode(false);
	if (HallWidget)
	{
		HallWidget->SetDiegeticFocusMode(false);
	}
}

bool AHallHUD::IsSanctumDispatchPanelOpen() const
{
	return SanctumDispatchPanel && SanctumDispatchPanel->IsPanelOpen();
}

void AHallHUD::HandleSanctumDispatchClosed()
{
	if (AHallPlayerController* HallPC = Cast<AHallPlayerController>(GetOwningPlayerController()))
	{
		if (!HallPC->IsAnyHallPanelOpen())
		{
			ApplyPanelInputMode(false);
			if (HallWidget)
			{
				HallWidget->SetDiegeticFocusMode(false);
			}
		}
	}
	UE_LOG(LogERHall, Log, TEXT("[Hall] Sanctum Dispatch Panel closed."));
}

void AHallHUD::HandleSanctumDispatchConfirmed()
{
	if (AHallPlayerController* HallPC = Cast<AHallPlayerController>(GetOwningPlayerController()))
	{
		HallPC->RequestLaunchSanctum();
	}
}

void AHallHUD::OpenCharacterSelectPanel(ASanctumCharacterSelectActor* SourceActor)
{
	APlayerController* PC = GetOwningPlayerController();
	if (!PC) { return; }

	if (!CharacterSelectPanel)
	{
		CharacterSelectPanel = CreateWidget<USanctumCharacterSelectPanel>(PC, USanctumCharacterSelectPanel::StaticClass());
		if (!CharacterSelectPanel)
		{
			UE_LOG(LogERHall, Error, TEXT("[Hall] Failed to create CharacterSelectPanel."));
			return;
		}
		CharacterSelectPanel->OnPanelClosed.AddUniqueDynamic(this, &AHallHUD::HandleCharacterSelectClosed);
		CharacterSelectPanel->OnSelectionConfirmed.AddUniqueDynamic(this, &AHallHUD::HandleCharacterSelectConfirmed);
		CharacterSelectPanel->AddToViewport(35);
	}

	if (CharacterSelectPanel->IsPanelOpen())
	{
		return;
	}

	if (SourceActor)
	{
		CharacterSelectPanel->ConfigureFromActor(SourceActor);
	}

	bCursorWasVisibleBeforePanel = PC->bShowMouseCursor;
	if (HallWidget)
	{
		HallWidget->SetDiegeticFocusMode(true);
	}
	ApplyPanelInputMode(true);
	CharacterSelectPanel->OpenPanel();
	UE_LOG(LogERHall, Log, TEXT("[Hall] Character Select Panel opened."));
}

void AHallHUD::CloseCharacterSelectPanel()
{
	if (!CharacterSelectPanel || !CharacterSelectPanel->IsPanelOpen())
	{
		return;
	}

	CharacterSelectPanel->ClosePanel();
	ApplyPanelInputMode(false);
	if (HallWidget)
	{
		HallWidget->SetDiegeticFocusMode(false);
	}
}

bool AHallHUD::IsCharacterSelectPanelOpen() const
{
	return CharacterSelectPanel && CharacterSelectPanel->IsPanelOpen();
}

void AHallHUD::HandleCharacterSelectClosed()
{
	if (AHallPlayerController* HallPC = Cast<AHallPlayerController>(GetOwningPlayerController()))
	{
		if (!HallPC->IsAnyHallPanelOpen())
		{
			ApplyPanelInputMode(false);
			if (HallWidget)
			{
				HallWidget->SetDiegeticFocusMode(false);
			}
		}
	}
	UE_LOG(LogERHall, Log, TEXT("[Hall] Character Select Panel closed."));
}

void AHallHUD::HandleCharacterSelectConfirmed()
{
	// 目前只有一个角色，确认后仅退出面板；后续在此写入所选角色。
	CloseCharacterSelectPanel();
}

void AHallHUD::ApplyPanelInputMode(bool bPanelOpen)
{
	APlayerController* PC = GetOwningPlayerController();
	if (!PC)
	{
		return;
	}

	if (bPanelOpen)
	{
		if (bCursorWasVisibleBeforePanel && HallWidget)
		{
			// 面板根画布的透明空洞不应把点击漏回标题菜单; 模态期间直接隐藏底层菜单。
			HallWidget->SetTitleMenuHidden(true);
		}
		PC->bShowMouseCursor = true;
		PC->bEnableClickEvents = true;
		PC->bEnableMouseOverEvents = true;
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
		return;
	}

	// 还原到打开面板前的状态: 原本在第一人称漫游 -> 收回光标; 原本在 UI 模式 -> 保持光标
	if (bCursorWasVisibleBeforePanel && HallWidget)
	{
		HallWidget->SetTitleMenuHidden(false);
	}
	PC->bShowMouseCursor = bCursorWasVisibleBeforePanel;
	if (bCursorWasVisibleBeforePanel)
	{
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
	}
	else
	{
		PC->SetInputMode(FInputModeGameOnly());
	}
}
