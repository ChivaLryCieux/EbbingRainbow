#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ERHealthComponent.generated.h"

DECLARE_MULTICAST_DELEGATE_OneParam(FOnERHealthDamaged, int32 /*DamageDelta*/);

/**
 * 共通玩家生命组件：同步 UERRunSubsystem，通过事件向外广播受击结果，不直接耦合音频或 GameMode 实现。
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

	FOnERHealthDamaged OnDamaged;

private:
	int32 FallbackHealth = 100;
	int32 FallbackMaxHealth = 100;
};
