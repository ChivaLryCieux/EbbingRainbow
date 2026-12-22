#include "UI/Visor/ERVisor.h"

#include "BatchedElements.h"
#include "CanvasItem.h"
#include "CanvasTypes.h"
#include "Engine/Canvas.h"
#include "EngineFontServices.h"
#include "Fonts/FontCache.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GlobalRenderResources.h"

namespace
{
	/** 解析抗锯齿羽化宽度（屏幕像素）：1.15px 可彻底消除倾斜/曲线锯齿且保持刀锋锐度 */
	constexpr float VisorAAWidth = 1.15f;
	/** 曲面细分步长（平面设计空间像素） */
	constexpr float VisorSubdivideStep = 10.f;
	/** 单段直线最大细分段数 */
	constexpr int32 VisorMaxLineSegs = 64;

	void AddTri(TArray<FCanvasUVTri>& Tris,
		const FVector2D& P0, const FLinearColor& C0,
		const FVector2D& P1, const FLinearColor& C1,
		const FVector2D& P2, const FLinearColor& C2)
	{
		FCanvasUVTri Tri;
		Tri.V0_Pos = P0; Tri.V0_UV = FVector2D(0.5f, 0.5f); Tri.V0_Color = C0;
		Tri.V1_Pos = P1; Tri.V1_UV = FVector2D(0.5f, 0.5f); Tri.V1_Color = C1;
		Tri.V2_Pos = P2; Tri.V2_UV = FVector2D(0.5f, 0.5f); Tri.V2_Color = C2;
		Tris.Add(Tri);
	}

	void AddQuad(TArray<FCanvasUVTri>& Tris,
		const FVector2D& P0, const FLinearColor& C0,
		const FVector2D& P1, const FLinearColor& C1,
		const FVector2D& P2, const FLinearColor& C2,
		const FVector2D& P3, const FLinearColor& C3)
	{
		AddTri(Tris, P0, C0, P1, C1, P2, C2);
		AddTri(Tris, P0, C0, P2, C2, P3, C3);
	}

	void FlushTris(UCanvas* Canvas, TArray<FCanvasUVTri>& Tris)
	{
		if (!Canvas || Tris.Num() == 0)
		{
			return;
		}
		FCanvasTriangleItem Item(Tris, GWhiteTexture);
		Item.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Item);
	}

	/** 计算折线某一点的单位左法线斜接向量与斜接比例 */
	void ComputeMiter(const FVector2D& PrevDir, const FVector2D& NextDir, float MaxMiter, FVector2D& OutNormal, float& OutScale)
	{
		const FVector2D N0(-PrevDir.Y, PrevDir.X);
		const FVector2D N1(-NextDir.Y, NextDir.X);
		FVector2D Avg = N0 + N1;
		const float LenSq = Avg.SizeSquared();
		if (LenSq < 1e-4f)
		{
			OutNormal = N0;
			OutScale = 1.f;
			return;
		}
		Avg /= FMath::Sqrt(LenSq);
		const float CosHalf = FVector2D::DotProduct(Avg, N0);
		OutNormal = Avg;
		OutScale = FMath::Min(1.f / FMath::Max(0.25f, CosHalf), MaxMiter);
	}

	/** 确定屏幕坐标 (Y 向下) 封闭环的带符号面积，> 0 为顺时针 */
	double SignedArea(const TArray<FVector2D>& Loop)
	{
		double Area = 0.0;
		const int32 N = Loop.Num();
		for (int32 I = 0; I < N; ++I)
		{
			const FVector2D& A = Loop[I];
			const FVector2D& B = Loop[(I + 1) % N];
			Area += A.X * B.Y - B.X * A.Y;
		}
		return Area;
	}

	int32 MeasureTextPixels(FCharacterList& CharList, const FString& Str, EFontFallback Fallback, float Scale)
	{
		float Width = 0.f;
		FCharacterEntry PrevEntry;
		bool bHasPrev = false;
		for (int32 I = 0; I < Str.Len(); ++I)
		{
			const TCHAR Ch = Str[I];
			if (Ch == TEXT('\n'))
			{
				break;
			}
			const FCharacterEntry Entry = CharList.GetCharacter(Ch, Fallback);
			const bool bSpace = !Entry.Valid || FChar::IsWhitespace(Ch);
			if (!bSpace && bHasPrev)
			{
				Width += float(CharList.GetKerning(PrevEntry, Entry));
			}
			Width += Entry.Valid ? float(Entry.XAdvance) : 0.f;
			PrevEntry = Entry;
			bHasPrev = Entry.Valid;
		}
		return FMath::RoundToInt(Width * Scale);
	}
}

void ERVisor::FBatch::Flush(UCanvas* Canvas)
{
	if (!Canvas || PendingTris.IsEmpty())
	{
		return;
	}
	FlushTris(Canvas, PendingTris);
	PendingTris.Reset();
}

void ERVisor::FView::Setup(float W, float H, float S, float Strength)
{
	Center = FVector2D(W * 0.5f, H * 0.5f);
	Half = FVector2D(FMath::Max(1.f, W * 0.5f), FMath::Max(1.f, H * 0.5f));
	Scale = S;

	const float K = FMath::Max(0.f, Strength);
	// 凹面罩主弯曲：温和克制、无死区，让四个角落优雅包覆而中心完全平直
	CurveY = 0.088f * K;
	// 宽高比平衡：保证 16:9 / 21:9 / 16:10 下像素剪切对称，右上角雷达不斜向压扁
	const float AspectSq = FMath::Clamp(float((Half.Y * Half.Y) / (Half.X * Half.X)), 0.20f, 1.0f);
	CurveX = CurveY * AspectSq;
}

FVector2D ERVisor::FView::Map(const FVector2D& P) const
{
	if (!IsActive())
	{
		return P;
	}
	const float NX = float((P.X - Center.X) / Half.X);
	const float NY = float((P.Y - Center.Y) / Half.Y);
	const float SX = 1.f + CurveX * Weight(FMath::Abs(NY));
	const float SY = 1.f + CurveY * Weight(FMath::Abs(NX));
	return FVector2D(Center.X + Half.X * NX * SX, Center.Y + Half.Y * NY * SY);
}

