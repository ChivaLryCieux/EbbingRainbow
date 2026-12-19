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
	inline constexpr double SpawnX = 800.;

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

private:
	void BuildShell();
	void ApplyFinishes();

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UStaticMeshComponent> Interior;
	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UMaterialInstanceDynamic> Stone;
	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UMaterialInstanceDynamic> Glow;
};
