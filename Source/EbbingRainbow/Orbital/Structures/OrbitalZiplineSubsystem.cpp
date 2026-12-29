#include "Orbital/Structures/OrbitalZiplineSubsystem.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "Orbital/Player/OrbitalCharacter.h"
#include "Orbital/Oasis/OrbitalMeadowStreamer.h"
#include "Orbital/Structures/OrbitalReliquary.h"

UOrbitalZiplineSubsystem* UOrbitalZiplineSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UOrbitalZiplineSubsystem>() : nullptr;
}

bool UOrbitalZiplineSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld();
}

void UOrbitalZiplineSubsystem::Deinitialize()
{
	Networks.Reset();
	InvalidateCache();
	Super::Deinitialize();
}

void UOrbitalZiplineSubsystem::InvalidateCache()
{
	CachedFrame = MAX_uint64;
	CachedHero.Reset();
	bCachedHitValid = false;
	CachedHit = FOrbitalZiplineHit();
}

void UOrbitalZiplineSubsystem::RegisterNetwork(UOrbitalPillarLinks* Network)
{
	if (!IsValid(Network))
	{
		return;
	}
	Networks.RemoveAll([](const TWeakObjectPtr<UOrbitalPillarLinks>& Entry)
	{
		return !Entry.IsValid();
	});
	Networks.AddUnique(Network);
	InvalidateCache();
}

void UOrbitalZiplineSubsystem::UnregisterNetwork(UOrbitalPillarLinks* Network)
{
	Networks.RemoveAll([Network](const TWeakObjectPtr<UOrbitalPillarLinks>& Entry)
	{
		return !Entry.IsValid() || Entry.Get() == Network;
	});
	InvalidateCache();
}

bool UOrbitalZiplineSubsystem::IsHeroInNetworkBounds(const UOrbitalPillarLinks& Links, const AOrbitalCharacter& Hero)
{
	const FVector LocalHero = Links.GetComponentTransform().InverseTransformPosition(Hero.GetActorLocation());
	switch (Links.GetMode())
	{
	case EOrbitalZiplineMode::OasisCylinder:
	{
		const double RadialM = FMath::Sqrt(LocalHero.Y * LocalHero.Y + LocalHero.Z * LocalHero.Z) * 0.01;
		return FMath::Abs(LocalHero.X) * 0.01 <= UOrbitalMeadowStreamer::ViewerInsideHalfLengthMeters
			&& RadialM <= UOrbitalMeadowStreamer::ViewerInsideRadiusMeters;
	}
	case EOrbitalZiplineMode::MeridianRadial:
	{
		const double Radial = FMath::Sqrt(LocalHero.Y * LocalHero.Y + LocalHero.Z * LocalHero.Z);
		return FMath::Abs(LocalHero.X) <= 25000.0 && Radial <= 86000.0;
	}
	case EOrbitalZiplineMode::ReliquaryCube:
		return LocalHero.GetAbsMax() <= 96000.0 && !FOrbitalReliquary::IsInsideCore(LocalHero);
	default:
		return true;
	}
}

bool UOrbitalZiplineSubsystem::FindAimedZipline(const AOrbitalCharacter& Hero, FOrbitalZiplineHit& OutHit, bool bForceRefresh)
{
	if (Hero.IsPiloting() || Hero.IsRidingZipline() || Hero.GetZiplineReboardCooldown() > 0.f)
	{
		return false;
	}

	if (!bForceRefresh && CachedFrame == GFrameCounter && CachedHero.Get() == &Hero)
	{
		if (bCachedHitValid && CachedHit.Network.IsValid())
		{
			OutHit = CachedHit;
			return true;
		}
		return false;
	}

	CachedFrame = GFrameCounter;
	CachedHero = &Hero;
	bCachedHitValid = false;
	CachedHit = FOrbitalZiplineHit();

	const UCameraComponent* Cam = Hero.GetFirstPersonCameraComponent();
	if (!Cam)
	{
		return false;
	}
	const FVector CamLoc = Cam->GetComponentLocation();
	const FVector CamFwd = Hero.GetViewQuat().GetForwardVector();

	for (const TWeakObjectPtr<UOrbitalPillarLinks>& WeakLinks : Networks)
	{
		const UOrbitalPillarLinks* Links = WeakLinks.Get();
		if (!IsValid(Links) || !Links->IsRegistered() || !IsHeroInNetworkBounds(*Links, Hero))
		{
			continue;
		}
		FOrbitalZiplineHit Candidate;
		if (Links->FindAimedZipline(CamLoc, CamFwd, &Hero, Candidate))
		{
			CachedHit = Candidate;
			bCachedHitValid = true;
			OutHit = Candidate;
			return true;
		}
	}
	return false;
}

bool UOrbitalZiplineSubsystem::TryBoardZipline(AOrbitalCharacter& Hero)
{
	FOrbitalZiplineHit Hit;
	return FindAimedZipline(Hero, Hit, true) && Hero.BoardZipline(Hit);
}
