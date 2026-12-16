#pragma once

#include "CoreMinimal.h"
#include "Campaign/ERLayerHUD.h"
#include "OrbitalHUD.generated.h"

/**
 * 第三层（轨道失重区）HUD：
 * 继承共通战斗底座 AERLayerHUD（血条、遗物栏、弹匣、掉落藏品交互与三选一），
 * 叠加图形化 6DOF 飞行遥测、重力场状态指示、速度矢量标、路标与信标刻度。
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalHUD : public AERLayerHUD
{
	GENERATED_BODY()

protected:
	virtual bool ShouldDrawLayerHUD(const AERLayerGameModeBase* GM) const override;
	virtual void DrawCrosshair(AERLayerGameModeBase* GM, float CX, float CY, float S) override;
	virtual void DrawLayerPlayingHUD(AERLayerGameModeBase* GM, float W, float H, float S) override;
	virtual FString GetVictoryTitle(const AERLayerGameModeBase* GM) const override { return TEXT("三层通关"); }
	virtual FString GetVictorySubtitle(const AERLayerGameModeBase* GM) const override { return TEXT("正在返回大厅"); }
};
