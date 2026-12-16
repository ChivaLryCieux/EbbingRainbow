#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "OrbitalPlayerController.generated.h"

/**
 * Custom PlayerController that bypasses world-Z pitch clamping so the player
 * has unrestricted 6DOF rotation in Zero-G and arbitrary gravity orientations.
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void UpdateRotation(float DeltaTime) override;
};