void ERVisor::FView::Jacobian(const FVector2D& P, FVector2D& OutX, FVector2D& OutY) const
{
	if (!IsActive())
	{
		OutX = FVector2D(1.f, 0.f);
		OutY = FVector2D(0.f, 1.f);
		return;
	}
	const float NX = float((P.X - Center.X) / Half.X);
	const float NY = float((P.Y - Center.Y) / Half.Y);
	const float AX = FMath::Abs(NX);
	const float AY = FMath::Abs(NY);
	const float SignX = NX >= 0.f ? 1.f : -1.f;
	const float SignY = NY >= 0.f ? 1.f : -1.f;
	const float SX = 1.f + CurveX * Weight(AY);
	const float SY = 1.f + CurveY * Weight(AX);
	const float dSX_dNY = CurveX * WeightDeriv(AY) * SignY;
	const float dSY_dNX = CurveY * WeightDeriv(AX) * SignX;

	const float Aspect = float(Half.X / Half.Y);
	const float InvAspect = float(Half.Y / Half.X);
	OutX = FVector2D(SX, NY * dSY_dNX * InvAspect);
	OutY = FVector2D(NX * dSX_dNY * Aspect, SY);
}

float ERVisor::FView::ThicknessAt(const FVector2D& P) const
{
	if (!IsActive())
	{
		return 1.f;
	}
	FVector2D JX, JY;
	Jacobian(P, JX, JY);
	return FMath::Clamp((float(JX.Size()) + float(JY.Size())) * 0.5f, 0.92f, 1.18f);
}

bool ERVisor::FView::IsFlatBox(const FVector2D& A, const FVector2D& B) const
{
	if (!IsActive())
	{
		return true;
	}
	const float MaxNX = FMath::Max(FMath::Abs(float((A.X - Center.X) / Half.X)), FMath::Abs(float((B.X - Center.X) / Half.X)));
	const float MaxNY = FMath::Max(FMath::Abs(float((A.Y - Center.Y) / Half.Y)), FMath::Abs(float((B.Y - Center.Y) / Half.Y)));
	return (CurveY * Weight(MaxNX) < 1e-4f) && (CurveX * Weight(MaxNY) < 1e-4f);
}

FERVisorPainter::FERVisorPainter(UCanvas* InCanvas, const ERVisor::FView& InView, bool bInAllowWarp, ERVisor::FBatch* InBatch)
	: Canvas(InCanvas)
	, View(InView)
	, bAllowWarp(bInAllowWarp)
	, Batch(InBatch)
{
}

void FERVisorPainter::SetLocalDiscWarp(const FVector2D& InFlatCenter, float InRadius, float InRadialScale, float InTaper)
{
	if (!bAllowWarp || !View.IsActive())
	{
		bHasLocalDisc = false;
		return;
	}
	bHasLocalDisc = true;
	LocalDiscCenter = InFlatCenter;
	LocalDiscMappedCenter = View.Map(InFlatCenter);
	LocalDiscRadius = FMath::Max(1.f, InRadius);
	LocalDiscRadialScale = InRadialScale;
	LocalDiscTaper = InTaper;

	// 使用屏幕归一化方向：无论 16:9 还是 21:9 超宽屏，角落雷达长轴均自然贴合凹面罩圆角切线
	const FVector2D NormDir(
		(InFlatCenter.X - View.Center.X) / View.Half.X,
		(InFlatCenter.Y - View.Center.Y) / View.Half.Y);
	LocalDiscRadDir = NormDir.GetSafeNormal(1e-4f);
	if (LocalDiscRadDir.IsNearlyZero())
	{
		LocalDiscRadDir = FVector2D(1.f, 0.f);
	}
	LocalDiscTanDir = FVector2D(-LocalDiscRadDir.Y, LocalDiscRadDir.X);
}

FVector2D FERVisorPainter::MapPoint(const FVector2D& P) const
{
	if (bHasLocalDisc)
	{
		const FVector2D D = P - LocalDiscCenter;
		const float dR = float(FVector2D::DotProduct(D, LocalDiscRadDir));
		const float dT = float(FVector2D::DotProduct(D, LocalDiscTanDir));
		// 球面面罩正透视：外缘（右上角，离眼睛更近）略微放大，内缘（左下，更远）略微缩小
		const float PerspScale = FMath::Clamp(1.f + LocalDiscTaper * (dR / LocalDiscRadius), 0.85f, 1.18f);
		return LocalDiscMappedCenter + LocalDiscRadDir * (dR * LocalDiscRadialScale * PerspScale)
			+ LocalDiscTanDir * (dT * PerspScale);
	}
	return IsWarpEnabled() ? View.Map(P) : P;
}

FLinearColor FERVisorPainter::ShadowOf(const FLinearColor& C, float Mult)
{
	return FLinearColor(0.f, 0.f, 0.f, FMath::Clamp(C.A * Mult, 0.f, 0.92f));
}

FVector2D FERVisorPainter::MeasureText(const FString& Str, const FSlateFontInfo& Font)
{
	if (Str.IsEmpty())
	{
		return FVector2D::ZeroVector;
	}
	if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
	{
		return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Str, Font);
	}
	return FVector2D(float(Str.Len()) * float(Font.Size), float(Font.Size));
}

