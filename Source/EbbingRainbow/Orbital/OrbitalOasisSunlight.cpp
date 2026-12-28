#include "Orbital/OrbitalSceneBuilder.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Orbital/OrbitalHabitat.h"

void AOrbitalStageActor::InitOasisSunlight()
{
	if (!SolarKey.IsValid() || !FindBodyByKind(EOrbitalBodyKind::BarrelStation))
	{
		return;
	}
	if (UMaterialInterface* Mask = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/Orbital/Oasis/M_OasisSunWindows.M_OasisSunWindows")))
	{
		OasisWindows = UMaterialInstanceDynamic::Create(Mask, this);
		// Concentrate shadow resolution inside the cylinder. The two light functions
		// partition the same flux with the shadowed stellar point light.
		CanopyWindows = UMaterialInstanceDynamic::Create(Mask, this);
		CanopyWindows->SetScalarParameterValue(TEXT("SunPass"), 1.f);
		CanopySun = NewObject<USpotLightComponent>(this, TEXT("OasisCanopySun"));
		CanopySun->SetupAttachment(GetRootComponent());
		CanopySun->SetMobility(EComponentMobility::Movable);
		CanopySun->SetIntensityUnits(ELightUnits::Candelas);
		CanopySun->SetIntensity(SolarKey->Intensity);
		CanopySun->SetUseTemperature(true);
		CanopySun->SetTemperature(SolarKey->Temperature);
		CanopySun->SetAttenuationRadius(SolarKey->AttenuationRadius);
		CanopySun->SetOuterConeAngle(5.f);
		CanopySun->SetInnerConeAngle(4.2f);
		// Narrow effective emitter for leaf penumbrae. The glass boundary
		// still uses the full apparent radius of the stellar disc.
		CanopySun->SetSourceRadius(7600.f);
		CanopySun->SetCastShadows(true);
		CanopySun->SetIndirectLightingIntensity(0.f);
		CanopySun->SetVolumetricScatteringIntensity(0.f);
		CanopySun->SetLightFunctionMaterial(CanopyWindows);
		CanopySun->SetLightFunctionFadeDistance(400000.f);
		CanopySun->SetLightFunctionDisabledBrightness(0.f);
		CanopySun->SetVisibility(false);
		CanopySun->RegisterComponent();
		UpdateOasisSunlight();
	}
}

void AOrbitalStageActor::UpdateOasisSunlight()
{
	UPointLightComponent* Key = SolarKey.Get();
	if (!Key || !OasisWindows) return;
	const FOrbitalBodyRuntime* Body = FindBodyByKind(EOrbitalBodyKind::BarrelStation);
	AOrbitalHabitat* Oasis = Body ? Cast<AOrbitalHabitat>(Body->PrimaryActor.Get()) : nullptr;
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const APawn* Viewer = PC ? PC->GetPawn() : nullptr;
	// Avoid the additional deferred light-function pass on distant planets.
	constexpr float FadeCm = 400000.f;
	if (!Oasis || (Viewer && FVector::DistSquared(Viewer->GetActorLocation(), Oasis->GetActorLocation())
		> FMath::Square(double(FadeCm) + 110000.)))
	{
		if (Key->LightFunctionMaterial == OasisWindows) Key->SetLightFunctionMaterial(nullptr);
		CanopySun->SetVisibility(false);
		return;
	}

	const FTransform& T = Oasis->GetActorTransform();
	const FVector Offset = Key->GetComponentLocation() - T.GetLocation();
	const FVector Scale = T.GetScale3D().GetAbs().ComponentMax(FVector(.001));
	const double ViewerDistance = Viewer ? FVector::Dist(Viewer->GetActorLocation(), T.GetLocation()) : 0.;
	const bool bProject = ViewerDistance < (CanopySun->IsVisible() ? 200000. : 180000.);
	CanopySun->SetVisibility(bProject);
	if (bProject)
	{
		CanopySun->SetWorldLocationAndRotation(Key->GetComponentLocation(), (-Offset).Rotation());
	}
	const FVector SunLocal = T.InverseTransformPosition(Key->GetComponentLocation()) * .01;
	Oasis->SetLocalSun(SunLocal);
	OasisWindows->SetScalarParameterValue(TEXT("SunPass"), bProject ? -1.f : 0.f);
	for (UMaterialInstanceDynamic* Window : {OasisWindows.Get(), CanopyWindows.Get()})
	{
		if (!bProject && Window == CanopyWindows) continue;
		auto Upload = [Window](FName Name, FVector Value)
		{
			Window->SetVectorParameterValue(Name, FLinearColor(Value.X, Value.Y, Value.Z, 1.f));
		};
		Upload(TEXT("Centre"), T.GetLocation());
		Upload(TEXT("RowX"), T.GetUnitAxis(EAxis::X) * (.01 / Scale.X));
		Upload(TEXT("RowY"), T.GetUnitAxis(EAxis::Y) * (.01 / Scale.Y));
		Upload(TEXT("RowZ"), T.GetUnitAxis(EAxis::Z) * (.01 / Scale.Z));
		Upload(TEXT("SunLocal"), SunLocal);
		Window->SetScalarParameterValue(TEXT("SunlitGain"), Oasis->SunlitGain);
		Window->SetScalarParameterValue(TEXT("Transmission"), Oasis->WindowTransmission);
		const float Disc = SunActor ? SunActor->SunRadius : OrbitalLighting::PhotosphereRadius;
		Window->SetScalarParameterValue(TEXT("SunSlope"), Disc / FMath::Max(1., Offset.Length()));
	}
	if (Key->LightFunctionMaterial != OasisWindows)
	{
		Key->SetLightFunctionFadeDistance(FadeCm);
		Key->SetLightFunctionDisabledBrightness(1.f);
		Key->SetLightFunctionMaterial(OasisWindows);
	}
}
