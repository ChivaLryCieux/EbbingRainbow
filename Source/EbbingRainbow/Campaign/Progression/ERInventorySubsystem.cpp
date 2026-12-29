#include "Campaign/Progression/ERInventorySubsystem.h"
#include "Audio/ERCombatAudio.h"
#include "Campaign/Catalogs/ERItemCatalog.h"
#include "Campaign/World/ERItemPickup.h"
#include "Campaign/Host/ERLayerGameModeBase.h"
#include "Campaign/Progression/ERRunSubsystem.h"
#include "Core/ERLog.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace
{
	struct FInventoryMetrics
	{
		float S = 1.f;
		float Cell = 72.f;
		float Gap = 8.f;
		float PadX = 24.f;
		float HeaderH = 54.f;
		float FooterH = 60.f;
		float PadBottom = 20.f;
		float GridW = 0.f;
		float GridH = 0.f;
		FERInventoryRect Panel;
		float GridLeft = 0.f;
		float GridTop = 0.f;
	};

	FInventoryMetrics ComputeMetrics(float ViewW, float ViewH)
	{
		FInventoryMetrics M;
		if (ViewW <= 0.f || ViewH <= 0.f)
		{
			return M;
		}
		M.S = FMath::Min(ViewW / 1520.f, ViewH / 870.f);
		M.Cell = 72.f * M.S;
		M.Gap = 8.f * M.S;
		M.PadX = 24.f * M.S;
		M.HeaderH = 54.f * M.S;
		M.FooterH = 60.f * M.S;
		M.PadBottom = 20.f * M.S;

		M.GridW = UERInventorySubsystem::Columns * M.Cell + (UERInventorySubsystem::Columns - 1) * M.Gap;
		M.GridH = UERInventorySubsystem::Rows * M.Cell + (UERInventorySubsystem::Rows - 1) * M.Gap;

		M.Panel.Width = M.GridW + M.PadX * 2.f;
		M.Panel.Height = M.HeaderH + M.GridH + M.FooterH + M.PadBottom;
		M.Panel.Left = (ViewW - M.Panel.Width) * 0.5f;
		M.Panel.Top = (ViewH - M.Panel.Height) * 0.5f;
		M.GridLeft = M.Panel.Left + M.PadX;
		M.GridTop = M.Panel.Top + M.HeaderH;
		return M;
	}

#if !UE_BUILD_SHIPPING
	FAutoConsoleCommandWithWorldAndArgs GCmdGiveItem(
		TEXT("ER.GiveItem"),
		TEXT("Add stackable item to inventory: ER.GiveItem <ItemId> [Count]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World || Args.IsEmpty())
			{
				UE_LOG(LogERWFC, Warning, TEXT("[Inventory] Usage: ER.GiveItem <ItemId> [Count]"));
				return;
			}
			UERInventorySubsystem* Inv = UERInventorySubsystem::Get(World);
			if (!Inv)
			{
				return;
			}
			const FName ItemId(*Args[0]);
			const int32 Count = Args.Num() >= 2 ? FMath::Max(1, FCString::Atoi(*Args[1])) : 1;
			int32 Remaining = 0;
			const int32 Added = Inv->AddItem(ItemId, Count, Remaining);
			UE_LOG(LogERWFC, Log, TEXT("[Inventory] GiveItem %s req=%d added=%d rem=%d"),
				*ItemId.ToString(), Count, Added, Remaining);
		}));

	FAutoConsoleCommandWithWorldAndArgs GCmdSpawnItem(
		TEXT("ER.SpawnItem"),
		TEXT("Spawn world pickup in front of player: ER.SpawnItem <ItemId> [Count]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World || Args.IsEmpty())
			{
				UE_LOG(LogERWFC, Warning, TEXT("[Inventory] Usage: ER.SpawnItem <ItemId> [Count]"));
				return;
			}
			APlayerController* PC = World->GetFirstPlayerController();
			APawn* Pawn = PC ? PC->GetPawn() : nullptr;
			if (!Pawn)
			{
				return;
			}
			const FName ItemId(*Args[0]);
			const int32 Count = Args.Num() >= 2 ? FMath::Max(1, FCString::Atoi(*Args[1])) : 1;
			const FVector Loc = Pawn->GetActorLocation() + Pawn->GetActorForwardVector() * 240.f + Pawn->GetActorUpVector() * 60.f;
			AERItemPickup* Pickup = UERInventorySubsystem::SpawnItemPickup(World, ItemId, Count, Loc, FVector::ZeroVector, 0.25f);
			UE_LOG(LogERWFC, Log, TEXT("[Inventory] SpawnItem %s count=%d ok=%d"),
				*ItemId.ToString(), Count, Pickup ? 1 : 0);
		}));

	FAutoConsoleCommandWithWorldAndArgs GCmdClearInv(
		TEXT("ER.ClearInventory"),
		TEXT("Clear all 50 inventory slots"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UERInventorySubsystem* Inv = UERInventorySubsystem::Get(World))
			{
				Inv->ClearInventory();
				UE_LOG(LogERWFC, Log, TEXT("[Inventory] Cleared"));
			}
		}));
