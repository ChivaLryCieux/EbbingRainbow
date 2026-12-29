#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ERInventorySubsystem.generated.h"

class AERItemPickup;
class AERLayerGameModeBase;
class APlayerController;

/** 单个固定背包格子（同一类物品单格堆叠上限 999） */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FERInventorySlot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Inventory")
	FName ItemId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Inventory")
	int32 Count = 0;

	bool IsEmpty() const { return ItemId.IsNone() || Count <= 0; }
	void Clear() { ItemId = NAME_None; Count = 0; }
};

/** 自动拾取反馈条目（纯图标 + "+N"，不含长句文字） */
struct EBBINGRAINBOW_API FERPickupFeedEntry
{
	FName ItemId = NAME_None;
	int32 TotalDelta = 0;
	float Age = 0.f;
	float Duration = 2.6f;
};

/** 背包右键菜单操作枚举 */
enum class EERInventoryMenuAction : uint8
{
	Use,
	Split,
	Drop
};

/** 背包面板矩形（HUD 绘制与鼠标命中测试共用单一真相源） */
struct EBBINGRAINBOW_API FERInventoryRect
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

DECLARE_MULTICAST_DELEGATE(FOnERInventoryChanged);

/**
 * 类似《泰拉瑞亚》的跨关固定格数背包子系统（UGameInstanceSubsystem）：
 * - 固定 50 格（10 × 5）
 * - 同类物品单格堆叠上限 999
 * - 按 B 开关背包模态（Esc 亦可关闭）
 * - 左键拿起/放下/合并/交换，右键对半拆分/单件放入，点击面板外丢弃到世界
 * - 提供整理按钮（合并未满堆叠并按 SortOrder 紧凑排序）
 */
