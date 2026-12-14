// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Legacy/Hall/HallDiegeticScreenActor.h"
#include "HallIrisTerminalActor.generated.h"

class UERIrisTerminalPanel;

/**
 * 大厅统一「虹膜终端」3D 机台 (Day 3):
 *  - 几何、推镜、屏幕光与鼠标直点交互完全复用 AHallDiegeticScreenActor;
 *  - 仅把托管面板换成四合一 UERIrisTerminalPanel (装备改装 / 无人机编队 / 回收图鉴 / 虹膜股市);
 *  - 终端顶栏「出击回收」按钮会先退出推镜再走玩家控制器的出击流程。
 */
UCLASS(Blueprintable, ClassGroup = "EbbingRainbow|Hall")
class EBBINGRAINBOW_API AHallIrisTerminalActor : public AHallDiegeticScreenActor
{
	GENERATED_BODY()

public:
	AHallIrisTerminalActor();

	UERIrisTerminalPanel* GetTerminalPanel() const { return TerminalPanel; }

protected:
	virtual UUserWidget* CreateHostedPanel(APlayerController* PC) override;

private:
	UFUNCTION()
	void HandleLaunchRecycleRequested();

	UPROPERTY(Transient)
	TObjectPtr<UERIrisTerminalPanel> TerminalPanel;
};
