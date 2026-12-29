#include "Campaign/Host/ERLayerHUD.h"
#include "Campaign/Combat/ERCombatInterfaces.h"
#include "Campaign/World/ERDialogueSubsystem.h"
#include "Campaign/Host/ERFirstPersonCharacter.h"
#include "Campaign/Combat/ERHealthComponent.h"
#include "Campaign/World/ERInteractionSubsystem.h"
#include "Campaign/Progression/ERInventorySubsystem.h"
#include "Campaign/Catalogs/ERItemCatalog.h"
#include "Campaign/World/ERItemPickup.h"
#include "Campaign/Host/ERLayerGameModeBase.h"
#include "Campaign/Host/ERLayerPlayerController.h"
#include "Campaign/Host/ERModalInputSubsystem.h"
#include "Campaign/World/ERNPCActor.h"
#include "Campaign/Catalogs/ERRelicCatalog.h"
#include "Campaign/Progression/ERRelicDrop.h"
#include "Campaign/Progression/ERRewardSubsystem.h"
#include "Campaign/Progression/ERRunSubsystem.h"
#include "Campaign/Catalogs/ERWeaponCatalog.h"
#include "Campaign/Combat/ERWeaponSubsystem.h"
#include "Campaign/World/ERWorldRegistrySubsystem.h"
#include "CanvasItem.h"
#include "Core/ERCollisionChannels.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "UI/Common/ERUIStatics.h"

namespace
{
	const FLinearColor HUDWhite(0.99f, 0.99f, 0.98f, 1.0f);
	const FLinearColor HUDWhiteDim(0.92f, 0.92f, 0.90f, 0.62f);
	const FLinearColor HUDWhiteGhost(0.92f, 0.92f, 0.90f, 0.28f);
	const FLinearColor HUDGold(0.96f, 0.56f, 0.04f, 1.0f);
	const FLinearColor HUDDanger(0.84f, 0.05f, 0.03f, 1.0f);
	const FLinearColor HUDPureInk(0.006f, 0.007f, 0.009f, 1.0f);
	const FLinearColor HUDObsidian(0.012f, 0.014f, 0.018f, 0.92f);
}

FLinearColor AERLayerHUD::ShadowOf(FLinearColor C, float Mult) const
{
	return FLinearColor(0.f, 0.f, 0.f, FMath::Clamp(C.A * Mult, 0.f, 0.92f));
}

FSlateFontInfo AERLayerHUD::MakeScaledFont(float Size, float S) const
{
	const int32 FontPt = FMath::Max(8, FMath::RoundToInt(Size * S * 0.75f));
	return ERUI::FontBold(FontPt);
}

FVector2D AERLayerHUD::MeasureTextSize(const FString& Text, const FSlateFontInfo& FontInfo) const
{
	if (Text.IsEmpty())
	{
		return FVector2D::ZeroVector;
	}
	if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
	{
		return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, FontInfo);
	}
	return FVector2D(float(Text.Len()) * float(FontInfo.Size), float(FontInfo.Size));
}

void AERLayerHUD::DrawResonantText(const FString& Text, float U, float V, float Size, float S, FLinearColor Color,
	bool bCentered, bool bShadow)
{
	DrawResonantTextAligned(Text, U, V, Size, S, Color, bCentered ? EERVisorAlign::Center : EERVisorAlign::Left, bShadow);
}

void AERLayerHUD::DrawResonantTextAligned(const FString& Text, float U, float V, float Size, float S, FLinearColor Color,
	EERVisorAlign Align, bool bShadow)
{
	if (Text.IsEmpty() || !Canvas)
	{
		return;
	}
	const FSlateFontInfo FontInfo = MakeScaledFont(Size, S);
	if (IsVisorActive())
	{
		MakeVisorPainter().Text(Text, FVector2D(U, V), FontInfo, Color, Align, bShadow);
		return;
	}
	// 平面/模态路径同样先刷出 VisorBatch，避免先前入队的边框与图标被推迟到帧末覆盖在文字或右键菜单之上
	FlushVisorBatch();
	if (Align != EERVisorAlign::Left)
	{
		const float W = MeasureTextSize(Text, FontInfo).X;
		U -= (Align == EERVisorAlign::Center) ? (W * 0.5f) : W;
	}
	const FVector2D Pos(FMath::RoundToFloat(U), FMath::RoundToFloat(V));
	FCanvasTextItem Item(Pos, FText::FromString(Text), FontInfo, Color);
	Item.Scale = FVector2D(1.f, 1.f);
	if (bShadow)
	{
		const float OX = (Size > 60.f ? 4.0f : (Size > 22.f ? 2.5f : 1.5f)) * S;
		const float OY = (Size > 60.f ? 5.5f : (Size > 22.f ? 3.5f : 2.0f)) * S;
		Item.EnableShadow(ShadowOf(Color, 0.88f), FVector2D(OX, OY));
	}
	Canvas->DrawItem(Item);
}

void AERLayerHUD::DrawVisorRect(FLinearColor Color, float RX, float RY, float RW, float RH, bool bShadow)
{
	if (!Canvas)
	{
		return;
	}
	MakeVisorPainter().Rect(FVector2D(RX, RY), FVector2D(RW, RH), Color, bShadow);
}

void AERLayerHUD::DrawShadowRect(float RX, float RY, float RW, float RH, float S, FLinearColor Color, bool bShadow)
{
	if (!Canvas)
	{
		return;
	}
	MakeVisorPainter().Rect(FVector2D(RX, RY), FVector2D(RW, RH), Color, bShadow);
}

void AERLayerHUD::DrawShadowLine(float X1, float Y1, float X2, float Y2, float S, FLinearColor Color, float Thick, bool bShadow)
{
	if (!Canvas)
	{
		return;
	}
	MakeVisorPainter().Line(FVector2D(X1, Y1), FVector2D(X2, Y2), Color, Thick, bShadow);
}

void AERLayerHUD::DrawBoxOutline(float BX, float BY, float BW, float BH, float S, FLinearColor Color, float Thick, bool bShadow)
{
	if (!Canvas)
	{
		return;
	}
	MakeVisorPainter().BoxOutline(FVector2D(BX, BY), FVector2D(BW, BH), Color, Thick, bShadow);
}

void AERLayerHUD::DrawDiamond(float CX, float CY, float R, float S, FLinearColor Color, float Thick, bool bFilled, bool bShadow)
{
	if (!Canvas)
	{
		return;
	}
	MakeVisorPainter().Diamond(FVector2D(CX, CY), R, Color, Thick, bFilled, bShadow);
}

void AERLayerHUD::DrawCrossIcon(float CX, float CY, float R, float S, FLinearColor Color, float Thick, bool bShadow)
{
	const float Arm = Thick * 0.5f;
	DrawShadowRect(CX - Arm, CY - R, Thick, R * 2.f, S, Color, bShadow);
	DrawShadowRect(CX - R, CY - Arm, R * 2.f, Thick, S, Color, bShadow);
}

void AERLayerHUD::DrawBarsIcon(float CX, float CY, float R, float S, FLinearColor Color, float Thick, bool bShadow)
{
	const float Step = R * 0.72f;
	const float Heights[3] = { R * 0.9f, R * 1.4f, R * 1.9f };
	for (int32 K = 0; K < 3; ++K)
	{
		const float BX = CX + (K - 1) * Step - Thick * 0.5f;
		DrawShadowRect(BX, CY + R - Heights[K], Thick, Heights[K], S, Color, bShadow);
	}
}

void AERLayerHUD::DrawGateIcon(float CX, float CY, float R, float S, FLinearColor Color, bool bUnlocked, bool bShadow)
{
	const float GW = R * 1.55f, GH = R * 2.0f;
	DrawBoxOutline(CX - GW * 0.5f, CY - GH * 0.5f, GW, GH, S, Color, 1.8f * S, bShadow);
	if (bUnlocked)
	{
		DrawDiamond(CX, CY, R * 0.48f, S, Color, 1.5f * S, true, bShadow);
	}
	else
	{
		DrawShadowLine(CX - GW * 0.32f, CY, CX + GW * 0.32f, CY, S, Color, 1.8f * S, bShadow);
	}
}

void AERLayerHUD::DrawGridIcon(float CX, float CY, float R, float S, FLinearColor Color, bool bShadow)
{
	const float Cell = R * 0.72f;
	const float Gap = R * 0.28f;
	const float Step = Cell + Gap;
	const float StartX = CX - (Cell * 2.f + Gap) * 0.5f;
	const float StartY = CY - (Cell * 2.f + Gap) * 0.5f;
	for (int32 RY = 0; RY < 2; ++RY)
	{
		for (int32 RX = 0; RX < 2; ++RX)
		{
			DrawShadowRect(StartX + RX * Step, StartY + RY * Step, Cell, Cell, S, Color, bShadow);
		}
	}
}

