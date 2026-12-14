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

void ALegionPlayerController::OnLeftPressed()
{
	if (IsGameplayInputBlocked()) { return; }
	float MX = 0.0f, MY = 0.0f;
	const bool bHasMouse = GetMousePosition(MX, MY);

	if (bMapOpen)
	{
		if (UERAICommandPanel::IsAnyPanelHoveredOrFocused()) { return; }
		if (!bHasMouse) { return; }
		bLeftDown = true;
		bMapDragged = false;
		LeftDragStartScreen = FVector2D(MX, MY);
		MapLastMouse = LeftDragStartScreen;
		return;
	}

	// 光标呼出时点击左上角小地图 → 进入等高线地图视角
	if (bShowMouseCursor && bHasMouse)
	{
		int32 SX = 0, SY = 0;
		GetViewportSize(SX, SY);
		if (SY > 0)
		{
			float MapX = 0.0f, MapY = 0.0f, MapSize = 0.0f;
			ALegionHUD::GetMinimapScreenRect(SY, MapX, MapY, MapSize);
			if (MX >= MapX && MX <= MapX + MapSize && MY >= MapY && MY <= MapY + MapSize)
			{
				SetStrategicMapOpen(true);
				return;
			}
		}
	}

	// 战场视角的左键 = 纯开火 (IA_Shoot), 指挥全部由右键承担
}

void ALegionPlayerController::OnLeftReleased()
{
	if (bBattleOverInputLocked || bDeploymentInputLocked || bPauseMenuOpen) { bLeftDown = false; return; }
	if (!bMapOpen)
	{
		bLeftDown = false;
		return;
	}

	const bool bWasClick = bLeftDown && !bMapDragged;
	bLeftDown = false;
	bMapDragged = false;
	if (bWasClick)
	{
		float MX = 0.0f, MY = 0.0f;
		if (GetMousePosition(MX, MY)) { HandleMapClick(FVector2D(MX, MY), false); }
	}
}

void ALegionPlayerController::OnMidPressed()
{
	if (IsGameplayInputBlocked()) { return; }
	if (!bMapOpen || UERAICommandPanel::IsAnyPanelHoveredOrFocused()) { return; }
	bMidDown = true;
	float MX = 0.0f, MY = 0.0f;
	if (GetMousePosition(MX, MY)) { MapLastMouse = FVector2D(MX, MY); }
}

void ALegionPlayerController::OnRightPressed()
{
	if (IsGameplayInputBlocked()) { return; }
	if (bMapOpen)
	{
		if (UERAICommandPanel::IsAnyPanelHoveredOrFocused()) { return; }
		float MX = 0.0f, MY = 0.0f;
		if (GetMousePosition(MX, MY)) { HandleMapClick(FVector2D(MX, MY), true); }
		return;
	}

	PruneInvalidSelections();

	FHitResult Hit;
	ALegionUnit* HitLegion = PickLegion(Hit);
	if (HitLegion && !HitLegion->IsWiped())
	{
		if (HitLegion->GetTeam() == ELegionTeam::Player)
		{
			// 点我方兵团: 选中/取消选中 (Ctrl 为累选/减选)
			const bool bMulti = IsInputKeyDown(EKeys::LeftControl) || IsInputKeyDown(EKeys::RightControl);
			if (bMulti) { ToggleSelection(HitLegion); }
			else if (SelectedLegions.Num() == 1 && SelectedLegions[0].Get() == HitLegion) { ClearSelection(); }
			else { SetSingleSelection(HitLegion); }
			return;
		}
		if (SelectedLegions.Num() > 0)
		{
			// 点敌方兵团/番号: 选中兵团集火
			OrderAttack(HitLegion);
			return;
		}
	}

	if (SelectedLegions.Num() == 0) { return; }

	FVector GroundPos;
	if (TraceGroundAim(GroundPos))
	{
		bRightDragging = true;
		RightDragStartWorld = GroundPos;
		RightDragCurrentWorld = GroundPos;
	}
}

