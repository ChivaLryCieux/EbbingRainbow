#pragma once

#include "CoreMinimal.h"
#include "Engine/StaticMeshActor.h"
#include "Orbital/World/OrbitalSolarSystem.h"
#include "OrbitalHabitat.generated.h"

class UPCGComponent;
class ULocalFogVolumeComponent;
class UPointLightComponent;
class UOrbitalMeadowStreamer;

USTRUCT(BlueprintType)
struct FOrbitalZiplineVisuals
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zipline", meta=(DisplayName="抖动强度", ClampMin="0", ClampMax="2"))
	float Jitter = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zipline", meta=(DisplayName="变化速度", ClampMin="0", ClampMax="3"))
	float Tempo = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zipline", meta=(DisplayName="发光亮度", ClampMin="0", ClampMax="5"))
	float Brightness = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zipline", meta=(DisplayName="光束宽度倍率", ClampMin="0.35", ClampMax="1.8"))
	float Width = 1.f;
};

/** 奥尼尔生态筒激光滑索手感参数（在 Oasis | 奥尼尔生态筒 细节面板可直接调整，PIE 中修改即时生效）。 */
USTRUCT(BlueprintType)
struct FOrbitalZiplineTuning
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zipline", meta=(DisplayName="滑行速度 (cm/s)", ClampMin="1000", ClampMax="20000"))
	float CruiseSpeed = 5500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zipline", meta=(DisplayName="Shift 加速速度 (cm/s)", ClampMin="1500", ClampMax="25000"))
	float BoostSpeed = 8200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zipline", meta=(DisplayName="滑行加速度 (cm/s^2)", ClampMin="1000", ClampMax="50000"))
	float Accel = 12000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zipline", meta=(DisplayName="悬挂偏移 (cm)", ClampMin="0", ClampMax="400"))
	float HangOffsetCm = 145.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zipline|Dismount", meta=(DisplayName="脱离惯性保留比例", ClampMin="0", ClampMax="1.5"))
	float DismountSpeedRatio = 0.65f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zipline|Dismount", meta=(DisplayName="脱离初速上限 (cm/s)", ClampMin="0", ClampMax="12000"))
	float DismountMaxSpeed = 3200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zipline|Dismount", meta=(DisplayName="脱离向下初速 (cm/s)", ClampMin="0", ClampMax="2000"))
	float DismountDropKick = 180.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zipline|Dismount", meta=(DisplayName="惯性衰减持续时间 (秒)", ClampMin="0", ClampMax="8"))
	float DismountDragDuration = 2.4f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zipline|Dismount", meta=(DisplayName="高速惯性衰减率 (1/秒)", ClampMin="0", ClampMax="10"))
	float DismountExcessDragRate = 1.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zipline|Dismount", meta=(DisplayName="低速惯性衰减率 (1/秒)", ClampMin="0", ClampMax="10"))
	float DismountIdleDragRate = 0.85f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zipline|Dismount", meta=(DisplayName="空控速度下限 (cm/s)", ClampMin="0", ClampMax="3000"))
	float DismountAirControlFloor = 650.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zipline|Dismount", meta=(DisplayName="零重力惯性衰减率 (1/秒)", ClampMin="0", ClampMax="10"))
	float DismountZeroGDragRate = 1.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zipline|Dismount", meta=(DisplayName="零重力速度下限 (cm/s)", ClampMin="0", ClampMax="6000"))
	float DismountZeroGFloor = 1400.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zipline", meta=(DisplayName="再搭乘冷却 (秒)", ClampMin="0", ClampMax="2"))
	float ReboardCooldown = 0.25f;
};

/** The hull, axial lights, static woodland and streamed meadow grass/flowers share one editable frame. */
UCLASS(Placeable)
class EBBINGRAINBOW_API AOrbitalHabitat : public AStaticMeshActor
{
	GENERATED_BODY()

public:
	AOrbitalHabitat();

