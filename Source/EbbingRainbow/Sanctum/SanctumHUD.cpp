#include "Sanctum/SanctumHUD.h"
#include "Sanctum/SanctumGameMode.h"
#include "Sanctum/SanctumEnemy.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
	const FLinearColor SanctumWhite(0.99f, 0.99f, 0.98f, 1.0f);
	const FLinearColor SanctumWhiteDim(0.92f, 0.92f, 0.90f, 0.62f);
	const FLinearColor SanctumWhiteGhost(0.92f, 0.92f, 0.90f, 0.28f);
	const FLinearColor SanctumGold(0.96f, 0.56f, 0.04f, 1.0f);
	const FLinearColor SanctumDanger(0.84f, 0.05f, 0.03f, 1.0f);
	const FLinearColor SanctumPureInk(0.006f, 0.007f, 0.009f, 1.0f);
	const FLinearColor SanctumObsidian(0.012f, 0.014f, 0.018f, 0.92f);
}

bool ASanctumHUD::ShouldDrawLayerHUD(const AERLayerGameModeBase* GM) const
{
	const ASanctumGameMode* SanctumGM = Cast<ASanctumGameMode>(GM);
	return SanctumGM && SanctumGM->Stage != nullptr && SanctumGM->IsEntered();
}

bool ASanctumHUD::ShouldShowDroneHealthBar(const AERLayerGameModeBase* GM, const ASanctumDrone* Drone) const
{
	const ASanctumGameMode* SanctumGM = Cast<ASanctumGameMode>(GM);
	if (!SanctumGM || !Drone)
	{
		return false;
	}
	return Drone->GetRoomIndex() == SanctumGM->Current || Drone->IsEngaged() || Drone->GetHP() < Drone->GetMaxHP();
}

void ASanctumHUD::DrawCrosshair(AERLayerGameModeBase* GM, float CX, float CY, float S)
{
	const ASanctumGameMode* G = Cast<ASanctumGameMode>(GM);
	const bool bFocusCore = G && G->Focus >= 0;
	const float CrossR = (GM->GetHitMarkerTime() > 0.f ? 14.f : (GM->GetHitFeedbackTime() > 0.f ? 13.f : (bFocusCore ? 10.f : 6.5f))) * S;
	const FLinearColor CrossCol = (bFocusCore || GM->GetHitMarkerTime() > 0.f) ? SanctumGold : SanctumWhite;
	DrawDiamond(CX, CY, CrossR, S, CrossCol, 1.7f * S, false);
	DrawShadowRect(CX - 1.2f * S, CY - 1.2f * S, 2.4f * S, 2.4f * S, S, CrossCol);
	if (GM->GetHitMarkerTime() > 0.f)
	{
		const float TIn = 7.f * S, TOut = 15.f * S;
		for (int32 SX : {-1, 1})
		{
			for (int32 SY : {-1, 1})
			{
				DrawShadowLine(CX + SX * TIn, CY + SY * TIn, CX + SX * TOut, CY + SY * TOut, S, SanctumGold, 2.2f * S);
			}
		}
	}
}