void ALegionPlayerController::OnRightReleased()
{
	if (bBattleOverInputLocked || bDeploymentInputLocked || bPauseMenuOpen) { bRightDragging = false; return; }
	if (!bRightDragging) { return; }
	bRightDragging = false;

	PruneInvalidSelections();
	if (SelectedLegions.Num() == 0) { return; }

	const FVector DragDelta = RightDragCurrentWorld - RightDragStartWorld;
	if (DragDelta.Size2D() > 350.0f)
	{
		OrderFormationMove(RightDragStartWorld, DragDelta.GetSafeNormal2D(), true);
	}
	else
	{
		FVector AvgPos = FVector::ZeroVector;
		int32 Count = 0;
		for (const TWeakObjectPtr<ALegionUnit>& Ptr : SelectedLegions)
		{
			if (ALegionUnit* L = Ptr.Get()) { AvgPos += L->GetActorLocation(); ++Count; }
		}
		if (Count > 0) { AvgPos /= (float)Count; }
		const FVector ApproachDir = (RightDragStartWorld - AvgPos).GetSafeNormal2D();
		OrderFormationMove(RightDragStartWorld, ApproachDir.IsNearlyZero() ? FVector::ForwardVector : ApproachDir, false);
	}
}

// ---------------- 等高线地图视角 ----------------

void ALegionPlayerController::ResetMapView()
{
	int32 SX = 0, SY = 0;
	GetViewportSize(SX, SY);
	if (SX <= 0 || SY <= 0) { return; }

	// 初始铺满整个屏幕 (cover), 并以指挥官所在位置为中心
	MapView.Zoom = (float)FMath::Max(SX, SY) / (float)FMath::Min(SX, SY);
	MapView.CenterUV = FVector2D(0.5, 0.5);
	if (ALegionGameMode* GM = GetLegionGM(GetWorld()))
	{
		FVector2D UV;
		if (GetPawn() && GM->WorldToMinimapUV(GetPawn()->GetActorLocation(), UV)) { MapView.CenterUV = UV; }
	}
	MapView.Clamp(SX, SY);
}

void ALegionPlayerController::SetStrategicMapOpen(bool bOpen)
{
	if (bMapOpen == bOpen) { return; }
	ALegionGameMode* GM = GetLegionGM(GetWorld());

	if (bOpen)
	{
		PrevTimeMode = GM ? GM->GetTacticalTimeMode() : ELegionTimeMode::Normal;
		bRightDragging = false;
		bLeftDown = false;
		bMapDragged = false;
		bMidDown = false;
		bAltCursor = false;
		if (HoveredLegion.IsValid()) { HoveredLegion->SetHovered(false); }
		HoveredLegion = nullptr;
		bMapOpen = true;
		ResetMapView();
		if (GM) { GM->SetTacticalTimeMode(ELegionTimeMode::Paused); }
	}
	else
	{
		bMapOpen = false;
		bLeftDown = false;
		bMapDragged = false;
		bMidDown = false;
		if (GM && !GM->IsBattleOver()) { GM->SetTacticalTimeMode(PrevTimeMode); }
	}
	if (ALegionHUD* HUD = Cast<ALegionHUD>(MyHUD))
	{
		HUD->NotifyStrategicMapOpen(bMapOpen);
	}
	ApplyInputMode();
}

void ALegionPlayerController::OnMapWheel(int32 Dir)
{
	if (IsGameplayInputBlocked()) { return; }
	if (!bMapOpen || UERAICommandPanel::IsAnyPanelHoveredOrFocused()) { return; }
	float MX = 0.0f, MY = 0.0f;
	if (GetMousePosition(MX, MY)) { ZoomMapAt(Dir, FVector2D(MX, MY)); }
}

void ALegionPlayerController::ZoomMapAt(int32 Dir, const FVector2D& M)
{
	if (!bMapOpen) { return; }
	int32 SX = 0, SY = 0;
	GetViewportSize(SX, SY);
	if (SX <= 0 || SY <= 0) { return; }

	const FVector2D UVUnder = MapView.ScreenToUV(M, SX, SY);
	const float Factor = Dir > 0 ? MapZoomStep : 1.0f / MapZoomStep;
	MapView.Zoom = FMath::Clamp(MapView.Zoom * Factor, FLegionMapView::MinZoom, FLegionMapView::MaxZoom);
	// 保持鼠标下的地图点不动
	MapView.CenterUV = UVUnder - (M - FVector2D(SX * 0.5, SY * 0.5)) / (double)MapView.Side(SX, SY);
	MapView.Clamp(SX, SY);
}

