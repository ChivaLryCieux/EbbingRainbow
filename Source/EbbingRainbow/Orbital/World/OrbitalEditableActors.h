#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Orbital/World/OrbitalSolarSystem.h"
#include "OrbitalEditableActors.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UOrbitalTerrainMesh;
class UPointLightComponent;
class UProceduralMeshComponent;
class UStaticMeshComponent;

EBBINGRAINBOW_API void ApplyOrbitalStrataMaterialParams(UMaterialInstanceDynamic* Surface, bool bIce);

UENUM(BlueprintType)
enum class ECalderaEditorPreviewMode : uint8
{
	Intact = 0,
	Shattered
};

/**
 * Outliner-placeable orbital starfield skybox actor (renders identically in Editor Viewport and PIE/runtime).
 */
UCLASS(Blueprintable, Placeable)
class EBBINGRAINBOW_API AOrbitalSkyboxActor : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalSkyboxActor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	void EnsureRuntimeSky();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Skybox", meta = (ClampMin = "10000.0"))
	float SkyRadius = 10000000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Skybox")
	bool bFollowCameraInPlay = true;

	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Skybox", meta = (ClampMin = "0.0"))
	float EmissiveScale = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Skybox", meta = (ClampMin = "0.0"))
	float StarBrightness = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Skybox", meta = (ClampMin = "0.0"))
	float StarDensity = 1.f;

private:
	void ClearPreview();
	void ConfigureSkyComponent(UStaticMeshComponent* Comp);

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> PreviewMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> RuntimeMesh;
};

/**
 * Outliner-placeable orbital planet config & live editor preview actor.
 * Supports Viewport W/E/R gizmos and Details tuning; consumed at runtime by FOrbitalBuilder.
 */
