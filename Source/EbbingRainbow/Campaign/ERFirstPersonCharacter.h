#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "ERFirstPersonCharacter.generated.h"

class UAnimInstance;
class UCameraComponent;
class UInputAction;
class USkeletalMeshComponent;
struct FInputActionValue;

/**
 * 共通第一人称移动与视角底座（零战斗、零 Legacy 依赖）：
 * 同时为局外备战大厅 AHallFirstPersonCharacter 与局内战斗角色 ASanctumCharacter / AOrbitalCharacter 提供一致的
 * Manny 第一人称手臂、相机、Enhanced Input 移动/视角/跳跃/疾跑与动态 FOV 反馈。
 */
UCLASS(Abstract)
class EBBINGRAINBOW_API AERFirstPersonCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AERFirstPersonCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	void SetSprinting(bool bSprint);
	void DoSprintStart() { SetSprinting(true); }
	void DoSprintEnd() { SetSprinting(false); }
	void BindFirstPersonAnimRefs();

	virtual void DoStopFiring() {}
	virtual void DoReload() {}
	virtual class UERHealthComponent* GetHealthComponent() const { return nullptr; }
	virtual bool GetWeaponHUDState(bool& bOutReloading, float& OutReloadProgress, int32& OutBullets, int32& OutMagazineSize) const { return false; }

	UCameraComponent* GetFirstPersonCameraComponent() const { return FirstPersonCameraComponent; }
	USkeletalMeshComponent* GetFirstPersonMesh() const { return FirstPersonMesh; }
	bool IsSprinting() const { return bSprinting; }

protected:
	virtual bool IsFirstPersonInputBlocked() const;
	virtual void DoAim(float Yaw, float Pitch);
	virtual void DoMove(float Right, float Forward);
	virtual void DoJumpStart();
	virtual void DoJumpEnd();
	virtual void UpdateMovementFeedback(float DeltaSeconds);

	void MoveInput(const FInputActionValue& Value);
	void LookInput(const FInputActionValue& Value);

	bool bSprinting = false;
	float WalkSpeed = 620.0f;
	float SprintSpeed = 1120.0f;
	float MoveSpeedMultiplier = 1.0f;
	float BaseFOV = 94.0f;
	float SprintFOV = 102.0f;

	UPROPERTY()
	TObjectPtr<UInputAction> JumpAction;

	UPROPERTY()
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY()
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY()
	TObjectPtr<UInputAction> MouseLookAction;

	UPROPERTY()
	TObjectPtr<UInputAction> SprintAction;

private:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USkeletalMeshComponent> FirstPersonMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCameraComponent> FirstPersonCameraComponent;

	TWeakObjectPtr<UAnimInstance> LastBoundFPAnim;
};
