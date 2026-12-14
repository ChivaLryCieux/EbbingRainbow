// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/DroneSystem/RecycleHUD.h"

#include "Blueprint/UserWidget.h"
#include "Core/ERLog.h"
#include "Legacy/UI/Recycle/ERRecycleHUDWidget.h"
#include "Legacy/DroneSystem/RecycleGameMode.h"
#include "Legacy/DroneSystem/RecyclePlayerController.h"
#include "Legacy/Legion/UI/LegionDeployScreen.h"
#include "GameFramework/PlayerController.h"
#include "Legacy/UI/Stock/ERStockMarketPanel.h"

ARecycleHUD::ARecycleHUD()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
}

void ARecycleHUD::BeginPlay()
{
	Super::BeginPlay();
	UE_LOG(LogERRecycle, Log, TEXT("[RecycleLoading] HUD BeginPlay"));
	APlayerController* PC = GetOwningPlayerController();
	if (!PC)
	{
		UE_LOG(LogERRecycle, Warning, TEXT("[RecycleLoading] HUD has no player controller"));
		return;
	}

	if (UERRecycleHUDWidget* HUDWidget = CreateWidget<UERRecycleHUDWidget>(PC, UERRecycleHUDWidget::StaticClass()))
	{
		MissionHUDWidget = HUDWidget;
		MissionHUDWidget->SetVisibility(ESlateVisibility::Collapsed);
		MissionHUDWidget->AddToViewport(10);
	}

	if (ULegionDeployScreen* Screen = CreateWidget<ULegionDeployScreen>(PC, ULegionDeployScreen::StaticClass()))
	{
		LoadingScreen = Screen;
		Screen->SetupRecycleLoading();
		Screen->AddToViewport(500);
		UE_LOG(LogERRecycle, Log, TEXT("[RecycleLoading] screen created and added to viewport"));
		if (ARecyclePlayerController* RPC = Cast<ARecyclePlayerController>(PC))
		{
			RPC->SetDeploymentInputLocked(true);
		}
	}
	else
	{
		UE_LOG(LogERRecycle, Warning, TEXT("[RecycleLoading] failed to create loading screen"));
	}
}

void ARecycleHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (StockMarketPanel)
	{
		StockMarketPanel->RemoveFromParent();
		StockMarketPanel = nullptr;
	}
	if (MissionHUDWidget)
	{
		MissionHUDWidget->RemoveFromParent();
		MissionHUDWidget = nullptr;
	}
	if (LoadingScreen)
	{
		LoadingScreen->RemoveFromParent();
		LoadingScreen = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

bool ARecycleHUD::IsStockMarketOpen() const
{
	return StockMarketPanel && StockMarketPanel->IsPanelOpen();
}

void ARecycleHUD::ToggleStockMarketPanel()
{
	APlayerController* PC = GetOwningPlayerController();
	if (!PC || !bRecycleTransitionCommitted) { return; }

	if (!StockMarketPanel)
	{
		StockMarketPanel = CreateWidget<UERStockMarketPanel>(PC, UERStockMarketPanel::StaticClass());
		if (StockMarketPanel)
		{
			StockMarketPanel->OnPanelClosed.AddUniqueDynamic(this, &ARecycleHUD::HandleStockMarketClosed);
			StockMarketPanel->AddToViewport(100);
			StockMarketPanel->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	if (!StockMarketPanel) { return; }

	if (StockMarketPanel->IsPanelOpen())
	{
		StockMarketPanel->ClosePanel();
	}
	else
	{
		if (ARecyclePlayerController* RPC = Cast<ARecyclePlayerController>(PC))
		{
			RPC->SetStockOverlayInput(true);
		}
		StockMarketPanel->OpenPanel();
	}
}

void ARecycleHUD::HandleStockMarketClosed()
{
	if (ARecyclePlayerController* RPC = Cast<ARecyclePlayerController>(GetOwningPlayerController()))
	{
		RPC->SetStockOverlayInput(false);
	}
}

void ARecycleHUD::EnterMissionFinishedUI()
{
	if (bMissionFinishedUIEntered) { return; }
	bMissionFinishedUIEntered = true;
	if (StockMarketPanel && StockMarketPanel->IsPanelOpen())
	{
		StockMarketPanel->ClosePanel();
	}
	if (MissionHUDWidget)
	{
		MissionHUDWidget->ShowMissionResult();
	}
	if (ARecyclePlayerController* RPC = Cast<ARecyclePlayerController>(GetOwningPlayerController()))
	{
		RPC->SetMissionFinishedInput(true);
	}
}

void ARecycleHUD::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bRecycleTransitionCommitted && !bMissionFinishedUIEntered)
	{
		if (const ARecycleGameMode* GM = GetWorld() ? Cast<ARecycleGameMode>(GetWorld()->GetAuthGameMode()) : nullptr)
		{
			if (GM->IsMissionFinished())
			{
				EnterMissionFinishedUI();
			}
		}
	}
	if (!LoadingScreen || bRecycleTransitionCommitted) { return; }
	if (LoadingScreen->IsInViewport())
	{
		LoadingScreen->TickRecycleLoading(DeltaSeconds);
		return;
	}

	// 加载屏已完全移除后再切输入模式, 避免 UMG 仍占据视口时 GameOnly 不生效。
	bRecycleTransitionCommitted = true;
	if (ARecycleGameMode* GM = GetWorld() ? Cast<ARecycleGameMode>(GetWorld()->GetAuthGameMode()) : nullptr)
	{
		GM->BeginMission();
	}
	if (MissionHUDWidget)
	{
		MissionHUDWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	if (ARecyclePlayerController* RPC = Cast<ARecyclePlayerController>(GetOwningPlayerController()))
	{
		RPC->SetDeploymentInputLocked(false);
	}
	UE_LOG(LogERRecycle, Log, TEXT("[RecycleLoading] screen removed; mission input unlocked"));
}

void ARecycleHUD::DrawHUD()
{
	Super::DrawHUD();
}
