#include "Legacy/Hall/HallPlayerController.h"
#include "Components/InputComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "Core/ERLog.h"
#include "Legacy/Campaign/GalacticCampaignSubsystem.h"
#include "Core/ERDebug.h"
#include "Legacy/DroneSystem/RecycleStashSubsystem.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "Legacy/Legion/UI/LegionDeployScreen.h"
#include "Components/WidgetInteractionComponent.h"
#include "Legacy/Hall/HallCameraPawn.h"
#include "Legacy/Hall/HallConsoleActor.h"
#include "Legacy/Hall/HallDiegeticScreenActor.h"
#include "Legacy/Hall/HallPhysicsPickup.h"
#include "Legacy/Hall/HallResourceMachine.h"
#include "Legacy/Hall/HallFirstPersonCharacter.h"
#include "Legacy/Hall/HallHUD.h"
#include "Legacy/Hall/HallStockpileActor.h"
#include "GameFramework/GameModeBase.h"
#include "InputMappingContext.h"
#include "PhysicsEngine/PhysicsHandleComponent.h"
#include "Legacy/RelicDeck/RelicGoBoardActor.h"
#include "Legacy/Hall/SanctumCharacterSelectActor.h"
#include "Legacy/Hall/SanctumDispatchActor.h"
#include "Campaign/ERLoadingScreen.h"
#include "Campaign/ERRunSubsystem.h"
#include "Components/BoxComponent.h"
#include "Kismet/GameplayStatics.h"
#include "UI/FrontEnd/ERHallHUD.h"
#include "Legacy/UI/Stock/ERStockMarketPanel.h"

AHallPlayerController::AHallPlayerController()
{
	PhysicsHandle = CreateDefaultSubobject<UPhysicsHandleComponent>(TEXT("PhysicsHandle"));
	PhysicsHandle->LinearStiffness = 1500.0f;
	PhysicsHandle->LinearDamping = 200.0f;
	PhysicsHandle->AngularStiffness = 1500.0f;
	PhysicsHandle->AngularDamping = 500.0f;
	PhysicsHandle->InterpolationSpeed = 25.0f;

	WidgetInteractor = CreateDefaultSubobject<UWidgetInteractionComponent>(TEXT("WidgetInteractor"));
	WidgetInteractor->InteractionSource = EWidgetInteractionSource::Mouse;
	WidgetInteractor->InteractionDistance = 1200.0f;
	WidgetInteractor->TraceChannel = ECC_Visibility;
	WidgetInteractor->bEnableHitTesting = true;
	WidgetInteractor->bShowDebug = false;
	WidgetInteractor->bAutoActivate = false;
	WidgetInteractor->VirtualUserIndex = 0;
	WidgetInteractor->PointerIndex = 0;

	bShowMouseCursor = true;
	bEnableClickEvents = true;
	bEnableMouseOverEvents = true;

	// 与 Lvl_Legion 指挥官共用基础移动/鼠标视角上下文; 大厅不加载 IMC_Weapons。
	DefaultMappingContext = TSoftObjectPtr<UInputMappingContext>(
		FSoftObjectPath(TEXT("/Game/Input/IMC_Default.IMC_Default")));
	MouseLookMappingContext = TSoftObjectPtr<UInputMappingContext>(
		FSoftObjectPath(TEXT("/Game/Input/IMC_MouseLook.IMC_MouseLook")));
}

void AHallPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (PlayerCameraManager)
	{
		PlayerCameraManager->ViewPitchMin = -82.0f;
		PlayerCameraManager->ViewPitchMax = 82.0f;
	}

	if (ER::Debug::IsHallShowcase())
	{
		SetShowMouseCursor(true);
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Mode.SetHideCursorDuringCapture(false);
		SetInputMode(Mode);
		return;
	}

	// 战后或箱庭返回大厅时跳过标题直接落地第一人称。
	UGalacticCampaignSubsystem* Campaign = UGalacticCampaignSubsystem::Get(this);
	const AGameModeBase* GM = GetWorld() ? GetWorld()->GetAuthGameMode() : nullptr;
	const bool bDirectFP = GM && UGameplayStatics::HasOption(GM->OptionsString, TEXT("DirectFP"));
	if (bDirectFP || (Campaign && Campaign->IsCampaignSessionActive()))
	{
		EnterFirstPerson();
	}
	else
	{
		ApplyTitleInputMode();
		ApplyMenuCamera(false);
	}
}

void AHallPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	DropHeldPickupGently();

	if (Cast<AHallFirstPersonCharacter>(InPawn))
	{
		if (bFirstPersonActive)
		{
			ApplyFirstPersonInputMode();
		}
		else
		{
			ApplyTitleInputMode();
		}
		return;
	}

	if (AHallCameraPawn* PawnCam = Cast<AHallCameraPawn>(InPawn))
	{
		SetViewTarget(PawnCam);
		SetControlRotation(PawnCam->GetActorRotation());
		SetShowMouseCursor(true);
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Mode.SetHideCursorDuringCapture(false);
		SetInputMode(Mode);
	}
}

void AHallPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (!InputComponent) { return; }

	InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AHallPlayerController::OnKeyEscape);
	InputComponent->BindKey(EKeys::F, IE_Pressed, this, &AHallPlayerController::OnKeyInteract);
	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AHallPlayerController::OnLeftMousePressed);
	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Released, this, &AHallPlayerController::OnLeftMouseReleased);
	InputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &AHallPlayerController::OnRightMousePressed);
	InputComponent->BindKey(EKeys::E, IE_Pressed, this, &AHallPlayerController::OnBoardSandboxFlip);
	InputComponent->BindKey(EKeys::G, IE_Pressed, this, &AHallPlayerController::OnBoardSandboxRotate);
	InputComponent->BindKey(EKeys::C, IE_Pressed, this, &AHallPlayerController::OnBoardSandboxClear);
	InputComponent->BindKey(EKeys::Tab, IE_Pressed, this, &AHallPlayerController::OnBoardSandboxPreset);
	InputComponent->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &AHallPlayerController::OnMouseWheelUp);
	InputComponent->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &AHallPlayerController::OnMouseWheelDown);
	InputComponent->BindKey(EKeys::L, IE_Pressed, this, &AHallPlayerController::OnOpenRelicDeckPrototype);
}

bool AHallPlayerController::IsAnyHallPanelOpen() const
{
	if (ActiveScreen.IsValid() || ActiveGoBoard.IsValid())
	{
		return true;
	}
	if (const AHallHUD* HallHUD = Cast<AHallHUD>(GetHUD()))
	{
		return HallHUD->IsGalacticPanelOpen()
			|| HallHUD->IsPersonnelPanelOpen()
			|| HallHUD->IsRelicDeckPanelOpen()
			|| HallHUD->IsSanctumDispatchPanelOpen()
			|| HallHUD->IsCharacterSelectPanelOpen();
	}
	return false;
}

void AHallPlayerController::EnterFirstPerson()
{
	if (ER::Debug::IsHallShowcase() || bFirstPersonActive) { return; }
	bFirstPersonActive = true;

	if (AHallHUD* HallHUD = Cast<AHallHUD>(GetHUD()))
	{
		if (UERHallHUD* HallWidget = HallHUD->GetHallWidget())
		{
			HallWidget->EnterFirstPersonMode();
		}
	}

	ApplyFirstPersonInputMode();
	if (APawn* ControlledPawn = GetPawn())
	{
		SetViewTargetWithBlend(ControlledPawn, 0.55f, EViewTargetBlendFunction::VTBlend_EaseInOut, 1.5f);
	}
	UpdateInputContextState();
}

void AHallPlayerController::ReturnToTitleMenu()
{
	if (ER::Debug::IsHallShowcase() || !bFirstPersonActive) { return; }
	if (ActiveScreen.IsValid())
	{
		if (WidgetInteractor) { WidgetInteractor->Deactivate(); }
		ActiveScreen->SetFocused(false, nullptr);
		ActiveScreen = nullptr;
		if (APawn* ControlledPawn = GetPawn())
		{
			ControlledPawn->SetActorHiddenInGame(false);
			ControlledPawn->SetActorEnableCollision(true);
		}
	}
	if (ActiveGoBoard.IsValid())
	{
		ActiveGoBoard->SetFocused(false, nullptr);
		ActiveGoBoard = nullptr;
		if (APawn* ControlledPawn = GetPawn())
		{
			ControlledPawn->SetActorHiddenInGame(false);
			ControlledPawn->SetActorEnableCollision(true);
		}
	}
	bFirstPersonActive = false;

	DropHeldPickupGently();
	ClearInteractionFocus();
	if (AHallHUD* HallHUD = Cast<AHallHUD>(GetHUD()))
	{
		if (HallHUD->IsSanctumDispatchPanelOpen())
		{
			HallHUD->CloseSanctumDispatchPanel();
		}
		if (UERHallHUD* HallWidget = HallHUD->GetHallWidget())
		{
			HallWidget->ShowTitleMenu();
		}
	}

	ApplyTitleInputMode();
	ApplyMenuCamera(true);
	UpdateInputContextState();
}

void AHallPlayerController::EnterDiegeticScreen(AHallDiegeticScreenActor* Screen)
{
	if (!Screen || ActiveScreen.Get() == Screen) { return; }
	if (!bFirstPersonActive)
	{
		EnterFirstPerson();
	}

	DropHeldPickupGently();
	ClearInteractionFocus();
	ActiveScreen = Screen;
	Screen->SetFocused(true, this);

	// 推镜至终端正前方时临时隐藏第一人称躯体并关闭其碰撞, 防止角色网格遮挡 3D 屏幕画面与鼠标射线
	if (APawn* ControlledPawn = GetPawn())
	{
		ControlledPawn->SetActorHiddenInGame(true);
		ControlledPawn->SetActorEnableCollision(false);
	}

	if (AHallHUD* HallHUD = Cast<AHallHUD>(GetHUD()))
	{
		if (UERHallHUD* HallWidget = HallHUD->GetHallWidget())
		{
			HallWidget->SetDiegeticFocusMode(true);
		}
	}

	SetViewTargetWithBlend(Screen, 0.35f, EViewTargetBlendFunction::VTBlend_Cubic, 2.0f);
	if (WidgetInteractor)
	{
		WidgetInteractor->Activate(true);
	}
	ApplyTitleInputMode();
	UpdateInputContextState();
}

