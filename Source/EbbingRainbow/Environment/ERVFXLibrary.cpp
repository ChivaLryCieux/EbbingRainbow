#include "Environment/ERVFXLibrary.h"
#include "Core/ERAssetCatalog.h"
#include "Engine/World.h"
#include "Environment/ERVFXSubsystem.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceArrayFloat.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

namespace
{
	const FName GlitchBeamTag(TEXT("ERVFX.GlitchBeam"));
	const FName UnifiedTag(TEXT("ERVFX.Unified"));
	const FName VarCenters(TEXT("User.Centers"));
	const FName VarAxes(TEXT("User.Axes"));
	const FName VarStyle(TEXT("User.Style"));
	const FName VarControl(TEXT("User.Control"));

	bool ToPrismEnum(EERVFXPrimitive Primitive, EERPrism& OutPrism)
	{
		switch (Primitive)
		{
		case EERVFXPrimitive::Pyre:       OutPrism = EERPrism::Pyre; return true;
		case EERVFXPrimitive::Aurum:      OutPrism = EERPrism::Aurum; return true;
		case EERVFXPrimitive::Mirage:     OutPrism = EERPrism::Mirage; return true;
		case EERVFXPrimitive::Aureole:    OutPrism = EERPrism::Aureole; return true;
		case EERVFXPrimitive::Helix:      OutPrism = EERPrism::Helix; return true;
		case EERVFXPrimitive::Lance:      OutPrism = EERPrism::Lance; return true;
		case EERVFXPrimitive::Cinders:    OutPrism = EERPrism::Cinders; return true;
		case EERVFXPrimitive::Petals:     OutPrism = EERPrism::Petals; return true;
		case EERVFXPrimitive::Distortion: OutPrism = EERPrism::Distortion; return true;
		case EERVFXPrimitive::Detonation: OutPrism = EERPrism::Detonation; return true;
		case EERVFXPrimitive::Plume:      OutPrism = EERPrism::Plume; return true;
		case EERVFXPrimitive::GlitchBeam:
		default:
			return false;
		}
	}

	/** Push unified tri-tone palette and dynamics control via zero-MID CustomPrimitiveData + User.Control. */
	void ApplyUnifiedControlAndPalette(UNiagaraComponent* Batch, const FERVFXParams& Params)
	{
		if (!IsValid(Batch))
		{
			return;
		}
		const FERVFXPaletteColors Triad = Params.ResolvePaletteColors();
		const float OverrideWeight = Params.HasColorOverride() ? 1.f : 0.f;
		const float Irid = Params.Iridescence >= 0.f
			? FMath::Clamp(Params.Iridescence, 0.f, 1.f)
			: FMath::Clamp(Triad.Dark.A, 0.f, 1.f);
		const float Polarity = FMath::Clamp(Params.Polarity, -1.f, 1.f);
		const float Progress = Params.Progress;
		const float Gain = FMath::Max(0.f, Params.Gain);
		const float Mode = FMath::Max(0.f, Params.Mode);

		// Slot 0 (indices 0..3): Primary RGB + OverrideWeight (compatible with M_Zipline InstanceTint).
		Batch->SetCustomPrimitiveDataVector4(0, FVector4(Triad.Primary.R, Triad.Primary.G, Triad.Primary.B, OverrideWeight));
		// Slot 1 (indices 4..7): Incandescent Core RGB + Iridescence weight.
		Batch->SetCustomPrimitiveDataVector4(4, FVector4(Triad.Core.R, Triad.Core.G, Triad.Core.B, Irid));
		// Slot 2 (indices 8..11): Shadow / Smoke / Obsidian Dark RGB + Polarity (-1..+1).
		Batch->SetCustomPrimitiveDataVector4(8, FVector4(Triad.Dark.R, Triad.Dark.G, Triad.Dark.B, Polarity));
		// Slot 3 (indices 12..15): Progress, Gain, Mode, SeedOffset.
		Batch->SetCustomPrimitiveDataVector4(12, FVector4(Progress, Gain, Mode, Params.SeedOffset));

		// Also mirror dynamics into Niagara User.Control (safe no-op on systems without User.Control).
		Batch->SetVariableLinearColor(VarControl, FLinearColor(Progress, Polarity, Mode, Params.SeedOffset));
	}

	void BuildPlaneBasis(const FVector& Normal, const FVector& PreferredRef, FVector& OutX, FVector& OutY)
	{
		const FVector N = Normal.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		FVector Projected = FVector::VectorPlaneProject(PreferredRef, N);
		if (Projected.SizeSquared() > 1e-6)
		{
			OutX = Projected.GetSafeNormal();
			OutY = (N ^ OutX).GetSafeNormal();
		}
		else
		{
			N.FindBestAxisVectors(OutX, OutY);
		}
	}

