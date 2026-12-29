#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ERProjectilePoolSubsystem.generated.h"

class ASanctumProjectile;
class UMaterialInstanceDynamic;
class UMaterialInterface;

/**
 * 关卡共通弹丸复用池与发光材质缓存：三层战斗共享零 GC 弹丸管线。
 */
UCLASS()
class EBBINGRAINBOW_API UERProjectilePoolSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static constexpr int32 MaxPooledProjectiles = 192;

	static UERProjectilePoolSubsystem* Get(const UObject* WorldContextObject);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	ASanctumProjectile* AcquireProjectile(const FVector& Location, const FRotator& Rotation, AActor* FallbackOwner = nullptr);
	void DeactivateInFrame(const AActor* Frame);
	void DestroyAllProjectiles();

	UMaterialInstanceDynamic* GetSharedGlowMaterial(const FLinearColor& Color, float EmissiveStrength);
	UMaterialInterface* GetDronePulseMaterial();

private:
	friend class ASanctumProjectile;
	void ReleaseProjectile(ASanctumProjectile* Projectile);
	void ForgetProjectile(ASanctumProjectile* Projectile);

	// The level owns the actors. Weak keys keep their identity across destruction and GC.
	// ActiveSet includes overflow shots. Only members of PooledSet can enter the free list.
	TSet<TWeakObjectPtr<ASanctumProjectile>> PooledSet;
	TArray<TWeakObjectPtr<ASanctumProjectile>> FreeProjectiles;
	TSet<TWeakObjectPtr<ASanctumProjectile>> ActiveSet;

	UPROPERTY(Transient)
	TMap<uint32, TObjectPtr<UMaterialInstanceDynamic>> SharedGlowMaterials;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> CachedDronePulseMaterial;
};
