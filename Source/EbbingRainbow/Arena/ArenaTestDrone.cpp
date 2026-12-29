#include "Arena/ArenaTestDrone.h"
#include "Arena/ArenaGameMode.h"
#include "Audio/ERCombatAudio.h"
#include "Campaign/Host/ERLayerGameModeBase.h"
#include "Campaign/Combat/ERProjectile.h"
#include "Campaign/Combat/ERProjectilePoolSubsystem.h"
#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERLog.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "UObject/ConstructorHelpers.h"

AArenaTestDrone::AArenaTestDrone()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	BodySphere = CreateDefaultSubobject<USphereComponent>(TEXT("BodySphere"));
	RootComponent = BodySphere;
	BodySphere->InitSphereRadius(118.f);
	BodySphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	BodySphere->SetCollisionObjectType(ECC_WorldDynamic);
	BodySphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	BodySphere->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	BodySphere->SetCanEverAffectNavigation(false);

	DroneMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DroneMesh"));
	DroneMesh->SetupAttachment(RootComponent);
	DroneMesh->SetCollisionProfileName(TEXT("NoCollision"));
	DroneMesh->SetCanEverAffectNavigation(false);
	DroneMesh->SetCastShadow(true);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> DroneMeshFinder(
		TEXT("/Game/Fab/Sci_Fi_Drone/sci_fi_drone/StaticMeshes/sci_fi_drone.sci_fi_drone"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> FallbackSphereFinder(
		TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (DroneMeshFinder.Succeeded())
	{
		DroneMesh->SetStaticMesh(DroneMeshFinder.Object);
	}
	else if (FallbackSphereFinder.Succeeded())
	{
		DroneMesh->SetStaticMesh(FallbackSphereFinder.Object);
	}

	GlowLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("GlowLight"));
	GlowLight->SetupAttachment(RootComponent);
	GlowLight->SetMobility(EComponentMobility::Movable);
	GlowLight->SetCastShadows(false);
	GlowLight->SetUseInverseSquaredFalloff(false);
	GlowLight->SetLightFalloffExponent(2.f);
	GlowLight->SetIntensity(3.8f);
	GlowLight->SetAttenuationRadius(540.f);
}

void AArenaTestDrone::InitDrone(int32 InIndex, const FVector& InHome, float InHP, float InDamage, float InFireInterval, bool bInHeavy)
{
	Index = InIndex;
	Home = InHome;
	MaxHP = FMath::Max(20.f, InHP);
	HP = MaxHP;
	Damage = FMath::Max(1.f, InDamage);
	FireInterval = FMath::Max(0.7f, InFireInterval);
	bHeavy = bInHeavy;
	OrbitAngle = 0.9f + float(Index) * 2.1f;
	HoverPhase = float(Index) * 1.37f;
	OrbitSpeed = bHeavy ? 0.42f : 0.61f;
	OrbitRadiusX = bHeavy ? 122.f : 150.f;
	OrbitRadiusY = bHeavy ? 205.f : 240.f;
	HoverHeight = bHeavy ? 440.f : 380.f;
	Age = 0.f;
	FireTimer = 1.0f + float(Index) * 0.45f;
	HealthBarTimer = 0.f;

	const FVector Initial = Home + FVector(0.f, 0.f, HoverHeight);
	SetActorLocation(Initial);

	if (DroneMesh && DroneMesh->GetStaticMesh())
	{
		const FBox B = DroneMesh->GetStaticMesh()->GetBoundingBox();
		const float Size = FMath::Max(20.f, float(B.GetSize().GetMax()));
		const float Scale = (bHeavy ? 285.f : 228.f) / Size;
		VisualScale = FVector(Scale);
		VisualMeshRestLocation = -B.GetCenter() * Scale;
		DroneMesh->SetRelativeLocationAndRotation(VisualMeshRestLocation, FRotator(0.f, 90.f, 0.f));
		DroneMesh->SetRelativeScale3D(VisualScale);
	}
	if (GlowLight)
	{
		GlowLight->SetLightColor(bHeavy ? FLinearColor(0.16f, 0.64f, 1.f) : FLinearColor(1.f, 0.36f, 0.08f));
		GlowLight->SetIntensity(bHeavy ? 5.4f : 3.8f);
	}
}

void AArenaTestDrone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (bDead)
	{
		DeathTime += DeltaSeconds;
		const float Fall = FMath::Min(1.f, DeathTime / 1.05f);
		AddActorWorldOffset(FVector(0.f, 0.f, -80.f * DeltaSeconds * (0.5f + DeathTime * 2.2f)));
		AddActorWorldRotation(FRotator(210.f * DeltaSeconds, 380.f * DeltaSeconds, 130.f * DeltaSeconds));
		if (DroneMesh)
		{
			DroneMesh->SetRelativeScale3D(VisualScale * FMath::Lerp(1.f, 0.58f, Fall));
		}
		if (DeathTime >= 1.05f)
		{
			Destroy();
		}
		return;
	}

	AArenaGameMode* GM = World->GetAuthGameMode<AArenaGameMode>();
	APlayerController* PC = World->GetFirstPlayerController();
	APawn* Player = PC ? PC->GetPawn() : nullptr;
	if (GM && !GM->IsCombatActive())
	{
		return;
	}

	Age += DeltaSeconds;
	HealthBarTimer = FMath::Max(0.f, HealthBarTimer - DeltaSeconds);
	HitFlash = FMath::Max(0.f, HitFlash - DeltaSeconds);

	OrbitAngle += DeltaSeconds * OrbitSpeed;
	const FVector Target = Home + FVector(
		FMath::Cos(OrbitAngle) * OrbitRadiusX,
		FMath::Sin(OrbitAngle * 1.07f + HoverPhase) * OrbitRadiusY,
		HoverHeight + FMath::Sin(Age * 1.8f + HoverPhase) * 30.f);
	const FVector NewLoc = FMath::VInterpTo(GetActorLocation(), Target, DeltaSeconds, 2.6f);
	SetActorLocation(NewLoc);

	FVector ToPlayer = FVector::ForwardVector;
	if (Player)
	{
		ToPlayer = Player->GetActorLocation() - NewLoc;
	}
	if (!ToPlayer.IsNearlyZero())
	{
		const float Yaw = ToPlayer.Rotation().Yaw;
		SetActorRotation(FRotator(FMath::Sin(Age * 1.3f + HoverPhase) * 5.f, Yaw, FMath::Sin(Age * 0.9f) * 4.f));
	}
	if (GlowLight)
	{
		const float Pulse = 0.5f + 0.5f * FMath::Sin(Age * 5.2f + HoverPhase);
		GlowLight->SetIntensity((bHeavy ? 4.2f : 3.0f) + 2.2f * Pulse + HitFlash * 22.f);
	}

	if (!Player || !GM || GM->IsPlayerDead())
	{
		return;
	}
	FireTimer -= DeltaSeconds;
	if (FireTimer > 0.f)
	{
		return;
	}
	FireTimer = FireInterval * FMath::FRandRange(0.86f, 1.16f);
	const FVector Muzzle = NewLoc + FVector(0.f, 0.f, -44.f);
	const FVector Eye = Player->GetActorLocation() + FVector(0.f, 0.f, 26.f);
	if (FVector::DistSquared(Muzzle, Eye) > FMath::Square(3800.f))
	{
		return;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ArenaDroneLOS), false, this);
	Params.AddIgnoredActor(Player);
	FHitResult Block;
	if (World->LineTraceSingleByChannel(Block, Muzzle, Eye, ECC_Visibility, Params))
	{
		FireTimer = FMath::Min(FireTimer, 0.45f);
		return;
	}

	const float ProjectileSpeed = bHeavy ? 2250.f : 1900.f;
	const FVector PlayerVel = Player->GetVelocity();
	const float Lead = FMath::Clamp(FVector::Dist(Muzzle, Eye) / ProjectileSpeed, 0.f, 1.2f) * 0.62f;
	const FVector Aim = Eye + PlayerVel * Lead;
	const FVector Dir = (Aim - Muzzle).GetSafeNormal();
	const FLinearColor ShotColor = bHeavy ? FLinearColor(0.14f, 0.66f, 1.f) : FLinearColor(1.f, 0.36f, 0.08f);

	ASanctumProjectile* Bolt = nullptr;
	if (UERProjectilePoolSubsystem* Pool = UERProjectilePoolSubsystem::Get(World))
	{
		Bolt = Pool->AcquireProjectile(Muzzle, Dir.Rotation(), this);
	}
	if (!Bolt)
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SpawnParams.Owner = this;
		Bolt = World->SpawnActor<ASanctumProjectile>(Muzzle, Dir.Rotation(), SpawnParams);
	}
	if (Bolt)
	{
		Bolt->InitProjectile(this, false, Dir * ProjectileSpeed, Damage, 12.f, ShotColor, 6.5f,
			FVector(0.5f, 0.09f, 0.09f), 2.6f);
	}
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFXAtLocation(ESanctumSFX::DroneFire, Muzzle, 0.42f, bHeavy ? 0.72f : 1.18f);
	}
}

