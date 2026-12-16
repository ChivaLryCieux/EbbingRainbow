#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ERHealthComponent.generated.h"

/**
 * 共通玩家生命组件：同步 UERRunSubsystem，统一处理三层战斗受击、音效与死亡停控。
 */
UCLASS(ClassGroup = (EbbingRainbow), meta = (BlueprintSpawnableComponent))
class EBBINGRAINBOW_API UERHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UERHealthComponent();

	int32 ApplyDamage(int32 Amount, AActor* DamageCauser = nullptr);
	void Heal(int32 Amount);
	void HealToFull();

	int32 GetHealth() const;
	int32 GetMaxHealth() const;
	float GetHealthRatio() const;
	bool IsDead() const { return GetHealth() <= 0; }

private:
	int32 FallbackHealth = 100;
	int32 FallbackMaxHealth = 100;
};
