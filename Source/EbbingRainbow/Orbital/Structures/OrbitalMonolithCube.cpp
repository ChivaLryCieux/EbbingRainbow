#include "Orbital/Structures/OrbitalMonolithCube.h"
#include "Audio/ERCombatAudio.h"
#include "Campaign/Progression/ERInventorySubsystem.h"
#include "Campaign/Host/ERLayerGameModeBase.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERAssetCatalog.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Orbital/World/OrbitalSolarSystem.h"
#include "UObject/ConstructorHelpers.h"

AOrbitalMonolithCube::AOrbitalMonolithCube()
{
	PrimaryActorTick.bCanEverTick = false;

	CubeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CubeMesh"));
	RootComponent = CubeMesh;
	CubeMesh->SetMobility(EComponentMobility::Movable);
	CubeMesh->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	CubeMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	CubeMesh->SetCanEverAffectNavigation(false);
	CubeMesh->SetCastShadow(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeFinder.Succeeded())
	{
		CubeMesh->SetStaticMesh(CubeFinder.Object);
	}

	GlowLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("GlowLight"));
	GlowLight->SetupAttachment(CubeMesh);
	GlowLight->SetMobility(EComponentMobility::Movable);
	GlowLight->bUseInverseSquaredFalloff = true;
	GlowLight->SetIntensityUnits(ELightUnits::Candelas);
	GlowLight->SetIntensity(OrbitalLighting::LocalLampCandelas);
	GlowLight->SetAttenuationRadius(1240.f);
	GlowLight->SetSourceRadius(12.f);
	GlowLight->SetCastShadows(false);
	GlowLight->SetMaxDrawDistance(80000.f);
	GlowLight->SetRelativeLocation(FVector(0.f, 0.f, 44.f));
}

void AOrbitalMonolithCube::InitMonolithCube(const FLinearColor& InColor, const FVector& InSizeCm)
{
	const FVector SafeSize(FMath::Max(8.f, InSizeCm.X), FMath::Max(8.f, InSizeCm.Y), FMath::Max(8.f, InSizeCm.Z));
	CubeMesh->SetRelativeScale3D(SafeSize * 0.01f);
	HitRadius = FMath::Max(26.f, float(SafeSize.GetMax()) * 0.72f);

	if (UMaterialInterface* GlowBase = UERAssetCatalog::Load<UMaterialInterface>(this, TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow")))
	{
		CubeMID = UMaterialInstanceDynamic::Create(GlowBase, this);
		CubeMID->SetVectorParameterValue(TEXT("ColorA"), InColor);
		CubeMID->SetVectorParameterValue(TEXT("ColorB"), InColor * 0.65f);
		CubeMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 3.1f);
		CubeMID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.25f);
		CubeMesh->SetMaterial(0, CubeMID);
	}
	if (GlowLight)
	{
		GlowLight->SetLightColor(FMath::Lerp(FLinearColor::White, InColor, 0.43f));
		// 抵消父组件 CubeMesh 的非均匀缩放，保证光源相对偏移稳定在方柱顶部上方
		GlowLight->SetRelativeLocation(FVector(0.f, 0.f, 44.f / FMath::Max(0.08f, float(SafeSize.Z * 0.01f))));
	}
}

float AOrbitalMonolithCube::TakeDamage(
	float DamageAmount,
	FDamageEvent const& DamageEvent,
	AController* EventInstigator,
	AActor* DamageCauser)
{
	if (bBroken || DamageAmount <= 0.f)
	{
		return 0.f;
	}

	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	bBroken = true;

	if (CubeMesh)
	{
		CubeMesh->SetVisibility(false);
		CubeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (GlowLight)
	{
		GlowLight->SetVisibility(false);
	}
	SetActorEnableCollision(false);

	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::HitMarker, 0.72f);
		Audio->PlaySFXAtLocation(ESanctumSFX::CubeShatter, GetActorLocation(), 0.85f);
	}
	if (UWorld* World = GetWorld())
	{
		if (AERLayerGameModeBase* GM = World->GetAuthGameMode<AERLayerGameModeBase>())
		{
			GM->NotifyHitFeedback();
		}
	}

	// 沿星球局部法向上抛出一颗「铀电池」拾取物，落地后靠近自动吸入背包
	const FVector LaunchVel = GetActorUpVector() * 210.f + GetActorForwardVector() * 85.f;
	UERInventorySubsystem::SpawnItemPickup(this, TEXT("UraniumCell"), 1, GetActorLocation(), LaunchVel, 0.25f);

	return FMath::Max(Applied, DamageAmount);
}