	bool UpdateGlitchBeamInternal(UNiagaraComponent* Batch, const TArray<FERPrismSprite>& Sprites, const FERVFXParams& Params)
	{
		if (!IsValid(Batch) || !Batch->GetAsset()
			|| !FMath::IsFinite(Params.WidthCm) || Params.WidthCm <= 0.f
			|| !FMath::IsFinite(Params.Gain) || !FMath::IsFinite(Params.Jitter) || !FMath::IsFinite(Params.Tempo))
		{
			return false;
		}
		if (Sprites.IsEmpty())
		{
			Batch->DeactivateImmediate();
			return true;
		}

		TArray<FVector> Centers, Axes;
		Centers.Reserve(Sprites.Num());
		Axes.Reserve(Sprites.Num());
		FBox Bounds(ForceInit);
		const double HalfW = FMath::Max(60.0, double(Params.WidthCm) * 0.75);
		for (const FERPrismSprite& Sprite : Sprites)
		{
			if (Sprite.Center.ContainsNaN() || Sprite.Axis.ContainsNaN() || Sprite.Axis.IsNearlyZero())
			{
				return false;
			}
			Centers.Add(Sprite.Center);
			Axes.Add(Sprite.Axis);
			const FVector HalfAxis = Sprite.Axis * 0.5;
			Bounds += Sprite.Center - HalfAxis;
			Bounds += Sprite.Center + HalfAxis;
		}

		const auto* Positions = UNiagaraFunctionLibrary::GetDataInterface<UNiagaraDataInterfaceArrayPosition>(Batch, VarCenters);
		if (!Positions)
		{
			return false;
		}
		const bool bWasActive = Batch->IsActive();
		const bool bCountChanged = Positions->GetArrayReference().Num() != Centers.Num();
		Batch->SetSystemFixedBounds(Bounds.ExpandBy(HalfW));

		const FLinearColor Style(
			FMath::Clamp(Params.Jitter, 0.f, 2.f),
			FMath::Clamp(Params.Tempo, 0.f, 3.f),
			FMath::Clamp(Params.Gain, 0.f, 5.f),
			FMath::Clamp(Params.WidthCm / 144.f, 0.35f, 1.8f));
		Batch->SetVariableLinearColor(VarStyle, Style);
		ApplyUnifiedControlAndPalette(Batch, Params);

		using FArrays = UNiagaraDataInterfaceArrayFunctionLibrary;
		FArrays::SetNiagaraArrayPosition(Batch, VarCenters, Centers);
		FArrays::SetNiagaraArrayVector(Batch, VarAxes, Axes);
		if (!bWasActive)
		{
			Batch->Activate(true);
		}
		else if (bCountChanged)
		{
			Batch->ReinitializeSystem();
		}
		return true;
	}
}

FLinearColor FERVFXParams::ResolveTint() const
{
	return UERVFXLibrary::ResolvePaletteColor(Palette, CustomTint);
}

FERVFXPaletteColors FERVFXParams::ResolvePaletteColors() const
{
	FERVFXPaletteColors Triad = UERVFXLibrary::ResolvePaletteTriad(Palette, CustomTint);
	if (Palette == EERVFXPalette::Custom && bUseCustomTriad)
	{
		Triad.Core = CustomCore;
		Triad.Primary = CustomTint;
		Triad.Dark = CustomDark;
	}
	return Triad;
}

bool FERVFXParams::HasColorOverride() const
{
	if (Palette == EERVFXPalette::Default)
	{
		return false;
	}
	if (Palette == EERVFXPalette::Monochrome)
	{
		return false;
	}
	if (Palette == EERVFXPalette::Custom)
	{
		return bUseCustomTriad || !CustomTint.Equals(FLinearColor::White, 1e-3f);
	}
	return true;
}

bool FERVFXHandle::IsValid() const
{
	return NumValidComponents() > 0;
}

int32 FERVFXHandle::NumValidComponents() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<UNiagaraComponent>& Comp : Components)
	{
		if (Comp.IsValid())
		{
			++Count;
		}
	}
	return Count;
}

int32 FERVFXHandle::NumActiveComponents() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<UNiagaraComponent>& Comp : Components)
	{
		if (Comp.IsValid() && Comp->IsActive())
		{
			++Count;
		}
	}
	return Count;
}

FString UERVFXLibrary::ResolvePrimitiveAssetPath(EERVFXPrimitive Primitive)
{
	if (Primitive == EERVFXPrimitive::GlitchBeam)
	{
		return TEXT("/Game/Orbital/VFX/NS_Zipline.NS_Zipline");
	}
	EERPrism Prism = EERPrism::Pyre;
	if (ToPrismEnum(Primitive, Prism))
	{
		const FString Key = StaticEnum<EERPrism>()->GetNameStringByValue(static_cast<int64>(Prism));
		return FString::Printf(TEXT("/Game/EbbingRainbow/VFX/Prism/NS_%s.NS_%s"), *Key, *Key);
	}
	return FString();
}

FLinearColor UERVFXLibrary::ResolvePaletteColor(EERVFXPalette Palette, FLinearColor CustomTint)
{
	return ResolvePaletteTriad(Palette, CustomTint).Primary;
}

