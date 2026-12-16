// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/Hall/HallIrisTerminalActor.h"

#include "Engine/World.h"
#include "Legacy/Hall/HallPlayerController.h"
#include "Legacy/UI/Hall/ERIrisTerminalPanel.h"

AHallIrisTerminalActor::AHallIrisTerminalActor()
{
	InteractionPrompt = INVTEXT("F · 接入虹膜终端");
	// 四合一终端内容更密, 默认给更高渲染分辨率与更大屏幕
	DrawSize = FIntPoint(1920, 1080);
	ScreenWidthCm = 240.0f;
	ScreenCenterHeightCm = 150.0f;
}

UUserWidget* AHallIrisTerminalActor::CreateHostedPanel(APlayerController* PC)
{
	UERIrisTerminalPanel* Panel = nullptr;
	if (PC)
	{
		Panel = CreateWidget<UERIrisTerminalPanel>(PC, UERIrisTerminalPanel::StaticClass());
	}
	else if (UWorld* World = GetWorld())
	{
		Panel = CreateWidget<UERIrisTerminalPanel>(World, UERIrisTerminalPanel::StaticClass());
	}

	if (Panel)
	{
		TerminalPanel = Panel;
		Panel->SetEmbeddedScreenMode(true);
		Panel->OnLaunchRecycleRequested.AddUniqueDynamic(this, &AHallIrisTerminalActor::HandleLaunchRecycleRequested);
		Panel->OpenPanel();
	}
	return Panel;
}

void AHallIrisTerminalActor::HandleLaunchRecycleRequested()
{
	AHallPlayerController* PC = GetFocusedController();
	if (!PC)
	{
		return;
	}

	// 先退出推镜恢复第一人称, 再走标准出击流程 (加载屏 + 扣除 0.8 天氧/电)
	PC->ExitDiegeticScreen();
	PC->RequestLaunchRecycle();
}
