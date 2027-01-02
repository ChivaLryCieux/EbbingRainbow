#include "Environment/ERVFXSubsystem.h"
#include "Engine/World.h"
#include "Environment/ERVFXLibrary.h"
#include "NiagaraComponent.h"

namespace
{
	float EvaluateEnvelope(float NormalizedT, float FadeIn, float FadeOut)
	{
		float Alpha = 1.f;
		if (FadeIn > KINDA_SMALL_NUMBER && NormalizedT < FadeIn)
		{
			Alpha *= FMath::SmoothStep(0.f, FadeIn, NormalizedT);
		}
		if (FadeOut > KINDA_SMALL_NUMBER && NormalizedT > 1.f - FadeOut)
		{
			Alpha *= 1.f - FMath::SmoothStep(1.f - FadeOut, 1.f, NormalizedT);
		}
		return FMath::Clamp(Alpha, 0.f, 1.f);
	}
}

UERVFXSubsystem* UERVFXSubsystem::Get(const UObject* WorldContextObject)
{
	if (!WorldContextObject)
	{
		return nullptr;
	}
	const UWorld* World = WorldContextObject->GetWorld();
	return World ? World->GetSubsystem<UERVFXSubsystem>() : nullptr;
}

bool UERVFXSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && World->GetNetMode() != NM_DedicatedServer;
}

void UERVFXSubsystem::Deinitialize()
{
	for (FActiveBurst& Burst : ActiveBursts)
	{
		DestroyBurst(Burst);
	}
	ActiveBursts.Reset();
	Super::Deinitialize();
}

TStatId UERVFXSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UERVFXSubsystem, STATGROUP_Tickables);
}

void UERVFXSubsystem::DestroyBurst(FActiveBurst& Burst)
{
	for (FActiveLayer& Layer : Burst.Layers)
	{
		if (UNiagaraComponent* Comp = Layer.Component.Get())
		{
			Comp->DeactivateImmediate();
			Comp->DestroyComponent();
		}
		Layer.Component.Reset();
		Layer.bFinished = true;
	}
}

bool UERVFXSubsystem::SpawnBurst(
	USceneComponent* Parent,
	const TArray<FERVFXLayerSpec>& Layers,
	FName ExtraTag)
{
	if (!IsValid(Parent) || !Parent->GetOwner() || Layers.IsEmpty())
	{
		return false;
	}

	FActiveBurst NewBurst;
	NewBurst.Parent = Parent;
	NewBurst.ExtraTag = ExtraTag;
	NewBurst.Layers.Reserve(Layers.Num());

	for (const FERVFXLayerSpec& Spec : Layers)
	{
		TArray<FERPrismSprite> Sprites = UERVFXLibrary::BuildShape(Spec.Shape);
		if (Sprites.IsEmpty())
		{
			continue;
		}
		FVector Pivot = Spec.Shape.Center + Spec.LocalOffset;
		if (Spec.Shape.Kind == EERVFXShapeKind::Segment)
		{
			Pivot = (Spec.Shape.Center + Spec.Shape.End) * 0.5 + Spec.LocalOffset;
		}
		if (!Spec.LocalOffset.IsNearlyZero())
		{
			for (FERPrismSprite& S : Sprites)
			{
				S.Center += Spec.LocalOffset;
			}
		}

		FActiveLayer& Entry = NewBurst.Layers.AddDefaulted_GetRef();
		Entry.Spec = Spec;
		if (Entry.Spec.DurationSeconds <= 0.f)
		{
			Entry.Spec.DurationSeconds = 0.5f;
		}
		Entry.BaseSprites = MoveTemp(Sprites);
		Entry.Pivot = Pivot;
	}

	if (NewBurst.Layers.IsEmpty())
	{
		return false;
	}

	if (ActiveBursts.Num() >= MaxActiveBursts)
	{
		DestroyBurst(ActiveBursts[0]);
		ActiveBursts.RemoveAt(0, 1, EAllowShrinking::No);
	}

	ActiveBursts.Add(MoveTemp(NewBurst));
	if (AdvanceBurst(ActiveBursts.Last(), 0.f))
	{
		DestroyBurst(ActiveBursts.Last());
		ActiveBursts.Pop(EAllowShrinking::No);
	}
	return true;
}

