#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrbitalSeismicBomb.generated.h"

class AOrbitalStageActor;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/**
 * Thrown orbital seismic bomb that co-moves with the player's reference body,
 * bounces off terrain via swept sphere queries, and triggers Caldera's fracture
 * when dropped into the intact surface borehole.
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalSeismicBomb : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalSeismicBomb();

	void Launch(AOrbitalStageActor* InStage, AActor* InInstigator, int32 InRefBodyIndex,
		const FVector& WorldLoc, const FVector& RelVelWorld);

	virtual void Tick(float DeltaSeconds) override;

	bool IsLatchedInVent() const { return bLatchedInVent; }

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> BandMesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GlowMID;

	TWeakObjectPtr<AOrbitalStageActor> StageActor;
	TWeakObjectPtr<AActor> HostActor;
	TWeakObjectPtr<AActor> ThrowerActor;

	FVector LocalVelocity = FVector::ZeroVector;
	FVector PocketLocalPos = FVector::ZeroVector;
	float Age = 0.0f;
	float LatchTime = 0.0f;
	float LocalExplodeTime = 0.0f;
	bool bLaunched = false;
	bool bLatchedInVent = false;
	bool bLocalExploding = false;
};
