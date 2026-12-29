#pragma once

#include "CoreMinimal.h"

namespace ArenaLayout
{
	enum class EShape : uint8
	{
		Cube,
		Cylinder,
		Sphere
	};

	/** One shared piece of Arena geometry, consumed by the runtime chamber and the editor preview. */
	struct FPart
	{
		FName Material;
		EShape Shape = EShape::Cube;
		FVector Center = FVector::ZeroVector;
		FVector Size = FVector(1.f);
		FRotator Rotation = FRotator::ZeroRotator;
		bool bCollision = false;
	};

	EBBINGRAINBOW_API TArray<FPart> BuildParts();
	void BuildPrismGallery(USceneComponent* Parent, TArray<TObjectPtr<UActorComponent>>& Components);

	inline constexpr float ArenaHalfX = 3800.f;
	inline constexpr float ArenaHalfY = 3400.f;
	inline constexpr float FloorZ = 0.f;
	inline constexpr float WakeLineX = -1750.f;

	inline FVector PlayerStartLocation() { return FVector(-3140.f, 0.f, 98.f); }
	inline FVector QueenOrigin() { return FVector(900.f, 0.f, FloorZ); }
	inline FVector QueenInitialFacing() { return FVector(-1.f, 0.f, 0.f); }
	inline FVector WeaponStationLocation() { return FVector(-2880.f, -800.f, 196.f); }
	inline FVector DroneConsoleLocation() { return FVector(-2880.f, 800.f, 122.f); }
	inline FVector DroneConsoleBaseLocation() { return FVector(-2880.f, 800.f, 0.f); }
	inline FVector CorridorAmbushLocation() { return FVector(-1960.f, 0.f, 100.f); }
}
