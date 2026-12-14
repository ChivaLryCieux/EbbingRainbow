// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/Legion/Core/LegionPlayerController.h"

#include "Camera/PlayerCameraManager.h"
#include "Core/ERLog.h"
#include "Legacy/Experimental/AITacticalCommand/ERAICommandPanel.h"
#include "Legacy/Legion/FPS/LegionCommanderCharacter.h"
#include "Legacy/Legion/Core/LegionGameMode.h"
#include "Legacy/Legion/UI/LegionHUD.h"
#include "Legacy/Legion/Units/LegionUnit.h"

#include "CollisionQueryParams.h"
#include "Containers/Ticker.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"

#include "Legacy/Legion/Core/LegionPlayerControllerInternal.h"

using namespace ERLegionControllerInternal;

ALegionPlayerController::ALegionPlayerController()
{
	bShowMouseCursor = false;
	bEnableClickEvents = false;
	bEnableMouseOverEvents = false;
	DefaultMouseCursor = EMouseCursor::Default;
	// 等高线地图视角下战场暂停, 但平移/悬停仍需逐帧更新
	bShouldPerformFullTickWhenPaused = true;

	// FP 模板输入映射 (指挥官化身的移动/视角/开火由 Enhanced Input 驱动)
	DefaultMappingContext = TSoftObjectPtr<UInputMappingContext>(
		FSoftObjectPath(TEXT("/Game/Input/IMC_Default.IMC_Default")));
	MouseLookMappingContext = TSoftObjectPtr<UInputMappingContext>(
		FSoftObjectPath(TEXT("/Game/Input/IMC_MouseLook.IMC_MouseLook")));
	WeaponsMappingContext = TSoftObjectPtr<UInputMappingContext>(
		FSoftObjectPath(TEXT("/Game/Variant_Shooter/Input/IMC_Weapons.IMC_Weapons")));
}

void ALegionPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (PlayerCameraManager)
	{
		PlayerCameraManager->ViewPitchMin = -82.0f;
		PlayerCameraManager->ViewPitchMax = 82.0f;
	}
	if (ALegionHUD* HUD = Cast<ALegionHUD>(MyHUD))
	{
		HUD->NotifyStrategicMapOpen(bMapOpen);
	}
	ApplyInputMode();
}

void ALegionPlayerController::SetDeploymentInputLocked(bool bLocked)
{
	bDeploymentInputLocked = bLocked;
	ApplyInputMode();
}

void ALegionPlayerController::SetCommanderInputContextsActive(bool bActive)
{
	if (bCommanderContextsActive == bActive || !IsLocalPlayerController()) { return; }

	UEnhancedInputLocalPlayerSubsystem* Subsystem =
		ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
	if (!Subsystem) { return; }

	for (const TSoftObjectPtr<UInputMappingContext>& Ctx :
		{ DefaultMappingContext, MouseLookMappingContext, WeaponsMappingContext })
	{
		if (bActive)
		{
			if (UInputMappingContext* MC = Ctx.LoadSynchronous())
			{
				Subsystem->AddMappingContext(MC, 0);
			}
			else
			{
				UE_LOG(LogERLegion, Warning, TEXT("[Legion] InputMappingContext failed to load: %s"), *Ctx.ToString());
			}
		}
		else if (UInputMappingContext* MC = Ctx.Get())
		{
			Subsystem->RemoveMappingContext(MC);
		}
	}
	bCommanderContextsActive = bActive;
}