#endif
}

UERInventorySubsystem* UERInventorySubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World)
	{
		return nullptr;
	}
	return World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UERInventorySubsystem>() : nullptr;
}

void UERInventorySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	EnsureSlotArraySize();
	CursorStack.Clear();
	CursorOriginSlot = INDEX_NONE;
	HoveredSlot = INDEX_NONE;
	ContextMenuSlot = INDEX_NONE;
	ContextMenuHovered = INDEX_NONE;
	bSortHovered = false;
	bCloseHovered = false;
	bInventoryOpen = false;
	bHasClosedFrame = false;
	PickupFeed.Reset();
}

void UERInventorySubsystem::EnsureSlotArraySize()
{
	if (Slots.Num() != SlotCount)
	{
		Slots.SetNum(SlotCount);
	}
}

FERInventoryRect UERInventorySubsystem::GetPanelRect(float ViewW, float ViewH)
{
	return ComputeMetrics(ViewW, ViewH).Panel;
}

FERInventoryRect UERInventorySubsystem::GetSlotRect(int32 SlotIndex, float ViewW, float ViewH)
{
	FERInventoryRect R;
	if (ViewW <= 0.f || ViewH <= 0.f || SlotIndex < 0 || SlotIndex >= SlotCount)
	{
		return R;
	}
	const FInventoryMetrics M = ComputeMetrics(ViewW, ViewH);
	const int32 Col = SlotIndex % Columns;
	const int32 Row = SlotIndex / Columns;
	R.Left = M.GridLeft + float(Col) * (M.Cell + M.Gap);
	R.Top = M.GridTop + float(Row) * (M.Cell + M.Gap);
	R.Width = M.Cell;
	R.Height = M.Cell;
	return R;
}

FERInventoryRect UERInventorySubsystem::GetCloseButtonRect(float ViewW, float ViewH)
{
	FERInventoryRect R;
	if (ViewW <= 0.f || ViewH <= 0.f)
	{
		return R;
	}
	const FInventoryMetrics M = ComputeMetrics(ViewW, ViewH);
	const float Sz = 28.f * M.S;
	R.Width = Sz;
	R.Height = Sz;
	R.Left = M.Panel.Left + M.Panel.Width - M.PadX - Sz;
	R.Top = M.Panel.Top + (M.HeaderH - Sz) * 0.5f;
	return R;
}

FERInventoryRect UERInventorySubsystem::GetSortButtonRect(float ViewW, float ViewH)
{
	FERInventoryRect R;
	if (ViewW <= 0.f || ViewH <= 0.f)
	{
		return R;
	}
	const FInventoryMetrics M = ComputeMetrics(ViewW, ViewH);
	const FERInventoryRect CloseRect = GetCloseButtonRect(ViewW, ViewH);
	const float Sz = 28.f * M.S;
	R.Width = Sz;
	R.Height = Sz;
	R.Left = CloseRect.Left - Sz - 10.f * M.S;
	R.Top = CloseRect.Top;
	return R;
}

int32 UERInventorySubsystem::HitTestSlot(float MouseX, float MouseY, float ViewW, float ViewH)
{
	if (ViewW <= 0.f || ViewH <= 0.f)
	{
		return INDEX_NONE;
	}
	const FInventoryMetrics M = ComputeMetrics(ViewW, ViewH);
	const float Step = M.Cell + M.Gap;
	if (Step <= KINDA_SMALL_NUMBER || MouseX < M.GridLeft || MouseY < M.GridTop)
	{
		return INDEX_NONE;
	}
	const int32 Col = FMath::FloorToInt((MouseX - M.GridLeft) / Step);
	const int32 Row = FMath::FloorToInt((MouseY - M.GridTop) / Step);
	if (Col < 0 || Col >= Columns || Row < 0 || Row >= Rows)
	{
		return INDEX_NONE;
	}
	const float LocalX = MouseX - (M.GridLeft + float(Col) * Step);
	const float LocalY = MouseY - (M.GridTop + float(Row) * Step);
	if (LocalX > M.Cell || LocalY > M.Cell)
	{
		return INDEX_NONE;
	}
	return Row * Columns + Col;
}

bool UERInventorySubsystem::IsInsidePanel(float MouseX, float MouseY, float ViewW, float ViewH)
{
	return GetPanelRect(ViewW, ViewH).Contains(MouseX, MouseY);
}

int32 UERInventorySubsystem::GetMaxStackForItem(FName ItemId) const
{
	if (const FERItemRow* Row = ER::Campaign::FERItemCatalog::Get().FindItem(ItemId))
	{
		return Row->GetClampedMaxStack();
	}
	return DefaultMaxStack;
}

