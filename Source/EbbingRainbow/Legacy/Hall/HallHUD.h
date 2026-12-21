// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "HallHUD.generated.h"

class ARelicGoBoardActor;
class ASanctumDispatchActor;
class UERHallHUD;
class UERGalaCommandPanel;
class UERPersonnelPanel;
class UERRelicDeckPanel;
class USanctumDispatchPanel;
class ASanctumCharacterSelectActor;
class USanctumCharacterSelectPanel;
class UUserWidget;

/**
 * 空间站大厅 HUD:
 * 加载并呈现空间站主界面蓝图 (WBP_HallHUD, 在 Project Settings -> ER UI 指认), 支持观景模式切换。
 * 同时负责「人员管理」面板的创建 / 输入模式 / 关闭清理。
 */
UCLASS()
class EBBINGRAINBOW_API AHallHUD : public AHUD
{
	GENERATED_BODY()

public:
	AHallHUD();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 切换观景模式 */
	void ToggleZenMode();

	UERHallHUD* GetHallWidget() const { return HallWidget; }

	/** 打开人员管理面板 (WBP 由 Project Settings -> ER UI 指认) */
	UFUNCTION(BlueprintCallable, Category = "Hall|Personnel")
	void OpenPersonnelPanel();

	/** 关闭人员管理面板 (播完退场动画后由面板广播真正关闭) */
	UFUNCTION(BlueprintCallable, Category = "Hall|Personnel")
	void ClosePersonnelPanel();

	UFUNCTION(BlueprintPure, Category = "Hall|Personnel")
	bool IsPersonnelPanelOpen() const;

	UFUNCTION(BlueprintPure, Category = "Hall|Personnel")
	UERPersonnelPanel* GetPersonnelPanel() const { return PersonnelPanel; }

	/** 打开虹膜基金会银河委托/兵团整备终端 (InitialTab: 0=银河委托, 1=兵团整备);
	 *  bSettingsOnlyMode 仅供标题菜单「设置」使用, 会隐藏游戏流程页签防止绕过控制台。 */
	UFUNCTION(BlueprintCallable, Category = "Hall|Galactic")
	void OpenGalacticPanel(int32 InitialTab = 0, bool bSettingsOnlyMode = false);

	UFUNCTION(BlueprintCallable, Category = "Hall|Galactic")
	void CloseGalacticPanel();

	UFUNCTION(BlueprintPure, Category = "Hall|Galactic")
	bool IsGalacticPanelOpen() const;

	/** 打开科技考古无文字卡牌校验台 (大厅第一人称按 L 呼出) */
	UFUNCTION(BlueprintCallable, Category = "Hall|RelicDeck")
	void OpenRelicDeckPanel();

	/** 以 3D 桌台叠加模式打开校验台 (走近 3D 棋盘按 E 入座时由 HallPlayerController 调用) */
	UFUNCTION(BlueprintCallable, Category = "Hall|RelicDeck")
	void OpenRelicDeckPanelFor3DBoard(ARelicGoBoardActor* Board);

	UFUNCTION(BlueprintCallable, Category = "Hall|RelicDeck")
	void CloseRelicDeckPanel();

	UFUNCTION(BlueprintPure, Category = "Hall|RelicDeck")
	bool IsRelicDeckPanelOpen() const;

	bool IsPointerOverRelicDeckHUD() const;

	/** 打开无天穹出击接驳电影画幅面板 (走近占位体按 E) */
	UFUNCTION(BlueprintCallable, Category = "Hall|Sanctum")
	void OpenSanctumDispatchPanel(ASanctumDispatchActor* SourceActor = nullptr);

	UFUNCTION(BlueprintCallable, Category = "Hall|Sanctum")
	void CloseSanctumDispatchPanel();

	UFUNCTION(BlueprintPure, Category = "Hall|Sanctum")
	bool IsSanctumDispatchPanelOpen() const;

	UFUNCTION(BlueprintPure, Category = "Hall|Sanctum")
	USanctumDispatchPanel* GetSanctumDispatchPanel() const { return SanctumDispatchPanel; }

	/** 打开角色选择电影画幅面板 (走近角色台按 F) */
	void OpenCharacterSelectPanel(ASanctumCharacterSelectActor* SourceActor = nullptr);
	void CloseCharacterSelectPanel();
	bool IsCharacterSelectPanelOpen() const;
	USanctumCharacterSelectPanel* GetCharacterSelectPanel() const { return CharacterSelectPanel; }

private:
	UFUNCTION()
	void HandlePersonnelPanelClosed();

	UFUNCTION()
	void HandleGalacticPanelClosed();

	UFUNCTION()
	void HandleRelicDeckPanelClosed();

	UFUNCTION()
	void HandleSanctumDispatchClosed();

	UFUNCTION()
	void HandleSanctumDispatchConfirmed();

	UFUNCTION()
	void HandleCharacterSelectClosed();

	UFUNCTION()
	void HandleCharacterSelectConfirmed();

	/** 面板打开时强制释放光标; 关闭时恢复到打开前的输入状态 */
	void ApplyPanelInputMode(bool bPanelOpen);

	/** 把标题菜单的战役/存档动作注入通用前端控件（旧大厅流程）。 */
	void BindHallWidgetFrontEnd(APlayerController* PC);
	void HandleCampaignUpdated();
	FDelegateHandle CampaignUpdatedHandle;

	UPROPERTY(Transient)
	TObjectPtr<UERHallHUD> HallWidget;

	UPROPERTY(Transient)
	TObjectPtr<UERPersonnelPanel> PersonnelPanel;

	UPROPERTY(Transient)
	TObjectPtr<UERGalaCommandPanel> GalacticPanel;

	UPROPERTY(Transient)
	TObjectPtr<UERRelicDeckPanel> RelicDeckPanel;

	UPROPERTY(Transient)
	TObjectPtr<USanctumDispatchPanel> SanctumDispatchPanel;

	UPROPERTY(Transient)
	TObjectPtr<USanctumCharacterSelectPanel> CharacterSelectPanel;

	/** 打开面板前的光标状态 (关闭时精确还原) */
	bool bCursorWasVisibleBeforePanel = true;
	bool bRelicDeckWas3DMode = false;
};
