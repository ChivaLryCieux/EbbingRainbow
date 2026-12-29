#include "Orbital/World/OrbitalSolarLightingSubsystem.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Core/ERAssetCatalog.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Orbital/World/OrbitalEditableActors.h"
#include "Orbital/Oasis/OrbitalHabitat.h"
#include "Orbital/World/OrbitalSceneBuilder.h"

UOrbitalSolarLightingSubsystem* UOrbitalSolarLightingSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UOrbitalSolarLightingSubsystem>() : nullptr;
}

bool UOrbitalSolarLightingSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld();
}

void UOrbitalSolarLightingSubsystem::Deinitialize()
{
	Shutdown();
	Super::Deinitialize();
}

void UOrbitalSolarLightingSubsystem::Shutdown()
{
	if (UPointLightComponent* Key = SolarKey.Get(); IsValid(Key) && OasisWindows && Key->LightFunctionMaterial == OasisWindows)
	{
		Key->SetLightFunctionMaterial(nullptr);
	}
	if (IsValid(SolarSyncComp))
	{
		SolarSyncComp->DestroyComponent();
	}
	if (IsValid(LocalSolarSun))
	{
		LocalSolarSun->DestroyComponent();
	}
	if (IsValid(CanopySun))
	{
		CanopySun->DestroyComponent();
	}
	SolarSyncComp = nullptr;
	LocalSolarSun = nullptr;
	CanopySun = nullptr;
	OasisWindows = nullptr;
	CanopyWindows = nullptr;
	LocalSolarWindows = nullptr;
	StageActor.Reset();
	SolarKey.Reset();
	LastSyncedFrame = MAX_uint64;
}

void UOrbitalSolarLightingSubsystem::InitializeForStage(AOrbitalStageActor& InStage, UPointLightComponent* InSolarKey)
{
	Shutdown();
	if (!IsValid(InSolarKey))
	{
		return;
	}
	StageActor = &InStage;
	SolarKey = InSolarKey;

	UMaterialInterface* Mask = UERAssetCatalog::Load<UMaterialInterface>(
		&InStage, TEXT("/Game/Orbital/Oasis/M_OasisSunWindows.M_OasisSunWindows"));
	if (!Mask)
	{
		return;
	}

	OasisWindows = UMaterialInstanceDynamic::Create(Mask, this);
	LocalSolarWindows = UMaterialInstanceDynamic::Create(Mask, this);
	if (!OasisWindows || !LocalSolarWindows)
	{
		return;
	}
	LocalSolarWindows->SetScalarParameterValue(TEXT("LocalMode"), 1.f);

	// Concentrate shadow resolution inside the cylinder when Oasis is present.
	// The light functions partition the same flux across CanopySun, LocalSolarSun, and SolarKey.
	if (InStage.FindBodyByKind(EOrbitalBodyKind::BarrelStation))
	{
		CanopyWindows = UMaterialInstanceDynamic::Create(Mask, this);
		if (CanopyWindows)
		{
			CanopyWindows->SetScalarParameterValue(TEXT("SunPass"), 1.f);
			CanopyWindows->SetScalarParameterValue(TEXT("LocalMode"), 0.f);
			CanopyWindows->SetScalarParameterValue(TEXT("LocalRadius"), 0.f);
		}
		CanopySun = NewObject<USpotLightComponent>(&InStage, NAME_None, RF_Transient);
		CanopySun->SetupAttachment(InStage.GetRootComponent());
		CanopySun->SetMobility(EComponentMobility::Movable);
		CanopySun->SetIntensityUnits(ELightUnits::Candelas);
		CanopySun->SetIntensity(InSolarKey->Intensity);
		CanopySun->SetUseTemperature(true);
		CanopySun->SetTemperature(InSolarKey->Temperature);
		CanopySun->SetAttenuationRadius(InSolarKey->AttenuationRadius);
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
	}

	// Camera-centered VSM clipmap directional component replaces the coarse
	// 6-face point-light cubemap shadows inside LocalRadiusCm while keeping
	// SolarKey's radial inverse-square lighting and shadows enabled beyond it.
	LocalSolarSun = NewObject<UDirectionalLightComponent>(&InStage, NAME_None, RF_Transient);
	LocalSolarSun->SetupAttachment(InStage.GetRootComponent());
	LocalSolarSun->SetMobility(EComponentMobility::Movable);
	LocalSolarSun->SetLightingChannels(true, false, false);
	LocalSolarSun->SetUseTemperature(true);
	LocalSolarSun->SetTemperature(InSolarKey->Temperature);
	LocalSolarSun->SetLightColor(InSolarKey->GetLightColor());
	LocalSolarSun->SetSpecularScale(InSolarKey->SpecularScale);
	LocalSolarSun->SetDiffuseScale(InSolarKey->DiffuseScale);
	LocalSolarSun->SetIndirectLightingIntensity(0.f);
	LocalSolarSun->SetVolumetricScatteringIntensity(0.f);
	LocalSolarSun->bAtmosphereSunLight = false;
	LocalSolarSun->bCastShadowsOnClouds = false;
	LocalSolarSun->bCastShadowsOnAtmosphere = false;
	LocalSolarSun->SetCastShadows(true);
	LocalSolarSun->CastDynamicShadows = true;
	LocalSolarSun->SetShadowBias(0.5f);
	LocalSolarSun->SetShadowSlopeBias(0.65f);
	LocalSolarSun->SetDynamicShadowDistanceMovableLight(250000.f);
	LocalSolarSun->SetLightFunctionMaterial(LocalSolarWindows);
	LocalSolarSun->SetLightFunctionFadeDistance(320000.f);
	LocalSolarSun->SetLightFunctionDisabledBrightness(0.f);
	LocalSolarSun->SetVisibility(false);
	LocalSolarSun->RegisterComponent();

	SolarSyncComp = NewObject<UOrbitalSolarSyncComponent>(&InStage, NAME_None, RF_Transient);
	SolarSyncComp->RegisterComponent();

	SyncLighting(true);
}

