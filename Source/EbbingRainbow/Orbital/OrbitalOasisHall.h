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

	inline bool InClearing(const FVector& Local, double Margin)
	{
		if (FMath::Abs(Local.Z) > 4000.) return false;
		const double Y = FMath::Abs(Local.Y);
		return (FMath::Abs(Local.X) <= Half + Margin && Y <= Half + Margin)
			|| (Local.X > Half && Local.X <= RampEnd + 1700. && Y <= 380. + Margin);
	}
}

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
#endif

private:
	void BuildShell();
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