int32 UERInventorySubsystem::GetOccupiedSlotCount() const
{
	int32 Count = 0;
	for (const FERInventorySlot& Slot : Slots)
	{
		if (!Slot.IsEmpty())
		{
			++Count;
		}
	}
	return Count;
}

int32 UERInventorySubsystem::GetItemCount(FName ItemId) const
{
	if (ItemId.IsNone())
	{
		return 0;
	}
	int32 Total = 0;
	for (const FERInventorySlot& Slot : Slots)
	{
		if (Slot.ItemId == ItemId && Slot.Count > 0)
		{
			Total += Slot.Count;
		}
	}
	if (CursorStack.ItemId == ItemId && CursorStack.Count > 0)
	{
		Total += CursorStack.Count;
	}
	return Total;
}

bool UERInventorySubsystem::CanAcceptAny(FName ItemId, int32 Quantity) const
{
	if (Quantity <= 0 || ItemId.IsNone())
	{
		return false;
	}
	if (!ER::Campaign::FERItemCatalog::Get().FindItem(ItemId))
	{
		return false;
	}
	const int32 MaxStack = GetMaxStackForItem(ItemId);
	for (const FERInventorySlot& Slot : Slots)
	{
		if (Slot.IsEmpty())
		{
			return true;
		}
		if (Slot.ItemId == ItemId && Slot.Count < MaxStack)
		{
			return true;
		}
	}
	return false;
}

int32 UERInventorySubsystem::AddItem(FName ItemId, int32 Quantity, int32& OutRemaining)
{
	return AddItemInternal(ItemId, Quantity, OutRemaining, true);
}

int32 UERInventorySubsystem::AddItemInternal(FName ItemId, int32 Quantity, int32& OutRemaining, bool bEmitFeed)
{
	EnsureSlotArraySize();
	OutRemaining = FMath::Max(0, Quantity);
	if (OutRemaining <= 0 || ItemId.IsNone())
	{
		return 0;
	}
	if (!ER::Campaign::FERItemCatalog::Get().FindItem(ItemId))
	{
		UE_LOG(LogERWFC, Warning, TEXT("[Inventory] Unknown ItemId '%s' rejected"), *ItemId.ToString());
		return 0;
	}

	const int32 MaxStack = GetMaxStackForItem(ItemId);
	int32 Remaining = OutRemaining;

	// 第一遍：先并入已有同类且未达堆叠上限（999）的格子
	for (FERInventorySlot& Slot : Slots)
	{
		if (Remaining <= 0)
		{
			break;
		}
		if (Slot.ItemId == ItemId && Slot.Count > 0 && Slot.Count < MaxStack)
		{
			const int32 Space = MaxStack - Slot.Count;
			const int32 Take = FMath::Min(Space, Remaining);
			Slot.Count += Take;
			Remaining -= Take;
		}
	}

	// 第二遍：再占用空格子
	for (FERInventorySlot& Slot : Slots)
	{
		if (Remaining <= 0)
		{
			break;
		}
		if (Slot.IsEmpty())
		{
			const int32 Take = FMath::Min(MaxStack, Remaining);
			Slot.ItemId = ItemId;
			Slot.Count = Take;
			Remaining -= Take;
		}
	}

	const int32 Added = OutRemaining - Remaining;
	OutRemaining = Remaining;
	if (Added > 0)
	{
		if (bEmitFeed)
		{
			PushPickupFeed(ItemId, Added);
		}
		OnInventoryChanged.Broadcast();
	}
	return Added;
}

int32 UERInventorySubsystem::RemoveItem(FName ItemId, int32 Quantity)
{
	EnsureSlotArraySize();
	if (ItemId.IsNone() || Quantity <= 0)
	{
		return 0;
	}
	int32 Remaining = Quantity;
	for (int32 I = Slots.Num() - 1; I >= 0 && Remaining > 0; --I)
	{
		FERInventorySlot& Slot = Slots[I];
		if (Slot.ItemId == ItemId && Slot.Count > 0)
		{
			const int32 Take = FMath::Min(Slot.Count, Remaining);
			Slot.Count -= Take;
			Remaining -= Take;
			if (Slot.Count <= 0)
			{
				Slot.Clear();
			}
		}
	}
	const int32 Removed = Quantity - Remaining;
	if (Removed > 0)
	{
		OnInventoryChanged.Broadcast();
	}
	return Removed;
}

int32 UERInventorySubsystem::RemoveFromSlot(int32 SlotIndex, int32 Quantity)
{
	EnsureSlotArraySize();
	if (!Slots.IsValidIndex(SlotIndex) || Quantity <= 0 || Slots[SlotIndex].IsEmpty())
	{
		return 0;
	}
	FERInventorySlot& Slot = Slots[SlotIndex];
	const int32 Take = FMath::Min(Slot.Count, Quantity);
	Slot.Count -= Take;
	if (Slot.Count <= 0)
	{
		Slot.Clear();
	}
	OnInventoryChanged.Broadcast();
	return Take;
}