FERVFXPaletteColors UERVFXLibrary::ResolvePaletteTriad(EERVFXPalette Palette, FLinearColor CustomTint)
{
	FERVFXPaletteColors Out;
	switch (Palette)
	{
	case EERVFXPalette::Custom:
		Out.Primary = CustomTint;
		Out.Core = FLinearColor(
			FMath::Lerp(CustomTint.R, 1.0f, 0.72f),
			FMath::Lerp(CustomTint.G, 1.0f, 0.72f),
			FMath::Lerp(CustomTint.B, 1.0f, 0.72f), 1.f);
		Out.Dark = FLinearColor(CustomTint.R * 0.08f, CustomTint.G * 0.08f, CustomTint.B * 0.08f, 0.f);
		return Out;
	case EERVFXPalette::SanctumGold:
		Out.Core    = FLinearColor(1.00f, 0.95f, 0.78f, 1.f);
		Out.Primary = FLinearColor(1.00f, 0.70f, 0.22f, 1.f);
		Out.Dark    = FLinearColor(0.06f, 0.035f, 0.012f, 0.18f);
		return Out;
	case EERVFXPalette::EbbingPrism:
		Out.Core    = FLinearColor(1.00f, 0.98f, 0.95f, 1.f);
		Out.Primary = FLinearColor(0.86f, 0.90f, 0.98f, 1.f);
		Out.Dark    = FLinearColor(0.014f, 0.014f, 0.022f, 1.00f);
		return Out;
	case EERVFXPalette::VolcanicAmber:
		Out.Core    = FLinearColor(1.00f, 0.88f, 0.52f, 1.f);
		Out.Primary = FLinearColor(1.00f, 0.34f, 0.06f, 1.f);
		Out.Dark    = FLinearColor(0.055f, 0.018f, 0.012f, 0.00f);
		return Out;
	case EERVFXPalette::GlacierCyan:
		Out.Core    = FLinearColor(0.88f, 0.98f, 1.00f, 1.f);
		Out.Primary = FLinearColor(0.24f, 0.82f, 1.00f, 1.f);
		Out.Dark    = FLinearColor(0.015f, 0.042f, 0.075f, 0.28f);
		return Out;
	case EERVFXPalette::VoidViolet:
		Out.Core    = FLinearColor(0.95f, 0.80f, 1.00f, 1.f);
		Out.Primary = FLinearColor(0.68f, 0.20f, 1.00f, 1.f);
		Out.Dark    = FLinearColor(0.024f, 0.008f, 0.052f, 0.45f);
		return Out;
	case EERVFXPalette::AlertCrimson:
		Out.Core    = FLinearColor(1.00f, 0.82f, 0.66f, 1.f);
		Out.Primary = FLinearColor(1.00f, 0.12f, 0.05f, 1.f);
		Out.Dark    = FLinearColor(0.065f, 0.008f, 0.008f, 0.00f);
		return Out;
	case EERVFXPalette::Monochrome:
		Out.Core    = FLinearColor(1.00f, 1.00f, 1.00f, 1.f);
		Out.Primary = FLinearColor(0.84f, 0.86f, 0.90f, 1.f);
		Out.Dark    = FLinearColor(0.012f, 0.012f, 0.016f, 0.00f);
		return Out;
	case EERVFXPalette::Default:
	default:
		Out.Core    = FLinearColor(1.00f, 0.96f, 0.88f, 1.f);
		Out.Primary = FLinearColor::White;
		Out.Dark    = FLinearColor(0.03f, 0.025f, 0.04f, 0.00f);
		return Out;
	}
}

TArray<FERPrismSprite> UERVFXLibrary::MakePoint(FVector Center, float HeightCm, FVector Direction)
{
	const FVector Dir = Direction.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	return {{Center, Dir * FMath::Max(0.1f, HeightCm)}};
}

TArray<FERPrismSprite> UERVFXLibrary::MakeSegment(FVector Start, FVector End)
{
	const FVector Axis = End - Start;
	if (Axis.IsNearlyZero())
	{
		return {};
	}
	return {{(Start + End) * 0.5, Axis}};
}

TArray<FERPrismSprite> UERVFXLibrary::MakePolyline(const TArray<FVector>& Points, bool bClosed)
{
	TArray<FERPrismSprite> Result;
	const int32 N = Points.Num();
	if (N < 2)
	{
		return Result;
	}
	const int32 SegmentCount = bClosed ? N : (N - 1);
	Result.Reserve(SegmentCount);
	for (int32 I = 0; I < SegmentCount; ++I)
	{
		const FVector& A = Points[I];
		const FVector& B = Points[(I + 1) % N];
		const FVector Axis = B - A;
		if (!Axis.IsNearlyZero())
		{
			Result.Add({(A + B) * 0.5, Axis});
		}
	}
	return Result;
}

TArray<FERPrismSprite> UERVFXLibrary::MakeNetwork(
	const TArray<FVector>& Vertices,
	const TArray<int32>& EdgeFromIndices,
	const TArray<int32>& EdgeToIndices)
{
	TArray<FERPrismSprite> Result;
	const int32 EdgeCount = FMath::Min(EdgeFromIndices.Num(), EdgeToIndices.Num());
	Result.Reserve(EdgeCount);
	for (int32 I = 0; I < EdgeCount; ++I)
	{
		const int32 A = EdgeFromIndices[I];
		const int32 B = EdgeToIndices[I];
		if (!Vertices.IsValidIndex(A) || !Vertices.IsValidIndex(B))
		{
			continue;
		}
		const FVector Axis = Vertices[B] - Vertices[A];
		if (!Axis.IsNearlyZero())
		{
			Result.Add({(Vertices[A] + Vertices[B]) * 0.5, Axis});
		}
	}
	return Result;
}

TArray<FERPrismSprite> UERVFXLibrary::MakeRing(
	FVector Center,
	FVector Normal,
	float RadiusCm,
	int32 SegmentCount,
	bool bTangential,
	float AxialHeightCm)
{
	TArray<FERPrismSprite> Result;
	const int32 N = FMath::Clamp(SegmentCount, 3, 256);
	const double R = FMath::Max(1.0, double(RadiusCm));
	const FVector AxisN = Normal.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	FVector Right, Forward;
	BuildPlaneBasis(AxisN, FVector::ForwardVector, Right, Forward);

	TArray<FVector> RingPts;
	RingPts.Reserve(N);
	for (int32 I = 0; I < N; ++I)
	{
		const double Angle = UE_DOUBLE_TWO_PI * double(I) / double(N);
		RingPts.Add(Center + (Right * FMath::Cos(Angle) + Forward * FMath::Sin(Angle)) * R);
	}
	if (bTangential)
	{
		return MakePolyline(RingPts, true);
	}
	const FVector SpriteAxis = AxisN * FMath::Max(0.1f, AxialHeightCm);
	Result.Reserve(N);
	for (const FVector& P : RingPts)
	{
		Result.Add({P, SpriteAxis});
	}
	return Result;
}

