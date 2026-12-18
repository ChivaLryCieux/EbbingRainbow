#include "Orbital/OrbitalHabitat.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "PCGComponent.h"

AOrbitalHabitat::AOrbitalHabitat()
{
	if (UStaticMeshComponent* Hull = GetStaticMeshComponent())
	{
		Hull->SetMobility(EComponentMobility::Movable);
	}

	Orbit.OrbitIndex = 2;
	Orbit.SemiMajorAxis = 310000.0;
	Orbit.Eccentricity = 0.02f;
	Orbit.InclinationDeg = -2.2f;
	Orbit.AscendingNodeDeg = 135.f;
	Orbit.ArgPeriapsisDeg = 85.f;
	Orbit.InitialMeanAnomalyDeg = 0.f;
	Orbit.OrbitalPeriodSeconds = 340.f;
	Orbit.AxialSpinDegPerSec = 0.45f;
	Orbit.bProgradeAttitude = true;
	Orbit.AttitudeOffset = FRotator(18.f, 0.f, 0.f);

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

void AOrbitalHabitat::BeginPlay()
{
	Super::BeginPlay();
	EnsureMovableHierarchy();
}

void AOrbitalHabitat::EnsureMovableHierarchy()
{
	USceneComponent* Root = GetStaticMeshComponent();
	TInlineComponentArray<USceneComponent*> Comps(this);
	for (USceneComponent* Comp : Comps)
	{
		if (!Comp) continue;
		if (Comp->Mobility != EComponentMobility::Movable)
		{
			Comp->SetMobility(EComponentMobility::Movable);
		}
		if (Root && Cast<UInstancedStaticMeshComponent>(Comp) && Comp->GetAttachParent() != Root)
		{
			Comp->AttachToComponent(Root, FAttachmentTransformRules::KeepWorldTransform);
		}
	}
}

#if WITH_EDITOR
void AOrbitalHabitat::GrowWoodland()
{
	if (!Woodland)
	{
		return;
	}
	Woodland->CleanupLocalImmediate(true, true);
	TInlineComponentArray<UInstancedStaticMeshComponent*> OldISMs(this);
	for (UInstancedStaticMeshComponent* ISM : OldISMs)
	{
		if (ISM)
		{
			ISM->DestroyComponent();
		}
	}
	Woodland->GenerateLocal(true);
}
#endif
