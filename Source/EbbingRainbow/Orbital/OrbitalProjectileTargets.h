#pragma once

#include "CoreMinimal.h"

class AActor;
class AOrbitalStageActor;

/** Stage-owned index of rigidly mounted objectives. Bosses have their own moving hit volumes. */
class FOrbitalProjectileTargets
{
public:
	struct FHit
	{
		AActor* Actor = nullptr;
		FVector RelativeStart = FVector::ZeroVector;
		FVector Point = FVector::ZeroVector;
	};

	void Rebuild(const AOrbitalStageActor& Stage);
	void Reset() { Groups.Reset(); }

	/** Query only. The caller dispatches damage after traversal, so hit callbacks can rebuild the stage. */
	FHit FindHit(const AOrbitalStageActor& Stage, const FVector& Start, const FVector& End,
		float Radius, float MaxFraction, AActor* Shooter, AActor* Projectile) const;

private:
	struct FGroup
	{
		int32 BodyIndex = INDEX_NONE;
		double Reach = 0.;
		TArray<int32> CoreIndices;
		TArray<int32> CubeIndices;
	};

	TArray<FGroup> Groups;
};
