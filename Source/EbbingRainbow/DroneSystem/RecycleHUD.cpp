// Copyright Epic Games, Inc. All Rights Reserved.

#include "DroneSystem/RecycleHUD.h"

#include "DroneSystem/RecycleDepositZone.h"
#include "DroneSystem/RecycleDrone.h"
#include "DroneSystem/RecycleGameMode.h"
#include "DroneSystem/RecycleJunkActor.h"
#include "DroneSystem/RecyclePlayerController.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"

void ARecycleHUD::DrawShadowText(const FString& Text, const FLinearColor& Color, float X, float Y, UFont* Font, float Scale)
{
	if (!Font) { return; }
	DrawText(Text, FLinearColor(0.0f, 0.0f, 0.0f, 0.9f), X + 2.0f, Y + 2.5f, Font, Scale, false);
	DrawText(Text, Color, X, Y, Font, Scale, false);
}

void ARecycleHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas) { return; }
	DrawMissionStatus();
	DrawWorldMarkers();
	DrawCenterPrompt();
	DrawResultPanel();
}

void ARecycleHUD::DrawMissionStatus()
{
	UWorld* World = GetWorld();
	ARecycleGameMode* GM = World ? Cast<ARecycleGameMode>(World->GetAuthGameMode()) : nullptr;
	if (!GM) { return; }
	UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;
	const float SX = Canvas->SizeX;

	const int32 Sec = FMath::CeilToInt(GM->GetTimeRemaining());
	const FString TimeText = FString::Printf(TEXT("%02d:%02d"), Sec / 60, Sec % 60);
	const FLinearColor TimeColor = Sec < 45 ? FLinearColor(1.0f, 0.16f, 0.08f) : FLinearColor(0.98f, 0.98f, 0.95f);
	float TW = 0.0f, TH = 0.0f;
	Canvas->TextSize(Font, TimeText, TW, TH, 1.65f, 1.65f);
	DrawShadowText(TimeText, TimeColor, SX * 0.5f - TW * 0.5f, 26.0f, Font, 1.65f);

	const FString Status = FString::Printf(TEXT("入库 %d/%d  ·  搬运中 %d  ·  估价 %d"),
		GM->GetSecuredJunkCount(), GM->GetTotalJunkCount(), GM->GetCarriedJunkCount(), GM->GetSecuredValuePreview());
	Canvas->TextSize(Font, Status, TW, TH, 1.0f, 1.0f);
	DrawShadowText(Status, FLinearColor(0.45f, 0.95f, 1.0f), SX * 0.5f - TW * 0.5f, 68.0f, Font, 1.0f);

	const FString Help = TEXT("E / 右键：指挥无人机回收    M：提前结束并回大厅");
	DrawShadowText(Help, FLinearColor(0.93f, 0.93f, 0.90f, 0.82f), 28.0f, Canvas->SizeY - 54.0f, Font, 0.95f);

	const FString Feedback = GM->GetCommandFeedback();
	if (!Feedback.IsEmpty())
	{
		Canvas->TextSize(Font, Feedback, TW, TH, 1.05f, 1.05f);
		DrawShadowText(Feedback, FLinearColor(1.0f, 0.82f, 0.25f), SX * 0.5f - TW * 0.5f, Canvas->SizeY - 92.0f, Font, 1.05f);
	}
}

void ARecycleHUD::DrawWorldMarkers()
{
	UWorld* World = GetWorld();
	ARecycleGameMode* GM = World ? Cast<ARecycleGameMode>(World->GetAuthGameMode()) : nullptr;
	ARecyclePlayerController* PC = Cast<ARecyclePlayerController>(GetOwningPlayerController());
	if (!GM || !PC) { return; }
	UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;

	for (ARecycleJunkActor* Junk : GM->GetJunkItems())
	{
		if (!Junk) { continue; }
		const FVector P = Canvas->Project(Junk->GetActorLocation());
		if (P.X < -40.0f || P.Y < -40.0f || P.X > Canvas->SizeX + 40.0f || P.Y > Canvas->SizeY + 40.0f) { continue; }
		const bool bFocused = PC->GetFocusedJunk() == Junk;
		FLinearColor C = Junk->IsSecured() ? FLinearColor(0.25f, 1.0f, 0.45f) : (Junk->IsCarried() ? FLinearColor(1.0f, 0.70f, 0.12f) : FLinearColor(0.30f, 0.88f, 1.0f));
		const float Size = bFocused ? 8.0f : 4.0f;
		DrawRect(C, P.X - Size * 0.5f, P.Y - Size * 0.5f, Size, Size);
		if (bFocused)
		{
			const FString Label = FString::Printf(TEXT("%s  %d"), *Junk->GetDisplayName(), Junk->GetEstimatedValue());
			DrawShadowText(Label, C, P.X + 12.0f, P.Y - 10.0f, Font, 0.95f);
		}
	}

	if (ARecycleDepositZone* Zone = GM->GetDepositZone())
	{
		const FVector P = Canvas->Project(Zone->GetActorLocation() + FVector(0.0f, 0.0f, 210.0f));
		DrawShadowText(TEXT("回收区"), FLinearColor(0.35f, 1.0f, 1.0f), P.X - 24.0f, P.Y, Font, 1.0f);
	}

	float DroneY = 28.0f;
	for (int32 i = 0; i < GM->GetDrones().Num(); ++i)
	{
		if (ARecycleDrone* Drone = GM->GetDrones()[i])
		{
			DrawShadowText(FString::Printf(TEXT("无人机%d  %s"), i + 1, *Drone->GetStateLabel()),
				FLinearColor(0.88f, 0.94f, 1.0f, 0.82f), 28.0f, DroneY, Font, 0.9f);
			DroneY += 22.0f;
		}
	}
}