void ASanctumHUD::DrawLayerPlayingHUD(AERLayerGameModeBase* GM, float W, float H, float S)
{
	using namespace ER::Sanctum;
	ASanctumGameMode* G = Cast<ASanctumGameMode>(GM);
	if (!G) return;

	const auto& Floor = G->Floor;
	const auto& Run = G->Run;
	const float X = W * 0.5f;
	const float Y = H * 0.5f;
	const float Time = GetWorld()->GetTimeSeconds();
	const int32 I = G->Current;
	const FRoom* Room = Floor.Rooms.IsValidIndex(I) ? &Floor.Rooms[I] : nullptr;

	// 1. 左上角：2 枚印记徽记 + 共鸣压力竖刻度条
	for (int32 K = 0; K < 2; ++K)
	{
		const float SX = 58.f * S + K * 32.f * S;
		const float SY = 50.f * S;
		if (K < Run.Seals)
		{
			DrawDiamond(SX, SY, 11.f * S, S, SanctumGold, 1.6f * S, false);
			DrawDiamond(SX, SY, 6.2f * S, S, SanctumGold, 1.2f * S, true);
		}
		else
		{
			DrawDiamond(SX, SY, 10.f * S, S, SanctumWhiteDim, 1.7f * S, false);
		}
	}
	const int32 Ticks = FMath::Min(Run.Pressure, 8);
	for (int32 K = 0; K < Ticks; ++K)
	{
		DrawShadowRect(122.f * S + K * 6.f * S, 43.f * S, 2.f * S, 14.f * S, S, SanctumGold);
	}

	// 2. 试炼进行中：顶部中央浮印菱形点阵 + 3D 浮印分段血格 + 共鸣环脱逃箭号
	if (G->Active >= 0 && I == G->Active)
	{
		const int32 TotalCores = G->Integrity.Num();
		const float DotSpacing = 26.f * S;
		const float StartDotX = X - (TotalCores - 1) * DotSpacing * 0.5f;
		for (int32 K = 0; K < TotalCores; ++K)
		{
			const bool bAlive = G->Integrity[K] > 0;
			const float DX = StartDotX + K * DotSpacing;
			if (bAlive)
			{
				DrawDiamond(DX, 44.f * S, 6.5f * S, S, SanctumGold, 1.5f * S, true);
				const FVector P = Project(G->Cores[K]->GetComponentLocation() + FVector(0, 0, 215));
				if (P.Z > 0 && P.X >= 20 && P.X <= W - 20 && P.Y >= 10 && P.Y <= H - 10)
				{
					for (int32 J = 0; J < G->Integrity[K]; ++J)
					{
						DrawShadowRect(P.X + (J - G->Integrity[K] * 0.5f) * 9.f * S, P.Y, 7.f * S, 4.f * S, S, SanctumGold);
					}
				}
			}
			else
			{
				DrawDiamond(DX, 44.f * S, 4.5f * S, S, SanctumWhiteGhost, 1.3f * S, false);
			}
		}

		if (G->RingTime < 0.f)
		{
			const FVector Here = PlayerOwner->GetPawn()->GetActorLocation();
			if (FVector::Dist2D(Here, G->Impact) <= 375.f + 17.f * Run.Pressure)
			{
				const float Pulse = 0.62f + 0.38f * FMath::Sin(Time * 9.0f);
				const float Spread = (118.f + 10.f * FMath::Sin(Time * 9.0f)) * S;
				const FLinearColor WarnCol(SanctumDanger.R, SanctumDanger.G, SanctumDanger.B, Pulse);
				const float Tip = 18.f * S;
				DrawShadowLine(X - Spread - Tip, Y, X - Spread, Y - Tip, S, WarnCol, 2.8f * S);
				DrawShadowLine(X - Spread - Tip, Y, X - Spread, Y + Tip, S, WarnCol, 2.8f * S);
				DrawShadowLine(X + Spread + Tip, Y, X + Spread, Y - Tip, S, WarnCol, 2.8f * S);
				DrawShadowLine(X + Spread + Tip, Y, X + Spread, Y + Tip, S, WarnCol, 2.8f * S);
			}
		}
	}

	// 3. 世界空间门洞与钥匙方向引导
	if (Room && G->Active < 0)
	{
		if (Room->Encounter() && !Run.Done(I) && G->TrialKeys.IsValidIndex(I) && G->TrialKeys[I] && G->TrialKeys[I]->IsVisible())
		{
			const FVector KeyP = Project(G->TrialKeys[I]->GetComponentLocation() + FVector(0.f, 0.f, 105.f));
			if (KeyP.Z > 0.f && KeyP.X >= 32.f * S && KeyP.X <= W - 32.f * S && KeyP.Y >= 24.f * S && KeyP.Y <= H - 24.f * S)
			{
				const bool bLockedExit = (I == Floor.Exit && Run.Seals <= 0);
				if (bLockedExit)
				{
					DrawGateIcon(KeyP.X, KeyP.Y, 9.f * S, S, SanctumWhiteDim, false);
				}
				else
				{
					const float Pulse = 1.f + 0.16f * FMath::Sin(Time * 5.2f);
					DrawDiamond(KeyP.X, KeyP.Y, 9.5f * S * Pulse, S, SanctumGold, 1.8f * S, false);
					DrawDiamond(KeyP.X, KeyP.Y, 4.6f * S, S, SanctumGold, 1.2f * S, true);
				}
			}
		}
		for (auto E : Floor.Links)
		{
			if (E.X != I && E.Y != I) continue;
			const int32 J = (I == E.X) ? E.Y : E.X;
			const FRoom& Next = Floor.Rooms[J];
			const bool bExit = (J == Floor.Exit);
			const bool bSeal = (Next.Role == ERole::Seal && !Run.Done(J));
			if (!bExit && !bSeal) continue;

			const FVector D = (Next.Center() - Room->Center()).GetSafeNormal();
			const FVector P = Project(Room->Center() + D * (Room->Half - 132.f) + FVector(0, 0, 615.f));
			if (P.Z <= 0 || P.X < 64.f * S || P.X > W - 64.f * S || P.Y < 42.f * S || P.Y > H - 120.f * S) continue;

			if (bExit)
			{
				DrawGateIcon(P.X, P.Y, 10.f * S, S, Run.Seals > 0 ? SanctumGold : SanctumWhiteDim, Run.Seals > 0);
			}
			else
			{
				DrawDiamond(P.X, P.Y, 10.f * S, S, SanctumGold, 1.8f * S, false);
				DrawDiamond(P.X, P.Y, 5.2f * S, S, SanctumGold, 1.2f * S, true);
			}
		}
	}
	else if (G->Active >= 0 && I != G->Active && Room)
	{
		const FVector D = (Floor.Rooms[G->Active].Center() - Room->Center()).GetSafeNormal();
		const FVector P = Project(Room->Center() + D * (Room->Half - 132.f) + FVector(0, 0, 615.f));
		if (P.Z > 0 && P.X >= 64.f * S && P.X <= W - 64.f * S && P.Y >= 42.f * S && P.Y <= H - 120.f * S)
		{
			DrawDiamond(P.X, P.Y, 10.f * S, S, SanctumGold, 1.8f * S, false);
		}
	}
}

