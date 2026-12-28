#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "OrbitalPillarLinks.generated.h"

class AOrbitalHabitat;
class AOrbitalReliquaryActor;
class UNiagaraComponent;
class UStaticMeshComponent;
class UOrbitalPillarLinks;
struct FOasisPillarSite;

enum class EOrbitalZiplineMode : uint8
{
	OasisCylinder,
	MeridianRadial,
	ReliquaryCube
};

struct FReliquaryPillarLinkNode
{
	int32 FaceIndex = 0; // 0:-X, 1:+X, 2:+Y, 3:-Y, 4:+Z, 5:-Z
	UStaticMeshComponent* Tip = nullptr;
};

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

/** Unified habitat/station pillar laser network (Oasis cylinder, Meridian radial shuttles, Reliquary cube loop). */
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

	/** Creates the 3 symmetric radial shuttle ziplines on Meridian (60/180/300 deg, staggered from 0/120/240 trusses). */
	static UOrbitalPillarLinks* CreateForMeridian(
		USceneComponent* Parent,
		const FVector& HullScale,
		bool bPreview);

	/** Creates the 24-pillar Reliquary zipline network: 6 faces x 4 pillars, with cross-face loop on +Z/+Y/-Z/-Y. */
	static UOrbitalPillarLinks* CreateForReliquary(
		USceneComponent* Parent,
		AOrbitalReliquaryActor* StyleSourceReliquary,
		TConstArrayView<FReliquaryPillarLinkNode> Nodes,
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
	EOrbitalZiplineMode GetMode() const { return Mode; }
	bool IsRadialShuttle() const { return Mode == EOrbitalZiplineMode::MeridianRadial; }
	UNiagaraComponent* GetBeamComponent() const { return Beams.Get(); }

private:
	void Build();
	void BuildMeridian(const FVector& HullScale);
	void BuildReliquary(TConstArrayView<FReliquaryPillarLinkNode> Nodes);
	void CreateBeams(bool bPreview);
	void UpdateBeams(bool bInitialize);
	FVector GetNodeLocal(int32 NodeIndex) const;

	TArray<TWeakObjectPtr<UStaticMeshComponent>> Tips;
	TWeakObjectPtr<AOrbitalHabitat> StyleSource;
	TWeakObjectPtr<AOrbitalReliquaryActor> ReliquaryStyleSource;
	TWeakObjectPtr<UNiagaraComponent> Beams;
	FLinearColor LastStyle = FLinearColor::Transparent;
	TArray<FVector> TipNodes;
	TArray<FVector> Centers, Axes;
	TArray<FVector> BendNodes;
	TArray<FOrbitalZiplineEdge> Edges;
	TArray<TArray<int32>> IncidentOverheadEdges;
	int32 OverheadEdgeCount = 0;
	EOrbitalZiplineMode Mode = EOrbitalZiplineMode::OasisCylinder;
};