void ALegionPlayerController::SetPauseMenuOpen(bool bOpen)
{
	if (bOpen && (bBattleOverInputLocked || bDeploymentInputLocked)) { return; }
	if (bPauseMenuOpen == bOpen) { return; }

	ALegionGameMode* GM = GetLegionGM(GetWorld());
	ALegionHUD* HUD = Cast<ALegionHUD>(MyHUD);

	if (bOpen)
	{
		PrePauseTimeMode = GM ? GM->GetTacticalTimeMode() : ELegionTimeMode::Normal;
		bPauseMenuOpen = true;
		bRightDragging = false;
		bLeftDown = false;
		bMapDragged = false;
		bMidDown = false;
		bAltCursor = false;
		if (HoveredLegion.IsValid()) { HoveredLegion->SetHovered(false); }
		HoveredLegion = nullptr;

		if (ALegionCommanderCharacter* Cmd = Cast<ALegionCommanderCharacter>(GetPawn()))
		{
			Cmd->DoStopFiring();
			Cmd->DoSprintEnd();
			Cmd->StopJumping();
		}

		SetIgnoreMoveInput(true);
		SetIgnoreLookInput(true);
		SetCommanderInputContextsActive(false);

		if (GM) { GM->SetTacticalTimeMode(ELegionTimeMode::Paused); }
		if (HUD) { HUD->SetPauseMenuVisible(true); }
		ApplyInputMode();
		return;
	}

	bPauseMenuOpen = false;
	if (HUD) { HUD->SetPauseMenuVisible(false); }

	if (!bBattleOverInputLocked && !bDeploymentInputLocked)
	{
		SetIgnoreMoveInput(false);
		SetIgnoreLookInput(false);
		SetCommanderInputContextsActive(true);
		if (GM && !GM->IsBattleOver())
		{
			GM->SetTacticalTimeMode(bMapOpen ? ELegionTimeMode::Paused : PrePauseTimeMode);
		}
	}
	ApplyInputMode();
}

void ALegionPlayerController::AbortBattleFromPause()
{
	if (ALegionGameMode* GM = GetLegionGM(GetWorld()))
	{
		GM->AbortBattleAsDefeat();
		return;
	}
	if (UWorld* World = GetWorld())
	{
		UGameplayStatics::SetGamePaused(World, false);
		UGameplayStatics::SetGlobalTimeDilation(World, 1.0f);
		UGameplayStatics::OpenLevel(World, FName(TEXT("/Game/Battle/Maps/Lvl_Hall")));
	}
}

void ALegionPlayerController::EnterBattleOverMode()
{
	if (bPauseMenuOpen)
	{
		SetPauseMenuOpen(false);
	}

	if (!bBattleOverInputLocked)
	{
		bBattleOverInputLocked = true;

		if (bMapOpen)
		{
			SetStrategicMapOpen(false);
		}

		bRightDragging = false;
		bLeftDown = false;
		bMapDragged = false;
		bMidDown = false;
		bAltCursor = false;
		if (HoveredLegion.IsValid()) { HoveredLegion->SetHovered(false); }
		HoveredLegion = nullptr;

		if (ALegionCommanderCharacter* Cmd = Cast<ALegionCommanderCharacter>(GetPawn()))
		{
			Cmd->DoStopFiring();
			Cmd->DoSprintEnd();
			Cmd->StopJumping();
		}

		SetIgnoreMoveInput(true);
		SetIgnoreLookInput(true);
		SetCommanderInputContextsActive(false);
	}

	ApplyInputMode();
}

void ALegionPlayerController::ApplyInputMode()
{
	// 接驳加载屏或战终结算期间: 一切战场与第一人称输入彻底让给 UI, 鼠标光标常驻
	if (bDeploymentInputLocked || bBattleOverInputLocked)
	{
		bShowMouseCursor = true;
		bEnableClickEvents = true;
		bEnableMouseOverEvents = true;
		CurrentMouseCursor = EMouseCursor::Default;
		FInputModeUIOnly Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(Mode);
		return;
	}

	// 暂停菜单期间: 保持 GameAndUI 使 Esc (bExecuteWhenPaused) 始终可切换暂停与关闭设置,
	// 移动/视角/开火已由 IgnoreMove/Look + 卸载 IMC + IsGameplayInputBlocked 彻底阻断
	if (bPauseMenuOpen)
	{
		bShowMouseCursor = true;
		bEnableClickEvents = true;
		bEnableMouseOverEvents = true;
		CurrentMouseCursor = EMouseCursor::Default;
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Mode.SetHideCursorDuringCapture(false);
		SetInputMode(Mode);
		return;
	}

	bEnableClickEvents = false;
	bEnableMouseOverEvents = false;
	const bool bCursor = bMapOpen || bAltCursor;
	bShowMouseCursor = bCursor;
	if (bCursor)
	{
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Mode.SetHideCursorDuringCapture(false);
		SetInputMode(Mode);
	}
	else
	{
		SetInputMode(FInputModeGameOnly());
	}
}

void ALegionPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (!InputComponent) { return; }

	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ALegionPlayerController::OnLeftPressed).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Released, this, &ALegionPlayerController::OnLeftReleased).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &ALegionPlayerController::OnRightPressed).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::RightMouseButton, IE_Released, this, &ALegionPlayerController::OnRightReleased).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::MiddleMouseButton, IE_Pressed, this, &ALegionPlayerController::OnMidPressed).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::MiddleMouseButton, IE_Released, this, &ALegionPlayerController::OnMidReleased).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &ALegionPlayerController::OnWheelUp).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &ALegionPlayerController::OnWheelDown).bExecuteWhenPaused = true;

	InputComponent->BindKey(EKeys::One, IE_Pressed, this, &ALegionPlayerController::OnKey1).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::Two, IE_Pressed, this, &ALegionPlayerController::OnKey2).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::Three, IE_Pressed, this, &ALegionPlayerController::OnKey3).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::Four, IE_Pressed, this, &ALegionPlayerController::OnKey4).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::Five, IE_Pressed, this, &ALegionPlayerController::OnKey5).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::Six, IE_Pressed, this, &ALegionPlayerController::OnKey6).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::Seven, IE_Pressed, this, &ALegionPlayerController::OnKey7).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::Eight, IE_Pressed, this, &ALegionPlayerController::OnKey8).bExecuteWhenPaused = true;

	InputComponent->BindKey(EKeys::X, IE_Pressed, this, &ALegionPlayerController::OnKeyX).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::G, IE_Pressed, this, &ALegionPlayerController::OnKeyG).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::F, IE_Pressed, this, &ALegionPlayerController::OnKeyF).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::V, IE_Pressed, this, &ALegionPlayerController::OnKeyGuard).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::P, IE_Pressed, this, &ALegionPlayerController::OnKeyPatrol).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::T, IE_Pressed, this, &ALegionPlayerController::OnKeyRecon).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::M, IE_Pressed, this, &ALegionPlayerController::OnKeyMapToggle).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::R, IE_Pressed, this, &ALegionPlayerController::OnKeyRestart).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ALegionPlayerController::OnEscape).bExecuteWhenPaused = true;

	// FP 模板 Enhanced Input 映射 (移动/跳跃/视角/开火由指挥官化身自绑)
	SetCommanderInputContextsActive(true);
}

// ---------------- Tick ----------------

void ALegionPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	PruneInvalidSelections();

	ALegionGameMode* GM = GetLegionGM(GetWorld());
	if (GM && GM->IsBattleOver())
	{
		if (!bBattleOverInputLocked)
		{
			EnterBattleOverMode();
		}
		return;
	}

	if (IsGameplayInputBlocked())
	{
		return;
	}

	// 战场视角: 按住 Alt 临时呼出光标 (点小地图 / 兵团牌 / 按钮)
	const bool bAlt = IsInputKeyDown(EKeys::LeftAlt) || IsInputKeyDown(EKeys::RightAlt);
	if (!bMapOpen && bAlt != bAltCursor)
	{
		bAltCursor = bAlt;
		ApplyInputMode();
	}

	if (bMapOpen)
	{
		TickMap();
	}
	else
	{
		TickGround(DeltaTime);
		TickFollow(DeltaTime);
	}
}

