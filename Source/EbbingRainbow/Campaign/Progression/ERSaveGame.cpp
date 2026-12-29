#include "Campaign/Progression/ERSaveGame.h"
#include "Campaign/Catalogs/ERDialogueCatalog.h"
#include "Campaign/World/ERDialogueSubsystem.h"
#include "Campaign/Progression/ERInventorySubsystem.h"
#include "Campaign/Catalogs/ERItemCatalog.h"
#include "Campaign/Catalogs/ERRelicCatalog.h"
#include "Campaign/Progression/ERRunSubsystem.h"
#include "Campaign/Catalogs/ERWeaponCatalog.h"
#include "Campaign/Combat/ERWeaponSubsystem.h"
#include "Core/ERLog.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"

#if !UE_BUILD_SHIPPING
static FAutoConsoleCommand CmdReloadAllCatalogs(
	TEXT("ER.ReloadCatalogs"),
	TEXT("Hot-reload all Campaign CSV/DataTable catalogs (Items, Weapons, Relics, Dialogue)."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		ER::Campaign::FERItemCatalog::Reload();
		ER::Campaign::FERWeaponCatalog::Reload();
		ER::Campaign::FERRelicCatalog::Reload();
		ER::Campaign::FERDialogueCatalog::Reload();
		UE_LOG(LogEbbingRainbow, Log, TEXT("[Catalog] Reloaded Items(%d), Weapons(%d), Relics(%d), Dialogue(%d)"),
			ER::Campaign::FERItemCatalog::Get().GetItemCount(),
			ER::Campaign::FERWeaponCatalog::Get().GetWeaponCount(),
			ER::Campaign::FERRelicCatalog::Get().GetRelicCount(),
			ER::Campaign::FERDialogueCatalog::Get().GetNodeCount());
	}),
	ECVF_Cheat);
#endif

UERSaveSubsystem* UERSaveSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World || !World->GetGameInstance())
	{
		return nullptr;
	}
	return World->GetGameInstance()->GetSubsystem<UERSaveSubsystem>();
}

bool UERSaveSubsystem::SaveCharacterAndWorld(const FString& SlotPrefix, int32 UserIndex)
{
	const FString SafePrefix = SlotPrefix.IsEmpty() ? TEXT("ER_Default") : SlotPrefix;
	UERCharacterSaveGame* CharSave = Cast<UERCharacterSaveGame>(
		UGameplayStatics::CreateSaveGameObject(UERCharacterSaveGame::StaticClass()));
	UERWorldSaveGame* WorldSave = Cast<UERWorldSaveGame>(
		UGameplayStatics::CreateSaveGameObject(UERWorldSaveGame::StaticClass()));
	if (!CharSave || !WorldSave)
	{
		return false;
	}

	if (const UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		CharSave->Health = RunSub->GetHealth();
		CharSave->MaxHealth = RunSub->GetMaxHealth();
		CharSave->Power = RunSub->GetPower();
		CharSave->Haste = RunSub->GetHaste();
		CharSave->Vitality = RunSub->GetVitality();
		CharSave->RelicStacks = RunSub->GetRelicStacks();
		WorldSave->WorldSeed = RunSub->GetCampaignSeed();
	}
	if (const UERInventorySubsystem* InvSub = UERInventorySubsystem::Get(this))
	{
		CharSave->InventorySlots = InvSub->GetSlots();
	}
	if (const UERWeaponSubsystem* WepSub = UERWeaponSubsystem::Get(this))
	{
		CharSave->UnlockedWeaponIds = WepSub->GetUnlockedWeaponIds();
		CharSave->EquippedWeaponId = WepSub->GetEquippedWeaponId();
	}
	if (const UERDialogueSubsystem* DlgSub = UERDialogueSubsystem::Get(this))
	{
		WorldSave->TriggeredPassiveNpcIds = DlgSub->GetTriggeredPassiveNpcIds();
	}
	WorldSave->WorldStage = WorldStage;
	WorldSave->DefeatedBossIds = DefeatedBossIds.Array();

	const bool bSavedChar = UGameplayStatics::SaveGameToSlot(CharSave, SafePrefix + TEXT("_Char"), UserIndex);
	const bool bSavedWorld = UGameplayStatics::SaveGameToSlot(WorldSave, SafePrefix + TEXT("_World"), UserIndex);
	return bSavedChar && bSavedWorld;
}