void AERLayerHUD::DrawItemIcon(const FString& IconKind, float CX, float CY, float R, float S, FLinearColor Color, bool bShadow)
{
	if (!Canvas)
	{
		return;
	}
	const float T = FMath::Max(1.2f, 1.7f * S);
	if (IconKind == TEXT("Crystal"))
	{
		FERVisorPainter P = MakeVisorPainter();
		ScratchIconPts.Reset(5);
		ScratchIconPts.Add(FVector2D(CX, CY - R * 1.15f));
		ScratchIconPts.Add(FVector2D(CX + R * 0.62f, CY - R * 0.15f));
		ScratchIconPts.Add(FVector2D(CX + R * 0.40f, CY + R * 1.05f));
		ScratchIconPts.Add(FVector2D(CX - R * 0.40f, CY + R * 1.05f));
		ScratchIconPts.Add(FVector2D(CX - R * 0.62f, CY - R * 0.15f));
		P.Polyline(ScratchIconPts, Color, T, true, bShadow);
		P.Line(FVector2D(CX, CY - R * 0.75f), FVector2D(CX, CY + R * 0.75f), Color, T * 0.85f, false);
		P.Diamond(FVector2D(CX, CY - R * 0.10f), R * 0.28f, Color, T * 0.7f, true, false);
	}
	else if (IconKind == TEXT("Cell"))
	{
		const float BW = R * 1.18f;
		const float BH = R * 1.70f;
		DrawShadowRect(CX - BW * 0.28f, CY - BH * 0.5f - R * 0.24f, BW * 0.56f, R * 0.26f, S, Color, bShadow);
		DrawBoxOutline(CX - BW * 0.5f, CY - BH * 0.5f, BW, BH, S, Color, T, bShadow);
		const float BarW = BW * 0.64f;
		const float BarH = BH * 0.16f;
		DrawShadowRect(CX - BarW * 0.5f, CY - BarH * 0.5f - BH * 0.20f, BarW, BarH, S, Color, false);
		DrawShadowRect(CX - BarW * 0.5f, CY - BarH * 0.5f + BH * 0.04f, BarW, BarH, S, Color, false);
		DrawShadowRect(CX - BarW * 0.5f, CY - BarH * 0.5f + BH * 0.28f, BarW, BarH, S, Color, false);
	}
	else if (IconKind == TEXT("Plate"))
	{
		const float PW = R * 1.65f;
		const float PH = R * 0.92f;
		const FLinearColor Back(Color.R * 0.55f, Color.G * 0.55f, Color.B * 0.55f, Color.A * 0.85f);
		DrawBoxOutline(CX - PW * 0.5f + R * 0.22f, CY - PH * 0.5f - R * 0.24f, PW, PH, S, Back, T * 0.85f, false);
		DrawShadowRect(CX - PW * 0.5f - R * 0.08f, CY - PH * 0.5f + R * 0.14f, PW, PH, S, FLinearColor(Color.R, Color.G, Color.B, 0.22f * Color.A), false);
		DrawBoxOutline(CX - PW * 0.5f - R * 0.08f, CY - PH * 0.5f + R * 0.14f, PW, PH, S, Color, T, bShadow);
		DrawShadowRect(CX - PW * 0.34f, CY + R * 0.06f, R * 0.24f, R * 0.24f, S, Color, false);
		DrawShadowRect(CX + PW * 0.18f, CY + R * 0.06f, R * 0.24f, R * 0.24f, S, Color, false);
	}
	else if (IconKind == TEXT("Ring"))
	{
		FERVisorPainter P = MakeVisorPainter();
		P.Arc(FVector2D(CX, CY), R * 0.90f, 0.f, 360.f, Color, T * 1.1f, 24, bShadow);
		P.Diamond(FVector2D(CX, CY), R * 0.42f, Color, T * 0.85f, true, false);
	}
	else if (IconKind == TEXT("Diamond"))
	{
		DrawDiamond(CX, CY, R * 1.05f, S, Color, T, false, bShadow);
		DrawDiamond(CX, CY, R * 0.50f, S, Color, T * 0.8f, true, false);
	}
	else if (IconKind == TEXT("Gear"))
	{
		FERVisorPainter P = MakeVisorPainter();
		P.Arc(FVector2D(CX, CY), R * 0.62f, 0.f, 360.f, Color, T * 1.05f, 18, bShadow);
		P.Arc(FVector2D(CX, CY), R * 0.24f, 0.f, 360.f, Color, T * 0.9f, 12, false);
		for (int32 K = 0; K < 6; ++K)
		{
			const float Ang = FMath::DegreesToRadians(60.f * float(K));
			const FVector2D Dir(FMath::Cos(Ang), FMath::Sin(Ang));
			P.Line(FVector2D(CX, CY) + Dir * (R * 0.58f), FVector2D(CX, CY) + Dir * (R * 1.02f), Color, T * 1.35f, bShadow);
		}
	}
	else // "Hex" 及兜底
	{
		FERVisorPainter P = MakeVisorPainter();
		ScratchIconPts.Reset(6);
		for (int32 K = 0; K < 6; ++K)
		{
			const float Ang = FMath::DegreesToRadians(60.f * float(K) - 30.f);
			ScratchIconPts.Add(FVector2D(CX + FMath::Cos(Ang) * R, CY + FMath::Sin(Ang) * R));
		}
		P.Polyline(ScratchIconPts, Color, T, true, bShadow);
		P.Diamond(FVector2D(CX, CY), R * 0.38f, Color, T * 0.8f, true, false);
	}
}

void AERLayerHUD::DrawKeycapPrompt(float CX, float CY, float S, const TCHAR* KeyLabel, float& OutSymbolX)
{
	const float KeySz = 30.f * S;
	const float KeyLeft = CX - 29.f * S;
	const float KeyTop = CY - KeySz * 0.5f;
	FERVisorPainter P = MakeVisorPainter();
	P.Rect(FVector2D(KeyLeft, KeyTop), FVector2D(KeySz, KeySz), FLinearColor(0.01f, 0.012f, 0.016f, 0.44f), false);
	P.BoxOutline(FVector2D(KeyLeft, KeyTop), FVector2D(KeySz, KeySz), HUDWhite, 1.5f * S, true);
	const FString LabelStr(KeyLabel);
	const FVector2D LabelSz = MeasureTextSize(LabelStr, MakeScaledFont(16, S));
	DrawResonantTextAligned(LabelStr, KeyLeft + KeySz * 0.5f, KeyTop + (KeySz - LabelSz.Y) * 0.5f - 1.f * S, 16, S, HUDWhite, EERVisorAlign::Center);
	OutSymbolX = CX + 24.f * S;
}

bool AERLayerHUD::ShouldShowEnemyHealthBar(const AERLayerGameModeBase* GM, const IERCombatEnemy* Enemy) const
{
	// 统一规则：任意层敌人只在受到攻击后短暂显示血条，未受击/已击毁均不显示。
	return Enemy && Enemy->IsEnemyHealthBarVisible();
}

void AERLayerHUD::DrawEnemyHealthBar(const AERLayerGameModeBase* GM, const AActor* EnemyActor, const IERCombatEnemy* Enemy, float W, float H, float S)
{
	if (!EnemyActor || !Enemy || !Canvas || !PlayerOwner || !ShouldShowEnemyHealthBar(GM, Enemy))
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FVector CamLoc = FVector::ZeroVector;
	FRotator CamRot = FRotator::ZeroRotator;
	PlayerOwner->GetPlayerViewPoint(CamLoc, CamRot);
	const FVector CamFwd = CamRot.Vector();
	const FRotationMatrix CamBasis(CamRot);
	const FVector CamRight = CamBasis.GetScaledAxis(EAxis::Y);
	const FVector CamUp = CamBasis.GetScaledAxis(EAxis::Z);

	// 锚点取屏幕正上方的机体上沿：对零重力任意姿态与相机滚转都稳定
	const float BodyRadius = Enemy->GetEnemyBodyRadius();
	const FVector WorldAnchor = EnemyActor->GetActorLocation() + CamUp * (BodyRadius * 0.78f + 26.f);
	const float Depth = FVector::DotProduct(WorldAnchor - CamLoc, CamFwd);
	if (Depth <= 60.f)
	{
		return;
	}
	const FVector Proj = Project(WorldAnchor);
	if (Proj.Z <= 0.f || Proj.X < 10.f * S || Proj.X > W - 10.f * S || Proj.Y < 14.f * S || Proj.Y > H - 14.f * S)
	{
		return;
	}

	const float Alpha = Enemy->GetEnemyHealthBarAlpha();
	if (Alpha <= 0.f)
	{
		return;
	}
	const float Ratio = FMath::Clamp(Enemy->GetEnemyHP() / FMath::Max(1.f, Enemy->GetEnemyMaxHP()), 0.f, 1.f);
	const float DistScale = FMath::Clamp(2100.f / Depth, 0.62f, 1.f);

	// 小号血条：总宽约 47px（旧版 68px）
	const float BarW = 44.f * S * DistScale;
	const float BarH = 3.6f * S * DistScale;
	const float Border = 1.5f * S * DistScale;
	const float TotalW = BarW + Border * 2.f;
	const float TotalH = BarH + Border * 2.f;
	const float CenterX = Proj.X;
	const float BarLeft = CenterX - BarW * 0.5f;
	const float BarTop = Proj.Y - BarH * 0.5f;
	const float FrameL = BarLeft - Border;
	const float FrameT = BarTop - Border;

	// 世界空间遮挡采样：降采样为 5 列简化碰撞射线，并按 60ms 节流缓存每目标可见掩码（较原 10 列复杂射线降耗 >90%）
	const float HFov = PlayerOwner->PlayerCameraManager ? PlayerOwner->PlayerCameraManager->GetFOVAngle() : 90.f;
	const float WorldPerPx = 2.f * Depth * FMath::Tan(FMath::DegreesToRadians(HFov * 0.5f)) / FMath::Max(1.f, W);
	constexpr int32 SampleCols = 5;
	const double NowSec = World->GetTimeSeconds();
	FEnemyBarVisCache& VisEntry = EnemyBarVisCache.FindOrAdd(EnemyActor);
	uint32 VisMask = VisEntry.VisMask;
	if (NowSec >= VisEntry.NextTraceTime)
	{
		VisMask = 0;
		FCollisionQueryParams LOSParams(SCENE_QUERY_STAT(EnemyHealthBarLOS), false, EnemyActor);
		// 相机位于玩家胶囊内，而玩家胶囊对 BattleLOS 默认响应为 Block：
		// 必须显式忽略玩家 Pawn，否则所有列都会在起点处命中自身被误判为遮挡。
		if (const APawn* ViewPawn = PlayerOwner->GetPawn())
		{
			LOSParams.AddIgnoredActor(ViewPawn);
		}
		for (int32 I = 0; I < SampleCols; ++I)
		{
			const float U = (float(I) + 0.5f) / float(SampleCols);
			const FVector Sample = WorldAnchor + CamRight * (((U - 0.5f) * TotalW) * WorldPerPx);
			const FVector RayDir = (Sample - CamLoc).GetSafeNormal();
			const FVector RayStart = CamLoc + RayDir * 18.f; // 离开第一人称视点近裁剪区，避免贴脸自碰撞
			if (!World->LineTraceTestByChannel(RayStart, Sample, ER_TRACE_BATTLELOS, LOSParams))
			{
				VisMask |= (1u << I);
			}
		}
		VisEntry.VisMask = VisMask;
		VisEntry.NextTraceTime = NowSec + 0.06;
		if (EnemyBarVisCache.Num() > 64)
		{
			for (auto It = EnemyBarVisCache.CreateIterator(); It; ++It)
			{
				if (!It.Key().IsValid())
				{
					It.RemoveCurrent();
				}
			}
		}
	}
	if (VisMask == 0)
	{
		return;
	}
	FlushVisorBatch();

	// 极简样式：纯白填充 + 纯黑描边，未填充部分透明透出场景；掉血时白条直接缩短
	const FLinearColor BarInk(0.f, 0.f, 0.f, 0.94f * Alpha);
	const FLinearColor BarWhite(1.f, 1.f, 1.f, Alpha);

	const float ColW = TotalW / float(SampleCols);
	const float FillEndPx = BarLeft + BarW * Ratio;

	for (int32 I = 0; I < SampleCols; ++I)
	{
		if (!(VisMask & (1u << I)))
		{
			continue;
		}
		const float X0 = FrameL + I * ColW;
		const float X1 = X0 + ColW;
		const bool bLeftCut = (I == 0) || !(VisMask & (1u << (I - 1)));
		const bool bRightCut = (I == SampleCols - 1) || !(VisMask & (1u << (I + 1)));

		// 黑框：相邻可见列共享上下边，被遮挡的断口补上竖向黑边
		DrawRect(BarInk, X0 - 0.3f, FrameT, ColW + 0.6f, Border);
		DrawRect(BarInk, X0 - 0.3f, FrameT + Border + BarH, ColW + 0.6f, Border);
		if (bLeftCut)
		{
			DrawRect(BarInk, X0, FrameT, Border, TotalH);
		}
		if (bRightCut)
		{
			DrawRect(BarInk, X1 - Border, FrameT, Border, TotalH);
		}

		const float IX0 = FMath::Max(X0, BarLeft);
		const float IX1 = FMath::Min(X1, BarLeft + BarW);
		if (IX1 <= IX0)
		{
			continue;
		}
		// 仅绘制纯白当前生命，空槽保持透明（透出场景，不铺底色）
		const float WhiteEnd = FMath::Min(IX1, FillEndPx);
		if (WhiteEnd > IX0)
		{
			DrawRect(BarWhite, IX0, BarTop, WhiteEnd - IX0, BarH);
		}
	}
}