void AHallPlayerController::ExitDiegeticScreen()
{
	if (!ActiveScreen.IsValid()) { return; }
	if (WidgetInteractor)
	{
		WidgetInteractor->Deactivate();
	}
	ActiveScreen->SetFocused(false, nullptr);
	ActiveScreen = nullptr;

	if (AHallHUD* HallHUD = Cast<AHallHUD>(GetHUD()))
	{
		if (UERHallHUD* HallWidget = HallHUD->GetHallWidget())
		{
			HallWidget->SetDiegeticFocusMode(false);
		}
	}

	if (bFirstPersonActive)
	{
		ApplyFirstPersonInputMode();
		if (APawn* ControlledPawn = GetPawn())
		{
			ControlledPawn->SetActorHiddenInGame(false);
			ControlledPawn->SetActorEnableCollision(true);
			SetViewTargetWithBlend(ControlledPawn, 0.35f, EViewTargetBlendFunction::VTBlend_Cubic, 2.0f);
		}
	}
	UpdateInputContextState();
}

void AHallPlayerController::EnterDiegeticGoBoard(ARelicGoBoardActor* Board)
{
	if (!Board || ActiveGoBoard.Get() == Board) { return; }
	if (!bFirstPersonActive)
	{
		EnterFirstPerson();
	}

	DropHeldPickupGently();
	ClearInteractionFocus();
	ActiveGoBoard = Board;
	Board->SetFocused(true, this);

	if (APawn* ControlledPawn = GetPawn())
	{
		ControlledPawn->SetActorHiddenInGame(true);
		ControlledPawn->SetActorEnableCollision(false);
	}

	if (AHallHUD* HallHUD = Cast<AHallHUD>(GetHUD()))
	{
		if (UERHallHUD* HallWidget = HallHUD->GetHallWidget())
		{
			HallWidget->SetDiegeticFocusMode(true);
		}
		HallHUD->OpenRelicDeckPanelFor3DBoard(Board);
	}

	SetViewTargetWithBlend(Board, 0.42f, EViewTargetBlendFunction::VTBlend_Cubic, 2.0f);
	ApplyTitleInputMode();
	UpdateInputContextState();
}

void AHallPlayerController::ExitDiegeticGoBoard()
{
	if (!ActiveGoBoard.IsValid()) { return; }
	ActiveGoBoard->SetFocused(false, nullptr);
	ActiveGoBoard = nullptr;

	if (AHallHUD* HallHUD = Cast<AHallHUD>(GetHUD()))
	{
		if (HallHUD->IsSanctumDispatchPanelOpen())
		{
			HallHUD->CloseSanctumDispatchPanel();
			return;
		}
		if (HallHUD->IsCharacterSelectPanelOpen())
		{
			HallHUD->CloseCharacterSelectPanel();
			return;
		}
		if (HallHUD->IsRelicDeckPanelOpen())
		{
			HallHUD->CloseRelicDeckPanel();
		}
		if (UERHallHUD* HallWidget = HallHUD->GetHallWidget())
		{
			HallWidget->SetDiegeticFocusMode(false);
		}
	}

	if (bFirstPersonActive)
	{
		ApplyFirstPersonInputMode();
		if (APawn* ControlledPawn = GetPawn())
		{
			ControlledPawn->SetActorHiddenInGame(false);
			ControlledPawn->SetActorEnableCollision(true);
			SetViewTargetWithBlend(ControlledPawn, 0.38f, EViewTargetBlendFunction::VTBlend_Cubic, 2.0f);
		}
	}
	UpdateInputContextState();
}

void AHallPlayerController::ApplyTitleInputMode()
{
	bShowMouseCursor = true;
	bEnableClickEvents = true;
	bEnableMouseOverEvents = true;
	FInputModeGameAndUI Mode;
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Mode.SetHideCursorDuringCapture(false);
	SetInputMode(Mode);
}

void AHallPlayerController::ApplyFirstPersonInputMode()
{
	bShowMouseCursor = false;
	bEnableClickEvents = false;
	bEnableMouseOverEvents = false;
	SetInputMode(FInputModeGameOnly());
}

void AHallPlayerController::ApplyMenuCamera(bool bBlend)
{
	if (ER::Debug::IsHallShowcase()) { return; }
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AHallCameraPawn> It(World); It; ++It)
		{
			if (AHallCameraPawn* MenuCamera = *It)
			{
				SetViewTargetWithBlend(MenuCamera, bBlend ? 0.55f : 0.0f,
					EViewTargetBlendFunction::VTBlend_EaseInOut, 1.5f);
				return;
			}
		}
	}
}

void AHallPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	UpdateInputContextState();
	if (IsAnyHallPanelOpen() && HeldPickup.IsValid())
	{
		DropHeldPickupGently();
	}
	UpdateHeldTarget();
	if (ActiveGoBoard.IsValid())
	{
		const AHallHUD* HallHUD = Cast<AHallHUD>(GetHUD());
		const bool bOverHUD = HallHUD && HallHUD->IsPointerOverRelicDeckHUD();
		FHitResult BoardHit;
		if (!bOverHUD && GetHitResultUnderCursor(ECC_Visibility, false, BoardHit))
		{
			ActiveGoBoard->UpdateCursorHit(BoardHit);
		}
		else
		{
			ActiveGoBoard->ClearCursorHover();
		}
	}
	UpdateInteractionFocus(DeltaTime);
}

void AHallPlayerController::UpdateInputContextState()
{
	const bool bWantsContexts = bFirstPersonActive && !bShowMouseCursor && !IsAnyHallPanelOpen();
	SetInputContextsActive(bWantsContexts);
}

void AHallPlayerController::ResetFirstPersonInputState()
{
	if (AHallFirstPersonCharacter* HallCharacter = Cast<AHallFirstPersonCharacter>(GetPawn()))
	{
		HallCharacter->DoSprintEnd();
		HallCharacter->StopJumping();
	}
}

void AHallPlayerController::SetInputContextsActive(bool bActive)
{
	if (bInputContextsActive == bActive) { return; }
	if (!IsLocalPlayerController()) { return; }

	if (!bActive)
	{
		ResetFirstPersonInputState();
	}

	UEnhancedInputLocalPlayerSubsystem* Subsystem =
		ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
	if (!Subsystem) { return; }

	for (const TSoftObjectPtr<UInputMappingContext>& Ctx : { DefaultMappingContext, MouseLookMappingContext })
	{
		if (bActive)
		{
			if (UInputMappingContext* MC = Ctx.LoadSynchronous())
			{
				Subsystem->AddMappingContext(MC, 0);
			}
		}
		else if (UInputMappingContext* MC = Ctx.Get())
		{
			Subsystem->RemoveMappingContext(MC);
		}
	}
	bInputContextsActive = bActive;
}

