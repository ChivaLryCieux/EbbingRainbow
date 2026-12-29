#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "SanctumDroneExhaust.generated.h"

/** A single transient batch per damaged drone. Particles remain in world space. */
UCLASS()
class USanctumDroneExhaust : public UProceduralMeshComponent
{
	GENERATED_BODY()

public:
	USanctumDroneExhaust(const FObjectInitializer& ObjectInitializer);
	void InitializeSeed(int32 InSeed);
	void ShiftWorldOrigin(const FVector& Delta);
	void Strike(const FVector& Point, const FVector& Normal, bool bFatal);
	void Advance(float Dt, const FVector& Vent, const FVector& Airspeed, float Severity);

private:
	struct FParticle
	{
		FVector Position;
		FVector Velocity;
		float Age;
		float Life;
		float Radius;
		float Spin;
		uint8 Seed;
		bool bSpark;
	};

	void Emit(const FVector& Point, const FVector& Drift, bool bSpark);
	void DrawBatch();

	static constexpr int32 Capacity = 48;
	TArray<FParticle> Particles;
	TArray<FVector> Vertices;
	TArray<FColor> Colors;
	FRandomStream EffectsRandom;
	float EmitDelay = 0.f;
	float BurstRemaining = 0.f;
};
