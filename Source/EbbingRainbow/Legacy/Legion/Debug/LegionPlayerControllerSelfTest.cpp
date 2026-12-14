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

void ALegionPlayerController::ERMapSelfTest()
{
	RunMapSelfTest(true);
}

void ALegionPlayerController::ERLegionAISelfTest()
{
	if (ALegionGameMode* GM = GetLegionGM(GetWorld()))
	{
		GM->RunLegionAISelfTest();
	}
}

void ALegionPlayerController::ERSkyBannerSelfTest()
{
	ALegionGameMode* GM = GetLegionGM(GetWorld());
	if (!GM || !GetPawn()) { return; }
	if (bMapOpen) { SetStrategicMapOpen(false); }

	ALegionUnit* P0 = nullptr;
	ALegionUnit* E0 = nullptr;
	for (ALegionUnit* L : GM->GetPlayerLegions()) { if (L && !L->IsWiped()) { P0 = L; break; } }
	for (ALegionUnit* L : GM->GetEnemyLegions())  { if (L && !L->IsWiped()) { E0 = L; break; } }
	if (!P0 || !E0)
	{
		UE_LOG(LogERLegion, Warning, TEXT("[SkyBannerSelfTest] FAIL: missing player or enemy legion"));
		return;
	}

	SetSingleSelection(P0);
	FVector CamLoc;
	FRotator CamRot;
	GetPlayerViewPoint(CamLoc, CamRot);

	// 1. 瞄准敌军地面身体: PickLegion 必须返回 nullptr (不会误触)
	const FRotator GroundAimRot = (E0->GetActorLocation() + FVector(0.0f, 0.0f, 120.0f) - CamLoc).Rotation();
	SetControlRotation(GroundAimRot);

	TWeakObjectPtr<ALegionPlayerController> WeakPC(this);
	TWeakObjectPtr<ALegionUnit> WeakP0(P0);
	TWeakObjectPtr<ALegionUnit> WeakE0(E0);

	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakPC, WeakP0, WeakE0](float)
	{
		ALegionPlayerController* PC = WeakPC.Get();
		ALegionUnit* P = WeakP0.Get();
		ALegionUnit* E = WeakE0.Get();
		if (!PC || !P || !E) { return false; }

		FHitResult Hit;
		ALegionUnit* GroundPick = PC->PickLegion(Hit);
		const bool bGroundSafe = (GroundPick != E);
		UE_LOG(LogERLegion, Log, TEXT("[SkyBannerSelfTest] %s: ground aim does not mis-pick enemy (picked=%s)"),
			bGroundSafe ? TEXT("PASS") : TEXT("FAIL"), *GetNameSafe(GroundPick));

		// 2. 抬头瞄准敌军天空 Logo: 等待下一帧 HUD 绘制后校验命中并模拟右键集火
		FVector Loc;
		FRotator Rot;
		PC->GetPlayerViewPoint(Loc, Rot);
		PC->SetControlRotation((E->GetSkyBannerWorldLocation() - Loc).Rotation());

		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakPC, WeakP0, WeakE0](float)
		{
			ALegionPlayerController* PC2 = WeakPC.Get();
			ALegionUnit* P2 = WeakP0.Get();
			ALegionUnit* E2 = WeakE0.Get();
			if (!PC2 || !P2 || !E2) { return false; }

			FHitResult SkyHit;
			ALegionUnit* SkyPick = PC2->PickLegion(SkyHit);
			const bool bSkyPicked = (SkyPick == E2);
			UE_LOG(LogERLegion, Log, TEXT("[SkyBannerSelfTest] %s: look-up sky banner picks enemy (picked=%s)"),
				bSkyPicked ? TEXT("PASS") : TEXT("FAIL"), *GetNameSafe(SkyPick));

			PC2->OnRightPressed();
			PC2->OnRightReleased();
			const bool bOrdered = (P2->GetAttackTarget() == E2);
			UE_LOG(LogERLegion, Log, TEXT("[SkyBannerSelfTest] %s: right-click on sky banner orders attack"),
				bOrdered ? TEXT("PASS") : TEXT("FAIL"));
			E2->RunExactHitSelfTest();
			return false;
		}), 0.15f);
		return false;
	}), 0.15f);
}