void FERVisorPainter::SubdividePath(const TArray<FVector2D>& InPts, const TArray<FLinearColor>* InCols, bool bClosed,
	const FVector2D& Offset, TArray<FVector2D>& OutMapped, TArray<FVector2D>& OutFlat, TArray<FLinearColor>& OutCols) const
{
	OutMapped.Reset();
	OutFlat.Reset();
	OutCols.Reset();

	const int32 Count = InPts.Num();
	if (Count < 2)
	{
		return;
	}
	const bool bWarp = IsWarpEnabled();
	const int32 SegCount = bClosed ? Count : (Count - 1);

	for (int32 I = 0; I < SegCount; ++I)
	{
		const int32 J = (I + 1) % Count;
		const FVector2D A = InPts[I] + Offset;
		const FVector2D B = InPts[J] + Offset;
		const float Len = float(FVector2D::Distance(A, B));
		const int32 Steps = bWarp ? FMath::Clamp(FMath::CeilToInt(Len / VisorSubdivideStep), 1, VisorMaxLineSegs) : 1;

		const FLinearColor CA = InCols ? (*InCols)[I] : FLinearColor::White;
		const FLinearColor CB = InCols ? (*InCols)[J] : FLinearColor::White;

		for (int32 K = 0; K < Steps; ++K)
		{
			const float T = float(K) / float(Steps);
			const FVector2D Flat = FMath::Lerp(A, B, T);
			if (OutFlat.Num() > 0 && FVector2D::DistSquared(OutFlat.Last(), Flat) < 1e-3f)
			{
				continue;
			}
			OutFlat.Add(Flat);
			OutMapped.Add(MapPoint(Flat));
			if (InCols)
			{
				OutCols.Add(FMath::Lerp(CA, CB, T));
			}
		}
	}

	if (!bClosed)
	{
		const FVector2D EndFlat = InPts[Count - 1] + Offset;
		if (OutFlat.Num() == 0 || FVector2D::DistSquared(OutFlat.Last(), EndFlat) >= 1e-3f)
		{
			OutFlat.Add(EndFlat);
			OutMapped.Add(MapPoint(EndFlat));
			if (InCols)
			{
				OutCols.Add((*InCols)[Count - 1]);
			}
		}
	}
	else if (OutFlat.Num() > 2 && FVector2D::DistSquared(OutFlat.Last(), OutFlat[0]) < 1e-3f)
	{
		OutFlat.Pop(EAllowShrinking::No);
		OutMapped.Pop(EAllowShrinking::No);
		if (InCols && OutCols.Num() > 0)
		{
			OutCols.Pop(EAllowShrinking::No);
		}
	}
}

void FERVisorPainter::EmitRibbon(const TArray<FVector2D>& InFlatPts, const TArray<FLinearColor>* InCols,
	const FLinearColor& UniformColor, float Thickness, bool bClosed, const FVector2D& Offset, bool bShadowPass)
{
	if (!Canvas || InFlatPts.Num() < 2 || Thickness <= 0.02f)
	{
		return;
	}
	if (!bShadowPass && !InCols && UniformColor.A <= 0.002f)
	{
		return;
	}

	TArray<FVector2D> LocalMapped, LocalFlat;
	TArray<FLinearColor> LocalCols;
	TArray<FVector2D>& Mapped = Batch ? Batch->Mapped : LocalMapped;
	TArray<FVector2D>& Flat = Batch ? Batch->Flat : LocalFlat;
	TArray<FLinearColor>& Cols = Batch ? Batch->Cols : LocalCols;
	SubdividePath(InFlatPts, InCols, bClosed, Offset, Mapped, Flat, Cols);
	const int32 N = Mapped.Num();
	if (N < (bClosed ? 3 : 2))
	{
		return;
	}

	// 计算每段单位切线
	const int32 NumSegs = bClosed ? N : (N - 1);
	TArray<FVector2D> LocalSegDirs;
	TArray<FVector2D>& SegDirs = Batch ? Batch->SegDirs : LocalSegDirs;
	SegDirs.Reset();
	SegDirs.Reserve(NumSegs);
	for (int32 I = 0; I < NumSegs; ++I)
	{
		const FVector2D D = Mapped[(I + 1) % N] - Mapped[I];
		SegDirs.Add(D.GetSafeNormal(1e-4f));
	}

	// 每顶点法线、斜接倍率、局部线宽与色彩
	using FStation = ERVisor::FBatch::FStationScratch;
	TArray<FStation> LocalSt;
	TArray<FStation>& St = Batch ? Batch->Stations : LocalSt;
	St.SetNum(N, EAllowShrinking::No);

	const float AA = VisorAAWidth;
	bool bAnyCore = false;
	for (int32 I = 0; I < N; ++I)
	{
		FVector2D PrevD, NextD;
		if (bClosed)
		{
			PrevD = SegDirs[(I - 1 + N) % N];
			NextD = SegDirs[I];
		}
		else if (I == 0)
		{
			PrevD = NextD = SegDirs[0];
		}
		else if (I == N - 1)
		{
			PrevD = NextD = SegDirs[N - 2];
		}
		else
		{
			PrevD = SegDirs[I - 1];
			NextD = SegDirs[I];
		}

		FVector2D MiterN;
		float MiterScale;
		ComputeMiter(PrevD, NextD, 2.25f, MiterN, MiterScale);

		const float LocalT = FMath::Max(0.2f, LocalThickness(Flat[I], Thickness));
		float CoreHalf = 0.f;
		float OuterHalf = 0.f;
		float AlphaMul = 1.f;
		if (LocalT >= AA)
		{
			CoreHalf = (LocalT - AA) * 0.5f;
			OuterHalf = (LocalT + AA) * 0.5f;
			bAnyCore = true;
		}
		else
		{
			// 能量守恒细线：宽度不低于 AA，按积分覆盖度调节峰值不透明度，避免移动/倾斜闪烁
			OuterHalf = (LocalT + AA) * 0.5f;
			AlphaMul = FMath::Clamp(LocalT / FMath::Max(0.01f, OuterHalf), 0.f, 1.f);
		}

		FLinearColor BaseCol = InCols ? Cols[I] : UniformColor;
		if (bShadowPass)
		{
			BaseCol = ShadowOf(BaseCol);
		}
		BaseCol.A *= AlphaMul;

		St[I].Pos = Mapped[I];
		St[I].MiterN = MiterN;
		St[I].MiterScale = MiterScale;
		St[I].CoreHalf = CoreHalf;
		St[I].OuterHalf = OuterHalf;
		St[I].Col = BaseCol;
		St[I].EdgeCol = TransparentOf(BaseCol);
	}

	TArray<FCanvasUVTri> LocalTris;
	TArray<FCanvasUVTri>& Tris = Batch ? Batch->PendingTris : LocalTris;
	Tris.Reserve(Tris.Num() + NumSegs * 6 + 8);

	for (int32 I = 0; I < NumSegs; ++I)
	{
		const FStation& A = St[I];
		const FStation& B = St[(I + 1) % N];

		const FVector2D AOutL = A.Pos + A.MiterN * (A.OuterHalf * A.MiterScale);
		const FVector2D AOutR = A.Pos - A.MiterN * (A.OuterHalf * A.MiterScale);
		const FVector2D BOutL = B.Pos + B.MiterN * (B.OuterHalf * B.MiterScale);
		const FVector2D BOutR = B.Pos - B.MiterN * (B.OuterHalf * B.MiterScale);

		if (bAnyCore)
		{
			const FVector2D ACrL = A.Pos + A.MiterN * (A.CoreHalf * A.MiterScale);
			const FVector2D ACrR = A.Pos - A.MiterN * (A.CoreHalf * A.MiterScale);
			const FVector2D BCrL = B.Pos + B.MiterN * (B.CoreHalf * B.MiterScale);
			const FVector2D BCrR = B.Pos - B.MiterN * (B.CoreHalf * B.MiterScale);

			// 左羽化带 + 实心核心 + 右羽化带（相邻段共享顶点，无双重叠加）
			AddQuad(Tris, AOutL, A.EdgeCol, BOutL, B.EdgeCol, BCrL, B.Col, ACrL, A.Col);
			AddQuad(Tris, ACrL, A.Col, BCrL, B.Col, BCrR, B.Col, ACrR, A.Col);
			AddQuad(Tris, ACrR, A.Col, BCrR, B.Col, BOutR, B.EdgeCol, AOutR, A.EdgeCol);
		}
		else
		{
			AddQuad(Tris, AOutL, A.EdgeCol, BOutL, B.EdgeCol, B.Pos, B.Col, A.Pos, A.Col);
			AddQuad(Tris, A.Pos, A.Col, B.Pos, B.Col, BOutR, B.EdgeCol, AOutR, A.EdgeCol);
		}
	}

	// 开放线条端点增加半像素渐变封口，防止斜向截断毛刺
	if (!bClosed)
	{
		const float CapLen = AA * 0.5f;
		auto EmitCap = [&](const FStation& S, const FVector2D& OutDir)
		{
			const FVector2D Tip = S.Pos + OutDir * CapLen;
			const FVector2D TipL = Tip + S.MiterN * (S.OuterHalf * S.MiterScale);
			const FVector2D TipR = Tip - S.MiterN * (S.OuterHalf * S.MiterScale);
			const FVector2D BaseOutL = S.Pos + S.MiterN * (S.OuterHalf * S.MiterScale);
			const FVector2D BaseOutR = S.Pos - S.MiterN * (S.OuterHalf * S.MiterScale);
			if (bAnyCore)
			{
				const FVector2D BaseCrL = S.Pos + S.MiterN * (S.CoreHalf * S.MiterScale);
				const FVector2D BaseCrR = S.Pos - S.MiterN * (S.CoreHalf * S.MiterScale);
				const FVector2D TipCrL = Tip + S.MiterN * (S.CoreHalf * S.MiterScale);
				const FVector2D TipCrR = Tip - S.MiterN * (S.CoreHalf * S.MiterScale);
				AddQuad(Tris, BaseOutL, S.EdgeCol, TipL, S.EdgeCol, TipCrL, S.EdgeCol, BaseCrL, S.Col);
				AddQuad(Tris, BaseCrL, S.Col, TipCrL, S.EdgeCol, TipCrR, S.EdgeCol, BaseCrR, S.Col);
				AddQuad(Tris, BaseCrR, S.Col, TipCrR, S.EdgeCol, TipR, S.EdgeCol, BaseOutR, S.EdgeCol);
			}
			else
			{
				AddQuad(Tris, BaseOutL, S.EdgeCol, TipL, S.EdgeCol, Tip, S.EdgeCol, S.Pos, S.Col);
				AddQuad(Tris, S.Pos, S.Col, Tip, S.EdgeCol, TipR, S.EdgeCol, BaseOutR, S.EdgeCol);
			}
		};
		EmitCap(St[0], -SegDirs[0]);
		EmitCap(St[N - 1], SegDirs[NumSegs - 1]);
	}

	if (!Batch)
	{
		FlushTris(Canvas, Tris);
	}
}

