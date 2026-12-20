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
