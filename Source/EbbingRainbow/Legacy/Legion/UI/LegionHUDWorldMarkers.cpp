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


ALegionUnit* ALegionHUD::PickEnemySkyBanner(const FVector2D& ScreenPos) const
{
	ALegionUnit* Best = nullptr;
	double BestDistSq = MAX_dbl;
	for (const FEnemySkyBannerEntry& E : EnemySkyBannerEntries)
	{
		ALegionUnit* U = E.Unit.Get();
		if (!U || U->IsWiped()) { continue; }
		if (!E.HitRect.IsInside(ScreenPos)) { continue; }
		const double D2 = FVector2D::DistSquared(ScreenPos, E.Center);
		if (D2 < BestDistSq)
		{
			BestDistSq = D2;
			Best = U;
		}
	}
	return Best;
}

bool ALegionHUD::GetEnemySkyBannerScreenCenter(const ALegionUnit* Unit, FVector2D& OutCenter) const
{
	for (const FEnemySkyBannerEntry& E : EnemySkyBannerEntries)
	{
		if (E.Unit.Get() == Unit)
		{
			OutCenter = E.Center;
			return true;
		}
	}
	return false;
}

bool ALegionHUD::GetEnemySkyBannerBottomY(const ALegionUnit* Unit, float& OutBottomY) const
{
	for (const FEnemySkyBannerEntry& E : EnemySkyBannerEntries)
	{
		if (E.Unit.Get() == Unit)
		{
			OutBottomY = (float)E.HitRect.Max.Y - 16.0f;
			return true;
		}
	}
	return false;
}


void ALegionHUD::DrawResonantText(const FString& Text, const FLinearColor& Color, float X, float Y,
	UFont* Font, float Scale, FVector2D ShadowOffset, float ShadowAlpha)
{
	if (!Canvas || Text.IsEmpty()) { return; }
	const FLinearColor ShadowCol(0.0f, 0.0f, 0.0f, FMath::Clamp(ShadowAlpha * Color.A, 0.0f, 1.0f));
	DrawText(Text, ShadowCol, X + ShadowOffset.X, Y + ShadowOffset.Y, Font, Scale, false);
	DrawText(Text, Color, X, Y, Font, Scale, false);
}

void ALegionHUD::DrawBonePlate(float X, float Y, float W, float H, const FLinearColor& Accent,
	bool bPrism, bool bEmphasis, bool bHover)
{
	const UERUITheme* T = ERUI::Theme();
	DrawRect(bHover ? FLinearColor(1.0f, 1.0f, 0.98f, 1.0f) : FLinearColor(0.93f, 0.93f, 0.91f, 0.96f), X, Y, W, H);

	const float SW = 4.0f;
	if (bPrism)
	{
		const float S3 = H / 3.0f;
		DrawRect(T->PrismStart, X, Y, SW, S3 + 1.0f);
		DrawRect(T->PrismMid, X, Y + S3, SW, S3 + 1.0f);
		DrawRect(T->PrismEnd, X, Y + 2.0f * S3, SW, H - 2.0f * S3);
	}
	else
	{
		DrawRect(Accent, X, Y, SW, H);
	}

	const FLinearColor Ink(0.02f, 0.02f, 0.03f, bEmphasis ? 0.92f : (bHover ? 0.8f : 0.40f));
	const float Th = bEmphasis ? 1.8f : 1.0f;
	DrawLine(X, Y, X + W, Y, Ink, Th);
	DrawLine(X + W, Y, X + W, Y + H, Ink, Th);
	DrawLine(X + W, Y + H, X, Y + H, Ink, Th);
	DrawLine(X, Y + H, X, Y, Ink, Th);
}

