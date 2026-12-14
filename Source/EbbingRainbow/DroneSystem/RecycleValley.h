// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RecycleValley.generated.h"

/** Editor-baked scenery and the clearings shared with the mission spawner. */
UCLASS()
class EBBINGRAINBOW_API ARecycleValley : public AActor
{
	GENERATED_BODY()
public:
	ARecycleValley();

	// The runtime only reads these anchors. All locations are in world space.
	UPROPERTY(VisibleAnywhere, Category="Valley")
	TArray<FTransform> MissionSites;

	UPROPERTY(VisibleAnywhere, Category="Valley")
	TArray<FVector> PortalSites;

	UPROPERTY(VisibleAnywhere, Category="Valley")
	TArray<FVector> LoadingAprons;

	UPROPERTY(VisibleAnywhere, Category="Valley")
	TArray<FVector4> Monuments;

	bool InsideMonument(const FVector& Point, float Margin) const;
	static constexpr const TCHAR* ConcretePath = TEXT("/Game/Fab/Megascans/Surfaces/Smooth_Precast_Concrete_sekjcawb/Raw/sekjcawb_tier_0/Materials/MI_sekjcawb.MI_sekjcawb");

#if WITH_EDITOR
	/** Called only on a fresh actor in Lvl_Recycle, after the PCG pass. */
	UFUNCTION(BlueprintCallable, Category="Valley")
	bool BakeValley(AActor* Forest);
#endif
};
