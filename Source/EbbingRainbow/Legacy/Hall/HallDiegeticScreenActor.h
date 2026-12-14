// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HallDiegeticScreenActor.generated.h"

class AHallPlayerController;
class UCameraComponent;
class UMaterialInterface;
class URectLightComponent;
class USceneComponent;
class UStaticMeshComponent;
class UERStockMarketPanel;
class UUserWidget;
class UWidgetComponent;

/**
 * 大厅纯 3D 场景化股价终端 Actor (《恶魔轮盘》式实体机台):
 *  - 粗野主义深色金属凹槽外壳 + 可选落地立柱底座 (bShowStand) + 自发光世界空间 WidgetComponent;
 *  - 漫游态每秒随行情更新重绘一次, 同时通过 RectLight 向湿润地面投射动态屏光;
 *  - 走近按 E 后平滑推镜至正对屏幕的 FocusCamera, 由玩家控制器用 WidgetInteractionComponent 鼠标直点 K 线与排行。
 */
UCLASS(Blueprintable, ClassGroup = "EbbingRainbow|Hall")
class EBBINGRAINBOW_API AHallDiegeticScreenActor : public AActor
{
	GENERATED_BODY()

public:
	AHallDiegeticScreenActor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 视点是否满足交互距离与朝向要求; OutDistanceSq 供多交互物竞争 */
	bool IsInteractionCandidate(const FVector& ViewLocation, const FVector& ViewForward, float& OutDistanceSq) const;

	/** 切换聚焦交互态 (开启实时重绘以保证十字光标与悬停 60fps 丝滑) */
	void SetFocused(bool bInFocused, AHallPlayerController* InController);

	bool IsFocused() const { return bFocused; }
	FText GetInteractionPrompt() const { return InteractionPrompt; }
	UERStockMarketPanel* GetStockPanel() const { return StockPanel; }
	UUserWidget* GetHostedPanel() const { return HostedPanel; }
	AHallPlayerController* GetFocusedController() const { return FocusedController.Get(); }

	/**
	 * Esc / 返回键统一入口: 面板内部还有可回退层级 (如股市公司详情) 时先回退并返回 true,
	 * 否则返回 false 由玩家控制器退出推镜。
	 */
	bool TryHandleBackAction();

	UWidgetComponent* GetScreenWidgetComponent() const { return ScreenWidgetComp; }

	/** 屏幕物理宽度 (cm), 高度按 DrawSize 自动 16:9 推导 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Screen", meta = (ClampMin = "80.0", Units = "cm"))
	float ScreenWidthCm = 200.0f;

	/** 屏幕中心离地高度 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Screen", meta = (ClampMin = "60.0", Units = "cm"))
	float ScreenCenterHeightCm = 142.0f;

	/** 3D 渲染目标像素尺寸 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Screen")
	FIntPoint DrawSize = FIntPoint(1600, 900);

	/** true = 落地粗野主义立柱机台; false = 挂墙屏幕 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Screen")
	bool bShowStand = true;

	/** 推镜后屏幕在视口中的占比 (留出四周金属边框与背景景深) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Screen", meta = (ClampMin = "0.5", ClampMax = "0.98"))
	float FocusFillRatio = 0.84f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Screen", meta = (ClampMin = "35.0", ClampMax = "80.0"))
	float FocusCameraFOV = 54.0f;

	/** 屏幕亮度乘数 (抑制强自发光过曝) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Screen", meta = (ClampMin = "0.2", ClampMax = "2.0"))
	float ScreenTintBrightness = 0.86f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Screen")
	bool bEnableMoodLight = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Screen", meta = (ClampMin = "0.0"))
	float MoodLightIntensity = 12.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Interaction", meta = (ClampMin = "60.0", Units = "cm"))
	float InteractionRadius = 340.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Interaction", meta = (ClampMin = "-1.0", ClampMax = "1.0"))
	float MinViewDot = 0.20f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Interaction", meta = (ClampMin = "0.0", Units = "cm"))
	float CloseRangeOverride = 140.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hall|Interaction")
	FText InteractionPrompt = INVTEXT("E · 接入银河证券终端");

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> RootScene;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> HousingMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BezelTop;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BezelBottom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BezelLeft;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BezelRight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> StandPillar;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> StandBase;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UWidgetComponent> ScreenWidgetComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UCameraComponent> FocusCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<URectLightComponent> ScreenGlowLight;

private:
	void RebuildGeometry();
	void SetupFrameMesh(UStaticMeshComponent* MeshComp, UStaticMesh* CubeMesh, UMaterialInterface* FrameMat) const;
	void HandleMarketUpdated();
	void UpdateMoodLightColor();

	UFUNCTION()
	void HandleEmbeddedPanelClosed();

	UPROPERTY(Transient)
	TObjectPtr<UERStockMarketPanel> StockPanel;

	/** 当前托管的面板 (股市终端或虹膜终端) */
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> HostedPanel;

	TWeakObjectPtr<AHallPlayerController> FocusedController;
	FDelegateHandle MarketUpdateHandle;
	bool bFocused = false;

protected:
	/**
	 * 托管面板工厂: 默认创建股市面板; 子类 (如 AHallIrisTerminalActor) 可返回其它面板。
	 * 返回的控件必须已完成自身模式设置与打开。
	 */
	virtual UUserWidget* CreateHostedPanel(APlayerController* PC);
};
