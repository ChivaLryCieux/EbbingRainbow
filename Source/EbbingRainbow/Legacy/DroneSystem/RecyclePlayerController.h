// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Legacy/DroneSystem/RecycleUpgradeTypes.h"
#include "GameFramework/PlayerController.h"
#include "RecyclePlayerController.generated.h"

class UInputMappingContext;
class USpotLightComponent;
class ARecycleJunkActor;
class ARecycleEnemyDrone;

/** Lvl_Recycle 控制器: FPS 射击栈 + 右键标记废料让无人机回收 */
UCLASS()
class EBBINGRAINBOW_API ARecyclePlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ARecyclePlayerController();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;

	ARecycleJunkActor* GetFocusedJunk() const { return FocusedJunk.Get(); }
	ARecycleEnemyDrone* GetFocusedEnemy() const { return FocusedEnemy.Get(); }
	bool IsFlashlightOn() const { return FlashlightMode != ERecycleFlashlightMode::Off; }
	ERecycleFlashlightMode GetFlashlightMode() const { return FlashlightMode; }
	bool IsFlashlightExposing() const;
	float GetFlashlightSpotRadius() const;
	FString GetFlashlightModeLabel() const;
	bool IsStealthCrouched() const { return bStealthCrouched; }

	/** 加载屏期间封锁第一人称输入, 草皮就绪后解锁 */
	void SetDeploymentInputLocked(bool bLocked);
	void SetStockOverlayInput(bool bOverlayOpen);
	void SetMissionFinishedInput(bool bFinished);

private:
	void SetInputContextsActive(bool bActive);
	void EnsureTacticalFlashlight();
	void ApplyFlashlightVisuals();
	void HandleUpgradesChanged();
	void UpdateFocusedJunk();
	void UpdateCameraFeel(float DeltaTime);
	void OnCommandPickup();
	void OnScanPulse();
	void OnInteractBeacon();
	void OnFinishEarly();
	void OnToggleStockMarket();
	void OnToggleFlashlight();
	void OnToggleCrouch();
	void OnHoldCrouchPressed();
	void OnHoldCrouchReleased();

	UFUNCTION()
	void HandleWeaponBulletUpdated(int32 MagazineSize, int32 Bullets);

	UPROPERTY(Transient)
	TObjectPtr<USpotLightComponent> TacticalFlashlight;

	TWeakObjectPtr<ARecycleJunkActor> FocusedJunk;
	TWeakObjectPtr<ARecycleEnemyDrone> FocusedEnemy;
	ERecycleFlashlightMode FlashlightMode = ERecycleFlashlightMode::ColdWhite;
	FDelegateHandle UpgradesChangedHandle;
	bool bStealthCrouched = false;
	float CrouchCameraDip = 0.0f;
	int32 LastObservedBullets = -1;
	bool bInputContextsActive = false;
	bool bDeploymentInputLocked = true;
	bool bStockOverlayOpen = false;
	bool bMissionFinishedInput = false;
	float LastStockClosedTime = -10.0f;

	// 第一人称战术镜头微动（呼吸 / 步态 / 落地缓冲 / 阵风震颤）
	bool bBaseCamCaptured = false;
	FVector BaseCamRelLoc = FVector::ZeroVector;
	FVector CurrentCamOffset = FVector::ZeroVector;
	float StridePhase = 0.0f;
	float BreathPhase = 0.0f;
	float LandingDipOffset = 0.0f;
	bool bWasOnGround = true;

	TSoftObjectPtr<UInputMappingContext> DefaultMappingContext;
	TSoftObjectPtr<UInputMappingContext> MouseLookMappingContext;
	TSoftObjectPtr<UInputMappingContext> WeaponsMappingContext;
};