void FERVisorPainter::EmitRectAA(const FVector2D& Pos, const FVector2D& Size, const FLinearColor& Color, const FVector2D& Offset)
{
	if (!Canvas || Size.X <= 0.05f || Size.Y <= 0.05f || Color.A <= 0.002f)
	{
		return;
	}
	const bool bWarp = IsWarpEnabled();
	const int32 NX = bWarp ? FMath::Clamp(FMath::CeilToInt(float(Size.X) / VisorSubdivideStep), 1, VisorMaxLineSegs) : 1;
	const float W = float(Size.X);
	const float H = float(Size.Y);
	const float AA = VisorAAWidth;
	const float InX = FMath::Min(AA * 0.40f, W * 0.42f);
	const float InY = FMath::Min(AA * 0.40f, H * 0.42f);
	const float OutX = AA * 0.60f;
	const float OutY = AA * 0.60f;
	const FLinearColor EdgeCol = TransparentOf(Color);

	// 沿水平方向细分生成无自交弯曲条带：即使曲度大于条高（如细长血条）也绝不翻折
	const float X0 = float(Pos.X + Offset.X);
	const float Y0 = float(Pos.Y + Offset.Y);
	const float X1 = X0 + W;
	const float Y1 = Y0 + H;

	using FColPts = ERVisor::FBatch::FColPtsScratch;
	TArray<FColPts> LocalCols;
	TArray<FColPts>& Cols = Batch ? Batch->ColPts : LocalCols;
	Cols.SetNum(NX + 1, EAllowShrinking::No);
	for (int32 I = 0; I <= NX; ++I)
	{
		const float T = float(I) / float(NX);
		const float X = FMath::Lerp(X0, X1, T);
		const float XIn = FMath::Lerp(X0 + InX, X1 - InX, T);
		Cols[I].TopOut = MapPoint(FVector2D(X, Y0 - OutY));
		Cols[I].TopIn  = MapPoint(FVector2D(XIn, Y0 + InY));
		Cols[I].BotIn  = MapPoint(FVector2D(XIn, Y1 - InY));
		Cols[I].BotOut = MapPoint(FVector2D(X, Y1 + OutY));
	}

	TArray<FCanvasUVTri> LocalTris;
	TArray<FCanvasUVTri>& Tris = Batch ? Batch->PendingTris : LocalTris;
	Tris.Reserve(Tris.Num() + NX * 6 + 12);

	for (int32 I = 0; I < NX; ++I)
	{
		const FColPts& A = Cols[I];
		const FColPts& B = Cols[I + 1];
		AddQuad(Tris, A.TopOut, EdgeCol, B.TopOut, EdgeCol, B.TopIn, Color, A.TopIn, Color);
		AddQuad(Tris, A.TopIn, Color, B.TopIn, Color, B.BotIn, Color, A.BotIn, Color);
		AddQuad(Tris, A.BotIn, Color, B.BotIn, Color, B.BotOut, EdgeCol, A.BotOut, EdgeCol);
	}

	// 左右端帽（与顶部/底部角点平滑衔接）
	const FVector2D LTopOut = MapPoint(FVector2D(X0 - OutX, Y0 - OutY));
	const FVector2D LBotOut = MapPoint(FVector2D(X0 - OutX, Y1 + OutY));
	const FVector2D RTopOut = MapPoint(FVector2D(X1 + OutX, Y0 - OutY));
	const FVector2D RBotOut = MapPoint(FVector2D(X1 + OutX, Y1 + OutY));

	AddQuad(Tris, LTopOut, EdgeCol, Cols[0].TopOut, EdgeCol, Cols[0].TopIn, Color, LTopOut, EdgeCol);
	AddQuad(Tris, LTopOut, EdgeCol, Cols[0].TopIn, Color, Cols[0].BotIn, Color, LBotOut, EdgeCol);
	AddQuad(Tris, Cols[0].BotIn, Color, Cols[0].BotOut, EdgeCol, LBotOut, EdgeCol, Cols[0].BotIn, Color);

	AddQuad(Tris, Cols[NX].TopOut, EdgeCol, RTopOut, EdgeCol, RTopOut, EdgeCol, Cols[NX].TopIn, Color);
	AddQuad(Tris, Cols[NX].TopIn, Color, RTopOut, EdgeCol, RBotOut, EdgeCol, Cols[NX].BotIn, Color);
	AddQuad(Tris, Cols[NX].BotIn, Color, RBotOut, EdgeCol, Cols[NX].BotOut, EdgeCol, Cols[NX].BotIn, Color);

	if (!Batch)
	{
		FlushTris(Canvas, Tris);
	}
}

