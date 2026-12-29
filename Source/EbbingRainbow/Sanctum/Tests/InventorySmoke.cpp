#include "Campaign/Tests/ERSmokeDriverSubsystem.h"

#if !UE_BUILD_SHIPPING
#include "Campaign/Progression/ERInventorySubsystem.h"
#include "Campaign/Catalogs/ERItemCatalog.h"
#include "Campaign/World/ERItemPickup.h"
#include "Campaign/Progression/ERRunSubsystem.h"
#include "Core/ERLog.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Sanctum/Mode/SanctumGameMode.h"
#include "TimerManager.h"

namespace
{
	bool InventorySmokeFail(const FString& Reason)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Inventory] FAIL %s"), *Reason);
		FPlatformMisc::RequestExit(false);
		return false;
	}

	int32 CountWorldPickups(UWorld* World)
	{
		int32 Count = 0;
		for (TActorIterator<AERItemPickup> It(World); It; ++It)
		{
			if (IsValid(*It))
			{
				++Count;
			}
		}
		return Count;
	}
}

void UERSmokeDriverSubsystem::TickInventorySmoke(int32 Frame)
{
	UWorld* World = GetWorld();
	ASanctumGameMode* GM = World ? World->GetAuthGameMode<ASanctumGameMode>() : nullptr;
	if (!World || !GM)
	{
		return;
	}

	APlayerController* PC = World->GetFirstPlayerController();
	APawn* Hero = PC ? PC->GetPawn() : nullptr;
	UERInventorySubsystem* Inv = UERInventorySubsystem::Get(World);
	const ER::Campaign::FERItemCatalog& Catalog = ER::Campaign::FERItemCatalog::Get();

	auto Key = [PC](const FKey& K, bool Down)
	{
		if (PC)
		{
			PC->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), K,
				Down ? IE_Pressed : IE_Released, Down ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
		}
	};

	if (!Inv || !Hero || !PC)
	{
		InventorySmokeFail(TEXT("missing inventory subsystem, pawn or player controller"));
		return;
	}

	if (Frame == 0)
	{
		FString Error;
		if (!Catalog.Validate(Error) || Catalog.GetItemCount() < 6)
		{
			InventorySmokeFail(FString::Printf(TEXT("catalog invalid count=%d err=%s"), Catalog.GetItemCount(), *Error));
			return;
		}
		for (int32 I = 0; I < Catalog.GetItemCount(); ++I)
		{
			if (Catalog.GetItems()[I].MaxStack != 999)
			{
				InventorySmokeFail(FString::Printf(TEXT("item %s maxStack=%d != 999"),
					*Catalog.GetItemIds()[I].ToString(), Catalog.GetItems()[I].MaxStack));
				return;
			}
		}

		// 1. 固定 50 格与 999 堆叠上限测试
		Inv->ClearInventory();
		if (Inv->GetSlotCount() != 50 || Inv->GetSlots().Num() != 50)
		{
			InventorySmokeFail(FString::Printf(TEXT("slot count %d != 50"), Inv->GetSlotCount()));
			return;
		}

		int32 Rem = 0;
		if (Inv->AddItem(TEXT("FerriteShard"), 600, Rem) != 600 || Rem != 0)
		{
			InventorySmokeFail(TEXT("add 600 FerriteShard failed"));
			return;
		}
		if (Inv->AddItem(TEXT("FerriteShard"), 500, Rem) != 500 || Rem != 0 ||
			Inv->GetSlots()[0].Count != 999 || Inv->GetSlots()[1].Count != 101 ||
			Inv->GetItemCount(TEXT("FerriteShard")) != 1100)
		{
			InventorySmokeFail(TEXT("999 stack rollover failed"));
			return;
		}
		if (Inv->AddItem(TEXT("PrismFragment"), 100, Rem) != 100 || Rem != 0 ||
			Inv->GetSlots()[2].ItemId != TEXT("PrismFragment") || Inv->GetSlots()[2].Count != 100)
		{
			InventorySmokeFail(TEXT("distinct item slot separation failed"));
			return;
		}
		if (Inv->AddItem(TEXT("DoesNotExist"), 5, Rem) != 0 || Rem != 5)
		{
			InventorySmokeFail(TEXT("unknown item should be rejected"));
			return;
		}

		// 2. 满包拒绝与部分吸收测试
		Inv->ClearInventory();
		const int32 FullCap = 50 * 999;
		if (Inv->AddItem(TEXT("FerriteShard"), FullCap, Rem) != FullCap || Rem != 0 ||
			Inv->GetOccupiedSlotCount() != 50 || Inv->CanAcceptAny(TEXT("FerriteShard"), 1))
		{
			InventorySmokeFail(TEXT("fill 50x999 failed"));
			return;
		}
		if (Inv->AddItem(TEXT("FerriteShard"), 10, Rem) != 0 || Rem != 10)
		{
			InventorySmokeFail(TEXT("full inventory accepted extra items"));
			return;
		}
		if (Inv->RemoveFromSlot(49, 300) != 300 || !Inv->CanAcceptAny(TEXT("FerriteShard"), 1))
		{
			InventorySmokeFail(TEXT("remove from slot 49 failed"));
			return;
		}
		if (Inv->AddItem(TEXT("FerriteShard"), 500, Rem) != 300 || Rem != 200 ||
			Inv->GetSlots()[49].Count != 999)
		{
			InventorySmokeFail(TEXT("partial absorb into remaining 300 failed"));
			return;
		}

		// 3. 光标左/右键操作（合并、交换、对半拆分、单件放置）与整理
		Inv->ClearInventory();
		Inv->AddItem(TEXT("FerriteShard"), 700, Rem);
		Inv->AddItem(TEXT("PrismFragment"), 11, Rem);
		// 右键对半拆分 slot 1 (11 -> 格内 5, 光标 6)
		if (!Inv->HandleSlotRightClick(1) || Inv->GetSlots()[1].Count != 5 || Inv->GetCursorStack().Count != 6)
		{
			InventorySmokeFail(TEXT("right-click split failed"));
			return;
		}
		// 右键向空格 2 放入 1 个
		if (!Inv->HandleSlotRightClick(2) || Inv->GetSlots()[2].Count != 1 || Inv->GetCursorStack().Count != 5)
		{
			InventorySmokeFail(TEXT("right-click place-one failed"));
			return;
		}
		// 左键与不同物品 slot 0 交换
		if (!Inv->HandleSlotLeftClick(0) || Inv->GetSlots()[0].ItemId != TEXT("PrismFragment") ||
			Inv->GetCursorStack().ItemId != TEXT("FerriteShard") || Inv->GetCursorStack().Count != 700)
		{
			InventorySmokeFail(TEXT("left-click swap failed"));
			return;
		}
		// 整理自动归还光标并合并紧凑排序
		Inv->QuickSortInventory();
		if (!Inv->GetCursorStack().IsEmpty() ||
			Inv->GetSlots()[0].ItemId != TEXT("FerriteShard") || Inv->GetSlots()[0].Count != 700 ||
			Inv->GetSlots()[1].ItemId != TEXT("PrismFragment") || Inv->GetSlots()[1].Count != 11 ||
			Inv->GetOccupiedSlotCount() != 2)
		{
			InventorySmokeFail(TEXT("quicksort merge failed"));
			return;
		}

		// 4. UI 布局与命中测试（多分辨率）
		for (const FVector2D Res : { FVector2D(1280.f, 720.f), FVector2D(1920.f, 1080.f) })
		{
			const FERInventoryRect Panel = UERInventorySubsystem::GetPanelRect(Res.X, Res.Y);
			if (Panel.Left < 0.f || Panel.Top < 0.f || Panel.Left + Panel.Width > Res.X || Panel.Top + Panel.Height > Res.Y)
			{
				InventorySmokeFail(TEXT("inventory panel outside viewport"));
				return;
			}
			for (int32 S = 0; S < 50; ++S)
			{
				const FERInventoryRect Cell = UERInventorySubsystem::GetSlotRect(S, Res.X, Res.Y);
				if (!Panel.Contains(Cell.Left, Cell.Top) || !Panel.Contains(Cell.Left + Cell.Width, Cell.Top + Cell.Height) ||
					UERInventorySubsystem::HitTestSlot(Cell.CenterX(), Cell.CenterY(), Res.X, Res.Y) != S)
				{
					InventorySmokeFail(FString::Printf(TEXT("slot %d rect/hittest invalid"), S));
					return;
				}
			}
		}

		Inv->ClearInventory();
		UE_LOG(LogERWFC, Log, TEXT("[Inventory] catalog+50slots+999stack+ops+layout PASS"));
	}
	else if (Frame == 1)
	{
		Key(EKeys::B, true);
	}
	else if (Frame == 2)
	{
		Key(EKeys::B, false);
	}
	else if (Frame == 3)
	{
		if (!GM->IsInventoryOpen() || GM->IsCombatActive() || !PC->bShowMouseCursor)
		{
			InventorySmokeFail(TEXT("B did not open inventory modal"));
			return;
		}
		// 打开状态下拿着物品按 B 关闭必须归还物品不丢失
		int32 Rem = 0;
		Inv->AddItem(TEXT("FluxCell"), 25, Rem);
		Inv->HandleSlotLeftClick(0);
		if (Inv->GetCursorStack().Count != 25)
		{
			InventorySmokeFail(TEXT("failed to pick cursor stack while open"));
			return;
		}
		Key(EKeys::B, true);
	}
	else if (Frame == 4)
	{
		Key(EKeys::B, false);
	}
	else if (Frame == 5)
	{
		if (GM->IsInventoryOpen() || !GM->IsCombatActive() || PC->bShowMouseCursor ||
			!Inv->GetCursorStack().IsEmpty() || Inv->GetItemCount(TEXT("FluxCell")) != 25)
		{
			InventorySmokeFail(TEXT("B close or cursor return failed"));
			return;
		}
		Key(EKeys::B, true);
	}
	else if (Frame == 6)
	{
		Key(EKeys::B, false);
	}
	else if (Frame == 7)
	{
		if (!GM->IsInventoryOpen())
		{
			InventorySmokeFail(TEXT("B did not reopen inventory"));
			return;
		}
		Key(EKeys::Escape, true);
	}
	else if (Frame == 8)
	{
		Key(EKeys::Escape, false);
	}
	else if (Frame == 9)
	{
		if (GM->IsInventoryOpen())
		{
			InventorySmokeFail(TEXT("Escape did not close inventory"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Inventory] B+Esc toggle and cursor return PASS"));

		// 5. 世界拾取物自动吸附入包测试（完整吸收 + 部分吸收 + 满包停留）
		Inv->ClearInventory();
		UERInventorySubsystem::SpawnItemPickup(World, TEXT("FerriteShard"), 250,
			Hero->GetActorLocation() + Hero->GetActorForwardVector() * 200.f, FVector::ZeroVector, 0.f);
	}
	else if (Frame == 35)
	{
		if (Inv->GetItemCount(TEXT("FerriteShard")) != 250 || CountWorldPickups(World) != 0)
		{
			InventorySmokeFail(FString::Printf(TEXT("auto-pickup failed count=%d pickups=%d"),
				Inv->GetItemCount(TEXT("FerriteShard")), CountWorldPickups(World)));
			return;
		}
		// 填充至仅剩 300 空间，再生成一个 500 数量的拾取物 -> 应只吸收 300，保留 200 在地面
		Inv->ClearInventory();
		int32 Rem = 0;
		Inv->AddItem(TEXT("PrismFragment"), 50 * 999 - 300, Rem);
		UERInventorySubsystem::SpawnItemPickup(World, TEXT("PrismFragment"), 500,
			Hero->GetActorLocation() + Hero->GetActorForwardVector() * 190.f, FVector::ZeroVector, 0.f);
	}
	else if (Frame == 65)
	{
		AERItemPickup* Leftover = nullptr;
		for (TActorIterator<AERItemPickup> It(World); It; ++It)
		{
			if (IsValid(*It))
			{
				Leftover = *It;
				break;
			}
		}
		if (Inv->GetItemCount(TEXT("PrismFragment")) != 50 * 999 || !Leftover || Leftover->GetCount() != 200)
		{
			InventorySmokeFail(FString::Printf(TEXT("partial pickup failed total=%d leftover=%d"),
				Inv->GetItemCount(TEXT("PrismFragment")), Leftover ? Leftover->GetCount() : -1));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Inventory] auto-magnet pickup + partial overflow PASS"));
	}
	else if (Frame == 85)
	{
		// 满包持续一段时间，剩余 200 拾取物不得消失
		if (CountWorldPickups(World) != 1)
		{
			InventorySmokeFail(TEXT("pickup disappeared when inventory full"));
			return;
		}
		// 6. 铀电池右键菜单（使用/拆分/丢弃）、普通物品菜单（拆分/丢弃）、生命上限 +20 至 400 封顶
		Inv->ClearInventory();
		UERRunSubsystem* RunSub = UERRunSubsystem::Get(World);
		const FERItemRow* UraniumRow = Catalog.FindItem(TEXT("UraniumCell"));
		if (!RunSub || !UraniumRow || !UraniumRow->bUsable || UraniumRow->MaxHealthBonus != 20 || UraniumRow->MaxHealthCap != 400 || UraniumRow->MaxStack != 999)
		{
			InventorySmokeFail(TEXT("UraniumCell catalog metadata invalid"));
			return;
		}
		int32 Rem = 0;
		Inv->AddItem(TEXT("UraniumCell"), 5, Rem);
		Inv->AddItem(TEXT("FerriteShard"), 11, Rem);

		TArray<EERInventoryMenuAction> UraniumActs, MatActs;
		Inv->GetContextMenuActions(0, UraniumActs);
		Inv->GetContextMenuActions(1, MatActs);
		if (UraniumActs.Num() != 3 || UraniumActs[0] != EERInventoryMenuAction::Use ||
			UraniumActs[1] != EERInventoryMenuAction::Split || UraniumActs[2] != EERInventoryMenuAction::Drop ||
			MatActs.Num() != 2 || MatActs[0] != EERInventoryMenuAction::Split || MatActs[1] != EERInventoryMenuAction::Drop)
		{
			InventorySmokeFail(TEXT("context menu actions mismatch"));
			return;
		}

		// 验证底部边缘菜单钳制在视口内
		Inv->OpenContextMenu(0, 1270.f, 710.f);
		const FERInventoryRect MenuRect = Inv->GetContextMenuRect(1280.f, 720.f);
		if (MenuRect.Left + MenuRect.Width > 1280.f || MenuRect.Top + MenuRect.Height > 720.f ||
			Inv->HitTestContextMenu(Inv->GetContextMenuOptionRect(0, 1280.f, 720.f).CenterX(),
				Inv->GetContextMenuOptionRect(0, 1280.f, 720.f).CenterY(), 1280.f, 720.f) != 0)
		{
			InventorySmokeFail(TEXT("context menu viewport clamp or hit-test failed"));
			return;
		}

		// 使用 1 颗铀电池：100 -> 120，数量 5 -> 4
		RunSub->SetHealthAndMax(80, 100);
		if (!Inv->ExecuteContextMenuAction(0, *GM, PC) || RunSub->GetMaxHealth() != 120 ||
			RunSub->GetHealth() != 100 || Inv->GetItemCount(TEXT("UraniumCell")) != 4 || Inv->IsContextMenuOpen())
		{
			InventorySmokeFail(TEXT("UraniumCell use 100->120 failed"));
			return;
		}

		// 390 -> 400 封顶测试，再使用应被拒绝且不消耗物品
		RunSub->SetHealthAndMax(350, 390);
		if (!Inv->UseItemFromSlot(0) || RunSub->GetMaxHealth() != 400 || RunSub->GetHealth() != 360 ||
			Inv->GetItemCount(TEXT("UraniumCell")) != 3)
		{
			InventorySmokeFail(TEXT("UraniumCell cap clamp 390->400 failed"));
			return;
		}
		if (Inv->CanUseItem(TEXT("UraniumCell")) || Inv->UseItemFromSlot(0) ||
			RunSub->GetMaxHealth() != 400 || Inv->GetItemCount(TEXT("UraniumCell")) != 3)
		{
			InventorySmokeFail(TEXT("UraniumCell consumed past 400 cap"));
			return;
		}

		// 验证普通物品右键菜单「拆分」与「丢弃」
		Inv->OpenContextMenu(1, 200.f, 200.f);
		if (!Inv->ExecuteContextMenuAction(0, *GM, PC) || Inv->GetSlots()[1].Count != 5 || Inv->GetCursorStack().Count != 6)
		{
			InventorySmokeFail(TEXT("context menu split action failed"));
			return;
		}
		Inv->HandleSlotLeftClick(2);
		const int32 PickupsBefore = CountWorldPickups(World);
		Inv->OpenContextMenu(1, 200.f, 200.f);
		if (!Inv->ExecuteContextMenuAction(1, *GM, PC) || !Inv->GetSlots()[1].IsEmpty() || CountWorldPickups(World) != PickupsBefore + 1)
		{
			InventorySmokeFail(TEXT("context menu drop action failed"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Inventory] context menu + UraniumCell +20 maxHP cap 400 PASS"));

		UE_LOG(LogERWFC, Log, TEXT("[Inventory] Smoke PASS"));
		FPlatformMisc::RequestExit(false);
		return;
	}
	else if (Frame > 180)
	{
		InventorySmokeFail(TEXT("timeout"));
		return;
	}

	World->GetTimerManager().SetTimerForNextTick(
		FTimerDelegate::CreateUObject(this, &UERSmokeDriverSubsystem::TickInventorySmoke, Frame + 1));
}
#endif
