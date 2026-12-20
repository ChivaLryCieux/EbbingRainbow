#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "ERLayerHUD.generated.h"

class AERLayerGameModeBase;
class UERRunSubsystem;
class UFont;
struct FSlateFontInfo;

/**
 * 三层主线统一 HUD 底座：
 * 负责绘制一致的血条、已获遗物栏、弹匣/换弹进度、命中反馈、受击泛红、
 * 无人机血条、藏品物理立方体标识、[ F ] 交互键帽、藏品三选一卡片与结算页面；
 * 各层通过覆写虚钩子叠加本层专属态势 HUD。
 */
UCLASS(Abstract)
class EBBINGRAINBOW_API AERLayerHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

protected:
	virtual bool ShouldDrawLayerHUD(const AERLayerGameModeBase* GM) const { return true; }
	virtual bool ShouldShowEnemyHealthBar(const AERLayerGameModeBase* GM, const class IERCombatEnemy* Enemy) const;
	virtual void DrawLayerPlayingHUD(AERLayerGameModeBase* GM, float W, float H, float S) {}
	virtual void DrawLayerInteractPrompt(AERLayerGameModeBase* GM, float W, float H, float S) {}
	virtual void DrawLayerMapOverlay(AERLayerGameModeBase* GM, float W, float H, float S) {}
	virtual void DrawLayerEndingExtra(AERLayerGameModeBase* GM, float W, float H, float S) {}
	virtual void DrawCrosshair(AERLayerGameModeBase* GM, float CX, float CY, float S);
	virtual void DrawLayerNotice(AERLayerGameModeBase* GM, float W, float H, float S);
	virtual FString GetVictoryTitle(const AERLayerGameModeBase* GM) const { return TEXT("终门已开"); }
	virtual FString GetVictorySubtitle(const AERLayerGameModeBase* GM) const { return TEXT("正在前往下一层"); }

	// Shared Canvas drawing primitives
	FLinearColor ShadowOf(FLinearColor C, float Mult = 0.86f) const;
	FSlateFontInfo MakeScaledFont(float Size, float S) const;
	FVector2D MeasureTextSize(const FString& Text, const FSlateFontInfo& FontInfo) const;
	void DrawResonantText(const FString& Text, float U, float V, float Size, float S, FLinearColor Color,
		bool bCentered = false, bool bShadow = true);
	void DrawShadowRect(float RX, float RY, float RW, float RH, float S, FLinearColor Color, bool bShadow = true);
	void DrawShadowLine(float X1, float Y1, float X2, float Y2, float S, FLinearColor Color, float Thick, bool bShadow = true);
	void DrawBoxOutline(float BX, float BY, float BW, float BH, float S, FLinearColor Color, float Thick, bool bShadow = true);
	void DrawDiamond(float CX, float CY, float R, float S, FLinearColor Color, float Thick, bool bFilled, bool bShadow = true);
	void DrawCrossIcon(float CX, float CY, float R, float S, FLinearColor Color, float Thick, bool bShadow = true);
	void DrawBarsIcon(float CX, float CY, float R, float S, FLinearColor Color, float Thick, bool bShadow = true);
	void DrawGateIcon(float CX, float CY, float R, float S, FLinearColor Color, bool bUnlocked, bool bShadow = true);
	void DrawKeycapPrompt(float CX, float CY, float S, const TCHAR* KeyLabel, float& OutSymbolX);

private:
	void DrawCommonCombatHUD(AERLayerGameModeBase* GM, const UERRunSubsystem* RunSub, float W, float H, float S);
	/** 世界空间敌人血条：受击显隐 + 纯白填充/黑框 + 逐列地形遮挡裁切。 */
	void DrawEnemyHealthBar(const AERLayerGameModeBase* GM, const AActor* EnemyActor, const class IERCombatEnemy* Enemy, float W, float H, float S);
	void DrawRewardModal(AERLayerGameModeBase* GM, float W, float H, float S);
	void DrawEndingOverlay(AERLayerGameModeBase* GM, float W, float H, float S, bool bWon);

	UPROPERTY()
	TObjectPtr<UFont> Typeface;
};