void UERInventorySubsystem::ClearInventory()
{
	EnsureSlotArraySize();
	for (FERInventorySlot& Slot : Slots)
	{
		Slot.Clear();
	}
	CursorStack.Clear();
	CursorOriginSlot = INDEX_NONE;
	CloseContextMenu();
	PickupFeed.Reset();
	OnInventoryChanged.Broadcast();
}

void UERInventorySubsystem::RestoreSlots(const TArray<FERInventorySlot>& SavedSlots)
{
	EnsureSlotArraySize();
	for (FERInventorySlot& Slot : Slots)
	{
		Slot.Clear();
	}
	CursorStack.Clear();
	CursorOriginSlot = INDEX_NONE;
	CloseContextMenu();
	PickupFeed.Reset();

	const ER::Campaign::FERItemCatalog& Catalog = ER::Campaign::FERItemCatalog::Get();
	const int32 CopyCount = FMath::Min(SlotCount, SavedSlots.Num());
	for (int32 I = 0; I < CopyCount; ++I)
	{
		const FERInventorySlot& Src = SavedSlots[I];
		if (!Src.IsEmpty() && Catalog.FindItem(Src.ItemId))
		{
			Slots[I].ItemId = Src.ItemId;
			Slots[I].Count = FMath::Clamp(Src.Count, 1, GetMaxStackForItem(Src.ItemId));
		}
	}
	OnInventoryChanged.Broadcast();
}

void UERInventorySubsystem::QuickSortInventory()
{
	EnsureSlotArraySize();
	CloseContextMenu();

	// 先合并 50 格已有未满堆叠，腾出空格后再并入 CursorStack，避免满格散堆导致光标物品残留
	TMap<FName, int32> Totals;
	for (const FERInventorySlot& Slot : Slots)
	{
		if (!Slot.IsEmpty())
		{
			Totals.FindOrAdd(Slot.ItemId) += Slot.Count;
		}
	}

	const ER::Campaign::FERItemCatalog& Catalog = ER::Campaign::FERItemCatalog::Get();
	TArray<FName> OrderedIds;
	Totals.GetKeys(OrderedIds);
	OrderedIds.Sort([&Catalog](const FName& A, const FName& B)
	{
		const FERItemRow* RowA = Catalog.FindItem(A);
		const FERItemRow* RowB = Catalog.FindItem(B);
		const int32 OrderA = RowA ? RowA->SortOrder : MAX_int32;
		const int32 OrderB = RowB ? RowB->SortOrder : MAX_int32;
		if (OrderA != OrderB)
		{
			return OrderA < OrderB;
		}
		return A.LexicalLess(B);
	});

	for (FERInventorySlot& Slot : Slots)
	{
		Slot.Clear();
	}

	int32 WriteIdx = 0;
	for (const FName& Id : OrderedIds)
	{
		int32 Left = Totals.FindRef(Id);
		const int32 MaxStack = GetMaxStackForItem(Id);
		while (Left > 0 && WriteIdx < SlotCount)
		{
			const int32 Take = FMath::Min(MaxStack, Left);
			Slots[WriteIdx].ItemId = Id;
			Slots[WriteIdx].Count = Take;
			Left -= Take;
			++WriteIdx;
		}
	}

	// 将光标手持物品并入整理后空出的槽位；若成功并入且需保持整体顺序，则再紧凑重排一次
	if (!CursorStack.IsEmpty())
	{
		int32 Rem = 0;
		const int32 Added = AddItemInternal(CursorStack.ItemId, CursorStack.Count, Rem, false);
		if (Rem <= 0)
		{
			CursorStack.Clear();
			CursorOriginSlot = INDEX_NONE;
		}
		else
		{
			CursorStack.Count = Rem;
		}
		if (Added > 0)
		{
			Totals.Reset();
			for (const FERInventorySlot& Slot : Slots)
			{
				if (!Slot.IsEmpty())
				{
					Totals.FindOrAdd(Slot.ItemId) += Slot.Count;
				}
			}
			OrderedIds.Reset();
			Totals.GetKeys(OrderedIds);
			OrderedIds.Sort([&Catalog](const FName& A, const FName& B)
			{
				const FERItemRow* RowA = Catalog.FindItem(A);
				const FERItemRow* RowB = Catalog.FindItem(B);
				const int32 OrderA = RowA ? RowA->SortOrder : MAX_int32;
				const int32 OrderB = RowB ? RowB->SortOrder : MAX_int32;
				return (OrderA != OrderB) ? (OrderA < OrderB) : A.LexicalLess(B);
			});
			for (FERInventorySlot& Slot : Slots)
			{
				Slot.Clear();
			}
			WriteIdx = 0;
			for (const FName& Id : OrderedIds)
			{
				int32 Left = Totals.FindRef(Id);
				const int32 MaxStack = GetMaxStackForItem(Id);
				while (Left > 0 && WriteIdx < SlotCount)
				{
					const int32 Take = FMath::Min(MaxStack, Left);
					Slots[WriteIdx].ItemId = Id;
					Slots[WriteIdx].Count = Take;
					Left -= Take;
					++WriteIdx;
				}
			}
		}
	}

	OnInventoryChanged.Broadcast();
}

