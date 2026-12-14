// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/Legion/UI/LegionHUD.h"

#include "Blueprint/UserWidget.h"
#include "Legacy/Campaign/GalacticCampaignTypes.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "TextureResource.h"
#include "Legacy/Legion/UI/LegionDeployScreen.h"
#include "Legacy/Legion/Core/LegionGameMode.h"
#include "Legacy/Legion/UI/LegionHUDWidget.h"
#include "Legacy/Legion/UI/LegionPauseScreen.h"
#include "Legacy/Legion/Core/LegionPlayerController.h"
#include "Legacy/Legion/Units/LegionUnit.h"
#include "Environment/LegionWeather.h"
#include "GameFramework/PlayerController.h"
#include "Legacy/UI/Campaign/ERGalaCommandPanel.h"
#include "UI/Common/ERUIStatics.h"
#include "UI/Common/ERUITheme.h"


void ALegionHUD::BeginPlay()
{
	Super::BeginPlay();
	LoadPlaceholderLogos();
	if (APlayerController* PC = GetOwningPlayerController())
	{
		Widget = CreateWidget<ULegionHUDWidget>(PC, ULegionHUDWidget::StaticClass());
		if (Widget)
		{
			Widget->AddToViewport(0);
		}

		// 出击部署接驳屏: 战斗未打响时铺满全屏, 封锁输入并轮询流送/植被就绪度;
		// 就绪后由玩家点击「接入虹膜」才真正开战 (自动化链路 GameMode 会直接置 bBattleStarted, 不进此分支)
		ALegionGameMode* GM = GetWorld() ? Cast<ALegionGameMode>(GetWorld()->GetAuthGameMode()) : nullptr;
		if (GM && !GM->IsBattleStarted())
		{
			if (ULegionDeployScreen* Screen = CreateWidget<ULegionDeployScreen>(PC, ULegionDeployScreen::StaticClass()))
			{
				Screen->SetupInteractive();
				Screen->AddToViewport(500);
				if (ALegionPlayerController* LPC = Cast<ALegionPlayerController>(PC))
				{
					LPC->SetDeploymentInputLocked(true);
				}
			}
		}
	}
}

void ALegionHUD::LoadPlaceholderLogos()
{
	AllyClassLogos.Reset();
	EnemyClassLogos.Reset();
	static const ELegionClass Classes[4] = {
		ELegionClass::Shieldbearer, ELegionClass::Pikeman, ELegionClass::Vanguard, ELegionClass::Marksman
	};
	for (ELegionClass Cls : Classes)
	{
		if (UTexture2D* AllyTex = LoadObject<UTexture2D>(nullptr, ERGalacticMeta::GetClassLogoAssetPath(Cls, true)))
		{
			AllyClassLogos.Add(Cls, AllyTex);
		}
		if (UTexture2D* EnemyTex = LoadObject<UTexture2D>(nullptr, ERGalacticMeta::GetClassLogoAssetPath(Cls, false)))
		{
			EnemyClassLogos.Add(Cls, EnemyTex);
		}
	}
}

UTexture2D* ALegionHUD::GetClassLogoTexture(ELegionClass Archetype, bool bAlly) const
{
	const TMap<ELegionClass, TObjectPtr<UTexture2D>>& Map = bAlly ? AllyClassLogos : EnemyClassLogos;
	if (const TObjectPtr<UTexture2D>* Found = Map.Find(Archetype))
	{
		return Found->Get();
	}
	return nullptr;
}

void ALegionHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (SettingsPanel)
	{
		SettingsPanel->RemoveFromParent();
		SettingsPanel = nullptr;
	}
	if (PauseScreen)
	{
		PauseScreen->RemoveFromParent();
		PauseScreen = nullptr;
	}
	if (Widget)
	{
		Widget->RemoveFromParent();
		Widget = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void ALegionHUD::SetPauseMenuVisible(bool bVisible)
{
	APlayerController* PC = GetOwningPlayerController();
	if (!PC) { return; }

	if (bVisible)
	{
		if (!PauseScreen)
		{
			PauseScreen = CreateWidget<ULegionPauseScreen>(PC, ULegionPauseScreen::StaticClass());
			if (PauseScreen)
			{
				TWeakObjectPtr<ALegionPlayerController> WeakPC(Cast<ALegionPlayerController>(PC));
				TWeakObjectPtr<ALegionHUD> WeakHUD(this);
				PauseScreen->OnResumeClicked.BindLambda([WeakPC]()
				{
					if (ALegionPlayerController* LPC = WeakPC.Get()) { LPC->SetPauseMenuOpen(false); }
				});
				PauseScreen->OnAbortClicked.BindLambda([WeakPC]()
				{
					if (ALegionPlayerController* LPC = WeakPC.Get()) { LPC->AbortBattleFromPause(); }
				});
				PauseScreen->OnSettingsClicked.BindLambda([WeakHUD]()
				{
					if (ALegionHUD* H = WeakHUD.Get()) { H->OpenPauseSettings(); }
				});
				PauseScreen->AddToViewport(200);
			}
		}
		if (PauseScreen)
		{
			PauseScreen->ShowPauseMenu();
		}
		if (Widget)
		{
			Widget->SetPauseMenuMode(true);
		}
		return;
	}

	if (SettingsPanel && SettingsPanel->IsPanelOpen())
	{
		SettingsPanel->ClosePanel();
	}
	if (PauseScreen)
	{
		PauseScreen->HidePauseMenu();
	}
	if (Widget)
	{
		Widget->SetPauseMenuMode(false);
	}
}

void ALegionHUD::OpenPauseSettings()
{
	APlayerController* PC = GetOwningPlayerController();
	if (!PC) { return; }

	if (!SettingsPanel)
	{
		SettingsPanel = CreateWidget<UERGalaCommandPanel>(PC, UERGalaCommandPanel::StaticClass());
		if (SettingsPanel)
		{
			SettingsPanel->OnPanelClosed.AddUniqueDynamic(this, &ALegionHUD::HandlePauseSettingsClosed);
			SettingsPanel->AddToViewport(250);
		}
	}
	if (PauseScreen)
	{
		PauseScreen->HidePauseMenu();
	}
	if (SettingsPanel)
	{
		SettingsPanel->OpenPanel(3, true);
	}
}

void ALegionHUD::ClosePauseSettings()
{
	if (SettingsPanel && SettingsPanel->IsPanelOpen())
	{
		SettingsPanel->ClosePanel();
	}
}

void ALegionHUD::HandlePauseSettingsClosed()
{
	if (ALegionPlayerController* PC = Cast<ALegionPlayerController>(GetOwningPlayerController()))
	{
		if (PC->IsPauseMenuOpen() && PauseScreen)
		{
			PauseScreen->ShowPauseMenu();
		}
	}
}

bool ALegionHUD::IsPauseMenuVisible() const
{
	return PauseScreen && PauseScreen->IsPauseMenuVisible();
}

bool ALegionHUD::IsPauseSettingsOpen() const
{
	return SettingsPanel && SettingsPanel->IsPanelOpen();
}

void ALegionHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas) { return; }

	UWorld* World = GetWorld();
	ALegionGameMode* GM = World ? Cast<ALegionGameMode>(World->GetAuthGameMode()) : nullptr;
	ALegionPlayerController* PC = Cast<ALegionPlayerController>(GetOwningPlayerController());
	if (!GM || !PC) { return; }

	// 战终结算或暂停菜单期间: 隐藏所有战场 2D/3D 叠层 (雨丝/阵型圈/番号/小地图/准星)
	if (GM->IsBattleOver() || PC->IsPauseMenuOpen())
	{
		EnemySkyBannerEntries.Reset();
		return;
	}

	// 等高线地图视角: 全屏地图接管整个画面
	if (PC->IsStrategicMapOpen())
	{
		EnemySkyBannerEntries.Reset();
		DrawStrategicMap(GM, PC);
		return;
	}

	EnemySkyBannerEntries.Reset();

	// 0. 轻量气象颗粒层 (骤雨斜线 / 硝烟余烬)
	{
		const FLegionWeatherSpec& Weather = FLegionWeatherSystem::GetSpec(GM->GetActiveWeatherPreset());
		if (Weather.PrecipIntensity > 0.01f && Canvas->SizeX > 0 && Canvas->SizeY > 0)
		{
			const float Time = World->GetTimeSeconds();
			const int32 Count = FMath::RoundToInt((Weather.bPrecipAsh ? 44.0f : 72.0f) * Weather.PrecipIntensity);
			for (int32 i = 0; i < Count; ++i)
			{
				const uint32 H1 = (uint32)(i * 73856093) ^ 0x9E3779B9u;
				const uint32 H2 = (uint32)(i * 19349663) ^ 0x85EBCA6Bu;
				const float SeedX = (float)(H1 & 0xFFFF) / 65535.0f;
				const float SeedY = (float)(H2 & 0xFFFF) / 65535.0f;
				const float Speed = 0.7f + 0.6f * ((float)((H1 >> 16) & 0xFF) / 255.0f);

				if (Weather.bPrecipAsh)
				{
					const float X = FMath::Fmod(SeedX + Time * 0.045f * Speed + 0.03f * FMath::Sin(Time * 1.4f + i), 1.0f) * Canvas->SizeX;
					const float Y = (1.0f - FMath::Fmod(SeedY + Time * 0.065f * Speed, 1.0f)) * Canvas->SizeY;
					const float Sz = 2.0f + (i % 2);
					const FLinearColor Col = (i % 3 == 0)
						? FLinearColor(0.98f, 0.52f, 0.16f, 0.42f)
						: FLinearColor(0.24f, 0.22f, 0.21f, 0.34f);
					DrawRect(Col, X, Y, Sz, Sz);
				}
				else
				{
					const float X = FMath::Fmod(SeedX - Time * 0.22f * Speed + 10.0f, 1.0f) * Canvas->SizeX;
					const float Y = FMath::Fmod(SeedY + Time * 1.35f * Speed, 1.0f) * Canvas->SizeY;
					const float Len = 34.0f + 18.0f * Speed;
					const FLinearColor RainCol(0.55f, 0.66f, 0.80f, 0.07f);
					DrawLine(X, Y, X - Len * 0.15f, Y + Len, RainCol, 1.0f);
				}
			}
		}
	}
	// 曳光束与实体子弹 Canvas 线 (2026-12-03 恢复兜底: 光弹 ISM 管线尚未在实机验证可见,
	// 待 LegionBoltFX 组件渲染问题定位后再行移除; 两套绘制并存期光弹调试成本为零)
	for (const FLegionTracerBeam& B : GM->GetTracerBeams())
	{
		const float Alpha = FMath::Clamp(B.Remaining / FMath::Max(0.01f, B.Duration), 0.0f, 1.0f);
		FLinearColor C = B.Color;
		C.A *= Alpha;
		DrawProjectedLine(B.Start, B.End, C, 2.2f);
	}
	for (const FLegionBullet& B : GM->GetBullets())
	{
		const FVector Tail = B.Pos - B.Vel * 0.016f;
		const FLinearColor C = (B.Team == ELegionTeam::Player)
			? FLinearColor(0.35f, 0.9f, 1.0f, 0.95f)
			: FLinearColor(1.0f, 0.38f, 0.16f, 0.95f);
		DrawProjectedLine(Tail, B.Pos, C, 1.6f);
	}


	// 2. 敌军增援空降点预警
	const float Now = GM->GetBattleElapsed();
	for (const FPendingEnemyWave& PW : GM->GetPendingWaves())
	{
		if (PW.bSpawned) { continue; }
		const float Rem = FMath::Max(0.0f, PW.Spec.DelaySeconds - Now);
		const FString Label = FString::Printf(TEXT("增援空降 %s ×%d"),
			*ERGalacticMeta::GetClassCode(PW.Spec.Archetype), PW.Spec.SoldierCount);
		DrawDropZoneWarning(PW.DropLocation, Label, Rem);
	}

	// 3. 右键拖拽阵型预览与朝向箭头
	if (PC->IsRightDragActive())
	{
		FVector DragStart, DragEnd;
		PC->GetRightDragWorld(DragStart, DragEnd);
		const FVector Delta = DragEnd - DragStart;
		const FVector FacingDir = (Delta.Size2D() > 150.0f) ? Delta.GetSafeNormal2D() : FVector::ForwardVector;

		TArray<FVector> Slots;
		PC->ComputeFormationSlots(DragStart, FacingDir, Slots);

		const FLinearColor Gold(0.96f, 0.56f, 0.04f, 0.92f);
		const FVector Right(-FacingDir.Y, FacingDir.X, 0.0f);
		for (const FVector& Slot : Slots)
		{
			const FVector P1 = Slot - Right * 460.0f + FVector(0, 0, 50);
			const FVector P2 = Slot + Right * 460.0f + FVector(0, 0, 50);
			DrawProjectedLine(P1, P2, Gold, 3.0f);
			DrawProjectedLine(Slot + FVector(0, 0, 50), Slot + FacingDir * 520.0f + FVector(0, 0, 50), Gold, 2.5f);
		}
		if (Delta.Size2D() > 150.0f)
		{
			DrawProjectedLine(DragStart + FVector(0, 0, 55), DragEnd + FVector(0, 0, 55), FLinearColor::White, 2.0f);
		}
	}

	// 3.5 我方兵团的命令反馈: 地面路线 / 终点环 / 朝向箭头 / 集火连线
	DrawOrderOverlays(GM, PC);

	// 4. 我方兵团地面战术旗标 + 敌方兵团直插天空部队 Logo (按距离由远到近绘制, 近处优先叠层)
	for (ALegionUnit* L : GM->GetPlayerLegions())
	{
		if (L && !L->IsWiped())
		{
			DrawUnitBadge(L, PC->IsLegionSelected(L));
		}
	}

	// 收集当前我方已下达集火的敌方目标集合 (用于在天空 Logo 上亮起集火锁定标记)
	TSet<const ALegionUnit*> FocusedEnemies;
	const bool bHasSelected = PC->GetSelectedLegions().Num() > 0;
	for (ALegionUnit* Ally : GM->GetPlayerLegions())
	{
		if (!Ally || Ally->IsWiped()) { continue; }
		if (bHasSelected && !PC->IsLegionSelected(Ally)) { continue; }
		if (const ALegionUnit* Tgt = Ally->GetAttackTarget())
		{
			if (!Tgt->IsWiped()) { FocusedEnemies.Add(Tgt); }
		}
	}

	FVector CamLoc = FVector::ZeroVector;
	FRotator CamRot = FRotator::ZeroRotator;
	PC->GetPlayerViewPoint(CamLoc, CamRot);

	TArray<ALegionUnit*> SortedEnemies;
	for (ALegionUnit* L : GM->GetEnemyLegions())
	{
		if (L && !L->IsWiped()) { SortedEnemies.Add(L); }
	}
	SortedEnemies.Sort([&CamLoc](const ALegionUnit& A, const ALegionUnit& B)
	{
		return FVector::DistSquared(A.GetSkyBannerWorldLocation(), CamLoc)
			> FVector::DistSquared(B.GetSkyBannerWorldLocation(), CamLoc);
	});
	for (ALegionUnit* L : SortedEnemies)
	{
		DrawUnitBadge(L, false);
		DrawEnemySkyBanner(L, PC, PC->GetAimedLegion() == L, FocusedEnemies.Contains(L));
	}

	// 5. 左键框选矩形
	if (PC->IsMarqueeActive())
	{
		FVector2D MinP, MaxP;
		PC->GetMarqueeScreenRect(MinP, MaxP);
		const float W = MaxP.X - MinP.X;
		const float H = MaxP.Y - MinP.Y;
		if (W > 2.0f && H > 2.0f)
		{
			DrawRect(FLinearColor(0.05f, 0.56f, 0.94f, 0.14f), MinP.X, MinP.Y, W, H);
			const FLinearColor Border(0.96f, 0.56f, 0.04f, 0.92f);
			DrawLine(MinP.X, MinP.Y, MaxP.X, MinP.Y, Border, 1.5f);
			DrawLine(MaxP.X, MinP.Y, MaxP.X, MaxP.Y, Border, 1.5f);
			DrawLine(MaxP.X, MaxP.Y, MinP.X, MaxP.Y, Border, 1.5f);
			DrawLine(MinP.X, MaxP.Y, MinP.X, MinP.Y, Border, 1.5f);
		}
	}

	if (!GM->IsBattleOver())
	{
		// 6. 左上角黑白等高线小地图 (点击/按 M 进入等高线地图视角)
		DrawMinimap(GM, PC);

		// 7. 第一人称准星 (光标呼出时不画)
		DrawCrosshair(PC);
	}
}