void ALegionPlayerController::TickGround(float DeltaTime)
{
	// 右键拖拽阵型朝向: 以准星 (或光标) 指向的地面点作为拖拽终点
	if (bRightDragging)
	{
		FVector G;
		if (TraceGroundAim(G)) { RightDragCurrentWorld = G; }
	}

	FHitResult Hit;
	ALegionUnit* Hover = PickLegion(Hit);
	ALegionUnit* Prev = HoveredLegion.Get();
	if (Hover != Prev)
	{
		if (Prev) { Prev->SetHovered(false); }
		if (Hover) { Hover->SetHovered(true); }
		HoveredLegion = Hover;
	}

	CurrentMouseCursor = (Hover && Hover->GetTeam() == ELegionTeam::Enemy && SelectedLegions.Num() > 0)
		? EMouseCursor::Crosshairs : EMouseCursor::Default;
}

void ALegionPlayerController::TickMap()
{
	int32 SX = 0, SY = 0;
	GetViewportSize(SX, SY);
	if (SX <= 0 || SY <= 0) { return; }

	float MX = 0.0f, MY = 0.0f;
	if (!GetMousePosition(MX, MY)) { return; }
	const FVector2D M(MX, MY);

	if (UERAICommandPanel::IsAnyPanelHoveredOrFocused())
	{
		bLeftDown = false;
		bMapDragged = false;
		bMidDown = false;
		CurrentMouseCursor = EMouseCursor::Default;
		return;
	}

	if (bLeftDown && !bMapDragged && FVector2D::Distance(M, LeftDragStartScreen) > 8.0f)
	{
		bMapDragged = true;
		MapLastMouse = M;
	}
	if ((bLeftDown && bMapDragged) || bMidDown)
	{
		MapView.CenterUV -= (M - MapLastMouse) / (double)FMath::Max(1.0f, MapView.Side(SX, SY));
	}
	MapLastMouse = M;
	MapView.Clamp(SX, SY);

	EMouseCursor::Type Cursor = EMouseCursor::Default;
	if (ALegionHUD::GetMapReturnButtonRect(SX, SY).IsInside(M))
	{
		Cursor = EMouseCursor::Hand;
	}
	else if (ALegionHUD* HUD = Cast<ALegionHUD>(MyHUD))
	{
		ALegionUnit* B = HUD->PickStrategicBadge(M);
		if (B && B->GetTeam() == ELegionTeam::Enemy && SelectedLegions.Num() > 0) { Cursor = EMouseCursor::Crosshairs; }
		else if (B) { Cursor = EMouseCursor::Hand; }
		else if (bLeftDown && bMapDragged) { Cursor = EMouseCursor::GrabHandClosed; }
	}
	CurrentMouseCursor = Cursor;
}

void ALegionPlayerController::TickFollow(float DeltaTime)
{
	if (FollowLegions.Num() == 0) { return; }
	FollowTimer -= DeltaTime;
	if (FollowTimer > 0.0f) { return; }
	FollowTimer = 0.7f;

	APawn* P = GetPawn();
	if (!P) { return; }

	TArray<ALegionUnit*> Followers;
	for (int32 i = FollowLegions.Num() - 1; i >= 0; --i)
	{
		ALegionUnit* L = FollowLegions[i].Get();
		if (!L || L->IsWiped()) { FollowLegions.RemoveAt(i); continue; }
		Followers.Insert(L, 0);
	}
	if (Followers.Num() == 0) { return; }

	const float Yaw = GetControlRotation().Yaw;
	const FVector Fwd = FRotator(0.0f, Yaw, 0.0f).Vector();
	const FVector Center = P->GetActorLocation() - Fwd * FollowDistance;

	TArray<FVector> Slots;
	ComputeSlotsFor(Followers, Center, Fwd, Slots);
	for (int32 i = 0; i < Followers.Num(); ++i)
	{
		ALegionUnit* L = Followers[i];
		// 接敌中的兵团先打完, 不被跟随指令拽走
		if (L->GetAttackTarget() || L->GetLegionState() == ELegionState::Engaged) { continue; }
		if (Slots.IsValidIndex(i) && FVector::Dist2D(L->GetActorLocation(), Slots[i]) > 380.0f)
		{
			L->CommandMoveTo(Slots[i], Yaw);
		}
	}
}