void AERLayerHUD::DrawCrosshair(AERLayerGameModeBase* GM, float CX, float CY, float S)
{
	const bool bMono = IsMonochromeHUD();
	const float CrossR = (GM->GetHitMarkerTime() > 0.f ? 14.f : (GM->GetHitFeedbackTime() > 0.f ? 13.f : 6.5f)) * S;
	const FLinearColor AccentCol = bMono ? HUDWhite : HUDGold;
	const FLinearColor CrossCol = (GM->GetHitMarkerTime() > 0.f) ? AccentCol : HUDWhite;
	DrawDiamond(CX, CY, CrossR, S, CrossCol, 1.7f * S, false);
	DrawShadowRect(CX - 1.2f * S, CY - 1.2f * S, 2.4f * S, 2.4f * S, S, CrossCol);
	if (GM->GetHitMarkerTime() > 0.f)
	{
		const float TIn = 7.f * S, TOut = 15.f * S;
		for (int32 SX : {-1, 1})
		{
			for (int32 SY : {-1, 1})
			{
				DrawShadowLine(CX + SX * TIn, CY + SY * TIn, CX + SX * TOut, CY + SY * TOut, S, AccentCol, 2.2f * S);
			}
		}
	}
}

void AERLayerHUD::DrawLayerNotice(AERLayerGameModeBase* GM, float W, float H, float S)
{
	// UI/UX aesthetic rule: self-explanatory graphic HUD only, no explanatory prose banners.
}

void AERLayerHUD::DrawHUD()
{
	Super::DrawHUD();

	UWorld* World = GetWorld();
	AERLayerGameModeBase* GM = World ? World->GetAuthGameMode<AERLayerGameModeBase>() : nullptr;
	if (!Canvas || !GM || !PlayerOwner || !PlayerOwner->GetPawn() || !ShouldDrawLayerHUD(GM))
	{
		return;
	}
	const float W = Canvas->SizeX;
	const float H = Canvas->SizeY;
	const float S = FMath::Min(W / 1520.f, H / 870.f);
	const UERRunSubsystem* RunSub = UERRunSubsystem::Get(World);

	// 面罩曲面映射：屏幕 chrome 走曲面，世界空间标记在各自作用域里 bypass
	Visor.Setup(W, H, S, GetVisorStrength());
	VisorBatch.ResetForFrame();
	bVisorBypass = false;

	// 统一模态优先级（与 AERLayerPlayerController::ProcessLayerInput 共用 UERModalInputSubsystem::ResolveActiveModal）
	const EERModalKind ActiveModal = UERModalInputSubsystem::ResolveActiveModal(*GM);
	if (ActiveModal == EERModalKind::None && !GM->IsMapOpen())
	{
		const auto* PC = Cast<AERLayerPlayerController>(PlayerOwner);
		if (PC && PC->IsCameraModeActive())
		{
			return;
		}
		DrawLayerPlayingHUD(GM, W, H, S);
		DrawCommonCombatHUD(GM, RunSub, W, H, S);
	}
	else if (ActiveModal == EERModalKind::None)
	{
		DrawLayerMapOverlay(GM, W, H, S);
	}
	else if (ActiveModal == EERModalKind::Dialogue)
	{
		FVisorBypassScope Scope(this);
		DrawDialogueModal(GM, W, H, S);
	}
	else if (ActiveModal == EERModalKind::Reward)
	{
		FVisorBypassScope Scope(this);
		DrawRewardModal(GM, W, H, S);
	}
	else if (ActiveModal == EERModalKind::WeaponStation)
	{
		FVisorBypassScope Scope(this);
		DrawWeaponStationModal(GM, W, H, S);
	}
	else if (ActiveModal == EERModalKind::Inventory)
	{
		FVisorBypassScope Scope(this);
		DrawInventoryModal(GM, W, H, S);
	}
	else
	{
		FVisorBypassScope Scope(this);
		DrawEndingOverlay(GM, W, H, S, ActiveModal == EERModalKind::VictoryOverlay);
	}
	FlushVisorBatch();
}

