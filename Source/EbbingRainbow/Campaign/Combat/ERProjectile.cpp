#include "Campaign/Combat/ERProjectile.h"
#include "Audio/ERCombatAudio.h"
#include "Campaign/Combat/ERCombatVFX.h"
#include "Campaign/Host/ERLayerGameModeBase.h"
#include "Campaign/Combat/ERProjectilePoolSubsystem.h"
#include "Core/ERAssetCatalog.h"
#include "Core/ERCollisionChannels.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr TCHAR GProjectileGlowMatPath[] = TEXT("/Game/Voxel/Materials/M_Voxel_Glow.M_Voxel_Glow");
	constexpr TCHAR GProjectileSphereMeshPath[] = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	constexpr float CrescentOpenTime = 0.065f;

	FVector CrescentScale(float Age)
	{
		// Rise from a muzzle-sized flash to a 90 cm span in the first five metres.
		const float T = FMath::SmoothStep(0.f, CrescentOpenTime, Age);
		return FVector(0.78, 0.98, 1.0) * FMath::Lerp(0.14f, 1.f, T);
	}
}

ASanctumProjectile::ASanctumProjectile()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	RootComponent = Collision;
	Collision->InitSphereRadius(14.f);
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Collision->SetCanEverAffectNavigation(false);

	Visual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Visual"));
	Visual->SetupAttachment(RootComponent);
	Visual->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Visual->SetCanEverAffectNavigation(false);
	Visual->SetCastShadow(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(GProjectileSphereMeshPath);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneFinder(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> WaveFinder(
		TEXT("/Game/Weapons/Generated/Fifth_Vesper/M_VesperWave.M_VesperWave"));
	SphereMesh = SphereFinder.Object;
	CrescentMesh = PlaneFinder.Object;
	CrescentMaterial = WaveFinder.Object;
	Visual->SetStaticMesh(SphereMesh);
}

void ASanctumProjectile::InitProjectile(
	AActor* InShooter,
	bool bInFromPlayer,
	const FVector& InVelocity,
	float InDamage,
	float InRadius,
	const FLinearColor& Color,
	float EmissiveStrength,
	const FVector& VisualScale,
	float InLifeSeconds,
	ESanctumRound InRound,
	EProjectileLaunch Launch)
{
	Shooter = InShooter;
	Round = InRound;
	bActive = true;
	bFromPlayer = bInFromPlayer;
	Velocity = InVelocity;
	Damage = InDamage;
	Radius = FMath::Max(4.f, InRadius);
	LifeRemaining = FMath::Max(0.2f, InLifeSeconds);

	SetActorHiddenInGame(false);
	SetActorTickEnabled(true);
	Collision->SetSphereRadius(Radius);
	if (Round == ESanctumRound::Crescent && (!CrescentMesh || !CrescentMaterial))
	{
		Round = ESanctumRound::Standard;
	}
	// Preserve the muzzle direction for every weapon, independent of visual style.
	const bool bFromMuzzle = Launch == EProjectileLaunch::PostPhysicsMuzzle;
	SkipMovementFrame = bFromMuzzle ? GFrameCounter : MAX_uint64;
	const bool bCrescent = Round == ESanctumRound::Crescent;
	if (!bFromMuzzle && !Velocity.IsNearlyZero())
	{
		SetActorRotation(Velocity.Rotation());
	}
	CrescentAge = 0.f;
	Visual->SetStaticMesh(bCrescent ? CrescentMesh : SphereMesh);
	Visual->SetRelativeRotation(bCrescent ? FRotator(47., 0., 0.) : FRotator::ZeroRotator);
	Visual->SetRelativeScale3D(bCrescent ? CrescentScale(0.f) : VisualScale);

	UWorld* World = GetWorld();
	if (AERLayerGameModeBase* GM = World ? World->GetAuthGameMode<AERLayerGameModeBase>() : nullptr)
	{
		// A recycled projectile may have a different shooter this time.
		AActor* Frame = GM->GetCombatFrame();
		if (Frame && (bFromPlayer || InShooter == Frame || (InShooter && InShooter->GetOwner() == Frame)))
		{
			AttachToActor(Frame, FAttachmentTransformRules::KeepWorldTransform);
		}
		GM->OnProjectileActivated(this);
	}
	if (bCrescent)
	{
		Visual->SetMaterial(0, CrescentMaterial);
	}
	else if (Round == ESanctumRound::Pulse)
	{
		UERProjectilePoolSubsystem* Pool = UERProjectilePoolSubsystem::Get(World);
		UMaterialInterface* PulseMat = Pool ? Pool->GetDronePulseMaterial()
			: UERAssetCatalog::Load<UMaterialInterface>(World, TEXT("/Game/Sanctum/Art/M_DronePulse.M_DronePulse"));
		Visual->SetMaterial(0, PulseMat);
	}
	else if (UERProjectilePoolSubsystem* Pool = UERProjectilePoolSubsystem::Get(World))
	{
		// A missing asset must also clear the previous round's override.
		Visual->SetMaterial(0, Pool->GetSharedGlowMaterial(Color, EmissiveStrength));
	}
	else if (UMaterialInterface* GlowBase = UERAssetCatalog::Load<UMaterialInterface>(World, GProjectileGlowMatPath))
	{
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(GlowBase, this);
		MID->SetVectorParameterValue(TEXT("ColorA"), Color);
		MID->SetVectorParameterValue(TEXT("ColorB"), Color);
		MID->SetScalarParameterValue(TEXT("EmissiveStrength"), EmissiveStrength);
		MID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
		Visual->SetMaterial(0, MID);
	}
}

void ASanctumProjectile::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UERProjectilePoolSubsystem* Pool = UERProjectilePoolSubsystem::Get(this))
	{
		Pool->ForgetProjectile(this);
	}
	Super::EndPlay(EndPlayReason);
}

