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


void ALegionHUD::NotifyStrategicMapOpen(bool bMapOpen)
{
	if (Widget)
	{
		Widget->SetStrategicMapMode(bMapOpen);
	}
}

FBox2D ALegionHUD::GetMapReturnButtonRect(int32 ViewportSizeX, int32 ViewportSizeY)
{
	const float Scale = FMath::Max(0.75f, (float)ViewportSizeY / 1080.0f);
	const float MarginX = 48.0f * Scale;
	const float W = 224.0f * Scale;
	const float H = 48.0f * Scale;
	const float X = (float)ViewportSizeX - MarginX - W;
	const float Y = 34.0f * Scale;
	return FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H));
}

ALegionUnit* ALegionHUD::PickStrategicBadge(const FVector2D& ScreenPos) const
{
	// 逆序命中: 后绘制 (我方) 的番号牌在上层, 重叠时优先
	for (int32 i = StrategicBadgeRects.Num() - 1; i >= 0; --i)
	{
		if (StrategicBadgeRects[i].Rect.IsInside(ScreenPos))
		{
			return StrategicBadgeRects[i].Unit.Get();
		}
	}
	return nullptr;
}

bool ALegionHUD::GetStrategicBadgeCenter(const ALegionUnit* Unit, FVector2D& OutCenter) const
{
	for (const FStrategicBadgeRect& B : StrategicBadgeRects)
	{
		if (B.Unit.Get() == Unit)
		{
			OutCenter = B.Rect.GetCenter();
			return true;
		}
	}
	return false;
}