void AERLayerHUD::DrawCommonCombatHUD(AERLayerGameModeBase* GM, const UERRunSubsystem* RunSub, float W, float H, float S)
{
	const float X = W * 0.5f;
	const float Y = H * 0.5f;
	const float Time = GetWorld()->GetTimeSeconds();
	const APawn* Pawn = PlayerOwner->GetPawn();
	const AERFirstPersonCharacter* Hero = Cast<AERFirstPersonCharacter>(Pawn);

	// 1. 左下角：生命数字 + 血条 + 已获遗物图标（三层完全一致）
	int32 Health = 100;
	int32 MaxHealth = 100;
	int32 Power = 0, Haste = 0, Vitality = 0;
	int32 TotalRelicStacks = 0;
	if (RunSub)
	{
		Health = RunSub->GetHealth();
		MaxHealth = FMath::Max(1, RunSub->GetMaxHealth());
		Power = RunSub->GetPower();
		Haste = RunSub->GetHaste();
		Vitality = RunSub->GetVitality();
		for (const TPair<FName, int32>& Pair : RunSub->GetRelicStacks())
		{
			TotalRelicStacks += FMath::Max(0, Pair.Value);
		}
	}
	else if (Hero && Hero->GetHealthComponent())
	{
		Health = Hero->GetHealthComponent()->GetHealth();
		MaxHealth = FMath::Max(1, Hero->GetHealthComponent()->GetMaxHealth());
	}

	const bool bMono = IsMonochromeHUD();
	const float CS = S * GetChromeScale();
	const float Ratio = FMath::Clamp(float(Health) / float(MaxHealth), 0.f, 1.f);
	const bool bLowHP = (Ratio < 0.35f);
	const float LowPulse = bLowHP ? (0.58f + 0.42f * FMath::Sin(Time * 8.0f)) : 1.f;
	const FLinearColor HPBase = bMono ? HUDWhite : HUDDanger;
	const FLinearColor HPColor = bLowHP ? FLinearColor(HPBase.R, HPBase.G, HPBase.B, LowPulse) : HUDWhite;
	const float BaseX = 58.f * S;
	const float BarY = H - (GetChromeScale() > 1.01f ? 90.f : 64.f) * S;
	const float BarW = 216.f * CS;
	const float BarH = 5.f * CS;

	const FString VigorStr = FString::Printf(TEXT("%d"), Health);
	const FString CapStr = FString::Printf(TEXT("/ %d"), MaxHealth);
	const FVector2D VigorSize = MeasureTextSize(VigorStr, MakeScaledFont(42, CS));
	const FVector2D CapSize = MeasureTextSize(CapStr, MakeScaledFont(15, CS));
	DrawResonantTextAligned(VigorStr, BaseX, BarY - VigorSize.Y - 4.f * CS, 42, CS, HPColor, EERVisorAlign::Left);
	DrawResonantTextAligned(CapStr, BaseX + VigorSize.X + 8.f * CS, BarY - CapSize.Y - 9.f * CS, 15, CS, HUDWhiteDim, EERVisorAlign::Left);

	// 对标 Arc Raiders：半透明深轨 + 极细发丝描边 + 四等分刻度 + 锐利抗锯齿填充条
	{
		FERVisorPainter VP = MakeVisorPainter();
		VP.Rect(FVector2D(BaseX, BarY), FVector2D(BarW, BarH), FLinearColor(0.01f, 0.012f, 0.016f, 0.56f), true);
		if (Ratio > 0.002f)
		{
			const float FillW = BarW * Ratio;
			VP.Rect(FVector2D(BaseX, BarY), FVector2D(FillW, BarH), HPColor, false);
			if (Ratio < 0.995f)
			{
				VP.Rect(FVector2D(BaseX + FillW - 1.5f * CS, BarY - 2.f * CS), FVector2D(2.f * CS, BarH + 4.f * CS), HPColor, false);
			}
		}
		for (int32 Seg = 1; Seg < 4; ++Seg)
		{
			const float TX = BaseX + BarW * (float(Seg) * 0.25f);
			VP.Line(FVector2D(TX, BarY), FVector2D(TX, BarY + BarH), FLinearColor(0.f, 0.f, 0.f, 0.52f), 1.2f * CS, false);
		}
		VP.BoxOutline(FVector2D(BaseX, BarY), FVector2D(BarW, BarH), FLinearColor(0.95f, 0.95f, 0.93f, 0.24f), 1.0f * CS, false);
	}

	float RelicX = BaseX + 7.f * CS;
	const float RelicY = BarY + 19.f * CS;
	auto DrawRelicStat = [&](int32 Kind, int32 Count)
	{
		if (Count <= 0) return;
		const FLinearColor AccentRelic = bMono ? HUDWhiteDim : HUDGold;
		if (Kind == 0) DrawDiamond(RelicX, RelicY, 5.5f * CS, CS, AccentRelic, 1.5f * CS, false);
		else if (Kind == 1) DrawBarsIcon(RelicX, RelicY, 5.5f * CS, CS, AccentRelic, 2.0f * CS);
		else DrawCrossIcon(RelicX, RelicY, 5.5f * CS, CS, HUDWhite, 2.0f * CS);
		DrawResonantText(FString::Printf(TEXT("%d"), Count), RelicX + 11.f * CS, RelicY - 8.f * CS, 14, CS, HUDWhiteDim);
		RelicX += 38.f * CS;
	};
	DrawRelicStat(0, Power);
	DrawRelicStat(1, Haste);
	DrawRelicStat(2, Vitality);
	const int32 ExtraRelics = TotalRelicStacks - (Power + Haste + Vitality);
	if (ExtraRelics > 0)
	{
		DrawDiamond(RelicX, RelicY, 4.5f * CS, CS, HUDWhite, 1.4f * CS, true);
		DrawResonantText(FString::Printf(TEXT("+%d"), ExtraRelics), RelicX + 11.f * CS, RelicY - 8.f * CS, 14, CS, HUDWhiteDim);
	}

	// 1b. 左下角背包键帽徽记 [B] + 占格计数（图形化提示，零长句）及自动拾取 +N 反馈
	if (const UERInventorySubsystem* InvSub = UERInventorySubsystem::Get(this))
	{
		const float KeySz = 20.f * CS;
		const float BadgeX = BaseX + BarW + 18.f * CS;
		const float BadgeY = BarY - KeySz * 0.5f + BarH * 0.5f;
		{
			FERVisorPainter VP = MakeVisorPainter();
			VP.Rect(FVector2D(BadgeX, BadgeY), FVector2D(KeySz, KeySz), FLinearColor(0.01f, 0.012f, 0.016f, 0.46f), false);
			VP.BoxOutline(FVector2D(BadgeX, BadgeY), FVector2D(KeySz, KeySz), HUDWhiteDim, 1.2f * CS, true);
		}
		const FVector2D BSz = MeasureTextSize(TEXT("B"), MakeScaledFont(11, CS));
		DrawResonantTextAligned(TEXT("B"), BadgeX + KeySz * 0.5f, BadgeY + (KeySz - BSz.Y) * 0.5f - 1.f * CS, 11, CS, HUDWhite, EERVisorAlign::Center);
		const int32 UsedSlots = InvSub->GetOccupiedSlotCount();
		if (UsedSlots > 0)
		{
			DrawResonantTextAligned(FString::Printf(TEXT("%d"), UsedSlots),
				BadgeX + KeySz + 7.f * CS, BadgeY + 2.f * CS, 12, CS, HUDWhiteDim, EERVisorAlign::Left);
		}

		// 拾取反馈（纯几何图标 + "+N"）
		const TArray<FERPickupFeedEntry>& Feed = InvSub->GetPickupFeed();
		const ER::Campaign::FERItemCatalog& ItemCat = ER::Campaign::FERItemCatalog::Get();
		float FeedY = BarY - 76.f * CS;
		for (int32 I = Feed.Num() - 1; I >= 0; --I)
		{
			const FERPickupFeedEntry& Entry = Feed[I];
			const float Remain = Entry.Duration - Entry.Age;
			const float Alpha = FMath::Clamp(Remain / 0.55f, 0.f, 1.f) * FMath::Clamp(Entry.Age / 0.10f, 0.f, 1.f);
			if (Alpha <= 0.02f)
			{
				continue;
			}
			const FERItemRow* Row = ItemCat.FindItem(Entry.ItemId);
			FLinearColor Tint = Row ? Row->GetTintColor() : HUDWhite;
			Tint.A *= Alpha;
			const FLinearColor TextCol(HUDWhite.R, HUDWhite.G, HUDWhite.B, Alpha);
			const float Slide = (1.f - FMath::Clamp(Entry.Age / 0.18f, 0.f, 1.f)) * -10.f * CS;
			DrawItemIcon(Row ? Row->IconKind : TEXT("Hex"), BaseX + 9.f * CS + Slide, FeedY, 7.5f * CS, CS, Tint, false);
			DrawResonantTextAligned(FString::Printf(TEXT("+%d"), Entry.TotalDelta),
				BaseX + 24.f * CS + Slide, FeedY - 8.f * CS, 14, CS, TextCol, EERVisorAlign::Left);
			FeedY -= 24.f * CS;
		}
	}

	// 2. 中心准星 + 受击全屏泛红（单色面罩下改用柔和灰白冲击闪光）
	DrawCrosshair(GM, X, Y, S);
	if (GM->GetHurtTime() > 0.f)
	{
		const FLinearColor HurtCol = bMono
			? FLinearColor(0.86f, 0.86f, 0.86f, GM->GetHurtTime() * 0.18f)
			: FLinearColor(0.84f, 0.05f, 0.03f, GM->GetHurtTime() * 0.40f);
		FlushVisorBatch();
		DrawRect(HurtCol, 0.f, 0.f, W, H);
	}

	// 3. 右下角步枪弹匣 / 换弹状态（与左下角血条对称呼应）
	if (Hero)
	{
		bool bReloading = false;
		float ReloadProgress = 0.f;
		int32 Cur = 0;
		int32 Max = 1;
		if (Hero->GetWeaponHUDState(bReloading, ReloadProgress, Cur, Max))
		{
			Max = FMath::Max(1, Max);
			const float RightX = W - 58.f * S;
			const float AmmoBarY = BarY;
			const float AmmoBarW = 168.f * CS;
			const float AmmoBarH = 5.f * CS;
			FERVisorPainter VP = MakeVisorPainter();
			const FLinearColor ReloadCol = bMono ? HUDWhite : HUDGold;
			const FLinearColor ReloadBorder = bMono ? FLinearColor(0.95f, 0.95f, 0.93f, 0.34f) : FLinearColor(0.96f, 0.56f, 0.04f, 0.36f);

			if (bReloading)
			{
				const float Pulse = 1.f + 0.16f * FMath::Sin(Time * 10.f);
				VP.Diamond(FVector2D(RightX - 7.f * CS, AmmoBarY - 18.f * CS), 6.f * CS * Pulse, ReloadCol, 1.5f * CS, true, true);
				VP.Rect(FVector2D(RightX - AmmoBarW, AmmoBarY), FVector2D(AmmoBarW, AmmoBarH), FLinearColor(0.01f, 0.012f, 0.016f, 0.56f), true);
				if (ReloadProgress > 0.002f)
				{
					VP.Rect(FVector2D(RightX - AmmoBarW, AmmoBarY), FVector2D(AmmoBarW * FMath::Clamp(ReloadProgress, 0.f, 1.f), AmmoBarH), ReloadCol, false);
				}
				VP.BoxOutline(FVector2D(RightX - AmmoBarW, AmmoBarY), FVector2D(AmmoBarW, AmmoBarH), ReloadBorder, 1.0f * CS, false);
			}
			else
			{
				const bool bLowAmmo = (Cur <= 6);
				const float LowAmmoPulse = bLowAmmo && bMono ? (0.62f + 0.38f * FMath::Sin(Time * 8.0f)) : 1.f;
				const FLinearColor AmmoCol = bLowAmmo
					? (bMono ? FLinearColor(HUDWhite.R, HUDWhite.G, HUDWhite.B, LowAmmoPulse) : HUDDanger)
					: HUDWhite;
				const float AmmoRatio = FMath::Clamp(float(Cur) / float(Max), 0.f, 1.f);
				const FString CurStr = FString::Printf(TEXT("%d"), Cur);
				const FString MaxStr = FString::Printf(TEXT("/ %d"), Max);
				const FVector2D CurSz = MeasureTextSize(CurStr, MakeScaledFont(42, CS));
				const FVector2D MaxSz = MeasureTextSize(MaxStr, MakeScaledFont(15, CS));
				DrawResonantTextAligned(MaxStr, RightX, AmmoBarY - MaxSz.Y - 9.f * CS, 15, CS, HUDWhiteDim, EERVisorAlign::Right);
				DrawResonantTextAligned(CurStr, RightX - MaxSz.X - 8.f * CS, AmmoBarY - CurSz.Y - 4.f * CS, 42, CS, AmmoCol, EERVisorAlign::Right);

				// 对称弹匣比例条（右对齐向内消耗）
				VP.Rect(FVector2D(RightX - AmmoBarW, AmmoBarY), FVector2D(AmmoBarW, AmmoBarH), FLinearColor(0.01f, 0.012f, 0.016f, 0.56f), true);
				if (AmmoRatio > 0.002f)
				{
					const float FillW = AmmoBarW * AmmoRatio;
					VP.Rect(FVector2D(RightX - FillW, AmmoBarY), FVector2D(FillW, AmmoBarH), AmmoCol, false);
					if (AmmoRatio < 0.995f)
					{
						VP.Rect(FVector2D(RightX - FillW - 0.5f * CS, AmmoBarY - 2.f * CS), FVector2D(2.f * CS, AmmoBarH + 4.f * CS), AmmoCol, false);
					}
				}
				VP.BoxOutline(FVector2D(RightX - AmmoBarW, AmmoBarY), FVector2D(AmmoBarW, AmmoBarH), FLinearColor(0.95f, 0.95f, 0.93f, 0.24f), 1.0f * CS, false);

				if (bLowAmmo)
				{
					const float KeySz = 22.f * CS;
					const float KeyLeft = RightX - KeySz;
					const float KeyTop = AmmoBarY + AmmoBarH + 7.f * CS;
					VP.Rect(FVector2D(KeyLeft, KeyTop), FVector2D(KeySz, KeySz), FLinearColor(0.01f, 0.012f, 0.016f, 0.46f), false);
					VP.BoxOutline(FVector2D(KeyLeft, KeyTop), FVector2D(KeySz, KeySz), ReloadCol, 1.4f * CS, true);
					const FVector2D RSz = MeasureTextSize(TEXT("R"), MakeScaledFont(12, CS));
					DrawResonantTextAligned(TEXT("R"), KeyLeft + KeySz * 0.5f, KeyTop + (KeySz - RSz.Y) * 0.5f - 1.f * CS, 12, CS, ReloadCol, EERVisorAlign::Center);
				}
			}
		}
	}

	// 4. 世界空间：敌人受击后短暂浮现的小号白色流动血条（黑框描边、被障碍物遮挡裁切）+ 藏品物理立方体脉冲标识
	{
		FVisorBypassScope Scope(this);
		ScratchCombatEnemies.Reset();
		GM->GatherCombatEnemies(ScratchCombatEnemies);
		for (AActor* EnemyActor : ScratchCombatEnemies)
		{
			if (IsValid(EnemyActor) && !EnemyActor->IsHidden())
			{
				if (const IERCombatEnemy* Enemy = Cast<IERCombatEnemy>(EnemyActor))
				{
					DrawEnemyHealthBar(GM, EnemyActor, Enemy, W, H, S);
				}
			}
		}

		for (const TObjectPtr<ASanctumRelicDrop>& DropPtr : GM->GetRelicDrops())
		{
			const ASanctumRelicDrop* Drop = DropPtr.Get();
			if (!GM->IsLocalDrop(Drop)) continue;
			const FVector P = Project(Drop->GetActorLocation() + FVector(0.f, 0.f, 68.f));
			if (P.Z <= 0.f || P.X < 28.f * S || P.X > W - 28.f * S || P.Y < 24.f * S || P.Y > H - 24.f * S) continue;
			const float Pulse = 1.f + 0.14f * FMath::Sin(Time * 4.8f);
			DrawDiamond(P.X, P.Y, 9.5f * S * Pulse, S, HUDWhite, 1.8f * S, false);
			DrawDiamond(P.X, P.Y, 4.8f * S, S, HUDObsidian, 1.2f * S, true);
		}

		// 近距可拾取背包物品与 NPC 世界空间微标（通过 O(1) 注册表遍历，零每帧全图 TActorIterator）
		if (UWorld* CurWorld = GetWorld())
		{
			if (const UERWorldRegistrySubsystem* Registry = UERWorldRegistrySubsystem::Get(CurWorld))
			{
				const ER::Campaign::FERItemCatalog& ItemCat = ER::Campaign::FERItemCatalog::Get();
				const FVector PawnLoc = Pawn->GetActorLocation();
				for (const TWeakObjectPtr<AERItemPickup>& PickupPtr : Registry->GetPickups())
				{
					const AERItemPickup* Pickup = PickupPtr.Get();
					if (!IsValid(Pickup) || Pickup->IsHidden())
					{
						continue;
					}
					const float DistSq = FVector::DistSquared(PawnLoc, Pickup->GetActorLocation());
					if (DistSq > FMath::Square(1800.f))
					{
						continue;
					}
					const FVector P = Project(Pickup->GetActorLocation() + FVector(0.f, 0.f, 44.f));
					if (P.Z <= 0.f || P.X < 24.f * S || P.X > W - 24.f * S || P.Y < 20.f * S || P.Y > H - 20.f * S)
					{
						continue;
					}
					const FERItemRow* Row = ItemCat.FindItem(Pickup->GetItemId());
					const FLinearColor Tint = Row ? Row->GetTintColor() : HUDWhite;
					const float Pulse = 1.f + 0.12f * FMath::Sin(Time * 5.2f);
					DrawDiamond(P.X, P.Y, 6.2f * S * Pulse, S, Tint, 1.4f * S, false);
					DrawDiamond(P.X, P.Y, 2.8f * S, S, Tint, 1.0f * S, true);
					if (Pickup->GetCount() > 1)
					{
						DrawResonantTextAligned(FString::Printf(TEXT("%d"), Pickup->GetCount()),
							P.X + 9.f * S, P.Y - 7.f * S, 11, S, HUDWhiteDim, EERVisorAlign::Left);
					}
				}

				// 近距可交互 NPC 头顶几何微标（复用 60ms 节流 LOS 缓存，零每帧重复射线）
				FVector CamLoc = FVector::ZeroVector;
				FRotator CamRot = FRotator::ZeroRotator;
				PlayerOwner->GetPlayerViewPoint(CamLoc, CamRot);
				UERInteractionSubsystem* InterSub = UERInteractionSubsystem::Get(CurWorld);
				for (const TWeakObjectPtr<AERNPCActor>& NPCPtr : Registry->GetNPCs())
				{
					const AERNPCActor* NPC = NPCPtr.Get();
					if (!IsValid(NPC) || NPC->IsHidden() || !NPC->IsInteractable())
					{
						continue;
					}
					const float DistSq = FVector::DistSquared(PawnLoc, NPC->GetActorLocation());
					if (DistSq > FMath::Square(950.f))
					{
						continue;
					}
					if (InterSub)
					{
						if (!InterSub->IsNPCVisibleCached(NPC, CamLoc, Pawn))
						{
							continue;
						}
					}
					else
					{
						FCollisionQueryParams LOSParams(SCENE_QUERY_STAT(ERNPCMarkerLOS), false, Pawn);
						LOSParams.AddIgnoredActor(NPC);
						if (CurWorld->LineTraceTestByChannel(CamLoc, NPC->GetFocalWorldLocation(), ECC_Visibility, LOSParams))
						{
							continue;
						}
					}
					const FVector P = Project(NPC->GetMarkerWorldLocation());
					if (P.Z <= 0.f || P.X < 28.f * S || P.X > W - 28.f * S || P.Y < 24.f * S || P.Y > H - 24.f * S)
					{
						continue;
					}
					const float Pulse = 1.f + 0.10f * FMath::Sin(Time * 3.8f);
					const FLinearColor MarkCol = bMono ? HUDWhite : HUDGold;
					DrawDiamond(P.X, P.Y, 6.5f * S * Pulse, S, MarkCol, 1.5f * S, false);
					DrawShadowRect(P.X - 1.6f * S, P.Y - 1.6f * S, 3.2f * S, 3.2f * S, S, HUDWhite, false);
				}
			}
		}
	}

	// 5. 统一 [ F ] 交互键帽（优先掉落藏品立方体，其次装备库方块，其次 NPC 对话，再层专属交互；走 60ms 统一交互缓存）
	bool bNearRelic = false;
	bool bNearStation = false;
	bool bNearNpc = false;
	if (UERInteractionSubsystem* InterSub = UERInteractionSubsystem::Get(this))
	{
		const FERInteractableSnapshot& Snap = InterSub->QueryInteractables(*GM, Pawn, false);
		bNearRelic = Snap.NearestRelicDrop.IsValid();
		bNearStation = Snap.NearestWeaponStation.IsValid();
		bNearNpc = Snap.NearestNPC.IsValid();
	}
	else
	{
		bNearRelic = GM->NearRelicDrop(Pawn);
		bNearStation = !bNearRelic && GM->NearWeaponStation(Pawn);
		bNearNpc = !bNearRelic && !bNearStation && GM->NearNPC(Pawn);
	}
	if (bNearRelic)
	{
		float SymX = 0.f;
		const float IconCenterY = GetInteractPromptY(H, S);
		DrawKeycapPrompt(X, IconCenterY, CS, TEXT("F"), SymX);
		DrawDiamond(SymX, IconCenterY, 9.5f * CS, CS, HUDWhite, 1.8f * CS, false);
		DrawDiamond(SymX, IconCenterY, 4.6f * CS, CS, HUDObsidian, 1.2f * CS, true);
	}
	else if (bNearStation)
	{
		float SymX = 0.f;
		const float IconCenterY = GetInteractPromptY(H, S);
		DrawKeycapPrompt(X, IconCenterY, CS, TEXT("F"), SymX);
		const FLinearColor StationCol = bMono ? HUDWhite : HUDGold;
		// 枪形几何图元：横杆枪身 + 下折握把，与藏品菱形标记区分
		DrawShadowLine(SymX - 10.f * CS, IconCenterY - 3.f * CS, SymX + 11.f * CS, IconCenterY - 3.f * CS, CS, StationCol, 2.2f * CS);
		DrawShadowLine(SymX - 4.f * CS, IconCenterY - 3.f * CS, SymX - 7.f * CS, IconCenterY + 8.f * CS, CS, StationCol, 2.2f * CS);
		DrawShadowRect(SymX + 6.f * CS, IconCenterY - 6.5f * CS, 3.5f * CS, 3.5f * CS, CS, StationCol);
	}
	else if (bNearNpc)
	{
		float SymX = 0.f;
		const float IconCenterY = GetInteractPromptY(H, S);
		DrawKeycapPrompt(X, IconCenterY, CS, TEXT("F"), SymX);
		const FLinearColor TalkCol = bMono ? HUDWhite : HUDGold;
		// 极简对话气泡几何图元（矩形框 + 小尖角，无文字说明）
		const float BW = 18.f * CS;
		const float BH = 12.f * CS;
		const float BL = SymX - BW * 0.5f;
		const float BT = IconCenterY - BH * 0.5f - 2.f * CS;
		DrawBoxOutline(BL, BT, BW, BH, CS, TalkCol, 1.7f * CS, true);
		DrawShadowLine(BL + 4.f * CS, BT + BH, BL + 2.f * CS, BT + BH + 5.f * CS, CS, TalkCol, 1.7f * CS, true);
		DrawShadowLine(BL + 9.f * CS, BT + BH, BL + 2.f * CS, BT + BH + 5.f * CS, CS, TalkCol, 1.7f * CS, true);
		DrawShadowRect(SymX - 4.5f * CS, IconCenterY - 2.8f * CS, 2.2f * CS, 2.2f * CS, CS, TalkCol, false);
		DrawShadowRect(SymX + 2.3f * CS, IconCenterY - 2.8f * CS, 2.2f * CS, 2.2f * CS, CS, TalkCol, false);
	}
	else
	{
		DrawLayerInteractPrompt(GM, W, H, S);
	}
}

