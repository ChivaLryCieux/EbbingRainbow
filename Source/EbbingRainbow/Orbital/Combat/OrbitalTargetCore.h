#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrbitalTargetCore.generated.h"

class UMaterialInstanceDynamic;
class UPointLightComponent;
class USphereComponent;
class UStaticMeshComponent;

/**
 * Shootable floating orbital target core placed on orbiting planets and space stations.
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalTargetCore : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalTargetCore();

	void InitTarget(const FLinearColor& InColor, int32 InIndex);
	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(
		float DamageAmount,
		struct FDamageEvent const& DamageEvent,
		AController* EventInstigator,
		AActor* DamageCauser) override;

	bool IsShattered() const { return bShattered; }
	int32 GetTargetIndex() const { return TargetIndex; }
	float GetHitRadius() const;

private:
	UPROPERTY()
	TObjectPtr<USphereComponent> HitSphere;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> CoreMesh;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> FrameMesh;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> GlowLight;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> CoreMID;

	FLinearColor BaseColor = FLinearColor(0.25f, 0.90f, 1.0f);
	float HP = 48.f;
	float FlashTimer = 0.f;
	float SpinPhase = 0.f;
	int32 TargetIndex = 0;
	bool bShattered = false;
};
