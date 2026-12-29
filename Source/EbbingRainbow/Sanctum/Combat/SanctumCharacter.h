#pragma once

#include "CoreMinimal.h"
#include "Campaign/Host/ERFirstPersonCharacter.h"
#include "SanctumCharacter.generated.h"

class ASanctumRifle;
class UAnimMontage;
class UERHealthComponent;
class UInputAction;
struct FERComputedStats;

/**
 * 三层通用第一人称战斗角色底座（圣殿 / 山谷 / 轨道共用）：
 * 继承 AERFirstPersonCharacter，挂载 UERHealthComponent 与全自动步枪 ASanctumRifle。
 */
UCLASS()
class EBBINGRAINBOW_API ASanctumCharacter : public AERFirstPersonCharacter
{
	GENERATED_BODY()

public:
	ASanctumCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual float TakeDamage(
		float DamageAmount,
		struct FDamageEvent const& DamageEvent,
		AController* EventInstigator,
		AActor* DamageCauser) override;

	void DoStartFiring();
	virtual bool CanFireWeapon() const;
	virtual void DoStopFiring() override;
	virtual void DoReload() override;
	virtual bool GetWeaponHUDState(bool& bOutReloading, float& OutReloadProgress, int32& OutBullets, int32& OutMagazineSize) const override;

	FVector GetWeaponTargetLocation() const;
	/** 只返回天体参考系速度，角色相对运动由发射基类另行叠加。 */
	virtual FVector GetProjectileInertialVelocity() const { return FVector::ZeroVector; }
	/** Carries short-lived muzzle particles with the same rotating surface as the shooter. */
	virtual AActor* GetMuzzleVFXFrame() const { return nullptr; }
	void PlayFiringMontage(UAnimMontage* Montage);
	virtual void AddWeaponRecoil(float Recoil);

	ASanctumRifle* GetSanctumRifle() const { return EquippedRifle; }
	FName GetEquippedWeaponId() const;
	virtual UERHealthComponent* GetHealthComponent() const override { return HealthComponent; }

protected:
	float MaxAimDistance = 10000.0f;

private:
	void HandleStatsRecalculated(const FERComputedStats& Stats);
	void HandleEquippedWeaponChanged(FName WeaponId);
	void ApplyCurrentWeaponDefinition();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UERHealthComponent> HealthComponent;

	UPROPERTY()
	TObjectPtr<UInputAction> FireAction;

	UPROPERTY()
	TObjectPtr<ASanctumRifle> EquippedRifle;

	FDelegateHandle StatsChangedHandle;
	FDelegateHandle WeaponChangedHandle;
};
