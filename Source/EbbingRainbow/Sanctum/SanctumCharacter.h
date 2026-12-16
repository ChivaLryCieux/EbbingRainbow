#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "SanctumCharacter.generated.h"

class ASanctumRifle;
class UAnimInstance;
class UAnimMontage;
class UCameraComponent;
class UInputAction;
class USkeletalMeshComponent;
struct FInputActionValue;

/**
 * 「无天穹」独立第一人称角色（无 Legacy/Hall 依赖）。
 */
UCLASS()
class EBBINGRAINBOW_API ASanctumCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ASanctumCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	void DoStartFiring();
	void DoStopFiring();
	void DoReload();
	void SetSprinting(bool bSprint);

	FVector GetWeaponTargetLocation() const;
	void PlayFiringMontage(UAnimMontage* Montage);
	virtual void AddWeaponRecoil(float Recoil);
	void BindFirstPersonAnimRefs();

	ASanctumRifle* GetSanctumRifle() const { return EquippedRifle; }
	UCameraComponent* GetFirstPersonCameraComponent() const { return FirstPersonCameraComponent; }
	USkeletalMeshComponent* GetFirstPersonMesh() const { return FirstPersonMesh; }
	bool IsSprinting() const { return bSprinting; }

protected:
	bool CanFireWeapon() const;
	virtual void DoAim(float Yaw, float Pitch);
	virtual void DoMove(float Right, float Forward);
	virtual void DoJumpStart();
	virtual void DoJumpEnd();
	void DoSprintStart() { SetSprinting(true); }
	void DoSprintEnd() { SetSprinting(false); }
	virtual void UpdateMovementFeedback(float DeltaSeconds);

	bool bSprinting = false;
	float WalkSpeed = 620.0f;
	float SprintSpeed = 1120.0f;
	float BaseFOV = 94.0f;
	float SprintFOV = 102.0f;
	float MaxAimDistance = 10000.0f;

private:
	void MoveInput(const FInputActionValue& Value);
	void LookInput(const FInputActionValue& Value);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USkeletalMeshComponent> FirstPersonMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCameraComponent> FirstPersonCameraComponent;

	UPROPERTY()
	TObjectPtr<UInputAction> JumpAction;

	UPROPERTY()
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY()
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY()
	TObjectPtr<UInputAction> MouseLookAction;

	UPROPERTY()
	TObjectPtr<UInputAction> FireAction;

	UPROPERTY()
	TObjectPtr<UInputAction> SprintAction;

	UPROPERTY()
	TObjectPtr<ASanctumRifle> EquippedRifle;

	TWeakObjectPtr<UAnimInstance> LastBoundFPAnim;
};
