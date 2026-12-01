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
	InputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &ARecyclePlayerController::OnCommandPickup);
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
	UWorld* World = GetWorld();
	if (!World) { return; }

	FVector ViewLoc;
	FRotator ViewRot;
	GetPlayerViewPoint(ViewLoc, ViewRot);
	const FVector ViewDir = ViewRot.Vector();
	const float MaxDistance = 12500.0f;
	const FVector End = ViewLoc + ViewDir * MaxDistance;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RecyclePickupFocus), false);
	Params.AddIgnoredActor(GetPawn());
	if (World->LineTraceSingleByChannel(Hit, ViewLoc, End, ECC_Visibility, Params))
	{
		FocusedJunk = Cast<ARecycleJunkActor>(Hit.GetActor());
		if (FocusedJunk.IsValid()) { return; }
	}

	ARecycleGameMode* GM = Cast<ARecycleGameMode>(World->GetAuthGameMode());
	if (!GM) { return; }

	ARecycleJunkActor* BestJunk = nullptr;
	float BestAngleDeg = 4.0f;
	for (ARecycleJunkActor* Junk : GM->GetJunkItems())
	{
		if (!Junk || !Junk->IsAvailableForPickup()) { continue; }
		const FVector ToJunk = Junk->GetActorLocation() - ViewLoc;
		const float Distance = ToJunk.Size();
		if (Distance > MaxDistance || Distance <= KINDA_SMALL_NUMBER) { continue; }

		const float AngleDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(ViewDir, ToJunk / Distance), -1.0f, 1.0f)));
		if (AngleDeg > BestAngleDeg) { continue; }

		FHitResult OcclusionHit;
		FCollisionQueryParams OcclusionParams(SCENE_QUERY_STAT(RecyclePickupAssist), false);
		OcclusionParams.AddIgnoredActor(GetPawn());
		OcclusionParams.AddIgnoredActor(Junk);
		if (World->LineTraceSingleByChannel(OcclusionHit, ViewLoc, Junk->GetActorLocation(), ECC_WorldStatic, OcclusionParams)) { continue; }

		BestAngleDeg = AngleDeg;
		BestJunk = Junk;
	}
	FocusedJunk = BestJunk;
}

void ARecyclePlayerController::OnCommandPickup()
{
	if (ARecycleGameMode* GM = GetWorld() ? Cast<ARecycleGameMode>(GetWorld()->GetAuthGameMode()) : nullptr)
	{
		GM->CommandPickup(FocusedJunk.Get());
	}
}

void ARecyclePlayerController::OnFinishEarly()
{
	if (ARecycleGameMode* GM = GetWorld() ? Cast<ARecycleGameMode>(GetWorld()->GetAuthGameMode()) : nullptr)
	{
		GM->FinishMissionEarly();
	}
}
