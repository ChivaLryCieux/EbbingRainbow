// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"

class AHallPhysicsPickup;
class AHallStockpileActor;
#include "HallGameMode.generated.h"

/**
 * 空间站大厅游戏模式:
 * 绑定空间站镜头展示 Pawn、大厅交互控制器与明日方舟风格高科技 HUD。
 */
UCLASS()
class EBBINGRAINBOW_API AHallGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AHallGameMode();

	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	virtual APawn* SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform) override;
	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	void UpdateHallLoopSmoke(float DeltaSeconds);

	bool bHallLoopSmoke = false;
	int32 HallLoopSmokePhase = 0;
	float HallLoopSmokeTimer = 0.0f;
	int32 ThrowHitStart = 0;
	FVector ThrowStartLocation = FVector::ZeroVector;
	TWeakObjectPtr<AHallStockpileActor> SmokeStockpile;
	TWeakObjectPtr<AHallPhysicsPickup> SmokeThrowPickup;
};
