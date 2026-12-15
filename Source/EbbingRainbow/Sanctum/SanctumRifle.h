#pragma once

#include "CoreMinimal.h"
#include "Legacy/Legion/FPS/ShooterWeapon.h"
#include "SanctumRifle.generated.h"

class UAnimSequence;
class UPointLightComponent;
class USceneComponent;
class UStaticMeshComponent;

UCLASS()
class EBBINGRAINBOW_API ASanctumRifle : public AShooterWeapon
{
	GENERATED_BODY()

public:
	ASanctumRifle();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void StartFiring() override;
	virtual void StopFiring() override;

	void StartReload();

	bool IsReloading() const { return bReloading; }
	float GetReloadProgress() const;

private:
	void FireShot();

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> RifleFirstPersonMesh;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> RifleThirdPersonMesh;

	UPROPERTY()
	TObjectPtr<USceneComponent> MuzzlePoint;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> MuzzleFlashLight;

	UPROPERTY()
	TObjectPtr<UAnimSequence> ReloadAnim;

	FVector BaseRelLoc = FVector(0.f, 16.f, -10.f);
	FRotator BaseRelRot = FRotator(0.f, 180.f, 0.f);

	float ReloadDuration = 1.65f;
	float EffectiveReloadDuration = 1.65f;
	float ReloadElapsed = 0.f;
	bool bReloading = false;

	float FireCooldown = 0.f;
	float KickOffset = 0.f;
	float KickPitch = 0.f;
	float MuzzleFlashTimer = 0.f;
};