void AERLayerHUD::DrawRewardModal(AERLayerGameModeBase* GM, float W, float H, float S)
{
	const float X = W * 0.5f;
	const float Y = H * 0.5f;
	DrawVisorRect(FLinearColor(HUDPureInk.R, HUDPureInk.G, HUDPureInk.B, 0.88f), 0.f, 0.f, W, H);
	DrawResonantText(TEXT("选择遗物"), X, Y - 132.f * S, 32, S, HUDWhite, true);

	const auto& Catalog = ER::Campaign::FERRelicCatalog::Get();
	const TArray<int32>& Options = GM->GetActiveRewardOptions();
	for (int32 K = 0; K < 3; ++K)
	{
		const int32 OptIdx = Options.IsValidIndex(K) ? Options[K] : (K + 1);
		const FSanctumRelicRow& Relic = Catalog.GetRelic(OptIdx);
		const FERRewardCardRect Card = UERRewardSubsystem::GetRewardCardRect(K, W, H);
		const float U = Card.CenterX;
		const float CardL = Card.Left, CardT = Card.Top, CardW = Card.Width, CardH = Card.Height;
		const bool bHover = (K == GM->GetHoveredReward());
		const FLinearColor Fill = bHover ? HUDWhite : HUDObsidian;
		const FLinearColor Ink = bHover ? HUDPureInk : HUDWhite;
		const FLinearColor SubInk = bHover ? FLinearColor(0.14f, 0.14f, 0.16f, 0.88f) : HUDWhiteDim;
		const bool bWhiteIcon = (Relic.IconKind == TEXT("Cross"));
		const FLinearColor SymCol = bHover ? HUDPureInk : (bWhiteIcon ? HUDWhite : HUDGold);

		DrawVisorRect(Fill, CardL, CardT, CardW, CardH);
		DrawBoxOutline(CardL, CardT, CardW, CardH, S, bHover ? HUDWhite : HUDWhiteGhost, 1.2f * S, false);
		DrawVisorRect(HUDGold, CardL, CardT, CardW, (bHover ? 4.f : 2.f) * S);

		DrawResonantText(FString::FromInt(K == 9 ? 0 : K + 1), CardL + 14.f * S, CardT + 12.f * S, 13, S, SubInk, false, false);

		const float SymY = CardT + 40.f * S;
		if (Relic.IconKind == TEXT("Diamond"))
		{
			DrawDiamond(U, SymY, 13.f * S, S, SymCol, 1.8f * S, false, false);
			DrawDiamond(U, SymY, 6.5f * S, S, SymCol, 1.2f * S, true, false);
		}
		else if (Relic.IconKind == TEXT("Bars"))
		{
			DrawBarsIcon(U, SymY, 11.f * S, S, SymCol, 3.0f * S, false);
		}
		else
		{
			DrawCrossIcon(U, SymY, 12.f * S, S, SymCol, 3.2f * S, false);
		}

		DrawResonantText(Relic.DisplayName, U, CardT + 72.f * S, 24, S, Ink, true, !bHover);
		DrawResonantText(Relic.ShortEffect, U, CardT + 114.f * S, 16, S, SubInk, true, false);
	}
}