bool UERInventorySubsystem::HandleSlotLeftClick(int32 SlotIndex)
{
	EnsureSlotArraySize();
	if (!Slots.IsValidIndex(SlotIndex))
	{
		return false;
	}
	FERInventorySlot& Slot = Slots[SlotIndex];

	if (CursorStack.IsEmpty())
	{
		if (Slot.IsEmpty())
		{
			return false;
		}
		CursorStack = Slot;
		CursorOriginSlot = SlotIndex;
		Slot.Clear();
		OnInventoryChanged.Broadcast();
		return true;
	}

	if (Slot.IsEmpty())
	{
		Slot = CursorStack;
		CursorStack.Clear();
		CursorOriginSlot = INDEX_NONE;
		OnInventoryChanged.Broadcast();
		return true;
	}

	if (Slot.ItemId == CursorStack.ItemId)
	{
		const int32 MaxStack = GetMaxStackForItem(Slot.ItemId);
		const int32 Space = MaxStack - Slot.Count;
		if (Space <= 0)
		{
			return false;
		}
		const int32 Move = FMath::Min(Space, CursorStack.Count);
		Slot.Count += Move;
		CursorStack.Count -= Move;
		if (CursorStack.Count <= 0)
		{
			CursorStack.Clear();
			CursorOriginSlot = INDEX_NONE;
		}
		OnInventoryChanged.Broadcast();
		return true;
	}

	// 不同物品：交换光标与格子内容
	Swap(Slot, CursorStack);
	CursorOriginSlot = SlotIndex;
	OnInventoryChanged.Broadcast();
	return true;
}

bool UERInventorySubsystem::HandleSlotRightClick(int32 SlotIndex)
{
	EnsureSlotArraySize();
	if (!Slots.IsValidIndex(SlotIndex))
	{
		return false;
	}
	FERInventorySlot& Slot = Slots[SlotIndex];

	if (CursorStack.IsEmpty())
	{
		if (Slot.IsEmpty())
		{
			return false;
		}
		// 对半拆分（奇数时向上取整放到光标上）
		const int32 Take = (Slot.Count + 1) / 2;
		CursorStack.ItemId = Slot.ItemId;
		CursorStack.Count = Take;
		CursorOriginSlot = SlotIndex;
		Slot.Count -= Take;
		if (Slot.Count <= 0)
		{
			Slot.Clear();
		}
		OnInventoryChanged.Broadcast();
		return true;
	}

	// 光标有物品：向空格或同类未满格放入 1 个
	if (Slot.IsEmpty())
	{
		Slot.ItemId = CursorStack.ItemId;
		Slot.Count = 1;
		--CursorStack.Count;
		if (CursorStack.Count <= 0)
		{
			CursorStack.Clear();
			CursorOriginSlot = INDEX_NONE;
		}
		OnInventoryChanged.Broadcast();
		return true;
	}

	if (Slot.ItemId == CursorStack.ItemId && Slot.Count < GetMaxStackForItem(Slot.ItemId))
	{
		++Slot.Count;
		--CursorStack.Count;
		if (CursorStack.Count <= 0)
		{
			CursorStack.Clear();
			CursorOriginSlot = INDEX_NONE;
		}
		OnInventoryChanged.Broadcast();
		return true;
	}

	return false;
}

bool UERInventorySubsystem::DropCursorItem(AERLayerGameModeBase& GM, APlayerController* PC)
{
	if (CursorStack.IsEmpty())
	{
		return false;
	}
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return false;
	}

	const FVector Eye = Pawn->GetPawnViewLocation();
	FVector Forward = Pawn->GetActorForwardVector();
	if (PC)
	{
		FRotator CamRot;
		FVector CamLoc;
		PC->GetPlayerViewPoint(CamLoc, CamRot);
		Forward = CamRot.Vector();
		const FVector SpawnLoc = CamLoc + Forward * 150.f;
		SpawnItemPickup(Pawn, CursorStack.ItemId, CursorStack.Count, SpawnLoc, Forward * 220.f + Pawn->GetActorUpVector() * 90.f, 1.25f);
	}
	else
	{
		SpawnItemPickup(Pawn, CursorStack.ItemId, CursorStack.Count, Eye + Forward * 150.f, Forward * 220.f, 1.25f);
	}

	CursorStack.Clear();
	CursorOriginSlot = INDEX_NONE;
	OnInventoryChanged.Broadcast();
	return true;
}

