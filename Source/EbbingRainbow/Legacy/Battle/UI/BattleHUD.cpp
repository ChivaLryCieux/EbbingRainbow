// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/Battle/UI/BattleHUD.h"
#include "Core/ERLog.h"
#include "Legacy/UI/Battle/ERBattleHUD.h"
#include "UI/Common/ERUITheme.h"
#include "Legacy/Battle/Core/BattleGameMode.h"
#include "Legacy/Battle/Core/BattleManager.h"
#include "Legacy/Battle/Units/BattleUnit.h"
#include "Legacy/Battle/Player/BattlePlayerController.h"
#include "Legacy/UI/Hall/ERHallHUD.h"
#include "Engine/Canvas.h"

ABattleHUD::ABattleHUD()
{
}

void ABattleHUD::BeginPlay()
{
	Super::BeginPlay();

	// 防御性保护：若意外在 Hall 关卡下运行了 BattleHUD，自动回退显示大厅 UI，避免用户看到战斗黑屏或错误界面
	if (GetWorld() && GetWorld()->GetMapName().Contains(TEXT("Hall")))
	{
		UE_LOG(LogERBattleUI, Warning, TEXT("[BattleHUD] Hall level detected under BattleHUD! Spawning HallHUD widget fallback."));
		if (APlayerController* PC = GetOwningPlayerController())
		{
			PC->bShowMouseCursor = true;
			PC->bEnableClickEvents = true;
			PC->bEnableMouseOverEvents = true;

			TSubclassOf<UUserWidget> HallClass = UERHallHUD::StaticClass();
			if (const UERUISettings* UISettings = UERUISettings::Get())
			{
				if (!UISettings->HallHUDWidgetClass.IsNull())
				{
					if (UClass* Loaded = UISettings->HallHUDWidgetClass.LoadSynchronous())
					{
						HallClass = Loaded;
					}
				}
			}
			if (UUserWidget* HallWidget = CreateWidget<UUserWidget>(PC, HallClass))
			{
				HallWidget->AddToViewport(10);
			}
		}
		return;
	}

	TryInitWidget();
}

UBattleManager* ABattleHUD::GetBattleManager() const
{
	if (UWorld* World = GetWorld())
	{
		if (ABattleGameMode* GM = Cast<ABattleGameMode>(World->GetAuthGameMode()))
		{
			return GM->GetBattleManager();
		}
	}
	return nullptr;
}

void ABattleHUD::TryInitWidget()
{
	if (bWidgetInitialized && MainWidget)
	{
		return;
	}

	APlayerController* PC = GetOwningPlayerController();
	UBattleManager* Mgr = GetBattleManager();
	if (!PC || !Mgr)
	{
		return;
	}

	if (!MainWidget)
	{
		// WBP 子类可在 Project Settings -> ER UI 里指认; 缺省直接用 C++ 类
		TSubclassOf<UUserWidget> WidgetClass = UERBattleHUD::StaticClass();
		if (const UERUISettings* UISettings = UERUISettings::Get())
		{
			if (!UISettings->BattleHUDWidgetClass.IsNull())
			{
				if (UClass* Loaded = UISettings->BattleHUDWidgetClass.LoadSynchronous())
				{
					WidgetClass = Loaded;
				}
			}
		}
		MainWidget = CreateWidget<UERBattleHUD>(PC, WidgetClass);
		if (MainWidget)
		{
			MainWidget->InitializeBattleUI(Mgr, Cast<ABattlePlayerController>(PC));
			MainWidget->AddToViewport(10);
		}
	}
	else
	{
		MainWidget->InitializeBattleUI(Mgr, Cast<ABattlePlayerController>(PC));
	}

	if (Mgr)
	{
		Mgr->OnBattleStatusMessage.RemoveAll(this);
		Mgr->OnBattleStatusMessage.AddDynamic(this, &ABattleHUD::AddBattleLog);
	}

	bWidgetInitialized = true;
}

void ABattleHUD::AddBattleLog(const FString& Message)
{
	RecentLogs.Add(Message);
	if (RecentLogs.Num() > 8)
	{
		RecentLogs.RemoveAt(0);
	}

	if (MainWidget)
	{
		MainWidget->PostNotification(Message);
	}
}

bool ABattleHUD::IsMouseOverUI() const
{
	if (MainWidget)
	{
		return MainWidget->IsMouseOverInteractiveUI();
	}
	return false;
}

bool ABattleHUD::HandleMouseClick(const FVector2D& MousePos)
{
	return IsMouseOverUI();
}

void ABattleHUD::DrawHUD()
{
	Super::DrawHUD();

	if (GetWorld() && GetWorld()->GetMapName().Contains(TEXT("Hall")))
	{
		return;
	}

	// 确保在世界与关卡准备完毕后挂载 UMG
	if (!bWidgetInitialized)
	{
		TryInitWidget();
	}
}