void ALegionHUD::DrawOrderOverlays(ALegionGameMode* GM, ALegionPlayerController* PC)
{
	const UERUITheme* T = ERUI::Theme();
	const FLinearColor Gold(0.96f, 0.56f, 0.04f, 1.0f);
	const FLinearColor Hostile(1.0f, 0.25f, 0.18f, 1.0f);
	const FVector Up(0.0f, 0.0f, 55.0f);

	auto Ring = [&](const FVector& C, float R, const FLinearColor& Col, float Th)
	{
		constexpr int32 Segs = 20;
		for (int32 s = 0; s < Segs; ++s)
		{
			const float A0 = (float)s / Segs * 2.0f * PI;
			const float A1 = (float)(s + 1) / Segs * 2.0f * PI;
			DrawProjectedLine(C + FVector(FMath::Cos(A0) * R, FMath::Sin(A0) * R, 0.0f),
				C + FVector(FMath::Cos(A1) * R, FMath::Sin(A1) * R, 0.0f), Col, Th);
		}
	};
	auto Arrow = [&](const FVector& From, const FVector& To, const FLinearColor& Col, float Head, float Th)
	{
		DrawProjectedLine(From, To, Col, Th);
		const FVector D = (To - From).GetSafeNormal2D();
		const FVector N(-D.Y, D.X, 0.0f);
		DrawProjectedLine(To, To - D * Head + N * Head * 0.55f, Col, Th);
		DrawProjectedLine(To, To - D * Head - N * Head * 0.55f, Col, Th);
	};

	for (ALegionUnit* L : GM->GetPlayerLegions())
	{
		if (!L || L->IsWiped()) { continue; }
		const bool bSel = PC->IsLegionSelected(L);
		const float Th = bSel ? 2.4f : 1.3f;

		if (ALegionUnit* Tgt = L->GetAttackTarget())
		{
			if (Tgt->IsWiped()) { continue; }
			FLinearColor C = Hostile;
			C.A = bSel ? 0.9f : 0.4f;
			const FVector A = L->GetActorLocation() + Up;
			const FVector B = Tgt->GetActorLocation() + Up;
			Arrow(A, B, C, 260.0f, Th);
			Ring(Tgt->GetActorLocation() + Up, 420.0f, C, Th);
		}
		else if (L->HasMoveOrder())
		{
			FLinearColor C = bSel ? Gold : T->AllyMark;
			C.A = bSel ? 0.95f : 0.45f;

			TArray<FVector> Path;
			L->GetRemainingPath(Path);
			FVector Prev = L->GetActorLocation() + Up;
			FVector BeforeLast = Prev;
			FVector Last = Prev;
			for (const FVector& W : Path)
			{
				const FVector P = W + Up;
				DrawProjectedLine(Prev, P, C, Th);
				BeforeLast = Prev;
				Last = P;
				Prev = P;
			}

			Ring(Last, 260.0f, C, Th);
			FVector Face = (Last - BeforeLast).GetSafeNormal2D();
			if (L->HasCustomFacing()) { Face = FRotator(0.0f, L->GetDesiredFacingYaw(), 0.0f).Vector(); }
			if (!Face.IsNearlyZero()) { Arrow(Last + Face * 260.0f, Last + Face * 900.0f, C, 220.0f, Th + 0.4f); }
		}

		// 巡逻航线 & 戒备扇面 3D 辅助标示
		if (L->GetDirective() == ELegionDirective::Patrol && L->GetPatrolWaypoints().Num() >= 2)
		{
			const TArray<FVector>& Pts = L->GetPatrolWaypoints();
			FLinearColor PCCol(0.28f, 0.85f, 0.72f, bSel ? 0.85f : 0.35f);
			for (int32 p = 0; p < Pts.Num(); ++p)
			{
				const FVector WP = Pts[p] + Up;
				Ring(WP, 160.0f, PCCol, 1.3f);
				if (p + 1 < Pts.Num())
				{
					DrawProjectedLine(WP, Pts[p + 1] + Up, PCCol, 1.3f);
				}
			}
		}
		else if (L->GetDirective() == ELegionDirective::Guard)
		{
			FLinearColor GCol(0.32f, 0.72f, 0.98f, bSel ? 0.85f : 0.38f);
			const FVector Ctr = L->GetGuardAnchor() + Up;
			const float BaseY = L->GetFacingYaw();
			for (int32 s = -3; s < 3; ++s)
			{
				const float A0 = FMath::DegreesToRadians(BaseY + s * 10.0f);
				const float A1 = FMath::DegreesToRadians(BaseY + (s + 1) * 10.0f);
				DrawProjectedLine(Ctr + FVector(FMath::Cos(A0), FMath::Sin(A0), 0.0f) * 520.0f,
					Ctr + FVector(FMath::Cos(A1), FMath::Sin(A1), 0.0f) * 520.0f, GCol, 1.8f);
			}
		}
	}
}

