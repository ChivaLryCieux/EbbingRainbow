// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "HallPlayerController.generated.h"

class AHallConsoleActor;
class AHallDiegeticScreenActor;
class AHallPhysicsPickup;
class AHallResourceMachine;
class ARelicGoBoardActor;
class ASanctumDispatchActor;
class ASanctumCharacterSelectActor;
class UInputMappingContext;
class UPhysicsHandleComponent;
class UWidgetInteractionComponent;

/**
 * 空间站大厅玩家控制器:
 *  - 启动时保持标题菜单 (UI-only + HallCameraPawn 背景机位);
 *  - 「继续/新游戏/读档」后切入第一人称备战大厅, 并挂载与 Lvl_Legion 相同的
 *    IMC_Default + IMC_MouseLook Enhanced Input 上下文;
 *  - 扫描玩家面前的 AHallConsoleActor, 按 E 唤醒银河指挥终端;
 *  - 第一人称中 Esc 返回标题菜单。
 */
UCLASS()
class EBBINGRAINBOW_API AHallPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AHallPlayerController();

	UFUNCTION(BlueprintPure, Category = "Hall")
	bool IsFirstPersonActive() const { return bFirstPersonActive; }
	bool IsAnyHallPanelOpen() const;

	/** 从标题菜单进入第一人称大厅 (相机混合回 Pawn, 隐藏主菜单, 启用移动/视角输入) */
	UFUNCTION(BlueprintCallable, Category = "Hall")
	void EnterFirstPerson();

	/** 第一人称中按 Esc 返回标题菜单; 不重置战役内存状态 */
	UFUNCTION(BlueprintCallable, Category = "Hall")
	void ReturnToTitleMenu();

	/** 推镜进入 / 退出 3D 场景化终端交互 */
	UFUNCTION(BlueprintCallable, Category = "Hall")
	void EnterDiegeticScreen(AHallDiegeticScreenActor* Screen);

	UFUNCTION(BlueprintCallable, Category = "Hall")
	void ExitDiegeticScreen();

	UFUNCTION(BlueprintPure, Category = "Hall")
	bool IsInDiegeticScreen() const { return ActiveScreen.IsValid(); }

	/** 推镜进入 / 退出 3D 场景化 9×9 棋盘校验台 */
	UFUNCTION(BlueprintCallable, Category = "Hall")
	void EnterDiegeticGoBoard(ARelicGoBoardActor* Board);

	UFUNCTION(BlueprintCallable, Category = "Hall")
	void ExitDiegeticGoBoard();

	UFUNCTION(BlueprintPure, Category = "Hall")
	bool IsInDiegeticGoBoard() const { return ActiveGoBoard.IsValid(); }

	/**
	 * 执行无天穹出击流程 (挂接静态加载过渡屏并跳转 Lvl_Sanctum)。
	 * 供大厅无天穹接驳面板「出发」按钮调用。
	 */
	UFUNCTION(BlueprintCallable, Category = "Hall")
	void RequestLaunchSanctum();

	/**
	 * 执行回收出击流程 (扣 0.8 天氧/电 + 加载接驳屏 + 跳转 Lvl_Recycle)。
	 * 供旧案虹膜终端顶栏「出击回收」按钮调用; 调用方负责先退出终端推镜。
	 */
	UFUNCTION(BlueprintCallable, Category = "Hall")
	void RequestLaunchRecycle();

	bool DebugGrabPickup(AHallPhysicsPickup* Pickup);
	float DebugThrowHeldPickup();
	float DebugAcceptHeldIntoMachine(AHallResourceMachine* Machine);
	AHallPhysicsPickup* GetHeldPickup() const { return HeldPickup.Get(); }

protected:
	virtual void BeginPlay() override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;

private:
	void OnKeyEscape();
	void OnKeyInteract();
	void OnLeftMousePressed();
	void OnLeftMouseReleased();
	void OnRightMousePressed();
	void OnBoardSandboxFlip();
	void OnBoardSandboxRotate();
	void OnBoardSandboxClear();
	void OnBoardSandboxPreset();
	void OnMouseWheelUp();
	void OnMouseWheelDown();
	void OnOpenRelicDeckPrototype();

	void ApplyTitleInputMode();
	void ApplyFirstPersonInputMode();
	void ApplyMenuCamera(bool bBlend);
	void UpdateInputContextState();
	void SetInputContextsActive(bool bActive);
	void ResetFirstPersonInputState();
	void UpdateInteractionFocus(float DeltaTime);
	void ClearInteractionFocus();
	void UpdateHeldTarget();
	bool GrabPickup(AHallPhysicsPickup* Pickup);
	float ReleaseHeldPickup(bool bThrow);
	void DropHeldPickupGently();
	void ShowInteractionToast(const FText& Text, float Duration);

	bool bFirstPersonActive = false;
	bool bInputContextsActive = false;
	float InteractionScanTimer = 0.0f;
	float HoldDistance = 170.0f;
	float ThrowSpeed = 1100.0f;
	float GrabYawOffset = 0.0f;
	float HeldStuckTime = 0.0f;
	float InteractionToastUntil = 0.0f;
	bool bLastPromptVisible = false;
	FString LastPromptString;
	FText InteractionToastText;

	TWeakObjectPtr<AHallConsoleActor> FocusedConsole;
	TWeakObjectPtr<AHallDiegeticScreenActor> FocusedScreen;
	TWeakObjectPtr<AHallDiegeticScreenActor> ActiveScreen;
	TWeakObjectPtr<ARelicGoBoardActor> FocusedGoBoard;
	TWeakObjectPtr<ARelicGoBoardActor> ActiveGoBoard;
	TWeakObjectPtr<ASanctumDispatchActor> FocusedDispatchActor;
	TWeakObjectPtr<ASanctumCharacterSelectActor> FocusedCharacterSelect;
	TWeakObjectPtr<AHallPhysicsPickup> FocusedPickup;
	TWeakObjectPtr<AHallResourceMachine> FocusedMachine;
	TWeakObjectPtr<AHallPhysicsPickup> HeldPickup;

	UPROPERTY()
	TObjectPtr<UPhysicsHandleComponent> PhysicsHandle;

	UPROPERTY()
	TObjectPtr<UWidgetInteractionComponent> WidgetInteractor;

	TSoftObjectPtr<UInputMappingContext> DefaultMappingContext;
	TSoftObjectPtr<UInputMappingContext> MouseLookMappingContext;
};
