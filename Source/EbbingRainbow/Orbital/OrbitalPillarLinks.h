#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "OrbitalPillarLinks.generated.h"

class AOrbitalHabitat;
class UNiagaraComponent;
class UStaticMeshComponent;
class UOrbitalPillarLinks;
struct FOasisPillarSite;

struct FOrbitalZiplineEdge
{
	int32 NodeA = INDEX_NONE;
	int32 NodeB = INDEX_NONE;
	bool bIsStem = false;
};

struct FOrbitalZiplineHit
{
	TWeakObjectPtr<UOrbitalPillarLinks> Network;
	int32 EdgeIndex = INDEX_NONE;
	float SegmentT = 0.f;
	FVector LocalPoint = FVector::ZeroVector;
	FVector WorldPoint = FVector::ZeroVector;
	FVector ChosenTravelDirLocal = FVector::ZeroVector;
	int32 TravelSign = 1;
	bool bIsStem = false;
	float DistanceCm = 0.f;
	float AimAngleDeg = 0.f;
};

/** Unified habitat pillar laser network: 12 stems, per-strip nearest-neighbor links, and cross-strip endpoint triangles. */
UCLASS(Transient)
class UOrbitalPillarLinks final : public USceneComponent
{
	GENERATED_BODY()

public:
	UOrbitalPillarLinks(const FObjectInitializer& ObjectInitializer);
	static TArray<UOrbitalPillarLinks*> CreateForHabitat(
		USceneComponent* Parent, AOrbitalHabitat* Habitat,
		TConstArrayView<FOasisPillarSite> Sites,
		TConstArrayView<UStaticMeshComponent*> TipsBySite,
		bool bPreview);

	virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

	bool FindAimedZipline(
		const FVector& CamLocWorld,
		const FVector& CamForwardWorld,
		const AActor* IgnoreActor,
		FOrbitalZiplineHit& OutHit,
		float MaxRangeCm = 16000.f,
		float MaxAimAngleDeg = 8.5f) const;

	bool GetEdgeEndpointsLocal(
		int32 EdgeIndex,
		FVector& OutA,
		FVector& OutB,
		int32& OutNodeA,
		int32& OutNodeB,
		bool& OutIsStem) const;

	int32 ChooseNextOverheadEdge(
		int32 ArrivedNode,
		int32 PrevEdgeIndex,
		const FVector& LookDirLocal,
		int32& OutTravelSign) const;

	int32 GetOverheadEdgeCount() const { return OverheadEdgeCount; }
	int32 GetTotalEdgeCount() const { return Edges.Num(); }

private:
	void Build();
	void CreateBeams(bool bPreview);
	void UpdateBeams(bool bInitialize);
	FVector GetNodeLocal(int32 NodeIndex) const;

	TArray<TWeakObjectPtr<UStaticMeshComponent>> Tips;
	TWeakObjectPtr<AOrbitalHabitat> StyleSource;
	TWeakObjectPtr<UNiagaraComponent> Beams;
	FLinearColor LastStyle = FLinearColor::Transparent;
	TArray<FVector> TipNodes;
	TArray<FVector> Centers, Axes;
	TArray<FVector> BendNodes;
	TArray<FOrbitalZiplineEdge> Edges;
	TArray<TArray<int32>> IncidentOverheadEdges;
	int32 OverheadEdgeCount = 0;
};
