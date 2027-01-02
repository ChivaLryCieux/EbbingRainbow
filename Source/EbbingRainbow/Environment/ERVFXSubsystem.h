#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Environment/ERVFXTypes.h"
#include "ERVFXSubsystem.generated.h"

class USceneComponent;

/**
 * World subsystem managing timed one-shot VFX bursts (fade-in/out gain envelopes,
 * layer delays, expanding shockwave scales, and automatic transient cleanup).
 * Zero tick overhead when no timed bursts are active.
 */
UCLASS()
class EBBINGRAINBOW_API UERVFXSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UERVFXSubsystem* Get(const UObject* WorldContextObject);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;
	virtual bool IsTickable() const override { return !ActiveBursts.IsEmpty(); }
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	bool SpawnBurst(
		USceneComponent* Parent,
		const TArray<FERVFXLayerSpec>& Layers,
		FName ExtraTag = NAME_None);

	int32 GetActiveBurstCount() const { return ActiveBursts.Num(); }

private:
	struct FActiveLayer
	{
		FERVFXLayerSpec Spec;
		TArray<FERPrismSprite> BaseSprites;
		FVector Pivot = FVector::ZeroVector;
		TWeakObjectPtr<UNiagaraComponent> Component;
		bool bSpawned = false;
		bool bDeactivated = false;
		bool bFinished = false;
	};

	struct FActiveBurst
	{
		TWeakObjectPtr<USceneComponent> Parent;
		FName ExtraTag = NAME_None;
		TArray<FActiveLayer> Layers;
		float Elapsed = 0.f;
	};

	bool AdvanceBurst(FActiveBurst& Burst, float DeltaTime);
	void DestroyBurst(FActiveBurst& Burst);

	static constexpr int32 MaxActiveBursts = 64;
	TArray<FActiveBurst> ActiveBursts;
};
