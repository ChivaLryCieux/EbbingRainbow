#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ERInteractionSubsystem.generated.h"

class AERLayerGameModeBase;
class AERNPCActor;
class AERWeaponStation;
class APawn;
class ASanctumRelicDrop;

/**
 * 单帧/短周期缓存的就近可交互目标快照：
 * 供 AERLayerHUD 绘制提示与交互检测共享，避免 HUD 与子系统每帧重复做 ECC_Visibility 射线。
 */
struct EBBINGRAINBOW_API FERInteractableSnapshot
{
	TWeakObjectPtr<ASanctumRelicDrop> NearestRelicDrop;
	TWeakObjectPtr<AERWeaponStation> NearestWeaponStation;
	TWeakObjectPtr<AERNPCActor> NearestNPC;
};

/**
 * 统一关卡近距交互与视线（LOS）缓存子系统（UWorldSubsystem）：
 * - 汇总 RelicDrop / WeaponStation / NPC 的就近 LOS 查询结果并在短周期内复用
 * - 为 HUD 世界空间 NPC 标记提供节流 LOS 缓存，消除 DrawHUD 每帧全量射线
 * - 按键实际触发 [F] 交互时通过 bForceRefresh=true 保证零延迟精确判定
 */
UCLASS()
class EBBINGRAINBOW_API UERInteractionSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UERInteractionSubsystem* Get(const UObject* WorldContextObject);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	/** 返回当前就近可交互目标快照；HUD 默认使用 60ms 缓存，按键交互传 bForceRefresh=true。 */
	const FERInteractableSnapshot& QueryInteractables(
		const AERLayerGameModeBase& GM,
		const APawn* Pawn,
		bool bForceRefresh = false);

	/** 带 60ms 节流缓存的 NPC 可见性查询（供 HUD 世界标记使用）。 */
	bool IsNPCVisibleCached(const AERNPCActor* NPC, const FVector& CamLoc, const AActor* IgnoreActor);

	/** 掉落物被拾取、模态切换或场景重置时立即使缓存失效。 */
	void InvalidateCache();

private:
	struct FLosEntry
	{
		bool bVisible = false;
		double LastCheckedTime = -10.0;
	};

	FERInteractableSnapshot CachedSnapshot;
	TWeakObjectPtr<const APawn> CachedPawn;
	FVector CachedPawnLoc = FVector::ZeroVector;
	double LastSnapshotTime = -10.0;
	uint64 LastSnapshotFrame = MAX_uint64;

	TMap<TWeakObjectPtr<const AERNPCActor>, FLosEntry> NpcLosCache;
};
