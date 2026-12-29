#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ERWeaponSubsystem.generated.h"

class AERLayerGameModeBase;
class AERWeaponStation;
struct FERWeaponRow;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnERWeaponEquippedChanged, FName /*WeaponId*/);

/** 武器库卡片屏幕矩形（HUD 绘制与鼠标命中测试共用单一真相源） */
struct EBBINGRAINBOW_API FERWeaponCardRect
{
	float Left = 0.f;
	float Top = 0.f;
	float Width = 0.f;
	float Height = 0.f;
	float CenterX = 0.f;
	float CenterY = 0.f;

	bool Contains(float X, float Y) const
	{
		return X >= Left && X <= Left + Width && Y >= Top && Y <= Top + Height;
	}
};

/**
 * 武器解锁/装备状态与装备库模态子系统（UGameInstanceSubsystem）：
 * 持有已解锁武器集合与当前装备武器，广播装备变更；
 * 同时托管装备库方块的就近查找与选择模态状态（与藏品三选一同款交互链路）。
 */
UCLASS()
class EBBINGRAINBOW_API UERWeaponSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UERWeaponSubsystem* Get(const UObject* WorldContextObject);
	/** 新局默认装备的武器 ID；若该武器缺失或未解锁，则回落到第一把已解锁武器。 */
	static FName GetDefaultWeaponId();
	static FERWeaponCardRect GetWeaponCardRect(int32 SlotIndex, int32 TotalCount, float ViewW, float ViewH);
	static int32 HitTestWeaponCard(float MouseX, float MouseY, float ViewW, float ViewH, int32 TotalCount);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	// ---- 解锁 / 装备状态 ----
	void ResetForNewCampaign();
	bool IsWeaponKnown(FName WeaponId) const;
	bool IsUnlocked(FName WeaponId) const;
	void SetWeaponUnlocked(FName WeaponId, bool bUnlocked);
	void UnlockWeapon(FName WeaponId) { SetWeaponUnlocked(WeaponId, true); }
	bool EquipWeapon(FName WeaponId);
	FName GetEquippedWeaponId() const { return EquippedWeaponId; }
	const FERWeaponRow* GetEquippedWeaponRow() const;
	TArray<FName> GetUnlockedWeaponIds() const;
	void GetUnlockedWeaponIds(TArray<FName>& OutIds) const;
	int32 GetUnlockedWeaponCount() const;

	FOnERWeaponEquippedChanged OnEquippedWeaponChanged;

	// ---- 装备库模态 ----
	AERWeaponStation* FindNearestWeaponStation(const AERLayerGameModeBase& GM, const APawn* Pawn) const;
	bool NearWeaponStation(const AERLayerGameModeBase& GM, const APawn* Pawn) const { return FindNearestWeaponStation(GM, Pawn) != nullptr; }
	bool TryOpenWeaponStation(AERLayerGameModeBase& GM, APlayerController* PC);
	void CloseWeaponStation(AERLayerGameModeBase& GM, APlayerController* PC);
	bool ApplyWeaponSelection(AERLayerGameModeBase& GM, APlayerController* PC, int32 SlotIndex);
	void ResetStationState();

	void SetHoveredWeaponSlot(int32 SlotIndex) { HoveredWeaponSlot = SlotIndex; }
	int32 GetHoveredWeaponSlot() const { return HoveredWeaponSlot; }
	bool IsWeaponStationOpen() const { return bStationOpen; }

private:
	TSet<FName> UnlockedWeaponIds;
	FName EquippedWeaponId;
	bool bStationOpen = false;
	int32 HoveredWeaponSlot = INDEX_NONE;
};