void FERVisorPainter::EmitConvexPolyAA(const TArray<FVector2D>& FlatVerts, const FLinearColor& Color, const FVector2D& Offset)
{
	if (!Canvas || FlatVerts.Num() < 3 || Color.A <= 0.002f)
	{
		return;
	}

	TArray<FVector2D> LocalMapped, LocalFlat;
	TArray<FLinearColor> LocalDummyCols;
	TArray<FVector2D>& Mapped = Batch ? Batch->Mapped : LocalMapped;
	TArray<FVector2D>& Flat = Batch ? Batch->Flat : LocalFlat;
	TArray<FLinearColor>& DummyCols = Batch ? Batch->Cols : LocalDummyCols;
	SubdividePath(FlatVerts, nullptr, true, Offset, Mapped, Flat, DummyCols);
	const int32 N = Mapped.Num();
	if (N < 3)
	{
		return;
	}

	const double Area = SignedArea(Mapped);
	if (FMath::Abs(Area) < 0.05)
	{
		return;
	}
	const float Orient = (Area > 0.0) ? 1.f : -1.f; // 屏幕 Y 向下，顺时针外法线 = (T.Y, -T.X)

	FVector2D Center = FVector2D::ZeroVector;
	for (const FVector2D& P : Mapped)
	{
		Center += P;
	}
	Center /= float(N);

	float MinDistToCenter = TNumericLimits<float>::Max();
	for (const FVector2D& P : Mapped)
	{
		MinDistToCenter = FMath::Min(MinDistToCenter, float(FVector2D::Distance(P, Center)));
	}
	const float AA = VisorAAWidth;
	const float InAmt = FMath::Min(AA * 0.40f, MinDistToCenter * 0.45f);
	const float OutAmt = AA * 0.60f;

	TArray<FVector2D> LocalInner, LocalOuter;
	TArray<FVector2D>& Inner = Batch ? Batch->Inner : LocalInner;
	TArray<FVector2D>& Outer = Batch ? Batch->Outer : LocalOuter;
	Inner.SetNum(N, EAllowShrinking::No);
	Outer.SetNum(N, EAllowShrinking::No);
	for (int32 I = 0; I < N; ++I)
	{
		const FVector2D& Prev = Mapped[(I - 1 + N) % N];
		const FVector2D& Curr = Mapped[I];
		const FVector2D& Next = Mapped[(I + 1) % N];
		const FVector2D D0 = (Curr - Prev).GetSafeNormal(1e-4f);
		const FVector2D D1 = (Next - Curr).GetSafeNormal(1e-4f);
		const FVector2D Out0(D0.Y * Orient, -D0.X * Orient);
		const FVector2D Out1(D1.Y * Orient, -D1.X * Orient);
		FVector2D Avg = Out0 + Out1;
		const float LenSq = Avg.SizeSquared();
		float Scale = 1.f;
		if (LenSq > 1e-4f)
		{
			Avg /= FMath::Sqrt(LenSq);
			Scale = FMath::Min(1.f / FMath::Max(0.30f, float(FVector2D::DotProduct(Avg, Out0))), 2.2f);
		}
		else
		{
			Avg = Out0;
		}
		Inner[I] = Curr - Avg * (InAmt * Scale);
		Outer[I] = Curr + Avg * (OutAmt * Scale);
	}

	const FLinearColor EdgeCol = TransparentOf(Color);
	TArray<FCanvasUVTri> LocalTris;
	TArray<FCanvasUVTri>& Tris = Batch ? Batch->PendingTris : LocalTris;
	Tris.Reserve(Tris.Num() + N * 3);
	for (int32 I = 0; I < N; ++I)
	{
		const int32 J = (I + 1) % N;
		AddTri(Tris, Center, Color, Inner[I], Color, Inner[J], Color);
		AddQuad(Tris, Inner[I], Color, Outer[I], EdgeCol, Outer[J], EdgeCol, Inner[J], Color);
	}
	if (!Batch)
	{
		FlushTris(Canvas, Tris);
	}
}

