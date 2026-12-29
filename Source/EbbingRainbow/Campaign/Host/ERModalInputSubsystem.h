#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ERModalInputSubsystem.generated.h"

class AERLayerGameModeBase;
class APlayerController;

/** 统一活跃模态优先级枚举（渲染与输入路由共用唯一真相源）。 */
UENUM(BlueprintType)
enum class EERModalKind : uint8
{
	None = 0,
	VictoryOverlay,
	DeathOverlay,
	Dialogue,
	Reward,
	WeaponStation,
	Inventory
};

/**
 * 统一模态栈、Esc 路由与 Token 化输入锁子系统（UWorldSubsystem）：
 * - 统一 AERLayerHUD::DrawHUD 与 AERLayerPlayerController::ProcessLayerInput 的模态优先级，消除绘制/输入错位；
 * - 统一 Escape 关闭链路（优先背包右键菜单 -> 背包 -> 对话 -> 武器库），彻底取代各子系统的帧号竞态补丁；
 * - 提供按具名 Token 去重的输入暂停控制，杜绝 SetIgnoreMoveInput / SetIgnoreLookInput 引用计数泄漏。
 */
UCLASS()
class EBBINGRAINBOW_API UERModalInputSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UERModalInputSubsystem* Get(const UObject* WorldContextObject);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	/** 返回当前应获最高优先级的模态（DrawHUD 与 ProcessLayerInput 共用唯一真相源）。 */
	static EERModalKind ResolveActiveModal(const AERLayerGameModeBase& GM);

	/**
	 * 统一处理 Escape：若当前存在可被 Esc 关闭的层级模态，则按最高优先级关闭并返回 true；
	 * 同时记录本帧已消费，供宿主（如 Orbital Pause FrontEnd）避免同帧误开暂停菜单。
	 */
	bool HandleEscape(AERLayerGameModeBase& GM, APlayerController* PC);

	/** 本帧是否已由本子系统（或任一层级模态）消费了 Escape。 */
	bool WasEscapeConsumedThisFrame(const UObject* WorldContextObject) const;

	/** 按具名 Token 施加/释放移动与视角锁定，只在 0<->1 边沿切换底层计数，杜绝泄漏。 */
	void SetInputLockToken(APlayerController* PC, FName Token, bool bLocked, bool bStopMovement = true);
	void ClearAllInputLocks(APlayerController* PC);
	bool HasAnyInputLock() const { return !ActiveLockTokens.IsEmpty(); }

private:
	TSet<FName> ActiveLockTokens;
	bool bLockAppliedToPC = false;
	uint64 LastEscapeConsumedFrame = MAX_uint64;
};