TArray<FERPrismSprite> UERVFXLibrary::MakeArc(
	FVector Center,
	FVector Normal,
	FVector ReferenceDir,
	float RadiusCm,
	float StartAngleDeg,
	float EndAngleDeg,
	int32 SegmentCount,
	bool bTangential,
	float AxialHeightCm)
{
	TArray<FERPrismSprite> Result;
	const int32 N = FMath::Clamp(SegmentCount, 1, 256);
	const double R = FMath::Max(1.0, double(RadiusCm));
	const FVector AxisN = Normal.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	FVector Right, Forward;
	BuildPlaneBasis(AxisN, ReferenceDir, Right, Forward);

	const double StartRad = FMath::DegreesToRadians(double(StartAngleDeg));
	const double EndRad = FMath::DegreesToRadians(double(EndAngleDeg));
	TArray<FVector> ArcPts;
	ArcPts.Reserve(N + 1);
	for (int32 I = 0; I <= N; ++I)
	{
		const double Alpha = double(I) / double(N);
		const double Angle = FMath::Lerp(StartRad, EndRad, Alpha);
		ArcPts.Add(Center + (Right * FMath::Cos(Angle) + Forward * FMath::Sin(Angle)) * R);
	}
	if (bTangential)
	{
		return MakePolyline(ArcPts, false);
	}
	const FVector SpriteAxis = AxisN * FMath::Max(0.1f, AxialHeightCm);
	Result.Reserve(ArcPts.Num());
	for (const FVector& P : ArcPts)
	{
		Result.Add({P, SpriteAxis});
	}
	return Result;
}

TArray<FERPrismSprite> UERVFXLibrary::MakeCylinderShell(
	FVector Center,
	FVector Axis,
	float RadiusCm,
	float HeightCm,
	int32 StrandCount)
{
	return MakeRing(Center, Axis, RadiusCm, FMath::Clamp(StrandCount, 3, 256), false, FMath::Max(1.f, HeightCm));
}

TArray<FERPrismSprite> UERVFXLibrary::MakeRadialBurst(
	FVector Center,
	int32 Count,
	float MinRadiusCm,
	float MaxRadiusCm,
	float MinLengthCm,
	float MaxLengthCm,
	int32 Seed)
{
	TArray<FERPrismSprite> Result;
	const int32 N = FMath::Clamp(Count, 1, 256);
	const float LoR = FMath::Max(0.f, MinRadiusCm);
	const float HiR = FMath::Max(LoR, MaxRadiusCm);
	const float LoL = FMath::Max(0.1f, MinLengthCm);
	const float HiL = FMath::Max(LoL, MaxLengthCm);
	FRandomStream Stream(Seed);
	Result.Reserve(N);
	for (int32 I = 0; I < N; ++I)
	{
		const FVector Dir = Stream.VRand();
		const FVector Offset = Dir * Stream.FRandRange(LoR, HiR);
		const FVector SpriteAxis = Dir * Stream.FRandRange(LoL, HiL);
		Result.Add({Center + Offset, SpriteAxis});
	}
	return Result;
}

TArray<FERPrismSprite> UERVFXLibrary::MakeCone(
	FVector Origin,
	FVector Direction,
	float LengthCm,
	float HalfAngleDeg,
	int32 Count,
	float MinSpriteLengthCm,
	float MaxSpriteLengthCm,
	int32 Seed)
{
	TArray<FERPrismSprite> Result;
	const int32 N = FMath::Clamp(Count, 1, 256);
	const FVector Forward = Direction.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	const float ConeRad = FMath::DegreesToRadians(FMath::Clamp(HalfAngleDeg, 1.f, 89.f));
	const float Len = FMath::Max(1.f, LengthCm);
	const float LoL = FMath::Max(0.5f, MinSpriteLengthCm);
	const float HiL = FMath::Max(LoL, MaxSpriteLengthCm);
	FRandomStream Stream(Seed);
	Result.Reserve(N);
	for (int32 I = 0; I < N; ++I)
	{
		const FVector Ray = Stream.VRandCone(Forward, ConeRad);
		const float Dist = Stream.FRandRange(0.12f * Len, Len);
		const float SpriteLen = Stream.FRandRange(LoL, HiL);
		Result.Add({Origin + Ray * Dist, Ray * SpriteLen});
	}
	return Result;
}

TArray<FERPrismSprite> UERVFXLibrary::MakeBoxVolume(
	FVector Center,
	FVector HalfExtentsCm,
	FVector Axis,
	int32 Count,
	float MinHeightCm,
	float MaxHeightCm,
	int32 Seed)
{
	TArray<FERPrismSprite> Result;
	const int32 N = FMath::Clamp(Count, 1, 256);
	const FVector Dir = Axis.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	const FVector Ext(
		FMath::Max(1.0, FMath::Abs(HalfExtentsCm.X)),
		FMath::Max(1.0, FMath::Abs(HalfExtentsCm.Y)),
		FMath::Max(1.0, FMath::Abs(HalfExtentsCm.Z)));
	const float LoH = FMath::Max(1.f, MinHeightCm);
	const float HiH = FMath::Max(LoH, MaxHeightCm);
	FRandomStream Stream(Seed);
	Result.Reserve(N);
	for (int32 I = 0; I < N; ++I)
	{
		const FVector Offset(
			Stream.FRandRange(-Ext.X, Ext.X),
			Stream.FRandRange(-Ext.Y, Ext.Y),
			Stream.FRandRange(-Ext.Z, Ext.Z));
		Result.Add({Center + Offset, Dir * Stream.FRandRange(LoH, HiH)});
	}
	return Result;
}

