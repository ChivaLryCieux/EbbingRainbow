// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/DroneSystem/RecyclePoiActor.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERLog.h"
#include "Legacy/DroneSystem/RecycleSoundscapeSubsystem.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"

namespace RecyclePoiPrivate
{
	const TCHAR* const EmissiveMatPath = TEXT("/Game/WFCKit/Materials/M_WFC_Emissive.M_WFC_Emissive");

	struct FFieldStation
	{
		ERecyclePoiKind Kind;
		const TCHAR* Path;
		FLinearColor Light;
		const TCHAR* Sound;
		FVector Source;
		float Interval;
	};

	// Matches the two cabin anchors followed by the archive and the crash site.
	const FFieldStation Stations[] = {
		{ERecyclePoiKind::ObservationCabin, TEXT("/Game/Recycle/Observatory/SM_ER_Lookout.SM_ER_Lookout"), {1.f,.58f,.27f},
			TEXT("/Game/Audio/Recycle/SW_Field_Vane.SW_Field_Vane"), {-154,0,642}, 10.7f},
		{ERecyclePoiKind::ObservationCabin, TEXT("/Game/Recycle/Observatory/SM_ER_Relay.SM_ER_Relay"), {.46f,.81f,1.f},
			TEXT("/Game/Audio/Recycle/SW_Field_Relay.SW_Field_Relay"), {-234,-180,148}, 13.4f},
		{ERecyclePoiKind::Bunker07, TEXT("/Game/Recycle/Observatory/SM_ER_Archive07.SM_ER_Archive07"), {.67f,.86f,1.f},
			TEXT("/Game/Audio/Recycle/SW_Field_Reel.SW_Field_Reel"), {-117,0,124}, 11.2f},
		{ERecyclePoiKind::WreckageField, TEXT("/Game/Recycle/Observatory/SM_ER_Carrier.SM_ER_Carrier"), {.56f,.77f,1.f},
			TEXT("/Game/Audio/Recycle/SW_Field_Arc.SW_Field_Arc"), {-55,50,335}, 5.9f}
	};
}

ARecyclePoiActor::ARecyclePoiActor()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Root->SetMobility(EComponentMobility::Static);

	Structure = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FieldStation"));
	Structure->SetupAttachment(Root);
	Structure->SetMobility(EComponentMobility::Static);
	Structure->SetRelativeRotation(FRotator(0,-90,0));
	Structure->SetCollisionProfileName(TEXT("BlockAll"));
	Structure->SetCanEverAffectNavigation(false);
	Structure->SetReceivesDecals(false);

	DeskObject = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DeskObject"));
	DeskObject->SetupAttachment(Root);
	DeskObject->SetMobility(EComponentMobility::Static);
	DeskObject->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DeskObject->SetCullDistance(4800.f);

	PoiLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("PoiLight"));
	PoiLight->SetupAttachment(Root);
	PoiLight->SetIntensityUnits(ELightUnits::Candelas);
	PoiLight->SetCastShadows(false);
	PoiLight->SetVolumetricScatteringIntensity(.32f);

	Porch = CreateDefaultSubobject<UPointLightComponent>(TEXT("Threshold"));
	Porch->SetupAttachment(Root);
	Porch->SetIntensityUnits(ELightUnits::Candelas);
	Porch->SetCastShadows(false);
	Porch->SetVolumetricScatteringIntensity(.23f);
	Porch->SetAttenuationRadius(630.f);
}

UStaticMesh* ARecyclePoiActor::LoadStationMesh(int32 Index)
{
	return Index >= 0 && Index < UE_ARRAY_COUNT(RecyclePoiPrivate::Stations)
		? LoadObject<UStaticMesh>(nullptr, RecyclePoiPrivate::Stations[Index].Path) : nullptr;
}

USoundWave* ARecyclePoiActor::LoadStationSound(int32 Index)
{
	return Index >= 0 && Index < UE_ARRAY_COUNT(RecyclePoiPrivate::Stations)
		? LoadObject<USoundWave>(nullptr, RecyclePoiPrivate::Stations[Index].Sound) : nullptr;
}

