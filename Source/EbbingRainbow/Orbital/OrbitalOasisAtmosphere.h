#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrbitalOasisAtmosphere.generated.h"

class UMaterialInstanceDynamic;
class UPostProcessComponent;

/** Distance haze for the curved forest floor. Attach at the centre of the habitat. */
UCLASS(Placeable)
class EBBINGRAINBOW_API AOrbitalOasisAtmosphere : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalOasisAtmosphere();
	virtual void PostRegisterAllComponents() override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;
	bool HasLocalEffect() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Oasis|Atmosphere")
	bool bEnabled = true;

	/** Extinction per kilometre. Set to 0 to keep only the habitat's local fog spheres. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Oasis|Atmosphere", meta=(ClampMin="0", UIMax="6"))
	float Density = 1.45f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Oasis|Atmosphere", meta=(ClampMin="0", UIMax="120", Units="m"))
	float StartDistanceMeters = 14.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Oasis|Atmosphere", meta=(ClampMin="0", ClampMax="1"))
	float MaxOpacity = .42f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Oasis|Atmosphere", meta=(HideAlphaChannel))
	FLinearColor MistColor = FLinearColor(.38f, .45f, .49f);

private:
	void UpdateMist();
	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UPostProcessComponent> Volume;
	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UMaterialInstanceDynamic> Mist;
};