void FERVisorPainter::Line(const FVector2D& A, const FVector2D& B, const FLinearColor& Color, float Thickness, bool bShadow)
{
	if (!Canvas)
	{
		return;
	}
	TArray<FVector2D> LocalPts;
	TArray<FVector2D>& Pts = Batch ? Batch->TempPts : LocalPts;
	Pts.Reset();
	Pts.Add(A);
	Pts.Add(B);
	if (bShadow)
	{
		EmitRibbon(Pts, nullptr, Color, Thickness, false, ShadowOffset(), true);
	}
	EmitRibbon(Pts, nullptr, Color, Thickness, false, FVector2D::ZeroVector, false);
}

void FERVisorPainter::LineGradient(const FVector2D& A, const FVector2D& B, const FLinearColor& ColorA, const FLinearColor& ColorB,
	float Thickness, bool bShadow)
{
	if (!Canvas)
	{
		return;
	}
	TArray<FVector2D> LocalPts;
	TArray<FLinearColor> LocalCols;
	TArray<FVector2D>& Pts = Batch ? Batch->TempPts : LocalPts;
	TArray<FLinearColor>& Cols = Batch ? Batch->TempCols : LocalCols;
	Pts.Reset();
	Pts.Add(A);
	Pts.Add(B);
	Cols.Reset();
	Cols.Add(ColorA);
	Cols.Add(ColorB);
	if (bShadow)
	{
		EmitRibbon(Pts, &Cols, FLinearColor::White, Thickness, false, ShadowOffset(), true);
	}
	EmitRibbon(Pts, &Cols, FLinearColor::White, Thickness, false, FVector2D::ZeroVector, false);
}

void FERVisorPainter::Polyline(const TArray<FVector2D>& Points, const FLinearColor& Color, float Thickness, bool bClosed, bool bShadow)
{
	if (!Canvas || Points.Num() < 2)
	{
		return;
	}
	if (bShadow)
	{
		EmitRibbon(Points, nullptr, Color, Thickness, bClosed, ShadowOffset(), true);
	}
	EmitRibbon(Points, nullptr, Color, Thickness, bClosed, FVector2D::ZeroVector, false);
}

void FERVisorPainter::PolylineGradient(const TArray<FVector2D>& Points, const TArray<FLinearColor>& Colors, float Thickness,
	bool bClosed, bool bShadow)
{
	if (!Canvas || Points.Num() < 2 || Colors.Num() != Points.Num())
	{
		return;
	}
	if (bShadow)
	{
		EmitRibbon(Points, &Colors, FLinearColor::White, Thickness, bClosed, ShadowOffset(), true);
	}
	EmitRibbon(Points, &Colors, FLinearColor::White, Thickness, bClosed, FVector2D::ZeroVector, false);
}

void FERVisorPainter::BoxOutline(const FVector2D& Pos, const FVector2D& Size, const FLinearColor& Color, float Thickness, bool bShadow)
{
	if (!Canvas || Size.X <= 0.f || Size.Y <= 0.f)
	{
		return;
	}
	TArray<FVector2D> LocalLoop;
	TArray<FVector2D>& Loop = Batch ? Batch->TempPts : LocalLoop;
	Loop.Reset();
	Loop.Add(Pos);
	Loop.Add(FVector2D(Pos.X + Size.X, Pos.Y));
	Loop.Add(FVector2D(Pos.X + Size.X, Pos.Y + Size.Y));
	Loop.Add(FVector2D(Pos.X, Pos.Y + Size.Y));
	Polyline(Loop, Color, Thickness, true, bShadow);
}

void FERVisorPainter::Rect(const FVector2D& Pos, const FVector2D& Size, const FLinearColor& Color, bool bShadow)
{
	if (!Canvas || Size.X <= 0.05f || Size.Y <= 0.05f)
	{
		return;
	}
	if (bShadow)
	{
		EmitRectAA(Pos, Size, ShadowOf(Color), ShadowOffset());
	}
	EmitRectAA(Pos, Size, Color, FVector2D::ZeroVector);
}

void FERVisorPainter::Triangle(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FLinearColor& Color, bool bShadow)
{
	TArray<FVector2D> LocalVerts;
	TArray<FVector2D>& Verts = Batch ? Batch->TempPts : LocalVerts;
	Verts.Reset();
	Verts.Add(A);
	Verts.Add(B);
	Verts.Add(C);
	ConvexPolygon(Verts, Color, bShadow);
}

void FERVisorPainter::Diamond(const FVector2D& Center, float Radius, const FLinearColor& Color, float Thickness, bool bFilled, bool bShadow)
{
	if (!Canvas || Radius <= 0.05f)
	{
		return;
	}
	TArray<FVector2D> LocalLoop;
	TArray<FVector2D>& Loop = Batch ? Batch->TempPts : LocalLoop;
	Loop.Reset();
	Loop.Add(FVector2D(Center.X, Center.Y - Radius));
	Loop.Add(FVector2D(Center.X + Radius, Center.Y));
	Loop.Add(FVector2D(Center.X, Center.Y + Radius));
	Loop.Add(FVector2D(Center.X - Radius, Center.Y));
	if (bFilled)
	{
		ConvexPolygon(Loop, Color, bShadow);
	}
	else
	{
		Polyline(Loop, Color, Thickness, true, bShadow);
	}
}

void FERVisorPainter::ConvexPolygon(const TArray<FVector2D>& FlatVerts, const FLinearColor& Color, bool bShadow)
{
	if (!Canvas || FlatVerts.Num() < 3)
	{
		return;
	}
	if (bShadow)
	{
		EmitConvexPolyAA(FlatVerts, ShadowOf(Color), ShadowOffset());
	}
	EmitConvexPolyAA(FlatVerts, Color, FVector2D::ZeroVector);
}

