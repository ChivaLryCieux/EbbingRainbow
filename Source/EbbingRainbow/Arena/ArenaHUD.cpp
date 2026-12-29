#include "Arena/ArenaHUD.h"
#include "Arena/ArenaEffects.h"
#include "Arena/ArenaGameMode.h"
#include "Arena/QueenBoss.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
	const FLinearColor ArenaWhite(0.99f, 0.99f, 0.98f, 1.f);
	const FLinearColor ArenaDim(0.92f, 0.92f, 0.90f, 0.62f);
	const FLinearColor ArenaGold(0.96f, 0.56f, 0.04f, 1.f);
	const FLinearColor ArenaAmber(1.0f, 0.36f, 0.06f, 1.f);
	const FLinearColor ArenaRed(0.95f, 0.08f, 0.035f, 1.f);
	const FLinearColor ArenaInk(0.006f, 0.007f, 0.009f, 1.f);
}

void AArenaHUD::DrawHUD()
{
	Super::DrawHUD();
}

bool AArenaHUD::ShouldDrawLayerHUD(const AERLayerGameModeBase* GM) const
{
	return GM && GM->ShouldDrawHUD();
}

void AArenaHUD::DrawLayerPlayingHUD(AERLayerGameModeBase* GM, float W, float H, float S)
{
	AArenaGameMode* Arena = Cast<AArenaGameMode>(GM);
	if (!Arena)
	{
		return;
	}
	const AQueenBoss* Queen = Arena->GetQueenBoss();
	if (Queen)
	{
		if (Queen->IsBossRevealed())
		{
			DrawQueenBar(Queen, W, H, S);
		}
		if (Queen->IsLaserTelegraphing() || Queen->IsLaserSweeping())
		{
			DrawLaserJumpCue(Queen, W, H, S);
		}
		if (!Queen->IsBossRevealed())
		{
			DrawDormantWaypoint(Queen, W, H, S);
		}
	}
	DrawMissileReticles(Arena, W, H, S);
}