TArray<FERPrismSprite> UERVFXLibrary::BuildShape(const FERVFXShapeDesc& Desc)
{
	switch (Desc.Kind)
	{
	case EERVFXShapeKind::Segment:
		return MakeSegment(Desc.Center, Desc.End);
	case EERVFXShapeKind::Ring:
		return MakeRing(Desc.Center, Desc.Axis, Desc.RadiusCm, Desc.Count, Desc.bTangential, Desc.HeightCm);
	case EERVFXShapeKind::Arc:
		return MakeArc(Desc.Center, Desc.Axis, Desc.ReferenceDir, Desc.RadiusCm,
			Desc.StartAngleDeg, Desc.EndAngleDeg, Desc.Count, Desc.bTangential, Desc.HeightCm);
	case EERVFXShapeKind::CylinderShell:
		return MakeCylinderShell(Desc.Center, Desc.Axis, Desc.RadiusCm, Desc.HeightCm, Desc.Count);
	case EERVFXShapeKind::RadialBurst:
		return MakeRadialBurst(Desc.Center, Desc.Count, Desc.MinRadiusCm, Desc.RadiusCm,
			Desc.MinLengthCm, Desc.HeightCm, Desc.Seed);
	case EERVFXShapeKind::Cone:
		return MakeCone(Desc.Center, Desc.Axis, Desc.RadiusCm, Desc.ConeHalfAngleDeg, Desc.Count,
			Desc.MinLengthCm, Desc.HeightCm, Desc.Seed);
	case EERVFXShapeKind::BoxVolume:
		return MakeBoxVolume(Desc.Center, Desc.BoxExtentsCm, Desc.Axis, Desc.Count,
			Desc.MinLengthCm, Desc.HeightCm, Desc.Seed);
	case EERVFXShapeKind::Point:
	default:
		return MakePoint(Desc.Center, Desc.HeightCm, Desc.Axis);
	}
}

TArray<FERPrismSprite> UERVFXLibrary::ScaleSpritesAround(
	TConstArrayView<FERPrismSprite> Sprites,
	const FVector& Pivot,
	float Scale)
{
	TArray<FERPrismSprite> Out;
	Out.Reserve(Sprites.Num());
	const double S = FMath::Max(0.01, double(Scale));
	for (const FERPrismSprite& Item : Sprites)
	{
		Out.Add({Pivot + (Item.Center - Pivot) * S, Item.Axis * S});
	}
	return Out;
}