void AHallPlayerController::UpdateInteractionFocus(float DeltaTime)
{
	if (!bFirstPersonActive || bShowMouseCursor || IsAnyHallPanelOpen())
	{
		ClearInteractionFocus();
		return;
	}

	InteractionScanTimer -= DeltaTime;
	if (InteractionScanTimer > 0.0f) { return; }
	InteractionScanTimer = 0.12f;

	FVector ViewLocation = FVector::ZeroVector;
	FRotator ViewRotation = FRotator::ZeroRotator;
	GetPlayerViewPoint(ViewLocation, ViewRotation);
	const FVector ViewForward = ViewRotation.Vector();
	UWorld* World = GetWorld();
	if (!World) { return; }

	AHallConsoleActor* BestConsole = nullptr;
	float BestConsoleDistanceSq = TNumericLimits<float>::Max();
	for (TActorIterator<AHallConsoleActor> It(World); It; ++It)
	{
		AHallConsoleActor* Console = *It;
		float DistanceSq = 0.0f;
		if (Console && Console->IsInteractionCandidate(ViewLocation, ViewForward, DistanceSq) && DistanceSq < BestConsoleDistanceSq)
		{
			BestConsole = Console;
			BestConsoleDistanceSq = DistanceSq;
		}
	}

	AHallDiegeticScreenActor* BestScreen = nullptr;
	float BestScreenDistanceSq = TNumericLimits<float>::Max();
	for (TActorIterator<AHallDiegeticScreenActor> It(World); It; ++It)
	{
		AHallDiegeticScreenActor* Screen = *It;
		float DistanceSq = 0.0f;
		if (Screen && Screen->IsInteractionCandidate(ViewLocation, ViewForward, DistanceSq) && DistanceSq < BestScreenDistanceSq)
		{
			BestScreen = Screen;
			BestScreenDistanceSq = DistanceSq;
		}
	}

	ARelicGoBoardActor* BestGoBoard = nullptr;
	float BestGoBoardDistanceSq = TNumericLimits<float>::Max();
	for (TActorIterator<ARelicGoBoardActor> It(World); It; ++It)
	{
		ARelicGoBoardActor* Board = *It;
		float DistanceSq = 0.0f;
		if (Board && Board->IsInteractionCandidate(ViewLocation, ViewForward, DistanceSq) && DistanceSq < BestGoBoardDistanceSq)
		{
			BestGoBoard = Board;
			BestGoBoardDistanceSq = DistanceSq;
		}
	}

	ASanctumDispatchActor* BestDispatch = nullptr;
	float BestDispatchDistanceSq = TNumericLimits<float>::Max();
	for (TActorIterator<ASanctumDispatchActor> It(World); It; ++It)
	{
		ASanctumDispatchActor* DispatchActor = *It;
		float DistanceSq = 0.0f;
		if (DispatchActor && DispatchActor->IsInteractionCandidate(ViewLocation, ViewForward, DistanceSq) && DistanceSq < BestDispatchDistanceSq)
		{
			BestDispatch = DispatchActor;
			BestDispatchDistanceSq = DistanceSq;
		}
	}

	// Console / Screen / GoBoard / SanctumDispatch 四类交互台之间按距离取最近者
	float BestStationDistSq = BestConsole ? BestConsoleDistanceSq : TNumericLimits<float>::Max();
	if (BestScreen && BestScreenDistanceSq < BestStationDistSq)
	{
		BestConsole = nullptr;
		BestStationDistSq = BestScreenDistanceSq;
	}
	else if (BestScreen)
	{
		BestScreen = nullptr;
	}
	if (BestGoBoard && BestGoBoardDistanceSq < BestStationDistSq)
	{
		BestConsole = nullptr;
		BestScreen = nullptr;
		BestStationDistSq = BestGoBoardDistanceSq;
	}
	else
	{
		BestGoBoard = nullptr;
	}
	if (BestDispatch && BestDispatchDistanceSq < BestStationDistSq)
	{
		BestConsole = nullptr;
		BestScreen = nullptr;
		BestGoBoard = nullptr;
	}
	else
	{
		BestDispatch = nullptr;
	}

	ASanctumCharacterSelectActor* BestSelect = nullptr;
	float BestSelectDistanceSq = TNumericLimits<float>::Max();
	for (TActorIterator<ASanctumCharacterSelectActor> It(World); It; ++It)
	{
		ASanctumCharacterSelectActor* SelectActor = *It;
		float DistanceSq = 0.0f;
		if (SelectActor && SelectActor->IsInteractionCandidate(ViewLocation, ViewForward, DistanceSq) && DistanceSq < BestSelectDistanceSq)
		{
			BestSelect = SelectActor;
			BestSelectDistanceSq = DistanceSq;
		}
	}
	{
		float OtherSq = TNumericLimits<float>::Max();
		if (BestConsole) { OtherSq = FMath::Min(OtherSq, BestConsoleDistanceSq); }
		if (BestScreen) { OtherSq = FMath::Min(OtherSq, BestScreenDistanceSq); }
		if (BestGoBoard) { OtherSq = FMath::Min(OtherSq, BestGoBoardDistanceSq); }
		if (BestDispatch) { OtherSq = FMath::Min(OtherSq, BestDispatchDistanceSq); }
		if (BestSelect && BestSelectDistanceSq < OtherSq)
		{
			BestConsole = nullptr;
			BestScreen = nullptr;
			BestGoBoard = nullptr;
			BestDispatch = nullptr;
		}
		else
		{
			BestSelect = nullptr;
		}
	}

	AHallResourceMachine* BestMachine = nullptr;
	float BestMachineDistanceSq = TNumericLimits<float>::Max();
	for (TActorIterator<AHallResourceMachine> It(World); It; ++It)
	{
		AHallResourceMachine* Machine = *It;
		float DistanceSq = 0.0f;
		if (Machine && Machine->IsInteractionCandidate(ViewLocation, ViewForward, DistanceSq) && DistanceSq < BestMachineDistanceSq)
		{
			BestMachine = Machine;
			BestMachineDistanceSq = DistanceSq;
		}
	}

	AHallPhysicsPickup* BestPickup = nullptr;
	FHitResult Hit;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(HallPickupFocus), false);
	if (APawn* ControlledPawn = GetPawn()) { QueryParams.AddIgnoredActor(ControlledPawn); }
	const bool bHit = World->LineTraceSingleByChannel(Hit, ViewLocation, ViewLocation + ViewForward * 320.0f, ECC_Visibility, QueryParams);
	if (!HeldPickup.IsValid() && bHit)
	{
		AHallPhysicsPickup* HitPickup = Cast<AHallPhysicsPickup>(Hit.GetActor());
		if (HitPickup != HeldPickup.Get()) { BestPickup = HitPickup; }
	}
	if (!HeldPickup.IsValid() && !BestPickup)
	{
		float BestAngleDeg = 6.0f;
		for (TActorIterator<AHallPhysicsPickup> It(World); It; ++It)
		{
			AHallPhysicsPickup* Pickup = *It;
			if (!Pickup || Pickup == HeldPickup.Get()) { continue; }
			const FVector ToPickup = Pickup->GetActorLocation() - ViewLocation;
			const float Distance = ToPickup.Size();
			if (Distance > 320.0f || Distance <= KINDA_SMALL_NUMBER) { continue; }
			const float AngleDeg = FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(ViewForward, ToPickup / Distance)));
			if (AngleDeg > BestAngleDeg) { continue; }

			FCollisionQueryParams LosParams(SCENE_QUERY_STAT(HallPickupLos), false);
			LosParams.AddIgnoredActor(Pickup);
			if (APawn* ControlledPawn = GetPawn()) { LosParams.AddIgnoredActor(ControlledPawn); }
			FHitResult LosHit;
			FCollisionObjectQueryParams ObjectParams;
			ObjectParams.AddObjectTypesToQuery(ECC_WorldStatic);
			if (!World->LineTraceSingleByObjectType(LosHit, ViewLocation, Pickup->GetActorLocation(), ObjectParams, LosParams))
			{
				BestPickup = Pickup;
				BestAngleDeg = AngleDeg;
			}
		}
	}

	FocusedConsole = BestConsole;
	FocusedScreen = BestScreen;
	FocusedGoBoard = BestGoBoard;
	FocusedDispatchActor = BestDispatch;
	FocusedCharacterSelect = BestSelect;
	FocusedMachine = BestMachine;
	FocusedPickup = BestPickup;

	FText Prompt = FText::GetEmpty();
	const float Now = World->GetTimeSeconds();
	if (Now < InteractionToastUntil)
	{
		Prompt = InteractionToastText;
	}
	else if (AHallPhysicsPickup* Held = HeldPickup.Get())
	{
		if (BestMachine)
		{
			Prompt = BestMachine->GetInteractionPrompt(Held);
		}
		else
		{
			FFormatNamedArguments Args;
			Args.Add(TEXT("Item"), Held->GetDisplayName());
			Prompt = FText::Format(INVTEXT("F · 扔出 {Item}"), Args);
		}
	}
	else if (BestPickup)
	{
		FFormatNamedArguments Args;
		Args.Add(TEXT("Item"), BestPickup->GetDisplayName());
		Prompt = FText::Format(INVTEXT("F · 拿起 {Item}"), Args);
	}
	else if (BestMachine)
	{
		Prompt = BestMachine->GetInteractionPrompt(nullptr);
	}
	else if (BestGoBoard)
	{
		Prompt = BestGoBoard->GetInteractionPrompt();
	}
	else if (BestSelect)
	{
		Prompt = BestSelect->GetInteractionPrompt();
	}
	else if (BestDispatch)
	{
		Prompt = BestDispatch->GetInteractionPrompt();
	}
	else if (BestScreen)
	{
		Prompt = BestScreen->GetInteractionPrompt();
	}
	else if (BestConsole)
	{
		Prompt = BestConsole->GetInteractionPrompt();
	}

	const bool bVisible = !Prompt.IsEmpty();
	if (AHallHUD* HallHUD = Cast<AHallHUD>(GetHUD()))
	{
		if (UERHallHUD* HallWidget = HallHUD->GetHallWidget())
		{
			if (bVisible != bLastPromptVisible || Prompt.ToString() != LastPromptString)
			{
				HallWidget->SetInteractionPromptVisible(bVisible, Prompt);
				bLastPromptVisible = bVisible;
				LastPromptString = Prompt.ToString();
			}
		}
	}
}

