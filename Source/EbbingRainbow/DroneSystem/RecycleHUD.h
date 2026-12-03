// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "RecycleHUD.generated.h"

class UFont;
class ULegionDeployScreen;

/** Lvl_Recycle Canvas HUD: 倒计时、回收进度、近距交互提示与结算 */
UCLASS()
class EBBINGRAINBOW_API ARecycleHUD : public AHUD
{
	GENERATED_BODY()

public:
	ARecycleHUD();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void DrawHUD() override;

private:
	UPROPERTY(Transient)
	TObjectPtr<ULegionDeployScreen> LoadingScreen;
	bool bRecycleTransitionCommitted = false;

	void DrawShadowText(const FString& Text, const FLinearColor& Color, float X, float Y, UFont* Font, float Scale = 1.0f);
	void DrawMissionStatus();
	void DrawDroneStatus();
	void DrawCenterPrompt();
	void DrawResultPanel();
};
