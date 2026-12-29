#include "Sanctum/Mode/NatureHUD.h"
#include "Sanctum/Mode/NatureGameMode.h"
#include "Sanctum/Combat/SanctumEnemy.h"
#include "Engine/Canvas.h"
#include "GameFramework/PlayerController.h"

namespace
{
	const FLinearColor NatureWhite(0.99f, 0.99f, 0.98f, 1.0f);
	const FLinearColor NatureWhiteDim(0.92f, 0.92f, 0.90f, 0.62f);
	const FLinearColor NatureWhiteGhost(0.92f, 0.92f, 0.90f, 0.28f);
	const FLinearColor NatureGold(0.96f, 0.56f, 0.04f, 1.0f);
	const FLinearColor NatureCyan(0.25f, 0.93f, 1.0f, 1.0f);
	const FLinearColor NatureDanger(0.84f, 0.05f, 0.03f, 1.0f);
	const FLinearColor NaturePureInk(0.006f, 0.007f, 0.009f, 1.0f);
	const FLinearColor NatureObsidian(0.012f, 0.014f, 0.018f, 0.92f);
}

bool ANatureHUD::ShouldDrawLayerHUD(const AERLayerGameModeBase* GM) const
{
	const ANatureGameMode* NatureGM = Cast<ANatureGameMode>(GM);
	return NatureGM != nullptr && NatureGM->ShouldDrawHUD();
}

void ANatureHUD::DrawLayerPlayingHUD(AERLayerGameModeBase* GM, float W, float H, float S)
{
	const ANatureGameMode* Nature = Cast<ANatureGameMode>(GM);
	if (!Nature || !PlayerOwner || !PlayerOwner->GetPawn()) return;

	const float X = W * 0.5f;
	const APawn* Hero = PlayerOwner->GetPawn();
	const FVector Delta = Nature->GetPortalLocation() - Hero->GetActorLocation();
	const bool bOpen = Nature->IsPortalOpen();
	const FLinearColor Tint = bOpen ? NatureCyan : NatureGold;

	// 左上角：8 枚无人机目标菱形刻度 + 传送门状态图标（纯图形无文字）
	const int32 TotalKills = ANatureGameMode::RequiredKills;
	const int32 Kills = FMath::Clamp(Nature->GetKills(), 0, TotalKills);
	for (int32 K = 0; K < TotalKills; ++K)
	{
		const float DX = 54.f * S + K * 22.f * S;
		const float DY = 48.f * S;
		const bool bCleared = K < Kills;
		if (bOpen)
		{
			DrawDiamond(DX, DY, 6.5f * S, S, NatureCyan, 1.5f * S, true);
		}
		else if (bCleared)
		{
			DrawDiamond(DX, DY, 5.f * S, S, NatureWhiteGhost, 1.3f * S, false);
		}
		else
		{
			DrawDiamond(DX, DY, 6.5f * S, S, NatureGold, 1.5f * S, true);
		}
	}
	DrawGateIcon(54.f * S + TotalKills * 22.f * S + 14.f * S, 48.f * S, 9.f * S, S, Tint, bOpen);

	// 顶部中央：传送门罗盘图标与纯数字距离
	const float Yaw = FRotator::NormalizeAxis(Delta.Rotation().Yaw - PlayerOwner->GetControlRotation().Yaw);
	const float MarkerX = X + FMath::Clamp(Yaw / 65.f, -1.f, 1.f) * W * 0.24f;
	DrawGateIcon(MarkerX, 46 * S, 10 * S, S, Tint, bOpen, true);
	DrawResonantText(FString::Printf(TEXT("%s%.0fm%s"), Yaw < -65 ? TEXT("◀ ") : TEXT(""),
		Delta.Size2D() / 100., Yaw > 65 ? TEXT(" ▶") : TEXT("")), MarkerX, 66 * S, 16, S, NatureWhite, true);
}

void ANatureHUD::DrawLayerInteractPrompt(AERLayerGameModeBase* GM, float W, float H, float S)
{
	const ANatureGameMode* Nature = Cast<ANatureGameMode>(GM);
	if (!Nature || !PlayerOwner || !PlayerOwner->GetPawn()) return;

	const APawn* Hero = PlayerOwner->GetPawn();
	if (Nature->IsNearPortal(Hero))
	{
		const float IconY = H - 96.f * S;
		if (Nature->IsPortalOpen())
		{
			float SymX = 0.f;
			DrawKeycapPrompt(W * 0.5f, IconY, S, TEXT("F"), SymX);
			DrawGateIcon(SymX, IconY, 10.f * S, S, NatureCyan, true);
		}
		else
		{
			DrawGateIcon(W * 0.5f, IconY, 10.f * S, S, NatureGold, false);
		}
	}
}

void ANatureHUD::DrawLayerMapOverlay(AERLayerGameModeBase* GM, float W, float H, float S)
{
	const ANatureGameMode* Nature = Cast<ANatureGameMode>(GM);
	if (!Nature || !PlayerOwner || !PlayerOwner->GetPawn()) return;

	const float X = W * 0.5f;
	const float Y = H * 0.5f;

	DrawRect(FLinearColor(NaturePureInk.R, NaturePureInk.G, NaturePureInk.B, 0.84f), 0.f, 0.f, W, H);
	DrawResonantText(FString::Printf(TEXT("#%d"), Nature->GetSeed()), W - 48.f * S, 36.f * S, 16, S, NatureWhiteDim);

	const FVector Here = PlayerOwner->GetPawn()->GetActorLocation();
	const FVector Gate = Nature->GetPortalLocation() - Here;
	const double Scale = S * 270. / FMath::Max(4000., Gate.Size2D());
	const FVector Facing = PlayerOwner->GetControlRotation().Vector().GetSafeNormal2D();

	DrawLine(X, Y, X + Gate.Y * Scale, Y - Gate.X * Scale, NatureWhiteGhost, 2 * S);
	DrawGateIcon(X + Gate.Y * Scale, Y - Gate.X * Scale, 14 * S, S, Nature->IsPortalOpen() ? NatureCyan : NatureGold, Nature->IsPortalOpen(), true);
	for (const auto& Drone : Nature->GetDrones())
	{
		if (!Drone || Drone->IsDead()) continue;
		const FVector D = Drone->GetActorLocation() - Here;
		DrawDiamond(X + D.Y * Scale, Y - D.X * Scale, 6 * S, S, NatureDanger, 2 * S, true);
	}
	DrawDiamond(X, Y, 7 * S, S, NatureWhite, 2 * S, true);
	DrawLine(X, Y, X + Facing.Y * 24 * S, Y - Facing.X * 24 * S, NatureWhite, 3 * S);

	float SymX = 0.f;
	const float KeyY = H - 52.f * S;
	DrawKeycapPrompt(X, KeyY, S, TEXT("H"), SymX);
	DrawGateIcon(SymX, KeyY, 9.5f * S, S, NatureWhiteDim, true);
}
