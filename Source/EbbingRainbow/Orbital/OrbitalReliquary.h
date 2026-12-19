#pragma once

#include "CoreMinimal.h"
#include "Sanctum/Architecture/SanctumBuilder.h"
#include "Sanctum/SanctumPlan.h"

class AOrbitalOrbitPivot;
class UStaticMeshComponent;

// Distances are in the pivot's coordinate frame, in cm. The deck, airlock
// and entrance never depend on the graph seed.
struct FOrbitalReliquary
{
	static constexpr double Half = 40000.;
	static constexpr double BayHalf = 4400.;
	static constexpr double BulkheadX = -29000.;
	static FVector Arrival() { return {-23000., 0., -BayHalf}; }
	static FVector Approach() { return {-Half, 0., 0.}; }

	void Initialize(AOrbitalOrbitPivot& Host, UStaticMeshComponent& Door, int32 Seed);
	bool RequestLayout(int32 Seed, const FVector& LocalViewer);
	void Update(const FVector& LocalViewer);
	bool IsReady() const { return bOpen; }
	int32 ResidentSections() const { return Sections.Num(); }
	const ER::Sanctum::FFloor& GetLayout() const { return Layout; }
	const TArray<ER::Sanctum::FMonolithSpawn>& GetMonolithSpawns() const { return MonolithSpawns; }

private:
	void SetOpen(bool bReady);
	TWeakObjectPtr<AOrbitalOrbitPivot> Pivot;
	TWeakObjectPtr<UStaticMeshComponent> Shutter;
	ER::Sanctum::FFloor Layout;
	TArray<ER::Sanctum::FMonolithSpawn> MonolithSpawns;
	TOptional<ER::Sanctum::FFloor> PendingLayout;
	TArray<TWeakObjectPtr<AActor>> Sections;
	bool bLoading = false;
	bool bOpen = false;
};