// ---------------- 选择 ----------------

void ALegionPlayerController::PruneInvalidSelections()
{
	for (int32 i = SelectedLegions.Num() - 1; i >= 0; --i)
	{
		ALegionUnit* L = SelectedLegions[i].Get();
		if (!L || L->IsWiped())
		{
			if (L) { L->SetSelected(false); }
			SelectedLegions.RemoveAt(i);
		}
	}
}

ALegionUnit* ALegionPlayerController::GetSelectedLegion() const
{
	for (const TWeakObjectPtr<ALegionUnit>& Ptr : SelectedLegions)
	{
		if (ALegionUnit* L = Ptr.Get())
		{
			if (!L->IsWiped()) { return L; }
		}
	}
	return nullptr;
}

bool ALegionPlayerController::IsLegionSelected(const ALegionUnit* Legion) const
{
	if (!Legion) { return false; }
	for (const TWeakObjectPtr<ALegionUnit>& Ptr : SelectedLegions)
	{
		if (Ptr.Get() == Legion) { return true; }
	}
	return false;
}

bool ALegionPlayerController::IsLegionFollowing(const ALegionUnit* Legion) const
{
	if (!Legion) { return false; }
	for (const TWeakObjectPtr<ALegionUnit>& Ptr : FollowLegions)
	{
		if (Ptr.Get() == Legion) { return true; }
	}
	return false;
}

void ALegionPlayerController::StopFollow(const ALegionUnit* Legion)
{
	FollowLegions.RemoveAll([Legion](const TWeakObjectPtr<ALegionUnit>& P) { return P.Get() == Legion || !P.IsValid(); });
}

void ALegionPlayerController::ClearSelection()
{
	for (const TWeakObjectPtr<ALegionUnit>& Ptr : SelectedLegions)
	{
		if (ALegionUnit* L = Ptr.Get()) { L->SetSelected(false); }
	}
	SelectedLegions.Reset();
}

void ALegionPlayerController::SetSingleSelection(ALegionUnit* Legion)
{
	ClearSelection();
	if (Legion && !Legion->IsWiped())
	{
		Legion->SetSelected(true);
		SelectedLegions.Add(Legion);
	}
}

void ALegionPlayerController::ToggleSelection(ALegionUnit* Legion)
{
	if (!Legion || Legion->IsWiped()) { return; }
	for (int32 i = 0; i < SelectedLegions.Num(); ++i)
	{
		if (SelectedLegions[i].Get() == Legion)
		{
			Legion->SetSelected(false);
			SelectedLegions.RemoveAt(i);
			return;
		}
	}
	Legion->SetSelected(true);
	SelectedLegions.Add(Legion);
}

void ALegionPlayerController::SelectLegionByIndex(int32 Index)
{
	OnKeySelect(Index);
}

void ALegionPlayerController::SetSelectedLegions(const TArray<ALegionUnit*>& Legions)
{
	ClearSelection();
	for (ALegionUnit* L : Legions)
	{
		if (L && !L->IsWiped() && L->GetTeam() == ELegionTeam::Player && !IsLegionSelected(L))
		{
			L->SetSelected(true);
			SelectedLegions.Add(L);
		}
	}
}

void ALegionPlayerController::SetLegionsFollowing(const TArray<ALegionUnit*>& Legions, bool bFollow)
{
	for (ALegionUnit* L : Legions)
	{
		if (!L || L->IsWiped() || L->GetTeam() != ELegionTeam::Player) { continue; }
		if (bFollow)
		{
			if (!IsLegionFollowing(L)) { FollowLegions.Add(L); }
		}
		else
		{
			StopFollow(L);
		}
	}
	if (bFollow) { FollowTimer = 0.0f; }
}