UCLASS(Blueprintable, Placeable)
class EBBINGRAINBOW_API AOrbitalPlanetActor : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalPlanetActor();

	virtual void PostLoad() override;

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	void ConsumeForRuntime();

	float GetUniformScale() const;
	float GetEffectiveRadius() const { return SurfaceRadius * GetUniformScale(); }
	float GetEffectiveOuterRadius() const { return GravityOuterRadius * GetUniformScale(); }
	float GetEffectiveRelief() const { return Relief * GetUniformScale(); }
	float GetLocalDustInner() const;
	float GetEffectiveDustInner() const { return GetLocalDustInner() * GetUniformScale(); }
	float GetLocalDustOuter() const;
	float GetEffectiveDustOuter() const { return GetLocalDustOuter() * GetUniformScale(); }
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif
	int32 GetClampedSteps() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Planet")
	FString PlanetLabel = TEXT("冰川星");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Planet")
	FString HeightFile = TEXT("glacier.u16");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Planet")
	bool bIceWorld = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Planet", meta = (EditCondition = "!bIceWorld"))
	ECalderaEditorPreviewMode CalderaPreviewMode = ECalderaEditorPreviewMode::Intact;

	/** 线性反照率倍率。1 保留原色，0.7 使砂岩变暗，不影响热缝和教堂。 */
	UPROPERTY(EditAnywhere, Category="Orbital|Caldera", meta=(DisplayName="地表亮度", EditCondition="!bIceWorld", EditConditionHides, ClampMin="0", ClampMax="2"))
	float SurfaceBrightness = 1.f;

	UPROPERTY(EditAnywhere, Category="Orbital|Caldera", meta=(DisplayName="地表饱和度", EditCondition="!bIceWorld", EditConditionHides, ClampMin="0", ClampMax="2"))
	float SurfaceSaturation = 1.f;

	UPROPERTY(EditAnywhere, Category="Orbital|Caldera", meta=(DisplayName="地表染色", EditCondition="!bIceWorld", EditConditionHides, HideAlphaChannel))
	FLinearColor SurfaceTint = FLinearColor::White;

	void ApplyCalderaPalette(UMaterialInstanceDynamic* Surface) const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Planet", meta = (ClampMin = "300.0"))
	float SurfaceRadius = 9900.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Planet", meta = (ClampMin = "600.0"))
	float GravityOuterRadius = 18000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Planet", meta = (ClampMin = "0.0"))
	float Relief = 552.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Planet", meta = (ClampMin = "16", ClampMax = "128"))
	int32 MeshSteps = 128;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Planet", meta = (ClampMin = "0.1"))
	float GravityScale = 1.15f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Planet")
	int32 GravityPriority = 3;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Planet")
	FLinearColor AccentColor = FLinearColor(0.14f, 0.80f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Planet")
	bool bHasDustRing = true;

	/** 从星心到冰环内缘的设计半径，随行星整体缩放。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Planet", meta = (DisplayName = "星环内半径", Units = "m", EditCondition = "bHasDustRing && bIceWorld", EditConditionHides, ClampMin = "702.25", UIMax = "1800"))
	float GlacierRingInnerRadius = 900.f;

	/** 从星心到冰环外缘的设计半径，随行星整体缩放。环宽至少 10 米。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Planet", meta = (DisplayName = "星环外半径", Units = "m", EditCondition = "bHasDustRing && bIceWorld", EditConditionHides, ClampMin = "712.25", UIMax = "3000"))
	float GlacierRingOuterRadius = 1800.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Planet", meta = (EditCondition = "bHasDustRing && !bIceWorld", EditConditionHides, ClampMin = "0.1"))
	float DustRingScale = 1.10f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Planet", meta = (EditCondition = "bHasDustRing && !bIceWorld", EditConditionHides, ClampMin = "300.0"))
	float DustRingInner = 6330.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Planet", meta = (EditCondition = "bHasDustRing && !bIceWorld", EditConditionHides, ClampMin = "400.0"))
	float DustRingOuter = 8550.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Planet", meta = (EditCondition = "bHasDustRing"))
	FRotator DustRingRotation = FRotator(17.f, -15.f, 32.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Planet", meta = (ClampMin = "0", ClampMax = "2"))
	int32 ObservatoryCount = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Orbit")
	bool bUseOrbit = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Orbit", meta = (EditCondition = "bUseOrbit"))
	FOrbitalKeplerOrbit Orbit;

private:
	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> PreviewRoot;

	UPROPERTY(Transient)
	TObjectPtr<UOrbitalTerrainMesh> PreviewTerrain;

	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> PreviewDustRing;

	TWeakObjectPtr<UMaterialInstanceDynamic> PreviewRegolith;
	TWeakObjectPtr<UMaterialInstanceDynamic> PreviewMist;
	float PreviewGroundRadius = 0.f;
	FString BuiltPreviewKey;
	void RefreshDustRingPreview();
};

/**
 * Outliner-placeable orbital centrifuge ring config & live editor preview actor.
 * Supports Viewport W/E/R gizmos and Details tuning; consumed at runtime by FOrbitalBuilder.
 */
UCLASS(Blueprintable, Placeable)
class EBBINGRAINBOW_API AOrbitalCentrifugeActor : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalCentrifugeActor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	void ConsumeForRuntime();

	float GetUniformScale() const;
	float GetEffectiveRadius() const { return RingRadius * GetUniformScale(); }
	float GetEffectiveHalfWidth() const { return RingHalfWidth * GetUniformScale(); }
	float GetEffectiveBandDepth() const { return GravityBandDepth * GetUniformScale(); }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Centrifuge")
	FString ZoneLabel = TEXT("回廊");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Centrifuge", meta = (ClampMin = "800.0"))
	float RingRadius = 4650.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Centrifuge", meta = (ClampMin = "200.0"))
	float RingHalfWidth = 1240.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Centrifuge", meta = (ClampMin = "300.0"))
	float GravityBandDepth = 1650.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Centrifuge", meta = (ClampMin = "24", ClampMax = "128"))
	int32 PreviewSegments = 80;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Centrifuge", meta = (ClampMin = "0.1"))
	float GravityScale = 0.86f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Centrifuge")
	int32 GravityPriority = 5;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Centrifuge")
	FLinearColor AccentColor = FLinearColor(0.19f, 0.96f, 0.67f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Centrifuge")
	bool bRandomizeInPlay = true;

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> PreviewBatches;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPointLightComponent>> PreviewLights;

	FString BuiltPreviewKey;
};
