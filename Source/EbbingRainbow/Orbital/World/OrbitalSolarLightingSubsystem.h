#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "OrbitalSolarLightingSubsystem.generated.h"

class AOrbitalStageActor;
class UDirectionalLightComponent;
class UMaterialInstanceDynamic;
class UOrbitalSolarSyncComponent;
class UPointLightComponent;
class USpotLightComponent;

/**
 * 轨道恒星近景定向光、生态筒窗光投影与三路互补光函数调度子系统（UWorldSubsystem）：
 * - 从 AOrbitalStageActor 拆出 CanopySun / LocalSolarSun / 3 份光函数 MID 的生命周期与同步
 * - 仅在 TG_PostUpdateWork 单次刷新（杜绝原先 TG_PrePhysics + TG_PostUpdateWork 每帧双刷与陈旧相机位姿）
 */
UCLASS()
class EBBINGRAINBOW_API UOrbitalSolarLightingSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UOrbitalSolarLightingSubsystem* Get(const UObject* WorldContextObject);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	void InitializeForStage(AOrbitalStageActor& InStage, UPointLightComponent* InSolarKey);
	void Shutdown();
	/** 在 TG_PostUpdateWork 或烟测时间跳转后同步三路光函数与近景 VSM 定向光。 */
	void SyncLighting(bool bForce = false);

	const USpotLightComponent* GetCanopySun() const { return CanopySun; }
	const UDirectionalLightComponent* GetLocalSolarSun() const { return LocalSolarSun; }

private:
	TWeakObjectPtr<AOrbitalStageActor> StageActor;
	TWeakObjectPtr<UPointLightComponent> SolarKey;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> OasisWindows;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CanopyWindows;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LocalSolarWindows;

	UPROPERTY(Transient)
	TObjectPtr<USpotLightComponent> CanopySun;

	UPROPERTY(Transient)
	TObjectPtr<UDirectionalLightComponent> LocalSolarSun;

	UPROPERTY(Transient)
	TObjectPtr<UOrbitalSolarSyncComponent> SolarSyncComp;

	uint64 LastSyncedFrame = MAX_uint64;
};