bool UERInventorySubsystem::DropSlotItem(int32 SlotIndex, AERLayerGameModeBase& GM, APlayerController* PC)
{
	EnsureSlotArraySize();
	if (!Slots.IsValidIndex(SlotIndex) || Slots[SlotIndex].IsEmpty())
	{
		return false;
	}
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return false;
	}
	const FERInventorySlot Removed = Slots[SlotIndex];
	Slots[SlotIndex].Clear();
	if (PC)
	{
		FRotator CamRot;
		FVector CamLoc;
		PC->GetPlayerViewPoint(CamLoc, CamRot);
		const FVector Forward = CamRot.Vector();
		SpawnItemPickup(Pawn, Removed.ItemId, Removed.Count, CamLoc + Forward * 150.f, Forward * 220.f + Pawn->GetActorUpVector() * 90.f, 1.25f);
	}
	else
	{
		const FVector Forward = Pawn->GetActorForwardVector();
		SpawnItemPickup(Pawn, Removed.ItemId, Removed.Count, Pawn->GetPawnViewLocation() + Forward * 150.f, Forward * 220.f, 1.25f);
	}
	OnInventoryChanged.Broadcast();
	return true;
}

bool UERInventorySubsystem::CanUseItem(FName ItemId) const
{
	const FERItemRow* Row = ER::Campaign::FERItemCatalog::Get().FindItem(ItemId);
	if (!Row || !Row->bUsable)
	{
		return false;
	}
	if (Row->MaxHealthBonus > 0)
	{
		const UERRunSubsystem* RunSub = UERRunSubsystem::Get(this);
		if (!RunSub || RunSub->IsDead())
		{
			return false;
		}
		return RunSub->GetMaxHealth() < Row->MaxHealthCap;
	}
	return true;
}

bool UERInventorySubsystem::UseItemFromSlot(int32 SlotIndex)
{
	EnsureSlotArraySize();
	if (!Slots.IsValidIndex(SlotIndex) || Slots[SlotIndex].IsEmpty())
	{
		return false;
	}
	const FName ItemId = Slots[SlotIndex].ItemId;
	const FERItemRow* Row = ER::Campaign::FERItemCatalog::Get().FindItem(ItemId);
	if (!Row || !Row->bUsable || !CanUseItem(ItemId))
	{
		return false;
	}

	if (Row->MaxHealthBonus > 0)
	{
		UERRunSubsystem* RunSub = UERRunSubsystem::Get(this);
		if (!RunSub || RunSub->IsDead())
		{
			return false;
		}
		const int32 CurMax = RunSub->GetMaxHealth();
		if (CurMax >= Row->MaxHealthCap)
		{
			return false;
		}
		const int32 Delta = FMath::Min(Row->MaxHealthBonus, Row->MaxHealthCap - CurMax);
		const int32 NewMax = CurMax + Delta;
		const int32 NewHP = FMath::Min(NewMax, RunSub->GetHealth() + Delta);
		RunSub->SetHealthAndMax(NewHP, NewMax);
		UE_LOG(LogERWFC, Log, TEXT("[Inventory] Used %s: MaxHP %d -> %d (HP=%d)"),
			*ItemId.ToString(), CurMax, NewMax, NewHP);
	}

	RemoveFromSlot(SlotIndex, 1);
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::RelicPickup, 0.82f, 0.90f);
	}
	return true;
}

void UERInventorySubsystem::OpenContextMenu(int32 SlotIndex, float MouseX, float MouseY)
{
	EnsureSlotArraySize();
	if (!Slots.IsValidIndex(SlotIndex) || Slots[SlotIndex].IsEmpty())
	{
		CloseContextMenu();
		return;
	}
	ContextMenuSlot = SlotIndex;
	ContextMenuAnchor = FVector2D(MouseX, MouseY);
	ContextMenuHovered = INDEX_NONE;
}

void UERInventorySubsystem::CloseContextMenu()
{
	ContextMenuSlot = INDEX_NONE;
	ContextMenuHovered = INDEX_NONE;
}

void UERInventorySubsystem::GetContextMenuActions(int32 SlotIndex, TArray<EERInventoryMenuAction>& OutActions) const
{
	OutActions.Reset();
	if (!Slots.IsValidIndex(SlotIndex) || Slots[SlotIndex].IsEmpty())
	{
		return;
	}
	const FERItemRow* Row = ER::Campaign::FERItemCatalog::Get().FindItem(Slots[SlotIndex].ItemId);
	if (Row && Row->bUsable)
	{
		OutActions.Add(EERInventoryMenuAction::Use);
	}
	OutActions.Add(EERInventoryMenuAction::Split);
	OutActions.Add(EERInventoryMenuAction::Drop);
}