void ASanctumHUD::DrawLayerInteractPrompt(AERLayerGameModeBase* GM, float W, float H, float S)
{
	using namespace ER::Sanctum;
	const ASanctumGameMode* G = Cast<ASanctumGameMode>(GM);
	if (!G || !PlayerOwner || !PlayerOwner->GetPawn()) return;

	const int32 I = G->Current;
	const FRoom* Room = G->Floor.Rooms.IsValidIndex(I) ? &G->Floor.Rooms[I] : nullptr;
	const APawn* Pawn = PlayerOwner->GetPawn();

	enum class EInteractKind : uint8 { None, Seal, Exit, Trial, Rest, Relic };
	EInteractKind Interact = EInteractKind::None;
	if (G->NearRelic(Pawn))
	{
		Interact = EInteractKind::Relic;
	}
	else if (G->NearTrialKey(Pawn))
	{
		if (I == G->Floor.Exit && G->Run.Seals > 0) Interact = EInteractKind::Exit;
		else if (Room && Room->Role == ERole::Seal) Interact = EInteractKind::Seal;
		else Interact = EInteractKind::Trial;
	}
	else if (G->Active < 0 && Room && !G->Run.Done(I) && Room->Role == ERole::Rest)
	{
		Interact = EInteractKind::Rest;
	}

	if (Interact == EInteractKind::None) return;

	const float IconCenterY = H - 96.f * S;
	float SymX = 0.f;
	DrawKeycapPrompt(W * 0.5f, IconCenterY, S, TEXT("F"), SymX);
	if (Interact == EInteractKind::Seal)
	{
		DrawDiamond(SymX, IconCenterY, 10.f * S, S, SanctumGold, 1.7f * S, false);
		DrawDiamond(SymX, IconCenterY, 5.2f * S, S, SanctumGold, 1.2f * S, true);
	}
	else if (Interact == EInteractKind::Exit)
	{
		DrawGateIcon(SymX, IconCenterY, 10.f * S, S, SanctumGold, true);
	}
	else if (Interact == EInteractKind::Rest)
	{
		DrawCrossIcon(SymX, IconCenterY, 9.5f * S, S, SanctumWhite, 2.4f * S);
	}
	else
	{
		DrawDiamond(SymX, IconCenterY, 9.f * S, S, SanctumWhite, 1.7f * S, false);
	}
}

