#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SpineSkeletonAnimationComponent.h"
#include "SpineSkeletonRendererComponent.h"
#include "SpineChibiActor.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSpineChibiHitDelegate, const FSpineEvent&, SpineEvent);

/**
 * Ready-to-use 2D LiveHD Spine Chibi actor for UE 5.8.
 * Wraps USpineSkeletonRendererComponent + USpineSkeletonAnimationComponent
 * with clean Blueprint animation controls, facing flip, and hit event forwarding.
 */
UCLASS(Blueprintable, ClassGroup = (Spine))
class EBBINGRAINBOW_API ASpineChibiActor : public AActor
{
	GENERATED_BODY()

public:
	ASpineChibiActor();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Spine|Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Spine|Components")
	TObjectPtr<USpineSkeletonRendererComponent> SkeletonRenderer;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Spine|Components")
	TObjectPtr<USpineSkeletonAnimationComponent> SkeletonAnimation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spine|Animations")
	FString IdleAnimName = TEXT("idle");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spine|Animations")
	FString MoveAnimName = TEXT("move");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spine|Animations")
	FString AttackAnimName = TEXT("attack");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spine|Animations")
	FString InteractAnimName = TEXT("interact");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spine|Settings", meta = (ClampMin = "0.0"))
	float DefaultMixDuration = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spine|Settings")
	bool bFacingRight = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spine|Settings", meta = (ClampMin = "0.01"))
	float ChibiScale = 0.22f;

	UPROPERTY(BlueprintAssignable, Category = "Spine|Events")
	FOnSpineChibiHitDelegate OnChibiHitEvent;

	UFUNCTION(BlueprintCallable, Category = "Spine|Control")
	void PlayIdle();

	UFUNCTION(BlueprintCallable, Category = "Spine|Control")
	void PlayMove();

	UFUNCTION(BlueprintCallable, Category = "Spine|Control")
	void PlayAttack();

	UFUNCTION(BlueprintCallable, Category = "Spine|Control")
	void PlayInteract();

	UFUNCTION(BlueprintCallable, Category = "Spine|Control")
	void SetFacingRight(bool bRight);

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void HandleSpineAnimationEvent(UTrackEntry* Entry, FSpineEvent Evt);

	void ApplyActorVisualSettings();
};