void ALegionHUD::DrawCrosshair(ALegionPlayerController* PC)
{
	if (!Canvas || !PC || PC->bShowMouseCursor) { return; }

	const UERUITheme* T = ERUI::Theme();
	const float CX = Canvas->SizeX * 0.5f;
	const float CY = Canvas->SizeY * 0.5f;

	ALegionUnit* Aim = PC->GetAimedLegion();
	FLinearColor Col(0.95f, 0.95f, 0.92f, 0.75f);
	if (Aim && !Aim->IsWiped())
	{
		const bool bEnemy = Aim->GetTeam() == ELegionTeam::Enemy;
		Col = bEnemy ? (PC->GetSelectedLegions().Num() > 0 ? FLinearColor(1.0f, 0.25f, 0.18f, 1.0f) : T->EnemyMark) : T->AllyMark;
	}

	const float Gap = Aim ? 7.0f : 5.0f;
	const float Len = Aim ? 11.0f : 8.0f;
	DrawLine(CX - Gap - Len, CY, CX - Gap, CY, Col, 1.6f);
	DrawLine(CX + Gap, CY, CX + Gap + Len, CY, Col, 1.6f);
	DrawLine(CX, CY - Gap - Len, CX, CY - Gap, Col, 1.6f);
	DrawLine(CX, CY + Gap, CX, CY + Gap + Len, Col, 1.6f);
	DrawRect(Col, CX - 1.0f, CY - 1.0f, 2.0f, 2.0f);

	if (Aim && !Aim->IsWiped())
	{
		const bool bEnemy = Aim->GetTeam() == ELegionTeam::Enemy;
		UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;

		if (bEnemy)
		{
			// 瞄准天空 Logo 时把提示放在铭牌下方: 纯白错位黑影文字 + 左侧细竖标, 无底盒
			float BannerBotY = CY + 62.0f;
			if (GetEnemySkyBannerBottomY(Aim, BannerBotY))
			{
				BannerBotY = FMath::Max(BannerBotY + 12.0f, CY + 54.0f);
			}

			const bool bHasSel = PC->GetSelectedLegions().Num() > 0;
			const FString Hint = bHasSel
				? FString::Printf(TEXT("右键 · 集火  %s"), *Aim->GetCallsign())
				: FString::Printf(TEXT("%s  ·  先选中我方部队"), *Aim->GetCallsign());
			float HW = 0.0f, HH = 0.0f;
			Canvas->TextSize(Font, Hint, HW, HH, 1.0f, 1.0f);

			const float TickW = 3.0f;
			const float TotalW = TickW + 8.0f + HW;
			const float StartX = CX - TotalW * 0.5f;
			const float TextY = BannerBotY;
			const FLinearColor BarCol = bHasSel ? FLinearColor(1.0f, 0.28f, 0.16f, 1.0f) : T->BoneSecondary;

			DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.78f), StartX + 1.5f, TextY + 1.5f, TickW, HH);
			DrawRect(BarCol, StartX, TextY, TickW, HH);
			DrawResonantText(Hint, bHasSel ? FLinearColor(0.99f, 0.99f, 0.98f, 1.0f) : FLinearColor(0.96f, 0.96f, 0.95f, 0.80f),
				StartX + TickW + 8.0f, TextY, Font, 1.0f);
		}
		else
		{
			const FString Label = FString::Printf(TEXT("%s  %d/%d"), *Aim->GetCallsign(), Aim->GetAliveCount(), Aim->GetSoldierCount());
			float TW = 0.0f, TH = 0.0f;
			Canvas->TextSize(Font, Label, TW, TH, 1.0f, 1.0f);
			DrawResonantText(Label, FLinearColor(0.99f, 0.99f, 0.98f, 0.98f), CX - TW * 0.5f, CY + 26.0f, Font, 1.0f);
		}
	}
}