void AERLayerHUD::DrawWeaponStationModal(AERLayerGameModeBase* GM, float W, float H, float S)
{
	const float X = W * 0.5f;
	DrawVisorRect(FLinearColor(HUDPureInk.R, HUDPureInk.G, HUDPureInk.B, 0.88f), 0.f, 0.f, W, H);

	const UERWeaponSubsystem* WeaponSub = UERWeaponSubsystem::Get(this);
	if (!WeaponSub)
	{
		return;
	}
	WeaponSub->GetUnlockedWeaponIds(ScratchUnlockedWeapons);
	const int32 Total = ScratchUnlockedWeapons.Num();
	if (Total <= 0)
	{
		return;
	}
	const FERWeaponCardRect FirstCard = UERWeaponSubsystem::GetWeaponCardRect(0, Total, W, H);
	DrawResonantText(TEXT("武器库"), X, FirstCard.Top - 52.f * S, 32, S, HUDWhite, true);

	const ER::Campaign::FERWeaponCatalog& Catalog = ER::Campaign::FERWeaponCatalog::Get();
	const FName EquippedId = WeaponSub->GetEquippedWeaponId();
	for (int32 K = 0; K < Total; ++K)
	{
		const FName WeaponId = ScratchUnlockedWeapons[K];
		const FERWeaponRow* Row = Catalog.FindWeapon(WeaponId);
		if (!Row)
		{
			continue;
		}
		const FERWeaponCardRect Card = UERWeaponSubsystem::GetWeaponCardRect(K, Total, W, H);
		const float U = Card.CenterX;
		const float CardL = Card.Left, CardT = Card.Top, CardW = Card.Width, CardH = Card.Height;
		const bool bHover = (K == GM->GetHoveredWeaponSlot());
		const bool bEquipped = (WeaponId == EquippedId);
		const FLinearColor Fill = bHover ? HUDWhite : HUDObsidian;
		const FLinearColor Ink = bHover ? HUDPureInk : HUDWhite;
		const FLinearColor SubInk = bHover ? FLinearColor(0.14f, 0.14f, 0.16f, 0.88f) : HUDWhiteDim;
		const FLinearColor SymCol = bHover ? HUDPureInk : (bEquipped && !IsMonochromeHUD() ? HUDGold : HUDWhite);

		DrawVisorRect(Fill, CardL, CardT, CardW, CardH);
		DrawBoxOutline(CardL, CardT, CardW, CardH, S, bHover ? HUDWhite : HUDWhiteGhost, 1.2f * S, false);
		DrawVisorRect(HUDGold, CardL, CardT, CardW, (bHover || bEquipped ? 4.f : 2.f) * S);

		DrawResonantText(FString::Printf(TEXT("%d"), K == 9 ? 0 : K + 1), CardL + 14.f * S, CardT + 12.f * S, 13, S, SubInk, false, false);
		if (bEquipped)
		{
			DrawDiamond(CardL + CardW - 18.f * S, CardT + 18.f * S, 6.f * S, S, HUDGold, 1.5f * S, true, false);
		}

		const float SymY = CardT + 42.f * S;
		switch (Row->Kind)
		{
		case EERWeaponKind::Pistol:
			DrawDiamond(U, SymY, 10.f * S, S, SymCol, 1.8f * S, false, false);
			DrawDiamond(U, SymY, 4.5f * S, S, SymCol, 1.2f * S, true, false);
			break;
		case EERWeaponKind::LongGun:
			DrawGateIcon(U, SymY, 11.f * S, S, SymCol, true, false);
			break;
		case EERWeaponKind::Rifle:
		default:
			DrawBarsIcon(U, SymY, 11.f * S, S, SymCol, 3.0f * S, false);
			break;
		}

		DrawResonantText(Row->DisplayName, U, CardT + 74.f * S, 24, S, bEquipped && !bHover && !IsMonochromeHUD() ? HUDGold : Ink, true, !bHover);
		const FString KindText = Row->Kind == EERWeaponKind::Pistol ? TEXT("手枪")
			: (Row->Kind == EERWeaponKind::LongGun ? TEXT("长枪") : TEXT("步枪"));
		DrawResonantText(Row->Origin.IsEmpty() ? KindText : (KindText + TEXT(" · ") + Row->Origin),
			U, CardT + 102.f * S, 13, S, SubInk, true, false);
		DrawResonantText(Row->ShortDesc, U, CardT + 118.f * S, 15, S, Ink, true, false);
		DrawResonantText(FString::Printf(TEXT("伤 %.0f×%d · 匣 %d · %.2fs"),
				Row->Damage, FMath::Max(1, Row->PelletCount), FMath::Max(1, Row->MagazineSize), Row->RefireRate),
			U, CardT + 138.f * S, 13, S, SubInk, true, false);
	}
}

