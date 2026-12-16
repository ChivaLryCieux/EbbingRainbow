#include "Sanctum/SanctumGameMode.h"
#include "Sanctum/NatureGameMode.h"
#include "Sanctum/SanctumCatalog.h"
#include "Sanctum/SanctumCharacter.h"
#include "Sanctum/SanctumEnemy.h"
#include "Sanctum/SanctumRelicDrop.h"
#include "Sanctum/SanctumRifle.h"
#include "CanvasItem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "UI/Common/ERUIStatics.h"

void ASanctumHUD::DrawHUD()
{
	Super::DrawHUD();
	using namespace ER::Sanctum;
	auto* G = GetWorld()->GetAuthGameMode<ASanctumGameMode>();
	if (!Canvas || !G || !G->Stage || !G->bEntered || !PlayerOwner || !PlayerOwner->GetPawn()) return;
	if (!Typeface) Typeface = LoadObject<UFont>(nullptr, TEXT("/Game/UI/Fonts/F_ERUI_Composite.F_ERUI_Composite"));

	const auto& Floor = G->Floor;
	const auto& Run = G->Run;
	const float W = Canvas->SizeX, H = Canvas->SizeY, S = FMath::Min(W / 1520.f, H / 870.f);
	const float X = W * .5f, Y = H * .5f;
	const float Time = GetWorld()->GetTimeSeconds();

	const FLinearColor White(0.99f, 0.99f, 0.98f, 1.0f);
	const FLinearColor WhiteDim(0.92f, 0.92f, 0.90f, 0.62f);
	const FLinearColor WhiteGhost(0.92f, 0.92f, 0.90f, 0.28f);
	const FLinearColor Gold(0.96f, 0.56f, 0.04f, 1.0f);
	const FLinearColor Danger(0.84f, 0.05f, 0.03f, 1.0f);
	const FLinearColor PureInk(0.006f, 0.007f, 0.009f, 1.0f);
	const FLinearColor Obsidian(0.012f, 0.014f, 0.018f, 0.92f);

	auto ShadowOf = [](FLinearColor C, float Mult = 0.86f)
	{
		return FLinearColor(0.f, 0.f, 0.f, FMath::Clamp(C.A * Mult, 0.f, 0.92f));
	};

	auto MakeFont = [&](float Size)
	{
		const int32 FontPt = FMath::Max(8, FMath::RoundToInt(Size * S * 0.75f));
		return ERUI::FontBold(FontPt);
	};

	auto MeasureText = [&](const FString& T, const FSlateFontInfo& FontInfo) -> FVector2D
	{
		if (T.IsEmpty()) return FVector2D::ZeroVector;
		if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
		{
			return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(T, FontInfo);
		}
		return FVector2D(float(T.Len()) * float(FontInfo.Size), float(FontInfo.Size));
	};

	auto DrawResonantText = [&](const FString& T, float U, float V, float Size, FLinearColor Color,
		bool Centered = false, bool bShadow = true)
	{
		if (T.IsEmpty()) return;
		const FSlateFontInfo FontInfo = MakeFont(Size);
		const FVector2D Measured = MeasureText(T, FontInfo);
		if (Centered) U -= Measured.X * .5f;
		const FVector2D Pos(FMath::RoundToFloat(U), FMath::RoundToFloat(V));
		FCanvasTextItem Item(Pos, FText::FromString(T), FontInfo, Color);
		Item.Scale = FVector2D(1.f, 1.f);
		if (bShadow)
		{
			const float OX = (Size > 60.f ? 4.0f : (Size > 22.f ? 2.5f : 1.5f)) * S;
			const float OY = (Size > 60.f ? 5.5f : (Size > 22.f ? 3.5f : 2.0f)) * S;
			Item.EnableShadow(ShadowOf(Color, 0.88f), FVector2D(OX, OY));
		}
		Canvas->DrawItem(Item);
	};

	auto DrawShadowRect = [&](float RX, float RY, float RW, float RH, FLinearColor Color, bool bShadow = true)
	{
		if (bShadow)
		{
			DrawRect(ShadowOf(Color, 0.80f), RX + 1.5f * S, RY + 2.0f * S, RW, RH);
		}
		DrawRect(Color, RX, RY, RW, RH);
	};

	auto DrawShadowLine = [&](float X1, float Y1, float X2, float Y2, FLinearColor Color, float Thick, bool bShadow = true)
	{
		if (bShadow)
		{
			const float OX = 1.5f * S, OY = 2.0f * S;
			DrawLine(X1 + OX, Y1 + OY, X2 + OX, Y2 + OY, ShadowOf(Color, 0.80f), Thick);
		}
		DrawLine(X1, Y1, X2, Y2, Color, Thick);
	};

	auto DrawBoxOutline = [&](float BX, float BY, float BW, float BH, FLinearColor Color, float Thick, bool bShadow = true)
	{
		DrawShadowLine(BX, BY, BX + BW, BY, Color, Thick, bShadow);
		DrawShadowLine(BX + BW, BY, BX + BW, BY + BH, Color, Thick, bShadow);
		DrawShadowLine(BX + BW, BY + BH, BX, BY + BH, Color, Thick, bShadow);
		DrawShadowLine(BX, BY + BH, BX, BY, Color, Thick, bShadow);
	};

	auto DrawDiamond = [&](float CX, float CY, float R, FLinearColor Color, float Thick, bool bFilled, bool bShadow = true)
	{
		if (bFilled)
		{
			const float Step = FMath::Max(1.f, S);
			if (bShadow)
			{
				const float OX = 1.5f * S, OY = 2.0f * S;
				const FLinearColor Sh = ShadowOf(Color, 0.82f);
				for (float Dy = -R; Dy <= R; Dy += Step)
				{
					const float Half = FMath::Max(0.5f, R - FMath::Abs(Dy));
					DrawRect(Sh, CX + OX - Half, CY + OY + Dy, Half * 2.f, Step + 0.5f);
				}
			}
			for (float Dy = -R; Dy <= R; Dy += Step)
			{
				const float Half = FMath::Max(0.5f, R - FMath::Abs(Dy));
				DrawRect(Color, CX - Half, CY + Dy, Half * 2.f, Step + 0.5f);
			}
			return;
		}
		for (int32 DirX : {-1, 1})
		{
			for (int32 DirY : {-1, 1})
			{
				DrawShadowLine(CX + DirX * R, CY, CX, CY + DirY * R, Color, Thick, bShadow);
			}
		}
	};

	auto DrawCrossIcon = [&](float CX, float CY, float R, FLinearColor Color, float Thick, bool bShadow = true)
	{
		const float Arm = Thick * .5f;
		DrawShadowRect(CX - Arm, CY - R, Thick, R * 2.f, Color, bShadow);
		DrawShadowRect(CX - R, CY - Arm, R * 2.f, Thick, Color, bShadow);
	};

	auto DrawBarsIcon = [&](float CX, float CY, float R, FLinearColor Color, float Thick, bool bShadow = true)
	{
		const float Step = R * 0.72f;
		const float Heights[3] = { R * 0.9f, R * 1.4f, R * 1.9f };
		for (int32 K = 0; K < 3; ++K)
		{
			const float BX = CX + (K - 1) * Step - Thick * .5f;
			DrawShadowRect(BX, CY + R - Heights[K], Thick, Heights[K], Color, bShadow);
		}
	};

	auto DrawGateIcon = [&](float CX, float CY, float R, FLinearColor Color, bool bUnlocked, bool bShadow = true)
	{
		const float GW = R * 1.55f, GH = R * 2.0f;
		DrawBoxOutline(CX - GW * .5f, CY - GH * .5f, GW, GH, Color, 1.8f * S, bShadow);
		if (bUnlocked)
		{
			DrawDiamond(CX, CY, R * 0.48f, Color, 1.5f * S, true, bShadow);
		}
		else
		{
			DrawShadowLine(CX - GW * .32f, CY, CX + GW * .32f, CY, Color, 1.8f * S, bShadow);
		}
	};

	const int32 I = G->Current;
	const FRoom* Room = Floor.Rooms.IsValidIndex(I) ? &Floor.Rooms[I] : nullptr;
	const bool bPlaying = !Run.bWon && Run.Vigor > 0 && !Run.bReward;
	const auto* Nature = Cast<ANatureGameMode>(G);

	if (bPlaying && !G->bMap)
	{
		if (Nature)
		{
			const APawn* Hero = PlayerOwner->GetPawn();
			const FVector Delta = Nature->GetPortalLocation() - Hero->GetActorLocation();
			const bool bOpen = Nature->IsPortalOpen();
			const FLinearColor Tint = bOpen ? FLinearColor(.25f,.93f,1.f) : Gold;
			DrawShadowRect(36*S, 28*S, 294*S, 78*S, Obsidian);
			DrawResonantText(Nature->IsDusk() ? TEXT("02   山谷   /   黄昏") : TEXT("02   山谷   /   白昼"),
				52*S, 38*S, 16, WhiteDim);
			DrawResonantText(bOpen ? TEXT("传送门已开启   ·   前往轨道") :
				FString::Printf(TEXT("击毁无人机    %d / %d"), Nature->GetKills(), ANatureGameMode::RequiredKills),
				52*S, 65*S, 20, Tint);
			const float Yaw = FRotator::NormalizeAxis(Delta.Rotation().Yaw - PlayerOwner->GetControlRotation().Yaw);
			const float MarkerX = X + FMath::Clamp(Yaw / 65.f, -1.f, 1.f) * W * .24f;
			DrawGateIcon(MarkerX, 52*S, 10*S, Tint, bOpen, true);
			DrawResonantText(FString::Printf(TEXT("%s %.0f m %s"), Yaw < -65 ? TEXT("◀") : TEXT(""),
				Delta.Size2D() / 100., Yaw > 65 ? TEXT("▶") : TEXT("")), MarkerX, 70*S, 17, White, true);
			if (Nature->IsNearPortal(Hero) && !G->NearRelicDrop(Hero))
				DrawResonantText(bOpen ? TEXT("[ E ]   传送至轨道") : TEXT("传送门未充满"), X, Y + 92*S, 22, Tint, true);
		}
		// 1. 左上角：2 枚纯几何印记徽记 + 共鸣压力竖刻度条（无暗盒、无文字）
		for (int32 K = 0; !Nature && K < 2; ++K)
		{
			const float SX = 58.f * S + K * 32.f * S;
			const float SY = 50.f * S;
			const bool bHave = K < Run.Seals;
			if (bHave)
			{
				DrawDiamond(SX, SY, 11.f * S, Gold, 1.6f * S, false);
				DrawDiamond(SX, SY, 6.2f * S, Gold, 1.2f * S, true);
			}
			else
			{
				DrawDiamond(SX, SY, 10.f * S, WhiteDim, 1.7f * S, false);
			}
		}
		const int32 Ticks = Nature ? 0 : FMath::Min(Run.Pressure, 8);
		for (int32 K = 0; K < Ticks; ++K)
		{
			DrawShadowRect(122.f * S + K * 6.f * S, 43.f * S, 2.f * S, 14.f * S, Gold);
		}

		// 2. 左下角：无底盒纯白巨字生命数字 + 细血条 + 已获取遗物微图标
		const float Ratio = FMath::Clamp(float(Run.Vigor) / float(FMath::Max(1, Run.Capacity)), 0.f, 1.f);
		const FLinearColor HPColor = (Ratio < 0.35f) ? Danger : White;
		const float BaseX = 48.f * S;
		const float BarY = H - 52.f * S;
		const float BarW = 224.f * S;

		const FString VigorStr = FString::Printf(TEXT("%d"), Run.Vigor);
		const FString CapStr = FString::Printf(TEXT("/ %d"), Run.Capacity);
		const FVector2D VigorSize = MeasureText(VigorStr, MakeFont(44));
		const FVector2D CapSize = MeasureText(CapStr, MakeFont(16));
		DrawResonantText(VigorStr, BaseX, BarY - VigorSize.Y - 2.f * S, 44, HPColor);
		DrawResonantText(CapStr, BaseX + VigorSize.X + 10.f * S, BarY - CapSize.Y - 8.f * S, 16, WhiteDim);

		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.58f), BaseX + 1.5f * S, BarY + 2.f * S, BarW, 4.f * S);
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.45f), BaseX, BarY, BarW, 4.f * S);
		DrawRect(HPColor, BaseX, BarY, BarW * Ratio, 4.f * S);

		float RelicX = BaseX + 7.f * S;
		const float RelicY = BarY + 17.f * S;
		auto DrawRelicStat = [&](int32 Kind, int32 Count)
		{
			if (Count <= 0) return;
			if (Kind == 0) DrawDiamond(RelicX, RelicY, 5.5f * S, Gold, 1.5f * S, false);
			else if (Kind == 1) DrawBarsIcon(RelicX, RelicY, 5.5f * S, Gold, 2.0f * S);
			else DrawCrossIcon(RelicX, RelicY, 5.5f * S, White, 2.0f * S);
			const FString NumStr = FString::Printf(TEXT("%d"), Count);
			DrawResonantText(NumStr, RelicX + 11.f * S, RelicY - 8.f * S, 14, WhiteDim);
			RelicX += 38.f * S;
		};
		DrawRelicStat(0, Run.Power);
		DrawRelicStat(1, Run.Haste);
		DrawRelicStat(2, Run.Vitality);

		// 3. 中心准星 + 命中十字 + 受击全屏泛红
		const float CrossR = (G->HitMarkerTime > 0 ? 14.f : (G->Feedback > 0 ? 13.f : (G->Focus >= 0 ? 10.f : 6.5f))) * S;
		const FLinearColor CrossCol = (G->Focus >= 0 || G->HitMarkerTime > 0) ? Gold : White;
		DrawDiamond(X, Y, CrossR, CrossCol, 1.7f * S, false);
		DrawShadowRect(X - 1.2f * S, Y - 1.2f * S, 2.4f * S, 2.4f * S, CrossCol);
		if (G->HitMarkerTime > 0)
		{
			const float TIn = 7.f * S, TOut = 15.f * S;
			for (int32 SX : {-1, 1})
			{
				for (int32 SY : {-1, 1})
				{
					DrawShadowLine(X + SX * TIn, Y + SY * TIn, X + SX * TOut, Y + SY * TOut, Gold, 2.2f * S);
				}
			}
		}
		if (G->Hurt > 0)
		{
			DrawRect(FLinearColor(0.84f, 0.05f, 0.03f, G->Hurt * 0.40f), 0.f, 0.f, W, H);
		}

		// 3.5 右下角步枪弹匣 / 换弹状态
		if (const auto* Hero = Cast<ASanctumCharacter>(PlayerOwner->GetPawn()))
		{
			if (const ASanctumRifle* Rifle = Hero->GetSanctumRifle())
			{
				const float RightX = W - 48.f * S;
				const float AmmoBarY = H - 52.f * S;
				if (Rifle->IsReloading())
				{
					const FString RelStr = TEXT("RELOAD");
					const FVector2D RelSz = MeasureText(RelStr, MakeFont(22));
					DrawResonantText(RelStr, RightX - RelSz.X, AmmoBarY - RelSz.Y - 6.f * S, 22, Gold);
					const float ProgW = 140.f * S;
					DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.50f), RightX - ProgW, AmmoBarY, ProgW, 4.f * S);
					DrawRect(Gold, RightX - ProgW, AmmoBarY, ProgW * Rifle->GetReloadProgress(), 4.f * S);
				}
				else
				{
					const int32 Cur = Rifle->GetBulletCount();
					const int32 Max = FMath::Max(1, Rifle->GetMagazineSize());
					const FLinearColor AmmoCol = (Cur <= 6) ? Danger : White;
					const FString CurStr = FString::Printf(TEXT("%d"), Cur);
					const FString MaxStr = FString::Printf(TEXT("/ %d"), Max);
					const FVector2D CurSz = MeasureText(CurStr, MakeFont(44));
					const FVector2D MaxSz = MeasureText(MaxStr, MakeFont(16));
					const float TotalW = CurSz.X + 10.f * S + MaxSz.X;
					DrawResonantText(CurStr, RightX - TotalW, AmmoBarY - CurSz.Y - 2.f * S, 44, AmmoCol);
					DrawResonantText(MaxStr, RightX - MaxSz.X, AmmoBarY - MaxSz.Y - 8.f * S, 16, WhiteDim);
					if (Cur <= 6)
					{
						const FString HintStr = TEXT("[R]");
						const FVector2D HintSz = MeasureText(HintStr, MakeFont(14));
						DrawResonantText(HintStr, RightX - HintSz.X, AmmoBarY + 8.f * S, 14, Gold);
					}
				}
			}
		}

		// 3.6 无人机头顶简洁血条
		for (const TObjectPtr<ASanctumDrone>& DronePtr : G->GetDrones())
		{
			const ASanctumDrone* Drone = DronePtr.Get();
			if (!Drone || Drone->GetHP() <= 0.f) continue;
			if (Drone->GetRoomIndex() != I && !Drone->IsEngaged() && Drone->GetHP() >= Drone->GetMaxHP()) continue;
			const FVector P = Project(Drone->GetActorLocation() + FVector(0.f, 0.f, 145.f));
			if (P.Z <= 0.f || P.X < 24.f * S || P.X > W - 24.f * S || P.Y < 20.f * S || P.Y > H - 20.f * S) continue;
			const float BW = 68.f * S, BH = 5.f * S;
			const float RatioD = FMath::Clamp(Drone->GetHP() / FMath::Max(1.f, Drone->GetMaxHP()), 0.f, 1.f);
			DrawRect(Obsidian, P.X - BW * .5f, P.Y, BW, BH);
			DrawRect(Drone->GetKind() == EDroneKind::SciFi ? Danger : Gold, P.X - BW * .5f, P.Y, BW * RatioD, BH);
		}

		// 3.7 藏品掉落立方体世界空间脉冲标识（黑白渐变菱形）
		for (const TObjectPtr<ASanctumRelicDrop>& DropPtr : G->GetRelicDrops())
		{
			const ASanctumRelicDrop* Drop = DropPtr.Get();
			if (!IsValid(Drop)) continue;
			const FVector P = Project(Drop->GetActorLocation() + FVector(0.f, 0.f, 68.f));
			if (P.Z <= 0.f || P.X < 28.f * S || P.X > W - 28.f * S || P.Y < 24.f * S || P.Y > H - 24.f * S) continue;
			const float Pulse = 1.f + 0.14f * FMath::Sin(Time * 4.8f);
			DrawDiamond(P.X, P.Y, 9.5f * S * Pulse, White, 1.8f * S, false);
			DrawDiamond(P.X, P.Y, 4.8f * S, Obsidian, 1.2f * S, true);
		}

		// 4. 试炼进行中：顶部中央浮印菱形点阵 + 3D 浮印分段血格 + 共鸣环向外脱逃箭号
		if (G->Active >= 0 && I == G->Active)
		{
			const int32 TotalCores = G->Integrity.Num();
			const float DotSpacing = 26.f * S;
			const float StartDotX = X - (TotalCores - 1) * DotSpacing * .5f;
			for (int32 K = 0; K < TotalCores; ++K)
			{
				const bool bAlive = G->Integrity[K] > 0;
				const float DX = StartDotX + K * DotSpacing;
				if (bAlive)
				{
					DrawDiamond(DX, 44.f * S, 6.5f * S, Gold, 1.5f * S, true);
					const FVector P = Project(G->Cores[K]->GetComponentLocation() + FVector(0, 0, 215));
					if (P.Z > 0 && P.X >= 20 && P.X <= W - 20 && P.Y >= 10 && P.Y <= H - 10)
					{
						for (int32 J = 0; J < G->Integrity[K]; ++J)
						{
							DrawShadowRect(P.X + (J - G->Integrity[K] * .5f) * 9.f * S, P.Y, 7.f * S, 4.f * S, Gold);
						}
					}
				}
				else
				{
					DrawDiamond(DX, 44.f * S, 4.5f * S, WhiteGhost, 1.3f * S, false);
				}
			}

			if (G->RingTime < 0)
			{
				const FVector Here = PlayerOwner->GetPawn()->GetActorLocation();
				if (FVector::Dist2D(Here, G->Impact) <= 375.f + 17.f * Run.Pressure)
				{
					// 同屏唯一呼吸脉冲提示：向外撤离共鸣环
					const float Pulse = 0.62f + 0.38f * FMath::Sin(Time * 9.0f);
					const float Spread = (118.f + 10.f * FMath::Sin(Time * 9.0f)) * S;
					const FLinearColor WarnCol(Danger.R, Danger.G, Danger.B, Pulse);
					const float Tip = 18.f * S;
					DrawShadowLine(X - Spread - Tip, Y, X - Spread, Y - Tip, WarnCol, 2.8f * S);
					DrawShadowLine(X - Spread - Tip, Y, X - Spread, Y + Tip, WarnCol, 2.8f * S);
					DrawShadowLine(X + Spread + Tip, Y, X + Spread, Y - Tip, WarnCol, 2.8f * S);
					DrawShadowLine(X + Spread + Tip, Y, X + Spread, Y + Tip, WarnCol, 2.8f * S);
				}
			}
		}

		// 5. 世界空间门洞方向引导（纯几何图标，仅标出目标方向）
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
						DrawGateIcon(KeyP.X, KeyP.Y, 9.f * S, WhiteDim, false);
					}
					else
					{
						const float Pulse = 1.f + 0.16f * FMath::Sin(Time * 5.2f);
						DrawDiamond(KeyP.X, KeyP.Y, 9.5f * S * Pulse, Gold, 1.8f * S, false);
						DrawDiamond(KeyP.X, KeyP.Y, 4.6f * S, Gold, 1.2f * S, true);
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
					DrawGateIcon(P.X, P.Y, 10.f * S, Run.Seals > 0 ? Gold : WhiteDim, Run.Seals > 0);
				}
				else
				{
					DrawDiamond(P.X, P.Y, 10.f * S, Gold, 1.8f * S, false);
					DrawDiamond(P.X, P.Y, 5.2f * S, Gold, 1.2f * S, true);
				}
			}
		}
		else if (G->Active >= 0 && I != G->Active && Room)
		{
			const FVector D = (Floor.Rooms[G->Active].Center() - Room->Center()).GetSafeNormal();
			const FVector P = Project(Room->Center() + D * (Room->Half - 132.f) + FVector(0, 0, 615.f));
			if (P.Z > 0 && P.X >= 64.f * S && P.X <= W - 64.f * S && P.Y >= 42.f * S && P.Y <= H - 120.f * S)
			{
				DrawDiamond(P.X, P.Y, 10.f * S, Gold, 1.8f * S, false);
			}
		}

		// 6. 上下文可交互键帽 [ E ] + 对应几何图标（无底盒、无说明文）
		enum class EInteractKind : uint8 { None, Seal, Exit, Trial, Rest, Relic, RelicDrop };
		EInteractKind Interact = EInteractKind::None;
		if (G->NearRelicDrop(PlayerOwner->GetPawn()))
		{
			Interact = EInteractKind::RelicDrop;
		}
		else if (G->NearRelic(PlayerOwner->GetPawn()))
		{
			Interact = EInteractKind::Relic;
		}
		else if (G->NearTrialKey(PlayerOwner->GetPawn()))
		{
			if (I == Floor.Exit && Run.Seals > 0) Interact = EInteractKind::Exit;
			else if (Room && Room->Role == ERole::Seal) Interact = EInteractKind::Seal;
			else Interact = EInteractKind::Trial;
		}
		else if (G->Active < 0 && Room && !Run.Done(I) && Room->Role == ERole::Rest)
		{
			Interact = EInteractKind::Rest;
		}

		if (Interact != EInteractKind::None)
		{
			const float KeySz = 32.f * S;
			const float IconCenterY = H - 96.f * S;
			const float KeyLeft = X - 30.f * S;
			DrawBoxOutline(KeyLeft, IconCenterY - KeySz * .5f, KeySz, KeySz, White, 1.7f * S);
			DrawResonantText(TEXT("E"), KeyLeft + KeySz * .5f, IconCenterY - 12.f * S, 18, White, true);

			const float SymX = X + 24.f * S;
			if (Interact == EInteractKind::Seal)
			{
				DrawDiamond(SymX, IconCenterY, 10.f * S, Gold, 1.7f * S, false);
				DrawDiamond(SymX, IconCenterY, 5.2f * S, Gold, 1.2f * S, true);
			}
			else if (Interact == EInteractKind::Exit)
			{
				DrawGateIcon(SymX, IconCenterY, 10.f * S, Gold, true);
			}
			else if (Interact == EInteractKind::Rest)
			{
				DrawCrossIcon(SymX, IconCenterY, 9.5f * S, White, 2.4f * S);
			}
			else if (Interact == EInteractKind::RelicDrop)
			{
				DrawDiamond(SymX, IconCenterY, 9.5f * S, White, 1.8f * S, false);
				DrawDiamond(SymX, IconCenterY, 4.6f * S, Obsidian, 1.2f * S, true);
			}
			else
			{
				DrawDiamond(SymX, IconCenterY, 9.f * S, White, 1.7f * S, false);
			}
		}
	}
	else if (bPlaying)
	{
		// Tab 极简拓扑图（纯墨半透底幕 + 几何图标节点）
		DrawRect(FLinearColor(PureInk.R, PureInk.G, PureInk.B, 0.84f), 0.f, 0.f, W, H);
		DrawResonantText(FString::Printf(TEXT("#%d"), Floor.Seed), W - 48.f * S, 36.f * S, 16, WhiteDim);

		if (Nature)
		{
			const FVector Here = PlayerOwner->GetPawn()->GetActorLocation();
			const FVector Gate = Nature->GetPortalLocation() - Here;
			const double Scale = S * 270. / FMath::Max(4000., Gate.Size2D());
			const FVector Facing = PlayerOwner->GetControlRotation().Vector().GetSafeNormal2D();
			DrawResonantText(TEXT("山谷   /   轨道传送门"), X, 58*S, 24, White, true);
			DrawLine(X, Y, X + Gate.Y*Scale, Y - Gate.X*Scale, WhiteGhost, 2*S);
			DrawGateIcon(X + Gate.Y*Scale, Y - Gate.X*Scale, 14*S, Gold, Nature->IsPortalOpen(), true);
			for (const auto& Drone : G->GetDrones())
			{
				if (!Drone || Drone->IsDead()) continue;
				const FVector D = Drone->GetActorLocation() - Here;
				DrawDiamond(X + D.Y*Scale, Y - D.X*Scale, 6*S, Danger, 2*S, true);
			}
			DrawDiamond(X, Y, 7*S, White, 2*S, true);
			DrawLine(X, Y, X + Facing.Y*24*S, Y - Facing.X*24*S, White, 3*S);
			DrawResonantText(TEXT("H   返回大厅"), X, H - 56*S, 16, WhiteDim, true);
			return;
		}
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
			DrawLine(A.X, A.Y, B.X, B.Y, WhiteGhost, 1.8f * S);
		}
		for (int32 J = 0; J < Floor.Rooms.Num(); ++J)
		{
			const auto& R = Floor.Rooms[J];
			const auto P = MapPosition(R.Center());
			const bool bCur = (I == J);
			const bool bDone = Run.Done(J);
			const bool bKey = (R.Role == ERole::Seal || J == Floor.Exit);
			const FLinearColor BoxCol = bCur ? White : (bDone ? WhiteGhost : (bKey ? Gold : WhiteDim));
			const float BoxSz = 36.f * S;
			DrawRect(Obsidian, P.X - BoxSz * .5f, P.Y - BoxSz * .5f, BoxSz, BoxSz);
			DrawBoxOutline(P.X - BoxSz * .5f, P.Y - BoxSz * .5f, BoxSz, BoxSz, BoxCol, bCur ? 2.2f * S : 1.4f * S, false);

			if (J == Floor.Exit)
			{
				DrawGateIcon(P.X, P.Y, 7.5f * S, bDone ? WhiteGhost : (Run.Seals > 0 ? Gold : WhiteDim), Run.Seals > 0, false);
			}
			else if (R.Role == ERole::Seal)
			{
				DrawDiamond(P.X, P.Y, 7.5f * S, bDone ? WhiteGhost : Gold, 1.6f * S, !bDone, false);
			}
			else if (R.Role == ERole::Trial)
			{
				DrawDiamond(P.X, P.Y, 6.5f * S, bDone ? WhiteGhost : White, 1.5f * S, false, false);
			}
			else if (R.Role == ERole::Rest)
			{
				DrawCrossIcon(P.X, P.Y, 6.5f * S, bDone ? WhiteGhost : White, 1.8f * S, false);
			}
			else if (Run.Visited & (1u << J))
			{
				DrawRect(WhiteDim, P.X - 2.f * S, P.Y - 2.f * S, 4.f * S, 4.f * S);
			}
		}

		const auto Pos = MapPosition(PlayerOwner->GetPawn()->GetActorLocation());
		const FVector Facing = PlayerOwner->GetControlRotation().Vector().GetSafeNormal2D();
		DrawDiamond(Pos.X, Pos.Y, 6.f * S, White, 1.5f * S, true, false);
		DrawLine(Pos.X, Pos.Y, Pos.X + Facing.Y * 22.f * S, Pos.Y - Facing.X * 22.f * S, White, 2.5f * S);

		DrawResonantText(TEXT("H   返回大厅"), X, H - 56.f * S, 16, WhiteDim, true);
	}
	else
	{
		DrawRect(FLinearColor(PureInk.R, PureInk.G, PureInk.B, 0.88f), 0.f, 0.f, W, H);
		if (Run.bReward)
		{
			DrawResonantText(TEXT("选择遗物"), X, Y - 132.f * S, 32, White, true);
			const FSanctumCatalog& Catalog = FSanctumCatalog::Get();
			for (int32 K = 0; K < 3; ++K)
			{
				const FSanctumRelicRow& Relic = Catalog.GetRelic(K + 1);
				const float U = X + (K - 1) * 318.f * S;
				const float CardL = U - 147.f * S, CardT = Y - 54.f * S, CardW = 294.f * S, CardH = 161.f * S;
				const bool bHover = (K == G->HoveredReward);
				const FLinearColor Fill = bHover ? White : Obsidian;
				const FLinearColor Ink = bHover ? PureInk : White;
				const FLinearColor SubInk = bHover ? FLinearColor(0.14f, 0.14f, 0.16f, 0.88f) : WhiteDim;
				const bool bWhiteIcon = (Relic.IconKind == TEXT("Cross"));
				const FLinearColor SymCol = bHover ? PureInk : (bWhiteIcon ? White : Gold);

				DrawRect(Fill, CardL, CardT, CardW, CardH);
				DrawBoxOutline(CardL, CardT, CardW, CardH, bHover ? White : WhiteGhost, 1.2f * S, false);
				DrawRect(Gold, CardL, CardT, CardW, (bHover ? 4.f : 2.f) * S);

				DrawResonantText(FString::Printf(TEXT("%d"), K + 1), CardL + 14.f * S, CardT + 12.f * S, 13, SubInk, false, false);

				const float SymY = CardT + 40.f * S;
				if (Relic.IconKind == TEXT("Diamond"))
				{
					DrawDiamond(U, SymY, 13.f * S, SymCol, 1.8f * S, false, false);
					DrawDiamond(U, SymY, 6.5f * S, SymCol, 1.2f * S, true, false);
				}
				else if (Relic.IconKind == TEXT("Bars"))
				{
					DrawBarsIcon(U, SymY, 11.f * S, SymCol, 3.0f * S, false);
				}
				else
				{
					DrawCrossIcon(U, SymY, 12.f * S, SymCol, 3.2f * S, false);
				}

				DrawResonantText(Relic.DisplayName, U, CardT + 72.f * S, 24, Ink, true, !bHover);
				DrawResonantText(Relic.ShortEffect, U, CardT + 114.f * S, 16, SubInk, true, false);
			}
		}
		else
		{
			DrawResonantText(Run.bWon ? TEXT("终门已开") : TEXT("回响消散"), X, Y - 118.f * S, 84, White, true);
			for (int32 K = 0; !Nature && K < 2; ++K)
			{
				const float SX = X + (K == 0 ? -20.f : 20.f) * S;
				const float SY = Y + 12.f * S;
				if (K < Run.Seals)
				{
					DrawDiamond(SX, SY, 12.f * S, Gold, 1.8f * S, false);
					DrawDiamond(SX, SY, 6.5f * S, Gold, 1.2f * S, true);
				}
				else
				{
					DrawDiamond(SX, SY, 11.f * S, WhiteGhost, 1.6f * S, false);
				}
			}
			DrawResonantText(Run.bWon ? TEXT("正在前往第二层   /   山谷") : TEXT("R  重试          N  新层          H  大厅"),
				X, Y + 86.f * S, 19, WhiteDim, true);
		}
	}
}
