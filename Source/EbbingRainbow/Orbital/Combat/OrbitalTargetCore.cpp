#include "Orbital/Combat/OrbitalTargetCore.h"
#include "Audio/ERCombatAudio.h"
#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERAssetCatalog.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Orbital/World/OrbitalEditableActors.h"
#include "Orbital/Mode/OrbitalGameMode.h"
#include "UObject/ConstructorHelpers.h"

AOrbitalTargetCore::AOrbitalTargetCore()
{
	PrimaryActorTick.bCanEverTick = true;

	HitSphere = CreateDefaultSubobject<USphereComponent>(TEXT("HitSphere"));
	HitSphere->SetMobility(EComponentMobility::Movable);
	RootComponent = HitSphere;
	HitSphere->InitSphereRadius(68.f);
	HitSphere->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	HitSphere->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitSphere->SetCanEverAffectNavigation(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* SphereMesh = SphereFinder.Succeeded() ? SphereFinder.Object : nullptr;
	UStaticMesh* CubeMesh = CubeFinder.Succeeded() ? CubeFinder.Object : nullptr;

	CoreMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CoreMesh"));
	CoreMesh->SetupAttachment(RootComponent);
	CoreMesh->SetMobility(EComponentMobility::Movable);
	CoreMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	CoreMesh->SetCastShadow(false);
	CoreMesh->SetRelativeScale3D(FVector(0.62f));
	if (SphereMesh)
	{
		CoreMesh->SetStaticMesh(SphereMesh);
	}

	FrameMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FrameMesh"));
	FrameMesh->SetupAttachment(RootComponent);
	FrameMesh->SetMobility(EComponentMobility::Movable);
	FrameMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	FrameMesh->SetCastShadow(false);
	FrameMesh->SetRelativeScale3D(FVector(0.88f, 0.88f, 0.14f));
	if (CubeMesh)
	{
		FrameMesh->SetStaticMesh(CubeMesh);
	}

	GlowLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("GlowLight"));
	GlowLight->SetupAttachment(RootComponent);
	GlowLight->SetMobility(EComponentMobility::Movable);
	GlowLight->bUseInverseSquaredFalloff = true;
	GlowLight->SetIntensityUnits(ELightUnits::Candelas);
	GlowLight->SetIntensity(OrbitalLighting::TargetGlowCandelas);
	GlowLight->SetAttenuationRadius(680.f);
	GlowLight->SetSourceRadius(18.f);
	GlowLight->SetCastShadows(false);
	GlowLight->SetMaxDrawDistance(80000.f);
}

void AOrbitalTargetCore::InitTarget(const FLinearColor& InColor, int32 InIndex)
{
	BaseColor = InColor;
	TargetIndex = InIndex;
	SpinPhase = float(InIndex) * 1.15f;

	if (UMaterialInterface* GlowBase = UERAssetCatalog::Load<UMaterialInterface>(this, TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow")))
	{
		CoreMID = UMaterialInstanceDynamic::Create(GlowBase, this);
		CoreMID->SetVectorParameterValue(TEXT("ColorA"), BaseColor);
		CoreMID->SetVectorParameterValue(TEXT("ColorB"), BaseColor * 0.7f);
		CoreMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 5.5f);
		CoreMID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.5f);
		CoreMesh->SetMaterial(0, CoreMID);
	}
	if (UMaterialInterface* DarkMat = UERAssetCatalog::Load<UMaterialInterface>(this, TEXT("/Game/Orbital/Materials/M_OrbitalPrecast.M_OrbitalPrecast")))
	{
		UMaterialInstanceDynamic* FrameMID = UMaterialInstanceDynamic::Create(DarkMat, this);
		FrameMID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.08f, 0.09f, 0.12f));
		FrameMesh->SetMaterial(0, FrameMID);
	}
	if (GlowLight)
	{
		GlowLight->SetLightColor(BaseColor);
	}
}

void AOrbitalTargetCore::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bShattered)
	{
		return;
	}

	if (FlashTimer > 0.f)
	{
		FlashTimer = FMath::Max(0.f, FlashTimer - DeltaSeconds);
		if (CoreMID)
		{
			const float T = FlashTimer / 0.14f;
			CoreMID->SetVectorParameterValue(TEXT("ColorA"), FMath::Lerp(BaseColor, FLinearColor::White, T));
			CoreMID->SetScalarParameterValue(TEXT("EmissiveStrength"), FMath::Lerp(5.5f, 16.f, T));
		}
	}

	// 远距目标核心跳过逐帧纯装饰旋转（> 2.5 km 肉眼不可辨别旋转姿态）
	if (const UWorld* World = GetWorld())
	{
		const APlayerController* PC = World->GetFirstPlayerController();
		const APawn* Viewer = PC ? PC->GetPawn() : nullptr;
		if (Viewer && FVector::DistSquared(Viewer->GetActorLocation(), GetActorLocation()) > FMath::Square(250000.0))
		{
			return;
		}
	}

	SpinPhase += DeltaSeconds;
	if (CoreMesh)
	{
		CoreMesh->SetRelativeRotation(FRotator(SpinPhase * 34.f, SpinPhase * 52.f, 0.f));
	}
	if (FrameMesh)
	{
		FrameMesh->SetRelativeRotation(FRotator(SpinPhase * 24.f, -SpinPhase * 68.f, 45.f));
	}
}

float AOrbitalTargetCore::GetHitRadius() const
{
	return HitSphere ? HitSphere->GetScaledSphereRadius() : 68.f;
}

float AOrbitalTargetCore::TakeDamage(
	float DamageAmount,
	FDamageEvent const& DamageEvent,
	AController* EventInstigator,
	AActor* DamageCauser)
{
	if (bShattered || DamageAmount <= 0.f)
	{
		return 0.f;
	}

	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	HP -= DamageAmount;
	FlashTimer = 0.14f;

	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::HitMarker, 0.72f);
	}

	AOrbitalGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AOrbitalGameMode>() : nullptr;
	if (GM)
	{
		GM->NotifyHitFeedback();
	}

	if (HP <= 0.f)
	{
		bShattered = true;
		SetActorHiddenInGame(true);
		SetActorEnableCollision(false);
		SetActorTickEnabled(false);

		if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
		{
			Audio->PlaySFXAtLocation(ESanctumSFX::CubeShatter, GetActorLocation(), 0.9f);
		}
		if (GM)
		{
			GM->NotifyTargetShattered(this);
		}
	}
	return FMath::Max(Applied, DamageAmount);
}
