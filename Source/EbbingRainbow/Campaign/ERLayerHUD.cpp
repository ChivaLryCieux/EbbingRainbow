#include "Campaign/ERLayerHUD.h"
#include "Campaign/ERCombatInterfaces.h"
#include "Campaign/ERFirstPersonCharacter.h"
#include "Campaign/ERHealthComponent.h"
#include "Campaign/ERLayerGameModeBase.h"
#include "Campaign/ERRelicCatalog.h"
#include "Campaign/ERRelicDrop.h"
#include "Campaign/ERRewardSubsystem.h"
#include "Campaign/ERRunSubsystem.h"
#include "Campaign/ERWeaponCatalog.h"
#include "Campaign/ERWeaponSubsystem.h"
#include "CanvasItem.h"
#include "Core/ERCollisionChannels.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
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

	// 世界空间遮挡采样：每条竖列从相机向该列对应的世界点做 BattleLOS 射线，被墙体/掩体挡住则不绘制
	const float HFov = PlayerOwner->PlayerCameraManager ? PlayerOwner->PlayerCameraManager->GetFOVAngle() : 90.f;
	const float WorldPerPx = 2.f * Depth * FMath::Tan(FMath::DegreesToRadians(HFov * 0.5f)) / FMath::Max(1.f, W);
	constexpr int32 SampleCols = 10;
	uint32 VisMask = 0;
	FCollisionQueryParams LOSParams(SCENE_QUERY_STAT(EnemyHealthBarLOS), true, EnemyActor);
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
	if (VisMask == 0)
	{
		return;
	}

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
	if (!Typeface)
	{
		Typeface = LoadObject<UFont>(nullptr, TEXT("/Game/UI/Fonts/F_ERUI_Composite.F_ERUI_Composite"));
	}

	const float W = Canvas->SizeX;
	const float H = Canvas->SizeY;
	const float S = FMath::Min(W / 1520.f, H / 870.f);
	const UERRunSubsystem* RunSub = UERRunSubsystem::Get(World);

	// 面罩曲面映射：屏幕 chrome 走曲面，世界空间标记在各自作用域里 bypass
	Visor.Setup(W, H, S, GetVisorStrength());
	bVisorBypass = false;

	const bool bWon = GM->IsLayerWon();
	const bool bReward = GM->IsRewardOpen();
	const bool bStation = GM->IsWeaponStationOpen();
	const bool bDead = GM->IsPlayerDead();
	const bool bPlaying = !bWon && !bDead && !bReward && !bStation;

	if (bPlaying && !GM->IsMapOpen())
	{
		DrawLayerPlayingHUD(GM, W, H, S);
		DrawCommonCombatHUD(GM, RunSub, W, H, S);
	}
	else if (bPlaying)
	{
		DrawLayerMapOverlay(GM, W, H, S);
	}
	else if (bReward)
	{
		FVisorBypassScope Scope(this);
		DrawRewardModal(GM, W, H, S);
	}
	else if (bStation)
	{
		FVisorBypassScope Scope(this);
		DrawWeaponStationModal(GM, W, H, S);
	}
	else
	{
		FVisorBypassScope Scope(this);
		DrawEndingOverlay(GM, W, H, S, bWon);
	}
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

	// 2. 中心准星 + 受击全屏泛红（单色面罩下改用柔和灰白冲击闪光）
	DrawCrosshair(GM, X, Y, S);
	if (GM->GetHurtTime() > 0.f)
	{
		const FLinearColor HurtCol = bMono
			? FLinearColor(0.86f, 0.86f, 0.86f, GM->GetHurtTime() * 0.18f)
			: FLinearColor(0.84f, 0.05f, 0.03f, GM->GetHurtTime() * 0.40f);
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
			const UERWeaponSubsystem* WeaponSub = UERWeaponSubsystem::Get(this);
			const FERWeaponRow* WeaponRow = WeaponSub ? WeaponSub->GetEquippedWeaponRow() : nullptr;
			const FString WeaponName = WeaponRow ? WeaponRow->DisplayName : FString();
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
				if (!WeaponName.IsEmpty())
				{
					DrawResonantTextAligned(WeaponName, RightX, AmmoBarY - 36.f * CS, 15, CS, HUDWhiteDim, EERVisorAlign::Right);
				}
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
				if (!WeaponName.IsEmpty())
				{
					DrawResonantTextAligned(WeaponName, RightX, AmmoBarY - CurSz.Y - 32.f * CS, 15, CS, HUDWhiteDim, EERVisorAlign::Right);
				}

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
		TArray<AActor*> CombatEnemies;
		GM->GatherCombatEnemies(CombatEnemies);
		for (AActor* EnemyActor : CombatEnemies)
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
	}

	// 5. 统一 [ F ] 交互键帽（优先掉落藏品立方体，其次装备库方块，再层专属交互）
	if (GM->NearRelicDrop(Pawn))
	{
		float SymX = 0.f;
		const float IconCenterY = GetInteractPromptY(H, S);
		DrawKeycapPrompt(X, IconCenterY, CS, TEXT("F"), SymX);
		DrawDiamond(SymX, IconCenterY, 9.5f * CS, CS, HUDWhite, 1.8f * CS, false);
		DrawDiamond(SymX, IconCenterY, 4.6f * CS, CS, HUDObsidian, 1.2f * CS, true);
	}
	else if (GM->NearWeaponStation(Pawn))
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
	else
	{
		DrawLayerInteractPrompt(GM, W, H, S);
	}
}

