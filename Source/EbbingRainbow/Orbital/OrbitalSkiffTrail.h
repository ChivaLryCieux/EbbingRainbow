#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "OrbitalSkiffTrail.generated.h"

/** Short-lived contact debris in the surface's frame, independent of the hull. */
UCLASS()
class UOrbitalSkiffTrail : public UProceduralMeshComponent
{
	GENERATED_BODY()

public:
	UOrbitalSkiffTrail(const FObjectInitializer& ObjectInitializer);
	void Emit(AActor* SurfaceFrame, const FVector& Point, const FVector& Normal,
		const FVector& Slide, const FVector& Gravity, float Strength, bool bGround, bool bStrike);
	void ResetTrail();
	virtual void TickComponent(float Dt, ELevelTick TickType, FActorComponentTickFunction* Tick) override;

private:
	void UpdateDebris(float Dt);
	struct FFragment
	{
		FVector Position, Velocity, Acceleration;
		float Age, Lifetime, Radius, Strength;
		bool bDust;
	};

	static constexpr int32 Capacity = 128;
	TWeakObjectPtr<AActor> Frame;
	FVector Origin = FVector::ZeroVector;
	TArray<FFragment> Fragments;
	TArray<FVector> Vertices;
	TArray<FLinearColor> Colors;
	FRandomStream Random{41372};
};