void FERVisorPainter::Arc(const FVector2D& Center, float Radius, float StartDeg, float EndDeg, const FLinearColor& Color,
	float Thickness, int32 Segments, bool bShadow)
{
	if (!Canvas || Radius <= 0.05f)
	{
		return;
	}
	const float Sweep = FMath::Abs(EndDeg - StartDeg);
	if (Sweep < 0.1f)
	{
		return;
	}
	const bool bClosed = Sweep >= 359.5f;
	const int32 AutoSegs = FMath::Clamp(FMath::CeilToInt(Sweep / 3.5f), 6, 128);
	const int32 Segs = Segments > 0 ? FMath::Max(Segments, AutoSegs) : AutoSegs;

	const int32 PtCount = bClosed ? Segs : (Segs + 1);
	TArray<FVector2D> LocalPts;
	TArray<FVector2D>& Pts = Batch ? Batch->TempPts : LocalPts;
	Pts.Reset();
	Pts.Reserve(PtCount);
	for (int32 I = 0; I < PtCount; ++I)
	{
		const float Deg = FMath::Lerp(StartDeg, EndDeg, float(I) / float(Segs));
		const float Rad = FMath::DegreesToRadians(Deg);
		Pts.Add(Center + FVector2D(FMath::Cos(Rad), FMath::Sin(Rad)) * Radius);
	}
	Polyline(Pts, Color, Thickness, bClosed, bShadow);
}

void FERVisorPainter::ArcGradient(const FVector2D& Center, float Radius, float StartDeg, float EndDeg,
	const FLinearColor& ColorStart, const FLinearColor& ColorMid, const FLinearColor& ColorEnd,
	float Thickness, int32 Segments, bool bShadow)
{
	if (!Canvas || Radius <= 0.05f)
	{
		return;
	}
	const float Sweep = FMath::Abs(EndDeg - StartDeg);
	if (Sweep < 0.1f)
	{
		return;
	}
	const int32 AutoSegs = FMath::Clamp(FMath::CeilToInt(Sweep / 3.0f), 8, 128);
	const int32 Segs = Segments > 0 ? FMath::Max(Segments, AutoSegs) : AutoSegs;

	TArray<FVector2D> LocalPts;
	TArray<FLinearColor> LocalCols;
	TArray<FVector2D>& Pts = Batch ? Batch->TempPts : LocalPts;
	TArray<FLinearColor>& Cols = Batch ? Batch->TempCols : LocalCols;
	Pts.Reset();
	Cols.Reset();
	Pts.Reserve(Segs + 1);
	Cols.Reserve(Segs + 1);
	for (int32 I = 0; I <= Segs; ++I)
	{
		const float T = float(I) / float(Segs);
		const float Deg = FMath::Lerp(StartDeg, EndDeg, T);
		const float Rad = FMath::DegreesToRadians(Deg);
		Pts.Add(Center + FVector2D(FMath::Cos(Rad), FMath::Sin(Rad)) * Radius);
		Cols.Add(T < 0.5f ? FMath::Lerp(ColorStart, ColorMid, T * 2.f) : FMath::Lerp(ColorMid, ColorEnd, (T - 0.5f) * 2.f));
	}
	PolylineGradient(Pts, Cols, Thickness, false, bShadow);
}

