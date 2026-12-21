#pragma once

#include "CoreMinimal.h"
#include "Campaign/ERWeaponCatalog.h"
#include "GameFramework/Actor.h"
#include "SanctumRifle.generated.h"

class ASanctumCharacter;
struct FERComputedStats;
class UAnimInstance;
class UAnimMontage;
class UAnimSequence;
class UPointLightComponent;
class USceneComponent;
class UStaticMeshComponent;

/**
 * 「无天穹」独立全自动步枪（无 Legacy/ShooterWeapon 依赖）。
 */
UCLASS()
class EBBINGRAINBOW_API ASanctumRifle : public AActor
{
	GENERATED_BODY()

public:
	ASanctumRifle();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void InitWeapon(ASanctumCharacter* InOwner);
	/** 按武器注册表行重装配模型部件与数值，并复位弹匣/换弹/后坐状态 */
	void ApplyWeaponDefinition(FName WeaponId, const FERWeaponRow& Row);
	void StartFiring();
	void StopFiring();
	void StartReload();
	void DisableMuzzleLight();
	void ApplyComputedStats(const FERComputedStats& Stats);

	bool IsReloading() const { return bReloading; }
	float GetReloadProgress() const;
	FName GetWeaponId() const { return CurrentWeaponId; }
	const FERWeaponRow& GetWeaponRow() const { return CurrentWeaponRow; }
	int32 GetPelletCount() const { return PelletCount; }
	bool IsFullAuto() const { return bFullAuto; }
	int32 GetBulletCount() const { return CurrentBullets; }
	int32 GetMagazineSize() const { return FMath::Max(1, BaseMagazineSize + MagazineBonus); }
	const TSubclassOf<UAnimInstance>& GetFirstPersonAnimInstanceClass() const { return FirstPersonAnimInstanceClass; }
	const TSubclassOf<UAnimInstance>& GetThirdPersonAnimInstanceClass() const { return ThirdPersonAnimInstanceClass; }

private:
	void FireShot();
	void UpdateReloadPose();
	int32 ReloadMontageID = INDEX_NONE;

	UPROPERTY()
	TObjectPtr<USceneComponent> FirstPersonPivot;

	UPROPERTY()
	TObjectPtr<USceneComponent> ThirdPersonPivot;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> RifleFirstPersonMesh;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> RifleThirdPersonMesh;

	/** Body 之外的附加部件（生成模型的多部件拼装, 静止姿态与 Body 同变换） */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> ExtraFPParts;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> ExtraTPParts;

	UPROPERTY()
	TObjectPtr<USceneComponent> MuzzlePoint;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> MuzzleFlashLight;

	UPROPERTY()
	TObjectPtr<UAnimMontage> FiringMontage;

	UPROPERTY()
	TObjectPtr<UAnimSequence> ReloadAnim;

	UPROPERTY()
	TSubclassOf<UAnimInstance> FirstPersonAnimInstanceClass;

	UPROPERTY()
	TSubclassOf<UAnimInstance> ThirdPersonAnimInstanceClass;

	TWeakObjectPtr<ASanctumCharacter> OwnerCharacter;

	FVector BaseRelLoc = FVector(0.f, 16.f, -10.f);
	FRotator BaseRelRot = FRotator(0.f, 180.f, 0.f);

	FName CurrentWeaponId = TEXT("Rifle_1");
	FERWeaponRow CurrentWeaponRow;

	int32 BaseMagazineSize = 30;
	int32 MagazineBonus = 0;
	int32 CurrentBullets = 30;
	bool bFullAuto = true;
	bool bIsFiring = false;
	float RefireRate = 0.115f;
	float FiringRecoil = -0.22f;
	/** 当前注册行派生的发射参数（ApplyWeaponDefinition 写入） */
	float DamagePerPellet = 24.f;
	int32 PelletCount = 1;
	float SpreadDeg = 0.6f;
	float ProjectileSpeed = 6800.f;

	float ReloadDuration = 1.65f;
	float EffectiveReloadDuration = 1.65f;
	float ReloadElapsed = 0.f;
	bool bReloading = false;

	float FireCooldown = 0.f;
	float KickOffset = 0.f;
	float KickPitch = 0.f;
	float MuzzleFlashTimer = 0.f;
};