void AERLayerHUD::DrawInventoryModal(AERLayerGameModeBase* GM, float W, float H, float S)
{
	const UERInventorySubsystem* InvSub = UERInventorySubsystem::Get(this);
	if (!InvSub)
	{
		return;
	}

	const bool bMono = IsMonochromeHUD();
	const FLinearColor Accent = bMono ? HUDWhite : HUDGold;
	const ER::Campaign::FERItemCatalog& ItemCat = ER::Campaign::FERItemCatalog::Get();

	DrawVisorRect(FLinearColor(HUDPureInk.R, HUDPureInk.G, HUDPureInk.B, 0.72f), 0.f, 0.f, W, H);

	const FERInventoryRect Panel = UERInventorySubsystem::GetPanelRect(W, H);
	DrawVisorRect(FLinearColor(HUDObsidian.R, HUDObsidian.G, HUDObsidian.B, 0.94f), Panel.Left, Panel.Top, Panel.Width, Panel.Height);
	DrawBoxOutline(Panel.Left, Panel.Top, Panel.Width, Panel.Height, S, HUDWhiteGhost, 1.4f * S, false);
	DrawVisorRect(Accent, Panel.Left, Panel.Top, Panel.Width, 2.5f * S);

	// 标题栏：[2x2 图标] [B] 背包    used / 50          [整理] [×]
	const float HeaderCY = Panel.Top + 27.f * S;
	const float PadX = 24.f * S;
	DrawGridIcon(Panel.Left + PadX + 9.f * S, HeaderCY, 8.f * S, S, Accent, false);
	DrawResonantTextAligned(TEXT("背包"), Panel.Left + PadX + 28.f * S, HeaderCY - 12.f * S, 20, S, HUDWhite, EERVisorAlign::Left, false);

	const int32 UsedSlots = InvSub->GetOccupiedSlotCount();
	DrawResonantTextAligned(FString::Printf(TEXT("%d / %d"), UsedSlots, UERInventorySubsystem::SlotCount),
		Panel.Left + PadX + 86.f * S, HeaderCY - 8.f * S, 13, S, HUDWhiteDim, EERVisorAlign::Left, false);

	// 整理按钮（纯阶梯条图标）
	const FERInventoryRect SortRect = UERInventorySubsystem::GetSortButtonRect(W, H);
	const bool bSortHover = InvSub->IsSortHovered();
	DrawVisorRect(bSortHover ? HUDWhite : FLinearColor(0.05f, 0.055f, 0.068f, 0.92f), SortRect.Left, SortRect.Top, SortRect.Width, SortRect.Height);
	DrawBoxOutline(SortRect.Left, SortRect.Top, SortRect.Width, SortRect.Height, S, bSortHover ? HUDWhite : HUDWhiteGhost, 1.1f * S, false);
	DrawBarsIcon(SortRect.CenterX(), SortRect.CenterY(), 6.5f * S, S, bSortHover ? HUDPureInk : HUDWhite, 2.0f * S, false);

	// 关闭按钮（× 图标）
	const FERInventoryRect CloseRect = UERInventorySubsystem::GetCloseButtonRect(W, H);
	const bool bCloseHover = InvSub->IsCloseHovered();
	DrawVisorRect(bCloseHover ? HUDWhite : FLinearColor(0.05f, 0.055f, 0.068f, 0.92f), CloseRect.Left, CloseRect.Top, CloseRect.Width, CloseRect.Height);
	DrawBoxOutline(CloseRect.Left, CloseRect.Top, CloseRect.Width, CloseRect.Height, S, bCloseHover ? HUDWhite : HUDWhiteGhost, 1.1f * S, false);
	const float XR = 5.5f * S;
	DrawShadowLine(CloseRect.CenterX() - XR, CloseRect.CenterY() - XR, CloseRect.CenterX() + XR, CloseRect.CenterY() + XR, S, bCloseHover ? HUDPureInk : HUDWhite, 1.8f * S, false);
	DrawShadowLine(CloseRect.CenterX() - XR, CloseRect.CenterY() + XR, CloseRect.CenterX() + XR, CloseRect.CenterY() - XR, S, bCloseHover ? HUDPureInk : HUDWhite, 1.8f * S, false);

	// 50 格（10 × 5）固定网格：预先由 0/1/10 号格推出网格步长，避免循环内 50 次重复 ComputeMetrics
	const FERInventoryRect Slot0 = UERInventorySubsystem::GetSlotRect(0, W, H);
	const FERInventoryRect Slot1 = UERInventorySubsystem::GetSlotRect(1, W, H);
	const FERInventoryRect SlotRow1 = UERInventorySubsystem::GetSlotRect(UERInventorySubsystem::Columns, W, H);
	const float StepX = Slot1.Left - Slot0.Left;
	const float StepY = SlotRow1.Top - Slot0.Top;
	const TArray<FERInventorySlot>& Slots = InvSub->GetSlots();
	const int32 Hovered = InvSub->GetHoveredSlot();
	for (int32 I = 0; I < UERInventorySubsystem::SlotCount; ++I)
	{
		FERInventoryRect Cell;
		Cell.Left = Slot0.Left + float(I % UERInventorySubsystem::Columns) * StepX;
		Cell.Top = Slot0.Top + float(I / UERInventorySubsystem::Columns) * StepY;
		Cell.Width = Slot0.Width;
		Cell.Height = Slot0.Height;
		const bool bHover = (I == Hovered);
		const bool bTopRow = (I < UERInventorySubsystem::Columns);
		const FLinearColor CellBg = bHover
			? FLinearColor(0.14f, 0.15f, 0.18f, 0.96f)
			: (bTopRow ? FLinearColor(0.036f, 0.040f, 0.050f, 0.94f) : FLinearColor(0.022f, 0.025f, 0.032f, 0.92f));
		const FLinearColor CellBorder = bHover ? Accent : (bTopRow ? FLinearColor(0.92f, 0.92f, 0.90f, 0.36f) : HUDWhiteGhost);

		DrawVisorRect(CellBg, Cell.Left, Cell.Top, Cell.Width, Cell.Height);
		DrawBoxOutline(Cell.Left, Cell.Top, Cell.Width, Cell.Height, S, CellBorder, (bHover ? 1.7f : 1.0f) * S, false);
		if (bTopRow)
		{
			DrawVisorRect(bHover ? Accent : HUDWhiteGhost, Cell.Left, Cell.Top, Cell.Width, 2.f * S);
			DrawResonantTextAligned(FString::Printf(TEXT("%d"), I == 9 ? 0 : I + 1),
				Cell.Left + 5.f * S, Cell.Top + 4.f * S, 10, S, HUDWhiteGhost, EERVisorAlign::Left, false);
		}

		if (!Slots.IsValidIndex(I) || Slots[I].IsEmpty())
		{
			continue;
		}
		const FERInventorySlot& Slot = Slots[I];
		const FERItemRow* Row = ItemCat.FindItem(Slot.ItemId);
		const FLinearColor Tint = Row ? Row->GetTintColor() : HUDWhite;
		const int32 MaxStack = InvSub->GetMaxStackForItem(Slot.ItemId);
		const bool bFullStack = (Slot.Count >= MaxStack);

		DrawItemIcon(Row ? Row->IconKind : TEXT("Hex"), Cell.CenterX(), Cell.CenterY() - 2.f * S, Cell.Width * 0.23f, S, Tint, false);
		DrawResonantTextAligned(FString::Printf(TEXT("%d"), Slot.Count),
			Cell.Left + Cell.Width - 6.f * S, Cell.Top + Cell.Height - 17.f * S,
			12, S, bFullStack ? Accent : HUDWhite, EERVisorAlign::Right, true);
	}

	// 底部信息条：左侧展示悬停格物品信息，右侧展示精炼键帽图例
	const float FooterY = Panel.Top + Panel.Height - 58.f * S;
	const float FooterCY = FooterY + 20.f * S;
	DrawVisorRect(FLinearColor(HUDWhiteGhost.R, HUDWhiteGhost.G, HUDWhiteGhost.B, 0.14f), Panel.Left + PadX, FooterY - 8.f * S, Panel.Width - PadX * 2.f, 1.f * S);

	if (Slots.IsValidIndex(Hovered) && !Slots[Hovered].IsEmpty())
	{
		const FERInventorySlot& Slot = Slots[Hovered];
		const FERItemRow* Row = ItemCat.FindItem(Slot.ItemId);
		const FLinearColor Tint = Row ? Row->GetTintColor() : HUDWhite;
		const int32 MaxStack = InvSub->GetMaxStackForItem(Slot.ItemId);
		DrawItemIcon(Row ? Row->IconKind : TEXT("Hex"), Panel.Left + PadX + 12.f * S, FooterCY, 9.f * S, S, Tint, false);
		const FString NameText = Row ? Row->DisplayName : Slot.ItemId.ToString();
		DrawResonantTextAligned(NameText, Panel.Left + PadX + 30.f * S, FooterCY - 10.f * S, 16, S, HUDWhite, EERVisorAlign::Left, false);
		if (Row && !Row->ShortTag.IsEmpty())
		{
			const float NameW = MeasureTextSize(NameText, MakeScaledFont(16, S)).X;
			DrawResonantTextAligned(Row->ShortTag, Panel.Left + PadX + 38.f * S + NameW, FooterCY - 8.f * S, 12, S, HUDWhiteDim, EERVisorAlign::Left, false);
		}
		DrawResonantTextAligned(FString::Printf(TEXT("%d / %d"), Slot.Count, MaxStack),
			Panel.Left + PadX + 30.f * S, FooterCY + 10.f * S, 12, S, Slot.Count >= MaxStack ? Accent : HUDWhiteDim, EERVisorAlign::Left, false);
	}

	auto DrawMiniKeyHint = [&](float RightEdgeX, const TCHAR* KeyCap, const TCHAR* Label) -> float
	{
		const FVector2D LSz = MeasureTextSize(Label, MakeScaledFont(12, S));
		const float LabelX = RightEdgeX - LSz.X;
		const float CapW = 20.f * S;
		const float CapX = LabelX - CapW - 6.f * S;
		const float CapY = FooterCY - 10.f * S;
		DrawVisorRect(FLinearColor(0.05f, 0.055f, 0.068f, 0.90f), CapX, CapY, CapW, CapW);
		DrawBoxOutline(CapX, CapY, CapW, CapW, S, HUDWhiteGhost, 1.0f * S, false);
		DrawResonantTextAligned(KeyCap, CapX + CapW * 0.5f, CapY + 2.f * S, 11, S, HUDWhite, EERVisorAlign::Center, false);
		DrawResonantTextAligned(Label, LabelX, FooterCY - 8.f * S, 12, S, HUDWhiteDim, EERVisorAlign::Left, false);
		return CapX - 18.f * S;
	};
	float HintX = Panel.Left + Panel.Width - PadX;
	HintX = DrawMiniKeyHint(HintX, TEXT("B"), TEXT("关"));
	HintX = DrawMiniKeyHint(HintX, TEXT("R"), TEXT("菜单"));
	DrawMiniKeyHint(HintX, TEXT("L"), TEXT("移"));

	// 右键上下文菜单（任意物品：拆分/丢弃；铀电池等可使用物品额外显示「使用」）
	if (InvSub->IsContextMenuOpen())
	{
		const int32 MenuSlot = InvSub->GetContextMenuSlot();
		TArray<EERInventoryMenuAction> Actions;
		InvSub->GetContextMenuActions(MenuSlot, Actions);
		if (!Actions.IsEmpty())
		{
			const FERInventoryRect Menu = InvSub->GetContextMenuRect(W, H);
			DrawVisorRect(FLinearColor(0.015f, 0.018f, 0.024f, 0.98f), Menu.Left, Menu.Top, Menu.Width, Menu.Height);
			DrawBoxOutline(Menu.Left, Menu.Top, Menu.Width, Menu.Height, S, Accent, 1.3f * S, false);

			const FName MenuItemId = Slots.IsValidIndex(MenuSlot) ? Slots[MenuSlot].ItemId : NAME_None;
			const bool bCanUse = InvSub->CanUseItem(MenuItemId);
			const int32 HoverOpt = InvSub->GetContextMenuHovered();

			for (int32 K = 0; K < Actions.Num(); ++K)
			{
				const FERInventoryRect OptRect = InvSub->GetContextMenuOptionRect(K, W, H);
				const EERInventoryMenuAction Act = Actions[K];
				const bool bEnabled = (Act != EERInventoryMenuAction::Use) || bCanUse;
				const bool bHover = bEnabled && (K == HoverOpt);
				const TCHAR* Label = Act == EERInventoryMenuAction::Use ? TEXT("使用")
					: (Act == EERInventoryMenuAction::Split ? TEXT("拆分") : TEXT("丢弃"));
				const FLinearColor OptBg = bHover
					? (Act == EERInventoryMenuAction::Use ? Accent : HUDWhite)
					: FLinearColor(0.04f, 0.045f, 0.056f, 0.72f);
				const FLinearColor OptInk = bHover
					? HUDPureInk
					: (bEnabled ? (Act == EERInventoryMenuAction::Use ? Accent : HUDWhite) : HUDWhiteGhost);
				DrawVisorRect(OptBg, OptRect.Left, OptRect.Top, OptRect.Width, OptRect.Height);
				const FVector2D LSz = MeasureTextSize(Label, MakeScaledFont(14, S));
				DrawResonantTextAligned(Label, OptRect.CenterX(), OptRect.Top + (OptRect.Height - LSz.Y) * 0.5f - 1.f * S,
					14, S, OptInk, EERVisorAlign::Center, false);
			}
		}
	}

	// 光标手持堆叠（拖拽/拆分时跟随鼠标）
	const FERInventorySlot& Cursor = InvSub->GetCursorStack();
	if (!Cursor.IsEmpty() && PlayerOwner)
	{
		float MX = 0.f, MY = 0.f;
		if (PlayerOwner->GetMousePosition(MX, MY))
		{
			const FERItemRow* Row = ItemCat.FindItem(Cursor.ItemId);
			const FLinearColor Tint = Row ? Row->GetTintColor() : HUDWhite;
			DrawItemIcon(Row ? Row->IconKind : TEXT("Hex"), MX, MY, 15.f * S, S, Tint, true);
			DrawResonantTextAligned(FString::Printf(TEXT("%d"), Cursor.Count),
				MX + 16.f * S, MY + 4.f * S, 12, S,
				Cursor.Count >= InvSub->GetMaxStackForItem(Cursor.ItemId) ? Accent : HUDWhite,
				EERVisorAlign::Left, true);
		}
	}
}

