#include "Orbital/OrbitalPlayerController.h"
#include "Orbital/OrbitalCharacter.h"
#include "Camera/PlayerCameraManager.h"

void AOrbitalPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (PlayerCameraManager)
	{
		PlayerCameraManager->ViewPitchMin = -179.9f;
		PlayerCameraManager->ViewPitchMax = 179.9f;
		PlayerCameraManager->ViewRollMin = -179.9f;
		PlayerCameraManager->ViewRollMax = 179.9f;
	}
}

void AOrbitalPlayerController::UpdateRotation(float DeltaTime)
{
	if (AOrbitalCharacter* Hero = Cast<AOrbitalCharacter>(GetPawn()))
	{
		const float YawDeg = RotationInput.Yaw;
		const float PitchDeg = RotationInput.Pitch;
		const float RollDeg = RotationInput.Roll;
		RotationInput = FRotator::ZeroRotator;

		if (!IsLookInputIgnored() && !bShowMouseCursor)
		{
			Hero->ApplyLookDelta(YawDeg, PitchDeg, RollDeg);
		}
		SetControlRotation(Hero->GetViewQuat().Rotator());
		return;
	}

	Super::UpdateRotation(DeltaTime);
}
