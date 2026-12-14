// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LegionDeployScreen.generated.h"

class UBorder;
class UButton;
class UImage;
class UTextBlock;
class IConsoleVariable;

/**
 * 出击部署加载屏 —— 「虹膜神经接驳」。
 *
 * 视觉 = 纯墨底幕上纵向四要素 (《控制:共振》式巨细对比排版, 无底图卡片无装饰):
 *   1. 超大粗体星球名 (端点星 —— 当前为占位, 待委托/星区数据驱动)
 *   2. 虹膜 (IRIS) 白色徽标
 *   3. 小字连接文案「连接中……我们所做的一切都是有意义的，对吧？」
 *   4. 接驳完成后出现的幽灵按钮「接入虹膜」
 *
 * 两种模式:
 *  - 接驳模式 (Lvl_Legion 内, SetupInteractive):
 *      进入关卡后立即铺满全屏, 封锁指挥输入但世界正常流转 (草皮/流送得以继续,
 *      游戏不暂停 —— Landscape 草的生成由 ULandscapeSubsystem 驱动, 暂停即冻结)。
 *      期间开启 PrioritizeGrassCreation (相机距离近处优先 + 4 倍创建配额) 加速植被构筑,
 *      轮询「渲染资产流送清零 + 可见泡 (~80m) 内植被实例数连续稳定」判定接驳完成 ——
 *      全图植被几十万实例永远长不完, 但草种 EndCull 最远 70m, 泡外草皮进场后随移动增量流送即可,
 *      随后亮起「接入虹膜」按钮; 点击后战斗才真正开始 (GameMode 的 Elapsed/索敌/空降波次
 *      全部在 BeginBattle 之前冻结, 敌军不会趁加载白嫖机动)。
 *  - 过渡模式 (大厅出击点击后, SetupTransit):
 *      纯静态视觉 (无按钮无轮询), 在 OpenLevel 卡顿期间盖住画面, 与关卡内的接驳屏视觉连续。
 *  - 回收模式 (SetupRecycleTransit / SetupRecycleLoading):
 *      复用同一视觉与草皮就绪轮询, 但只等待附近草皮稳定; 就绪后显示「接入虹膜」,
 *      由玩家点击后才开始回收任务。
 *
 * 自动化截图链路 (-LegionShot/-SkyShot/-MapShot) 与 -NoDeployScreen 不创建本屏。
 */
UCLASS()
class EBBINGRAINBOW_API ULegionDeployScreen : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 军团战场接驳模式: 轮询就绪度, 就绪后亮起「接入虹膜」 */
	void SetupInteractive();

	/** 大厅过渡模式: 静态画面, 只作视觉衔接 */
	void SetupTransit();

	/** 大厅 -> 回收关卡的静态过渡屏: 复用同一视觉, 文案切换为回收协议 */
	void SetupRecycleTransit();

	/** 回收关卡加载模式: 等待附近草皮稳定后显示「接入虹膜」, 点击后开始任务 */
	void SetupRecycleLoading();

	/** 由 RecycleHUD 驱动, 避免 nullrhi/无 Slate Tick 时加载门控停住 */
	void TickRecycleLoading(float DeltaSeconds);

	/** 大厅 -> 无天穹箱庭的静态过渡屏 */
	void SetupSanctumTransit();

	/** 无天穹箱庭加载确认模式: 等待流送就绪后显示「进入圣殿」, 点击后交还控制 */
	void SetupSanctumLoading();

	/** 由 ASanctumGameMode 驱动加载确认屏的淡入、就绪轮询与淡出 */
	void TickSanctumLoading(float DeltaSeconds);

	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	void Build();
	void TakeOverTransitScreen();
	void PollReadiness();
	int32 CountGrassInstances(bool& bOutAnyLandscape) const;

	UFUNCTION()
	void HandleEnterClicked();
	void ApplyGrassBoost();
	void RestoreGrassBoost();
	void RevealEnterButton();
	void TickEnterButtonVisual();

	void TickDrivenLoading(float DeltaSeconds);

	enum class EDeployTheme : uint8
	{
		Legion,
		Recycle,
		Sanctum
	};

	bool bTransit = false;
	EDeployTheme Theme = EDeployTheme::Legion;
	bool bBuilt = false;
	bool bDismissing = false;
	bool bReady = false;
	bool bReadyApplied = false;
	bool bStreamDone = false;
	bool bTimeoutLogged = false;

	float LiveTime = 0.0f;
	float PollAccum = 0.0f;
	float FadeAlpha = 1.0f;
	float ReadyAutoEnterTimer = 0.0f;
	float TelemetryTimer = 0.0f;
	int32 LastGrassInstances = -1;
	int32 StablePolls = 0;
	int32 PeakWantingResources = 0;
	int32 LastGrassSeen = 0;

	/** 接驳屏最短驻留 (秒): 即使一切就绪也保留展示节奏, 避免一闪而过 */
	float MinDwellSeconds = 1.4f;
	/** 兜底超时 (秒): 流送/植被迟迟不定论时强制放行, 防止软锁 */
	float ForceReadySeconds = 20.0f;

	/** 「接入虹膜」亮起后的淡入进度 (0..1) */
	float EnterRevealAlpha = 0.0f;
	bool bEnterRevealed = false;
	bool bBtnHovered = false;
	bool bBtnPressed = false;

	UPROPERTY(Transient) TObjectPtr<UTextBlock> PlanetText;
	UPROPERTY(Transient) TObjectPtr<UImage> LogoImage;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> FlavorText;
	UPROPERTY(Transient) TObjectPtr<UButton> EnterButton;
	UPROPERTY(Transient) TObjectPtr<UBorder> EnterBorder;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> EnterText;

	IConsoleVariable* CVarMaxCreate = nullptr;
	int32 SavedMaxCreate = 0;
	bool bGrassBoosted = false;
	bool bGrassPrioritized = false;
};
