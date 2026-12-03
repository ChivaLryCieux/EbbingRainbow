// Copyright Epic Games, Inc. All Rights Reserved.

#include "DroneSystem/RecyclePlayerController.h"

#include "DroneSystem/RecycleGameMode.h"
#include "DroneSystem/RecycleJunkActor.h"
#include "Core/ERLog.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "InputMappingContext.h"
#include "UI/ERStockMarketPanel.h"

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
	SetDeploymentInputLocked(true);
}

void ARecyclePlayerController::SetDeploymentInputLocked(bool bLocked)
{
	const bool bChanged = bDeploymentInputLocked != bLocked;
	bDeploymentInputLocked = bLocked;
	if (bLocked)
	{
		SetInputContextsActive(false);
		// SetIgnoreMoveInput/SetIgnoreLookInput 是堆栈计数; 只有首次锁定时叠加,
		// 否则 BeginPlay 与 HUD 各锁一次会让解锁时残留一层忽略状态。
		if (bChanged)
		{
			SetIgnoreMoveInput(true);
			SetIgnoreLookInput(true);
		}
		bShowMouseCursor = true;
		bEnableClickEvents = true;
		bEnableMouseOverEvents = true;
		CurrentMouseCursor = EMouseCursor::Default;
		FInputModeUIOnly Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(Mode);
	}
	else
	{
		ResetIgnoreMoveInput();
		ResetIgnoreLookInput();
		if (IsStockMarketPanelOpen())
		{
			SetInputContextsActive(false);
			bShowMouseCursor = true;
			bEnableClickEvents = true;
			bEnableMouseOverEvents = true;
			FInputModeGameAndUI Mode;
			Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			Mode.SetHideCursorDuringCapture(false);
			SetInputMode(Mode);
		}
		else
		{
			bShowMouseCursor = false;
			bEnableClickEvents = false;
			bEnableMouseOverEvents = false;
			SetInputMode(FInputModeGameOnly());
			SetInputContextsActive(true);
		}
	}
	if (bChanged)
	{
		UE_LOG(LogERRecycle, Log, TEXT("[RecycleInput] lock=%d moveIgnored=%d lookIgnored=%d contexts=%d cursor=%d"),
			(int32)bLocked, (int32)IsMoveInputIgnored(), (int32)IsLookInputIgnored(), (int32)bInputContextsActive, (int32)bShowMouseCursor);
	}
}

void ARecyclePlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	SetInputContextsActive(!bDeploymentInputLocked && !IsStockMarketPanelOpen());
}

bool ARecyclePlayerController::IsStockMarketPanelOpen() const
{
	return StockMarketPanel && StockMarketPanel->IsPanelOpen();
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
	InputComponent->BindKey(EKeys::Tab, IE_Pressed, this, &ARecyclePlayerController::OnToggleStockMarket);
	InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ARecyclePlayerController::OnCloseStockMarket);
	SetInputContextsActive(!bDeploymentInputLocked && !IsStockMarketPanelOpen());
}

void ARecyclePlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (bDeploymentInputLocked || IsStockMarketPanelOpen())
	{
		FocusedJunk = nullptr;
		return;
	}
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
	const float MaxDistance = 650.0f;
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
	float BestAngleDeg = 18.0f;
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
	if (bDeploymentInputLocked || IsStockMarketPanelOpen()) { return; }
	if (ARecycleGameMode* GM = GetWorld() ? Cast<ARecycleGameMode>(GetWorld()->GetAuthGameMode()) : nullptr)
	{
		GM->CommandPickup(FocusedJunk.Get());
	}
}

void ARecyclePlayerController::OnFinishEarly()
{
	if (bDeploymentInputLocked || IsStockMarketPanelOpen()) { return; }
	if (ARecycleGameMode* GM = GetWorld() ? Cast<ARecycleGameMode>(GetWorld()->GetAuthGameMode()) : nullptr)
	{
		GM->FinishMissionEarly();
	}
}

void ARecyclePlayerController::OnToggleStockMarket()
{
	if (bDeploymentInputLocked) { return; }

	if (!StockMarketPanel)
	{
		StockMarketPanel = CreateWidget<UERStockMarketPanel>(this, UERStockMarketPanel::StaticClass());
		if (!StockMarketPanel) { return; }
		StockMarketPanel->OnPanelClosed.AddUniqueDynamic(this, &ARecyclePlayerController::HandleStockMarketPanelClosed);
		StockMarketPanel->AddToViewport(300);
	}

	if (StockMarketPanel->IsPanelOpen())
	{
		StockMarketPanel->ClosePanel();
	}
	else
	{
		SetInputContextsActive(false);
		bShowMouseCursor = true;
		bEnableClickEvents = true;
		bEnableMouseOverEvents = true;
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Mode.SetHideCursorDuringCapture(false);
		SetInputMode(Mode);
		StockMarketPanel->OpenPanel();
	}
}

void ARecyclePlayerController::OnCloseStockMarket()
{
	if (!IsStockMarketPanelOpen()) { return; }
	if (StockMarketPanel->IsShowingDetail())
	{
		StockMarketPanel->ShowOverview();
	}
	else
	{
		StockMarketPanel->ClosePanel();
	}
}

void ARecyclePlayerController::HandleStockMarketPanelClosed()
{
	if (!bDeploymentInputLocked)
	{
		bShowMouseCursor = false;
		bEnableClickEvents = false;
		bEnableMouseOverEvents = false;
		SetInputMode(FInputModeGameOnly());
		SetInputContextsActive(true);
	}
}
