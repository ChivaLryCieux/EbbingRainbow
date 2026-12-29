#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ERCombatVFX.generated.h"

class UNiagaraSystem;
class UNiagaraComponent;

/** Cosmetic only. Preload once per playable world, reuse Niagara's component pool. */
UCLASS()
class UERCombatVFX : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual bool IsTickable() const override { return !Plumes.IsEmpty(); }
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	void Muzzle(USceneComponent& Mount, const FVector& Tip, const FVector& Direction, float Scale,
		const FVector& InheritedVelocity, AActor* VFXFrame);
	void Impact(const FVector& Point, const FVector& Normal, const FVector& Travel, AActor* Frame);

#if !UE_BUILD_SHIPPING
	bool HasSystems() const { return Flash && Ejecta && Sparks; }
	friend class UERSmokeDriverSubsystem;
#endif

private:
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> Flash;
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> Ejecta;
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> Sparks;

	struct FPlume
	{
		FVector Velocity;
		uint64 LaunchFrame;
		TWeakObjectPtr<USceneComponent> ExpectedParent;
		bool bAttached = false;
	};
	TMap<TWeakObjectPtr<UNiagaraComponent>, FPlume> Plumes;
	TArray<FVector> ScratchImpactPositions;
	TArray<FVector> ScratchImpactNormals;
	uint64 ImpactFrame = 0;
	int32 HitsThisFrame = 0;
};