void ASanctumHUD::DrawLayerMapOverlay(AERLayerGameModeBase* GM, float W, float H, float S)
{
	using namespace ER::Sanctum;
	const ASanctumGameMode* G = Cast<ASanctumGameMode>(GM);
	if (!G || !PlayerOwner || !PlayerOwner->GetPawn()) return;

	const auto& Floor = G->Floor;
	const auto& Run = G->Run;
	const int32 I = G->Current;
	const float X = W * 0.5f;
	const float Y = H * 0.5f;

	DrawRect(FLinearColor(SanctumPureInk.R, SanctumPureInk.G, SanctumPureInk.B, 0.84f), 0.f, 0.f, W, H);
	DrawResonantText(FString::Printf(TEXT("#%d"), Floor.Seed), W - 48.f * S, 36.f * S, 16, S, SanctumWhiteDim);

	FBox Bounds(ForceInit);
	for (const FRoom& R : Floor.Rooms) Bounds += R.Center();
	auto MapPosition = [&](FVector P)
	{
		const FVector Delta = (P - Bounds.GetCenter()) / Pitch;
		return FVector2D(X + Delta.Y * 165.f * S, Y - Delta.X * 122.f * S);
	};
	for (auto E : Floor.Links)
	{
		const auto A = MapPosition(Floor.Rooms[E.X].Center()), B = MapPosition(Floor.Rooms[E.Y].Center());
		DrawLine(A.X, A.Y, B.X, B.Y, SanctumWhiteGhost, 1.8f * S);
	}
	for (int32 J = 0; J < Floor.Rooms.Num(); ++J)
	{
		const auto& R = Floor.Rooms[J];
		const auto P = MapPosition(R.Center());
		const bool bCur = (I == J);
		const bool bDone = Run.Done(J);
		const bool bKey = (R.Role == ERole::Seal || J == Floor.Exit);
		const FLinearColor BoxCol = bCur ? SanctumWhite : (bDone ? SanctumWhiteGhost : (bKey ? SanctumGold : SanctumWhiteDim));
		const float BoxSz = 36.f * S;
		DrawRect(SanctumObsidian, P.X - BoxSz * 0.5f, P.Y - BoxSz * 0.5f, BoxSz, BoxSz);
		DrawBoxOutline(P.X - BoxSz * 0.5f, P.Y - BoxSz * 0.5f, BoxSz, BoxSz, S, BoxCol, bCur ? 2.2f * S : 1.4f * S, false);

		if (J == Floor.Exit)
		{
			DrawGateIcon(P.X, P.Y, 7.5f * S, S, bDone ? SanctumWhiteGhost : (Run.Seals > 0 ? SanctumGold : SanctumWhiteDim), Run.Seals > 0, false);
		}
		else if (R.Role == ERole::Seal)
		{
			DrawDiamond(P.X, P.Y, 7.5f * S, S, bDone ? SanctumWhiteGhost : SanctumGold, 1.6f * S, !bDone, false);
		}
		else if (R.Role == ERole::Trial)
		{
			DrawDiamond(P.X, P.Y, 6.5f * S, S, bDone ? SanctumWhiteGhost : SanctumWhite, 1.5f * S, false, false);
		}
		else if (R.Role == ERole::Rest)
		{
			DrawCrossIcon(P.X, P.Y, 6.5f * S, S, bDone ? SanctumWhiteGhost : SanctumWhite, 1.8f * S, false);
		}
		else if (Run.Visited & (1u << J))
		{
			DrawRect(SanctumWhiteDim, P.X - 2.f * S, P.Y - 2.f * S, 4.f * S, 4.f * S);
		}
	}

	const auto Pos = MapPosition(PlayerOwner->GetPawn()->GetActorLocation());
	const FVector Facing = PlayerOwner->GetControlRotation().Vector().GetSafeNormal2D();
	DrawDiamond(Pos.X, Pos.Y, 6.f * S, S, SanctumWhite, 1.5f * S, true, false);
	DrawLine(Pos.X, Pos.Y, Pos.X + Facing.Y * 22.f * S, Pos.Y - Facing.X * 22.f * S, SanctumWhite, 2.5f * S);

	float SymX = 0.f;
	const float KeyY = H - 52.f * S;
	DrawKeycapPrompt(X, KeyY, S, TEXT("H"), SymX);
	DrawGateIcon(SymX, KeyY, 9.5f * S, S, SanctumWhiteDim, true);
}

void ASanctumHUD::DrawLayerEndingExtra(AERLayerGameModeBase* GM, float W, float H, float S)
{
	const ASanctumGameMode* G = Cast<ASanctumGameMode>(GM);
	if (!G) return;

	const float X = W * 0.5f;
	const float Y = H * 0.5f;
	for (int32 K = 0; K < 2; ++K)
	{
		const float SX = X + (K == 0 ? -20.f : 20.f) * S;
		const float SY = Y + 12.f * S;
		if (K < G->Run.Seals)
		{
			DrawDiamond(SX, SY, 12.f * S, S, SanctumGold, 1.8f * S, false);
			DrawDiamond(SX, SY, 6.5f * S, S, SanctumGold, 1.2f * S, true);
		}
		else
		{
			DrawDiamond(SX, SY, 11.f * S, S, SanctumWhiteGhost, 1.6f * S, false);
		}
	}
}