void AArenaHUD::DrawQueenBar(const AQueenBoss* Queen, float W, float H, float S)
{
	if (!Queen)
	{
		return;
	}
	const float Time = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	const float Dt = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f;
	const float Ratio = FMath::Clamp(Queen->GetHP() / FMath::Max(1.f, Queen->GetMaxHP()), 0.f, 1.f);
	if (LastGhostTime < 0.f || Time < LastGhostTime)
	{
		GhostBossRatio = Ratio;
	}
	else if (GhostBossRatio < Ratio)
	{
		GhostBossRatio = Ratio;
	}
	else
	{
		GhostBossRatio = FMath::Max(Ratio, GhostBossRatio - Dt * 0.19f);
	}
	LastGhostTime = Time;

	const int32 Phase = Queen->GetPhase();
	const FLinearColor Accent = Phase >= 3 ? ArenaRed : (Phase == 2 ? ArenaAmber : ArenaGold);
	const float BarW = FMath::Min(680.f * S, W * 0.52f);
	const float BarH = 11.f * S;
	const float CX = W * 0.5f;
	const float L = CX - BarW * 0.5f;
	const float T = 68.f * S;
	const bool bDead = Queen->IsBossDead();

	// Film strip under the bar keeps the white typography legible over bright sky.
	// 统一走 DrawVisorRect 入队 VisorBatch，避免背景黑框推迟到帧末覆盖血条本体。
	DrawVisorRect(FLinearColor(ArenaInk.R, ArenaInk.G, ArenaInk.B, 0.66f), L - 16.f * S, T - 34.f * S, BarW + 32.f * S, 60.f * S);
	DrawShadowRect(L - 1.5f * S, T - 1.5f * S, BarW + 3.f * S, BarH + 3.f * S, S, FLinearColor(0.f, 0.f, 0.f, 0.92f), false);
	DrawVisorRect(FLinearColor(0.035f, 0.04f, 0.048f, 0.92f), L, T, BarW, BarH);

	if (GhostBossRatio > Ratio + 0.001f)
	{
		DrawVisorRect(FLinearColor(Accent.R, Accent.G, Accent.B, 0.32f), L + BarW * Ratio, T, BarW * (GhostBossRatio - Ratio), BarH);
	}
	if (Ratio > 0.001f)
	{
		DrawVisorRect(bDead ? FLinearColor(0.5f, 0.5f, 0.5f, 0.8f) : Accent, L, T, BarW * Ratio, BarH);
		DrawVisorRect(FLinearColor(1.f, 1.f, 1.f, 0.42f), L, T, BarW * Ratio, 2.f * S);
	}

	// Phase gates at 65% and 32% mirror AQueenBoss::TakeDamage thresholds exactly.
	const float Gates[2] = { 0.65f, 0.32f };
	for (int32 I = 0; I < 2; ++I)
	{
		const float GX = L + BarW * Gates[I];
		DrawVisorRect(FLinearColor(0.f, 0.f, 0.f, 0.88f), GX - 1.5f * S, T - 3.f * S, 3.f * S, BarH + 6.f * S);
		DrawDiamond(GX, T + BarH + 10.f * S, 4.f * S, S, ArenaWhite, 1.3f * S, false, false);
	}
	DrawBoxOutline(L, T, BarW, BarH, S, FLinearColor(0.95f, 0.95f, 0.93f, 0.32f), 1.f * S, false);

	// Phase pips and the boss name.
	for (int32 I = 0; I < 3; ++I)
	{
		const float DX = L + 10.f * S + float(I) * 19.f * S;
		const float DY = T - 19.f * S;
		DrawDiamond(DX, DY, 5.f * S, S, I < Phase ? Accent : ArenaDim, 1.4f * S, I < Phase, false);
	}
	DrawResonantText(TEXT("女 王"), CX, T - 31.f * S, 19.f, S, ArenaWhite, true, false);
	DrawResonantText(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Ratio * 100.f)), L + BarW, T - 27.f * S, 15.f, S, ArenaDim, false, false);

	if (Queen->GetQueenState() == EQueenState::Stagger)
	{
		const float Pulse = 0.55f + 0.45f * FMath::Sin(Time * 18.f);
		DrawResonantText(TEXT("过 载"), CX, T + BarH + 17.f * S, 13.f, S, FLinearColor(ArenaAmber.R, ArenaAmber.G, ArenaAmber.B, Pulse), true, false);
	}
}

void AArenaHUD::DrawLaserJumpCue(const AQueenBoss* Queen, float W, float H, float S)
{
	if (!Queen)
	{
		return;
	}
	const float Time = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	const bool bSweep = Queen->IsLaserSweeping();
	const float Speed = bSweep ? 19.f : 9.f;
	const float Pulse = 0.55f + 0.45f * FMath::Sin(Time * Speed);
	const float CX = W * 0.5f;
	const float Y = H * 0.71f;
	const FLinearColor Col(1.f, bSweep ? 0.10f : 0.36f, 0.03f, Pulse);
	const float HalfW = (bSweep ? 176.f : 132.f) * S;

	// Low horizontal beam + upward chevron: jump over the sweep.
	DrawShadowRect(CX - HalfW, Y, HalfW * 2.f, 3.5f * S, S, Col, true);
	for (int32 K = 0; K < 2; ++K)
	{
		const float TipY = Y - (19.f + 10.f * K) * S;
		const float BaseY = Y - (8.f + 10.f * K) * S;
		const float Arm = 22.f * S;
		DrawShadowLine(CX - Arm, BaseY, CX, TipY, S, Col, 3.0f * S, true);
		DrawShadowLine(CX + Arm, BaseY, CX, TipY, S, Col, 3.0f * S, true);
	}
	// Side brackets frame the current sweep progress without text.
	const float Progress = FMath::Clamp(Queen->GetLaserProgress(), 0.f, 1.f);
	const float BracketY = Y + 14.f * S;
	DrawShadowRect(CX - HalfW, BracketY, HalfW * 2.f, 2.f * S, S, FLinearColor(0.95f, 0.95f, 0.93f, 0.28f), false);
	if (bSweep)
	{
		const float PX = CX - HalfW + HalfW * 2.f * Progress;
		DrawRect(ArenaWhite, PX - 2.f * S, BracketY - 3.f * S, 4.f * S, 8.f * S);
	}
}