FERInventoryRect UERInventorySubsystem::GetContextMenuRect(float ViewW, float ViewH) const
{
	FERInventoryRect R;
	if (!IsContextMenuOpen() || ViewW <= 0.f || ViewH <= 0.f)
	{
		return R;
	}
	TArray<EERInventoryMenuAction> Actions;
	GetContextMenuActions(ContextMenuSlot, Actions);
	if (Actions.IsEmpty())
	{
		return R;
	}
	const float S = FMath::Min(ViewW / 1520.f, ViewH / 870.f);
	const float Pad = 4.f * S;
	const float OptH = 30.f * S;
	const float Gap = 2.f * S;
	R.Width = 104.f * S;
	R.Height = Pad * 2.f + Actions.Num() * OptH + FMath::Max(0, Actions.Num() - 1) * Gap;
	R.Left = FMath::Clamp(ContextMenuAnchor.X, 6.f * S, FMath::Max(6.f * S, ViewW - R.Width - 6.f * S));
	R.Top = FMath::Clamp(ContextMenuAnchor.Y, 6.f * S, FMath::Max(6.f * S, ViewH - R.Height - 6.f * S));
	return R;
}

FERInventoryRect UERInventorySubsystem::GetContextMenuOptionRect(int32 OptionIndex, float ViewW, float ViewH) const
{
	FERInventoryRect R;
	if (!IsContextMenuOpen() || OptionIndex < 0)
	{
		return R;
	}
	TArray<EERInventoryMenuAction> Actions;
	GetContextMenuActions(ContextMenuSlot, Actions);
	if (!Actions.IsValidIndex(OptionIndex))
	{
		return R;
	}
	const FERInventoryRect Menu = GetContextMenuRect(ViewW, ViewH);
	const float S = FMath::Min(ViewW / 1520.f, ViewH / 870.f);
	const float Pad = 4.f * S;
	const float OptH = 30.f * S;
	const float Gap = 2.f * S;
	R.Left = Menu.Left + Pad;
	R.Top = Menu.Top + Pad + float(OptionIndex) * (OptH + Gap);
	R.Width = Menu.Width - Pad * 2.f;
	R.Height = OptH;
	return R;
}

int32 UERInventorySubsystem::HitTestContextMenu(float MouseX, float MouseY, float ViewW, float ViewH) const
{
	if (!IsContextMenuOpen() || ViewW <= 0.f || ViewH <= 0.f)
	{
		return INDEX_NONE;
	}
	const FERInventoryRect Menu = GetContextMenuRect(ViewW, ViewH);
	if (!Menu.Contains(MouseX, MouseY))
	{
		return INDEX_NONE;
	}
	TArray<EERInventoryMenuAction> Actions;
	GetContextMenuActions(ContextMenuSlot, Actions);
	const float S = FMath::Min(ViewW / 1520.f, ViewH / 870.f);
	const float Pad = 4.f * S;
	const float OptH = 30.f * S;
	const float Gap = 2.f * S;
	if (MouseX < Menu.Left + Pad || MouseX > Menu.Left + Menu.Width - Pad)
	{
		return INDEX_NONE;
	}
	const float RelY = MouseY - (Menu.Top + Pad);
	const float Step = OptH + Gap;
	if (RelY < 0.f || Step <= KINDA_SMALL_NUMBER)
	{
		return INDEX_NONE;
	}
	const int32 Idx = FMath::FloorToInt(RelY / Step);
	if (!Actions.IsValidIndex(Idx))
	{
		return INDEX_NONE;
	}
	return (RelY - float(Idx) * Step <= OptH) ? Idx : INDEX_NONE;
}

bool UERInventorySubsystem::ExecuteContextMenuAction(int32 OptionIndex, AERLayerGameModeBase& GM, APlayerController* PC)
{
	if (!IsContextMenuOpen())
	{
		return false;
	}
	TArray<EERInventoryMenuAction> Actions;
	GetContextMenuActions(ContextMenuSlot, Actions);
	if (!Actions.IsValidIndex(OptionIndex))
	{
		CloseContextMenu();
		return false;
	}
	const int32 SlotIdx = ContextMenuSlot;
	const EERInventoryMenuAction Action = Actions[OptionIndex];
	switch (Action)
	{
	case EERInventoryMenuAction::Use:
	{
		const bool bUsed = UseItemFromSlot(SlotIdx);
		if (bUsed)
		{
			CloseContextMenu();
		}
		return bUsed;
	}
	case EERInventoryMenuAction::Split:
		CloseContextMenu();
		return CursorStack.IsEmpty() && HandleSlotRightClick(SlotIdx);
	case EERInventoryMenuAction::Drop:
		CloseContextMenu();
		return DropSlotItem(SlotIdx, GM, PC);
	default:
		CloseContextMenu();
		return false;
	}
}

AERItemPickup* UERInventorySubsystem::SpawnItemPickup(
	UObject* WorldContextObject,
	FName ItemId,
	int32 Count,
	const FVector& Location,
	const FVector& LaunchVelocity,
	float PickupDelay)
{
	UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World || ItemId.IsNone() || Count <= 0)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FTransform SpawnTransform(FRotator::ZeroRotator, Location);
	AERItemPickup* Pickup = World->SpawnActorDeferred<AERItemPickup>(
		AERItemPickup::StaticClass(), SpawnTransform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Pickup)
	{
		Pickup->InitPickup(ItemId, Count, Location, PickupDelay, LaunchVelocity);
		Pickup->FinishSpawning(SpawnTransform);
	}
	return Pickup;
}

