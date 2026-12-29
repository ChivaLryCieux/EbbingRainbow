#pragma once

#include "CoreMinimal.h"
#include "Sanctum/Combat/SanctumProjectileWeapon.h"
#include "SanctumRifle.generated.h"

class UAnimInstance;
class UAnimMontage;
class UAnimSequence;
class UPointLightComponent;
class UStaticMeshComponent;

/** 装配武器表中的第一、第三人称模型，驱动手臂动画、枪口光和活动件。 */
UCLASS()
class EBBINGRAINBOW_API ASanctumRifle : public ASanctumProjectileWeapon
{
	GENERATED_BODY()

public:
	ASanctumRifle();
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void DisableMuzzleLight();
	const TSubclassOf<UAnimInstance>& GetFirstPersonAnimInstanceClass() const { return FirstPersonAnimInstanceClass; }
	const TSubclassOf<UAnimInstance>& GetThirdPersonAnimInstanceClass() const { return ThirdPersonAnimInstanceClass; }

private:
	virtual void AttachWeapon(ASanctumCharacter* InOwner) override;
	virtual void ApplyWeaponVisuals(FName WeaponId, const FERWeaponRow& Row) override;
	virtual void PlayReload(float Duration) override;
	virtual void UpdateWeaponPose(float DeltaSeconds) override;
	virtual void PlayShot(ASanctumCharacter* Hero) override;
	virtual void TickWeaponEffects(float DeltaSeconds) override;
	void ResetReloadPose();
	void UpdateReloadPose();
	int32 ReloadMontageID = INDEX_NONE;
	TWeakObjectPtr<class USkeletalMeshComponent> BoundFPMesh;
	FDelegateHandle BoneTransformsFinalizedHandle;

	UPROPERTY()
	TObjectPtr<USceneComponent> FirstPersonPivot;

	UPROPERTY()
	TObjectPtr<USceneComponent> ThirdPersonPivot;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> RifleFirstPersonMesh;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> RifleThirdPersonMesh;

	/** 附件相对枪身装配，两套视角按相同顺序配对。 */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> ExtraFPParts;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> ExtraTPParts;

	struct FRotatingPart
	{
		int32 PartIndex;
		FVector Pivot;
		FVector Axis;
		double RadiansPerSecond;
		double Angle = 0.0;
	};
	TArray<FRotatingPart> RotatingParts;
	double OrbitBoost = 0.0;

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

	FVector BaseRelLoc = FVector(0.f, 16.f, -10.f);
	FRotator BaseRelRot = FRotator(0.f, 180.f, 0.f);

	float KickOffset = 0.f;
	float KickPitch = 0.f;
	float MuzzleFlashTimer = 0.f;
};