void AERLayerHUD::DrawDialogueModal(AERLayerGameModeBase* GM, float W, float H, float S)
{
	const UERDialogueSubsystem* DialogueSub = UERDialogueSubsystem::Get(this);
	if (!DialogueSub || !DialogueSub->IsDialogueOpen())
	{
		return;
	}

	const bool bMono = IsMonochromeHUD();
	const FLinearColor Accent = bMono ? HUDWhite : HUDGold;
	const FERDialogueRect Panel = UERDialogueSubsystem::GetPanelRect(W, H);
	const FERDialogueNodeRow& Node = DialogueSub->GetActiveNode();
	const TArray<FERDialogueOption>& Options = DialogueSub->GetActiveOptions();
	const int32 Hovered = DialogueSub->GetHoveredOption();

	// 保持画面中央完全通透，便于注视正在看向玩家的 NPC，仅在底部绘制对话框。
	DrawVisorRect(FLinearColor(HUDPureInk.R, HUDPureInk.G, HUDPureInk.B, 0.88f), Panel.Left, Panel.Top, Panel.Width, Panel.Height);
	DrawBoxOutline(Panel.Left, Panel.Top, Panel.Width, Panel.Height, S, HUDWhiteGhost, 1.3f * S, false);
	DrawVisorRect(Accent, Panel.Left, Panel.Top, Panel.Width, 2.5f * S);

	// 四角微刻度角标
	const float Brk = 10.f * S;
	const float BrkT = 1.6f * S;
	for (float SX : {0.f, 1.f})
	{
		for (float SY : {0.f, 1.f})
		{
			const float PX = Panel.Left + SX * Panel.Width;
			const float PY = Panel.Top + SY * Panel.Height;
			const float DX = (SX < 0.5f) ? Brk : -Brk;
			const float DY = (SY < 0.5f) ? Brk : -Brk;
			DrawShadowLine(PX, PY, PX + DX, PY, S, Accent, BrkT, false);
			DrawShadowLine(PX, PY, PX, PY + DY, S, Accent, BrkT, false);
		}
	}

	const float PadX = 28.f * S;
	const float HeaderY = Panel.Top + 22.f * S;
	const FString Speaker = !Node.SpeakerName.IsEmpty()
		? Node.SpeakerName
		: (DialogueSub->GetActiveNPC() ? DialogueSub->GetActiveNPC()->GetDisplayName() : FString());

	DrawDiamond(Panel.Left + PadX + 5.f * S, HeaderY + 8.f * S, 4.8f * S, S, Accent, 1.2f * S, true, false);
	DrawResonantTextAligned(Speaker, Panel.Left + PadX + 18.f * S, HeaderY - 2.f * S, 16, S, Accent, EERVisorAlign::Left, false);

	const float DivY = Panel.Top + 48.f * S;
	DrawVisorRect(FLinearColor(HUDWhiteGhost.R, HUDWhiteGhost.G, HUDWhiteGhost.B, 0.22f), Panel.Left + PadX, DivY, Panel.Width - PadX * 2.f, 1.f * S);

	// 自动按字符宽度换行，兼容中文长句；结果按节点/正文/宽度缓存，避免每帧 O(N^2) 测量与字符串堆分配。
	const float BodyTopY = DivY + 16.f * S;
	const float BodyMaxW = Panel.Width - PadX * 2.f;
	if (CachedDialogueNodeId != Node.NodeId
		|| CachedDialogueText != Node.LineText
		|| !FMath::IsNearlyEqual(CachedDialogueWrapW, BodyMaxW, 0.5f)
		|| !FMath::IsNearlyEqual(CachedDialogueFontS, S, 0.002f))
	{
		CachedDialogueNodeId = Node.NodeId;
		CachedDialogueText = Node.LineText;
		CachedDialogueWrapW = BodyMaxW;
		CachedDialogueFontS = S;
		CachedDialogueLines.Reset();

		const FSlateFontInfo BodyFont = MakeScaledFont(22.f, S);
		FString CurrentLine;
		for (int32 I = 0; I < Node.LineText.Len(); ++I)
		{
			const TCHAR Ch = Node.LineText[I];
			if (Ch == TEXT('\r'))
			{
				continue;
			}
			if (Ch == TEXT('\n'))
			{
				CachedDialogueLines.Add(CurrentLine);
				CurrentLine.Reset();
				continue;
			}
			const FString Candidate = CurrentLine + FString::Chr(Ch);
			if (!CurrentLine.IsEmpty() && MeasureTextSize(Candidate, BodyFont).X > BodyMaxW)
			{
				CachedDialogueLines.Add(CurrentLine);
				CurrentLine = FString::Chr(Ch);
			}
			else
			{
				CurrentLine = Candidate;
			}
		}
		if (!CurrentLine.IsEmpty())
		{
			CachedDialogueLines.Add(CurrentLine);
		}
	}
	const float LineStepY = 28.f * S;
	const int32 MaxLines = FMath::Min(CachedDialogueLines.Num(), 3);
	for (int32 L = 0; L < MaxLines; ++L)
	{
		DrawResonantTextAligned(CachedDialogueLines[L], Panel.Left + PadX, BodyTopY + float(L) * LineStepY, 22.f, S, HUDWhite, EERVisorAlign::Left, false);
	}

	// 选项按钮（鼠标点击或数字键 1..N）
	for (int32 K = 0; K < Options.Num(); ++K)
	{
		const FERDialogueRect Opt = UERDialogueSubsystem::GetOptionRect(K, Options.Num(), W, H);
		const bool bHover = (K == Hovered);
		const FLinearColor Fill = bHover ? HUDWhite : FLinearColor(0.032f, 0.036f, 0.044f, 0.94f);
		const FLinearColor Ink = bHover ? HUDPureInk : HUDWhite;
		const FLinearColor BorderCol = bHover ? Accent : HUDWhiteGhost;
		const FLinearColor KeyInk = bHover ? HUDPureInk : Accent;

		DrawVisorRect(Fill, Opt.Left, Opt.Top, Opt.Width, Opt.Height);
		DrawBoxOutline(Opt.Left, Opt.Top, Opt.Width, Opt.Height, S, BorderCol, (bHover ? 1.8f : 1.1f) * S, false);

		// 左侧数字键帽
		const float CapSz = 22.f * S;
		const float CapL = Opt.Left + 11.f * S;
		const float CapT = Opt.Top + (Opt.Height - CapSz) * 0.5f;
		DrawBoxOutline(CapL, CapT, CapSz, CapSz, S, bHover ? HUDPureInk : HUDWhiteGhost, 1.0f * S, false);
		const FString NumStr = FString::FromInt(K + 1);
		const FVector2D NumSz = MeasureTextSize(NumStr, MakeScaledFont(12.f, S));
		DrawResonantTextAligned(NumStr, CapL + CapSz * 0.5f, CapT + (CapSz - NumSz.Y) * 0.5f - 1.f * S,
			12.f, S, KeyInk, EERVisorAlign::Center, false);

		const FVector2D LabelSz = MeasureTextSize(Options[K].Label, MakeScaledFont(17.f, S));
		const float LabelCenterX = Opt.Left + 34.f * S + (Opt.Width - 40.f * S) * 0.5f;
		DrawResonantTextAligned(Options[K].Label, LabelCenterX, Opt.Top + (Opt.Height - LabelSz.Y) * 0.5f - 1.f * S,
			17.f, S, Ink, EERVisorAlign::Center, false);
	}
}

void AERLayerHUD::DrawEndingOverlay(AERLayerGameModeBase* GM, float W, float H, float S, bool bWon)
{
	const float X = W * 0.5f;
	const float Y = H * 0.5f;
	DrawVisorRect(FLinearColor(HUDPureInk.R, HUDPureInk.G, HUDPureInk.B, 0.88f), 0.f, 0.f, W, H);
	DrawResonantText(bWon ? GetVictoryTitle(GM) : TEXT("回响消散"), X, Y - 118.f * S, 84, S, HUDWhite, true);
	DrawLayerEndingExtra(GM, W, H, S);
	DrawResonantText(bWon ? GetVictorySubtitle(GM) : TEXT("R  重试          N  新层          H  大厅"),
		X, Y + 86.f * S, 19, S, HUDWhiteDim, true);
}
