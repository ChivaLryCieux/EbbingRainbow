#include "Orbital/Player/OrbitalTargetingComponent.h"
#include "Camera/CameraComponent.h"
#include "Orbital/World/OrbitalEditableActors.h"
#include "Orbital/World/OrbitalSceneBuilder.h"
#include "Orbital/World/OrbitalSolarSystem.h"

UOrbitalTargetingComponent::UOrbitalTargetingComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UOrbitalTargetingComponent::ToggleTargetLock(
	const AOrbitalStageActor* Stage,
	const UCameraComponent* Cam,
	int32 ReferenceBodyIndex)
{
	if (!Stage || !Cam)
	{
		LockedTargetIndex = INDEX_NONE;
		return;
	}

	const FVector CamLoc = Cam->GetComponentLocation();
	const FVector CamFwd = Cam->GetForwardVector();
	const float MinDot = FMath::Cos(FMath::DegreesToRadians(20.f));

	int32 BestIdx = INDEX_NONE;
	float BestDot = MinDot;

	const TArray<FOrbitalBodyRuntime>& Bodies = Stage->GetBodies();
	for (int32 I = 0; I < Bodies.Num(); ++I)
	{
		if (I == ReferenceBodyIndex)
		{
			continue;
		}
		const FVector ToTarget = (Bodies[I].CurrTransform.GetLocation() - CamLoc).GetSafeNormal();
		const float Dot = FVector::DotProduct(CamFwd, ToTarget);
		if (Dot > BestDot)
		{
			BestDot = Dot;
			BestIdx = I;
		}
	}

	if (Stage->GetSunActor())
	{
		const FVector ToSun = (Stage->GetSunLocation() - CamLoc).GetSafeNormal();
		const float Dot = FVector::DotProduct(CamFwd, ToSun);
		if (Dot > BestDot)
		{
			BestDot = Dot;
			BestIdx = Bodies.Num(); // Sun index
		}
	}

	if (BestIdx == LockedTargetIndex)
	{
		LockedTargetIndex = INDEX_NONE;
	}
	else
	{
		LockedTargetIndex = BestIdx;
	}
}

void UOrbitalTargetingComponent::SetLockedTargetIndex(const AOrbitalStageActor* Stage, int32 InTargetIndex)
{
	const int32 MaxIdx = Stage ? Stage->GetBodies().Num() : -1;
	LockedTargetIndex = (InTargetIndex >= 0 && InTargetIndex <= MaxIdx) ? InTargetIndex : INDEX_NONE;
}

void UOrbitalTargetingComponent::ClearIfMatching(int32 BodyIndex)
{
	if (BodyIndex != INDEX_NONE && LockedTargetIndex == BodyIndex)
	{
		LockedTargetIndex = INDEX_NONE;
	}
}

FVector UOrbitalTargetingComponent::GetLockedTargetWorldLocation(const AOrbitalStageActor* Stage) const
{
	if (!Stage || LockedTargetIndex < 0)
	{
		return FVector::ZeroVector;
	}
	if (const FOrbitalBodyRuntime* Body = Stage->GetBody(LockedTargetIndex))
	{
		return Body->CurrTransform.GetLocation();
	}
	if (LockedTargetIndex == Stage->GetBodies().Num())
	{
		return Stage->GetSunLocation();
	}
	return FVector::ZeroVector;
}

FVector UOrbitalTargetingComponent::GetLockedTargetVelocity(const AOrbitalStageActor* Stage) const
{
	if (!Stage || LockedTargetIndex < 0)
	{
		return FVector::ZeroVector;
	}
	if (const FOrbitalBodyRuntime* Body = Stage->GetBody(LockedTargetIndex))
	{
		return Body->LinearVelocity;
	}
	return FVector::ZeroVector;
}

FLinearColor UOrbitalTargetingComponent::GetLockedTargetAccent(const AOrbitalStageActor* Stage) const
{
	if (!Stage || LockedTargetIndex < 0)
	{
		return FLinearColor(0.18f, 0.85f, 1.0f);
	}
	if (const FOrbitalBodyRuntime* Body = Stage->GetBody(LockedTargetIndex))
	{
		return Body->AccentColor;
	}
	if (const AOrbitalSunActor* Sun = Stage->GetSunActor())
	{
		return Sun->SunColor;
	}
	return FLinearColor(1.0f, 0.62f, 0.16f);
}

FString UOrbitalTargetingComponent::GetLockedTargetLabel(const AOrbitalStageActor* Stage) const
{
	if (!Stage || LockedTargetIndex < 0)
	{
		return FString();
	}
	if (const FOrbitalBodyRuntime* Body = Stage->GetBody(LockedTargetIndex))
	{
		return Body->Label;
	}
	return TEXT("阑宿五");
}