void ALegionHUD::DrawProjectedLine(const FVector& A, const FVector& B, const FLinearColor& Color, float Thickness)
{
	// 一律走近平面裁剪: 端点贴近相机时未裁剪的投影坐标会发散成横贯全屏的长线,
	// 裁剪后的线段才是数学上正确的投影 (DrawClippedWorldLine 内部已实现)
	DrawClippedWorldLine(A, B, Color, Thickness);
}

void ALegionHUD::DrawClippedWorldLine(const FVector& A, const FVector& B, const FLinearColor& Color, float Thickness)
{
	APlayerController* PC = GetOwningPlayerController();
	if (!PC || !Canvas) { return; }

	FVector CamLoc;
	FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);
	const FVector CamFwd = CamRot.Vector();

	constexpr float NearDist = 30.0f;
	const float DepthA = FVector::DotProduct(A - CamLoc, CamFwd);
	const float DepthB = FVector::DotProduct(B - CamLoc, CamFwd);
	if (DepthA < NearDist && DepthB < NearDist) { return; }

	FVector CA = A;
	FVector CB = B;
	if (DepthA < NearDist)
	{
		const float Alpha = (NearDist - DepthA) / FMath::Max(KINDA_SMALL_NUMBER, DepthB - DepthA);
		CA = FMath::Lerp(A, B, Alpha);
	}
	else if (DepthB < NearDist)
	{
		const float Alpha = (NearDist - DepthB) / FMath::Max(KINDA_SMALL_NUMBER, DepthA - DepthB);
		CB = FMath::Lerp(B, A, Alpha);
	}

	const FVector PA = Canvas->Project(CA, false);
	const FVector PB = Canvas->Project(CB, false);
	if (PA.Z <= 0.0f || PB.Z <= 0.0f) { return; }
	DrawLine(PA.X, PA.Y, PB.X, PB.Y, Color, Thickness);
}

