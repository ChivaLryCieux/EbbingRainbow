#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ArenaPreviewRig.generated.h"

/**
 * Editor-only preview container saved in Lvl_Arena. OnConstruction builds
 * RF_Transient | RF_DuplicateTransient | RF_TextExportTransient, editor-only
 * instanced geometry from ArenaLayout and the Queen part meshes. Those
 * transient components are never serialized into the .umap; PIE uses the
 * runtime AArenaChamber / AQueenBoss instead.
 */
UCLASS()
class EBBINGRAINBOW_API AArenaPreviewRig : public AActor
{
	GENERATED_BODY()

public:
	AArenaPreviewRig();
	virtual void OnConstruction(const FTransform& Transform) override;

	int32 GetPreviewComponentCount() const { return PreviewComponents.Num(); }

private:
	void BuildEditorPreview();
	void ClearEditorPreview();

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> PreviewRoot;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UActorComponent>> PreviewComponents;
};