void ASanctumProjectile::Deactivate()
{
	if (!bActive)
	{
		return;
	}
	bActive = false;
	if (GetAttachParentActor()) DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Round = ESanctumRound::Standard;
	Shooter.Reset();
	Velocity = FVector::ZeroVector;
	SetActorHiddenInGame(true);
	SetActorTickEnabled(false);

	UWorld* World = GetWorld();
	if (UERProjectilePoolSubsystem* Pool = UERProjectilePoolSubsystem::Get(World))
	{
		Pool->ReleaseProjectile(this);
	}
	else
	{
		Destroy();
	}
}

void ASanctumProjectile::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!bActive)
	{
		return;
	}

	// Newly spawned actors can still tick late in the spawn frame. The muzzle already
	// includes this frame's orbital displacement, so start integrating next frame.
	if (SkipMovementFrame == GFrameCounter)
	{
		return;
	}
	Dt = FMath::Min(Dt, LifeRemaining);
	LifeRemaining -= Dt;
	if (Velocity.IsNearlyZero())
	{
		Deactivate();
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		Deactivate();
		return;
	}

	auto* GM = World->GetAuthGameMode<AERLayerGameModeBase>();
	APlayerController* PC = !bFromPlayer ? World->GetFirstPlayerController() : nullptr;
	AActor* Frame = GetAttachParentActor();
	APawn* Player = PC && (!GM || (GM->IsCombatActive() && GM->GetCombatFrame() == Frame)) ? PC->GetPawn() : nullptr;
	if (Round == ESanctumRound::Pulse)
	{
		AdvancePulse(Dt, Player);
		if (bActive && LifeRemaining <= 0.f) Deactivate();
		return;
	}

	const FVector Current = GetActorLocation();
	const FVector Next = Current + Velocity * Dt;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(SanctumProjSweep), false, this);
	if (Shooter.IsValid())
	{
		Params.AddIgnoredActor(Shooter.Get());
	}

	const ECollisionChannel TraceChannel = bFromPlayer ? ECC_Visibility : ER_TRACE_BATTLELOS;
	FHitResult Hit;
	const bool bBlocked = World->SweepSingleByChannel(
		Hit, Current, Next, FQuat::Identity, TraceChannel, FCollisionShape::MakeSphere(Radius), Params);

	const FVector EndPos = bBlocked ? Hit.ImpactPoint : Next;

	if (bFromPlayer && GM)
	{
		// Allow rifle shots to also shatter active floating trial cores along the swept path.
		if (GM->TryHitEncounterProjectileTarget(Frame, Current, EndPos, Damage))
		{
			Deactivate();
			return;
		}
	}

	if (bFromPlayer && GM && !Frame)
	{
		const float MaxFrac = bBlocked ? Hit.Time : 1.f;
		if (GM->TryHitCustomProjectileTarget(Current, Next, Radius, Damage, Shooter.Get(), this, MaxFrac))
		{
			Deactivate();
			return;
		}
	}

	if (Player && TryHitPlayer(Player, Current, EndPos, Hit))
	{
		Deactivate();
		return;
	}

	if (bBlocked)
	{
		if (bFromPlayer)
		{
			if (auto* VFX = World->GetSubsystem<UERCombatVFX>())
			{
				FVector Incident = Velocity;
				AActor* Surface = Frame ? Frame : (GM ? GM->ResolveImpactVFXFrame(Hit, Incident) : nullptr);
				VFX->Impact(Hit.ImpactPoint, Hit.ImpactNormal, Incident, Surface);
			}
			if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(World))
			{
				Audio->PlaySFXAtLocation(ESanctumSFX::BulletImpact, Hit.ImpactPoint, 0.56f, FMath::FRandRange(0.90f, 1.10f));
			}
		}
		if (AActor* HitActor = Hit.GetActor())
		{
			if (bFromPlayer)
			{
				FPointDamageEvent DamageEvent(Damage, Hit, Velocity.GetSafeNormal(), nullptr);
				AController* InstigatorCtrl = Shooter.IsValid() ? Shooter->GetInstigatorController() : nullptr;
				const AActor* TargetFrame = GM ? GM->ResolveActorCombatFrame(HitActor) : nullptr;
				if (Frame == TargetFrame)
				{
					HitActor->TakeDamage(Damage, DamageEvent, InstigatorCtrl, this);
				}
			}
			else if (GM)
			{
				GM->TryHitCustomEnemyProjectileTarget(HitActor, Damage, Shooter.Get());
			}
		}
		Deactivate();
		return;
	}

	if (Round == ESanctumRound::Crescent && CrescentAge < CrescentOpenTime)
	{
		CrescentAge += Dt;
		Visual->SetRelativeScale3D(CrescentScale(CrescentAge));
	}
	SetActorLocation(Next);
	// Sweep the entire clipped final step before retiring the shot, just like a pulse.
	if (LifeRemaining <= 0.f) Deactivate();
}