UNiagaraComponent* UERVFXLibrary::AttachPrimitive(
	USceneComponent* Parent,
	EERVFXPrimitive Primitive,
	const TArray<FERPrismSprite>& Sprites,
	const FERVFXParams& Params,
	FName ExtraTag)
{
	if (!IsValid(Parent) || !Parent->GetOwner() || !Parent->GetWorld()
		|| Parent->GetWorld()->GetNetMode() == NM_DedicatedServer || Sprites.IsEmpty())
	{
		return nullptr;
	}

	UNiagaraComponent* FX = nullptr;
	EERPrism Prism = EERPrism::Pyre;
	if (ToPrismEnum(Primitive, Prism))
	{
		// Unified tri-tone palettes are routed through CPD slots 0..2 so shaders keep pure hue separation
		// instead of multiplying two saturated colors together. User.Style.rgb carries Gain (White * Gain).
		const FLinearColor LegacyTint = Params.HasColorOverride() ? FLinearColor::White : Params.ResolveTint();
		FX = UERPrismVFX::AttachPrism(Parent, Prism, Sprites, Params.WidthCm, LegacyTint, Params.Gain);
		if (!FX)
		{
			return nullptr;
		}
		FX->ComponentTags.AddUnique(UnifiedTag);
		ApplyUnifiedControlAndPalette(FX, Params);
	}
	else if (Primitive == EERVFXPrimitive::GlitchBeam)
	{
		const FString Path = ResolvePrimitiveAssetPath(Primitive);
		auto* System = UERAssetCatalog::Load<UNiagaraSystem>(Parent, *Path);
		if (!System)
		{
			return nullptr;
		}
		FX = NewObject<UNiagaraComponent>(Parent->GetOwner(), NAME_None,
			RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
#if WITH_EDITORONLY_DATA
		FX->bIsEditorOnly = !Parent->GetWorld()->IsGameWorld();
#endif
		FX->ComponentTags.Add(UnifiedTag);
		FX->ComponentTags.Add(GlitchBeamTag);
		FX->SetAutoActivate(false);
		FX->SetAutoDestroy(false);
		FX->SetupAttachment(Parent);
		FX->SetAsset(System);
		FX->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		FX->SetCanEverAffectNavigation(false);
		FX->SetCastShadow(false);
		FX->SetVisibleInRayTracing(false);
		FX->RegisterComponent();
		if (!UpdateGlitchBeamInternal(FX, Sprites, Params))
		{
			FX->DestroyComponent();
			return nullptr;
		}
	}

	if (!FX)
	{
		return nullptr;
	}
	if (!ExtraTag.IsNone())
	{
		FX->ComponentTags.AddUnique(ExtraTag);
	}
	if (Params.CullDistance > 0.f)
	{
		FX->SetCullDistance(Params.CullDistance);
	}
#if WITH_EDITOR
	if (!Parent->GetWorld()->IsGameWorld())
	{
		FX->AdvanceSimulation(3, 1.f / 60.f);
	}
#endif
	return FX;
}

bool UERVFXLibrary::UpdatePrimitive(
	UNiagaraComponent* Batch,
	const TArray<FERPrismSprite>& Sprites,
	const FERVFXParams& Params)
{
	if (!IsValid(Batch))
	{
		return false;
	}
	if (Batch->ComponentHasTag(GlitchBeamTag))
	{
		return UpdateGlitchBeamInternal(Batch, Sprites, Params);
	}
	const FLinearColor LegacyTint = Params.HasColorOverride() ? FLinearColor::White : Params.ResolveTint();
	const bool bOk = UERPrismVFX::UpdatePrism(Batch, Sprites, Params.WidthCm, LegacyTint, Params.Gain);
	if (bOk)
	{
		ApplyUnifiedControlAndPalette(Batch, Params);
	}
	return bOk;
}

FERVFXHandle UERVFXLibrary::AttachLayers(
	USceneComponent* Parent,
	const TArray<FERVFXLayerSpec>& Layers,
	FName ExtraTag)
{
	FERVFXHandle Handle;
	if (!IsValid(Parent) || Layers.IsEmpty())
	{
		return Handle;
	}
	Handle.Components.Reserve(Layers.Num());
	for (const FERVFXLayerSpec& Layer : Layers)
	{
		TArray<FERPrismSprite> Sprites = BuildShape(Layer.Shape);
		if (!Layer.LocalOffset.IsNearlyZero())
		{
			for (FERPrismSprite& S : Sprites)
			{
				S.Center += Layer.LocalOffset;
			}
		}
		UNiagaraComponent* Comp = AttachPrimitive(Parent, Layer.Primitive, Sprites, Layer.Params, ExtraTag);
		Handle.Components.Add(Comp);
	}
	return Handle;
}

FERVFXHandle UERVFXLibrary::AttachRecipe(
	USceneComponent* Parent,
	const UERVFXRecipe* Recipe,
	FName ExtraTag)
{
	return Recipe ? AttachLayers(Parent, Recipe->Layers, ExtraTag) : FERVFXHandle{};
}

bool UERVFXLibrary::UpdateHandleLayer(
	FERVFXHandle& Handle,
	int32 LayerIndex,
	const TArray<FERPrismSprite>& Sprites,
	const FERVFXParams& Params)
{
	if (!Handle.Components.IsValidIndex(LayerIndex))
	{
		return false;
	}
	return UpdatePrimitive(Handle.Components[LayerIndex].Get(), Sprites, Params);
}

void UERVFXLibrary::StopHandle(FERVFXHandle& Handle, bool bDestroyComponents)
{
	for (TWeakObjectPtr<UNiagaraComponent>& CompPtr : Handle.Components)
	{
		if (UNiagaraComponent* Comp = CompPtr.Get())
		{
			Comp->DeactivateImmediate();
			if (bDestroyComponents)
			{
				Comp->DestroyComponent();
			}
		}
	}
	if (bDestroyComponents)
	{
		Handle.Components.Reset();
	}
}

bool UERVFXLibrary::SpawnBurstLayers(
	USceneComponent* Parent,
	const TArray<FERVFXLayerSpec>& Layers,
	FName ExtraTag)
{
	if (!IsValid(Parent))
	{
		return false;
	}
	if (UERVFXSubsystem* Sub = UERVFXSubsystem::Get(Parent))
	{
		return Sub->SpawnBurst(Parent, Layers, ExtraTag);
	}
	return false;
}

bool UERVFXLibrary::SpawnBurstRecipe(
	USceneComponent* Parent,
	const UERVFXRecipe* Recipe,
	FName ExtraTag)
{
	return Recipe && SpawnBurstLayers(Parent, Recipe->Layers, ExtraTag);
}

TArray<FERVFXLayerSpec> UERVFXLibrary::MakeBeaconRecipe(EERVFXPalette Palette, float Scale)
{
	const float S = FMath::Max(0.1f, Scale);
	TArray<FERVFXLayerSpec> Layers;
	Layers.SetNum(3);

	// Layer 0: Flow Refraction Vortex column
	Layers[0].Primitive = EERVFXPrimitive::Aurum;
	Layers[0].Shape.Kind = EERVFXShapeKind::Point;
	Layers[0].Shape.HeightCm = 270.f * S;
	Layers[0].Params.WidthCm = 168.f * S;
	Layers[0].Params.Palette = Palette;

	// Layer 1: Helical Energy Core inside the vortex
	Layers[1].Primitive = EERVFXPrimitive::Helix;
	Layers[1].Shape.Kind = EERVFXShapeKind::Point;
	Layers[1].Shape.HeightCm = 210.f * S;
	Layers[1].Params.WidthCm = 140.f * S;
	Layers[1].Params.Palette = Palette;
	Layers[1].Params.Gain = 0.85f;

	// Layer 2: Drifting Embers cloud
	Layers[2].Primitive = EERVFXPrimitive::Cinders;
	Layers[2].Shape.Kind = EERVFXShapeKind::RadialBurst;
	Layers[2].Shape.Count = 24;
	Layers[2].Shape.MinRadiusCm = 24.f * S;
	Layers[2].Shape.RadiusCm = 115.f * S;
	Layers[2].Shape.MinLengthCm = 6.f * S;
	Layers[2].Shape.HeightCm = 18.f * S;
	Layers[2].Params.WidthCm = 7.f * S;
	Layers[2].Params.Palette = Palette;

	return Layers;
}

TArray<FERVFXLayerSpec> UERVFXLibrary::MakeChargeRingRecipe(EERVFXPalette Palette, float RadiusCm, float DurationSeconds)
{
	const float R = FMath::Max(20.f, RadiusCm);
	TArray<FERVFXLayerSpec> Layers;
	Layers.SetNum(2);

	// Layer 0: Radial Charge Ring
	Layers[0].Primitive = EERVFXPrimitive::Aureole;
	Layers[0].Shape.Kind = EERVFXShapeKind::Point;
	Layers[0].Shape.HeightCm = R * 2.f;
	Layers[0].Params.WidthCm = R * 2.f;
	Layers[0].Params.Palette = Palette;
	Layers[0].DurationSeconds = DurationSeconds;

	// Layer 1: Perimeter embers
	Layers[1].Primitive = EERVFXPrimitive::Cinders;
	Layers[1].Shape.Kind = EERVFXShapeKind::RadialBurst;
	Layers[1].Shape.Count = 28;
	Layers[1].Shape.MinRadiusCm = R * 0.35f;
	Layers[1].Shape.RadiusCm = R * 0.95f;
	Layers[1].Shape.MinLengthCm = 7.f;
	Layers[1].Shape.HeightCm = 22.f;
	Layers[1].Params.WidthCm = 7.f;
	Layers[1].Params.Palette = Palette;
	Layers[1].DurationSeconds = DurationSeconds;

	return Layers;
}

TArray<FERVFXLayerSpec> UERVFXLibrary::MakeBeamSweepRecipe(
	FVector Start,
	FVector End,
	EERVFXPalette Palette,
	float WidthCm)
{
	const float W = FMath::Max(10.f, WidthCm);
	TArray<FERVFXLayerSpec> Layers;
	Layers.SetNum(3);

	// Layer 0: High-energy axial Lance core
	Layers[0].Primitive = EERVFXPrimitive::Lance;
	Layers[0].Shape.Kind = EERVFXShapeKind::Segment;
	Layers[0].Shape.Center = Start;
	Layers[0].Shape.End = End;
	Layers[0].Params.WidthCm = W;
	Layers[0].Params.Palette = Palette;
	Layers[0].Params.Gain = 1.6f;

	// Layer 1: Glitch Flicker outer sheath
	Layers[1].Primitive = EERVFXPrimitive::GlitchBeam;
	Layers[1].Shape.Kind = EERVFXShapeKind::Segment;
	Layers[1].Shape.Center = Start;
	Layers[1].Shape.End = End;
	Layers[1].Params.WidthCm = W * 1.15f;
	Layers[1].Params.Palette = Palette;
	Layers[1].Params.Jitter = 1.25f;
	Layers[1].Params.Tempo = 1.4f;
	Layers[1].Params.Gain = 1.2f;

	// Layer 2: Impact-end drifting embers
	Layers[2].Primitive = EERVFXPrimitive::Cinders;
	Layers[2].Shape.Kind = EERVFXShapeKind::RadialBurst;
	Layers[2].Shape.Center = End;
	Layers[2].Shape.Count = 16;
	Layers[2].Shape.MinRadiusCm = 14.f;
	Layers[2].Shape.RadiusCm = FMath::Max(48.f, W * 0.9f);
	Layers[2].Shape.MinLengthCm = 6.f;
	Layers[2].Shape.HeightCm = 18.f;
	Layers[2].Params.WidthCm = 7.f;
	Layers[2].Params.Palette = Palette;

	return Layers;
}

TArray<FERVFXLayerSpec> UERVFXLibrary::MakeShockwaveBurstRecipe(
	EERVFXPalette Palette,
	float StartRadiusCm,
	float EndRadiusCm,
	float DurationSeconds)
{
	const float StartR = FMath::Max(16.f, StartRadiusCm);
	const float EndR = FMath::Max(StartR, EndRadiusCm);
	const float ScaleMult = EndR / StartR;
	const float Dur = FMath::Max(0.1f, DurationSeconds);

	TArray<FERVFXLayerSpec> Layers;
	Layers.SetNum(3);

	// Layer 0: Expanding refraction wave
	Layers[0].Primitive = EERVFXPrimitive::Mirage;
	Layers[0].Shape.Kind = EERVFXShapeKind::Point;
	Layers[0].Shape.HeightCm = StartR * 2.f;
	Layers[0].Params.WidthCm = StartR * 2.f;
	Layers[0].Params.Palette = Palette;
	Layers[0].DurationSeconds = Dur;
	Layers[0].FadeInFraction = 0.08f;
	Layers[0].FadeOutFraction = 0.45f;
	Layers[0].EndScaleMultiplier = ScaleMult;

	// Layer 1: Expanding radial pressure ring
	Layers[1].Primitive = EERVFXPrimitive::Aureole;
	Layers[1].Shape.Kind = EERVFXShapeKind::Point;
	Layers[1].Shape.HeightCm = StartR * 1.6f;
	Layers[1].Params.WidthCm = StartR * 1.6f;
	Layers[1].Params.Palette = Palette;
	Layers[1].Params.Gain = 1.4f;
	Layers[1].DurationSeconds = Dur * 0.85f;
	Layers[1].FadeInFraction = 0.05f;
	Layers[1].FadeOutFraction = 0.55f;
	Layers[1].EndScaleMultiplier = ScaleMult;

	// Layer 2: Outward ember burst
	Layers[2].Primitive = EERVFXPrimitive::Cinders;
	Layers[2].Shape.Kind = EERVFXShapeKind::RadialBurst;
	Layers[2].Shape.Count = 24;
	Layers[2].Shape.MinRadiusCm = StartR * 0.25f;
	Layers[2].Shape.RadiusCm = StartR * 0.85f;
	Layers[2].Shape.MinLengthCm = 8.f;
	Layers[2].Shape.HeightCm = 24.f;
	Layers[2].Params.WidthCm = 7.f;
	Layers[2].Params.Palette = Palette;
	Layers[2].DelaySeconds = Dur * 0.06f;
	Layers[2].DurationSeconds = Dur * 0.94f;
	Layers[2].FadeInFraction = 0.10f;
	Layers[2].FadeOutFraction = 0.50f;
	Layers[2].EndScaleMultiplier = FMath::Max(1.25f, ScaleMult * 0.75f);

	return Layers;
}

TArray<FERVFXLayerSpec> UERVFXLibrary::MakeDetonationRecipe(
	EERVFXPalette Palette,
	float RadiusCm,
	float DurationSeconds)
{
	const float R = FMath::Max(40.f, RadiusCm);
	const float Dur = FMath::Max(0.35f, DurationSeconds);

	TArray<FERVFXLayerSpec> Layers;
	Layers.SetNum(4);

	// Layer 0: 4-stage impact-frame & volumetric fireball detonation core
	Layers[0].Primitive = EERVFXPrimitive::Detonation;
	Layers[0].Shape.Kind = EERVFXShapeKind::Point;
	Layers[0].Shape.HeightCm = R * 1.4f;
	Layers[0].Params.WidthCm = R * 1.4f;
	Layers[0].Params.Palette = Palette;
	Layers[0].Params.Gain = 1.35f;
	Layers[0].DurationSeconds = Dur;
	Layers[0].FadeInFraction = 0.03f;
	Layers[0].FadeOutFraction = 0.25f;

	// Layer 1: Violent chromatic gravitational shock distortion
	Layers[1].Primitive = EERVFXPrimitive::Distortion;
	Layers[1].Shape.Kind = EERVFXShapeKind::Point;
	Layers[1].Shape.HeightCm = R * 0.9f;
	Layers[1].Params.WidthCm = R * 0.9f;
	Layers[1].Params.Palette = Palette;
	Layers[1].Params.Polarity = 1.f;
	Layers[1].Params.Mode = 1.f;
	Layers[1].DurationSeconds = Dur * 0.42f;
	Layers[1].FadeInFraction = 0.05f;
	Layers[1].FadeOutFraction = 0.55f;
	Layers[1].EndScaleMultiplier = 2.4f;

	// Layer 2: Ground dust ring & lingering lit volumetric smoke with soft tail
	Layers[2].Primitive = EERVFXPrimitive::Plume;
	Layers[2].Shape.Kind = EERVFXShapeKind::Point;
	Layers[2].Shape.HeightCm = R * 1.1f;
	Layers[2].Params.WidthCm = R * 1.25f;
	Layers[2].Params.Palette = Palette;
	Layers[2].Params.Mode = 1.f;
	Layers[2].DelaySeconds = Dur * 0.04f;
	Layers[2].DurationSeconds = Dur * 0.96f;
	Layers[2].FadeInFraction = 0.08f;
	Layers[2].FadeOutFraction = 0.30f;
	Layers[2].TailSeconds = Dur * 0.55f;
	Layers[2].bSoftDeactivate = true;

	// Layer 3: Tumbling iridescent/incandescent shatter foils
	Layers[3].Primitive = EERVFXPrimitive::Petals;
	Layers[3].Shape.Kind = EERVFXShapeKind::Point;
	Layers[3].Shape.HeightCm = R * 1.3f;
	Layers[3].Params.WidthCm = R * 1.1f;
	Layers[3].Params.Palette = Palette;
	Layers[3].Params.Mode = 1.f;
	Layers[3].Params.Polarity = 1.f;
	Layers[3].DelaySeconds = Dur * 0.03f;
	Layers[3].DurationSeconds = Dur * 0.85f;
	Layers[3].FadeInFraction = 0.05f;
	Layers[3].FadeOutFraction = 0.35f;
	Layers[3].TailSeconds = Dur * 0.45f;
	Layers[3].bSoftDeactivate = true;

	return Layers;
}

TArray<FERVFXLayerSpec> UERVFXLibrary::MakeSingularityRecipe(EERVFXPalette Palette, float RadiusCm)
{
	const float R = FMath::Max(40.f, RadiusCm);
	TArray<FERVFXLayerSpec> Layers;
	Layers.SetNum(3);

	// Layer 0: Imploding dark-core chromatic gravity lens
	Layers[0].Primitive = EERVFXPrimitive::Distortion;
	Layers[0].Shape.Kind = EERVFXShapeKind::Point;
	Layers[0].Shape.HeightCm = R * 1.15f;
	Layers[0].Params.WidthCm = R * 1.15f;
	Layers[0].Params.Palette = Palette;
	Layers[0].Params.Polarity = -1.f;
	Layers[0].Params.Mode = 0.f;

	// Layer 1: Energy foils spiralling inward into the event horizon
	Layers[1].Primitive = EERVFXPrimitive::Petals;
	Layers[1].Shape.Kind = EERVFXShapeKind::Point;
	Layers[1].Shape.HeightCm = R * 1.5f;
	Layers[1].Params.WidthCm = R * 1.1f;
	Layers[1].Params.Palette = Palette;
	Layers[1].Params.Polarity = -1.f;
	Layers[1].Params.Mode = 0.f;

	// Layer 2: Subtle swirling dark volumetric mist
	Layers[2].Primitive = EERVFXPrimitive::Plume;
	Layers[2].Shape.Kind = EERVFXShapeKind::Point;
	Layers[2].Shape.HeightCm = R * 1.25f;
	Layers[2].Params.WidthCm = R * 0.95f;
	Layers[2].Params.Palette = Palette;
	Layers[2].Params.Polarity = -1.f;
	Layers[2].Params.Gain = 0.72f;

	return Layers;
}

TArray<FERVFXLayerSpec> UERVFXLibrary::MakeAmbientDriftRecipe(
	EERVFXPalette Palette,
	FVector HalfExtentsCm,
	int32 Count)
{
	const int32 N = FMath::Clamp(Count, 1, 24);
	TArray<FERVFXLayerSpec> Layers;
	Layers.SetNum(2);

	// Layer 0: Drifting gilded/iridescent foils across the room volume
	Layers[0].Primitive = EERVFXPrimitive::Petals;
	Layers[0].Shape.Kind = EERVFXShapeKind::BoxVolume;
	Layers[0].Shape.BoxExtentsCm = HalfExtentsCm;
	Layers[0].Shape.Count = N;
	Layers[0].Shape.MinLengthCm = 110.f;
	Layers[0].Shape.HeightCm = 190.f;
	Layers[0].Params.WidthCm = 140.f;
	Layers[0].Params.Palette = Palette;
	Layers[0].Params.Gain = 0.85f;

	// Layer 1: Soft volumetric mist pockets
	Layers[1].Primitive = EERVFXPrimitive::Plume;
	Layers[1].Shape.Kind = EERVFXShapeKind::BoxVolume;
	Layers[1].Shape.BoxExtentsCm = HalfExtentsCm * 0.85;
	Layers[1].Shape.Count = FMath::Max(1, N / 2);
	Layers[1].Shape.MinLengthCm = 140.f;
	Layers[1].Shape.HeightCm = 240.f;
	Layers[1].Params.WidthCm = 180.f;
	Layers[1].Params.Palette = Palette;
	Layers[1].Params.Gain = 0.45f;

	return Layers;
}