void ALegionPlayerController::HandleMapClick(const FVector2D& ScreenPos, bool bRight)
{
	ALegionGameMode* GM = GetLegionGM(GetWorld());
	ALegionHUD* HUD = Cast<ALegionHUD>(MyHUD);
	if (!GM || !HUD) { SetStrategicMapOpen(false); return; }

	int32 SX = 0, SY = 0;
	GetViewportSize(SX, SY);

	// 专用「返回战场」按钮
	if (!bRight && ALegionHUD::GetMapReturnButtonRect(SX, SY).IsInside(ScreenPos))
	{
		SetStrategicMapOpen(false);
		return;
	}

	const bool bMulti = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift)
		|| IsInputKeyDown(EKeys::LeftControl) || IsInputKeyDown(EKeys::RightControl);

	// 番号牌: 我方 = 选中, 敌方 = 集火
	if (ALegionUnit* Hit = HUD->PickStrategicBadge(ScreenPos))
	{
		if (Hit->IsWiped()) { return; }
		if (Hit->GetTeam() == ELegionTeam::Player)
		{
			if (!bRight)
			{
				if (bMulti) { ToggleSelection(Hit); }
				else        { SetSingleSelection(Hit); }
			}
		}
		else
		{
			PruneInvalidSelections();
			OrderAttack(Hit);
		}
		return;
	}

	// 空地: 有选中则机动
	const FVector2D UV = MapView.ScreenToUV(ScreenPos, SX, SY);
	if (UV.X < 0.0 || UV.X > 1.0 || UV.Y < 0.0 || UV.Y > 1.0) { return; }

	PruneInvalidSelections();
	if (SelectedLegions.Num() == 0) { return; }

	const FVector WorldPt = GM->MinimapUVToWorld(UV);
	FVector AvgPos = FVector::ZeroVector;
	int32 Count = 0;
	for (const TWeakObjectPtr<ALegionUnit>& Ptr : SelectedLegions)
	{
		if (ALegionUnit* L = Ptr.Get()) { AvgPos += L->GetActorLocation(); ++Count; }
	}
	if (Count > 0) { AvgPos /= (float)Count; }
	const FVector ApproachDir = (WorldPt - AvgPos).GetSafeNormal2D();
	OrderFormationMove(WorldPt, ApproachDir.IsNearlyZero() ? FVector::ForwardVector : ApproachDir, false);
}


void ALegionPlayerController::ComputeSlotsFor(const TArray<ALegionUnit*>& Legions, const FVector& Center,
	const FVector& FacingDir, TArray<FVector>& OutSlots) const
{
	OutSlots.Reset();
	const int32 N = Legions.Num();
	if (N == 0) { return; }

	const FVector Fwd = FacingDir.IsNearlyZero() ? FVector::ForwardVector : FacingDir.GetSafeNormal2D();
	const FVector Right(-Fwd.Y, Fwd.X, 0.0f);
	const float SlotSpacing = 1250.0f;

	float MinX = -MAX_FLT, MaxX = MAX_FLT, MinY = -MAX_FLT, MaxY = MAX_FLT;
	if (ALegionGameMode* GM = GetLegionGM(GetWorld()))
	{
		const FVector C = GM->GetDeployCenter();
		const float E = GM->GetBattlefieldHalfExtent();
		MinX = C.X - E; MaxX = C.X + E;
		MinY = C.Y - E; MaxY = C.Y + E;
	}

	const float StartOffset = -0.5f * (N - 1) * SlotSpacing;
	for (int32 i = 0; i < N; ++i)
	{
		FVector Slot = Center + Right * (StartOffset + i * SlotSpacing);
		Slot.X = FMath::Clamp(Slot.X, MinX, MaxX);
		Slot.Y = FMath::Clamp(Slot.Y, MinY, MaxY);
		OutSlots.Add(Slot);
	}
}

void ALegionPlayerController::ComputeFormationSlots(const FVector& Center, const FVector& FacingDir, TArray<FVector>& OutSlots) const
{
	TArray<ALegionUnit*> Valid;
	for (const TWeakObjectPtr<ALegionUnit>& Ptr : SelectedLegions)
	{
		if (ALegionUnit* L = Ptr.Get())
		{
			if (!L->IsWiped()) { Valid.Add(L); }
		}
	}
	ComputeSlotsFor(Valid, Center, FacingDir, OutSlots);
}

void ALegionPlayerController::OrderFormationMove(const FVector& Center, const FVector& FacingDir, bool bUseCustomFacing)
{
	TArray<FVector> Slots;
	ComputeFormationSlots(Center, FacingDir, Slots);
	const float Yaw = FacingDir.Rotation().Yaw;

	int32 SlotIdx = 0;
	for (const TWeakObjectPtr<ALegionUnit>& Ptr : SelectedLegions)
	{
		ALegionUnit* L = Ptr.Get();
		if (!L || L->IsWiped()) { continue; }
		StopFollow(L);
		const FVector Dest = Slots.IsValidIndex(SlotIdx) ? Slots[SlotIdx] : Center;
		L->CommandMoveTo(Dest, bUseCustomFacing ? Yaw : 1000.0f);
		++SlotIdx;
	}
}

