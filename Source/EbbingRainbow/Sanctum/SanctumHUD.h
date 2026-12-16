#pragma once

#include "CoreMinimal.h"
#include "Campaign/ERLayerHUD.h"
#include "SanctumHUD.generated.h"

/**
 * 第一层（封闭圣殿）HUD：
 * 继承共通战斗底座 AERLayerHUD，仅叠加圣殿印记/压力刻度、试炼浮印血格、
 * 共鸣环撤离提示、3D 门标与 Tab 拓扑地图。
 */
UCLASS()
class EBBINGRAINBOW_API ASanctumHUD : public AERLayerHUD
{
	GENERATED_BODY()

protected:
	virtual bool ShouldDrawLayerHUD(const AERLayerGameModeBase* GM) const override;
	virtual bool ShouldShowDroneHealthBar(const AERLayerGameModeBase* GM, const class ASanctumDrone* Drone) const override;
	virtual void DrawCrosshair(AERLayerGameModeBase* GM, float CX, float CY, float S) override;
	virtual void DrawLayerPlayingHUD(AERLayerGameModeBase* GM, float W, float H, float S) override;
	virtual void DrawLayerInteractPrompt(AERLayerGameModeBase* GM, float W, float H, float S) override;
	virtual void DrawLayerMapOverlay(AERLayerGameModeBase* GM, float W, float H, float S) override;
	virtual void DrawLayerEndingExtra(AERLayerGameModeBase* GM, float W, float H, float S) override;
};
