// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SanctumDispatchActor.generated.h"

class APlayerController;
class UMaterialInterface;
class USceneComponent;
class USphereComponent;
class UStaticMeshComponent;
class UTexture2D;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FOnSanctumDispatchInteract,
	ASanctumDispatchActor*, SourceActor,
	APlayerController*, RequestingController);

/**
 * Hall -> Sanctum dispatch terminal placeholder actor.
 * Displays an architectural slab placeholder in the world; when the player approaches
 * and presses E, opens the cinematic letterbox Sanctum dispatch HUD panel.
 */
UCLASS(Blueprintable, ClassGroup = "EbbingRainbow|Sanctum")
class EBBINGRAINBOW_API ASanctumDispatchActor : public AActor
{
	GENERATED_BODY()

public:
	ASanctumDispatchActor();

	virtual void OnConstruction(const FTransform& Transform) override;

	/** Trigger interaction from the Hall player controller (broadcasts OnInteractRequested). */
	UFUNCTION(BlueprintCallable, Category = "Sanctum|Dispatch")
	void Interact(APlayerController* RequestingController);

	UPROPERTY(BlueprintAssignable, Category = "Sanctum|Dispatch")
	FOnSanctumDispatchInteract OnInteractRequested;

	/** Check whether the player viewpoint is within range and roughly facing this actor. */
	bool IsInteractionCandidate(const FVector& ViewLocation, const FVector& ViewForward, float& OutDistanceSq) const;

	UFUNCTION(BlueprintPure, Category = "Sanctum|Dispatch")
	FText GetInteractionPrompt() const { return InteractionPrompt; }

	UFUNCTION(BlueprintPure, Category = "Sanctum|Dispatch")
	FText GetDialogueText() const { return DialogueText; }

	UFUNCTION(BlueprintPure, Category = "Sanctum|Dispatch")
	FText GetDepartButtonText() const { return DepartButtonText; }

	UFUNCTION(BlueprintPure, Category = "Sanctum|Dispatch")
	UTexture2D* ResolvePortraitTexture() const;

	/** Placeholder rectangular slab dimensions (cm): depth (X), width (Y), height (Z). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sanctum|Dispatch")
	FVector PlaceholderSize = FVector(36.0f, 140.0f, 220.0f);

	/** Optional material override for the placeholder rectangular mesh. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sanctum|Dispatch")
	TObjectPtr<UMaterialInterface> PlaceholderMaterial = nullptr;

	/** Interaction radius (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sanctum|Dispatch", meta = (ClampMin = "40.0", Units = "cm"))
	float InteractionRadius = 320.0f;

	/** Minimum horizontal view dot product (1=dead-on, 0=180 deg). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sanctum|Dispatch", meta = (ClampMin = "-1.0", ClampMax = "1.0"))
	float MinViewDot = 0.25f;

	/** Distance below which facing dot check is bypassed (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sanctum|Dispatch", meta = (ClampMin = "0.0", Units = "cm"))
	float CloseRangeOverride = 150.0f;

	/** Prompt shown in first-person Hall HUD. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sanctum|Dispatch")
	FText InteractionPrompt = INVTEXT("E · 接驳无天穹");

	/** Dialogue line displayed inside the cinematic bottom bar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sanctum|Dispatch")
	FText DialogueText = INVTEXT("准备好出发了吗？");

	/** Action button label aligned to the right of the dialogue line. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sanctum|Dispatch")
	FText DepartButtonText = INVTEXT("出发");

	/** Portrait texture displayed in the center of the cinematic dispatch frame. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sanctum|Dispatch")
	TSoftObjectPtr<UTexture2D> PortraitTexture;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> PlaceholderMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USphereComponent> InteractionSphere;

private:
	void ApplyPlaceholderTransformAndMaterial();
};