void AHallPlayerController::ClearInteractionFocus()
{
	FocusedConsole = nullptr;
	FocusedScreen = nullptr;
	FocusedGoBoard = nullptr;
	FocusedDispatchActor = nullptr;
	FocusedCharacterSelect = nullptr;
	FocusedPickup = nullptr;
	FocusedMachine = nullptr;
	if (bLastPromptVisible)
	{
		if (AHallHUD* HallHUD = Cast<AHallHUD>(GetHUD()))
		{
			if (UERHallHUD* HallWidget = HallHUD->GetHallWidget())
			{
				HallWidget->SetInteractionPromptVisible(false);
			}
		}
	}
	bLastPromptVisible = false;
	LastPromptString.Reset();
}

void AHallPlayerController::UpdateHeldTarget()
{
	AHallPhysicsPickup* Pickup = HeldPickup.Get();
	if (!Pickup)
	{
		if (PhysicsHandle && PhysicsHandle->GrabbedComponent)
		{
			PhysicsHandle->ReleaseComponent();
		}
		HeldPickup = nullptr;
		HeldStuckTime = 0.0f;
		return;
	}

	FVector ViewLocation = FVector::ZeroVector;
	FRotator ViewRotation = FRotator::ZeroRotator;
	GetPlayerViewPoint(ViewLocation, ViewRotation);
	const FVector TargetLocation = ViewLocation + ViewRotation.Vector() * HoldDistance;
	const FRotator TargetRotation(0.0f, ViewRotation.Yaw + GrabYawOffset, 0.0f);
	PhysicsHandle->SetTargetLocationAndRotation(TargetLocation, TargetRotation);

	const float Distance = FVector::Dist(Pickup->GetPhysicsBox()->GetComponentLocation(), TargetLocation);
	HeldStuckTime = Distance > 300.0f ? HeldStuckTime + GetWorld()->GetDeltaSeconds() : 0.0f;
	if (HeldStuckTime > 0.4f)
	{
		DropHeldPickupGently();
	}
}

bool AHallPlayerController::GrabPickup(AHallPhysicsPickup* Pickup)
{
	if (!Pickup || !Pickup->GetPhysicsBox()) { return false; }
	if (HeldPickup.IsValid()) { DropHeldPickupGently(); }

	FVector ViewLocation = FVector::ZeroVector;
	FRotator ViewRotation = FRotator::ZeroRotator;
	GetPlayerViewPoint(ViewLocation, ViewRotation);
	GrabYawOffset = Pickup->GetActorRotation().Yaw - ViewRotation.Yaw;
	HeldStuckTime = 0.0f;
	HeldPickup = Pickup;
	Pickup->SetHeld(true);
	PhysicsHandle->GrabComponentAtLocationWithRotation(Pickup->GetPhysicsBox(), NAME_None,
		Pickup->GetPhysicsBox()->GetComponentLocation(), Pickup->GetPhysicsBox()->GetComponentRotation());
	UpdateHeldTarget();
	return true;
}