void ALegionHUD::DrawStrategicMap(ALegionGameMode* GM, ALegionPlayerController* PC)
{
	StrategicBadgeRects.Reset();
	if (!Canvas || !GM || !PC) { return; }

	const UERUITheme* T = ERUI::Theme();
	UFont* Font = GEngine->GetSmallFont();
	const int32 SX = Canvas->SizeX;
	const int32 SY = Canvas->SizeY;
	const FLegionMapView& View = PC->GetMapView();
	const float Side = View.Side(SX, SY);

	// 全屏深色衬底 (地图小于视口的轴向留出的边)
	DrawRect(FLinearColor(0.007f, 0.008f, 0.012f, 1.0f), 0.0f, 0.0f, (float)SX, (float)SY);

	// 等高线底图: 放大到高精度纹理阈值后切换 3072px 细节图, 避免拉伸发糊
	UTexture2D* MapTex = GM->GetStrategicMapTexture();
	if (UTexture2D* Detail = GM->GetDetailMapTexture())
	{
		if (Side > 1700.0f && Detail->GetResource()) { MapTex = Detail; }
	}
	const FVector2D MapMin = View.UVToScreen(FVector2D(0.0, 0.0), SX, SY);
	if (MapTex && MapTex->GetResource())
	{
		FCanvasTileItem Tile(MapMin, MapTex->GetResource(), FVector2D(Side, Side), FLinearColor::White);
		Tile.BlendMode = SE_BLEND_Opaque;
		Canvas->DrawItem(Tile);
	}
	const FLinearColor EdgeCol(0.92f, 0.92f, 0.90f, 0.55f);
	DrawLine(MapMin.X, MapMin.Y, MapMin.X + Side, MapMin.Y, EdgeCol, 1.5f);
	DrawLine(MapMin.X + Side, MapMin.Y, MapMin.X + Side, MapMin.Y + Side, EdgeCol, 1.5f);
	DrawLine(MapMin.X + Side, MapMin.Y + Side, MapMin.X, MapMin.Y + Side, EdgeCol, 1.5f);
	DrawLine(MapMin.X, MapMin.Y + Side, MapMin.X, MapMin.Y, EdgeCol, 1.5f);

	auto ToScreen = [&](const FVector& World, FVector2D& Out) -> bool
	{
		FVector2D UV;
		if (!GM->WorldToMinimapUV(World, UV)) { return false; }
		Out = View.UVToScreen(UV, SX, SY);
		return true;
	};
	auto OnScreen = [&](const FVector2D& P, float Margin) -> bool
	{
		return P.X >= -Margin && P.X <= SX + Margin && P.Y >= -Margin && P.Y <= SY + Margin;
	};

	// 指挥官标记: 三角 + 视野扇面 (世界 +X = 屏幕左, 世界 +Y = 屏幕上)
	if (APawn* Pawn = PC->GetPawn())
	{
		FVector2D P;
		if (ToScreen(Pawn->GetActorLocation(), P))
		{
			const float YawRad = FMath::DegreesToRadians(PC->GetControlRotation().Yaw);
			const FVector2D D(-FMath::Cos(YawRad), -FMath::Sin(YawRad));
			const FVector2D N(-D.Y, D.X);
			const FLinearColor Col(0.97f, 0.97f, 0.94f, 0.95f);
			const FLinearColor Cone(0.97f, 0.97f, 0.94f, 0.30f);
			for (const float Sgn : { -1.0f, 1.0f })
			{
				const float A = FMath::DegreesToRadians(44.0f * Sgn);
				const FVector2D Dir = D * FMath::Cos(A) + N * FMath::Sin(A);
				DrawLine(P.X, P.Y, P.X + Dir.X * 70.0f, P.Y + Dir.Y * 70.0f, Cone, 1.0f);
			}
			const FVector2D Tip = P + D * 13.0f;
			const FVector2D L = P - D * 8.0f + N * 8.0f;
			const FVector2D R = P - D * 8.0f - N * 8.0f;
			DrawLine(Tip.X, Tip.Y, L.X, L.Y, Col, 2.0f);
			DrawLine(L.X, L.Y, R.X, R.Y, Col, 2.0f);
			DrawLine(R.X, R.Y, Tip.X, Tip.Y, Col, 2.0f);
		}
	}

	// 待降波次预警
	for (const FPendingEnemyWave& PW : GM->GetPendingWaves())
	{
		if (PW.bSpawned) { continue; }
		FVector2D P;
		if (ToScreen(PW.DropLocation, P) && OnScreen(P, 40.0f))
		{
			const float R = 9.0f;
			const FLinearColor DropCol(0.96f, 0.20f, 0.16f, 0.85f);
			DrawLine(P.X, P.Y - R, P.X + R, P.Y, DropCol, 1.4f);
			DrawLine(P.X + R, P.Y, P.X, P.Y + R, DropCol, 1.4f);
			DrawLine(P.X, P.Y + R, P.X - R, P.Y, DropCol, 1.4f);
			DrawLine(P.X - R, P.Y, P.X, P.Y - R, DropCol, 1.4f);
			DrawText(FString::Printf(TEXT("增援空降 %s ×%d  %.0f 秒后"),
					*ERGalacticMeta::GetClassCode(PW.Spec.Archetype), PW.Spec.SoldierCount,
					FMath::Max(0.0f, PW.Spec.DelaySeconds - GM->GetBattleElapsed())),
				DropCol, P.X + R + 4.0f, P.Y - 7.0f, Font, 0.85f, false);
		}
	}

	// 命令反馈: 我方兵团的移动路线 (虚线) + 终点靶标 + 朝向箭头, 集火连线 + 目标靶标
	{
		const FLinearColor Gold(0.96f, 0.56f, 0.04f, 1.0f);
		const FLinearColor Hostile(1.0f, 0.25f, 0.18f, 1.0f);

		auto DrawDashed = [&](const FVector2D& A, const FVector2D& B, const FLinearColor& C, float Th)
		{
			const FVector2D D = B - A;
			const float Len = (float)D.Size();
			if (Len < 1.0f) { return; }
			const FVector2D Dir = D / Len;
			for (float S = 0.0f; S < Len; S += 17.0f)
			{
				const float E = FMath::Min(Len, S + 10.0f);
				DrawLine(A.X + Dir.X * S, A.Y + Dir.Y * S, A.X + Dir.X * E, A.Y + Dir.Y * E, C, Th);
			}
		};
		auto DrawArrowHead = [&](const FVector2D& From, const FVector2D& Tip, const FLinearColor& C, float Size, float Th)
		{
			const FVector2D D = (Tip - From).GetSafeNormal();
			if (D.IsNearlyZero()) { return; }
			const FVector2D N(-D.Y, D.X);
			const FVector2D L = Tip - D * Size + N * Size * 0.55;
			const FVector2D R = Tip - D * Size - N * Size * 0.55;
			DrawLine(Tip.X, Tip.Y, L.X, L.Y, C, Th);
			DrawLine(Tip.X, Tip.Y, R.X, R.Y, C, Th);
		};
		auto DrawRing = [&](const FVector2D& Ctr, float R, const FLinearColor& C, float Th)
		{
			constexpr int32 Segs = 20;
			for (int32 s = 0; s < Segs; ++s)
			{
				const float A0 = (float)s / Segs * 2.0f * PI;
				const float A1 = (float)(s + 1) / Segs * 2.0f * PI;
				DrawLine(Ctr.X + FMath::Cos(A0) * R, Ctr.Y + FMath::Sin(A0) * R,
					Ctr.X + FMath::Cos(A1) * R, Ctr.Y + FMath::Sin(A1) * R, C, Th);
			}
		};

		for (ALegionUnit* L : GM->GetPlayerLegions())
		{
			if (!L || L->IsWiped()) { continue; }
			const bool bSel = PC->IsLegionSelected(L);
			FVector2D PL;
			if (!ToScreen(L->GetActorLocation(), PL)) { continue; }

			if (ALegionUnit* Tgt = L->GetAttackTarget())
			{
				FVector2D PT;
				if (!Tgt->IsWiped() && ToScreen(Tgt->GetActorLocation(), PT))
				{
					FLinearColor C = Hostile;
					C.A = bSel ? 0.95f : 0.45f;
					const float Th = bSel ? 2.2f : 1.2f;
					DrawDashed(PL, PT, C, Th);
					DrawArrowHead(PL, PT, C, bSel ? 14.0f : 10.0f, Th);
					DrawRing(PT, bSel ? 17.0f : 13.0f, C, Th);
					DrawLine(PT.X - 22.0f, PT.Y, PT.X - 9.0f, PT.Y, C, Th);
					DrawLine(PT.X + 9.0f, PT.Y, PT.X + 22.0f, PT.Y, C, Th);
					DrawLine(PT.X, PT.Y - 22.0f, PT.X, PT.Y - 9.0f, C, Th);
					DrawLine(PT.X, PT.Y + 9.0f, PT.X, PT.Y + 22.0f, C, Th);
				}
			}
			else if (L->HasMoveOrder())
			{
				FLinearColor C = bSel ? Gold : T->AllyMark;
				C.A = bSel ? 0.95f : 0.5f;
				const float Th = bSel ? 2.2f : 1.3f;

				TArray<FVector> Path;
				L->GetRemainingPath(Path);
				FVector2D Prev = PL;
				FVector2D Last = PL;
				FVector2D BeforeLast = PL;
				for (const FVector& W : Path)
				{
					FVector2D PW;
					if (!ToScreen(W, PW)) { continue; }
					DrawDashed(Prev, PW, C, Th);
					BeforeLast = Prev;
					Last = PW;
					Prev = PW;
				}

				// 终点靶标 + 到达朝向箭头
				const float R = bSel ? 15.0f : 11.0f;
				DrawRing(Last, R, C, Th);
				DrawRect(C, Last.X - 2.5f, Last.Y - 2.5f, 5.0f, 5.0f);
				DrawArrowHead(BeforeLast, Last - (Last - BeforeLast).GetSafeNormal() * R, C, bSel ? 12.0f : 9.0f, Th);

				FVector2D FaceDir = (Last - BeforeLast).GetSafeNormal();
				if (L->HasCustomFacing())
				{
					const float Y = FMath::DegreesToRadians(L->GetDesiredFacingYaw());
					FaceDir = FVector2D(-FMath::Cos(Y), -FMath::Sin(Y)); // 世界 +X = 屏幕左, 世界 +Y = 屏幕上
				}
				if (!FaceDir.IsNearlyZero())
				{
					const float Len = bSel ? 44.0f : 32.0f;
					const FVector2D Tip = Last + FaceDir * (R + Len);
					DrawLine(Last.X + FaceDir.X * R, Last.Y + FaceDir.Y * R, Tip.X, Tip.Y, C, Th + 0.6f);
					DrawArrowHead(Last, Tip, C, bSel ? 11.0f : 8.0f, Th + 0.6f);
				}

				const FString& Tag = L->GetCallsign();
				DrawText(Tag, C, Last.X + R + 4.0f, Last.Y - 18.0f, Font, 0.85f, false);
			}
		}

		// 在等高线地图上叠绘敌我巡逻回路与戒备扇弧
		auto DrawDirectiveLines = [&](const TArray<TObjectPtr<ALegionUnit>>& List, const FLinearColor& BaseCol)
		{
			for (ALegionUnit* L : List)
			{
				if (!L || L->IsWiped()) { continue; }
				FVector2D PL;
				if (!ToScreen(L->GetActorLocation(), PL)) { continue; }
				if (L->GetDirective() == ELegionDirective::Patrol && L->GetPatrolWaypoints().Num() >= 2)
				{
					FLinearColor C = BaseCol;
					C.A = 0.52f;
					const TArray<FVector>& Pts = L->GetPatrolWaypoints();
					for (int32 p = 0; p + 1 < Pts.Num(); ++p)
					{
						FVector2D A, B;
						if (ToScreen(Pts[p], A) && ToScreen(Pts[p + 1], B))
						{
							DrawDashed(A, B, C, 1.3f);
							DrawRing(B, 5.0f, C, 1.2f);
						}
					}
				}
				else if (L->GetDirective() == ELegionDirective::Guard)
				{
					FLinearColor C = BaseCol;
					C.A = 0.60f;
					const float BaseY = L->GetFacingYaw();
					const float R = 22.0f;
					for (int32 s = -3; s < 3; ++s)
					{
						const float R0 = FMath::DegreesToRadians(BaseY + s * 10.0f);
						const float R1 = FMath::DegreesToRadians(BaseY + (s + 1) * 10.0f);
						const FVector2D D0(-FMath::Cos(R0), -FMath::Sin(R0));
						const FVector2D D1(-FMath::Cos(R1), -FMath::Sin(R1));
						DrawLine(PL.X + D0.X * R, PL.Y + D0.Y * R, PL.X + D1.X * R, PL.Y + D1.Y * R, C, 1.5f);
					}
				}
			}
		};
		DrawDirectiveLines(GM->GetPlayerLegions(), FLinearColor(0.22f, 0.85f, 0.72f, 1.0f));
		DrawDirectiveLines(GM->GetEnemyLegions(), Hostile);
	}

	// 番号牌: 大号 Logo + 两行紧凑卡片 + 聚类外扩/迭代排斥防碰撞 + 边缘精准引线
	{
		struct FMapBadgeItem
		{
			ALegionUnit* Unit = nullptr;
			bool bAlly = false;
			bool bSel = false;
			FLinearColor MarkCol = FLinearColor::White;
			FString Name;
			FString Sub;
			FVector2D Anchor = FVector2D::ZeroVector;
			FVector2D Pos = FVector2D::ZeroVector; // 卡片中心
			FVector2D Size = FVector2D::ZeroVector;
			float IconSz = 36.0f;
			float NameH = 0.0f;
			float SubH = 0.0f;
		};

		TArray<FMapBadgeItem> Items;
		auto CollectUnit = [&](ALegionUnit* L)
		{
			if (!L || L->IsWiped()) { return; }
			FVector2D Center;
			if (!ToScreen(L->GetActorLocation(), Center) || !OnScreen(Center, 80.0f)) { return; }

			FMapBadgeItem It;
			It.Unit = L;
			It.bAlly = (L->GetTeam() == ELegionTeam::Player);
			It.bSel = PC->IsLegionSelected(L);
			It.MarkCol = It.bSel ? T->Accent : (It.bAlly ? T->AllyMark : T->EnemyMark);
			It.Name = L->GetCallsign();
			if (It.Name.IsEmpty())
			{
				It.Name = It.bAlly ? ERGalacticMeta::GetBrigadeName(1) : ERGalacticMeta::GetEnemyBrigadeName(1);
			}
			It.Sub = FString::Printf(TEXT("%d / %d 兵"), L->GetAliveCount(), L->GetSoldierCount());
			if (It.bAlly && PC->IsLegionFollowing(L))
			{
				It.Sub += TEXT(" · 跟随");
			}
			else
			{
				const ELegionDirective Dir = L->GetDirective();
				if (L->GetLegionState() == ELegionState::Engaged)
				{
					It.Sub += TEXT(" · 交战");
				}
				else if (Dir != ELegionDirective::Standby && Dir != ELegionDirective::PlayerOrder)
				{
					It.Sub += FString::Printf(TEXT(" · %s"), ERLegionMeta::GetDirectiveName(Dir));
				}
				else if (L->GetAlertness() == ELegionAlertness::Alert)
				{
					It.Sub += TEXT(" · 警戒");
				}
			}

			It.IconSz = It.bSel ? 42.0f : 38.0f;
			float NameW = 0.0f, SubW = 0.0f;
			Canvas->TextSize(Font, It.Name, NameW, It.NameH, 1.32f, 1.32f);
			Canvas->TextSize(Font, It.Sub, SubW, It.SubH, 1.02f, 1.02f);

			constexpr float BarW = 4.0f;
			constexpr float PadX = 9.0f;
			constexpr float PadY = 7.0f;
			constexpr float IconGap = 9.0f;
			const float TextColW = FMath::Max(NameW, SubW);
			const float TextColH = It.NameH + It.SubH + 7.0f;
			const float W = BarW + PadX + (It.IconSz + 4.0f) + IconGap + TextColW + PadX;
			const float H = FMath::Max(It.IconSz + PadY * 2.0f + 4.0f, TextColH + PadY * 2.0f + 4.0f);

			It.Anchor = Center;
			It.Pos = Center;
			It.Size = FVector2D(W, H);
			Items.Add(MoveTemp(It));
		};

		for (ALegionUnit* E : GM->GetEnemyLegions()) { CollectUnit(E); }
		for (ALegionUnit* P : GM->GetPlayerLegions())
		{
			if (P && !PC->IsLegionSelected(P)) { CollectUnit(P); }
		}
		for (ALegionUnit* P : GM->GetPlayerLegions())
		{
			if (P && PC->IsLegionSelected(P)) { CollectUnit(P); }
		}

		// 安全排布区 & 固定 UI 禁区 (避开左上标题、左下兵力卡、右上返回按钮与缩放读数)
		const float Scale = FMath::Max(0.75f, (float)SY / 1080.0f);
		const FBox2D SafeRect(FVector2D(16.0f, 16.0f), FVector2D((float)SX - 16.0f, (float)SY - 16.0f));
		const FBox2D RetRect = GetMapReturnButtonRect(SX, SY);
		const FBox2D Exclusions[] = {
			FBox2D(FVector2D(RetRect.Min.X - 40.0f, RetRect.Min.Y - 12.0f), FVector2D(RetRect.Max.X + 16.0f, RetRect.Max.Y + 42.0f * Scale)),
			FBox2D(FVector2D(0.0f, 0.0f), FVector2D(360.0f * Scale, 170.0f * Scale)),
			FBox2D(FVector2D(0.0f, (float)SY - 150.0f * Scale), FVector2D(310.0f * Scale, (float)SY)),
		};

		auto ClampPos = [&](FMapBadgeItem& It)
		{
			const FVector2D Half = It.Size * 0.5f;
			It.Pos.X = FMath::Clamp(It.Pos.X, SafeRect.Min.X + Half.X, FMath::Max(SafeRect.Min.X + Half.X, SafeRect.Max.X - Half.X));
			It.Pos.Y = FMath::Clamp(It.Pos.Y, SafeRect.Min.Y + Half.Y, FMath::Max(SafeRect.Min.Y + Half.Y, SafeRect.Max.Y - Half.Y));
		};

		// 1. 聚类径向初散: 扎堆兵团先沿相对质心向外轻推, 减少引线交叉
		const int32 N = Items.Num();
		for (int32 i = 0; i < N; ++i)
		{
			FVector2D ClusterSum = FVector2D::ZeroVector;
			int32 ClusterCnt = 0;
			for (int32 j = 0; j < N; ++j)
			{
				if (FVector2D::DistSquared(Items[i].Anchor, Items[j].Anchor) < 180.0 * 180.0)
				{
					ClusterSum += Items[j].Anchor;
					++ClusterCnt;
				}
			}
			if (ClusterCnt > 1)
			{
				const FVector2D Centroid = ClusterSum / (double)ClusterCnt;
				FVector2D Out = Items[i].Anchor - Centroid;
				if (Out.SizeSquared() < 4.0)
				{
					const float Ang = (float)i * 2.39996f;
					Out = FVector2D(FMath::Cos(Ang), FMath::Sin(Ang));
				}
				else
				{
					Out.Normalize();
				}
				Items[i].Pos = Items[i].Anchor + Out * 22.0f;
				ClampPos(Items[i]);
			}
		}

		// 2. 迭代 AABB 排斥松弛 + 柔和回拉弹簧 (保证高密度集群自动优雅散开、零重叠)
		constexpr float GapX = 12.0f;
		constexpr float GapY = 10.0f;
		constexpr int32 TotalIters = 28;
		for (int32 Iter = 0; Iter < TotalIters; ++Iter)
		{
			for (int32 i = 0; i < N; ++i)
			{
				for (int32 j = i + 1; j < N; ++j)
				{
					const double SumW = (Items[i].Size.X + Items[j].Size.X) * 0.5 + GapX;
					const double SumH = (Items[i].Size.Y + Items[j].Size.Y) * 0.5 + GapY;
					const double DX = Items[j].Pos.X - Items[i].Pos.X;
					const double DY = Items[j].Pos.Y - Items[i].Pos.Y;
					const double PenX = SumW - FMath::Abs(DX);
					const double PenY = SumH - FMath::Abs(DY);
					if (PenX > 0.0 && PenY > 0.0)
					{
						// 优先沿穿透更浅的轴分开 (轻微偏好水平/垂直自然扇开)
						if (PenX < PenY * 1.15)
						{
							double Sgn = (FMath::Abs(DX) > 0.5) ? (DX > 0.0 ? 1.0 : -1.0)
								: ((Items[j].Anchor.X >= Items[i].Anchor.X) ? 1.0 : -1.0);
							const double Push = PenX * 0.52;
							Items[i].Pos.X -= Sgn * Push;
							Items[j].Pos.X += Sgn * Push;
						}
						else
						{
							double Sgn = (FMath::Abs(DY) > 0.5) ? (DY > 0.0 ? 1.0 : -1.0)
								: ((Items[j].Anchor.Y >= Items[i].Anchor.Y) ? 1.0 : -1.0);
							const double Push = PenY * 0.52;
							Items[i].Pos.Y -= Sgn * Push;
							Items[j].Pos.Y += Sgn * Push;
						}
					}
				}
			}

			// 避开固定 UI 禁区 + 前段柔和拉回锚点
			const double Spring = (Iter < 18) ? 0.07 : 0.0;
			for (int32 i = 0; i < N; ++i)
			{
				if (Spring > 0.0)
				{
					Items[i].Pos = FMath::Lerp(Items[i].Pos, Items[i].Anchor, Spring);
				}
				const FVector2D Half = Items[i].Size * 0.5f;
				for (const FBox2D& Ex : Exclusions)
				{
					const FVector2D ExC = Ex.GetCenter();
					const FVector2D ExH = Ex.GetExtent();
					const double DX = Items[i].Pos.X - ExC.X;
					const double DY = Items[i].Pos.Y - ExC.Y;
					const double PenX = (Half.X + ExH.X + 8.0) - FMath::Abs(DX);
					const double PenY = (Half.Y + ExH.Y + 8.0) - FMath::Abs(DY);
					if (PenX > 0.0 && PenY > 0.0)
					{
						if (PenX < PenY) { Items[i].Pos.X += (DX >= 0.0 ? 1.0 : -1.0) * PenX; }
						else             { Items[i].Pos.Y += (DY >= 0.0 ? 1.0 : -1.0) * PenY; }
					}
				}
				ClampPos(Items[i]);
			}
		}

		// 3. 零重叠硬兜底: 若极端密集仍有残余重叠, 按螺旋环寻找最近无碰撞空位
		TArray<FBox2D> FinalRects;
		FinalRects.Reserve(N);
		for (int32 i = 0; i < N; ++i)
		{
			auto MakeRect = [&](const FVector2D& CenterPos) -> FBox2D
			{
				return FBox2D(CenterPos - Items[i].Size * 0.5f, CenterPos + Items[i].Size * 0.5f);
			};
			auto HasCollision = [&](const FBox2D& R) -> bool
			{
				const FBox2D PadR(R.Min - FVector2D(4.0, 4.0), R.Max + FVector2D(4.0, 4.0));
				for (const FBox2D& Prev : FinalRects)
				{
					if (PadR.Intersect(Prev)) { return true; }
				}
				for (const FBox2D& Ex : Exclusions)
				{
					if (PadR.Intersect(Ex)) { return true; }
				}
				return false;
			};

			FBox2D Chosen = MakeRect(Items[i].Pos);
			if (HasCollision(Chosen))
			{
				const FVector2D BaseDir = (Items[i].Pos - Items[i].Anchor).GetSafeNormal();
				const float BaseAng = BaseDir.IsNearlyZero() ? 0.0f : FMath::Atan2((float)BaseDir.Y, (float)BaseDir.X);
				bool bFound = false;
				for (float Rad = 30.0f; Rad <= 390.0f && !bFound; Rad += 28.0f)
				{
					for (int32 a = 0; a < 24; ++a)
					{
						const float Ang = BaseAng + ((float)a / 24.0f) * 2.0f * PI;
						FMapBadgeItem Probe = Items[i];
						Probe.Pos = Items[i].Anchor + FVector2D(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad);
						ClampPos(Probe);
						const FBox2D Cand = MakeRect(Probe.Pos);
						if (!HasCollision(Cand))
						{
							Items[i].Pos = Probe.Pos;
							Chosen = Cand;
							bFound = true;
							break;
						}
					}
				}
			}
			FinalRects.Add(Chosen);
		}

		// 4. 分层绘制: 先画真实地图锚点 + 贴边引导线, 最后叠画所有大号 Logo 番号卡
		for (int32 i = 0; i < N; ++i)
		{
			const FMapBadgeItem& It = Items[i];
			const FBox2D& Rect = FinalRects[i];

			// 真实部队锚点 (黑边彩心方块; 选中加外框)
			if (It.bSel)
			{
				DrawRect(It.MarkCol, It.Anchor.X - 6.0f, It.Anchor.Y - 6.0f, 12.0f, 12.0f);
			}
			DrawRect(FLinearColor::Black, It.Anchor.X - 4.5f, It.Anchor.Y - 4.5f, 9.0f, 9.0f);
			DrawRect(It.MarkCol, It.Anchor.X - 3.5f, It.Anchor.Y - 3.5f, 7.0f, 7.0f);

			// 引线从锚点连至卡片最近边缘点 (绝不穿过卡片内部)
			if (!Rect.IsInside(It.Anchor))
			{
				const FVector2D EdgePt(
					FMath::Clamp(It.Anchor.X, Rect.Min.X, Rect.Max.X),
					FMath::Clamp(It.Anchor.Y, Rect.Min.Y, Rect.Max.Y));
				if (FVector2D::DistSquared(EdgePt, It.Anchor) > 16.0)
				{
					FLinearColor LeadShadow(0.01f, 0.01f, 0.02f, 0.72f);
					DrawLine(EdgePt.X, EdgePt.Y, It.Anchor.X, It.Anchor.Y, LeadShadow, 3.2f);
					FLinearColor LeadCol = It.MarkCol;
					LeadCol.A = It.bSel ? 0.95f : 0.78f;
					DrawLine(EdgePt.X, EdgePt.Y, It.Anchor.X, It.Anchor.Y, LeadCol, It.bSel ? 1.8f : 1.3f);
				}
			}
		}

		for (int32 i = 0; i < N; ++i)
		{
			const FMapBadgeItem& It = Items[i];
			const FBox2D& Rect = FinalRects[i];
			const FVector2D Sz = Rect.GetSize();

			constexpr float BarW = 4.0f;
			constexpr float PadX = 9.0f;
			constexpr float IconGap = 9.0f;

			// 暗曜石极简卡片: 在黑白高对比等高线底图上保持清晰, 纯白字 + 错位黑影 + 左侧阵营条
			DrawRect(FLinearColor(0.008f, 0.010f, 0.014f, 0.86f), Rect.Min.X, Rect.Min.Y, Sz.X, Sz.Y);
			DrawRect(It.MarkCol, Rect.Min.X, Rect.Min.Y, BarW, Sz.Y);
			{
				const FLinearColor BorderCol = It.bSel ? T->Accent : FLinearColor(0.92f, 0.92f, 0.90f, 0.22f);
				const float Th = It.bSel ? 1.8f : 1.0f;
				DrawLine(Rect.Min.X, Rect.Min.Y, Rect.Max.X, Rect.Min.Y, BorderCol, Th);
				DrawLine(Rect.Max.X, Rect.Min.Y, Rect.Max.X, Rect.Max.Y, BorderCol, Th);
				DrawLine(Rect.Max.X, Rect.Max.Y, Rect.Min.X, Rect.Max.Y, BorderCol, Th);
				DrawLine(Rect.Min.X, Rect.Max.Y, Rect.Min.X, Rect.Min.Y, BorderCol, Th);
			}

			// 大号部队 Logo (暗曜石内框 + 技能图标占位)
			const float IX = Rect.Min.X + BarW + PadX + 2.0f;
			const float IY = Rect.Min.Y + (Sz.Y - It.IconSz) * 0.5f;
			DrawRect(FLinearColor(0.012f, 0.013f, 0.018f, 0.94f), IX - 2.0f, IY - 2.0f, It.IconSz + 4.0f, It.IconSz + 4.0f);
			if (UTexture2D* LogoTex = GetClassLogoTexture(It.Unit->GetArchetype(), It.bAlly))
			{
				if (LogoTex->GetResource())
				{
					FCanvasTileItem Tile(FVector2D(IX, IY), LogoTex->GetResource(), FVector2D(It.IconSz, It.IconSz), FLinearColor::White);
					Tile.BlendMode = SE_BLEND_Translucent;
					Canvas->DrawItem(Tile);
				}
			}

			// 右侧两行: 纯白错位阴影部队名称 + 兵员数量 + 贴底细血条
			const float TextX = IX + It.IconSz + 2.0f + IconGap;
			const float TextBlockH = It.NameH + It.SubH + 3.0f;
			const float TextTopY = Rect.Min.Y + (Sz.Y - 5.0f - TextBlockH) * 0.5f;
			DrawResonantText(It.Name, FLinearColor(0.99f, 0.99f, 0.98f, It.bAlly ? 1.0f : 0.92f), TextX, TextTopY, Font, 1.32f);
			DrawResonantText(It.Sub, FLinearColor(0.92f, 0.92f, 0.90f, 0.74f), TextX, TextTopY + It.NameH + 3.0f, Font, 1.02f);

			const float HPRatio = FMath::Clamp(It.Unit->GetLegionHP() / FMath::Max(1.0f, It.Unit->GetLegionMaxHP()), 0.0f, 1.0f);
			const float BarX = TextX;
			const float BarWMax = FMath::Max(16.0f, Rect.Max.X - PadX - BarX);
			DrawRect(FLinearColor(0.92f, 0.92f, 0.90f, 0.18f), BarX, Rect.Max.Y - 6.0f, BarWMax, 3.0f);
			DrawRect(It.MarkCol, BarX, Rect.Max.Y - 6.0f, BarWMax * HPRatio, 3.0f);

			StrategicBadgeRects.Add({ It.Unit, Rect });
		}
	}

	// 右上角「返回战场」按钮 + 缩放读数 (无底卡纯白字 + 错位黑影 + 左侧虹彩条)
	{
		const FBox2D BR = GetMapReturnButtonRect(SX, SY);
		float MX = 0.0f, MY = 0.0f;
		const bool bHover = PC->GetMousePosition(MX, MY) && BR.IsInside(FVector2D(MX, MY));
		const FVector2D Sz = BR.GetSize();

		const FString Txt = TEXT("返回战场");
		const float BtnScale = 1.85f;
		float TW = 0.0f, TH = 0.0f;
		Canvas->TextSize(Font, Txt, TW, TH, BtnScale, BtnScale);

		const float PrismW = 3.0f;
		const float TextX = BR.Max.X - TW;
		const float TextY = BR.Min.Y + (Sz.Y - TH) * 0.5f;
		const float PrismX = TextX - 14.0f;
		const float S3 = TH / 3.0f;
		DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.80f), PrismX + 1.5f, TextY + 1.5f, PrismW, TH);
		DrawRect(T->PrismStart, PrismX, TextY, PrismW, S3 + 1.0f);
		DrawRect(T->PrismMid, PrismX, TextY + S3, PrismW, S3 + 1.0f);
		DrawRect(T->PrismEnd, PrismX, TextY + 2.0f * S3, PrismW, TH - 2.0f * S3);

		DrawResonantText(Txt, bHover ? FLinearColor(1.0f, 1.0f, 1.0f, 1.0f) : FLinearColor(0.99f, 0.99f, 0.98f, 0.88f),
			TextX, TextY, Font, BtnScale, FVector2D(2.2f, 2.8f), 0.90f);
		if (bHover)
		{
			DrawLine(TextX, TextY + TH + 2.0f, TextX + TW, TextY + TH + 2.0f, FLinearColor(0.99f, 0.99f, 0.98f, 0.90f), 1.0f);
		}

		const bool bPaused = GM->GetTacticalTimeMode() == ELegionTimeMode::Paused;
		const FString ZoomTxt = FString::Printf(TEXT("缩放 %.1f 倍  ·  %s"), View.Zoom,
			bPaused ? TEXT("战场已暂停 · 命令在返回战场后执行") : TEXT("兵团正在执行命令"));
		float ZW = 0.0f, ZH = 0.0f;
		Canvas->TextSize(Font, ZoomTxt, ZW, ZH, 1.05f, 1.05f);
		DrawResonantText(ZoomTxt, FLinearColor(0.99f, 0.99f, 0.98f, 0.72f), BR.Max.X - ZW, BR.Max.Y + 8.0f, Font, 1.05f);
	}
}

