#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "ERCombatInterfaces.generated.h"

UINTERFACE(MinimalAPI)
class UERCombatEnemy : public UInterface
{
	GENERATED_BODY()
};

/**
 * 共通战斗敌人只读查询接口：解除 Campaign/ 底座（GameMode / HUD）对具体敌人类的反向依赖。
 */
class EBBINGRAINBOW_API IERCombatEnemy
{
	GENERATED_BODY()

public:
	virtual bool IsEnemyDead() const = 0;
	virtual bool IsEnemyEngaged() const = 0;
	virtual bool IsEnemyHealthBarVisible() const = 0;
	virtual float GetEnemyHealthBarAlpha() const = 0;
	virtual float GetEnemyHP() const = 0;
	virtual float GetEnemyMaxHP() const = 0;
	virtual float GetEnemyBodyRadius() const = 0;
};

UINTERFACE(MinimalAPI)
class UERBossHUDProvider : public UInterface
{
	GENERATED_BODY()
};

/**
 * 共通 Boss HUD / 音乐威胁度只读协议：
 * 统一地表 FPS Boss（AQueenBoss）、轨道圣匣 Boss（AOrbitalSpiderBoss）与未来太空巨型 Boss 的血条与阶段刻度接口。
 */
class EBBINGRAINBOW_API IERBossHUDProvider
{
	GENERATED_BODY()

public:
	virtual FString GetBossDisplayName() const = 0;
	virtual bool IsBossBarVisible() const = 0;
	virtual float GetBossHP() const = 0;
	virtual float GetBossMaxHP() const = 0;
	virtual int32 GetBossPhase() const = 0;
	virtual void GetBossPhaseThresholds(TArray<float>& OutFractions) const {}
};