void ARecycleHUD::DrawCenterPrompt()
{
	UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;
	const float CX = Canvas->SizeX * 0.5f;
	const float CY = Canvas->SizeY * 0.5f;
	DrawLine(CX - 7.0f, CY, CX - 2.0f, CY, FLinearColor(0.95f, 0.95f, 0.95f, 0.85f), 1.2f);
	DrawLine(CX + 2.0f, CY, CX + 7.0f, CY, FLinearColor(0.95f, 0.95f, 0.95f, 0.85f), 1.2f);
	DrawLine(CX, CY - 7.0f, CX, CY - 2.0f, FLinearColor(0.95f, 0.95f, 0.95f, 0.85f), 1.2f);
	DrawLine(CX, CY + 2.0f, CX, CY + 7.0f, FLinearColor(0.95f, 0.95f, 0.95f, 0.85f), 1.2f);

	ARecyclePlayerController* PC = Cast<ARecyclePlayerController>(GetOwningPlayerController());
	if (!PC || !PC->GetFocusedJunk()) { return; }
	ARecycleJunkActor* Junk = PC->GetFocusedJunk();
	const FString Prompt = Junk->IsAvailableForPickup()
		? FString::Printf(TEXT("E  回收 %s · %d"), *Junk->GetDisplayName(), Junk->GetEstimatedValue())
		: (Junk->IsSecured() ? TEXT("已入库") : TEXT("搬运中"));
	float TW = 0.0f, TH = 0.0f;
	Canvas->TextSize(Font, Prompt, TW, TH, 1.0f, 1.0f);
	DrawShadowText(Prompt, FLinearColor(1.0f, 0.88f, 0.42f), CX - TW * 0.5f, CY + 28.0f, Font, 1.0f);
}

void ARecycleHUD::DrawResultPanel()
{
	UWorld* World = GetWorld();
	ARecycleGameMode* GM = World ? Cast<ARecycleGameMode>(World->GetAuthGameMode()) : nullptr;
	if (!GM || !GM->IsMissionFinished()) { return; }
	const FRecycleMissionResult& R = GM->GetMissionResult();
	UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;
	const float SX = Canvas->SizeX;
	const float SY = Canvas->SizeY;
	DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.58f), 0.0f, 0.0f, SX, SY);

	const FString Title = TEXT("回收完成 · 正在返回大厅");
	float TW = 0.0f, TH = 0.0f;
	Canvas->TextSize(Font, Title, TW, TH, 1.55f, 1.55f);
	DrawShadowText(Title, FLinearColor(0.98f, 0.98f, 0.95f), SX * 0.5f - TW * 0.5f, SY * 0.34f, Font, 1.55f);

	const FString Line = FString::Printf(TEXT("入库 %d 件 · 估值 %d  ·  遗失 %d 件"), R.RecoveredCount, R.RecoveredValue, R.LooseCount);
	Canvas->TextSize(Font, Line, TW, TH, 1.1f, 1.1f);
	DrawShadowText(Line, FLinearColor(0.45f, 0.95f, 1.0f), SX * 0.5f - TW * 0.5f, SY * 0.34f + 58.0f, Font, 1.1f);

	float Y = SY * 0.34f + 104.0f;
	for (const FRecycleJunkStock& Stock : R.Items)
	{
		const FString Row = FString::Printf(TEXT("%s ×%d   +%d"), *ERecycleJunkCatalog::GetInfo(Stock.Type).DisplayName, Stock.Count, Stock.TotalValue);
		Canvas->TextSize(Font, Row, TW, TH, 0.95f, 0.95f);
		DrawShadowText(Row, FLinearColor(0.92f, 0.92f, 0.88f), SX * 0.5f - TW * 0.5f, Y, Font, 0.95f);
		Y += 24.0f;
	}
}
