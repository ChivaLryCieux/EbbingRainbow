// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RecyclePoiActor.generated.h"

class UMaterialInstanceDynamic;
class UPointLightComponent;
class USoundWave;
class UStaticMesh;
class UStaticMeshComponent;

/** 场景任务点类别，两座木屋共用同一类别。 */
UENUM(BlueprintType)
enum class ERecyclePoiKind : uint8
{
	/** 旧林区观测木屋 / 气象站（近中圈，屋檐与倾斜天线塔） */
	ObservationCabin,
	/** 虹膜 07 号混凝土掩体（中圈高危区，双层隔断卡视线） */
	Bunker07,
	/** 坠毁运输机 / 无人机残骸带（中远圈，开阔无遮挡） */
	WreckageField,
};

/** POI 冷灯闪烁模式：间歇应急灯 vs 电火花爆闪。 */
UENUM(BlueprintType)
enum class ERecyclePoiLightMode : uint8
{
	/** 大体常亮、周期性掉电熄灭再拉起（木屋应急灯 / 掩体顶灯） */
	EmergencyCold,
	/** 长时间熄灭、短促爆闪（残骸带电火花） */
	SparkBurst,
};

/** Placed station with a single collidable shell. Legacy maps may spawn the same actor at runtime. */
UCLASS()
class EBBINGRAINBOW_API ARecyclePoiActor : public AActor
{
	GENERATED_BODY()

public:
	ARecyclePoiActor();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Shared by editor placement and the old map fallback. Index matches MissionSites. */
	UFUNCTION(BlueprintCallable, Category="Recycle|POI")
	bool ConfigureStation(int32 Index);
	int32 GetStationIndex() const { return StationIndex; }
	static UStaticMesh* LoadStationMesh(int32 Index);
	static USoundWave* LoadStationSound(int32 Index);
	ERecyclePoiKind GetPoiKind() const { return PoiKind; }
	ERecyclePoiLightMode GetLightMode() const { return GetLightModeForKind(PoiKind); }
	float GetExclusionRadiusCm() const { return ExclusionRadiusCm; }
	bool IsPointInsideExclusion(const FVector& WorldPos, float ExtraMarginCm = 0.0f) const;

	static float GetExclusionRadiusForKind(ERecyclePoiKind Kind);
	static ERecyclePoiLightMode GetLightModeForKind(ERecyclePoiKind Kind);
	/** 灯光本地位置（相对 Actor 原点，cm），组装表与点光共用同一真相源。 */
	static FVector GetLightLocalLocation(ERecyclePoiKind Kind);
	static float GetLightBaseIntensity(ERecyclePoiKind Kind);
	static float GetLightAttenuationRadius(ERecyclePoiKind Kind);
	/** 确定性闪烁曲线：返回 0..1 亮度系数；Tick 与自动化测试共用。 */
	static float EvaluateFlickerLevel(ERecyclePoiLightMode Mode, float TimeSeconds, float PhaseSeed);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> PoiLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> Porch;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Structure;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> DeskObject;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Recycle|POI")
	int32 StationIndex = INDEX_NONE;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Recycle|POI")
	ERecyclePoiKind PoiKind = ERecyclePoiKind::ObservationCabin;

	/** 物资散布 / 敌机落点排除半径（cm），由类型决定；Day 5 分区权重将复用此数值。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recycle|POI")
	float ExclusionRadiusCm = 800.0f;

private:
	void ApplyFlickerLevel(float Level);
	void UpdateStationSound(float Level);

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> StationSound;

	float NextSoundTime = 0.0f;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> FlickerMID;

	float ElapsedSeconds = 0.0f;
	float PhaseSeed = 0.0f;
};
