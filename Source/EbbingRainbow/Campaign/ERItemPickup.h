#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ERItemPickup.generated.h"

class UMaterialInstanceDynamic;
class UPhysicalMaterial;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * 可进入背包的物理拾取物 Actor：
 * - 靠近时自动吸附飞向玩家并存入 UERInventorySubsystem（同类单格上限 999）；
 * - 若背包已满则停留在原地不消失；若仅够装下一部分，则部分吸收并保留剩余数量；
 * - 支持自定义引力与公转宿主（Oasis / Caldera / Glacier / 圣匣 / 0G 太空），与 ASanctumRelicDrop 共用同一套随动约定；
 * - 可直接拖入关卡并在细节面板配置 ItemId / Count，也可通过 UERInventorySubsystem::SpawnItemPickup 动态生成。
 */
UCLASS(BlueprintType, Blueprintable)
class EBBINGRAINBOW_API AERItemPickup : public AActor
{
	GENERATED_BODY()

public:
	AERItemPickup();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintCallable, Category = "ItemPickup")
	void InitPickup(
		FName InItemId,
		int32 InCount,
		const FVector& InSafeOrigin,
		float InPickupDelay = 0.f,
		const FVector& InLaunchVelocity = FVector::ZeroVector);

	UFUNCTION(BlueprintPure, Category = "ItemPickup")
	FName GetItemId() const { return ItemId; }

	UFUNCTION(BlueprintPure, Category = "ItemPickup")
	int32 GetCount() const { return Count; }

	UFUNCTION(BlueprintCallable, Category = "ItemPickup")
	void SetCount(int32 NewCount) { Count = FMath::Max(1, NewCount); }

	void AttachToOrbitHost(AActor* InHost);
	void SetRoomAwake(bool bAwake);
	UStaticMeshComponent* GetPickupMesh() const { return PickupMesh.Get(); }

protected:
	/** 物品目录 ID（见 Content/Items/Data/DT_Items.csv） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ItemPickup")
	FName ItemId = TEXT("FerriteShard");

	/** 拾取物包含的数量（进入背包时按每格 999 自动堆叠拆分） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ItemPickup", meta = (ClampMin = "1"))
	int32 Count = 1;

	/** 自动吸附触发半径（厘米） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ItemPickup", meta = (ClampMin = "60"))
	float MagnetRadius = 380.f;

	/** 自动入包收集半径（厘米） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ItemPickup", meta = (ClampMin = "30"))
	float CollectRadius = 115.f;

	/** 吸附飞行速度（厘米/秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ItemPickup", meta = (ClampMin = "100"))
	float MagnetSpeed = 980.f;

	/** 初始拾取冷却（秒），丢弃物可避免立刻被吸回 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ItemPickup", meta = (ClampMin = "0"))
	float PickupDelay = 0.f;

	/** 是否受重力/星体自定义引力影响 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ItemPickup")
	bool bUseGravity = true;

private:
	void RefreshVisuals();
	void RestorePhysicsState();

	UPROPERTY(VisibleAnywhere, Category = "ItemPickup")
	TObjectPtr<UStaticMeshComponent> PickupMesh;

	UPROPERTY(VisibleAnywhere, Category = "ItemPickup")
	TObjectPtr<UPointLightComponent> GlowLight;

	UPROPERTY()
	TObjectPtr<UPhysicalMaterial> BouncePhysMat;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> PickupMID;

	FVector SafeOrigin = FVector::ZeroVector;
	TWeakObjectPtr<AActor> OrbitHost;
	FVector LastHostLocation = FVector::ZeroVector;
	FVector StoredVelocity = FVector::ZeroVector;
	FVector StoredSpin = FVector::ZeroVector;
	float RemainingPickupDelay = 0.f;
	float VisualSpin = 0.f;
	bool bInitialized = false;
	bool bMagnetizing = false;
};