float AHallPlayerController::ReleaseHeldPickup(bool bThrow)
{
	AHallPhysicsPickup* Pickup = HeldPickup.Get();
	if (!Pickup) { return 0.0f; }

	FVector ViewLocation = FVector::ZeroVector;
	FRotator ViewRotation = FRotator::ZeroRotator;
	GetPlayerViewPoint(ViewLocation, ViewRotation);
	FVector PawnVelocity = FVector::ZeroVector;
	if (APawn* ControlledPawn = GetPawn()) { PawnVelocity = ControlledPawn->GetVelocity(); }

	PhysicsHandle->ReleaseComponent();
	Pickup->SetHeld(false);
	HeldPickup = nullptr;
	HeldStuckTime = 0.0f;

	if (bThrow)
	{
		const FVector Impulse = ViewRotation.Vector() * ThrowSpeed + PawnVelocity;
		Pickup->GetPhysicsBox()->AddImpulse(Impulse, NAME_None, true);
		UE_LOG(LogERHall, Log, TEXT("[HallPickup] throw %s speed=%.0f"), *Pickup->GetDisplayName().ToString(), Impulse.Size());
		return Impulse.Size();
	}
	return 0.0f;
}

void AHallPlayerController::DropHeldPickupGently()
{
	ReleaseHeldPickup(false);
}

void AHallPlayerController::ShowInteractionToast(const FText& Text, float Duration)
{
	InteractionToastText = Text;
	InteractionToastUntil = GetWorld() ? GetWorld()->GetTimeSeconds() + Duration : 0.0f;
	InteractionScanTimer = 0.0f;
	bLastPromptVisible = false;
	LastPromptString.Reset();
}

bool AHallPlayerController::DebugGrabPickup(AHallPhysicsPickup* Pickup)
{
	const bool bGrabbed = GrabPickup(Pickup);
	if (bGrabbed) { HeldStuckTime = -1.5f; }
	return bGrabbed;
}

float AHallPlayerController::DebugThrowHeldPickup()
{
	return ReleaseHeldPickup(true);
}

float AHallPlayerController::DebugAcceptHeldIntoMachine(AHallResourceMachine* Machine)
{
	AHallPhysicsPickup* Pickup = HeldPickup.Get();
	if (!Pickup || !Machine) { return 0.0f; }
	ReleaseHeldPickup(false);
	return Machine->AcceptItem(Pickup);
}

void AHallPlayerController::OnKeyEscape()
{
	if (ActiveGoBoard.IsValid())
	{
		ExitDiegeticGoBoard();
		return;
	}
	if (ActiveScreen.IsValid())
	{
		if (ActiveScreen->TryHandleBackAction())
		{
			return;
		}
		ExitDiegeticScreen();
		return;
	}

	// 面板优先吃掉 Esc: 先关面板, 再谈标题/观景切换。
	if (AHallHUD* HallHUD = Cast<AHallHUD>(GetHUD()))
	{
		if (HallHUD->IsSanctumDispatchPanelOpen())
		{
			HallHUD->CloseSanctumDispatchPanel();
			return;
		}
		if (HallHUD->IsCharacterSelectPanelOpen())
		{
			HallHUD->CloseCharacterSelectPanel();
			return;
		}
		if (HallHUD->IsRelicDeckPanelOpen())
		{
			HallHUD->CloseRelicDeckPanel();
			return;
		}
		if (HallHUD->IsGalacticPanelOpen())
		{
			HallHUD->CloseGalacticPanel();
			return;
		}
		if (HallHUD->IsPersonnelPanelOpen())
		{
			HallHUD->ClosePersonnelPanel();
			return;
		}
	}

	if (ER::Debug::IsHallShowcase())
	{
		if (AHallHUD* HallHUD = Cast<AHallHUD>(GetHUD()))
		{
			HallHUD->ToggleZenMode();
		}
		return;
	}

	if (bFirstPersonActive)
	{
		ReturnToTitleMenu();
	}
}

void AHallPlayerController::OnKeyInteract()
{
	if (!bFirstPersonActive || bShowMouseCursor || IsAnyHallPanelOpen()) { return; }

	if (AHallPhysicsPickup* Held = HeldPickup.Get())
	{
		if (AHallResourceMachine* Machine = FocusedMachine.Get())
		{
			ReleaseHeldPickup(false);
			const float Days = Machine->AcceptItem(Held);
			const bool bOxygen = Machine->GetResourceKind() == ERecycleResourceKind::Oxygen;
			FFormatNamedArguments Args;
			Args.Add(TEXT("Days"), FText::FromString(FString::Printf(TEXT("%.1f"), Days)));
			Args.Add(TEXT("Resource"), bOxygen ? INVTEXT("氧气") : INVTEXT("电量"));
			ShowInteractionToast(FText::Format(INVTEXT("+{Days} 天{Resource}"), Args), 1.5f);
			return;
		}
		ReleaseHeldPickup(true);
		return;
	}

	if (AHallPhysicsPickup* Pickup = FocusedPickup.Get())
	{
		GrabPickup(Pickup);
		return;
	}
	if (ARelicGoBoardActor* GoBoard = FocusedGoBoard.Get())
	{
		EnterDiegeticGoBoard(GoBoard);
		return;
	}
	if (ASanctumCharacterSelectActor* SelectActor = FocusedCharacterSelect.Get())
	{
		SelectActor->Interact(this);
		if (AHallHUD* HallHUD = Cast<AHallHUD>(GetHUD()))
		{
			HallHUD->OpenCharacterSelectPanel(SelectActor);
		}
		return;
	}
	if (ASanctumDispatchActor* DispatchActor = FocusedDispatchActor.Get())
	{
		DispatchActor->Interact(this);
		if (AHallHUD* HallHUD = Cast<AHallHUD>(GetHUD()))
		{
			HallHUD->OpenSanctumDispatchPanel(DispatchActor);
		}
		return;
	}
	if (AHallDiegeticScreenActor* Screen = FocusedScreen.Get())
	{
		EnterDiegeticScreen(Screen);
		return;
	}
	if (AHallConsoleActor* Console = FocusedConsole.Get())
	{
		Console->Interact(this);
	}
}

