#include "Orbital/OrbitalHabitat.h"
#include "Components/PointLightComponent.h"
#include "PCGComponent.h"

AOrbitalHabitat::AOrbitalHabitat()
{
	Woodland = CreateDefaultSubobject<UPCGComponent>(TEXT("Woodland"));
	Woodland->GenerationTrigger = EPCGComponentGenerationTrigger::GenerateOnDemand;
	// Broad daylight from the axial emitters also reaches the inverted forest.
	for (int32 I = -2; I <= 2; ++I)
	{
		auto* Sun = CreateDefaultSubobject<UPointLightComponent>(*FString::Printf(TEXT("AxialLight%d"), I+2));
		Sun->SetupAttachment(GetRootComponent());
		Sun->SetMobility(EComponentMobility::Movable);
		Sun->SetRelativeLocation(FVector(34000.*I, 0, 0));
		Sun->SetCastShadows(false);
		Sun->bUseInverseSquaredFalloff = false;
		Sun->LightFalloffExponent = 1.6f;
		Sun->SetAttenuationRadius(61500.f);
		Sun->SetIntensity(2.8f);
		Sun->SetLightColor(FLinearColor(1.f, .98f, .94f));
	}
}

#if WITH_EDITOR
void AOrbitalHabitat::GrowWoodland()
{
	Woodland->GenerateLocal(true);
}
#endif