float AArenaTestDrone::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (bDead || DamageAmount <= 0.f)
	{
		return 0.f;
	}
	UWorld* World = GetWorld();
	AERLayerGameModeBase* GM = World ? World->GetAuthGameMode<AERLayerGameModeBase>() : nullptr;
	if (GM && !GM->IsCombatActive())
	{
		return 0.f;
	}
	const float Applied = FMath::Min(HP, DamageAmount);
	HP -= Applied;
	HealthBarTimer = 3.4f;
	HitFlash = 0.14f;
	if (GM)
	{
		GM->NotifyHitFeedback();
	}
	if (HP <= 0.f)
	{
		Die();
	}
	return Applied;
}

void AArenaTestDrone::Die()
{
	if (bDead)
	{
		return;
	}
	bDead = true;
	DeathTime = 0.f;
	HealthBarTimer = 0.f;
	if (BodySphere)
	{
		BodySphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (GlowLight)
	{
		GlowLight->SetVisibility(false);
	}
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFXAtLocation(ESanctumSFX::DroneDestroy, GetActorLocation(), 0.7f, bHeavy ? 0.7f : 1.08f);
	}
	if (AArenaGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AArenaGameMode>() : nullptr)
	{
		GM->NotifyTestDroneDestroyed(this);
	}
	SetLifeSpan(1.4f);
}