bool UERSaveSubsystem::LoadCharacterAndWorld(const FString& SlotPrefix, int32 UserIndex)
{
	const FString SafePrefix = SlotPrefix.IsEmpty() ? TEXT("ER_Default") : SlotPrefix;
	const UERCharacterSaveGame* CharSave = Cast<UERCharacterSaveGame>(
		UGameplayStatics::LoadGameFromSlot(SafePrefix + TEXT("_Char"), UserIndex));
	const UERWorldSaveGame* WorldSave = Cast<UERWorldSaveGame>(
		UGameplayStatics::LoadGameFromSlot(SafePrefix + TEXT("_World"), UserIndex));
	if (!CharSave || !WorldSave)
	{
		return false;
	}

	if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		RunSub->BeginNewCampaign(WorldSave->WorldSeed);
		// 有 RelicStacks 时只按堆叠重放，禁止先 SetLegacyBuildCounters 再 ApplyRelicById（否则属性与遗物每次读档翻倍）
		if (!CharSave->RelicStacks.IsEmpty())
		{
			for (const TPair<FName, int32>& Pair : CharSave->RelicStacks)
			{
				for (int32 K = 0; K < Pair.Value; ++K)
				{
					RunSub->ApplyRelicById(Pair.Key);
				}
			}
		}
		else if (CharSave->Power > 0 || CharSave->Haste > 0 || CharSave->Vitality > 0)
		{
			RunSub->SetLegacyBuildCounters(CharSave->Power, CharSave->Haste, CharSave->Vitality);
		}
		RunSub->SetHealthAndMax(CharSave->Health, CharSave->MaxHealth);
	}
	if (UERInventorySubsystem* InvSub = UERInventorySubsystem::Get(this))
	{
		InvSub->RestoreSlots(CharSave->InventorySlots);
	}
	if (UERWeaponSubsystem* WepSub = UERWeaponSubsystem::Get(this))
	{
		WepSub->ResetForNewCampaign();
		for (const FName& Id : CharSave->UnlockedWeaponIds)
		{
			WepSub->UnlockWeapon(Id);
		}
		if (!CharSave->EquippedWeaponId.IsNone())
		{
			WepSub->EquipWeapon(CharSave->EquippedWeaponId);
		}
	}
	if (UERDialogueSubsystem* DlgSub = UERDialogueSubsystem::Get(this))
	{
		DlgSub->RestorePassiveTriggers(WorldSave->TriggeredPassiveNpcIds);
	}
	WorldStage = FMath::Max(0, WorldSave->WorldStage);
	DefeatedBossIds.Reset();
	for (const FName& Id : WorldSave->DefeatedBossIds)
	{
		if (!Id.IsNone())
		{
			DefeatedBossIds.Add(Id);
		}
	}
	return true;
}

void UERSaveSubsystem::ResetAllForNewCampaign(int32 NewSeed)
{
	if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		RunSub->BeginNewCampaign(NewSeed);
	}
	if (UERInventorySubsystem* InvSub = UERInventorySubsystem::Get(this))
	{
		InvSub->ClearInventory();
	}
	if (UERDialogueSubsystem* DlgSub = UERDialogueSubsystem::Get(this))
	{
		DlgSub->ResetPassiveTriggers();
	}
	if (UERWeaponSubsystem* WepSub = UERWeaponSubsystem::Get(this))
	{
		WepSub->ResetForNewCampaign();
	}
	WorldStage = 0;
	DefeatedBossIds.Reset();
}

void UERSaveSubsystem::MarkBossDefeated(FName BossId)
{
	if (!BossId.IsNone())
	{
		DefeatedBossIds.Add(BossId);
	}
}
