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
 * 带物理模拟、重力下落、弹跳与玩家碰撞，呈柔和黑白渐变发光材质，玩家靠近按 F 打开三选一藏品 HUD。
 */
UCLASS()
class EBBINGRAINBOW_API ASanctumRelicDrop : public AActor
{
	GENERATED_BODY()

public:
	ASanctumRelicDrop();

	void InitDrop(const FVector& InSafeOrigin);
	void SetRoomAwake(bool bAwake);
	void AttachToOrbitHost(AActor* InHost);
	virtual void Tick(float DeltaSeconds) override;
	UStaticMeshComponent* GetCubeMesh() const { return CubeMesh.Get(); }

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
	TWeakObjectPtr<AActor> OrbitHost;
	FVector LastHostLocation = FVector::ZeroVector;
	FVector StoredVelocity = FVector::ZeroVector;
	FVector StoredSpin = FVector::ZeroVector;
};
