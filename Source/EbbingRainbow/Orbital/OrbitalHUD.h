#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "OrbitalHUD.generated.h"

/**
 * Outer Wilds-inspired 6DOF flight telemetry, gravity status banner, velocity vector
 * indicators, weapon readout, and target counter for Lvl_Orbital.
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
};