bool ARecyclePoiActor::ConfigureStation(int32 Index)
{
	UStaticMesh* Mesh = LoadStationMesh(Index);
	if (!Mesh || Mesh->GetMaterialIndex(TEXT("Signal")) == INDEX_NONE)
	{
		UE_LOG(LogERRecycle, Error, TEXT("[RecyclePoi] FAIL missing station or signal slot %d"), Index);
		return false;
	}
	StationIndex = Index;
	PoiKind = RecyclePoiPrivate::Stations[Index].Kind;
	ExclusionRadiusCm = GetExclusionRadiusForKind(PoiKind);
	Structure->SetStaticMesh(Mesh);
	DeskObject->SetStaticMesh(nullptr);
	if (PoiKind == ERecyclePoiKind::ObservationCabin)
	{
		// Both desks are 1.029 m above the anchor. The fan pivots at its foot.
		UStaticMesh* Fan = LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Fishermans_Cabin/Meshes/Deskfan/SM_Deskfan_01.SM_Deskfan_01"));
		if (!Fan) { return false; }
		DeskObject->SetStaticMesh(Fan);
		DeskObject->SetRelativeLocation(FVector(Index==0 ? 77 : 183,-203,103));
		DeskObject->SetRelativeRotation(FRotator(0,Index==0 ? 23 : -31,0));
		DeskObject->SetRelativeScale3D(FVector(1.28));
	}
	const bool bArchive = PoiKind == ERecyclePoiKind::Bunker07;
	const bool bCrash = PoiKind == ERecyclePoiKind::WreckageField;
	PoiLight->SetRelativeLocation(GetLightLocalLocation(PoiKind));
	PoiLight->SetLightColor(RecyclePoiPrivate::Stations[Index].Light);
	PoiLight->SetAttenuationRadius(GetLightAttenuationRadius(PoiKind));
	PoiLight->SetIntensity(GetLightBaseIntensity(PoiKind));
	Porch->SetRelativeLocation(bCrash ? FVector(416,0,205) : bArchive ? FVector(664,0,305) : FVector(363,0,264));
	Porch->SetLightColor(bCrash || bArchive ? FLinearColor(1,.43f,.13f) : RecyclePoiPrivate::Stations[Index].Light);
	Porch->SetIntensity(bCrash ? 46.f : bArchive ? 250.f : 95.f);
	return true;
}

void ARecyclePoiActor::BeginPlay()
{
	Super::BeginPlay();
	if (!Structure->GetStaticMesh())
	{
		const int32 DefaultIndex = PoiKind == ERecyclePoiKind::Bunker07 ? 2 :
			PoiKind == ERecyclePoiKind::WreckageField ? 3 : 0;
		if (!ConfigureStation(DefaultIndex)) { return; }
	}
	PhaseSeed = StationIndex * 1.371f;
	StationSound = LoadStationSound(StationIndex);
	NextSoundTime = 0.5f + PhaseSeed;
	if (UMaterialInterface* EmissiveBase = LoadObject<UMaterialInterface>(nullptr, RecyclePoiPrivate::EmissiveMatPath))
	{
		FlickerMID = UMaterialInstanceDynamic::Create(EmissiveBase, this);
		FlickerMID->SetVectorParameterValue(TEXT("EmissiveColor"), PoiLight->GetLightColor());
		Structure->SetMaterialByName(TEXT("Signal"),FlickerMID);
	}
	ApplyFlickerLevel(EvaluateFlickerLevel(GetLightMode(), 0.f, PhaseSeed));
	UE_LOG(LogERRecycle,Log,TEXT("[RecyclePoi] station=%d mesh=%s signal=%d"),
		StationIndex,*Structure->GetStaticMesh()->GetName(),FlickerMID != nullptr);
}

void ARecyclePoiActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ElapsedSeconds += DeltaSeconds;
	const float Level = EvaluateFlickerLevel(GetLightMode(), ElapsedSeconds, PhaseSeed);
	ApplyFlickerLevel(Level);
	if (StationSound && ElapsedSeconds >= NextSoundTime)
	{
		UpdateStationSound(Level);
	}
}

void ARecyclePoiActor::UpdateStationSound(float Level)
{
	// Only the main discharge in each burst clears this threshold.
	if (GetLightMode() == ERecyclePoiLightMode::SparkBurst && Level < .68f) { return; }
	NextSoundTime = ElapsedSeconds + .5f;
	const URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this);
	if (!Soundscape || !Soundscape->IsAudioAvailable() || !Soundscape->GetMechanicalAttenuation()) { return; }
	const RecyclePoiPrivate::FFieldStation& Station = RecyclePoiPrivate::Stations[StationIndex];
	const FVector Source = GetActorTransform().TransformPosition(Station.Source);
	const APlayerCameraManager* Listener = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!Listener || FVector::DistSquared(Listener->GetCameraLocation(), Source) > FMath::Square(3000.0)) { return; }

	const float Variation = FMath::Sin(ElapsedSeconds * 1.27f + PhaseSeed);
	UGameplayStatics::PlaySoundAtLocation(this, StationSound, Source, .55f, 1.f + .038f * Variation,
		0.f, Soundscape->GetMechanicalAttenuation());
	NextSoundTime = ElapsedSeconds + Station.Interval + (GetLightMode() == ERecyclePoiLightMode::SparkBurst ? 0.f : 2.f * Variation);
}

