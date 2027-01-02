#include "Environment/ERPrismVFX.h"
#include "Core/ERAssetCatalog.h"
#include "Engine/World.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceArrayFloat.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

namespace
{
	const FName PrismTag(TEXT("ERPrism"));
	const FName CinderTag(TEXT("ERPrism.Cinders"));
	const FName PyreTag(TEXT("ERPrism.Pyre"));
	const FName VolumetricTag(TEXT("ERPrism.Volumetric"));
	const FName PrismCenters(TEXT("User.Centers"));
	const FName PrismAxes(TEXT("User.Axes"));
}

UNiagaraComponent* UERPrismVFX::AttachPrism(USceneComponent* Parent, EERPrism Effect,
	const TArray<FERPrismSprite>& Sprites, float WidthCm, FLinearColor Tint, float Gain)
{
	if (!IsValid(Parent) || !Parent->GetOwner() || !Parent->GetWorld()
		|| Parent->GetWorld()->GetNetMode() == NM_DedicatedServer || Sprites.IsEmpty())
	{
		return nullptr;
	}
	const FString Key = StaticEnum<EERPrism>()->GetNameStringByValue(static_cast<int64>(Effect));
	const FString Path = FString::Printf(TEXT("/Game/EbbingRainbow/VFX/Prism/NS_%s.NS_%s"), *Key, *Key);
	auto* System = UERAssetCatalog::Load<UNiagaraSystem>(Parent, *Path);
	if (!System) return nullptr;

	auto* FX = NewObject<UNiagaraComponent>(Parent->GetOwner(), NAME_None,
		RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
#if WITH_EDITORONLY_DATA
	FX->bIsEditorOnly = !Parent->GetWorld()->IsGameWorld();
#endif
	FX->ComponentTags.Add(PrismTag);
	if (Effect == EERPrism::Cinders) FX->ComponentTags.Add(CinderTag);
	if (Effect == EERPrism::Pyre) FX->ComponentTags.Add(PyreTag);
	if (Effect == EERPrism::Petals || Effect == EERPrism::Distortion
		|| Effect == EERPrism::Detonation || Effect == EERPrism::Plume)
	{
		FX->ComponentTags.Add(VolumetricTag);
	}
	FX->SetAutoActivate(false);
	FX->SetAutoDestroy(false);
	FX->SetupAttachment(Parent);
	FX->SetAsset(System);
	FX->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FX->SetCanEverAffectNavigation(false);
	FX->SetCastShadow(false);
	FX->SetVisibleInRayTracing(false);
	FX->RegisterComponent();
	if (!UpdatePrism(FX, Sprites, WidthCm, Tint, Gain))
	{
		FX->DestroyComponent();
		return nullptr;
	}
	return FX;
}

bool UERPrismVFX::UpdatePrism(UNiagaraComponent* Batch, const TArray<FERPrismSprite>& Sprites,
	float WidthCm, FLinearColor Tint, float Gain)
{
	if (!IsValid(Batch) || !Batch->ComponentHasTag(PrismTag) || !Batch->GetAsset()
		|| !FMath::IsFinite(WidthCm) || WidthCm <= 0.f || !FMath::IsFinite(Gain)
		|| !FMath::IsFinite(Tint.R) || !FMath::IsFinite(Tint.G) || !FMath::IsFinite(Tint.B))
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
	const bool bCinders = Batch->ComponentHasTag(CinderTag);
	const bool bPyre = Batch->ComponentHasTag(PyreTag);
	const bool bVolumetric = Batch->ComponentHasTag(VolumetricTag);
	const double Drift = bCinders ? 8.5 * WidthCm : 0.;
	for (const FERPrismSprite& Sprite : Sprites)
	{
		if (Sprite.Center.ContainsNaN() || Sprite.Axis.ContainsNaN() || Sprite.Axis.IsNearlyZero()) return false;
		Centers.Add(Sprite.Center);
		Axes.Add(Sprite.Axis);
		// A camera-facing sprite may extend in any direction, including past its two endpoints.
		// Pyre's square lens spans 2.3 widths; Distortion/Detonation/Plume/Petals span up to ~2.6 widths.
		const double AxisLen = Sprite.Axis.Size();
		const double HalfSpan = bPyre
			? 1.7 * double(WidthCm)
			: (bVolumetric
				? FMath::Max(1.95 * double(WidthCm), 0.65 * AxisLen + double(WidthCm))
				: 0.5 * FMath::Sqrt(AxisLen * AxisLen + FMath::Square(double(WidthCm))) + Drift);
		const FVector Extent(HalfSpan);
		Bounds += Sprite.Center - Extent;
		Bounds += Sprite.Center + Extent;
	}

	using FArrays = UNiagaraDataInterfaceArrayFunctionLibrary;
	// The emitter only reads this DI. Inspect the game-thread array count without a full copy/LWC conversion.
	const auto* Positions = UNiagaraFunctionLibrary::GetDataInterface<UNiagaraDataInterfaceArrayPosition>(Batch, PrismCenters);
	if (!Positions) return false;
	const bool bRestart = !Batch->IsActive() || Positions->GetArrayReference().Num() != Centers.Num();
	Batch->SetSystemFixedBounds(Bounds);
	FLinearColor Style = Tint * FMath::Max(Gain, 0.f);
	Style.A = WidthCm / (bCinders ? 7.f : 144.f);
	Batch->SetVariableLinearColor(TEXT("User.Style"), Style);
	FArrays::SetNiagaraArrayPosition(Batch, PrismCenters, Centers);
	FArrays::SetNiagaraArrayVector(Batch, PrismAxes, Axes);
	// Activate(true) only resets system age on an existing instance. Retire the old
	// persistent particles as well or the next burst will append to the previous salvo.
	if (bRestart) Batch->ReinitializeSystem();
	return true;
}
