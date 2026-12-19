#include "Sanctum/SanctumEnemy.h"
#include "Campaign/ERLayerGameModeBase.h"
#include "Campaign/ERProjectilePoolSubsystem.h"
#include "Sanctum/SanctumAudio.h"
#include "Sanctum/SanctumCatalog.h"
#include "Sanctum/SanctumEncounter.h"
#include "Core/ERCollisionChannels.h"
#include "Animation/AnimSequence.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/DamageEvents.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/PhysicsAsset.h"

namespace
{
	constexpr TCHAR GConceptMeshPath[] = TEXT("/Game/Fab/Drone_Concept/drone_concept_500_followers_celebration/SkeletalMeshes/Object_12.Object_12");
	constexpr TCHAR GConceptAnimPath[] = TEXT("/Game/Fab/Drone_Concept/drone_concept_500_followers_celebration/SkeletalMeshes/drone_concept_500_followers_celebration_Anim.drone_concept_500_followers_celebration_Anim");
	constexpr TCHAR GSciFiMeshPath[] = TEXT("/Game/Fab/Sci_Fi_Drone/sci_fi_drone/StaticMeshes/sci_fi_drone.sci_fi_drone");
	constexpr TCHAR GGlowMatPath[] = TEXT("/Game/Voxel/Materials/M_Voxel_Glow.M_Voxel_Glow");
	constexpr TCHAR GSphereMeshPath[] = TEXT("/Engine/BasicShapes/Sphere.Sphere");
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
	if (UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, GSphereMeshPath))
	{
		Visual->SetStaticMesh(Sphere);
	}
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
	ESanctumRound InRound)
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
	if (!Velocity.IsNearlyZero())
	{
		SetActorRotation(Velocity.Rotation());
	}
	Visual->SetRelativeScale3D(VisualScale);

	UWorld* World = GetWorld();
	if (AERLayerGameModeBase* GM = World ? World->GetAuthGameMode<AERLayerGameModeBase>() : nullptr)
	{
		// A recycled projectile may have a different shooter this time.
		AActor* Frame = GM->GetCombatFrame();
		if (Frame && (bFromPlayer || InShooter == Frame || (InShooter && InShooter->GetOwner() == Frame)))
			AttachToActor(Frame, FAttachmentTransformRules::KeepWorldTransform);
		GM->OnProjectileActivated(this);
	}
	if (Round == ESanctumRound::Pulse)
	{
		Visual->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sanctum/Art/M_DronePulse.M_DronePulse")));
	}
	else if (UERProjectilePoolSubsystem* Pool = UERProjectilePoolSubsystem::Get(World))
	{
		if (UMaterialInstanceDynamic* SharedMID = Pool->GetSharedGlowMaterial(Color, EmissiveStrength))
		{
			Visual->SetMaterial(0, SharedMID);
		}
	}
	else if (UMaterialInterface* GlowBase = LoadObject<UMaterialInterface>(nullptr, GGlowMatPath))
	{
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(GlowBase, this);
		MID->SetVectorParameterValue(TEXT("ColorA"), Color);
		MID->SetVectorParameterValue(TEXT("ColorB"), Color);
		MID->SetScalarParameterValue(TEXT("EmissiveStrength"), EmissiveStrength);
		MID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
		Visual->SetMaterial(0, MID);
	}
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

	Dt = FMath::Min(Dt, LifeRemaining);
	LifeRemaining -= Dt;
	if ((Round != ESanctumRound::Pulse && LifeRemaining <= 0.f) || Velocity.IsNearlyZero())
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
	auto* Trial = GM && GM->GetCombatFrame() == Frame ? GM->GetSanctum() : nullptr;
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

	if (bFromPlayer && Trial)
	{
		// Allow rifle shots to also shatter active floating trial cores along the swept path.
		if (Trial->TryHitTrialCore(Current, EndPos, FMath::Max(1, FMath::RoundToInt(Damage / 12.f))))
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
			if (AActor* HitActor = Hit.GetActor())
			{
				FPointDamageEvent DamageEvent(Damage, Hit, Velocity.GetSafeNormal(), nullptr);
				AController* InstigatorCtrl = Shooter.IsValid() ? Shooter->GetInstigatorController() : nullptr;
				const auto* Room = Cast<ASanctumEncounter>(HitActor->GetOwner());
				const AActor* TargetFrame = Room && Room->GetAttachParentActor() ? Room : nullptr;
				if (Frame == TargetFrame) HitActor->TakeDamage(Damage, DamageEvent, InstigatorCtrl, this);
			}
		}
		Deactivate();
		return;
	}

	SetActorLocation(Next);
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

ASanctumDrone::ASanctumDrone()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	BodySphere = CreateDefaultSubobject<USphereComponent>(TEXT("BodySphere"));
	RootComponent = BodySphere;
	BodySphere->InitSphereRadius(112.f);
	BodySphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	BodySphere->SetCollisionObjectType(ECC_WorldDynamic);
	BodySphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	BodySphere->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	BodySphere->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	BodySphere->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	BodySphere->SetCollisionResponseToChannel(ER_TRACE_BATTLELOS, ECR_Ignore);
	BodySphere->SetCanEverAffectNavigation(false);

	ConceptMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("ConceptMesh"));
	ConceptMesh->SetupAttachment(RootComponent);
	ConceptMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	ConceptMesh->SetCanEverAffectNavigation(false);
	ConceptMesh->SetCastShadow(true);
	ConceptMesh->SetVisibility(false);

	SciFiMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SciFiMesh"));
	SciFiMesh->SetupAttachment(RootComponent);
	SciFiMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	SciFiMesh->SetCanEverAffectNavigation(false);
	SciFiMesh->SetCastShadow(true);
	SciFiMesh->SetVisibility(false);

	GlowLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("GlowLight"));
	GlowLight->SetupAttachment(RootComponent);
	GlowLight->SetMobility(EComponentMobility::Movable);
	GlowLight->SetCastShadows(false);
	GlowLight->SetUseInverseSquaredFalloff(false);
	GlowLight->SetLightFalloffExponent(2.f);
	GlowLight->SetIntensity(3.2f);
	GlowLight->SetAttenuationRadius(520.f);
}

