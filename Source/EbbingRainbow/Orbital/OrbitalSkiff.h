#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrbitalSkiff.generated.h"

class AOrbitalCharacter;
class UArrowComponent;
class UPoseableMeshComponent;
class UStaticMeshComponent;

/** A single-seat flying wing. The seat is the origin, with +X down the nose.
 * Parked, the deck itself can be walked on. In flight the pilot movement component
 * carries the hull and sweeps its full span in the existing orbital frame. */
UCLASS(Placeable)
class EBBINGRAINBOW_API AOrbitalSkiff : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalSkiff();
	virtual void Tick(float DeltaSeconds) override;

	void Park(AActor* Host);
	void SetHomeDock(AActor& Host);
	void RecallToDock();
	void Board(AOrbitalCharacter& Hero);
	FVector GetPilotEyeOffset() const;
	bool CanBoard(const AOrbitalCharacter& Hero) const;
	bool FindExit(const AOrbitalCharacter& Hero, FVector& OutPosition) const;
	bool AllowsAttitude(const FQuat& Rotation) const;
	void LimitTravel(FVector& Delta, FVector& Velocity) const;
	void SetJets(const FVector& Thrust, bool bBoost);
	bool HasHull() const;

private:
	void SetCanopyOpen(bool bOpen, bool bImmediate = false);
	void UpdateCanopyPose();
	void SeatPilot(AOrbitalCharacter& Hero);

	float CanopyTravel = 1.f;
	bool bOpening = true;

	TWeakObjectPtr<AActor> HomeDock;
	FTransform DockPose = FTransform::Identity;

	UPROPERTY(VisibleAnywhere, Category="Skiff")
	TObjectPtr<UStaticMeshComponent> Hull;

	/** Seated eye position. The arrow points down the nose. */
	UPROPERTY(VisibleAnywhere, Category="Skiff")
	TObjectPtr<UArrowComponent> PilotEye;

	UPROPERTY(Transient)
	TObjectPtr<UPoseableMeshComponent> SeatedPilot;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Canopy;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Jets;
};