bool ASanctumProjectile::TryHitPlayer(APawn* Player, const FVector& Start, const FVector& End, const FHitResult& Hit)
{
	const FVector Pos = Player->GetActorLocation();
	const FVector Axis = Player->GetActorUpVector() * 62.f;
	FVector SegPt, CapPt;
	FMath::SegmentDistToSegment(Start, End, Pos - Axis, Pos + Axis, SegPt, CapPt);
	if (FVector::DistSquared(SegPt, CapPt) > FMath::Square(Radius + 34.f)) return false;
	FPointDamageEvent Event(Damage, Hit, Velocity.GetSafeNormal(), nullptr);
	Player->TakeDamage(FMath::Max(1.f, Damage), Event, Shooter.IsValid() ? Shooter->GetInstigatorController() : nullptr, this);
	return true;
}

void ASanctumProjectile::AdvancePulse(float Dt, APawn* Player)
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DronePulse), false, this);
	if (Shooter.IsValid()) Params.AddIgnoredActor(Shooter.Get());
	if (Player) Params.AddIgnoredActor(Player);
	FVector Start = GetActorLocation();
	// Spend the unused time on the reflected segment, including at corners.
	// The guard bounds work on degenerate contacts, never the lifetime bounce count.
	for (int32 I = 0; I < 6 && Dt > 0.f; ++I)
	{
		const FVector End = Start + Velocity * Dt;
		FHitResult Hit;
		const bool bWall = GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity,
			ER_TRACE_BATTLELOS, FCollisionShape::MakeSphere(Radius), Params);
		const FVector Stop = bWall ? Hit.Location : End;
		if (Player && TryHitPlayer(Player, Start, Stop, Hit))
		{
			Deactivate();
			return;
		}
		Start = Stop;
		if (!bWall) break;
		const FVector N = Hit.Normal.GetSafeNormal();
		Start += N * (Hit.PenetrationDepth + .5f);
		if (Velocity.Dot(N) < 0.) Velocity = Velocity.MirrorByVector(N);
		Dt *= 1.f - Hit.Time;
	}
	SetActorLocation(Start);
}
