#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SanctumRelicDrop.generated.h"

class UMaterialInstanceDynamic;
class UPhysicalMaterial;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * 试炼/战斗结束后由击败敌人位置掉落的物理藏品立方体。
 * 带碰撞与柔和黑白渐变发光材质，玩家靠近按 E 打开三选一藏品 HUD。
 */
UCLASS()
class EBBINGRAINBOW_API ASanctumRelicDrop : public AActor
{
	GENERATED_BODY()

public:
	ASanctumRelicDrop();

	void InitDrop(const FVector& InSafeOrigin);
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> CubeMesh;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> GlowLight;

	UPROPERTY()
	TObjectPtr<UPhysicalMaterial> BouncePhysMat;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> GradientMID;

	FVector SafeOrigin = FVector::ZeroVector;
};