void ALegionPlayerController::OrderAttack(ALegionUnit* Target)
{
	if (!Target || Target->IsWiped()) { return; }
	for (const TWeakObjectPtr<ALegionUnit>& Ptr : SelectedLegions)
	{
		if (ALegionUnit* Sel = Ptr.Get())
		{
			if (!Sel->IsWiped() && Sel != Target && Target->GetTeam() != Sel->GetTeam())
			{
				StopFollow(Sel);
				Sel->CommandAttack(Target);
			}
		}
	}
}

// ---------------- 键盘 ----------------

void ALegionPlayerController::OnKeySelect(int32 Index)
{
	if (bBattleOverInputLocked || bDeploymentInputLocked || bPauseMenuOpen || UERAICommandPanel::IsAnyTextInputFocused()) { return; }
	ALegionGameMode* GM = GetLegionGM(GetWorld());
	if (!GM) { return; }
	const TArray<TObjectPtr<ALegionUnit>>& Ls = GM->GetPlayerLegions();
	if (Ls.IsValidIndex(Index) && Ls[Index] && !Ls[Index]->IsWiped())
	{
		SetSingleSelection(Ls[Index]);
		if (bMapOpen)
		{
			int32 SX = 0, SY = 0;
			GetViewportSize(SX, SY);
			FVector2D UV;
			if (GM->WorldToMinimapUV(Ls[Index]->GetActorLocation(), UV))
			{
				MapView.CenterUV = UV;
				MapView.Clamp(SX, SY);
			}
		}
	}
}

void ALegionPlayerController::OnKeyX()
{
	if (bBattleOverInputLocked || bDeploymentInputLocked || bPauseMenuOpen || UERAICommandPanel::IsAnyTextInputFocused()) { return; }
	PruneInvalidSelections();
	for (const TWeakObjectPtr<ALegionUnit>& Ptr : SelectedLegions)
	{
		if (ALegionUnit* L = Ptr.Get())
		{
			StopFollow(L);
			L->CommandHalt();
		}
	}
}

void ALegionPlayerController::OnKeyG()
{
	if (bBattleOverInputLocked || bDeploymentInputLocked || bPauseMenuOpen || UERAICommandPanel::IsAnyTextInputFocused()) { return; }
	if (ALegionGameMode* GM = GetLegionGM(GetWorld()))
	{
		FollowLegions.Reset();
		GM->AllOutAssault(ELegionTeam::Player);
	}
}

void ALegionPlayerController::OnKeyF()
{
	if (bBattleOverInputLocked || bDeploymentInputLocked || bPauseMenuOpen || UERAICommandPanel::IsAnyTextInputFocused()) { return; }
	ALegionGameMode* GM = GetLegionGM(GetWorld());
	if (!GM) { return; }
	PruneInvalidSelections();

	TArray<ALegionUnit*> Targets;
	for (const TWeakObjectPtr<ALegionUnit>& Ptr : SelectedLegions)
	{
		if (ALegionUnit* L = Ptr.Get()) { Targets.Add(L); }
	}
	if (Targets.Num() == 0)
	{
		for (ALegionUnit* L : GM->GetPlayerLegions())
		{
			if (L && !L->IsWiped()) { Targets.Add(L); }
		}
	}

	bool bAllFollowing = Targets.Num() > 0;
	for (ALegionUnit* L : Targets)
	{
		if (!IsLegionFollowing(L)) { bAllFollowing = false; break; }
	}
	for (ALegionUnit* L : Targets)
	{
		if (bAllFollowing) { StopFollow(L); }
		else if (!IsLegionFollowing(L)) { FollowLegions.Add(L); }
	}
	FollowTimer = 0.0f;
}

void ALegionPlayerController::OnKeyGuard()
{
	if (bBattleOverInputLocked || bDeploymentInputLocked || bPauseMenuOpen || UERAICommandPanel::IsAnyTextInputFocused()) { return; }
	ALegionGameMode* GM = GetLegionGM(GetWorld());
	if (!GM) { return; }
	PruneInvalidSelections();

	TArray<ALegionUnit*> Targets;
	for (const TWeakObjectPtr<ALegionUnit>& Ptr : SelectedLegions)
	{
		if (ALegionUnit* L = Ptr.Get()) { Targets.Add(L); }
	}
	if (Targets.Num() == 0)
	{
		for (ALegionUnit* L : GM->GetPlayerLegions())
		{
			if (L && !L->IsWiped()) { Targets.Add(L); }
		}
	}

	const float Yaw = GetControlRotation().Yaw;
	for (ALegionUnit* L : Targets)
	{
		StopFollow(L);
		if (L->GetDirective() == ELegionDirective::Guard)
		{
			L->CommandHalt();
		}
		else
		{
			L->CommandGuard(L->GetActorLocation(), Yaw);
		}
	}
}

