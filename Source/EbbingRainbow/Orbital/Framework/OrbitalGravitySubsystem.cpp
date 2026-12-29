#include "Orbital/Framework/OrbitalGravitySubsystem.h"
#include "Engine/World.h"

UOrbitalGravitySubsystem* UOrbitalGravitySubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UOrbitalGravitySubsystem>() : nullptr;
}

bool UOrbitalGravitySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}
	if (const UWorld* World = Cast<UWorld>(Outer))
	{
		return World->IsGameWorld();
	}
	return false;
}

void UOrbitalGravitySubsystem::Deinitialize()
{
	RegisteredZones.Reset();
	Super::Deinitialize();
}

void UOrbitalGravitySubsystem::RegisterZone(AOrbitalGravityZone* Zone)
{
	if (!IsValid(Zone))
	{
		return;
	}
	RegisteredZones.RemoveAll([](const TWeakObjectPtr<AOrbitalGravityZone>& Entry)
	{
		return !Entry.IsValid();
	});
	RegisteredZones.AddUnique(Zone);
}

void UOrbitalGravitySubsystem::UnregisterZone(AOrbitalGravityZone* Zone)
{
	RegisteredZones.RemoveAll([Zone](const TWeakObjectPtr<AOrbitalGravityZone>& Entry)
	{
		return !Entry.IsValid() || Entry.Get() == Zone;
	});
}

bool UOrbitalGravitySubsystem::SampleGravity(const FVector& WorldPoint, FOrbitalGravitySample& OutSample, const AOrbitalGravityZone* PreferredZone) const
{
	OutSample = FOrbitalGravitySample();
	bool bFound = false;
	bool bPreferredRegistered = false;

	for (const TWeakObjectPtr<AOrbitalGravityZone>& WeakZone : RegisteredZones)
	{
		const AOrbitalGravityZone* Zone = WeakZone.Get();
		if (!Zone)
		{
			continue;
		}
		bPreferredRegistered |= (Zone == PreferredZone);
		if ((bFound && Zone->GetPriority() < OutSample.Priority)
			|| FVector::DistSquared(WorldPoint, Zone->GetActorLocation()) > Zone->GetBoundingSphereRadiusSquared())
		{
			continue;
		}
		FOrbitalGravitySample Candidate;
		if (!Zone->SampleGravityAtPoint(WorldPoint, Candidate, 0.f))
		{
			continue;
		}
		const bool bBetter = !bFound
			|| Candidate.Priority > OutSample.Priority
			|| (Candidate.Priority == OutSample.Priority && Candidate.GravityScale > OutSample.GravityScale + KINDA_SMALL_NUMBER)
			|| (Candidate.Priority == OutSample.Priority
				&& FMath::IsNearlyEqual(Candidate.GravityScale, OutSample.GravityScale)
				&& Candidate.SurfaceAltitude < OutSample.SurfaceAltitude);
		if (bBetter)
		{
			OutSample = Candidate;
			bFound = true;
		}
	}

	// A streamed-out zone may still be a valid UObject after EndPlay unregistered it.
	if (!bFound && bPreferredRegistered)
	{
		if (PreferredZone->SampleGravityAtPoint(WorldPoint, OutSample, PreferredZone->GetExitHysteresisMargin()))
		{
			return true;
		}
	}

	return bFound;
}

FVector UOrbitalGravitySubsystem::ComputeGravityAcceleration(const FVector& WorldPoint) const
{
	FOrbitalGravitySample Sample;
	if (!SampleGravity(WorldPoint, Sample) || !Sample.bHasGravity)
	{
		return FVector::ZeroVector;
	}
	return Sample.GravityDir * (Sample.GravityScale * 980.f);
}
