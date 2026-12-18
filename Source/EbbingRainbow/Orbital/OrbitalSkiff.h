#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrbitalSkiff.generated.h"

class AOrbitalCharacter;
class UStaticMeshComponent;

/** A single-seat flying wing. The seat is the origin, with +X down the nose.
 * Parked, the deck itself can be walked on. In flight the pilot movement component
 * carries the hull and sweeps its full span in the existing orbital frame. */
UCLASS()
class EBBINGRAINBOW_API AOrbitalSkiff : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalSkiff();

	void Park(AActor* Host);
	void SetHomeDock(AActor& Host);
	void RecallToDock();
	void Board(AOrbitalCharacter& Hero);
	bool CanBoard(const AOrbitalCharacter& Hero) const;
	bool FindExit(const AOrbitalCharacter& Hero, FVector& OutPosition) const;
	bool AllowsAttitude(const FQuat& Rotation) const;
	void LimitTravel(FVector& Delta, FVector& Velocity) const;
	void SetJets(const FVector& Thrust, bool bBoost);
	bool HasHull() const;

private:
	TWeakObjectPtr<AActor> HomeDock;
	FTransform DockPose = FTransform::Identity;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Hull;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Jets;
};
