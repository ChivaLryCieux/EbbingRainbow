#pragma once

#include "CoreMinimal.h"
#include "Orbital/Framework/OrbitalGravityZone.h"
#include "Subsystems/WorldSubsystem.h"
#include "OrbitalGravitySubsystem.generated.h"

/**
 * Central registry and query service for all orbital gravity fields
 * (DirectionalBox, SphericalPoint, CentrifugalRing).
 */
UCLASS()
class EBBINGRAINBOW_API UOrbitalGravitySubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UOrbitalGravitySubsystem* Get(const UObject* WorldContextObject);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	void RegisterZone(AOrbitalGravityZone* Zone);
	void UnregisterZone(AOrbitalGravityZone* Zone);

	bool SampleGravity(const FVector& WorldPoint, FOrbitalGravitySample& OutSample, const AOrbitalGravityZone* PreferredZone = nullptr) const;
	FVector ComputeGravityAcceleration(const FVector& WorldPoint) const;

	const TArray<TWeakObjectPtr<AOrbitalGravityZone>>& GetRegisteredZones() const { return RegisteredZones; }

private:
	TArray<TWeakObjectPtr<AOrbitalGravityZone>> RegisteredZones;
};
