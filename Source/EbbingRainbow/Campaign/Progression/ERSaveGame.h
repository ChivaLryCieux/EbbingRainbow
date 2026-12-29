#pragma once

#include "CoreMinimal.h"
#include "Campaign/Progression/ERInventorySubsystem.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ERSaveGame.generated.h"

/**
 * 持久化角色存档（面向《泰拉瑞亚》式永久成长世界 M1 底座）：
 * 集中序列化生命/上限、遗物叠层、50 格背包、已解锁与当前装备武器。
 */
UCLASS()
class EBBINGRAINBOW_API UERCharacterSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 SaveVersion = 1;
	UPROPERTY() int32 Health = 100;
	UPROPERTY() int32 MaxHealth = 100;
	UPROPERTY() int32 Power = 0;
	UPROPERTY() int32 Haste = 0;
	UPROPERTY() int32 Vitality = 0;
	UPROPERTY() TMap<FName, int32> RelicStacks;
	UPROPERTY() TArray<FERInventorySlot> InventorySlots;
	UPROPERTY() TArray<FName> UnlockedWeaponIds;
	UPROPERTY() FName EquippedWeaponId = NAME_None;
};

/**
 * 持久化世界存档（面向随机化太空开放世界 M1-M6 底座）：
 * 集中序列化星系种子、世界阶段里程碑、已击败 Boss 与 NPC 被动触发/入驻记录。
 */
UCLASS()
class EBBINGRAINBOW_API UERWorldSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 SaveVersion = 1;
	UPROPERTY() int32 WorldSeed = 1;
	UPROPERTY() int32 WorldStage = 0;
	UPROPERTY() TArray<FName> DefeatedBossIds;
	UPROPERTY() TArray<FName> TriggeredPassiveNpcIds;
};

/**
 * 统一存档与战役状态协调子系统（UGameInstanceSubsystem）：
 * - 统一协调 Run / Inventory / Weapon / Dialogue 四个常驻子系统的序列化与跨局重置；
 * - 提供开发期统一数据表热重载入口（ER.ReloadCatalogs）。
 */
UCLASS()
class EBBINGRAINBOW_API UERSaveSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UERSaveSubsystem* Get(const UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category = "Save")
	bool SaveCharacterAndWorld(const FString& SlotPrefix = TEXT("ER_Default"), int32 UserIndex = 0);

	UFUNCTION(BlueprintCallable, Category = "Save")
	bool LoadCharacterAndWorld(const FString& SlotPrefix = TEXT("ER_Default"), int32 UserIndex = 0);

	/** 新开战役时统一重置全部常驻子系统（消除此前仅重置 Run 却遗留背包/NPC 状态的割裂）。 */
	UFUNCTION(BlueprintCallable, Category = "Save")
	void ResetAllForNewCampaign(int32 NewSeed = 0);

	void MarkBossDefeated(FName BossId);
	bool IsBossDefeated(FName BossId) const { return DefeatedBossIds.Contains(BossId); }
	int32 GetWorldStage() const { return WorldStage; }
	void SetWorldStage(int32 NewStage) { WorldStage = FMath::Max(0, NewStage); }

private:
	int32 WorldStage = 0;
	TSet<FName> DefeatedBossIds;
};
