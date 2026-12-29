#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "OrbitalFrontEndSubsystem.generated.h"

class AOrbitalGameMode;
class AOrbitalPlayerController;
class APlayerController;
class UERHallHUD;

/**
 * Cosmos 标题/暂停前端与开发调试菜单生命周期子系统（UWorldSubsystem）：
 * - 从 AOrbitalGameMode 拆出复用的 WBP_HallHUD 前端开关、Esc 暂停与调试操作注入
 * - 所有调试委托统一捕获弱引用并在 Deinitialize 时解绑，彻底消除 UAF
 * - 暂停时通过具名 Token（"FrontEnd"）锁定输入并保留零重力/飞船速度，避免按 Esc 清零惯性
 */
UCLASS()
class EBBINGRAINBOW_API UOrbitalFrontEndSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UOrbitalFrontEndSubsystem* Get(const UObject* WorldContextObject);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	void ShowFrontEnd(AOrbitalGameMode& GM, APlayerController* PC, bool bFromPause);
	void EnterOrbitalFromFrontEnd();
	void HandleEscapeRequest(AOrbitalGameMode& GM, AOrbitalPlayerController* PC);
	void Cleanup();

	bool IsFrontEndOpen() const { return bFrontEndOpen; }
	bool IsFrontEndPaused() const { return bFrontEndPaused; }
	UERHallHUD* GetFrontEndScreen() const { return FrontEndScreen; }

private:
#if !UE_BUILD_SHIPPING
	void PopulateDebugActions(AOrbitalGameMode& GM);
#endif

	TWeakObjectPtr<AOrbitalGameMode> BoundGameMode;

	UPROPERTY(Transient)
	TObjectPtr<UERHallHUD> FrontEndScreen;

	FDelegateHandle EnterRequestedHandle;
	bool bFrontEndOpen = false;
	bool bFrontEndPaused = false;
};