void ASanctumDrone::InitDrone(
	EDroneKind InKind,
	const FVector& InRoomCenter,
	float InRoomHalf,
	float InRoomHeight,
	int32 InRoomIndex,
	int32 InSeed,
	int32 InPressure)
{
	Kind = InKind;
	RoomCenter = InRoomCenter;
	RoomHalf = InRoomHalf;
	RoomHeight = InRoomHeight;
	RoomIndex = InRoomIndex;
	bRoomFlight = InRoomIndex != INDEX_NONE;
	Rng.Initialize(InSeed);
	WeaponRandom.Initialize(InSeed ^ 0x713D);
	HoverPhase = Rng.FRandRange(0.f, float(2.0 * PI));
	StrafeSign = Rng.RandRange(0, 1) ? 1.f : -1.f;
	StrafeFlipTimer = Rng.FRandRange(2.2f, 4.4f);
	AttackCooldown = Rng.FRandRange(1.0f, 2.0f);

	const auto& Cat = ER::Sanctum::FSanctumCatalog::Get();
	const FSanctumEnemyRow* Row = Cat.FindEnemy(Kind == EDroneKind::Concept ? TEXT("DroneConcept") : TEXT("SciFiDrone"));
	const float BaseHP = Row ? float(FMath::Max(30, Row->BaseIntegrity)) : (Kind == EDroneKind::Concept ? 90.f : 165.f);
	MaxHP = BaseHP + float(InPressure) * 12.f;
	HP = MaxHP;
	HealthBarTimer = 0.f;
	HealthBarAlpha = 0.f;

	if (Kind == EDroneKind::Concept)
	{
		BodySphere->SetSphereRadius(112.f);
		if (USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, GConceptMeshPath))
		{
			ConceptMesh->SetSkeletalMesh(Mesh);
			const FBoxSphereBounds B = Mesh->GetBounds();
			const float Scale = 210.f / FMath::Max(1.f, 2.f * float(B.BoxExtent.GetMax()));
			ConceptMesh->SetRelativeScale3D(FVector(Scale));
			ConceptMesh->SetRelativeLocation(-B.Origin * Scale);
			ConceptMesh->SetVisibility(true);
			if (UAnimSequence* Anim = LoadObject<UAnimSequence>(nullptr, GConceptAnimPath))
			{
				ConceptMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
				ConceptMesh->PlayAnimation(Anim, true);
			}
		}
		SciFiMesh->SetVisibility(false);
		BaseGlowColor = FLinearColor(1.f, 0.38f, 0.08f);
		BaseLightIntensity = 3.2f;
	}
	else
	{
		BodySphere->SetSphereRadius(142.f);
		if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, GSciFiMeshPath))
		{
			SciFiMesh->SetStaticMesh(Mesh);
			const FBox B = Mesh->GetBoundingBox();
			const float Scale = 270.f / FMath::Max(1.f, float(B.GetSize().GetMax()));
			SciFiMesh->SetRelativeScale3D(FVector(Scale));
			// The circular emitter in the imported mesh faces local -Y.
			const FRotator Mount(0, bRoomFlight ? 90.f : 0.f, 0);
			SciFiMesh->SetRelativeRotation(Mount);
			SciFiMesh->SetRelativeLocation(Mount.RotateVector(-B.GetCenter() * Scale));
			SciFiMesh->SetVisibility(true);
		}
		ConceptMesh->SetVisibility(false);
		BaseGlowColor = FLinearColor(1.f, 0.12f, 0.28f);
		BaseLightIntensity = 3.8f;
	}

	GlowLight->SetLightColor(BaseGlowColor);
	GlowLight->SetIntensity(BaseLightIntensity);

	if (bRoomFlight)
	{
		RoomShotDamage = Row ? float(FMath::Max(1, Row->BaseDamage)) : (Kind == EDroneKind::Concept ? 4.f : 11.f);
		RoomCadence = Row ? FMath::Max(.5f, Row->CadenceSeconds) : (Kind == EDroneKind::Concept ? 2.3f : 3.f);
		ExhaustMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sanctum/Art/M_DroneExhaust.M_DroneExhaust"));
		BodySphere->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		BodySphere->SetMassOverrideInKg(NAME_None, Kind == EDroneKind::Concept ? 32.f : 62.f);
		BodySphere->SetLinearDamping(.24f);
		BodySphere->SetAngularDamping(.55f);
		BodySphere->SetPhysicsMaxAngularVelocityInRadians(7.f);
		BodySphere->SetUseCCD(true);
		InitRoomWeapons();
		LoadWreckMeshes();
	}
	PickRoamTarget();
}

void ASanctumDrone::QueryFloorCeiling(const FVector& Pos, float& OutFloorZ, float& OutCeilZ) const
{
	OutFloorZ = float(RoomCenter.Z);
	OutCeilZ = float(RoomCenter.Z) + RoomHeight;
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const float ProbeR = FMath::Max(40.f, BodySphere->GetScaledSphereRadius() * 0.7f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DroneFloorCeil), false, this);
	FHitResult Hit;
	const FVector TopProbe(Pos.X, Pos.Y, FMath::Max(Pos.Z + 140.f, float(RoomCenter.Z) + 420.f));
	const FVector BotProbe(Pos.X, Pos.Y, float(RoomCenter.Z) - 700.f);
	if (World->SweepSingleByChannel(Hit, TopProbe, BotProbe, FQuat::Identity, ECC_WorldStatic, FCollisionShape::MakeSphere(ProbeR), Params))
	{
		OutFloorZ = Hit.Location.Z - ProbeR;
	}
	const FVector CeilStart(Pos.X, Pos.Y, FMath::Max(OutFloorZ + 100.f, Pos.Z));
	const FVector CeilEnd(Pos.X, Pos.Y, float(RoomCenter.Z) + RoomHeight - 120.f);
	if (CeilEnd.Z > CeilStart.Z &&
		World->SweepSingleByChannel(Hit, CeilStart, CeilEnd, FQuat::Identity, ECC_WorldStatic, FCollisionShape::MakeSphere(ProbeR), Params))
	{
		OutCeilZ = Hit.Location.Z + ProbeR;
	}
}

