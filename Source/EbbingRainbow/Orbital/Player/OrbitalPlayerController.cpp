#include "Orbital/Player/OrbitalPlayerController.h"
#include "Components/InputComponent.h"
#include "Orbital/Mode/OrbitalGameMode.h"
#include "Orbital/Player/OrbitalCharacter.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"

AOrbitalPlayerController::AOrbitalPlayerController()
{
	// 暂停菜单打开时世界已 SetGamePaused(true)，仍需更新 PlayerController 才能收到 Esc。
	bShouldPerformFullTickWhenPaused = true;
}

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

void AOrbitalPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (InputComponent)
	{
		// GameAndUI 暂停态也走 PlayerController 的按键绑定，配合 bExecuteWhenPaused 恢复游戏。
		InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AOrbitalPlayerController::OnEscapePressed).bExecuteWhenPaused = true;
	}
}

void AOrbitalPlayerController::SetFrontEndInputMode(bool bStopMovement)
{
	SetMovementPaused(true, TEXT("FrontEnd"), bStopMovement);
	bShowMouseCursor = true;
	bEnableClickEvents = true;
	bEnableMouseOverEvents = true;
	CurrentMouseCursor = EMouseCursor::Default;
	FInputModeGameAndUI Mode;
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Mode.SetHideCursorDuringCapture(false);
	SetInputMode(Mode);
}

void AOrbitalPlayerController::OnEscapePressed()
{
	if (AOrbitalGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AOrbitalGameMode>() : nullptr)
	{
		GM->HandleEscapeRequest(this);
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

		if (!IsPaused() && !IsLookInputIgnored() && !bShowMouseCursor)
		{
			Hero->ApplyLookDelta(YawDeg, PitchDeg, RollDeg);
		}
		SetControlRotation(Hero->GetViewQuat().Rotator());
		return;
	}

	Super::UpdateRotation(DeltaTime);
}