void ALegionPlayerController::ComputeSlotsForLegions(const TArray<ALegionUnit*>& Legions, const FVector& Center,
	const FVector& FacingDir, TArray<FVector>& OutSlots) const
{
	ComputeSlotsFor(Legions, Center, FacingDir, OutSlots);
}

// ---------------- 拾取 ----------------

ALegionUnit* ALegionPlayerController::PickLegion(FHitResult& OutHit) const
{
	// 1. 优先命中天空中的敌军部队 Logo (抬头瞄天才能锁定敌军集火, 彻底避免地面移动误触)
	if (const ALegionHUD* HUD = Cast<ALegionHUD>(MyHUD))
	{
		FVector2D AimScreen = FVector2D::ZeroVector;
		bool bHasAimScreen = false;
		if (bShowMouseCursor)
		{
			float MX = 0.0f, MY = 0.0f;
			if (GetMousePosition(MX, MY))
			{
				AimScreen = FVector2D(MX, MY);
				bHasAimScreen = true;
			}
		}
		else
		{
			int32 SX = 0, SY = 0;
			GetViewportSize(SX, SY);
			if (SX > 0 && SY > 0)
			{
				AimScreen = FVector2D(SX * 0.5, SY * 0.5);
				bHasAimScreen = true;
			}
		}

		if (bHasAimScreen)
		{
			if (ALegionUnit* SkyEnemy = HUD->PickEnemySkyBanner(AimScreen))
			{
				return SkyEnemy;
			}
		}
	}

	// 2. 地面射线只拾取我方兵团 (敌军地面 PickBox 已忽略 Visibility, 这里再做一次防误触兜底)
	ALegionUnit* GroundUnit = nullptr;
	if (bShowMouseCursor)
	{
		if (GetHitResultUnderCursor(ECC_Visibility, false, OutHit))
		{
			GroundUnit = Cast<ALegionUnit>(OutHit.GetActor());
		}
	}
	else
	{
		FVector Loc;
		FRotator Rot;
		GetPlayerViewPoint(Loc, Rot);
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LegionCrosshairPick), false);
		Q.AddIgnoredActor(GetPawn());
		if (GetWorld() && GetWorld()->LineTraceSingleByChannel(OutHit, Loc, Loc + Rot.Vector() * 80000.0f, ECC_Visibility, Q))
		{
			GroundUnit = Cast<ALegionUnit>(OutHit.GetActor());
		}
	}

	if (GroundUnit && GroundUnit->GetTeam() == ELegionTeam::Enemy)
	{
		return nullptr;
	}
	return GroundUnit;
}

bool ALegionPlayerController::TraceGroundAim(FVector& OutWorld) const
{
	FHitResult Hit;
	if (bShowMouseCursor)
	{
		if (GetHitResultUnderCursorForObjects({ UEngineTypes::ConvertToObjectType(ECC_WorldStatic) }, false, Hit))
		{
			OutWorld = Hit.Location;
			return true;
		}
		if (GetHitResultUnderCursor(ECC_Visibility, false, Hit))
		{
			OutWorld = Hit.Location;
			return true;
		}
		return false;
	}

	FVector Loc;
	FRotator Rot;
	GetPlayerViewPoint(Loc, Rot);
	FCollisionObjectQueryParams ObjParams;
	ObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LegionGroundAim), false);
	Q.AddIgnoredActor(GetPawn());
	if (GetWorld() && GetWorld()->LineTraceSingleByObjectType(Hit, Loc, Loc + Rot.Vector() * 90000.0f, ObjParams, Q))
	{
		OutWorld = Hit.Location;
		return true;
	}
	return false;
}

// ---------------- 鼠标 ----------------