bool ASanctumDrone::IsPointClear(const FVector& Point, float ExtraMargin) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return true;
	}
	const float R = BodySphere->GetScaledSphereRadius() + ExtraMargin;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DroneClear), false, this);
	const FCollisionShape Shape = FCollisionShape::MakeSphere(R);
	if (World->OverlapBlockingTestByChannel(Point, FQuat::Identity, ECC_WorldStatic, Shape, Params) ||
		World->OverlapBlockingTestByChannel(Point, FQuat::Identity, ECC_WorldDynamic, Shape, Params))
	{
		return false;
	}
	if (auto* GM = Cast<ASanctumEncounter>(GetOwner()))
	{
		for (const TObjectPtr<UStaticMeshComponent>& MonoPtr : GM->GetMonoliths())
		{
			if (const UStaticMeshComponent* Mono = MonoPtr.Get())
			{
				const float SafeDist = Mono->Bounds.SphereRadius + R + 70.f;
				if (FVector::DistSquared(Point, Mono->GetComponentLocation()) < FMath::Square(SafeDist))
				{
					return false;
				}
			}
		}
	}
	return true;
}

void ASanctumDrone::PickRoamTarget()
{
	if (bZeroGMode)
	{
		const float MaxR = FMath::Max(500.f, RoomHalf * 0.72f);
		for (int32 Attempt = 0; Attempt < 8; ++Attempt)
		{
			const FVector Dir = Rng.VRand();
			const FVector Candidate = RoomCenter + Dir * Rng.FRandRange(300.f, MaxR);
			if (IsPointClear(Candidate, 35.f))
			{
				RoamTarget = Candidate;
				RoamTimer = Rng.FRandRange(2.8f, 5.2f);
				return;
			}
		}
		RoamTarget = RoomCenter;
		RoamTimer = 2.0f;
		return;
	}

	const float Span = FMath::Max(600.f, RoomHalf - 760.f);
	const float BodyR = BodySphere->GetScaledSphereRadius();
	FVector BestFallback = RoomCenter + FVector(0.f, 0.f, 360.f);

	for (int32 Attempt = 0; Attempt < 8; ++Attempt)
	{
		const float X = Rng.FRandRange(-Span, Span);
		const float Y = Rng.FRandRange(-Span, Span);
		const FQuat Basis = OrbitHost.IsValid() ? OrbitHost->GetActorQuat() : FQuat::Identity;
		const FVector Point = RoomCenter + Basis.RotateVector(FVector(X, Y, 0));
		float FloorZ = 0.f, CeilZ = 0.f;
		QueryFloorCeiling(Point + FVector(0, 0, 480), FloorZ, CeilZ);
		const float MinZ = FloorZ + BodyR + 90.f;
		const float MaxZ = FMath::Max(MinZ + 40.f, FMath::Min(CeilZ - BodyR - 90.f, float(RoomCenter.Z) + FMath::Min(820.f, RoomHeight - 360.f)));
		const FVector Candidate(Point.X, Point.Y, Rng.FRandRange(MinZ, MaxZ));
		BestFallback = Candidate;
		if (IsPointClear(Candidate, 35.f))
		{
			RoamTarget = Candidate;
			RoamTimer = Rng.FRandRange(2.8f, 5.2f);
			return;
		}
	}

	RoamTarget = BestFallback;
	RoamTimer = Rng.FRandRange(1.8f, 3.2f);
}

void ASanctumDrone::EnterRagdoll(const FVector& HitDir)
{
	if (bDead)
	{
		return;
	}
	bDead = true;
	bEngaged = false;
	CancelVolley();
	DeathTimer = 7.5f;
	bBreakupPending = bRoomFlight && WreckMeshes.Num() == 6;
	HitFlashTimer = 0.f;
	HealthBarTimer = 0.f;
	HealthBarAlpha = 0.f;

	BouncePhysMat = NewObject<UPhysicalMaterial>(this);
	BouncePhysMat->Restitution = 0.42f;
	BouncePhysMat->Friction = 0.58f;
	BouncePhysMat->RaiseMassToPower = 0.f;

	FVector LaunchVel = Velocity * 0.45f + HitDir.GetSafeNormal() * 520.f + FVector(0.f, 0.f, 240.f);
	FVector SpinDeg(
		Rng.FRandRange(-420.f, 420.f),
		Rng.FRandRange(-420.f, 420.f),
		Rng.FRandRange(-320.f, 320.f));

	if (bRoomFlight && BodySphere->IsSimulatingPhysics())
	{
		LaunchVel = BodySphere->GetPhysicsLinearVelocity();
		SpinDeg = BodySphere->GetPhysicsAngularVelocityInDegrees() + SpinDeg * .45f;
	}
	const bool bHasConceptRagdoll = !bRoomFlight && (Kind == EDroneKind::Concept) &&
		ConceptMesh &&
		ConceptMesh->GetPhysicsAsset() &&
		ConceptMesh->GetPhysicsAsset()->SkeletalBodySetups.Num() > 0;

	if (bHasConceptRagdoll)
	{
		ConceptMesh->Stop();
		ConceptMesh->bPauseAnims = true;
		BodySphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ConceptMesh->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		if (GlowLight)
		{
			GlowLight->AttachToComponent(ConceptMesh, FAttachmentTransformRules::KeepWorldTransform);
		}
		bRagdollDetached = true;
		RagdollInitialScale = ConceptMesh->GetComponentScale();

		ConceptMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		ConceptMesh->SetCollisionObjectType(ECC_PhysicsBody);
		ConceptMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
		ConceptMesh->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		ConceptMesh->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		ConceptMesh->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
		ConceptMesh->SetPhysMaterialOverride(BouncePhysMat);
		ConceptMesh->SetSimulatePhysics(true);
		ConceptMesh->SetAllBodiesSimulatePhysics(true);
		ConceptMesh->SetAllBodiesPhysicsBlendWeight(1.0f);
		ConceptMesh->SetEnableGravity(!bZeroGMode);
		ConceptMesh->bBlendPhysics = true;
		ConceptMesh->WakeAllRigidBodies();
		ConceptMesh->SetAllPhysicsLinearVelocity(LaunchVel);
		ConceptMesh->SetAllPhysicsAngularVelocityInDegrees(SpinDeg);
	}
	else
	{
		if (ConceptMesh)
		{
			ConceptMesh->Stop();
			ConceptMesh->bPauseAnims = true;
		}
		BodySphere->SetSphereRadius(bBreakupPending ? (Kind == EDroneKind::SciFi ? 49.f : 24.f)
			: (Kind == EDroneKind::SciFi ? 90.f : 72.f));
		RagdollInitialScale = (Kind == EDroneKind::SciFi && SciFiMesh)
			? SciFiMesh->GetRelativeScale3D()
			: (ConceptMesh ? ConceptMesh->GetRelativeScale3D() : FVector::OneVector);

		BodySphere->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		BodySphere->SetCollisionObjectType(ECC_PhysicsBody);
		BodySphere->SetCollisionResponseToAllChannels(ECR_Ignore);
		BodySphere->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		BodySphere->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		BodySphere->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
		BodySphere->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
		BodySphere->SetCollisionResponseToChannel(ER_TRACE_BATTLELOS, ECR_Ignore);
		BodySphere->SetPhysMaterialOverride(BouncePhysMat);
		BodySphere->SetLinearDamping(0.28f);
		BodySphere->SetAngularDamping(0.32f);
		BodySphere->SetEnableGravity(!bZeroGMode);
		BodySphere->SetSimulatePhysics(true);
		BodySphere->WakeRigidBody();
		BodySphere->SetPhysicsLinearVelocity(LaunchVel);
		BodySphere->SetPhysicsAngularVelocityInDegrees(SpinDeg);
	}
}

