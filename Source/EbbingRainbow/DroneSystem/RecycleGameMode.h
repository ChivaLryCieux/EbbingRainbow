// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "DroneSystem/RecycleTypes.h"
#include "RecycleGameMode.generated.h"

class ARecycleDepositZone;
class ARecycleDrone;
class ARecycleEnemyDrone;
class ARecycleJunkActor;

/**
 * Lvl_Recycle 搜打撤原型:
 * 玩家带多架回收无人机进入 Legion 自然地形, 60 秒内指挥无人机把废料送进回收区;
 * 倒计时结束时范围内的所有物资写回跨关卡仓库, 并返回 Lvl_Hall 堆成实体收藏。
 */
UCLASS()
class EBBINGRAINBOW_API ARecycleGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ARecycleGameMode();

	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	bool CommandPickup(ARecycleJunkActor* Junk);
	void FinishMissionEarly();

	/** 加载屏确认附近草皮稳定后调用: 启动任务计时并解锁玩家输入 */
	void BeginMission();
	bool IsMissionStarted() const { return bMissionStarted; }

	void NotifyEnemyDroneDestroyed(ARecycleEnemyDrone* EnemyDrone, int32 EnemyIndex);

	float GetTimeRemaining() const { return TimeRemaining; }
	float GetMissionDuration() const { return MissionDuration; }
	bool IsMissionFinished() const { return bMissionFinished; }
	const FRecycleMissionResult& GetMissionResult() const { return MissionResult; }

	ARecycleDepositZone* GetDepositZone() const { return DepositZone.Get(); }
	const TArray<TObjectPtr<ARecycleJunkActor>>& GetJunkItems() const { return JunkItems; }
	const TArray<TObjectPtr<ARecycleDrone>>& GetDrones() const { return Drones; }
	bool IsJunkAssigned(const ARecycleJunkActor* Junk) const;

	int32 GetTotalJunkCount() const;
	int32 GetSecuredJunkCount() const;
	int32 GetCarriedJunkCount() const;
	int32 GetLooseJunkCount() const;
	int32 GetSecuredValuePreview() const;

	FString GetCommandFeedback() const;
	FVector GetDepositCenter() const;

	// ---------------- 原型参数 ----------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recycle")
	float MissionDuration = 60.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recycle")
	int32 DroneCount = 4;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recycle")
	int32 JunkCount = 500;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recycle")
	int32 EnemyDroneCount = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recycle")
	float DepositRadius = 900.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recycle")
	float ScatterMinRadius = 1800.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recycle")
	float ScatterMaxRadius = 7600.0f;

private:
	void InitializeMission();
	void SpawnDrones(const FVector& PlayerPos);
	void ScatterJunk(const FVector& Center);
	void SpawnEnemyDrones(const FVector& Center);
	ERecycleJunkType PickNaturalJunkType(FRandomStream& Rng) const;
	bool TraceGroundLocation(const FVector& XYPos, FVector& OutGround) const;
	void UpdateSecuredItems();
	void FinishMission();
	void TravelBackToHall();
	void SetCommandFeedback(const FString& Text);
	bool AutoCommandNearestJunk();

	FRandomStream MissionRng;
	float TimeRemaining = 60.0f;
	float MissionElapsed = 0.0f;
	float SecureScanTimer = 0.0f;
	bool bMissionInitialized = false;
	bool bMissionStartRequested = false;
	bool bMissionStarted = false;
	bool bMissionFinished = false;
	FRecycleMissionResult MissionResult;
	FTimerHandle TravelTimer;
	FTimerHandle InitTimer;
	int32 InitAttempts = 0;

	TObjectPtr<ARecycleDepositZone> DepositZone;
	TArray<TObjectPtr<ARecycleDrone>> Drones;
	TArray<TObjectPtr<ARecycleJunkActor>> JunkItems;
	TArray<TObjectPtr<ARecycleEnemyDrone>> EnemyDrones;

	FString CommandFeedback;
	float CommandFeedbackUntilTime = 0.0f;
	bool bSmokeTest = false;
	float SmokeCommandTimer = 0.0f;
};
