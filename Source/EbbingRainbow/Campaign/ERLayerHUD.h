#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "UI/Visor/ERVisor.h"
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
	void DrawResonantTextAligned(const FString& Text, float U, float V, float Size, float S, FLinearColor Color,
		EERVisorAlign Align, bool bShadow = true);
	void DrawShadowRect(float RX, float RY, float RW, float RH, float S, FLinearColor Color, bool bShadow = true);
	void DrawShadowLine(float X1, float Y1, float X2, float Y2, float S, FLinearColor Color, float Thick, bool bShadow = true);
	void DrawBoxOutline(float BX, float BY, float BW, float BH, float S, FLinearColor Color, float Thick, bool bShadow = true);
	void DrawDiamond(float CX, float CY, float R, float S, FLinearColor Color, float Thick, bool bFilled, bool bShadow = true);
	void DrawCrossIcon(float CX, float CY, float R, float S, FLinearColor Color, float Thick, bool bShadow = true);
	void DrawBarsIcon(float CX, float CY, float R, float S, FLinearColor Color, float Thick, bool bShadow = true);
	void DrawGateIcon(float CX, float CY, float R, float S, FLinearColor Color, bool bUnlocked, bool bShadow = true);
	void DrawItemIcon(const FString& IconKind, float CX, float CY, float R, float S, FLinearColor Color, bool bShadow = false);
	void DrawGridIcon(float CX, float CY, float R, float S, FLinearColor Color, bool bShadow = false);
	void DrawKeycapPrompt(float CX, float CY, float S, const TCHAR* KeyLabel, float& OutSymbolX);

	// ---- 曲面面罩 (visor) ----
	/** 面罩弯曲强度：0 = 平面 HUD（恒等），各层按需覆写 */
	virtual float GetVisorStrength() const { return 0.f; }
	/** 屏幕 HUD chrome 整体元素缩放倍率（各层按需覆写，默认 1.0） */
	virtual float GetChromeScale() const { return 1.f; }
	/** 底部 [F] 交互键帽中心 Y（轨道层会避开底部 6DOF 仪表盘） */
	virtual float GetInteractPromptY(float H, float S) const { return H - 96.f * S; }
	/** 是否使用纯白/灰单色 HUD（仅保留星系图主角等必要识别色） */
	virtual bool IsMonochromeHUD() const { return false; }
	/** 本帧面罩映射（DrawHUD 中按 GetVisorStrength 初始化） */
	ERVisor::FView Visor;
	/** 世界空间标记绘制期间置 true：跳过面罩映射，保持与真实世界位置对齐 */
	bool bVisorBypass = false;
	bool IsVisorActive() const { return Visor.IsActive() && !bVisorBypass; }
	FERVisorPainter MakeVisorPainter() const { return FERVisorPainter(Canvas, Visor, !bVisorBypass, &VisorBatch); }
	void FlushVisorBatch() const { VisorBatch.Flush(Canvas); }
	/** RAII：世界空间标记区间内关闭面罩映射 */
	struct FVisorBypassScope
	{
		AERLayerHUD* HUD;
		explicit FVisorBypassScope(AERLayerHUD* InHUD) : HUD(InHUD) { if (HUD) { HUD->bVisorBypass = true; } }
		~FVisorBypassScope() { if (HUD) { HUD->bVisorBypass = false; } }
		FVisorBypassScope(const FVisorBypassScope&) = delete;
		FVisorBypassScope& operator=(const FVisorBypassScope&) = delete;
	};
	/** 屏幕 chrome 用的矩形：走面罩映射（世界标记请直接用 DrawRect） */
	void DrawVisorRect(FLinearColor Color, float RX, float RY, float RW, float RH, bool bShadow = false);
	/** 帧级合批器（可被 const 辅助函数追加并在切纹理/文本前刷新） */
	mutable ERVisor::FBatch VisorBatch;

private:
	struct FEnemyBarVisCache
	{
		uint32 VisMask = 0;
		double NextTraceTime = 0.0;
	};

	void DrawCommonCombatHUD(AERLayerGameModeBase* GM, const UERRunSubsystem* RunSub, float W, float H, float S);
	/** 世界空间敌人血条：受击显隐 + 纯白填充/黑框 + 逐列地形遮挡裁切。 */
	void DrawEnemyHealthBar(const AERLayerGameModeBase* GM, const AActor* EnemyActor, const class IERCombatEnemy* Enemy, float W, float H, float S);
	void DrawRewardModal(AERLayerGameModeBase* GM, float W, float H, float S);
	void DrawWeaponStationModal(AERLayerGameModeBase* GM, float W, float H, float S);
	void DrawInventoryModal(AERLayerGameModeBase* GM, float W, float H, float S);
	void DrawDialogueModal(AERLayerGameModeBase* GM, float W, float H, float S);
	void DrawEndingOverlay(AERLayerGameModeBase* GM, float W, float H, float S, bool bWon);

	TMap<TWeakObjectPtr<const AActor>, FEnemyBarVisCache> EnemyBarVisCache;
	TArray<AActor*> ScratchCombatEnemies;
	TArray<FVector2D> ScratchIconPts;
	TArray<FName> ScratchUnlockedWeapons;
	FName CachedDialogueNodeId = NAME_None;
	FString CachedDialogueText;
	float CachedDialogueWrapW = -1.f;
	float CachedDialogueFontS = -1.f;
	TArray<FString> CachedDialogueLines;
};
