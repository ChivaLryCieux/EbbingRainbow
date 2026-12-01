// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "RecycleHUD.generated.h"

class UFont;

/** Lvl_Recycle Canvas HUD: 倒计时、回收进度、准星标记与结算 */
UCLASS()
class EBBINGRAINBOW_API ARecycleHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void DrawShadowText(const FString& Text, const FLinearColor& Color, float X, float Y, UFont* Font, float Scale = 1.0f);
	void DrawMissionStatus();
	void DrawWorldMarkers();
	void DrawCenterPrompt();
	void DrawResultPanel();
};
