#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrbitalMonolithCube.generated.h"

class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * Caldera / Glacier 地表方柱灯（PlanetMonolith）顶部的可射击发光方块：
 * - 平时提供与原方柱灯一致的发光块与点光源（使用局部坐标材质 M_OrbitalGlow，公转不滑移）；
 * - 被玩家射击命中后碎裂并熄灭光源，在原位掉落一颗「铀电池」（UraniumCell）自动吸附拾取物；
 * - 每根方柱灯仅掉落一次，不计入主线 9 座目标信标计数。
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalMonolithCube : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalMonolithCube();

	void InitMonolithCube(const FLinearColor& InColor, const FVector& InSizeCm);

	virtual float TakeDamage(
		float DamageAmount,
		struct FDamageEvent const& DamageEvent,
		AController* EventInstigator,
		AActor* DamageCauser) override;

	bool IsBroken() const { return bBroken; }
	float GetHitRadius() const { return HitRadius; }
	UPointLightComponent* GetGlowLight() const { return GlowLight.Get(); }

private:
	UPROPERTY(VisibleAnywhere, Category = "Monolith")
	TObjectPtr<UStaticMeshComponent> CubeMesh;

	UPROPERTY(VisibleAnywhere, Category = "Monolith")
	TObjectPtr<UPointLightComponent> GlowLight;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> CubeMID;

	float HitRadius = 28.f;
	bool bBroken = false;
};
