#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Orbital/Caldera/OrbitalCalderaRift.h"
#include "OrbitalCalderaFracture.generated.h"

class AOrbitalCharacter;
class AOrbitalCalderaChapel;
class AOrbitalSeismicBomb;
class UMaterialInstanceDynamic;
class UOrbitalTerrainMesh;
class UPrimitiveComponent;
class UStaticMeshComponent;
struct FOrbitalTerrain;

UENUM(BlueprintType)
enum class ECalderaFractureState : uint8
{
	Intact = 0,
	Detonating,
	Shattering,
	Shattered
};

/**
 * Manages Caldera's transition from an intact volcanic planet with a single borehole
 * to its four-layer shattered state (3 concentric fractured Voronoi shells + tilted cube core).
 */
UCLASS()
class EBBINGRAINBOW_API UOrbitalCalderaFractureComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	static constexpr float DetonatingDuration = 1.8f;
	static constexpr float ShatteringDuration = 3.4f;

	void Initialize(USceneComponent& PlanetRoot, const FOrbitalTerrain& Terrain, float InRadiusCm, int32 InSteps,
		const AOrbitalPlanetActor& Settings);
	void Update(double DeltaSeconds, AOrbitalCharacter* Hero);

	bool TryLatchBomb(const FVector& BombWorldLoc, FVector& OutPocketWorldLoc) const;
	void TriggerDetonation(AOrbitalSeismicBomb* SourceBomb = nullptr, bool bInstant = false);
	void ResetToIntact();

	ECalderaFractureState GetState() const { return State; }
	float GetStateProgress() const;
	float GetStateTime() const { return StateTime; }
	bool IsNearVentForPrompt(const FVector& WorldLoc) const;
	FVector GetVentMouthWorldLocation() const;
	FVector GetVentPocketWorldLocation() const;
	FVector GetVentWorldDir() const;
	FTransform GetVentLocalFrame() const;
	float GetRadiusCm() const { return RadiusCm; }

	UOrbitalTerrainMesh* GetIntactSurfaceMesh() const { return IntactSurfaceMesh.Get(); }
	const TArray<TObjectPtr<UOrbitalTerrainMesh>>& GetShell0Plates() const { return Shell0Plates; }
	const TArray<TObjectPtr<UOrbitalTerrainMesh>>& GetShell1Clusters() const { return Shell1Clusters; }
	const TArray<TObjectPtr<UOrbitalTerrainMesh>>& GetShell2Clusters() const { return Shell2Clusters; }
	USceneComponent* GetCoreRoot() const { return CoreRoot.Get(); }
	USceneComponent* GetShatteredRoot() const { return ShatteredRoot.Get(); }

private:
	void BeginShattering(AOrbitalCharacter* Hero);
	void FinalizeShattered();
	void ApplyDetonatingVisuals(float Alpha, AOrbitalCharacter* Hero, float DeltaSeconds);
	void ApplyShatteringVisuals(float Alpha);
	void SetSubtreeVisibility(USceneComponent* Root, bool bInVisible);
	void MountChapels(bool bShattered);
	TArray<TWeakObjectPtr<AOrbitalCalderaChapel>> Chapels;
	void SetColliderListEnabled(const TArray<TObjectPtr<UPrimitiveComponent>>& List, bool bEnabled);

	ECalderaFractureState State = ECalderaFractureState::Intact;
	float StateTime = 0.0f;
	float RadiusCm = 26460.0f;
	float VentSurfaceRadiusCm = 26460.0f;
	float RumbleCooldown = 0.0f;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> IntactRoot;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> DetonationFXRoot;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> ShatteredRoot;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> Shell0Root;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> Shell1Root;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> Shell2Root;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> CoreRoot;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> DebrisRoot;

	UPROPERTY(Transient)
	TObjectPtr<UOrbitalTerrainMesh> IntactSurfaceMesh;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UOrbitalTerrainMesh>> Shell0Plates;

	TArray<OrbitalCalderaRift::FShell0PlateAnim> Shell0AnimData;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UOrbitalTerrainMesh>> Shell1Clusters;

	TArray<FVector> Shell1ClusterDirs;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UOrbitalTerrainMesh>> Shell2Clusters;

	TArray<FVector> Shell2ClusterDirs;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPrimitiveComponent>> IntactColliders;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPrimitiveComponent>> ShatteredColliders;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> BlastFlashMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> ShockwaveRingMesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> VentGlowMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CrackWebMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BlastFlashMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ShockwaveRingMID;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Shell1MIDs;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Shell2MIDs;

	TWeakObjectPtr<AOrbitalSeismicBomb> LatchedBomb;
};