	virtual void PostRegisterAllComponents() override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	void EnsureMovableHierarchy();

	/** Use the Hall for both initial deployment and B recall. The Skiff stays on the trail. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Oasis|Base", meta=(DisplayName="Start In Hall"))
	bool bStartInHall = true;

	// Resolved from the level attachment before the first meadow update.
	TWeakObjectPtr<class AOrbitalOasisHall> HallBase;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Habitat")
	TObjectPtr<UPCGComponent> Woodland;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Habitat")
	TObjectPtr<UOrbitalMeadowStreamer> MeadowStreamer;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Orbital|Orbit")
	bool bUseOrbit = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Orbital|Orbit", meta=(EditCondition="bUseOrbit"))
	FOrbitalKeplerOrbit Orbit;

	/** Multiplier for the five truss emitters and their visible strips. Zero turns both off. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Oasis|Lighting", meta=(DisplayName="Axial Strip Brightness", ClampMin="0", ClampMax="8", UIMin="0", UIMax="3"))
	float AxialStripBrightness = 0.5f;

	/** Fraction of stellar direct light passing through the three glazed sectors during play. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Oasis|Lighting", meta=(ClampMin="0", ClampMax="1"))
	float WindowTransmission = 0.52f;

	/** Direct light in open window patches. 1 restores the original transmission curve. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Oasis|Lighting", meta=(ClampMin="1", ClampMax="3"))
	float SunlitGain = 1.65f;

	/** Local aerial perspective over the three land strips. Zero disables the volumes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Oasis|Lighting", meta=(ClampMin="0", ClampMax="3"))
	float InteriorHaze = 1.f;

	/** 奥尼尔生态筒激光滑索与脱离惯性衰减参数（编辑器和 PIE 中可实时调整）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Oasis|Zipline", meta=(DisplayName="Zipline | 激光滑索参数"))
	FOrbitalZiplineTuning ZiplineTuning;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Oasis|Zipline", meta=(DisplayName="Zipline | 黑白故障光束"))
	FOrbitalZiplineVisuals ZiplineVisuals;

	void SetLocalSun(const FVector& PositionMeters) { LocalSunMeters = PositionMeters; }

	/** Toggle interior axial daylight lights off when the player is far outside Oasis to avoid useless point-light shading. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Habitat|Performance", meta=(ClampMin="100000.0"))
	float InteriorLightActiveRadius = 320000.f;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
	void RefreshPillarLinksPreview();

	UFUNCTION(CallInEditor, BlueprintCallable, Category="Habitat")
	void GrowWoodland();
#endif

private:
	void RebuildOasisEditorPreview();
	void ClearOasisEditorPreview();
	void ApplyTrussLighting();
	void UpdateInteriorLightSignificance();
	void UpdateInteriorHaze();

	UPROPERTY()
	TArray<TObjectPtr<ULocalFogVolumeComponent>> HazeVolumes;

	TArray<float> CachedHazeDays;
	float CachedHazeIntensity = -1.f;
	float CachedHazeStrip = -1.f;
	bool bCachedHazeActive = false;

	FVector LocalSunMeters = FVector::ZeroVector;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPointLightComponent>> AxialLights;

#if WITH_EDITORONLY_DATA
	UPROPERTY(Transient, DuplicateTransient)
	TArray<TObjectPtr<USceneComponent>> OasisPreviewComponents;

	UPROPERTY(Transient, DuplicateTransient)
	TArray<TObjectPtr<USceneComponent>> FallbackPillarPreviewComponents;

	UPROPERTY(Transient, DuplicateTransient)
	TArray<TObjectPtr<USceneComponent>> PillarLinksPreviewComponents;

	UPROPERTY(Transient, DuplicateTransient)
	TWeakObjectPtr<USceneComponent> MeridianZiplinePreview;
#endif

	bool bAxialLightsActive = true;
	bool bMovableHierarchyApplied = false;
};
