#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ERRewardSubsystem.generated.h"

class AERLayerGameModeBase;
class ASanctumRelicDrop;

/** 藏品三选一卡片屏幕矩形（HUD 绘制与鼠标命中测试共用单一真相源） */
struct EBBINGRAINBOW_API FERRewardCardRect
{
	float Left = 0.f;
	float Top = 0.f;
	float Width = 0.f;
	float Height = 0.f;
	float CenterX = 0.f;

	bool Contains(float X, float Y) const
	{
		return X >= Left && X <= Left + Width && Y >= Top && Y <= Top + Height;
	}
};

/**
 * 藏品物理掉落与三选一奖励流子系统（UWorldSubsystem）：
 * 从 AERLayerGameModeBase 拆出掉落生命周期、拾取检测与奖励卡片布局/命中计算。
 */
UCLASS()
class EBBINGRAINBOW_API UERRewardSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UERRewardSubsystem* Get(const UObject* WorldContextObject);
	static FERRewardCardRect GetRewardCardRect(int32 SlotIndex, float ViewW, float ViewH);
	static int32 HitTestRewardCard(float MouseX, float MouseY, float ViewW, float ViewH);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	ASanctumRelicDrop* SpawnRelicDrop(AERLayerGameModeBase& GM, const FVector& Location);
	void DestroyAllRelicDrops();
	void DestroyRelicDropsFor(AActor* Frame);
	bool IsLocalDrop(const AERLayerGameModeBase& GM, const ASanctumRelicDrop* Drop) const;

	ASanctumRelicDrop* FindNearestRelicDrop(const AERLayerGameModeBase& GM, const APawn* Pawn) const;
	bool NearRelicDrop(const AERLayerGameModeBase& GM, const APawn* Pawn) const;
	bool TryOpenRelicDrop(AERLayerGameModeBase& GM, APlayerController* PC);
	void OpenRewardModal(AERLayerGameModeBase& GM, APlayerController* PC);
	bool ApplyRewardSelection(AERLayerGameModeBase& GM, APlayerController* PC, int32 OptionIndex);

	void SetHoveredReward(int32 SlotIndex) { HoveredReward = SlotIndex; }
	int32 GetHoveredReward() const { return HoveredReward; }
	bool IsRewardOpen() const { return bRewardOpen; }
	const TArray<int32>& GetActiveRewardOptions() const { return ActiveRewardOptions; }
	const TArray<TObjectPtr<ASanctumRelicDrop>>& GetRelicDrops() const { return RelicDrops; }

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<ASanctumRelicDrop>> RelicDrops;

	TArray<int32> ActiveRewardOptions = {1, 2, 3};
	int32 HoveredReward = INDEX_NONE;
	int32 RewardRollCounter = 0;
	bool bRewardOpen = false;
};
