#pragma once

#include "CoreMinimal.h"
#include "Orbital/World/OrbitalSolarSystem.h"

class AOrbitalStageActor;
class UStaticMeshComponent;

/** A secondary reference frame, deliberately outside the five solar orbits and their navigation list. */
struct FOrbitalSatellite
{
	FOrbitalBodyRuntime Frame;

	void Initialize(AOrbitalStageActor& Stage, const FOrbitalBodyRuntime& Oasis, int32 FrameIndex);
	void Evaluate(const FOrbitalBodyRuntime& Oasis, double Time, double Scale);
	void Publish(double Dt);
	void Shutdown();

#if WITH_EDITOR
	static void Preview(USceneComponent* Parent, TArray<TObjectPtr<USceneComponent>>& Parts);
#endif
private:
	TWeakObjectPtr<UStaticMeshComponent> Ball;
	FVector LocalDown = FVector::DownVector;
	double Angle = 0.;
	double Speed = 0.;
	double Roll = 0.;
};