UCLASS()
class EBBINGRAINBOW_API UERInventorySubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static constexpr int32 Columns = 10;
	static constexpr int32 Rows = 5;
	static constexpr int32 SlotCount = Columns * Rows; // 50
	static constexpr int32 DefaultMaxStack = 999;

	static UERInventorySubsystem* Get(const UObject* WorldContextObject);

	// ---- 布局与命中（单一真相源） ----
	static FERInventoryRect GetPanelRect(float ViewW, float ViewH);
	static FERInventoryRect GetSlotRect(int32 SlotIndex, float ViewW, float ViewH);
	static FERInventoryRect GetSortButtonRect(float ViewW, float ViewH);
	static FERInventoryRect GetCloseButtonRect(float ViewW, float ViewH);
	static int32 HitTestSlot(float MouseX, float MouseY, float ViewW, float ViewH);
	static bool IsInsidePanel(float MouseX, float MouseY, float ViewW, float ViewH);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	// ---- 物品存取 ----
	UFUNCTION(BlueprintPure, Category = "Inventory")
	int32 GetSlotCount() const { return SlotCount; }

	UFUNCTION(BlueprintPure, Category = "Inventory")
	int32 GetMaxStackForItem(FName ItemId) const;

	UFUNCTION(BlueprintPure, Category = "Inventory")
	int32 GetOccupiedSlotCount() const;

	UFUNCTION(BlueprintPure, Category = "Inventory")
	int32 GetItemCount(FName ItemId) const;

	UFUNCTION(BlueprintPure, Category = "Inventory")
	bool CanAcceptAny(FName ItemId, int32 Quantity = 1) const;

	UFUNCTION(BlueprintPure, Category = "Inventory")
	const TArray<FERInventorySlot>& GetSlots() const { return Slots; }

	UFUNCTION(BlueprintPure, Category = "Inventory")
	const FERInventorySlot& GetCursorStack() const { return CursorStack; }

	/** 尝试把 Quantity 个 ItemId 存入背包；返回实际存入数量，OutRemaining 为未装下余量。 */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	int32 AddItem(FName ItemId, int32 Quantity, int32& OutRemaining);

	/** 从背包移除最多 Quantity 个 ItemId；返回实际移除数量。 */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	int32 RemoveItem(FName ItemId, int32 Quantity);

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	int32 RemoveFromSlot(int32 SlotIndex, int32 Quantity);

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void ClearInventory();

	/** 从存档按原槽位恢复 50 格布局（保留顶部 1-0 快捷栏位置）。 */
	void RestoreSlots(const TArray<FERInventorySlot>& SavedSlots);

	/** 将所有未满堆叠合并并按目录 SortOrder 紧凑排序。 */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void QuickSortInventory();

	// ---- 格子与光标交互（泰拉瑞亚式 + 右键操作菜单） ----
	bool HandleSlotLeftClick(int32 SlotIndex);
	bool HandleSlotRightClick(int32 SlotIndex);
	bool DropCursorItem(AERLayerGameModeBase& GM, APlayerController* PC);
	bool DropSlotItem(int32 SlotIndex, AERLayerGameModeBase& GM, APlayerController* PC);

	/** 检查物品当前是否可执行「使用」（如铀电池在生命上限达到 400 后不可继续使用）。 */
	UFUNCTION(BlueprintPure, Category = "Inventory")
	bool CanUseItem(FName ItemId) const;

	/** 消耗指定格子 1 个可使用物品并应用效果（铀电池：生命上限 +20，最高加到 400）。 */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool UseItemFromSlot(int32 SlotIndex);

	// ---- 右键上下文菜单 ----
	void OpenContextMenu(int32 SlotIndex, float MouseX, float MouseY);
	void CloseContextMenu();
	bool IsContextMenuOpen() const { return ContextMenuSlot != INDEX_NONE; }
	int32 GetContextMenuSlot() const { return ContextMenuSlot; }
	void SetContextMenuHovered(int32 OptionIndex) { ContextMenuHovered = OptionIndex; }
	int32 GetContextMenuHovered() const { return ContextMenuHovered; }
	void GetContextMenuActions(int32 SlotIndex, TArray<EERInventoryMenuAction>& OutActions) const;
	FERInventoryRect GetContextMenuRect(float ViewW, float ViewH) const;
	FERInventoryRect GetContextMenuOptionRect(int32 OptionIndex, float ViewW, float ViewH) const;
	int32 HitTestContextMenu(float MouseX, float MouseY, float ViewW, float ViewH) const;
	bool ExecuteContextMenuAction(int32 OptionIndex, AERLayerGameModeBase& GM, APlayerController* PC);

	// ---- 世界拾取物生成 ----
	UFUNCTION(BlueprintCallable, Category = "Inventory", meta = (WorldContext = "WorldContextObject"))
	static AERItemPickup* SpawnItemPickup(
		UObject* WorldContextObject,
		FName ItemId,
		int32 Count,
		const FVector& Location,
		const FVector& LaunchVelocity = FVector::ZeroVector,
		float PickupDelay = 0.f);

	// ---- 背包模态状态 ----
	UFUNCTION(BlueprintPure, Category = "Inventory")
	bool IsInventoryOpen() const { return bInventoryOpen; }

	bool WasClosedThisFrame() const;
	void OpenInventory(AERLayerGameModeBase& GM, APlayerController* PC);
	void CloseInventory(AERLayerGameModeBase& GM, APlayerController* PC);
	void ToggleInventory(AERLayerGameModeBase& GM, APlayerController* PC);
	void ResetModalState();

	void SetHoveredSlot(int32 SlotIndex) { HoveredSlot = SlotIndex; }
	int32 GetHoveredSlot() const { return HoveredSlot; }
	void SetSortHovered(bool bHovered) { bSortHovered = bHovered; }
	bool IsSortHovered() const { return bSortHovered; }
	void SetCloseHovered(bool bHovered) { bCloseHovered = bHovered; }
	bool IsCloseHovered() const { return bCloseHovered; }

	// ---- 自动拾取轻量反馈（仅图标 + "+N"） ----
	void TickPickupFeed(float DeltaSeconds);
	const TArray<FERPickupFeedEntry>& GetPickupFeed() const { return PickupFeed; }

	FOnERInventoryChanged OnInventoryChanged;

private:
	int32 AddItemInternal(FName ItemId, int32 Quantity, int32& OutRemaining, bool bEmitFeed);
	void ReturnCursorStackToInventory(AERLayerGameModeBase* GM, APlayerController* PC);
	void PushPickupFeed(FName ItemId, int32 AddedCount);
	void EnsureSlotArraySize();

	UPROPERTY(Transient)
	TArray<FERInventorySlot> Slots;

	UPROPERTY(Transient)
	FERInventorySlot CursorStack;

	int32 CursorOriginSlot = INDEX_NONE;
	int32 HoveredSlot = INDEX_NONE;
	int32 ContextMenuSlot = INDEX_NONE;
	int32 ContextMenuHovered = INDEX_NONE;
	FVector2D ContextMenuAnchor = FVector2D::ZeroVector;
	bool bSortHovered = false;
	bool bCloseHovered = false;
	bool bInventoryOpen = false;
	uint64 LastClosedFrame = 0;
	bool bHasClosedFrame = false;

	TArray<FERPickupFeedEntry> PickupFeed;
};