bool UERInventorySubsystem::WasClosedThisFrame() const
{
	return bHasClosedFrame && LastClosedFrame == GFrameCounter;
}

void UERInventorySubsystem::OpenInventory(AERLayerGameModeBase& GM, APlayerController* PC)
{
	if (bInventoryOpen)
	{
		return;
	}
	EnsureSlotArraySize();
	bInventoryOpen = true;
	HoveredSlot = INDEX_NONE;
	bSortHovered = false;
	bCloseHovered = false;
	GM.PauseMovement(true, TEXT("Inventory"));
	GM.SetInventoryInput(PC, true);
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::RelicPickup, 0.55f, 1.12f);
	}
}

void UERInventorySubsystem::CloseInventory(AERLayerGameModeBase& GM, APlayerController* PC)
{
	if (!bInventoryOpen)
	{
		return;
	}
	ReturnCursorStackToInventory(&GM, PC);
	CloseContextMenu();
	bInventoryOpen = false;
	HoveredSlot = INDEX_NONE;
	bSortHovered = false;
	bCloseHovered = false;
	LastClosedFrame = GFrameCounter;
	bHasClosedFrame = true;
	GM.SetInventoryInput(PC, false);
	GM.PauseMovement(false, TEXT("Inventory"));
}

void UERInventorySubsystem::ToggleInventory(AERLayerGameModeBase& GM, APlayerController* PC)
{
	if (bInventoryOpen)
	{
		CloseInventory(GM, PC);
	}
	else
	{
		OpenInventory(GM, PC);
	}
}

void UERInventorySubsystem::ResetModalState()
{
	ReturnCursorStackToInventory(nullptr, nullptr);
	CursorStack.Clear();
	CursorOriginSlot = INDEX_NONE;
	CloseContextMenu();
	bInventoryOpen = false;
	HoveredSlot = INDEX_NONE;
	bSortHovered = false;
	bCloseHovered = false;
}

void UERInventorySubsystem::ReturnCursorStackToInventory(AERLayerGameModeBase* GM, APlayerController* PC)
{
	if (CursorStack.IsEmpty())
	{
		CursorOriginSlot = INDEX_NONE;
		return;
	}
	EnsureSlotArraySize();

	// 优先放回原槽位
	if (Slots.IsValidIndex(CursorOriginSlot))
	{
		FERInventorySlot& Origin = Slots[CursorOriginSlot];
		if (Origin.IsEmpty())
		{
			Origin = CursorStack;
			CursorStack.Clear();
			CursorOriginSlot = INDEX_NONE;
			OnInventoryChanged.Broadcast();
			return;
		}
		if (Origin.ItemId == CursorStack.ItemId)
		{
			const int32 Space = GetMaxStackForItem(Origin.ItemId) - Origin.Count;
			const int32 Put = FMath::Min(Space, CursorStack.Count);
			if (Put > 0)
			{
				Origin.Count += Put;
				CursorStack.Count -= Put;
			}
			if (CursorStack.Count <= 0)
			{
				CursorStack.Clear();
				CursorOriginSlot = INDEX_NONE;
				OnInventoryChanged.Broadcast();
				return;
			}
		}
	}

	int32 Remaining = 0;
	AddItemInternal(CursorStack.ItemId, CursorStack.Count, Remaining, false);
	if (Remaining <= 0)
	{
		CursorStack.Clear();
		CursorOriginSlot = INDEX_NONE;
		return;
	}

	// 极端情况：打开期间背包被外部填满，回落为掉落到玩家前方避免丢失
	CursorStack.Count = Remaining;
	if (GM && PC)
	{
		DropCursorItem(*GM, PC);
	}
}

void UERInventorySubsystem::PushPickupFeed(FName ItemId, int32 AddedCount)
{
	if (ItemId.IsNone() || AddedCount <= 0)
	{
		return;
	}
	for (FERPickupFeedEntry& Entry : PickupFeed)
	{
		if (Entry.ItemId == ItemId && Entry.Age < 1.5f)
		{
			Entry.TotalDelta += AddedCount;
			Entry.Age = 0.f;
			return;
		}
	}
	FERPickupFeedEntry NewEntry;
	NewEntry.ItemId = ItemId;
	NewEntry.TotalDelta = AddedCount;
	NewEntry.Age = 0.f;
	NewEntry.Duration = 2.6f;
	PickupFeed.Add(NewEntry);
	if (PickupFeed.Num() > 6)
	{
		PickupFeed.RemoveAt(0, PickupFeed.Num() - 6);
	}
}

void UERInventorySubsystem::TickPickupFeed(float DeltaSeconds)
{
	for (int32 I = PickupFeed.Num() - 1; I >= 0; --I)
	{
		PickupFeed[I].Age += DeltaSeconds;
		if (PickupFeed[I].Age >= PickupFeed[I].Duration)
		{
			PickupFeed.RemoveAt(I);
		}
	}
}
