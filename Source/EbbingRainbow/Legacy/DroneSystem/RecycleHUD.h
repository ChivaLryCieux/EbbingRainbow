// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "RecycleHUD.generated.h"

class UERRecycleHUDWidget;
class UERStockMarketPanel;
class ULegionDeployScreen;

/** Lvl_Recycle HUD: 挂载 UERRecycleHUDWidget 矢量机能界面 */
UCLASS()
class EBBINGRAINBOW_API ARecycleHUD : public AHUD
{
	GENERATED_BODY()

public:
	ARecycleHUD();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void DrawHUD() override;

	void ToggleStockMarketPanel();
	bool IsStockMarketOpen() const;
	void EnterMissionFinishedUI();

private:
	UFUNCTION()
	void HandleStockMarketClosed();

	UPROPERTY(Transient)
	TObjectPtr<ULegionDeployScreen> LoadingScreen;

	UPROPERTY(Transient)
	TObjectPtr<UERRecycleHUDWidget> MissionHUDWidget;

	UPROPERTY(Transient)
	TObjectPtr<UERStockMarketPanel> StockMarketPanel;

	bool bRecycleTransitionCommitted = false;
	bool bMissionFinishedUIEntered = false;
};