bool ARecyclePoiActor::IsPointInsideExclusion(const FVector& WorldPos, float ExtraMarginCm) const
{
	const float Radius = ExclusionRadiusCm + FMath::Max(0.0f, ExtraMarginCm);
	return FVector::DistSquared2D(WorldPos, GetActorLocation()) <= Radius * Radius;
}

void ARecyclePoiActor::ApplyFlickerLevel(float Level)
{
	const float Clamped = FMath::Clamp(Level, 0.0f, 1.0f);
	if (PoiLight)
	{
		PoiLight->SetIntensity(GetLightBaseIntensity(PoiKind) * Clamped);
	}
	if (FlickerMID)
	{
		FlickerMID->SetScalarParameterValue(TEXT("EmissiveStrength"), FMath::Lerp(0.12f, 5.0f, Clamped));
	}
}

float ARecyclePoiActor::GetExclusionRadiusForKind(const ERecyclePoiKind Kind)
{
	switch (Kind)
	{
	case ERecyclePoiKind::Bunker07: return 1100.0f;
	case ERecyclePoiKind::WreckageField: return 1450.0f;
	case ERecyclePoiKind::ObservationCabin:
	default: return 800.0f;
	}
}

ERecyclePoiLightMode ARecyclePoiActor::GetLightModeForKind(const ERecyclePoiKind Kind)
{
	return (Kind == ERecyclePoiKind::WreckageField) ? ERecyclePoiLightMode::SparkBurst : ERecyclePoiLightMode::EmergencyCold;
}

FVector ARecyclePoiActor::GetLightLocalLocation(const ERecyclePoiKind Kind)
{
	switch (Kind)
	{
	case ERecyclePoiKind::Bunker07: return FVector(227, 0, 323);
	case ERecyclePoiKind::WreckageField: return FVector(-55, 50, 335);
	case ERecyclePoiKind::ObservationCabin:
	default: return FVector(45, 0, 266);
	}
}

float ARecyclePoiActor::GetLightBaseIntensity(const ERecyclePoiKind Kind)
{
	switch (Kind)
	{
	case ERecyclePoiKind::Bunker07: return 1300.0f;
	case ERecyclePoiKind::WreckageField: return 2100.0f;
	case ERecyclePoiKind::ObservationCabin:
	default: return 850.0f;
	}
}

float ARecyclePoiActor::GetLightAttenuationRadius(const ERecyclePoiKind Kind)
{
	switch (Kind)
	{
	case ERecyclePoiKind::Bunker07: return 1900.0f;
	case ERecyclePoiKind::WreckageField: return 1300.0f;
	case ERecyclePoiKind::ObservationCabin:
	default: return 1500.0f;
	}
}

float ARecyclePoiActor::EvaluateFlickerLevel(const ERecyclePoiLightMode Mode, const float TimeSeconds, const float PhaseSeed)
{
	if (Mode == ERecyclePoiLightMode::SparkBurst)
	{
		constexpr float Cycle = 2.1f;
		const float Phase = FMath::Fmod(TimeSeconds + PhaseSeed * Cycle, Cycle) / Cycle;
		if (Phase > 0.52f && Phase <= 0.585f)
		{
			return FMath::Clamp(0.85f + 0.15f * FMath::Sin(TimeSeconds * 90.0f + PhaseSeed * 40.0f), 0.0f, 1.0f);
		}
		if (Phase > 0.61f && Phase <= 0.645f) { return 0.35f; }
		if (Phase > 0.68f && Phase <= 0.70f) { return 0.55f; }
		return 0.03f + 0.02f * (0.5f + 0.5f * FMath::Sin(TimeSeconds * 3.0f + PhaseSeed * 20.0f));
	}

	constexpr float Cycle = 4.3f;
	const float Phase = FMath::Fmod(TimeSeconds + PhaseSeed * Cycle, Cycle) / Cycle;
	if (Phase > 0.58f && Phase <= 0.66f) { return 0.04f; }
	if (Phase > 0.81f && Phase <= 0.845f) { return 0.12f; }
	if (Phase > 0.34f && Phase <= 0.365f) { return 0.35f; }
	const float Jitter = 0.92f + 0.08f * FMath::Sin(TimeSeconds * 23.0f + PhaseSeed * 71.0f) * FMath::Sin(TimeSeconds * 7.3f + PhaseSeed * 31.0f);
	return FMath::Clamp(Jitter, 0.0f, 1.0f);
}
