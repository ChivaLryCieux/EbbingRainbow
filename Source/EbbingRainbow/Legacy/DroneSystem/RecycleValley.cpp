// Copyright Epic Games, Inc. All Rights Reserved.
#include "Legacy/DroneSystem/RecycleValley.h"
#include "Components/SceneComponent.h"

ARecycleValley::ARecycleValley()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Valley")));
	RootComponent->SetMobility(EComponentMobility::Static);
}

bool ARecycleValley::InsideMonument(const FVector& Point, float Margin) const
{
	for (const FVector4& Site : Monuments)
	{
		if (FVector::DistSquared2D(Point, FVector(Site)) <= FMath::Square(Site.W + Margin)) { return true; }
	}
	return false;
}
