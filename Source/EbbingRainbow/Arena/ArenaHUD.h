#pragma once

#include "CoreMinimal.h"
#include "Campaign/Host/ERLayerHUD.h"
#include "ArenaHUD.generated.h"

class AArenaGameMode;
class AQueenBoss;

/**
 * Arena HUD overlay on top of the shared visor/health/ammo HUD.
 * Adds the Queen's phase-segmented health bar, weak-point hit ticks, missile
 * landing reticles and a geometric jump cue for the low laser sweep.
 */
UCLASS()
class EBBINGRAINBOW_API AArenaHUD : public AERLayerHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

protected:
	virtual bool ShouldDrawLayerHUD(const AERLayerGameModeBase* GM) const override;
	virtual void DrawLayerPlayingHUD(AERLayerGameModeBase* GM, float W, float H, float S) override;
	virtual void DrawLayerInteractPrompt(AERLayerGameModeBase* GM, float W, float H, float S) override;
	virtual void DrawLayerEndingExtra(AERLayerGameModeBase* GM, float W, float H, float S) override;
	virtual void DrawCrosshair(AERLayerGameModeBase* GM, float CX, float CY, float S) override;
	virtual FString GetVictoryTitle(const AERLayerGameModeBase* GM) const override { return TEXT("女 王 已 击 溃"); }
	virtual FString GetVictorySubtitle(const AERLayerGameModeBase* GM) const override { return TEXT("R  重置试炼          H  大厅"); }

private:
	void DrawQueenBar(const AQueenBoss* Queen, float W, float H, float S);
	void DrawLaserJumpCue(const AQueenBoss* Queen, float W, float H, float S);
	void DrawMissileReticles(const AArenaGameMode* Arena, float W, float H, float S);
	void DrawDormantWaypoint(const AQueenBoss* Queen, float W, float H, float S);

	mutable float GhostBossRatio = 1.f;
	mutable float LastGhostTime = -1.f;
};