void AArenaHUD::DrawMissileReticles(const AArenaGameMode* Arena, float W, float H, float S)
{
	if (!Arena || !Arena->GetWorld() || !PlayerOwner)
	{
		return;
	}
	const UArenaEffectsPoolSubsystem* Pool = UArenaEffectsPoolSubsystem::Get(Arena);
	if (!Pool)
	{
		return;
	}
	const float Time = Arena->GetWorld()->GetTimeSeconds();
	FVisorBypassScope Scope(this);
	for (const TWeakObjectPtr<AArenaMissile>& MissilePtr : Pool->GetActiveMissiles())
	{
		const AArenaMissile* Missile = MissilePtr.Get();
		if (!IsValid(Missile) || !Missile->IsDangerous())
		{
			continue;
		}
		const FVector Ground = Missile->GetGroundTarget() + FVector(0.f, 0.f, 24.f);
		const FVector P = Project(Ground);
		if (P.Z <= 20.f || P.X < 26.f * S || P.X > W - 26.f * S || P.Y < 26.f * S || P.Y > H - 26.f * S)
		{
			continue;
		}
		const float TimeToImpact = Missile->GetTimeToImpact();
		const float Urgency = 1.f - FMath::Clamp(TimeToImpact / 2.8f, 0.f, 1.f);
		const float Pulse = 0.62f + 0.38f * FMath::Sin(Time * (9.f + 12.f * Urgency));
		const float R = (11.f + 10.f * Urgency + 3.f * Pulse) * S;
		const FLinearColor Col(1.f, 0.18f, 0.045f, 0.75f + 0.25f * Pulse);
		DrawDiamond(P.X, P.Y, R, S, Col, 2.0f * S, false, true);
		DrawDiamond(P.X, P.Y, 3.2f * S, S, FLinearColor(1.f, 0.78f, 0.42f, 1.f), 1.2f * S, true, false);
		const float Arm = R + 5.f * S;
		DrawShadowLine(P.X - Arm, P.Y, P.X - R - 12.f * S, P.Y, S, Col, 1.6f * S, true);
		DrawShadowLine(P.X + Arm, P.Y, P.X + R + 12.f * S, P.Y, S, Col, 1.6f * S, true);
		DrawShadowLine(P.X, P.Y - Arm, P.X, P.Y - R - 12.f * S, S, Col, 1.6f * S, true);
		DrawShadowLine(P.X, P.Y + Arm, P.X, P.Y + R + 12.f * S, S, Col, 1.6f * S, true);
	}
}

void AArenaHUD::DrawDormantWaypoint(const AQueenBoss* Queen, float W, float H, float S)
{
	if (!Queen || !PlayerOwner)
	{
		return;
	}
	const FVector P = Project(Queen->GetCoreWorldLocation() + FVector(0.f, 0.f, 90.f));
	if (P.Z <= 40.f || P.X < 28.f * S || P.X > W - 28.f * S || P.Y < 36.f * S || P.Y > H - 120.f * S)
	{
		return;
	}
	const float Time = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	const float Pulse = 1.f + 0.14f * FMath::Sin(Time * 3.4f);
	FVisorBypassScope Scope(this);
	DrawDiamond(P.X, P.Y, 11.f * S * Pulse, S, ArenaGold, 1.8f * S, false, true);
	DrawDiamond(P.X, P.Y, 4.2f * S, S, ArenaGold, 1.2f * S, true, false);
	DrawShadowLine(P.X - 6.f * S, P.Y + 17.f * S, P.X, P.Y + 25.f * S, S, ArenaGold, 2.0f * S, true);
	DrawShadowLine(P.X + 6.f * S, P.Y + 17.f * S, P.X, P.Y + 25.f * S, S, ArenaGold, 2.0f * S, true);
}