void ASanctumDrone::SetZeroGMode(bool bInZeroG)
{
	bZeroGMode = bInZeroG;
	PickRoamTarget();
}

void ASanctumDrone::SetRoomAwake(bool bAwake)
{
	if (!bRoomFlight) return;
	if (bDead)
	{
		if (!bAwake) Destroy();
		return;
	}
	if (!bAwake) SetFlightActive(false);
	SetActorEnableCollision(bAwake);
	SetActorHiddenInGame(!bAwake);
	SetActorTickEnabled(bAwake);
	// First tick after wake carries the accumulated host delta before flight resumes.
}

void ASanctumDrone::SetOrbitHost(AActor* InHost)
{
	OrbitHost = InHost;
	HostLinearVelocity = FVector::ZeroVector;
	if (InHost)
	{
		LastHostLocation = InHost->GetActorLocation();
		AddTickPrerequisiteActor(InHost);
	}
}

float ASanctumDrone::TakeDamage(
	float DamageAmount,
	FDamageEvent const& DamageEvent,
	AController* EventInstigator,
	AActor* DamageCauser)
{
	if (bDead || DamageAmount <= 0.f)
	{
		return 0.f;
	}
	const float SuperApplied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	FVector HitDir = FVector::ForwardVector;
	const FHitResult* Hit = nullptr;
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const auto& Point = static_cast<const FPointDamageEvent&>(DamageEvent);
		HitDir = Point.ShotDirection;
		Hit = &Point.HitInfo;
	}
	else if (DamageCauser)
	{
		HitDir = (GetActorLocation() - DamageCauser->GetActorLocation()).GetSafeNormal();
	}
	ApplyDroneDamage(DamageAmount, HitDir, Hit);
	if (AERLayerGameModeBase* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AERLayerGameModeBase>() : nullptr)
	{
		GM->NotifyHitFeedback();
	}
	return FMath::Max(SuperApplied, DamageAmount);
}

void ASanctumDrone::ApplyDroneDamage(float Amount, const FVector& HitDir, const FHitResult* Hit)
{
	if (bDead || HP <= 0.f || Amount <= 0.f)
	{
		return;
	}
	HP -= Amount;
	bEngaged = true;
	LostSightTimer = 0.f;
	HitFlashTimer = 0.14f;
	// 受击才点亮血条：保持 4.5s 后于 0.55s 内淡出
	HealthBarTimer = 4.5f;
	HealthBarAlpha = 1.f;
	if (bRoomFlight)
	{
		DamageFlight(Amount, HitDir.GetSafeNormal(), Hit);
	}
	else
	{
		KnockbackVel += HitDir.GetSafeNormal() * (Kind == EDroneKind::Concept ? 380.f : 220.f);
	}

	if (HP <= 0.f)
	{
		if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
		{
			Audio->PlaySFXAtLocation(ESanctumSFX::DroneDestroy, GetActorLocation(), 0.92f, FMath::FRandRange(0.94f, 1.06f));
		}
		if (!bRoomFlight) EnterRagdoll(HitDir);
	}
}

void ASanctumDrone::SpawnOrb(const FVector& Dir, float Speed, float ProjRadius, float ProjDamage, ESanctumRound Round)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const FVector SpawnPos = Round == ESanctumRound::Tracer ? GetGunOrigin()
		: Round == ESanctumRound::Pulse ? ChargingBall->GetComponentLocation()
		: GetActorLocation() + Dir * (GetBodyRadius() + 26.f);
	ASanctumProjectile* Orb = nullptr;
	if (UERProjectilePoolSubsystem* Pool = UERProjectilePoolSubsystem::Get(World))
	{
		Orb = Pool->AcquireProjectile(SpawnPos, Dir.Rotation(), this);
	}
	if (!Orb)
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SpawnParams.Owner = this;
		Orb = World->SpawnActor<ASanctumProjectile>(SpawnPos, Dir.Rotation(), SpawnParams);
	}
	if (Orb)
	{
		if (Round == ESanctumRound::Pulse)
		{
			Orb->InitProjectile(this, false, Dir * Speed, ProjDamage, ProjRadius, FLinearColor::White,
				1.f, FVector(ProjRadius / 50.f), 8.f, Round);
			return;
		}
		if (Round == ESanctumRound::Tracer)
		{
			Orb->InitProjectile(this, false, Dir * Speed, ProjDamage, ProjRadius, FLinearColor(1.f, .27f, .045f),
				9.f, FVector(.72f, .067f, .067f), 1.8f, Round);
			return;
		}
		const FLinearColor OrbCol = (Kind == EDroneKind::Concept)
			? FLinearColor(1.f, 0.34f, 0.06f)
			: FLinearColor(1.f, 0.08f, 0.24f);
		const float Vis = (ProjRadius / 50.f) * 1.1f;
		Orb->InitProjectile(this, false, Dir * Speed + HostLinearVelocity, ProjDamage, ProjRadius, OrbCol, 6.f, FVector(Vis), 5.5f);
	}
}

