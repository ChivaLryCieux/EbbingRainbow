#pragma once

#include "CoreMinimal.h"
#include "Arena/ArenaLayout.h"
#include "GameFramework/Actor.h"
#include "ArenaChamber.generated.h"

class UMaterialInterface;
class USpotLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * Runtime Arena construction. Geometry comes from ArenaLayout::BuildParts(),
 * so the editor-only preview rig shows the exact same parts without saving
 * temporary visuals into Lvl_Arena.
 */
UCLASS()
class EBBINGRAINBOW_API AArenaChamber : public AActor
{
	GENERATED_BODY()

public:
	AArenaChamber();
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void BuildArena();
	int32 GetBuiltPartCount() const { return BuiltPartCount; }
	int32 GetRuntimeComponentCount() const { return BuiltComponents.Num(); }
	int32 GetEnvironmentActorCount() const { return EnvironmentActors.Num(); }

private:
	void BuildGeometry();
	void BuildLighting();
	UMaterialInterface* LoadArenaMaterial(FName MaterialName);
	UStaticMesh* GetShapeMesh(ArenaLayout::EShape Shape);

	UPROPERTY()
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UActorComponent>> BuiltComponents;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> EnvironmentActors;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UMaterialInterface>> CachedMaterials;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CubeMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CylinderMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> SphereMesh;

	int32 BuiltPartCount = 0;
	bool bBuilt = false;
};