void AERLayerHUD::DrawRewardModal(AERLayerGameModeBase* GM, float W, float H, float S)
{
	const float X = W * 0.5f;
	const float Y = H * 0.5f;
	DrawRect(FLinearColor(HUDPureInk.R, HUDPureInk.G, HUDPureInk.B, 0.88f), 0.f, 0.f, W, H);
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

		DrawRect(Fill, CardL, CardT, CardW, CardH);
		DrawBoxOutline(CardL, CardT, CardW, CardH, S, bHover ? HUDWhite : HUDWhiteGhost, 1.2f * S, false);
		DrawRect(HUDGold, CardL, CardT, CardW, (bHover ? 4.f : 2.f) * S);

		DrawResonantText(FString::Printf(TEXT("%d"), K + 1), CardL + 14.f * S, CardT + 12.f * S, 13, S, SubInk, false, false);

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
	const float Y = H * 0.5f;
	DrawRect(FLinearColor(HUDPureInk.R, HUDPureInk.G, HUDPureInk.B, 0.88f), 0.f, 0.f, W, H);

	const UERWeaponSubsystem* WeaponSub = UERWeaponSubsystem::Get(this);
	if (!WeaponSub)
	{
		return;
	}
	const TArray<FName> Unlocked = WeaponSub->GetUnlockedWeaponIds();
	const int32 Total = Unlocked.Num();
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
		const FName WeaponId = Unlocked[K];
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

		DrawRect(Fill, CardL, CardT, CardW, CardH);
		DrawBoxOutline(CardL, CardT, CardW, CardH, S, bHover ? HUDWhite : HUDWhiteGhost, 1.2f * S, false);
		DrawRect(HUDGold, CardL, CardT, CardW, (bHover || bEquipped ? 4.f : 2.f) * S);

		DrawResonantText(FString::Printf(TEXT("%d"), K + 1), CardL + 14.f * S, CardT + 12.f * S, 13, S, SubInk, false, false);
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

void AERLayerHUD::DrawEndingOverlay(AERLayerGameModeBase* GM, float W, float H, float S, bool bWon)
{
	const float X = W * 0.5f;
	const float Y = H * 0.5f;
	DrawRect(FLinearColor(HUDPureInk.R, HUDPureInk.G, HUDPureInk.B, 0.88f), 0.f, 0.f, W, H);
	DrawResonantText(bWon ? GetVictoryTitle(GM) : TEXT("回响消散"), X, Y - 118.f * S, 84, S, HUDWhite, true);
	DrawLayerEndingExtra(GM, W, H, S);
	DrawResonantText(bWon ? GetVictorySubtitle(GM) : TEXT("R  重试          N  新层          H  大厅"),
		X, Y + 86.f * S, 19, S, HUDWhiteDim, true);
}