void ASanctumDrone::FireBarrage(const FVector& AimDir)
{
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFXAtLocation(ESanctumSFX::DroneFire, GetActorLocation(), 0.76f, FMath::FRandRange(0.94f, 1.06f));
	}
	const FRotator BaseRot = AimDir.Rotation();
	const int32 Pattern = PatternToggle++ & 1;

	if (Kind == EDroneKind::Concept)
	{
		const float Spd = 1520.f;
		const float Dmg = 8.f;
		const float Rad = 20.f;
		if (Pattern == 0)
		{
			// 2 waves of 3-orb horizontal fan (10 deg spacing) - strictly non-homing.
			for (int32 Wave = 0; Wave < 2; ++Wave)
			{
				const float Delay = Wave * 0.26f;
				const float YawOffset = (Wave == 1) ? 5.f : 0.f;
				for (float YawStep : {-10.f, 0.f, 10.f})
				{
					FPendingShot Shot;
					Shot.Delay = Delay;
					Shot.Dir = (BaseRot + FRotator(0.f, YawStep + YawOffset, 0.f)).Vector();
					Shot.Speed = Spd;
					Shot.ProjRadius = Rad;
					Shot.ProjDamage = Dmg;
					PendingShots.Add(Shot);
				}
			}
		}
		else
		{
			// 5-orb sweeping arc staggered across time.
			const float Sweeps[5] = {-18.f, -9.f, 0.f, 9.f, 18.f};
			const float DirSign = (StrafeSign > 0.f) ? 1.f : -1.f;
			for (int32 K = 0; K < 5; ++K)
			{
				FPendingShot Shot;
				Shot.Delay = K * 0.09f;
				Shot.Dir = (BaseRot + FRotator(0.f, Sweeps[K] * DirSign, 0.f)).Vector();
				Shot.Speed = 1460.f;
				Shot.ProjRadius = Rad;
				Shot.ProjDamage = Dmg;
				PendingShots.Add(Shot);
			}
		}
	}
	else
	{
		const float Spd = 1240.f;
		const float Dmg = 11.f;
		const float Rad = 26.f;
		if (Pattern == 0)
		{
			// 5-orb cross/diamond volley (dodgeable by side-step or ducking/jumping).
			const FVector2D Offsets[5] = {{0.f, 0.f}, {-11.f, 0.f}, {11.f, 0.f}, {0.f, 8.f}, {0.f, -8.f}};
			for (const FVector2D& Off : Offsets)
			{
				FPendingShot Shot;
				Shot.Delay = 0.f;
				Shot.Dir = (BaseRot + FRotator(Off.Y, Off.X, 0.f)).Vector();
				Shot.Speed = Spd;
				Shot.ProjRadius = Rad;
				Shot.ProjDamage = Dmg;
				PendingShots.Add(Shot);
			}
		}
		else
		{
			// 7-orb wide undulating curtain.
			for (int32 K = -3; K <= 3; ++K)
			{
				const float YawStep = float(K) * 8.f;
				const float PitchWave = (K % 2 == 0) ? 3.5f : -3.5f;
				FPendingShot Shot;
				Shot.Delay = 0.f;
				Shot.Dir = (BaseRot + FRotator(PitchWave, YawStep, 0.f)).Vector();
				Shot.Speed = 1180.f;
				Shot.ProjRadius = Rad;
				Shot.ProjDamage = Dmg;
				PendingShots.Add(Shot);
			}
		}
	}
}

float ASanctumDrone::GetBodyRadius() const
{
	return BodySphere ? BodySphere->GetScaledSphereRadius() : 112.f;
}

