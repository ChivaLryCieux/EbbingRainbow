#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ERWeaponStation.generated.h"

class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * 装备库占位方块（可摆放 Actor）：
 * 玩家靠近后按 F 打开武器选择 HUD。当前仅为发光方块占位，
 * 公转随动由关卡挂接层级负责（Pivot → Oasis → WeaponStation），
 * Tick 只做相对父级的浮动和自转。
 */
UCLASS()
class EBBINGRAINBOW_API AERWeaponStation : public AActor
{
	GENERATED_BODY()

public:
	AERWeaponStation();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	float GetInteractRadius() const { return InteractRadius; }
	UStaticMeshComponent* GetCubeMesh() const { return CubeMesh.Get(); }

private:
	/** 玩家在此距离内按 F 可打开武器库（厘米） */
	UPROPERTY(EditAnywhere, Category = "WeaponStation")
	float InteractRadius = 280.f;

	UPROPERTY(EditAnywhere, Category = "WeaponStation")
	bool bAnimate = true;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> CubeMesh;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> GlowLight;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> GradientMID;

	/** 相对父级的初始位置与朝向；Tick 在此基础上做局部动画。 */
	FVector BaseRelativeLocation = FVector::ZeroVector;
	FRotator BaseRelativeRotation = FRotator::ZeroRotator;
	float SpinYaw = 0.f;
};
