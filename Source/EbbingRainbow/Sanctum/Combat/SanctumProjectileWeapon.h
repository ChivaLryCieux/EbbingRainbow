#pragma once

#include "CoreMinimal.h"
#include "Campaign/Catalogs/ERWeaponCatalog.h"
#include "GameFramework/Actor.h"
#include "SanctumProjectileWeapon.generated.h"

class ASanctumCharacter;
class USceneComponent;
struct FERComputedStats;

/**
 * 玩家投射武器的共用发射流程。新枪默认通过 FERWeaponRow 装配。
 * 子类将 MuzzlePoint 挂到第一人称枪模，只在表现回调里更新模型和动画。
 */
UCLASS(Abstract)
class EBBINGRAINBOW_API ASanctumProjectileWeapon : public AActor
{
	GENERATED_BODY()

public:
	ASanctumProjectileWeapon();

	virtual void Tick(float DeltaSeconds) override final;
	void InitWeapon(ASanctumCharacter* InOwner);
	void ApplyWeaponDefinition(FName WeaponId, const FERWeaponRow& Row);
	void ApplyComputedStats(const FERComputedStats& Stats);

	void StartFiring();
	void StopFiring();
	void StartReload();

	bool IsReloading() const { return bReloading; }
	float GetReloadProgress() const;
	FName GetWeaponId() const { return CurrentWeaponId; }
	const FERWeaponRow& GetWeaponRow() const { return CurrentWeaponRow; }
	int32 GetPelletCount() const { return CurrentWeaponRow.PelletCount; }
	bool IsFullAuto() const { return CurrentWeaponRow.bFullAuto; }
	int32 GetBulletCount() const { return CurrentBullets; }
	int32 GetMagazineSize() const { return CurrentWeaponRow.MagazineSize + MagazineBonus; }

protected:
	virtual void AttachWeapon(ASanctumCharacter* InOwner) {}
	virtual void ApplyWeaponVisuals(FName WeaponId, const FERWeaponRow& Row) {}
	virtual void PlayReload(float Duration) {}
	virtual void UpdateWeaponPose(float DeltaSeconds) {}
	virtual void PlayShot(ASanctumCharacter* Hero) {}
	virtual void TickWeaponEffects(float DeltaSeconds) {}

	UPROPERTY()
	TObjectPtr<USceneComponent> MuzzlePoint;

	TWeakObjectPtr<ASanctumCharacter> OwnerCharacter;

private:
	void FireShot();
	bool LaunchPellets(ASanctumCharacter& Hero, float PerPelletDamage);

	FName CurrentWeaponId;
	FERWeaponRow CurrentWeaponRow;
	int32 MagazineBonus = 0;
	int32 CurrentBullets = 0;
	bool bIsFiring = false;
	bool bPendingShot = false;
	bool bReloading = false;
	float EffectiveReloadDuration = 0.f;
	float ReloadElapsed = 0.f;
	float FireCooldown = 0.f;
};
