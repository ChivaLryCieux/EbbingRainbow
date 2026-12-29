#include "Campaign/Combat/ERWeaponStation.h"
#include "Campaign/World/ERWorldRegistrySubsystem.h"
#include "Core/ERAssetCatalog.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr TCHAR GStationCubeMeshPath[] = TEXT("/Engine/BasicShapes/Cube.Cube");
	constexpr TCHAR GStationGlowMatPath[] = TEXT("/Game/Voxel/Materials/M_Voxel_Glow.M_Voxel_Glow");
}

AERWeaponStation::AERWeaponStation()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	CubeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CubeMesh"));
	RootComponent = CubeMesh;
	CubeMesh->SetMobility(EComponentMobility::Movable);
	CubeMesh->SetRelativeScale3D(FVector(0.62f));
	CubeMesh->SetCollisionProfileName(FName(TEXT("NoCollision")));
	CubeMesh->SetCanEverAffectNavigation(false);
	CubeMesh->SetCastShadow(true);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(GStationCubeMeshPath);
	if (CubeFinder.Succeeded())
	{
		CubeMesh->SetStaticMesh(CubeFinder.Object);
	}

	GlowLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("GlowLight"));
	GlowLight->SetupAttachment(CubeMesh);
	GlowLight->SetMobility(EComponentMobility::Movable);
	GlowLight->SetCastShadows(false);
	GlowLight->SetUseInverseSquaredFalloff(false);
	GlowLight->SetLightFalloffExponent(2.f);
	GlowLight->SetLightColor(FLinearColor(1.f, 0.78f, 0.38f));
	GlowLight->SetIntensity(2.2f);
	GlowLight->SetAttenuationRadius(380.f);
}

void AERWeaponStation::BeginPlay()
{
	Super::BeginPlay();
	if (UERWorldRegistrySubsystem* Registry = UERWorldRegistrySubsystem::Get(this))
	{
		Registry->RegisterWeaponStation(this);
	}

	// 公转随动交给挂接层级（Pivot → Oasis → WeaponStation），
	// 这里只记录相对父级的初始姿态；Tick 不再写世界变换。
	if (const USceneComponent* Root = GetRootComponent())
	{
		BaseRelativeLocation = Root->GetRelativeLocation();
		BaseRelativeRotation = Root->GetRelativeRotation();
	}
	SpinYaw = 0.f;

	if (!GradientMID)
	{
		UMaterialInterface* GlowBase = nullptr;
		if (UERAssetCatalog* Cat = UERAssetCatalog::Get(this))
		{
			GlowBase = Cat->LoadAsset<UMaterialInterface>(GStationGlowMatPath);
		}
		if (!GlowBase)
		{
			GlowBase = LoadObject<UMaterialInterface>(nullptr, GStationGlowMatPath);
		}
		if (GlowBase)
		{
			GradientMID = UMaterialInstanceDynamic::Create(GlowBase, this);
		}
	}
	if (GradientMID)
	{
		GradientMID->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(0.020f, 0.015f, 0.005f, 1.f));
		GradientMID->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(1.f, 0.72f, 0.25f, 1.f));
		GradientMID->SetVectorParameterValue(TEXT("GradientDir"), FLinearColor(0.55f, 0.35f, 0.85f, 0.f));
		GradientMID->SetScalarParameterValue(TEXT("GradientScale"), 185.f);
		GradientMID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.12f);
		GradientMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 1.5f);
		CubeMesh->SetMaterial(0, GradientMID);
	}
}

void AERWeaponStation::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UERWorldRegistrySubsystem* Registry = UERWorldRegistrySubsystem::Get(this))
	{
		Registry->UnregisterWeaponStation(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AERWeaponStation::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bAnimate)
	{
		return;
	}
	SpinYaw += 36.f * DeltaSeconds;
	const float Bob = FMath::Sin(GetWorld() ? GetWorld()->GetTimeSeconds() * 1.6f : 0.f) * 9.f;
	SetActorRelativeLocation(BaseRelativeLocation + FVector(0.f, 0.f, Bob));
	SetActorRelativeRotation(BaseRelativeRotation + FRotator(0.f, SpinYaw, 0.f));
}
