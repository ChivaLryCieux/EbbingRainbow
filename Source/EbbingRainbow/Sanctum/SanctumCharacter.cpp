#include "Sanctum/SanctumCharacter.h"
#include "Sanctum/SanctumGameMode.h"
#include "Sanctum/SanctumRifle.h"
#include "Camera/CameraComponent.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

ASanctumCharacter::ASanctumCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	StartingWeaponClasses.Reset();
	StartingWeaponClasses.Add(ASanctumRifle::StaticClass());

	WalkSpeed = 620.0f;
	SprintSpeed = 1120.0f;
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->MaxWalkSpeed = WalkSpeed;
	}
}

void ASanctumCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		if (FireAction)
		{
			EnhancedInput->BindAction(FireAction, ETriggerEvent::Started, this, &ALegionCommanderCharacter::DoStartFiring);
			EnhancedInput->BindAction(FireAction, ETriggerEvent::Completed, this, &ALegionCommanderCharacter::DoStopFiring);
		}
		if (SwitchWeaponAction)
		{
			EnhancedInput->BindAction(SwitchWeaponAction, ETriggerEvent::Triggered, this, &ALegionCommanderCharacter::DoSwitchWeapon);
		}
	}

	if (PlayerInputComponent)
	{
		PlayerInputComponent->BindKey(EKeys::LeftShift, IE_Pressed, this, &ASanctumCharacter::DoSprintStart);
		PlayerInputComponent->BindKey(EKeys::LeftShift, IE_Released, this, &ASanctumCharacter::DoSprintEnd);
		PlayerInputComponent->BindKey(EKeys::RightShift, IE_Pressed, this, &ASanctumCharacter::DoSprintStart);
		PlayerInputComponent->BindKey(EKeys::RightShift, IE_Released, this, &ASanctumCharacter::DoSprintEnd);
	}
}

void ASanctumCharacter::SetSprinting(bool bSprint)
{
	const APlayerController* PC = GetController<APlayerController>();
	const bool bShiftHeld = PC && (PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift));
	// Ignore spurious Completed from IA_Sprint's InputTriggerPressed when Shift is still held.
	if (!bSprint && bShiftHeld)
	{
		return;
	}

	const bool bBlocked = PC && (PC->IsMoveInputIgnored() || PC->bShowMouseCursor);
	bSprinting = bSprint && !bBlocked;
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->MaxWalkSpeed = bSprinting ? SprintSpeed : WalkSpeed;
	}
}

void ASanctumCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (const APlayerController* PC = GetController<APlayerController>())
	{
		const bool bShiftDown = PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift);
		const bool bBlocked = PC->IsMoveInputIgnored() || PC->bShowMouseCursor;
		const bool bWantSprint = bShiftDown && !bBlocked;
		if (bSprinting != bWantSprint)
		{
			bSprinting = bWantSprint;
			if (UCharacterMovementComponent* Move = GetCharacterMovement())
			{
				Move->MaxWalkSpeed = bSprinting ? SprintSpeed : WalkSpeed;
			}
		}
	}

	if (UCameraComponent* Cam = GetFirstPersonCameraComponent())
	{
		const bool bMovingFast = bSprinting && GetVelocity().SizeSquared2D() > FMath::Square(200.0f);
		const float TargetFOV = bMovingFast ? SprintFOV : BaseFOV;
		Cam->SetFieldOfView(FMath::FInterpTo(Cam->FieldOfView, TargetFOV, DeltaSeconds, 10.0f));
	}
}

bool ASanctumCharacter::CanFireWeapon() const
{
	const APlayerController* PC = GetController<APlayerController>();
	if (PC && PC->bShowMouseCursor)
	{
		return false;
	}
	if (const ASanctumGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ASanctumGameMode>() : nullptr)
	{
		return GM->IsCombatActive();
	}
	return Super::CanFireWeapon();
}

void ASanctumCharacter::DoReload()
{
	if (ASanctumRifle* Rifle = GetSanctumRifle())
	{
		Rifle->StartReload();
	}
}

ASanctumRifle* ASanctumCharacter::GetSanctumRifle() const
{
	return Cast<ASanctumRifle>(GetCurrentWeapon());
}
