// Copyright Epic Games, Inc. All Rights Reserved.

#include "DroneSystem/RecyclePlayerController.h"

#include "DroneSystem/RecycleGameMode.h"
#include "DroneSystem/RecycleJunkActor.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "InputMappingContext.h"

ARecyclePlayerController::ARecyclePlayerController()
{
	bShowMouseCursor = false;
	bEnableClickEvents = false;
	bEnableMouseOverEvents = false;
	DefaultMappingContext = TSoftObjectPtr<UInputMappingContext>(
		FSoftObjectPath(TEXT("/Game/Input/IMC_Default.IMC_Default")));
	MouseLookMappingContext = TSoftObjectPtr<UInputMappingContext>(
		FSoftObjectPath(TEXT("/Game/Input/IMC_MouseLook.IMC_MouseLook")));
	WeaponsMappingContext = TSoftObjectPtr<UInputMappingContext>(
		FSoftObjectPath(TEXT("/Game/Variant_Shooter/Input/IMC_Weapons.IMC_Weapons")));
}

void ARecyclePlayerController::BeginPlay()
{
	Super::BeginPlay();
	SetInputMode(FInputModeGameOnly());
	bShowMouseCursor = false;
	SetInputContextsActive(true);
}

void ARecyclePlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	SetInputContextsActive(true);
}

void ARecyclePlayerController::SetInputContextsActive(bool bActive)
{
	if (bInputContextsActive == bActive || !IsLocalPlayerController()) { return; }
	UEnhancedInputLocalPlayerSubsystem* Subsystem =
		ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
	if (!Subsystem) { return; }

	for (const TSoftObjectPtr<UInputMappingContext>& Ctx : { DefaultMappingContext, MouseLookMappingContext, WeaponsMappingContext })
	{
		if (bActive)
		{
			if (UInputMappingContext* MC = Ctx.LoadSynchronous()) { Subsystem->AddMappingContext(MC, 0); }
		}
		else if (UInputMappingContext* MC = Ctx.Get())
		{
			Subsystem->RemoveMappingContext(MC);
		}
	}
	bInputContextsActive = bActive;
}

void ARecyclePlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (!InputComponent) { return; }
	InputComponent->BindKey(EKeys::E, IE_Pressed, this, &ARecyclePlayerController::OnCommandPickup);
	InputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &ARecyclePlayerController::OnCommandPickup);
	InputComponent->BindKey(EKeys::G, IE_Pressed, this, &ARecyclePlayerController::OnRecallDrones);
	InputComponent->BindKey(EKeys::M, IE_Pressed, this, &ARecyclePlayerController::OnFinishEarly);
	SetInputContextsActive(true);
}

void ARecyclePlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	UpdateFocusedJunk();
}

void ARecyclePlayerController::UpdateFocusedJunk()
{
	FocusedJunk = nullptr;
	FVector ViewLoc;
	FRotator ViewRot;
	GetPlayerViewPoint(ViewLoc, ViewRot);
	const FVector End = ViewLoc + ViewRot.Vector() * 12500.0f;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RecyclePickupFocus), false);
	Params.AddIgnoredActor(GetPawn());
	if (GetWorld() && GetWorld()->LineTraceSingleByChannel(Hit, ViewLoc, End, ECC_Visibility, Params))
	{
		FocusedJunk = Cast<ARecycleJunkActor>(Hit.GetActor());
	}
}

void ARecyclePlayerController::OnCommandPickup()
{
	if (ARecycleGameMode* GM = GetWorld() ? Cast<ARecycleGameMode>(GetWorld()->GetAuthGameMode()) : nullptr)
	{
		GM->CommandPickup(FocusedJunk.Get());
	}
}

void ARecyclePlayerController::OnRecallDrones()
{
	if (ARecycleGameMode* GM = GetWorld() ? Cast<ARecycleGameMode>(GetWorld()->GetAuthGameMode()) : nullptr)
	{
		GM->CommandRecallDrones();
	}
}

void ARecyclePlayerController::OnFinishEarly()
{
	if (ARecycleGameMode* GM = GetWorld() ? Cast<ARecycleGameMode>(GetWorld()->GetAuthGameMode()) : nullptr)
	{
		GM->FinishMissionEarly();
	}
}
