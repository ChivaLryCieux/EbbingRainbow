#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrbitalOasisHall.generated.h"

class AOrbitalHabitat;
class UArrowComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;

namespace OrbitalHall
{
	// Centimetres in Hall space. +X points down the ramp.
	inline constexpr double Half = 4400.;
	inline constexpr double RampEnd = 7500.;
	inline constexpr double DoorAxis = 848.;
	inline constexpr double Threshold = 49.1;
	inline constexpr double Cut = 3480.;
	inline constexpr double SpawnX = -3400.;

}

/** 曲线粗野主义 · 大厅外形。长度在面板中使用米，生成时转换为局部厘米。 */
USTRUCT(BlueprintType)
struct FOrbitalHallShape
{
	GENERATED_BODY()

	/** 正面尖顶和背墙顶沿一起升降，门廊高度保持不变。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shape", meta=(DisplayName="尖顶高度（米）", ClampMin="85", ClampMax="145", Delta="1"))
	double SpireHeight = 110.;

	/** 越大，翼墙离开尖顶后下降越快，塔身越纤细。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shape", meta=(DisplayName="翼墙曲线指数", ClampMin="1.8", ClampMax="3.4", Delta="0.05"))
	double WingExponent = 2.65;

	/** 喇叭形天窗靠背墙一端的总宽度。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shape", meta=(DisplayName="天窗尾宽（米）", ClampMin="16", ClampMax="44", Delta="0.5"))
	double SkylightWidth = 31.;

	/** 从背墙向前量。增加进深会缩短天窗，背墙位置不变。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shape", meta=(DisplayName="背墙压顶进深（米）", ClampMin="5", ClampMax="15", Delta="0.5"))
	double CrownDepth = 9.;

	/** 四个墙脚沿局部两轴各自外伸的最大距离，植被净空同步变化。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shape", meta=(DisplayName="墙脚外展（米）", ClampMin="6", ClampMax="18", Delta="0.5"))
	double FootFlare = 12.;

	bool operator==(const FOrbitalHallShape&) const = default;

	bool InClearing(const FVector& Local, double Margin) const
	{
		using namespace OrbitalHall;
		if (FMath::Abs(Local.Z) > 4000.) return false;
		const double Y = FMath::Abs(Local.Y);
		// The four spreading feet reach furthest at the corners. Preserve
		// the narrower clearing near the central window and the ramp.
		const double FlareCm = FootFlare*100.;
		const double Reach = FMath::Max(480., FlareCm * FMath::Clamp((Y+Margin)/Half, .4, 1.));
		return (FMath::Abs(Local.X) <= Half + Reach + Margin && Y <= Half + FlareCm + Margin)
			|| (Local.X > Half && Local.X <= RampEnd + 1700. && Y <= 380. + Margin);
	}
};

/** A single editable base, parented to the habitat in the level. */
UCLASS(Placeable)
class EBBINGRAINBOW_API AOrbitalOasisHall : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalOasisHall();
	virtual void PostRegisterAllComponents() override;
	virtual void OnConstruction(const FTransform& Transform) override;

	void PrepareForPlay(AOrbitalHabitat& Habitat);
	bool GetSpawnPose(float CapsuleHalfHeight, FTransform& OutWorld) const;
	bool GetGuideRobotSpawnPose(FTransform& OutWorld) const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hall")
	FOrbitalHallShape Shape;

	/** Place the arrow just above the intended floor, facing the exit. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Hall")
	TObjectPtr<UArrowComponent> HomeMarker;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Hall|Lighting")
	TObjectPtr<UPointLightComponent> PortalLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Hall|Lighting")
	TObjectPtr<UPointLightComponent> CorridorLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Hall|Lighting")
	TObjectPtr<UPointLightComponent> AtriumLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Hall|Lighting")
	TObjectPtr<UPointLightComponent> GalleryLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Hall|Lighting")
	TObjectPtr<UPointLightComponent> RearLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Hall|Lighting")
	TObjectPtr<UPointLightComponent> WestLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Hall|Lighting")
	TObjectPtr<UPointLightComponent> EastLight;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hall|Facade", meta=(HideAlphaChannel))
	FLinearColor StoneColor = FLinearColor(.73f, .735f, .705f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hall|Facade", meta=(HideAlphaChannel))
	FLinearColor GlowColor = FLinearColor(1.f, .48f, .09f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hall|Facade", meta=(ClampMin="0", UIMax="12"))
	float GlowStrength = 2.65f;

	/** 是否在玩家出生点前方生成开局引导配送机器人 NPC（仅编辑器可见瞬态预览，运行时动态生成）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hall|GuideNPC")
	bool bSpawnGuideRobot = true;

	/** 相对 HomeMarker 朝向的偏移（厘米）：+X 为玩家正前方，-Y 偏左侧避开枪模与中轴门景，Z 贴合地面。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hall|GuideNPC")
	FVector GuideRobotLocalOffset = FVector(360.f, -105.f, 0.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hall|GuideNPC", meta=(ClampMin="0"))
	float GuideRobotWanderRadius = 260.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hall|GuideNPC", meta=(ClampMin="40"))
	float GuideRobotPassiveRadius = 330.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hall|GuideNPC", meta=(ClampMin="80"))
	float GuideRobotInteractRadius = 260.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hall|GuideNPC", meta=(ClampMin="0.1"))
	float GuideRobotScale = 1.25f;

	/** 若小车网格体正面不是 +X，可在此调整朝向偏移（SM_DeliveryRobot_v1 默认 180）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hall|GuideNPC")
	float GuideRobotYawOffset = 180.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hall|GuideNPC")
	FName GuideRobotDialogueId = TEXT("GuideBot_Intro");

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
	virtual void PostEditUndo() override;
#endif

private:
	void BuildShell();
#if WITH_EDITOR
	void RefreshShapePreview();
	FOrbitalHallShape BuiltShape;
#endif
	void ApplyFinishes();
	void UpdateGuideRobotPreview();

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UStaticMeshComponent> Interior;
	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UMaterialInstanceDynamic> Stone;
	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UMaterialInstanceDynamic> Glow;
#if WITH_EDITORONLY_DATA
	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UStaticMeshComponent> GuideRobotPreview;
#endif
};
