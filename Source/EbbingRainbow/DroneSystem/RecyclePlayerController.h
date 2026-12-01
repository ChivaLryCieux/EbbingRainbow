// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "RecyclePlayerController.generated.h"

class UInputMappingContext;
class ARecycleJunkActor;

/** Lvl_Recycle 控制器: FPS 射击栈 + E/右键标记废料让无人机回收 */
UCLASS()
class EBBINGRAINBOW_API ARecyclePlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ARecyclePlayerController();

	virtual void BeginPlay() override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;

	ARecycleJunkActor* GetFocusedJunk() const { return FocusedJunk.Get(); }

private:
	void SetInputContextsActive(bool bActive);
	void UpdateFocusedJunk();
	void OnCommandPickup();
	void OnRecallDrones();
	void OnFinishEarly();

	TWeakObjectPtr<ARecycleJunkActor> FocusedJunk;
	bool bInputContextsActive = false;

	TSoftObjectPtr<UInputMappingContext> DefaultMappingContext;
	TSoftObjectPtr<UInputMappingContext> MouseLookMappingContext;
	TSoftObjectPtr<UInputMappingContext> WeaponsMappingContext;
};
