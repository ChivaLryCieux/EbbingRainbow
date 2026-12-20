#pragma once

#include "CoreMinimal.h"
#include "Campaign/ERLayerPlayerController.h"
#include "OrbitalPlayerController.generated.h"

/**
 * Custom PlayerController that extends AERLayerPlayerController and bypasses
 * world-Z pitch clamping for unrestricted 6DOF rotation in Zero-G and arbitrary gravity.
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalPlayerController : public AERLayerPlayerController
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void UpdateRotation(float DeltaTime) override;
};
