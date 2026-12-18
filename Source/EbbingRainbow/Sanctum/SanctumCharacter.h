#pragma once

#include "CoreMinimal.h"
#include "Campaign/ERFirstPersonCharacter.h"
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
	void DoStopFiring();
	void DoReload();

	FVector GetWeaponTargetLocation() const;
	virtual FVector GetProjectileInertialVelocity() const { return FVector::ZeroVector; }
	void PlayFiringMontage(UAnimMontage* Montage);
	virtual void AddWeaponRecoil(float Recoil);

	ASanctumRifle* GetSanctumRifle() const { return EquippedRifle; }
	UERHealthComponent* GetHealthComponent() const { return HealthComponent; }

protected:
	virtual bool CanFireWeapon() const;
	float MaxAimDistance = 10000.0f;

private:
	void HandleStatsRecalculated(const FERComputedStats& Stats);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UERHealthComponent> HealthComponent;

	UPROPERTY()
	TObjectPtr<UInputAction> FireAction;

	UPROPERTY()
	TObjectPtr<ASanctumRifle> EquippedRifle;

	FDelegateHandle StatsChangedHandle;
};