void AArenaHUD::DrawLayerInteractPrompt(AERLayerGameModeBase* GM, float W, float H, float S)
{
	const AArenaGameMode* Arena = Cast<AArenaGameMode>(GM);
	APawn* Pawn = PlayerOwner ? PlayerOwner->GetPawn() : nullptr;
	if (!Arena || !Pawn || !Arena->IsNearDroneConsole(Pawn) || Arena->NearWeaponStation(Pawn))
	{
		return;
	}
	float SymX = 0.f;
	const float CenterY = GetInteractPromptY(H, S);
	DrawKeycapPrompt(W * 0.5f, CenterY, S, TEXT("F"), SymX);
	// Three drone diamonds: the wave-console pictogram.
	for (int32 I = -1; I <= 1; ++I)
	{
		const float DX = SymX + float(I) * 13.f * S;
		const float DY = CenterY + (I == 0 ? -4.f : 3.f) * S;
		DrawDiamond(DX, DY, (I == 0 ? 5.5f : 4.2f) * S, S, I == 0 ? ArenaAmber : ArenaGold, 1.5f * S, true);
	}
	DrawShadowLine(SymX - 15.f * S, CenterY + 10.f * S, SymX + 15.f * S, CenterY + 10.f * S, S, ArenaDim, 1.5f * S, true);
}

void AArenaHUD::DrawCrosshair(AERLayerGameModeBase* GM, float CX, float CY, float S)
{
	Super::DrawCrosshair(GM, CX, CY, S);
	const AArenaGameMode* Arena = Cast<AArenaGameMode>(GM);
	const AQueenBoss* Queen = Arena ? Arena->GetQueenBoss() : nullptr;
	if (!Queen || Queen->GetCritFlashTime() <= 0.f)
	{
		return;
	}
	const float Alpha = FMath::Clamp(Queen->GetCritFlashTime() / 0.45f, 0.f, 1.f);
	const FLinearColor CritCol(1.f, 0.72f, 0.25f, Alpha);
	const float R0 = 23.f * S;
	const float R1 = 31.f * S;
	for (int32 SX : { -1, 1 })
	{
		for (int32 SY : { -1, 1 })
		{
			DrawShadowLine(CX + SX * R0, CY + SY * R0, CX + SX * R1, CY + SY * R1, S, CritCol, 2.4f * S, true);
		}
	}
}

void AArenaHUD::DrawLayerEndingExtra(AERLayerGameModeBase* GM, float W, float H, float S)
{
	const AArenaGameMode* Arena = Cast<AArenaGameMode>(GM);
	if (!Arena)
	{
		return;
	}
	const float X = W * 0.5f;
	const float Y = H * 0.5f;
	const int32 TotalSeconds = FMath::Max(0, FMath::FloorToInt(Arena->GetFightDurationSeconds()));
	const FString Stat = FString::Printf(TEXT("%02d:%02d     %d / 3     %d"), TotalSeconds / 60, TotalSeconds % 60,
		Arena->GetQueenBoss() ? Arena->GetQueenBoss()->GetPhase() : 0, Arena->GetDronesDefeated());
	DrawResonantText(Stat, X, Y - 24.f * S, 24.f, S, ArenaWhite, true);
	const FString Sub = Arena->IsLayerWon() ? TEXT("战 斗 时 间          阶 段          无 人 机") : TEXT("女 王 试 炼 未 完 成");
	DrawResonantText(Sub, X, Y + 14.f * S, 13.f, S, ArenaDim, true, false);
}
