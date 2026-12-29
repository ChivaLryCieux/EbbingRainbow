#pragma once

#include "CoreMinimal.h"
#include "Campaign/Host/ERLayerHUD.h"
#include "NatureHUD.generated.h"

/**
 * 第二层（异星山谷）HUD：
 * 继承共通战斗底座 AERLayerHUD，仅叠加山谷天候与击杀数、
 * 传送门顶部罗盘标、接近传送门 [ F ] 提示与 Tab 态势雷达。
 */
UCLASS()
class EBBINGRAINBOW_API ANatureHUD : public AERLayerHUD
{
	GENERATED_BODY()

protected:
	virtual bool ShouldDrawLayerHUD(const AERLayerGameModeBase* GM) const override;
	virtual void DrawLayerPlayingHUD(AERLayerGameModeBase* GM, float W, float H, float S) override;
	virtual void DrawLayerInteractPrompt(AERLayerGameModeBase* GM, float W, float H, float S) override;
	virtual void DrawLayerMapOverlay(AERLayerGameModeBase* GM, float W, float H, float S) override;
};