void ALegionHUD::GetMinimapScreenRect(int32 ViewportSizeY, float& OutX, float& OutY, float& OutSize)
{
	const float Scale = FMath::Max(0.5f, (float)ViewportSizeY / 1080.0f);
	OutX = 48.0f * Scale;
	OutY = 108.0f * Scale;
	OutSize = 204.0f * Scale;
}

void ALegionHUD::DrawMinimap(ALegionGameMode* GM, ALegionPlayerController* PC)
{
	if (!Canvas || !GM) { return; }
	UTexture2D* MapTex = GM->GetMinimapTexture();
	if (!MapTex || !MapTex->GetResource()) { return; }

	float MX = 0.0f, MY = 0.0f, MS = 0.0f;
	GetMinimapScreenRect(Canvas->SizeY, MX, MY, MS);

	// 衬底与外框
	DrawRect(FLinearColor(0.01f, 0.01f, 0.015f, 0.92f), MX - 2.0f, MY - 2.0f, MS + 4.0f, MS + 4.0f);

	FCanvasTileItem Tile(FVector2D(MX, MY), MapTex->GetResource(), FVector2D(MS, MS), FLinearColor::White);
	Tile.BlendMode = SE_BLEND_Opaque;
	Canvas->DrawItem(Tile);

	const FLinearColor BorderCol(0.92f, 0.92f, 0.90f, 0.42f);
	DrawLine(MX, MY, MX + MS, MY, BorderCol, 1.0f);
	DrawLine(MX + MS, MY, MX + MS, MY + MS, BorderCol, 1.0f);
	DrawLine(MX + MS, MY + MS, MX, MY + MS, BorderCol, 1.0f);
	DrawLine(MX, MY + MS, MX, MY, BorderCol, 1.0f);

	// 摄像机焦点准星
	if (APawn* Pawn = PC ? PC->GetPawn() : nullptr)
	{
		FVector2D CamUV;
		if (GM->WorldToMinimapUV(Pawn->GetActorLocation(), CamUV))
		{
			const float CX = MX + CamUV.X * MS;
			const float CY = MY + CamUV.Y * MS;
			const FLinearColor CamCol(0.95f, 0.95f, 0.92f, 0.55f);
			DrawLine(CX - 9.0f, CY, CX + 9.0f, CY, CamCol, 1.0f);
			DrawLine(CX, CY - 9.0f, CX, CY + 9.0f, CamCol, 1.0f);
		}
	}

	// 待降敌军空降预警点 (空心红框)
	for (const FPendingEnemyWave& PW : GM->GetPendingWaves())
	{
		if (PW.bSpawned) { continue; }
		FVector2D UV;
		if (GM->WorldToMinimapUV(PW.DropLocation, UV))
		{
			const float DX = MX + UV.X * MS;
			const float DY = MY + UV.Y * MS;
			const FLinearColor DropCol(0.96f, 0.20f, 0.16f, 0.85f);
			DrawLine(DX - 4.0f, DY - 4.0f, DX + 4.0f, DY - 4.0f, DropCol, 1.2f);
			DrawLine(DX + 4.0f, DY - 4.0f, DX + 4.0f, DY + 4.0f, DropCol, 1.2f);
			DrawLine(DX + 4.0f, DY + 4.0f, DX - 4.0f, DY + 4.0f, DropCol, 1.2f);
			DrawLine(DX - 4.0f, DY + 4.0f, DX - 4.0f, DY - 4.0f, DropCol, 1.2f);
		}
	}

	// 敌方位置 (红点)
	const FLinearColor RedDot(0.94f, 0.14f, 0.12f, 1.0f);
	for (ALegionUnit* E : GM->GetEnemyLegions())
	{
		if (!E || E->IsWiped()) { continue; }
		FVector2D UV;
		if (GM->WorldToMinimapUV(E->GetActorLocation(), UV))
		{
			const float PX = MX + UV.X * MS;
			const float PY = MY + UV.Y * MS;
			DrawRect(FLinearColor::Black, PX - 4.5f, PY - 4.5f, 9.0f, 9.0f);
			DrawRect(RedDot, PX - 3.5f, PY - 3.5f, 7.0f, 7.0f);
		}
	}

	// 我方位置 (蓝点, 选中态加金圈)
	const FLinearColor BlueDot(0.08f, 0.62f, 0.98f, 1.0f);
	const FLinearColor GoldSel(0.96f, 0.56f, 0.04f, 1.0f);
	for (ALegionUnit* P : GM->GetPlayerLegions())
	{
		if (!P || P->IsWiped()) { continue; }
		FVector2D UV;
		if (GM->WorldToMinimapUV(P->GetActorLocation(), UV))
		{
			const float PX = MX + UV.X * MS;
			const float PY = MY + UV.Y * MS;
			if (PC && PC->IsLegionSelected(P))
			{
				DrawRect(GoldSel, PX - 6.0f, PY - 6.0f, 12.0f, 12.0f);
			}
			DrawRect(FLinearColor::Black, PX - 4.5f, PY - 4.5f, 9.0f, 9.0f);
			DrawRect(BlueDot, PX - 3.5f, PY - 3.5f, 7.0f, 7.0f);
		}
	}

}

