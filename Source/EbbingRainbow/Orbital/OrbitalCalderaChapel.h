#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrbitalCalderaChapel.generated.h"

class UOrbitalTerrainMesh;
class USpotLightComponent;
class AOrbitalSolarPointLight;

/** Authored under Planet_Caldera. Only the placement and shape live in the map. */
UCLASS(Blueprintable, Placeable)
class EBBINGRAINBOW_API AOrbitalCalderaChapel : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalCalderaChapel();
	virtual void PostRegisterAllComponents() override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;
#if WITH_EDITOR
	virtual bool ShouldTickIfViewportsOnly() const override { return true; }
	virtual void PostEditUndo() override;
	virtual void PostEditMove(bool bFinished) override;
#endif

	UPROPERTY(EditAnywhere, Category="Chapel|Shape", meta=(DisplayName="正面尖顶高度 (m)", ClampMin="33", ClampMax="54"))
	float ChapelHeight = 41.f;

	UPROPERTY(EditAnywhere, Category="Chapel|Shape", meta=(DisplayName="台阶底宽 (m)", ClampMin="12", ClampMax="21"))
	float ChapelStairWidth = 17.f;

	UPROPERTY(EditAnywhere, Category="Chapel|Shape", meta=(DisplayName="后殿抬升 (m)", ClampMin="0", ClampMax="18"))
	float ApseRise = 9.f;

	UPROPERTY(EditAnywhere, Category="Chapel|Shape", meta=(DisplayName="扶壁外展 (m)", ClampMin="3", ClampMax="12"))
	float ButtressReach = 7.5f;

	UPROPERTY(EditAnywhere, Category="Chapel|Shape", meta=(DisplayName="天窗最大宽度 (m)", ClampMin="2", ClampMax="8"))
	float OculusWidth = 5.6f;

	/** 仅在当地日落后开启。设为 0 时只保留恒星、门廊和祭台照明。 */
	UPROPERTY(EditAnywhere, Category="Chapel|Lighting", meta=(DisplayName="夜间侧光强度", ClampMin="0", UIMax="2"))
	float NightLightStrength = 0.f;

	/** 用当前位置确定星面方向，保留朝向和缩放，让最低一级台阶接地。 */
	UFUNCTION(CallInEditor, BlueprintCallable, Category="Chapel", meta=(DisplayName="贴合赤砾星表面"))
	void SnapToCaldera();

	void RefreshPreviewPose();
	void BindToCrust(UOrbitalTerrainMesh& Intact);
	void SetShattered(bool bShattered);
	const FTransform& GetRestPose() const { return RestPose; }

private:
	void Rebuild();
	void UpdateNightLight();
	TWeakObjectPtr<USpotLightComponent> NightLight;
	TWeakObjectPtr<AOrbitalSolarPointLight> SolarLight;
	bool bSearchedSolarLight = false;
	TArray<float> BuiltShape;
	TWeakObjectPtr<USceneComponent> Geometry;
	TWeakObjectPtr<UOrbitalTerrainMesh> IntactSurface, Plate;
	FTransform RestPose = FTransform::Identity;
};