void ALegionHUD::DrawEnemySkyBanner(ALegionUnit* Unit, ALegionPlayerController* PC, bool bHovered, bool bFocusedTarget)
{
	if (!Canvas || !Unit || !PC || Unit->IsWiped()) { return; }

	const UERUITheme* T = ERUI::Theme();
	UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;

	FVector CamLoc = FVector::ZeroVector;
	FRotator CamRot = FRotator::ZeroRotator;
	PC->GetPlayerViewPoint(CamLoc, CamRot);

	const FVector BaseWorld = Unit->GetActorLocation() + FVector(0.0f, 0.0f, 45.0f);
	const FVector SkyWorld = Unit->GetSkyBannerWorldLocation();
	const FVector ZenithWorld = SkyWorld + FVector(0.0f, 0.0f, 2400.0f);

	const FLinearColor AccentCol = bHovered
		? FLinearColor(1.0f, 0.28f, 0.16f, 1.0f)
		: (bFocusedTarget ? FLinearColor(0.98f, 0.22f, 0.14f, 1.0f) : T->EnemyMark);
	const FLinearColor CoreCol = bHovered
		? FLinearColor(1.0f, 0.88f, 0.78f, 1.0f)
		: FLinearColor(0.98f, 0.42f, 0.34f, 1.0f);

	// 1. 直插天空的连续通天立柱竖线 (整段近平面裁剪, 绝对平滑无分段断口)
	{
		const float Boost = bHovered ? 1.25f : (bFocusedTarget ? 1.12f : 1.0f);
		const FVector MidWorld = FMath::Lerp(BaseWorld, SkyWorld, 0.52f);

		// 柔和外光晕 (整段 + 上半段叠亮)
		FLinearColor GlowLow = AccentCol;
		GlowLow.A = FMath::Clamp(0.20f * Boost, 0.0f, 0.55f);
		DrawClippedWorldLine(BaseWorld, SkyWorld, GlowLow, bHovered ? 7.0f : 4.6f);

		FLinearColor GlowHigh = AccentCol;
		GlowHigh.A = FMath::Clamp(0.18f * Boost, 0.0f, 0.50f);
		DrawClippedWorldLine(MidWorld, SkyWorld, GlowHigh, bHovered ? 5.0f : 3.2f);

		// 锐利主芯线 (整段连续, 零断缝)
		FLinearColor CoreMain = CoreCol;
		CoreMain.A = FMath::Clamp(0.82f * Boost, 0.0f, 1.0f);
		DrawClippedWorldLine(BaseWorld, SkyWorld, CoreMain, bHovered ? 2.4f : 1.6f);

		// Logo 上方继续向天穹延伸的细尖峰线 ("直插天空" 的庄严纵深感)
		const FVector SpireMid = FMath::Lerp(SkyWorld, ZenithWorld, 0.45f);
		FLinearColor SpireLow = CoreCol;
		SpireLow.A = bHovered ? 0.65f : 0.40f;
		DrawClippedWorldLine(SkyWorld, SpireMid, SpireLow, bHovered ? 1.6f : 1.15f);

		FLinearColor SpireTip = CoreCol;
		SpireTip.A = bHovered ? 0.25f : 0.14f;
		DrawClippedWorldLine(SpireMid, ZenithWorld, SpireTip, 1.0f);
	}

	// 地面起点的极简菱形锚点 (无文字、不挡视线, 仅标明立柱源自哪支敌团)
	{
		const FVector PBase = Canvas->Project(BaseWorld, false);
		if (PBase.Z > 0.0f && PBase.X >= -40.0f && PBase.X <= Canvas->SizeX + 40.0f
			&& PBase.Y >= -40.0f && PBase.Y <= Canvas->SizeY + 40.0f)
		{
			const float R = bHovered ? 7.0f : 5.0f;
			FLinearColor AnchorCol = AccentCol;
			AnchorCol.A = bHovered ? 0.95f : 0.72f;
			DrawLine(PBase.X, PBase.Y - R, PBase.X + R, PBase.Y, AnchorCol, 1.6f);
			DrawLine(PBase.X + R, PBase.Y, PBase.X, PBase.Y + R, AnchorCol, 1.6f);
			DrawLine(PBase.X, PBase.Y + R, PBase.X - R, PBase.Y, AnchorCol, 1.6f);
			DrawLine(PBase.X - R, PBase.Y, PBase.X, PBase.Y - R, AnchorCol, 1.6f);
		}
	}

	// 2. 天空高处的部队 Logo 与番号铭牌
	const FVector Proj = Canvas->Project(SkyWorld, false);
	if (Proj.Z <= 0.0f) { return; }
	if (Proj.X < -140.0f || Proj.X > Canvas->SizeX + 140.0f || Proj.Y < -140.0f || Proj.Y > Canvas->SizeY + 140.0f)
	{
		return;
	}

	const float Dist = FVector::Dist(CamLoc, SkyWorld);
	float IconSize = FMath::Clamp(680000.0f / FMath::Max(2500.0f, Dist), 52.0f, 84.0f);
	if (bHovered) { IconSize *= 1.14f; }

	const float Pad = 6.0f;
	const float BarW = 4.0f;
	const float StripH = 26.0f;
	const float LogoAreaH = IconSize + Pad * 2.0f;
	const FString Name = Unit->GetCallsign().IsEmpty() ? ERGalacticMeta::GetEnemyBrigadeName(1) : Unit->GetCallsign();
	const FString Label = FString::Printf(TEXT("%s · %d/%d"), *Name, Unit->GetAliveCount(), Unit->GetSoldierCount());
	float LabelW = 0.0f, LabelH = 0.0f;
	Canvas->TextSize(Font, Label, LabelW, LabelH, 1.0f, 1.0f);

	const float BoxW = FMath::Max(IconSize + Pad * 2.0f + BarW + 4.0f, LabelW + BarW + 18.0f);
	const float TotalH = LogoAreaH + StripH;
	const float X = Proj.X - BoxW * 0.5f;
	const float Y = Proj.Y - LogoAreaH * 0.5f;

	// 立柱下方几道精致的刻度短横线 (机能光学标尺感)
	for (int32 k = 1; k <= 2; ++k)
	{
		const float TickY = Y + TotalH + k * 12.0f;
		const float HalfTick = (k == 1 ? 8.0f : 5.0f);
		FLinearColor TickCol = CoreCol;
		TickCol.A = bHovered ? 0.85f : 0.45f;
		DrawLine(Proj.X - HalfTick, TickY, Proj.X + HalfTick, TickY, TickCol, 1.2f);
	}

	// 无白底卡片: 浮空暗影图标 + 纯白错位阴影文字 + 底部细血条
	const float InnerX = Proj.X - IconSize * 0.5f;
	const float InnerY = Y + Pad;
	DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.65f), InnerX - 2.0f, InnerY - 2.0f, IconSize + 4.0f, IconSize + 4.0f);

	if (UTexture2D* LogoTex = GetClassLogoTexture(Unit->GetArchetype(), false))
	{
		if (LogoTex->GetResource())
		{
			FCanvasTileItem Tile(FVector2D(InnerX, InnerY), LogoTex->GetResource(),
				FVector2D(IconSize, IconSize), FLinearColor::White);
			Tile.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(Tile);
		}
	}

	// 底部番号与存活兵力 (纯白+黑色错位阴影) + 血条 (带黑影)
	const float TextX = Proj.X - LabelW * 0.5f;
	const float TextY = Y + LogoAreaH + 2.0f;
	DrawResonantText(Label, bHovered ? FLinearColor(1.0f, 1.0f, 1.0f, 1.0f) : FLinearColor(0.99f, 0.99f, 0.98f, 0.96f),
		TextX, TextY, Font, 1.0f);

	const float HPRatio = FMath::Clamp(Unit->GetLegionHP() / FMath::Max(1.0f, Unit->GetLegionMaxHP()), 0.0f, 1.0f);
	const float BarWTotal = FMath::Max(IconSize, LabelW);
	const float BarLeftX = Proj.X - BarWTotal * 0.5f;
	const float BarTopY = Y + TotalH - 4.0f;
	DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.65f), BarLeftX - 1.0f, BarTopY - 1.0f, BarWTotal + 2.0f, 5.0f);
	DrawRect(AccentCol, BarLeftX, BarTopY, BarWTotal * HPRatio, 3.0f);

	// 瞄准悬停 / 集火锁定光学角括弧
	if (bHovered || bFocusedTarget)
	{
		const float Outset = bHovered ? 7.0f : 4.0f;
		const float Arm = bHovered ? 14.0f : 10.0f;
		const float Th = bHovered ? 2.5f : 1.8f;
		const FLinearColor LockCol = bHovered ? T->Accent : FLinearColor(1.0f, 0.22f, 0.14f, 0.96f);
		const float L = X - Outset;
		const float R = X + BoxW + Outset;
		const float Top = Y - Outset;
		const float Bot = Y + TotalH + Outset;

		DrawLine(L, Top, L + Arm, Top, LockCol, Th);
		DrawLine(L, Top, L, Top + Arm, LockCol, Th);
		DrawLine(R, Top, R - Arm, Top, LockCol, Th);
		DrawLine(R, Top, R, Top + Arm, LockCol, Th);
		DrawLine(L, Bot, L + Arm, Bot, LockCol, Th);
		DrawLine(L, Bot, L, Bot - Arm, LockCol, Th);
		DrawLine(R, Bot, R - Arm, Bot, LockCol, Th);
		DrawLine(R, Bot, R, Bot - Arm, LockCol, Th);
	}

	// 顶部集火状态标 (无底盒, 鲜红错位阴影字)
	if (bFocusedTarget)
	{
		const FString Tag = TEXT("集火目标");
		float TagW = 0.0f, TagH = 0.0f;
		Canvas->TextSize(Font, Tag, TagW, TagH, 0.95f, 0.95f);
		const float PX = Proj.X - TagW * 0.5f;
		const float PY = Y - TagH - (bHovered ? 12.0f : 8.0f);
		DrawResonantText(Tag, FLinearColor(1.0f, 0.36f, 0.24f, 1.0f), PX, PY, Font, 0.95f);
	}

	// 记录可点击/可瞄准命中区域 (适度留边, 抬头右键锁定手感顺畅)
	constexpr float HitPad = 16.0f;
	FEnemySkyBannerEntry Entry;
	Entry.Unit = Unit;
	Entry.HitRect = FBox2D(FVector2D(X - HitPad, Y - HitPad), FVector2D(X + BoxW + HitPad, Y + TotalH + HitPad));
	Entry.Center = FVector2D(Proj.X, Y + TotalH * 0.5f);
	Entry.DistSq = Dist * Dist;
	EnemySkyBannerEntries.Add(Entry);
}