void ALegionPlayerController::OnKeyPatrol()
{
	if (bBattleOverInputLocked || bDeploymentInputLocked || bPauseMenuOpen || UERAICommandPanel::IsAnyTextInputFocused()) { return; }
	ALegionGameMode* GM = GetLegionGM(GetWorld());
	if (!GM) { return; }
	PruneInvalidSelections();

	TArray<ALegionUnit*> Targets;
	for (const TWeakObjectPtr<ALegionUnit>& Ptr : SelectedLegions)
	{
		if (ALegionUnit* L = Ptr.Get()) { Targets.Add(L); }
	}
	if (Targets.Num() == 0)
	{
		for (ALegionUnit* L : GM->GetPlayerLegions())
		{
			if (L && !L->IsWiped()) { Targets.Add(L); }
		}
	}
	if (Targets.Num() == 0) { return; }

	FVector AimWorld = FVector::ZeroVector;
	const bool bHasAim = !bMapOpen && TraceGroundAim(AimWorld);
	for (int32 i = 0; i < Targets.Num(); ++i)
	{
		ALegionUnit* L = Targets[i];
		StopFollow(L);
		const FVector Start = L->GetActorLocation();
		FVector Dest = Start + L->GetFacingVector() * 1600.0f;
		if (bHasAim && FVector::Dist2D(Start, AimWorld) > 650.0f)
		{
			Dest = AimWorld + FVector((float)(i % 2) * 450.0f, 0.0f, 0.0f);
		}
		else
		{
			const FVector Side = FVector(-L->GetFacingVector().Y, L->GetFacingVector().X, 0.0f);
			Dest = Start + Side * ((i % 2 == 0 ? 1.0f : -1.0f) * 1600.0f);
		}
		L->CommandPatrol({ Start, Dest });
	}
}

void ALegionPlayerController::OnKeyRecon()
{
	if (bBattleOverInputLocked || bDeploymentInputLocked || bPauseMenuOpen || UERAICommandPanel::IsAnyTextInputFocused()) { return; }
	ALegionGameMode* GM = GetLegionGM(GetWorld());
	if (!GM) { return; }
	PruneInvalidSelections();

	TArray<ALegionUnit*> Targets;
	for (const TWeakObjectPtr<ALegionUnit>& Ptr : SelectedLegions)
	{
		if (ALegionUnit* L = Ptr.Get()) { Targets.Add(L); }
	}
	if (Targets.Num() == 0)
	{
		for (ALegionUnit* L : GM->GetPlayerLegions())
		{
			if (L && !L->IsWiped()) { Targets.Add(L); }
		}
	}
	for (ALegionUnit* L : Targets)
	{
		StopFollow(L);
		L->CommandRecon();
	}
}

void ALegionPlayerController::OnEscape()
{
	if (bBattleOverInputLocked || bDeploymentInputLocked) { return; }
	if (bPauseMenuOpen)
	{
		if (ALegionHUD* HUD = Cast<ALegionHUD>(MyHUD))
		{
			if (HUD->IsPauseSettingsOpen())
			{
				HUD->ClosePauseSettings();
				return;
			}
		}
		SetPauseMenuOpen(false);
		return;
	}
	if (UERAICommandPanel::IsAnyTextInputFocused()) { return; }
	if (bMapOpen)
	{
		SetStrategicMapOpen(false);
		return;
	}
	SetPauseMenuOpen(true);
}

void ALegionPlayerController::OnKeyMapToggle()
{
	if (bBattleOverInputLocked || bDeploymentInputLocked || bPauseMenuOpen || UERAICommandPanel::IsAnyTextInputFocused()) { return; }
	SetStrategicMapOpen(!bMapOpen);
}

void ALegionPlayerController::OnKeyRestart()
{
	if (bBattleOverInputLocked || bDeploymentInputLocked || bPauseMenuOpen || UERAICommandPanel::IsAnyTextInputFocused()) { return; }
	if (UWorld* World = GetWorld())
	{
		UGameplayStatics::SetGamePaused(this, false);
		UGameplayStatics::SetGlobalTimeDilation(World, 1.0f);
		UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this, true)));
	}
}