void AHallPlayerController::OnLeftMousePressed()
{
	if (ActiveGoBoard.IsValid())
	{
		const AHallHUD* HallHUD = Cast<AHallHUD>(GetHUD());
		if (!HallHUD || !HallHUD->IsPointerOverRelicDeckHUD())
		{
			ActiveGoBoard->HandleLeftClick();
		}
		return;
	}
	if (ActiveScreen.IsValid() && WidgetInteractor)
	{
		WidgetInteractor->PressPointerKey(EKeys::LeftMouseButton);
		return;
	}
	// 防御性兜底: 若外部 UI 曾释放光标但没有打开面板, 点击视口重新捕获第一人称视角。
	if (bFirstPersonActive && bShowMouseCursor && !IsAnyHallPanelOpen())
	{
		ApplyFirstPersonInputMode();
	}
}

void AHallPlayerController::OnLeftMouseReleased()
{
	if (ActiveScreen.IsValid() && WidgetInteractor)
	{
		WidgetInteractor->ReleasePointerKey(EKeys::LeftMouseButton);
	}
}

void AHallPlayerController::OnRightMousePressed()
{
	if (ActiveGoBoard.IsValid() && !ActiveGoBoard->IsHUDControlled())
	{
		ActiveGoBoard->HandleRightClick();
	}
}

void AHallPlayerController::OnBoardSandboxFlip()
{
	if (ActiveGoBoard.IsValid() && !ActiveGoBoard->IsHUDControlled())
	{
		ActiveGoBoard->SandboxQuadrantFlip(-1);
	}
}

void AHallPlayerController::OnBoardSandboxRotate()
{
	if (ActiveGoBoard.IsValid() && !ActiveGoBoard->IsHUDControlled())
	{
		ActiveGoBoard->SandboxQuadrantRotate(-1);
	}
}

void AHallPlayerController::OnBoardSandboxClear()
{
	if (ActiveGoBoard.IsValid() && !ActiveGoBoard->IsHUDControlled())
	{
		ActiveGoBoard->SandboxClearBoard();
	}
}

void AHallPlayerController::OnBoardSandboxPreset()
{
	if (ActiveGoBoard.IsValid() && !ActiveGoBoard->IsHUDControlled())
	{
		ActiveGoBoard->SandboxCyclePreset();
	}
}

void AHallPlayerController::OnMouseWheelUp()
{
	if (ActiveScreen.IsValid() && WidgetInteractor)
	{
		WidgetInteractor->ScrollWheel(1.0f);
	}
}

void AHallPlayerController::OnMouseWheelDown()
{
	if (ActiveScreen.IsValid() && WidgetInteractor)
	{
		WidgetInteractor->ScrollWheel(-1.0f);
	}
}

void AHallPlayerController::RequestLaunchSanctum()
{
	if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		RunSub->BeginNewCampaign(0);
	}
	if (USanctumLoadingScreen* Screen = CreateWidget<USanctumLoadingScreen>(this, USanctumLoadingScreen::StaticClass()))
	{
		Screen->SetupTransit();
		Screen->AddToViewport(999);
	}
	UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Battle/Maps/Lvl_Sanctum")));
}

void AHallPlayerController::RequestLaunchRecycle()
{
	if (URecycleStashSubsystem* Stash = URecycleStashSubsystem::Get(this))
	{
		Stash->ConsumeMissionUpkeep(0.8f, 0.8f);
	}
	if (ULegionDeployScreen* Screen = CreateWidget<ULegionDeployScreen>(this, ULegionDeployScreen::StaticClass()))
	{
		Screen->SetupRecycleTransit();
		Screen->AddToViewport(999);
	}
	UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Battle/Maps/Lvl_Recycle")));
}

void AHallPlayerController::OnOpenRelicDeckPrototype()
{
	// 科技考古无文字卡牌 HUD 原型入口 (大厅第一人称按 L，打开后仅由 Esc 或按钮关闭以免输入框误触)
	if (!bFirstPersonActive || bShowMouseCursor || IsAnyHallPanelOpen()) { return; }
	if (AHallHUD* HallHUD = Cast<AHallHUD>(GetHUD()))
	{
		HallHUD->OpenRelicDeckPanel();
	}
}