void ASanctumDrone::Tick(float Dt)
{
	Super::Tick(Dt);

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (AActor* Host = OrbitHost.Get())
	{
		const FVector CurrHostLoc = Host->GetActorLocation();
		const FVector HostDelta = CurrHostLoc - LastHostLocation;
		LastHostLocation = CurrHostLoc;
		HostLinearVelocity = (Dt > KINDA_SMALL_NUMBER) ? (HostDelta / Dt) : FVector::ZeroVector;
		if (!HostDelta.IsNearlyZero())
		{
			RoomCenter += HostDelta;
			RoamTarget += HostDelta;
			if (bRoomFlight)
			{
				LastSighting += HostDelta;
				LockedAim += HostDelta;
				HoverAnchor += HostDelta;
				// The heavy drone forms its pulse at an absolute position.
				if (ChargingBall && ChargingBall->IsVisible()) ChargingBall->AddWorldOffset(HostDelta);
				for (auto& Piece : WreckPieces)
				{
					if (!Piece->GetAttachParent())
						Piece->AddWorldOffset(HostDelta, false, nullptr, ETeleportType::TeleportPhysics);
				}
			}
			if (!bDead || bRoomFlight)
			{
				SetActorLocation(GetActorLocation() + HostDelta, false, nullptr, ETeleportType::TeleportPhysics);
			}
		}
	}

	// 血条生命周期：受击后保持若干秒再淡出
	if (HealthBarTimer > 0.f)
	{
		HealthBarTimer = FMath::Max(0.f, HealthBarTimer - Dt);
		HealthBarAlpha = FMath::Clamp(HealthBarTimer / 0.55f, 0.f, 1.f);
	}
	else
	{
		HealthBarAlpha = 0.f;
	}

	if (bDead)
	{
		DeathTimer -= Dt;
		// Give Chaos a step to integrate the killing impulse before separating the parts.
		if (bBreakupPending && DeathTimer < 7.46f) BreakApart();
		UpdateExhaust(Dt);
		if (GlowLight)
		{
			if (DeathTimer > 6.1f)
			{
				const float SparkAlpha = FMath::Clamp((DeathTimer - 6.1f) / 1.4f, 0.f, 1.f);
				const float Flicker = 0.5f + 0.5f * FMath::Sin(World->GetTimeSeconds() * 38.f);
				GlowLight->SetLightColor(FLinearColor(1.f, 0.42f, 0.08f));
				GlowLight->SetIntensity(BaseLightIntensity * 4.f * SparkAlpha * Flicker);
			}
			else if (GlowLight->Intensity > 0.f)
			{
				GlowLight->SetIntensity(0.f);
			}
		}

		if (DeathTimer < 1.0f && DeathTimer > 0.f)
		{
			const float ShrinkAlpha = FMath::Clamp(DeathTimer, 0.02f, 1.0f);
			if (bRagdollDetached && ConceptMesh)
			{
				if (ConceptMesh->IsSimulatingPhysics())
				{
					ConceptMesh->SetAllBodiesSimulatePhysics(false);
					ConceptMesh->SetSimulatePhysics(false);
					ConceptMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				}
				ConceptMesh->SetWorldScale3D(RagdollInitialScale * ShrinkAlpha);
			}
			else
			{
				if (BodySphere->IsSimulatingPhysics())
				{
					BodySphere->SetSimulatePhysics(false);
					BodySphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				}
				if (!WreckPieces.IsEmpty())
				{
					for (auto& Piece : WreckPieces)
					{
						if (Piece->IsSimulatingPhysics())
						{
							Piece->SetSimulatePhysics(false);
							Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
						}
						Piece->SetWorldScale3D(FVector(ShrinkAlpha));
					}
				}
				else if (Kind == EDroneKind::SciFi && SciFiMesh)
				{
					SciFiMesh->SetRelativeScale3D(RagdollInitialScale * ShrinkAlpha);
				}
				else if (ConceptMesh)
				{
					ConceptMesh->SetRelativeScale3D(RagdollInitialScale * ShrinkAlpha);
				}
			}
		}

		if (DeathTimer <= 0.f)
		{
			Destroy();
		}
		return;
	}

	auto* GM = World->GetAuthGameMode<AERLayerGameModeBase>();
	auto* SanctumGM = Cast<ASanctumEncounter>(GetOwner());

	if (bRoomFlight)
	{
		SetFlightActive(GM && GM->IsCombatActive());
		UpdateExhaust(Dt);
		if (!GM || !GM->IsCombatActive()) return;
		RecoveryTime = FMath::Max(0.f, RecoveryTime - Dt);
		AvoidCooldown = FMath::Max(0.f, AvoidCooldown - Dt);
	}

	// Light flash & telegraph intensity feedback
	if (HitFlashTimer > 0.f)
	{
		HitFlashTimer = FMath::Max(0.f, HitFlashTimer - Dt);
		GlowLight->SetLightColor(FLinearColor::White);
		// A sharp attack and short tail keep individual hits distinct under automatic fire.
		const float Pulse = FMath::Square(HitFlashTimer / .14f);
		GlowLight->SetIntensity(BaseLightIntensity * (bRoomFlight ? 1.f + 9.f * Pulse : 4.5f));
	}
	else if (bTelegraphing)
	{
		GlowLight->SetLightColor(FLinearColor(1.f, 0.15f, 0.05f));
		GlowLight->SetIntensity(BaseLightIntensity * 3.4f);
	}
	else
	{
		GlowLight->SetLightColor(BaseGlowColor);
		GlowLight->SetIntensity(BaseLightIntensity);
	}

	if (!GM || !GM->IsCombatActive())
	{
		PendingShots.Reset();
		return;
	}

	const float TimeSec = World->GetTimeSeconds();
	const float HoverBob = FMath::Sin(TimeSec * 2.4f + HoverPhase) * 28.f * Dt;

	APawn* PlayerPawn = nullptr;
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		PlayerPawn = PC->GetPawn();
	}

	const FVector Pos = GetActorLocation();
	const float BodyRadius = BodySphere->GetScaledSphereRadius();
	float LocalFloorZ = float(RoomCenter.Z);
	float LocalCeilZ = float(RoomCenter.Z) + RoomHeight;
	if (!bZeroGMode)
	{
		QueryFloorCeiling(Pos, LocalFloorZ, LocalCeilZ);
	}
	const float MinFlyZ = LocalFloorZ + BodyRadius + 65.f;
	const float MaxFlyZ = FMath::Max(
		MinFlyZ + 20.f,
		FMath::Min(LocalCeilZ - BodyRadius - 65.f, float(RoomCenter.Z) + FMath::Min(900.f, RoomHeight - 320.f)));

	bool bHasLOS = false;
	float PlayerDist = MAX_flt;
	FVector ToPlayer = FVector::ForwardVector;

	if (PlayerPawn && !GM->IsAutomatedSmoke())
	{
		const FVector PlayerAim = PlayerPawn->GetActorLocation() + FVector(0.f, 0.f, 48.f);
		ToPlayer = PlayerAim - Pos;
		PlayerDist = ToPlayer.Size();
		const bool bInView = !bRoomFlight || (bEngaged && LostSightTimer < .5f) || PlayerDist < 1000.f ||
			FVector::DotProduct(GetActorForwardVector(), ToPlayer.GetSafeNormal()) > .26f;
		if (bInView && PlayerDist <= 4200.f)
		{
			FCollisionQueryParams LOSParams(SCENE_QUERY_STAT(DroneLOS), false, this);
			LOSParams.AddIgnoredActor(PlayerPawn);
			bHasLOS = !World->LineTraceTestByChannel(Pos, PlayerAim, ECC_Visibility, LOSParams);
		}
	}

	const bool bUnstable = bRoomFlight && (RecoveryTime > 0.f || GetActorUpVector().Z < .76f);
	if (bRoomFlight)
	{
		if (bHasLOS) LastSighting = Pos + ToPlayer;
		if (!bHasLOS || bUnstable) CancelVolley();
	}
	// Recheck cover before releasing each wave, retaining its original aim.
	for (int32 I = PendingShots.Num() - 1; I >= 0; --I)
	{
		FPendingShot& Shot = PendingShots[I];
		Shot.Delay -= Dt;
		if (Shot.Delay <= 0.f)
		{
			if (!GM->IsAutomatedSmoke()) SpawnOrb(Shot.Dir, Shot.Speed, Shot.ProjRadius, Shot.ProjDamage);
			PendingShots.RemoveAtSwap(I);
		}
	}

	if (!bEngaged)
	{
		if (bHasLOS && PlayerDist <= 3400.f)
		{
			bEngaged = true;
			LostSightTimer = 0.f;
			AttackCooldown = Rng.FRandRange(0.75f, 1.4f);
			if (bRoomFlight)
			{
				if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
				{
					Audio->PlaySFXAtLocation(ESanctumSFX::DroneLock, Pos, .72f, Kind == EDroneKind::Concept ? 1.f : .76f);
				}
			}
		}
	}
	else
	{
		if (bHasLOS && PlayerDist <= 4400.f)
		{
			LostSightTimer = 0.f;
		}
		else
		{
			LostSightTimer += Dt;
			if (LostSightTimer > 5.0f)
			{
				bEngaged = false;
				bTelegraphing = false;
				PickRoamTarget();
			}
		}
	}

	FVector DesiredVel = FVector::ZeroVector;
	FRotator DesiredRot = GetActorRotation();

	if (!bEngaged)
	{
		RoamTimer -= Dt;
		const FVector Delta = RoamTarget - Pos;
		if (RoamTimer <= 0.f || Delta.SizeSquared() < FMath::Square(210.f))
		{
			PickRoamTarget();
		}
		const FVector Dir = (RoamTarget - Pos).GetSafeNormal();
		const float RoamSpeed = (Kind == EDroneKind::Concept) ? 340.f : 260.f;
		DesiredVel = Dir * RoamSpeed;
		if (!Dir.IsNearlyZero())
		{
			DesiredRot = bZeroGMode ? Dir.Rotation() : FRotator(0.f, Dir.Rotation().Yaw, 0.f);
		}
	}
	else if (bRoomFlight && !bHasLOS)
	{
		// Sweep the last visible corner, then widen the search until memory expires.
		const FVector Toward = (LastSighting - Pos).GetSafeNormal2D();
		const FVector Across(-Toward.Y, Toward.X, 0);
		const float Sweep = FMath::Sin(LostSightTimer * 2.f + HoverPhase);
		const float Height = FMath::Clamp(float(LastSighting.Z) + 240.f + Sweep * 145.f, MinFlyZ, MaxFlyZ);
		const float Range = FVector::Dist2D(Pos, LastSighting);
		DesiredVel = Toward * FMath::Clamp(Range - 480.f, -115.f, 310.f) + Across * (StrafeSign * 210.f);
		DesiredVel.Z = FMath::Clamp((Height - Pos.Z) * 1.6, -210., 210.);
		DesiredRot = FRotator(0, Toward.Rotation().Yaw + Sweep * LostSightTimer * 12.f, 0);
	}
	else if (PlayerPawn)
	{
		const FVector PlayerAim = PlayerPawn->GetActorLocation() + PlayerPawn->GetActorUpVector() * 48.f;
		const FVector AimDir = (PlayerAim - Pos).GetSafeNormal();
		DesiredRot = bZeroGMode ? AimDir.Rotation() : FRotator(FMath::Clamp(AimDir.Rotation().Pitch, -24.f, 24.f), AimDir.Rotation().Yaw, 0.f);

		StrafeFlipTimer -= Dt;
		if (StrafeFlipTimer <= 0.f)
		{
			StrafeSign = -StrafeSign;
			StrafeFlipTimer = Rng.FRandRange(2.4f, 4.6f);
		}

		const float MinRange = (Kind == EDroneKind::Concept) ? 1050.f : 1450.f;
		const float MaxRange = (Kind == EDroneKind::Concept) ? 1850.f : 2400.f;

		float Radial = 0.f;
		if (PlayerDist < MinRange) Radial = -1.f;
		else if (PlayerDist > MaxRange) Radial = 1.f;

		const float StrafeSpeed = (Kind == EDroneKind::Concept) ? 390.f : 280.f;
		const float MoveFactor = bTelegraphing || BurstElapsed >= 0.f ? 0.25f : 1.f;

		if (bZeroGMode)
		{
			const FVector Lateral3D = FVector::CrossProduct(AimDir, PlayerPawn->GetActorUpVector()).GetSafeNormal() * StrafeSign;
			const FVector Vertical3D = PlayerPawn->GetActorUpVector() * (FMath::Sin(TimeSec * 1.1f + HoverPhase) * 160.f);
			DesiredVel = (AimDir * Radial * 280.f + Lateral3D * StrafeSpeed) * MoveFactor + Vertical3D;
		}
		else
		{
			const FVector FlatToPlayer = FVector(AimDir.X, AimDir.Y, 0.f).GetSafeNormal();
			const FVector Lateral = FVector(-FlatToPlayer.Y, FlatToPlayer.X, 0.f) * StrafeSign;
			const float TargetZ = FMath::Clamp(PlayerAim.Z + (Kind == EDroneKind::Concept ? 210.f : 280.f), MinFlyZ, MaxFlyZ);
			const float VertVel = FMath::Clamp((TargetZ - Pos.Z) * 1.4f, -180.f, 180.f);
			DesiredVel = (FlatToPlayer * Radial * 260.f + Lateral * StrafeSpeed) * MoveFactor + FVector(0.f, 0.f, VertVel);
		}

		// Attack state machine
		if (bRoomFlight)
		{
			TickRoomAttack(Dt, PlayerAim, !bUnstable && PlayerDist <= 3400.f);
			if (bTelegraphing || BurstElapsed >= 0.f)
			{
				DesiredRot = (LockedAim - Pos).Rotation();
			}
		}
		else if (bTelegraphing)
		{
			TelegraphTimer -= Dt;
			if (TelegraphTimer <= 0.f)
			{
				bTelegraphing = false;
				if (bHasLOS && !GM->IsAutomatedSmoke())
				{
					FireBarrage(AimDir);
				}
				AttackCooldown = (Kind == EDroneKind::Concept)
					? Rng.FRandRange(2.0f, 2.7f)
					: Rng.FRandRange(2.6f, 3.4f);
			}
		}
		else
		{
			AttackCooldown -= Dt;
			if (AttackCooldown <= 0.f && bHasLOS && PlayerDist <= 3400.f)
			{
				bTelegraphing = true;
				TelegraphTimer = 0.45f;
				if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
				{
					Audio->PlaySFXAtLocation(ESanctumSFX::DroneCharge, GetActorLocation(), 0.70f, FMath::FRandRange(0.94f, 1.06f));
				}
			}
		}
	}

	// Sphere-sweep forward obstacle avoidance + 6-axis proximity cushion
	FCollisionObjectQueryParams SolidObjParams;
	SolidObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
	SolidObjParams.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams SweepParams(SCENE_QUERY_STAT(DroneAvoid), false, this);

	if (!DesiredVel.IsNearlyZero())
	{
		const FVector MoveDir = DesiredVel.GetSafeNormal();
		FHitResult WhiskerHit;
		if (World->SweepSingleByObjectType(
				WhiskerHit, Pos, Pos + MoveDir * 360.f, FQuat::Identity, SolidObjParams,
				FCollisionShape::MakeSphere(BodyRadius + 20.f), SweepParams))
		{
			const FVector Slide = FVector::VectorPlaneProject(DesiredVel, WhiskerHit.ImpactNormal);
			DesiredVel = Slide + WhiskerHit.ImpactNormal * 240.f;
			if (AvoidCooldown <= 0.f)
			{
				if (!bEngaged) PickRoamTarget();
				else StrafeSign = -StrafeSign;
				if (bRoomFlight) AvoidCooldown = .65f;
			}
		}
	}

	static const FVector CushionDirs[6] = {
		FVector(1.f, 0.f, 0.f), FVector(-1.f, 0.f, 0.f),
		FVector(0.f, 1.f, 0.f), FVector(0.f, -1.f, 0.f),
		FVector(0.f, 0.f, 1.f), FVector(0.f, 0.f, -1.f)
	};
	for (const FVector& CDir : CushionDirs)
	{
		FHitResult CushionHit;
		if (World->SweepSingleByObjectType(
				CushionHit, Pos, Pos + CDir * 55.f, FQuat::Identity, SolidObjParams,
				FCollisionShape::MakeSphere(BodyRadius), SweepParams))
		{
			const float Strength = 220.f * (1.f - FMath::Clamp(CushionHit.Time, 0.f, 1.f));
			DesiredVel += CushionHit.ImpactNormal * FMath::Max(60.f, Strength);
		}
	}

	// Monolith repulsion & sibling drone separation
	if (SanctumGM)
	{
		for (const TObjectPtr<UStaticMeshComponent>& MonoPtr : SanctumGM->GetMonoliths())
		{
			if (const UStaticMeshComponent* Mono = MonoPtr.Get())
			{
				const FVector Away = Pos - Mono->GetComponentLocation();
				const float SafeDist = Mono->Bounds.SphereRadius + BodyRadius + 120.f;
				const float Dist = Away.Size();
				if (Dist < SafeDist)
				{
					const FVector PushDir = (Dist > 1.f) ? (Away / Dist) : FVector::UpVector;
					DesiredVel += PushDir * FMath::Clamp((SafeDist - Dist) * 3.5f, 120.f, 480.f);
				}
			}
		}
	}

	for (const TObjectPtr<ASanctumDrone>& SiblingPtr : (SanctumGM ? SanctumGM->GetRoomDrones() : GM->GetDrones()))
	{
		const ASanctumDrone* Other = SiblingPtr.Get();
		if (!IsValid(Other) || Other == this || Other->IsHidden() || Other->IsDead())
		{
			continue;
		}
		const FVector Away = Pos - Other->GetActorLocation();
		const float SafeDist = BodyRadius * 2.f + 120.f;
		const float Dist = Away.Size();
		if (Dist < SafeDist)
		{
			const FVector PushDir = (Dist > 1.f) ? (Away / Dist) : FVector::RightVector;
			DesiredVel += PushDir * FMath::Clamp((SafeDist - Dist) * 2.8f, 90.f, 340.f);
		}
	}

	if (bRoomFlight)
	{
		FlyWithThrust(Dt, DesiredVel, DesiredRot.Yaw, MinFlyZ, MaxFlyZ);
		return;
	}

	Velocity = FMath::VInterpTo(Velocity, DesiredVel, Dt, 4.5f);
	KnockbackVel = FMath::VInterpTo(KnockbackVel, FVector::ZeroVector, Dt, 7.5f);
	FVector NextPos = Pos + (Velocity + KnockbackVel) * Dt + FVector(0.f, 0.f, HoverBob);

	if (bZeroGMode)
	{
		const FVector Offset = NextPos - RoomCenter;
		const float MaxSphereR = FMath::Max(600.f, RoomHalf);
		if (Offset.SizeSquared() > FMath::Square(MaxSphereR))
		{
			NextPos = RoomCenter + Offset.GetSafeNormal() * MaxSphereR;
		}
	}
	else
	{
		const float ClampHalf = FMath::Max(400.f, RoomHalf - 340.f);
		NextPos.X = FMath::Clamp(NextPos.X, RoomCenter.X - ClampHalf, RoomCenter.X + ClampHalf);
		NextPos.Y = FMath::Clamp(NextPos.Y, RoomCenter.Y - ClampHalf, RoomCenter.Y + ClampHalf);
		NextPos.Z = FMath::Clamp(NextPos.Z, MinFlyZ, MaxFlyZ);
	}

	if (SanctumGM)
	{
		for (const TObjectPtr<UStaticMeshComponent>& MonoPtr : SanctumGM->GetMonoliths())
		{
			if (const UStaticMeshComponent* Mono = MonoPtr.Get())
			{
				const FVector MonoPos = Mono->GetComponentLocation();
				const float HardDist = Mono->Bounds.SphereRadius + BodyRadius + 30.f;
				const FVector Delta = NextPos - MonoPos;
				const float Dist = Delta.Size();
				if (Dist < HardDist)
				{
					const FVector PushDir = (Dist > 1.f) ? (Delta / Dist) : FVector::UpVector;
					NextPos = MonoPos + PushDir * HardDist;
				}
			}
		}
	}

	FHitResult MoveHit;
	SetActorLocation(NextPos, true, &MoveHit);
	if (MoveHit.bStartPenetrating)
	{
		const FVector PushOut = MoveHit.ImpactNormal * (MoveHit.PenetrationDepth + 6.f);
		SetActorLocation(GetActorLocation() + PushOut, false);
		NextPos = GetActorLocation() + (Velocity + KnockbackVel) * Dt;
		MoveHit = FHitResult();
		SetActorLocation(NextPos, true, &MoveHit);
	}
	if (MoveHit.bBlockingHit)
	{
		Velocity = FVector::VectorPlaneProject(Velocity, MoveHit.ImpactNormal);
		const FVector Remaining = FVector::VectorPlaneProject(NextPos - GetActorLocation(), MoveHit.ImpactNormal);
		if (!Remaining.IsNearlyZero(0.1f))
		{
			FHitResult SlideHit;
			SetActorLocation(GetActorLocation() + Remaining, true, &SlideHit);
		}
	}
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), DesiredRot, Dt, 6.5f));
}