bool FERVisorPainter::EmitCurvedText(const FString& Str, const FVector2D& Anchor, const FSlateFontInfo& Font,
	const FLinearColor& Color, EERVisorAlign Align, bool bShadow) const
{
	if (!Canvas || !Canvas->Canvas || !FEngineFontServices::IsInitialized())
	{
		return false;
	}
	TSharedPtr<FSlateFontCache> FontCache = FEngineFontServices::Get().GetFontCache();
	if (!FontCache.IsValid())
	{
		return false;
	}

	// 精确 2x 超采样：配合 UE5 Slate 字形图集的 SF_Bilinear（无 Mipmap）形成 2x2 盒滤波，
	// 既保留锋利笔画又消除曲线旋转文字的锯齿与抖动；超大字号自身图集足够高清，用 1x。
	const int32 Oversample = (Font.Size <= 42.f) ? 2 : 1;
	const float InvOS = 1.f / float(Oversample);
	FSlateFontInfo HiFont = Font;
	HiFont.Size = FMath::Clamp(float(Font.Size) * float(Oversample), 8.f, 128.f);

	FCharacterList& CharList = FontCache->GetCharacterList(HiFont, 1.f);
	const float MaxHeight = float(CharList.GetMaxHeight()) * InvOS;
	const float TotalWidth = float(MeasureTextPixels(CharList, Str, HiFont.FontFallback, InvOS));

	float AlignOffset = 0.f;
	if (Align == EERVisorAlign::Center)
	{
		AlignOffset = -TotalWidth * 0.5f;
	}
	else if (Align == EERVisorAlign::Right)
	{
		AlignOffset = -TotalWidth;
	}

	FCanvas* Raw = Canvas->Canvas;
	const FHitProxyId HitProxyId = Raw->GetHitProxyId();
	const FVector2D ShOff = ShadowOffset();
	const FLinearColor ShCol = ShadowOf(Color, 0.88f);

	// 预收集有效字形，便于阴影层先绘制、正文层后绘制且只切一次纹理批次
	struct FGlyphQuad
	{
		FVector2D TL, TR, BL, BR;
		float U0, V0, U1, V1;
		uint32 TexIdx;
		FTextureResource* FontTex;
		ESimpleElementBlendMode Blend;
	};
	TArray<FGlyphQuad> Quads;
	Quads.Reserve(Str.Len());

	float LineX = 0.f;
	FCharacterEntry PrevEntry;
	bool bHasPrev = false;
	for (int32 I = 0; I < Str.Len(); ++I)
	{
		const TCHAR Ch = Str[I];
		if (Ch == TEXT('\n'))
		{
			break;
		}
		const FCharacterEntry Entry = CharList.GetCharacter(Ch, HiFont.FontFallback);
		const bool bSpace = !Entry.Valid || FChar::IsWhitespace(Ch);
		if (!bSpace && bHasPrev)
		{
			LineX += float(CharList.GetKerning(PrevEntry, Entry));
		}

		if (!bSpace && Entry.USize > 0 && Entry.VSize > 0)
		{
			ISlateFontTexture* SlateFontTex = FontCache->GetFontTexture(Entry.TextureIndex);
			FTextureResource* FontTex = SlateFontTex ? SlateFontTex->GetEngineTexture() : nullptr;
			if (FontTex && FontTex->GetSizeX() > 0 && FontTex->GetSizeY() > 0)
			{
				const float InvTexW = 1.f / float(FontTex->GetSizeX());
				const float InvTexH = 1.f / float(FontTex->GetSizeY());
				const float InvBitmapScale = 1.f / FMath::Max(0.01f, Entry.BitmapRenderScale);
				const float Scale = InvOS;

				const float GX = float(Anchor.X) + AlignOffset + (LineX + float(Entry.HorizontalOffset)) * Scale;
				const float GY = float(Anchor.Y) - float(Entry.VerticalOffset) * Scale
					+ (float(Entry.GlobalDescender) * Scale + MaxHeight) * InvBitmapScale;
				const float GW = float(Entry.USize) * Scale * Entry.BitmapRenderScale;
				const float GH = float(Entry.VSize) * Scale * Entry.BitmapRenderScale;

				const ESlateFontAtlasContentType ContentType = SlateFontTex->GetContentType();
				FGlyphQuad Q;
				Q.TL = FVector2D(GX, GY);
				Q.TR = FVector2D(GX + GW, GY);
				Q.BL = FVector2D(GX, GY + GH);
				Q.BR = FVector2D(GX + GW, GY + GH);
				Q.U0 = float(Entry.StartU) * InvTexW;
				Q.V0 = float(Entry.StartV) * InvTexH;
				Q.U1 = float(Entry.StartU + Entry.USize) * InvTexW;
				Q.V1 = float(Entry.StartV + Entry.VSize) * InvTexH;
				Q.TexIdx = Entry.TextureIndex;
				Q.FontTex = FontTex;
				Q.Blend = (ContentType == ESlateFontAtlasContentType::Color) ? SE_BLEND_Translucent : SE_BLEND_TranslucentAlphaOnly;
				Quads.Add(Q);
			}
		}

		if (Entry.Valid)
		{
			LineX += float(Entry.XAdvance);
		}
		PrevEntry = Entry;
		bHasPrev = Entry.Valid;
	}

	if (Quads.Num() == 0)
	{
		return false;
	}

	auto EmitPass = [&](const FVector2D& Offset, const FLinearColor& PassColor)
	{
		if (PassColor.A <= 0.002f)
		{
			return;
		}
		FBatchedElements* Batch = nullptr;
		FTextureResource* LastTex = nullptr;
		ESimpleElementBlendMode LastBlend = SE_BLEND_TranslucentAlphaOnly;

		for (const FGlyphQuad& Q : Quads)
		{
			const FLinearColor DrawCol = (Q.Blend == SE_BLEND_Translucent) ? FLinearColor(1.f, 1.f, 1.f, PassColor.A) : PassColor;
			if (!Batch || Q.FontTex != LastTex || Q.Blend != LastBlend)
			{
				LastTex = Q.FontTex;
				LastBlend = Q.Blend;
				Batch = Raw->GetBatchedElements(FCanvas::ET_Triangle, nullptr, Q.FontTex, Q.Blend, FDepthFieldGlowInfo(), false);
				if (!Batch)
				{
					continue;
				}
				Batch->ReserveVertices(4 * Quads.Num());
				Batch->ReserveTriangles(2 * Quads.Num(), Q.FontTex, Q.Blend);
			}

			// 逐字形四个角直接映射到面罩曲面，任意长文本均严丝合缝贴合弧度且无跳变
			const FVector2D P00 = MapPoint(Q.TL + Offset);
			const FVector2D P10 = MapPoint(Q.TR + Offset);
			const FVector2D P01 = MapPoint(Q.BL + Offset);
			const FVector2D P11 = MapPoint(Q.BR + Offset);

			const int32 V00 = Batch->AddVertexf(FVector4f(float(P00.X), float(P00.Y), 0.f, 1.f), FVector2f(Q.U0, Q.V0), DrawCol, HitProxyId);
			const int32 V10 = Batch->AddVertexf(FVector4f(float(P10.X), float(P10.Y), 0.f, 1.f), FVector2f(Q.U1, Q.V0), DrawCol, HitProxyId);
			const int32 V01 = Batch->AddVertexf(FVector4f(float(P01.X), float(P01.Y), 0.f, 1.f), FVector2f(Q.U0, Q.V1), DrawCol, HitProxyId);
			const int32 V11 = Batch->AddVertexf(FVector4f(float(P11.X), float(P11.Y), 0.f, 1.f), FVector2f(Q.U1, Q.V1), DrawCol, HitProxyId);

			Batch->AddTriangle(V00, V10, V11, Q.FontTex, Q.Blend);
			Batch->AddTriangle(V00, V11, V01, Q.FontTex, Q.Blend);
		}
	};

	if (bShadow)
	{
		EmitPass(ShOff, ShCol);
	}
	EmitPass(FVector2D::ZeroVector, Color);
	return true;
}

void FERVisorPainter::Text(const FString& Str, const FVector2D& Anchor, const FSlateFontInfo& Font, const FLinearColor& Color,
	EERVisorAlign Align, bool bShadow)
{
	if (!Canvas || !Canvas->Canvas || Str.IsEmpty())
	{
		return;
	}
	// 先刷出已合批的白色矢量图元，确保文字始终按调用顺序叠加在面板/底框之上。
	FlushBatch();

	if (IsWarpEnabled() && EmitCurvedText(Str, Anchor, Font, Color, Align, bShadow))
	{
		return;
	}

	// 平面 / Bypass 路径或 FontCache 未就绪（如 -nullrhi）：整数像素对齐原生绘制
	const FVector2D Size = (Align == EERVisorAlign::Left) ? FVector2D::ZeroVector : MeasureText(Str, Font);
	const float ShiftX = (Align == EERVisorAlign::Center) ? (-Size.X * 0.5f) : (Align == EERVisorAlign::Right ? -Size.X : 0.f);
	const FVector2D DrawPos(FMath::RoundToFloat(float(Anchor.X) + ShiftX), FMath::RoundToFloat(float(Anchor.Y)));

	FCanvasTextItem Item(MapPoint(DrawPos), FText::FromString(Str), Font, Color);
	Item.Scale = FVector2D(1.f, 1.f);
	if (bShadow)
	{
		Item.EnableShadow(ShadowOf(Color, 0.88f), ShadowOffset());
	}
	Canvas->DrawItem(Item);
}
