#pragma once

#if !UE_BUILD_SHIPPING

#include "CoreMinimal.h"

class AActor;
class AOrbitalGravityZone;
class AOrbitalHabitat;
class AOrbitalSkiff;
class UOrbitalGravitySubsystem;
class UProceduralMeshComponent;
class UWorld;
struct FOrbitalBodyRuntime;

namespace ER::Sanctum
{
	struct FFloor;
}

namespace ER::OrbitalSmoke
{
	enum class ECanopyPose { Stowed, Sliding, Closed };

	bool CheckCanopy(const AOrbitalSkiff& Ship, ECanopyPose Expected);
	int32 ExpectedFloatingMonoliths(const ER::Sanctum::FFloor& Plan);
	int32 CountMonolithMeshes(const AActor* Stage);
	bool CheckEphemerides(const TArray<FOrbitalBodyRuntime>& Bodies);
	bool CheckDetailGrid(UWorld* World);
	bool CheckOasisRuins(const AOrbitalHabitat& Habitat);
	bool CheckOasis(UWorld* World, const UOrbitalGravitySubsystem* Gravity, const AOrbitalGravityZone& Field);
	bool CheckCalderaShelves(const FOrbitalBodyRuntime& Body, UProceduralMeshComponent& Crust);
	bool CheckBrokenCrust(UWorld* World, const FOrbitalBodyRuntime& Body, UProceduralMeshComponent& Mesh);
	bool CheckCalderaRift(UWorld* World, const FOrbitalBodyRuntime& Body);
	bool CheckMeridianDeck(UWorld* World, const UOrbitalGravitySubsystem* Gravity,
		const AOrbitalGravityZone& Field, int32 Count, double HalfWidth);
}

#endif