void ALegionPlayerController::RunMapSelfTest(bool bCloseAtEnd)
{
	ALegionGameMode* GM = GetLegionGM(GetWorld());
	ALegionHUD* HUD = Cast<ALegionHUD>(MyHUD);
	if (!GM || !HUD) { return; }
	if (!bMapOpen)
	{
		SetStrategicMapOpen(true);
		UE_LOG(LogERLegion, Log, TEXT("[MapSelfTest] map was closed -> opened it; run the command again once a frame has been drawn"));
		return;
	}

	int32 Fails = 0;
	auto Check = [&Fails](const char* Name, bool bOk)
	{
		UE_LOG(LogERLegion, Log, TEXT("[MapSelfTest] %s: %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), UTF8_TO_TCHAR(Name));
		if (!bOk) { ++Fails; }
	};

	int32 SX = 0, SY = 0;
	GetViewportSize(SX, SY);

	ALegionUnit* P0 = nullptr; ALegionUnit* P1 = nullptr; ALegionUnit* E0 = nullptr;
	for (ALegionUnit* L : GM->GetPlayerLegions())
	{
		if (L && !L->IsWiped()) { if (!P0) { P0 = L; } else if (!P1) { P1 = L; } }
	}
	for (ALegionUnit* L : GM->GetEnemyLegions())
	{
		if (L && !L->IsWiped()) { E0 = L; break; }
	}

	Check("battlefield paused while map open", GM->GetTacticalTimeMode() == ELegionTimeMode::Paused);
	Check("have 2 ally legions + 1 enemy", P0 && P1 && E0);
	if (!(P0 && P1 && E0)) { return; }

	FVector2D PC0, EC0;
	Check("ally badge laid out", HUD->GetStrategicBadgeCenter(P0, PC0));
	Check("enemy badge laid out", HUD->GetStrategicBadgeCenter(E0, EC0));

	ClearSelection();
	HandleMapClick(PC0, false);
	Check("click ally badge selects it", IsLegionSelected(P0) && SelectedLegions.Num() == 1);

	HandleMapClick(EC0, false);
	Check("then click enemy badge orders attack", P0->GetAttackTarget() == E0);

	// 空地机动: 找一个没有番号牌且在地图内的屏幕点
	SetSingleSelection(P1);
	FVector2D Empty = FVector2D::ZeroVector;
	bool bFound = false;
	for (int32 iy = 1; iy <= 6 && !bFound; ++iy)
	{
		for (int32 ix = 1; ix <= 6 && !bFound; ++ix)
		{
			const FVector2D Pt(SX * ix / 7.0, SY * iy / 7.0 + 40.0);
			const FVector2D UV = MapView.ScreenToUV(Pt, SX, SY);
			if (!HUD->PickStrategicBadge(Pt) && UV.X > 0.02 && UV.X < 0.98 && UV.Y > 0.02 && UV.Y < 0.98
				&& !ALegionHUD::GetMapReturnButtonRect(SX, SY).IsInside(Pt))
			{
				Empty = Pt; bFound = true;
			}
		}
	}
	Check("found an empty map point", bFound);
	if (bFound)
	{
		TestMover = P1;
		TestMoverStart = P1->GetActorLocation();
		HandleMapClick(Empty, false);
		Check("click empty ground orders move", P1->GetLegionState() == ELegionState::Moving && !P1->GetAttackTarget());
		const FVector Expected = GM->MinimapUVToWorld(MapView.ScreenToUV(Empty, SX, SY));
		Check("move destination is where the map was clicked", P1->HasMoveOrder() && FVector::Dist2D(P1->GetMoveDestination(), Expected) < 3000.0f);
		TArray<FVector> Path;
		P1->GetRemainingPath(Path);
		Check("move order exposes a path for the UI", Path.Num() > 0);
	}

	// 滚轮缩放: 鼠标下的地图点必须不动
	{
		const FVector2D Anchor(SX * 0.7, SY * 0.6);
		const FVector2D Before = MapView.ScreenToUV(Anchor, SX, SY);
		const float Z0 = MapView.Zoom;
		ZoomMapAt(+1, Anchor);
		const FVector2D After = MapView.ScreenToUV(Anchor, SX, SY);
		Check("wheel zoom-in grows zoom", MapView.Zoom > Z0 + 0.01f);
		Check("wheel zoom keeps point under cursor", FVector2D::Distance(Before, After) < 1e-3);
		for (int32 i = 0; i < 40; ++i) { ZoomMapAt(+1, Anchor); }
		Check("zoom clamps at max", FMath::IsNearlyEqual(MapView.Zoom, FLegionMapView::MaxZoom, 1e-3f));
		for (int32 i = 0; i < 60; ++i) { ZoomMapAt(-1, Anchor); }
		Check("zoom clamps at min", FMath::IsNearlyEqual(MapView.Zoom, FLegionMapView::MinZoom, 1e-3f));
		const FVector2D TL = MapView.UVToScreen(FVector2D(0, 0), SX, SY);
		const float Side = MapView.Side(SX, SY);
		Check("min zoom keeps whole map inside viewport", TL.X >= -1.0 && TL.Y >= -1.0 && TL.X + Side <= SX + 1.0 && TL.Y + Side <= SY + 1.0);
	}

	TestFails = Fails;

	if (bCloseAtEnd)
	{
		FinishMapSelfTest();
		return;
	}

	// 保持地图打开供截图: 放大到中等倍率并对准参战各方, 让命令线 / 终点靶标 / 朝向箭头清晰可见
	{
		FVector Mid = P0->GetActorLocation() + P1->GetActorLocation() + E0->GetActorLocation();
		Mid /= 3.0f;
		FVector2D UV;
		if (GM->WorldToMinimapUV(Mid, UV)) { MapView.CenterUV = UV; }
		MapView.Zoom = 2.4f;
		MapView.Clamp(SX, SY);
	}
}

void ALegionPlayerController::FinishMapSelfTest()
{
	ALegionGameMode* GM = GetLegionGM(GetWorld());
	if (!GM || !bMapOpen) { return; }

	int32 Fails = TestFails;
	int32 SX = 0, SY = 0;
	GetViewportSize(SX, SY);
	const FBox2D BR = ALegionHUD::GetMapReturnButtonRect(SX, SY);
	HandleMapClick(BR.GetCenter(), false);
	auto Check = [&Fails](const char* Name, bool bOk)
	{
		UE_LOG(LogERLegion, Log, TEXT("[MapSelfTest] %s: %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), UTF8_TO_TCHAR(Name));
		if (!bOk) { ++Fails; }
	};
	Check("return button closes map", !bMapOpen);
	Check("time mode restored after leaving map", GM->GetTacticalTimeMode() != ELegionTimeMode::Paused);
	UE_LOG(LogERLegion, Log, TEXT("[MapSelfTest] done: %s (%d failed)"), Fails == 0 ? TEXT("ALL PASS") : TEXT("HAS FAILURES"), Fails);

	// 返回战场后 4 秒: 被下令机动的兵团必须真的走出去了
	TWeakObjectPtr<ALegionUnit> Mover = TestMover;
	const FVector Start = TestMoverStart;
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Mover, Start](float)
	{
		if (const ALegionUnit* L = Mover.Get())
		{
			const float Moved = FVector::Dist2D(L->GetActorLocation(), Start);
			UE_LOG(LogERLegion, Log, TEXT("[MapSelfTest] %s: legion moved %.0f cm within 4s after returning to the battlefield"),
				Moved > 600.0f ? TEXT("PASS") : TEXT("FAIL"), Moved);
		}
		return false;
	}), 4.0f);
}

// ---------------- 编队 / 命令 ----------------