bool UERVFXSubsystem::AdvanceBurst(FActiveBurst& Burst, float DeltaTime)
{
	USceneComponent* Parent = Burst.Parent.Get();
	if (!IsValid(Parent) || !IsValid(Parent->GetOwner()))
	{
		return true;
	}

	Burst.Elapsed += FMath::Max(0.f, DeltaTime);
	bool bAllFinished = true;

	for (FActiveLayer& Layer : Burst.Layers)
	{
		if (Layer.bFinished)
		{
			continue;
		}
		const float LocalElapsed = Burst.Elapsed - Layer.Spec.DelaySeconds;
		if (LocalElapsed < 0.f)
		{
			bAllFinished = false;
			continue;
		}

		const float Duration = FMath::Max(KINDA_SMALL_NUMBER, Layer.Spec.DurationSeconds);
		const float TailDuration = (Layer.Spec.TailSeconds > KINDA_SMALL_NUMBER)
			? Layer.Spec.TailSeconds
			: (Layer.Spec.bSoftDeactivate ? 0.65f : 0.f);
		const float T = LocalElapsed / Duration;
		if (T >= 1.f)
		{
			const float TailElapsed = LocalElapsed - Duration;
			if (TailDuration <= KINDA_SMALL_NUMBER || TailElapsed >= TailDuration)
			{
				if (UNiagaraComponent* Comp = Layer.Component.Get())
				{
					Comp->DeactivateImmediate();
					Comp->DestroyComponent();
				}
				Layer.Component.Reset();
				Layer.bFinished = true;
				continue;
			}

			// Soft-stop tail linger: stop new spawns while fading residual smoke/petals cleanly.
			UNiagaraComponent* Comp = Layer.Component.Get();
			if (!IsValid(Comp))
			{
				Layer.Component.Reset();
				Layer.bFinished = true;
				continue;
			}
			if (!Layer.bDeactivated)
			{
				Comp->Deactivate();
				Layer.bDeactivated = true;
			}
			const float TailFrac = FMath::Clamp(TailElapsed / TailDuration, 0.f, 1.f);
			const float TailAlpha = 1.f - FMath::SmoothStep(0.f, 1.f, TailFrac);
			const float EndEnv = EvaluateEnvelope(1.f, Layer.Spec.FadeInFraction, Layer.Spec.FadeOutFraction);
			const float ResidualGain = Layer.Spec.Params.Gain * FMath::Max(0.15f, EndEnv) * TailAlpha;
			Comp->SetCustomPrimitiveDataVector4(12, FVector4(
				1.f + TailFrac,
				ResidualGain,
				FMath::Max(0.f, Layer.Spec.Params.Mode),
				Layer.Spec.Params.SeedOffset));
			Comp->SetVariableLinearColor(TEXT("User.Control"), FLinearColor(
				1.f + TailFrac,
				FMath::Clamp(Layer.Spec.Params.Polarity, -1.f, 1.f),
				FMath::Max(0.f, Layer.Spec.Params.Mode),
				Layer.Spec.Params.SeedOffset));
			bAllFinished = false;
			continue;
		}

		bAllFinished = false;
		const float Env = EvaluateEnvelope(T, Layer.Spec.FadeInFraction, Layer.Spec.FadeOutFraction);
		const float Scale = FMath::Lerp(1.f, Layer.Spec.EndScaleMultiplier, T);

		FERVFXParams FrameParams = Layer.Spec.Params;
		FrameParams.Gain *= Env;
		FrameParams.Progress = T;
		if (Layer.Spec.Primitive != EERVFXPrimitive::Cinders)
		{
			FrameParams.WidthCm = FMath::Max(0.1f, Layer.Spec.Params.WidthCm * Scale);
		}

		const TArray<FERPrismSprite> FrameSprites = FMath::IsNearlyEqual(Scale, 1.f, 1e-4f)
			? Layer.BaseSprites
			: UERVFXLibrary::ScaleSpritesAround(Layer.BaseSprites, Layer.Pivot, Scale);

		if (!Layer.bSpawned)
		{
			Layer.Component = UERVFXLibrary::AttachPrimitive(
				Parent, Layer.Spec.Primitive, FrameSprites, FrameParams, Burst.ExtraTag);
			Layer.bSpawned = true;
			if (!Layer.Component.IsValid())
			{
				Layer.bFinished = true;
			}
		}
		else if (UNiagaraComponent* Comp = Layer.Component.Get())
		{
			UERVFXLibrary::UpdatePrimitive(Comp, FrameSprites, FrameParams);
		}
		else
		{
			Layer.bFinished = true;
		}
	}

	return bAllFinished;
}

void UERVFXSubsystem::Tick(float DeltaTime)
{
	for (int32 BurstIdx = ActiveBursts.Num() - 1; BurstIdx >= 0; --BurstIdx)
	{
		if (AdvanceBurst(ActiveBursts[BurstIdx], DeltaTime))
		{
			DestroyBurst(ActiveBursts[BurstIdx]);
			ActiveBursts.RemoveAtSwap(BurstIdx, 1, EAllowShrinking::No);
		}
	}
}
