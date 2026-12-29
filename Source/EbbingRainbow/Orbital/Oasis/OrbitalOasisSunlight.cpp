#include "Orbital/World/OrbitalSceneBuilder.h"
#include "Orbital/World/OrbitalSolarLightingSubsystem.h"

UOrbitalSolarSyncComponent::UOrbitalSolarSyncComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void UOrbitalSolarSyncComponent::TickComponent(
	float DeltaTime,
	ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (UOrbitalSolarLightingSubsystem* LightSub = UOrbitalSolarLightingSubsystem::Get(this))
	{
		LightSub->SyncLighting(false);
	}
}

void AOrbitalStageActor::SyncLocalSolarLight()
{
	if (UOrbitalSolarLightingSubsystem* LightSub = UOrbitalSolarLightingSubsystem::Get(this))
	{
		LightSub->SyncLighting(true);
	}
}

const USpotLightComponent* AOrbitalStageActor::GetCanopySun() const
{
	const UOrbitalSolarLightingSubsystem* LightSub = UOrbitalSolarLightingSubsystem::Get(this);
	return LightSub ? LightSub->GetCanopySun() : nullptr;
}

const UDirectionalLightComponent* AOrbitalStageActor::GetLocalSolarSun() const
{
	const UOrbitalSolarLightingSubsystem* LightSub = UOrbitalSolarLightingSubsystem::Get(this);
	return LightSub ? LightSub->GetLocalSolarSun() : nullptr;
}