void ALegionHUD::DrawDropZoneWarning(const FVector& WorldPos, const FString& Label, float RemainingSec)
{
	const FVector P = Canvas->Project(WorldPos + FVector(0, 0, 180.0f), false);
	if (P.Z <= 0.0f) { return; }

	const float R = 18.0f;
	const FLinearColor Red(0.92f, 0.14f, 0.10f, 0.92f);
	DrawLine(P.X, P.Y - R, P.X + R, P.Y, Red, 2.0f);
	DrawLine(P.X + R, P.Y, P.X, P.Y + R, Red, 2.0f);
	DrawLine(P.X, P.Y + R, P.X - R, P.Y, Red, 2.0f);
	DrawLine(P.X - R, P.Y, P.X, P.Y - R, Red, 2.0f);

	const FString Txt = FString::Printf(TEXT("%s  %.0f 秒后"), *Label, RemainingSec);
	DrawResonantText(Txt, Red, P.X - 42.0f, P.Y - 36.0f, nullptr, 0.9f);
}

void ALegionHUD::DrawUnitBadge(ALegionUnit* Unit, bool bSelected)
{
	const UERUITheme* T = ERUI::Theme();
	const bool bAlly = (Unit->GetTeam() == ELegionTeam::Player);
	const FLinearColor MarkCol = bSelected ? T->Accent : (bAlly ? T->AllyMark : T->EnemyMark);

	// 地面投影细环与朝向角标 (贴合自然散阵, 取代生硬矩形盒)
	{
		const FVector Center = Unit->GetActorLocation() + FVector(0.0f, 0.0f, 28.0f);
		const FVector Fwd = Unit->GetFacingVector();
		const FVector Right(-Fwd.Y, Fwd.X, 0.0f);
		const float RingR = FMath::Max(260.0f, (Unit->GetFormationHalfExtent().X + Unit->GetFormationHalfExtent().Y) * 0.45f);

		// 16 段轻细战术地面圈
		FLinearColor RingCol = MarkCol;
		RingCol.A = bSelected ? 0.72f : 0.24f;
		constexpr int32 Segs = 16;
		for (int32 s = 0; s < Segs; ++s)
		{
			const float A0 = ((float)s / Segs) * 2.0f * PI;
			const float A1 = ((float)(s + 1) / Segs) * 2.0f * PI;
			const FVector P0 = Center + FVector(FMath::Cos(A0) * RingR, FMath::Sin(A0) * RingR, 0.0f);
			const FVector P1 = Center + FVector(FMath::Cos(A1) * RingR, FMath::Sin(A1) * RingR, 0.0f);
			DrawProjectedLine(P0, P1, RingCol, bSelected ? 1.8f : 1.0f);
		}

		// 前锋朝向小角标
		const float TipDist = RingR + 120.0f;
		const FVector Tip = Center + Fwd * TipDist;
		const FVector WingL = Center + Fwd * (TipDist - 110.0f) - Right * 150.0f;
		const FVector WingR = Center + Fwd * (TipDist - 110.0f) + Right * 150.0f;
		FLinearColor ChevronCol = MarkCol;
		ChevronCol.A = bSelected ? 0.95f : 0.55f;
		DrawProjectedLine(WingL, Tip, ChevronCol, bSelected ? 2.4f : 1.5f);
		DrawProjectedLine(WingR, Tip, ChevronCol, bSelected ? 2.4f : 1.5f);
	}

	// 敌军不再在头顶显示番号牌 (改由 DrawEnemySkyBanner 在天空高处直插显示部队 Logo)
	if (!bAlly) { return; }

	const FVector Proj = Canvas->Project(Unit->GetActorLocation() + FVector(0.0f, 0.0f, 340.0f), false);
	if (Proj.Z <= 0.0f) { return; }
	if (Proj.X < -80.0f || Proj.X > Canvas->SizeX + 80.0f || Proj.Y < -80.0f || Proj.Y > Canvas->SizeY + 80.0f)
	{
		return;
	}

	UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;
	const FString Name = Unit->GetCallsign().IsEmpty() ? ERGalacticMeta::GetBrigadeName(1) : Unit->GetCallsign();
	const FString Label = FString::Printf(TEXT("%s · %d/%d"), *Name, Unit->GetAliveCount(), Unit->GetSoldierCount());
	float TW = 0.0f, TH = 0.0f;
	Canvas->TextSize(Font, Label, TW, TH, 1.0f, 1.0f);

	const float IconSz = bSelected ? 26.0f : 22.0f;
	const float BarW = bSelected ? 3.0f : 0.0f;
	const float BarGap = bSelected ? 6.0f : 0.0f;
	const float W = BarW + BarGap + IconSz + 8.0f + TW;
	const float H = FMath::Max(IconSz, TH + 6.0f);
	const float X = Proj.X - W * 0.5f;
	const float Y = Proj.Y - H;

	// 无白底卡片: 选中态左侧 3px 金条 + 浮空暗影图标 + 纯白错位阴影文字 + 细血条
	if (bSelected)
	{
		DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.72f), X + 1.0f, Y + 1.0f, BarW, H);
		DrawRect(MarkCol, X, Y, BarW, H);
	}

	// 我方部队占位 Logo (1px 暗影边框)
	const float IX = X + BarW + BarGap;
	const float IY = Y + (H - IconSz) * 0.5f;
	DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.65f), IX - 1.0f, IY - 1.0f, IconSz + 2.0f, IconSz + 2.0f);
	if (UTexture2D* LogoTex = GetClassLogoTexture(Unit->GetArchetype(), true))
	{
		if (LogoTex->GetResource())
		{
			FCanvasTileItem Tile(FVector2D(IX, IY), LogoTex->GetResource(), FVector2D(IconSz, IconSz), FLinearColor::White);
			Tile.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(Tile);
		}
	}

	const float TextX = IX + IconSz + 8.0f;
	const float TextY = Y + (H - 4.0f - TH) * 0.5f;
	const FLinearColor TextCol = bSelected ? FLinearColor(1.0f, 0.92f, 0.68f, 1.0f) : FLinearColor(0.99f, 0.99f, 0.98f, 0.96f);
	DrawResonantText(Label, TextCol, TextX, TextY, Font, 1.0f);

	// 贴字底 2px 细血条 (带黑影)
	const float HPRatio = FMath::Clamp(Unit->GetLegionHP() / FMath::Max(1.0f, Unit->GetLegionMaxHP()), 0.0f, 1.0f);
	const float HPBarY = TextY + TH + 2.0f;
	DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.65f), TextX - 1.0f, HPBarY - 1.0f, TW + 2.0f, 4.0f);
	DrawRect(MarkCol, TextX, HPBarY, TW * HPRatio, 2.0f);
}
