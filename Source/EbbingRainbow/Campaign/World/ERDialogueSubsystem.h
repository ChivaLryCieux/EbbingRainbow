#pragma once

#include "CoreMinimal.h"
#include "Campaign/Catalogs/ERDialogueCatalog.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ERDialogueSubsystem.generated.h"

class AERLayerGameModeBase;
class AERNPCActor;
class APlayerController;

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnERDialogueEvent, FName /*DialogueId*/, AERNPCActor* /*NPC*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnERDialogueAction, FName /*ActionTag*/, AERNPCActor* /*NPC*/);

/** 对话面板与选项按钮矩形（HUD 绘制与鼠标命中测试共用单一真相源）。 */
struct EBBINGRAINBOW_API FERDialogueRect
{
	float Left = 0.f;
	float Top = 0.f;
	float Width = 0.f;
	float Height = 0.f;

	float CenterX() const { return Left + Width * 0.5f; }
	float CenterY() const { return Top + Height * 0.5f; }

	bool Contains(float X, float Y) const
	{
		return X >= Left && X <= Left + Width && Y >= Top && Y <= Top + Height;
	}
};

/**
 * 跨关公共 NPC 对话子系统（UGameInstanceSubsystem）：
 * - 管理对话模态开关、当前 NPC/节点/选项、悬停态与输入锁定交接
 * - 统一管理靠近 [F] 交互查找与被动触发（支持“需迈出一步”与“单次/可重复”策略）
 * - 使用 NPC 父级局部坐标系判定玩家位移，保证轨道公转关卡下零误触
 */
UCLASS()
class EBBINGRAINBOW_API UERDialogueSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UERDialogueSubsystem* Get(const UObject* WorldContextObject);

	// ---- 布局与命中（单一真相源） ----
	static FERDialogueRect GetPanelRect(float ViewW, float ViewH);
	static FERDialogueRect GetOptionRect(int32 OptionIndex, int32 OptionCount, float ViewW, float ViewH);
	static int32 HitTestOption(float MouseX, float MouseY, int32 OptionCount, float ViewW, float ViewH);

	// ---- 查询与触发 ----
	AERNPCActor* FindNearestInteractableNPC(const AERLayerGameModeBase& GM, const APawn* Pawn) const;
	bool NearNPC(const AERLayerGameModeBase& GM, const APawn* Pawn) const { return FindNearestInteractableNPC(GM, Pawn) != nullptr; }

	bool TryStartDialogueWithNearest(AERLayerGameModeBase& GM, APlayerController* PC);
	bool StartDialogue(AERNPCActor* NPC, FName DialogueId, AERLayerGameModeBase& GM, APlayerController* PC, bool bFromPassive = false);
	bool SelectOption(int32 OptionIndex, AERLayerGameModeBase& GM, APlayerController* PC);
	void CloseDialogue(AERLayerGameModeBase& GM, APlayerController* PC);
	void ResetDialogueState();

	// ---- 被动触发驱动（由 GameMode::Tick 在 IsCombatActive 时调用） ----
	void TickPassiveTriggers(AERLayerGameModeBase& GM, APlayerController* PC, float DeltaSeconds);
	void TickDialogueReveal(float DeltaSeconds);

	void ResetPassiveTriggers();
	bool HasPassiveTriggered(FName NpcId) const;
	void MarkPassiveTriggered(FName NpcId);
	TArray<FName> GetTriggeredPassiveNpcIds() const { return TriggeredPassiveNpcIds.Array(); }
	void RestorePassiveTriggers(const TArray<FName>& SavedIds);

	// ---- 状态查询 ----
	bool IsDialogueOpen() const { return bDialogueOpen; }
	bool WasClosedThisFrame() const;
	AERNPCActor* GetActiveNPC() const { return ActiveNPC.Get(); }
	FName GetActiveDialogueId() const { return ActiveDialogueId; }
	FName GetActiveNodeId() const { return ActiveNode.NodeId; }
	const FERDialogueNodeRow& GetActiveNode() const { return ActiveNode; }
	const TArray<FERDialogueOption>& GetActiveOptions() const { return ActiveOptions; }
	int32 GetHoveredOption() const { return HoveredOption; }
	void SetHoveredOption(int32 Index) { HoveredOption = Index; }
	float GetOpenElapsed() const { return OpenElapsed; }

	FOnERDialogueEvent OnDialogueStarted;
	FOnERDialogueEvent OnDialogueEnded;
	FOnERDialogueAction OnDialogueAction;

private:
	struct FPassiveMoveAnchor
	{
		TWeakObjectPtr<const APawn> Pawn;
		FVector StartLocalPos = FVector::ZeroVector;
		bool bHasMoved = false;
		bool bPlayerInsideRange = false;
	};

	bool ShowNode(const FERDialogueNodeRow& Row);

	UPROPERTY(Transient)
	TWeakObjectPtr<AERNPCActor> ActiveNPC;

	FName ActiveDialogueId = NAME_None;
	FERDialogueNodeRow ActiveNode;
	TArray<FERDialogueOption> ActiveOptions;

	TSet<FName> TriggeredPassiveNpcIds;
	TMap<FName, FPassiveMoveAnchor> PassiveAnchors;

	int32 HoveredOption = INDEX_NONE;
	float OpenElapsed = 0.f;
	bool bDialogueOpen = false;
	uint64 LastClosedFrame = 0;
	bool bHasClosedFrame = false;
};
