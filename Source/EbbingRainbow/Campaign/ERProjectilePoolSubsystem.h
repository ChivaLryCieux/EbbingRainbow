#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ERProjectilePoolSubsystem.generated.h"

class ASanctumProjectile;
class UMaterialInstanceDynamic;

/**
 * 关卡共通弹丸复用池与发光材质缓存：三层战斗共享零 GC 弹丸管线。
 */
UCLASS()
class EBBINGRAINBOW_API UERProjectilePoolSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UERProjectilePoolSubsystem* Get(const UObject* WorldContextObject);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	ASanctumProjectile* AcquireProjectile(const FVector& Location, const FRotator& Rotation, AActor* FallbackOwner = nullptr);
	void ReleaseProjectile(ASanctumProjectile* Projectile);
	void DeactivateInFrame(const AActor* Frame);
	void DestroyAllProjectiles();

	UMaterialInstanceDynamic* GetSharedGlowMaterial(const FLinearColor& Color, float EmissiveStrength);

private:
	static constexpr int32 MaxPooledProjectiles = 192;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ASanctumProjectile>> AllProjectiles;

	TArray<TObjectPtr<ASanctumProjectile>> FreeProjectiles;
	TArray<TWeakObjectPtr<ASanctumProjectile>> ActiveProjectiles;

	UPROPERTY(Transient)
	TMap<uint32, TObjectPtr<UMaterialInstanceDynamic>> SharedGlowMaterials;
};