void UOrbitalSolarLightingSubsystem::SyncLighting(bool bForce)
{
	AOrbitalStageActor* Stage = StageActor.Get();
	UPointLightComponent* Key = SolarKey.Get();
	if (!IsValid(Stage) || !IsValid(Key) || !OasisWindows)
	{
		return;
	}
	if (!bForce && LastSyncedFrame == GFrameCounter)
	{
		return;
	}
	LastSyncedFrame = GFrameCounter;

	const FOrbitalBodyRuntime* Body = Stage->FindBodyByKind(EOrbitalBodyKind::BarrelStation);
	AOrbitalHabitat* Oasis = Body ? Cast<AOrbitalHabitat>(Body->PrimaryActor.Get()) : nullptr;
	UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Viewer = PC ? PC->GetPawn() : nullptr;
	const AActor* ViewTarget = PC ? PC->GetViewTarget() : nullptr;

	FVector AnchorPos = FVector::ZeroVector;
	if (ViewTarget)
	{
		AnchorPos = ViewTarget->GetActorLocation();
	}
	else if (Viewer)
	{
		AnchorPos = Viewer->GetActorLocation();
	}
	else if (Oasis)
	{
		AnchorPos = Oasis->GetActorLocation();
	}

	FVector CamLoc = AnchorPos;
	FRotator CamRot = FRotator::ZeroRotator;
	if (PC)
	{
		PC->GetPlayerViewPoint(CamLoc, CamRot);
	}

	const FVector SunLoc = Key->GetComponentLocation();
	const double DistFromSun = (AnchorPos - SunLoc).Size();
	const bool bKeyShadowOn = Key->CastShadows && Key->CastDynamicShadows && Key->IsVisible();
	const bool bUseLocalSun = LocalSolarSun &&
		(DistFromSun > (LocalSolarSun->IsVisible() ? 330000.0 : 360000.0));

	// Avoid the additional deferred light-function pass on distant planets.
	constexpr float FadeCm = 400000.f;
	constexpr float LocalRadiusCm = 220000.f;
	const bool bNearOasis = Oasis &&
		(FVector::DistSquared(AnchorPos, Oasis->GetActorLocation()) <= FMath::Square(double(FadeCm) + 110000.));
	const bool bProject = bNearOasis && CanopySun &&
		(FVector::Dist(AnchorPos, Oasis->GetActorLocation()) < (CanopySun->IsVisible() ? 200000. : 180000.));

	if (CanopySun)
	{
		CanopySun->SetVisibility(bProject);
		if (bProject && Oasis)
		{
			const FVector Offset = SunLoc - Oasis->GetActorLocation();
			CanopySun->SetWorldLocationAndRotation(SunLoc, (-Offset).Rotation());
		}
	}

	if (!bNearOasis && !bUseLocalSun)
	{
		if (Key->LightFunctionMaterial == OasisWindows) Key->SetLightFunctionMaterial(nullptr);
		if (CanopySun) CanopySun->SetVisibility(false);
		if (LocalSolarSun) LocalSolarSun->SetVisibility(false);
		return;
	}

	if (LocalSolarSun)
	{
		LocalSolarSun->SetVisibility(bUseLocalSun);
		LocalSolarSun->SetCastShadows(bUseLocalSun && bKeyShadowOn);
		if (bUseLocalSun)
		{
			const FVector SunToAnchor = (AnchorPos - SunLoc).GetSafeNormal();
			LocalSolarSun->SetWorldRotation(SunToAnchor.Rotation());

			const double DistMeters = FMath::Max(1.0, DistFromSun * 0.01);
			const double RadialRatio = FMath::Clamp(DistFromSun / FMath::Max(1.0, double(Key->AttenuationRadius)), 0.0, 1.0);
			const double R4 = RadialRatio * RadialRatio * RadialRatio * RadialRatio;
			const double WindowFalloff = FMath::Square(FMath::Max(0.0, 1.0 - R4));
			const float Lux = float((double(Key->Intensity) / (DistMeters * DistMeters)) * WindowFalloff);
			LocalSolarSun->SetIntensity(Lux);
			LocalSolarSun->SetTemperature(Key->Temperature);
			LocalSolarSun->SetLightColor(Key->GetLightColor());

			const float FullAngleDeg = float(2.0 * FMath::RadiansToDegrees(
				FMath::Asin(FMath::Clamp(double(Key->SourceRadius) / FMath::Max(1.0, DistFromSun), 0.0, 0.5))));
			LocalSolarSun->SetLightSourceAngle(FMath::Clamp(FullAngleDeg, 0.5357f, 3.0f));
		}
	}

	auto UploadVec = [](UMaterialInstanceDynamic* MID, FName Name, const FVector& Value)
	{
		if (MID) MID->SetVectorParameterValue(Name, FLinearColor(Value.X, Value.Y, Value.Z, 1.f));
	};

	OasisWindows->SetScalarParameterValue(TEXT("SunPass"), bProject ? -1.f : 0.f);
	OasisWindows->SetScalarParameterValue(TEXT("LocalMode"), bUseLocalSun ? -1.f : 0.f);
	OasisWindows->SetScalarParameterValue(TEXT("LocalRadius"), bUseLocalSun ? LocalRadiusCm : 0.f);
	UploadVec(OasisWindows, TEXT("LocalCenter"), CamLoc);

	if (LocalSolarWindows)
	{
		LocalSolarWindows->SetScalarParameterValue(TEXT("SunPass"), bProject ? -1.f : 0.f);
		LocalSolarWindows->SetScalarParameterValue(TEXT("LocalMode"), 1.f);
		LocalSolarWindows->SetScalarParameterValue(TEXT("LocalRadius"), bUseLocalSun ? LocalRadiusCm : 0.f);
		UploadVec(LocalSolarWindows, TEXT("LocalCenter"), CamLoc);
	}

	if (bNearOasis && Oasis)
	{
		const FTransform& T = Oasis->GetActorTransform();
		const FVector Offset = SunLoc - T.GetLocation();
		const FVector Scale = T.GetScale3D().GetAbs().ComponentMax(FVector(.001));
		const FVector SunLocal = T.InverseTransformPosition(SunLoc) * .01;
		Oasis->SetLocalSun(SunLocal);

		const AOrbitalSunActor* SunActor = Stage->GetSunActor();
		const float Disc = SunActor ? SunActor->SunRadius : OrbitalLighting::PhotosphereRadius;
		const float SunSlope = Disc / FMath::Max(1., Offset.Length());
		for (UMaterialInstanceDynamic* Window : {OasisWindows.Get(), LocalSolarWindows.Get(), CanopyWindows.Get()})
		{
			if (!Window) continue;
			if (!bProject && Window == CanopyWindows) continue;
			if (!bUseLocalSun && Window == LocalSolarWindows) continue;
			UploadVec(Window, TEXT("Centre"), T.GetLocation());
			UploadVec(Window, TEXT("RowX"), T.GetUnitAxis(EAxis::X) * (.01 / Scale.X));
			UploadVec(Window, TEXT("RowY"), T.GetUnitAxis(EAxis::Y) * (.01 / Scale.Y));
			UploadVec(Window, TEXT("RowZ"), T.GetUnitAxis(EAxis::Z) * (.01 / Scale.Z));
			UploadVec(Window, TEXT("SunLocal"), SunLocal);
			Window->SetScalarParameterValue(TEXT("SunlitGain"), Oasis->SunlitGain);
			Window->SetScalarParameterValue(TEXT("Transmission"), Oasis->WindowTransmission);
			Window->SetScalarParameterValue(TEXT("SunSlope"), SunSlope);
		}
	}
	else
	{
		UploadVec(OasisWindows, TEXT("RowX"), FVector::ZeroVector);
		UploadVec(LocalSolarWindows, TEXT("RowX"), FVector::ZeroVector);
	}

	if (Key->LightFunctionMaterial != OasisWindows)
	{
		Key->SetLightFunctionFadeDistance(FadeCm);
		Key->SetLightFunctionDisabledBrightness(1.f);
		Key->SetLightFunctionMaterial(OasisWindows);
	}
}
