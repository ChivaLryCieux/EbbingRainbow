#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ERWorldRegistrySubsystem.generated.h"

class AERItemPickup;
class AERNPCActor;
class AERWeaponStation;
class UMaterialInstanceDynamic;

/**
 * 关卡实体 O(1) 自注册表（UWorldSubsystem）：
 * 取代 DrawHUD / GameMode::Tick / 子系统中的每帧全图 TActorIterator 扫描，
 * 并集中缓存按 ItemId 共享的拾取物动态材质实例，消除逐物体 MID 分配。
 */
UCLASS()
class EBBINGRAINBOW_API UERWorldRegistrySubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UERWorldRegistrySubsystem* Get(const UObject* WorldContextObject);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	void RegisterPickup(AERItemPickup* Pickup);
	void UnregisterPickup(AERItemPickup* Pickup);
	const TArray<TWeakObjectPtr<AERItemPickup>>& GetPickups() const { return Pickups; }

	void RegisterNPC(AERNPCActor* NPC);
	void UnregisterNPC(AERNPCActor* NPC);
	const TArray<TWeakObjectPtr<AERNPCActor>>& GetNPCs() const { return NPCs; }

	void RegisterWeaponStation(AERWeaponStation* Station);
	void UnregisterWeaponStation(AERWeaponStation* Station);
	const TArray<TWeakObjectPtr<AERWeaponStation>>& GetWeaponStations() const { return WeaponStations; }

	/** 按 ItemId 共享的拾取物发光 MID（同一道具类型共用 1 份 MID）。 */
	UMaterialInstanceDynamic* GetOrCreatePickupMaterial(FName ItemId, const FLinearColor& Tint);

private:
	TArray<TWeakObjectPtr<AERItemPickup>> Pickups;
	TArray<TWeakObjectPtr<AERNPCActor>> NPCs;
	TArray<TWeakObjectPtr<AERWeaponStation>> WeaponStations;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UMaterialInstanceDynamic>> SharedPickupMIDs;
};
