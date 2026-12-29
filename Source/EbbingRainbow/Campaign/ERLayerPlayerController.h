#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "ERLayerPlayerController.generated.h"

class AERLayerGameModeBase;
class UInputMappingContext;
class UUserWidget;

/**
 * 共通战斗层 PlayerController：
 * 承接从 AERLayerGameModeBase 下沉的 Enhanced Input 映射注册、输入模式/光标切换、
 * 暂停控制与每帧按键/奖励弹窗命中路由。
 */
UCLASS()
class EBBINGRAINBOW_API AERLayerPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& HiddenComponents) override;

	bool IsCameraModeActive() const { return bCameraMode; }

	void RegisterCombatInputs();
	void UnregisterCombatInputs();
	bool HasRegisteredCombatInputs() const { return !RegisteredInputs.IsEmpty(); }

	void SetGameplayInputMode();
	void SetLoadingInputMode(UUserWidget* ScreenWidget);
	void SetRewardInputMode(bool bActive);
	/** 通用选择模态输入模式（藏品三选一 / 武器库共用：显示光标的 GameAndUI） */
	void SetModalInputMode(bool bActive);
	void SetMovementPaused(bool bPaused, FName Token = TEXT("LayerPause"), bool bStopMovement = true);

	/** 由 GameMode::Tick 按确定顺序调用，保持与烟测一致的帧内时序。返回 true 表示输入已消费本帧流程。 */
	bool ProcessLayerInput(AERLayerGameModeBase& GM);

private:
	bool bCameraMode = false;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInputMappingContext>> RegisteredInputs;
};
