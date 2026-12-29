#include "Arena/QueenBoss.h"
#include "Arena/ArenaEffects.h"
#include "Arena/ArenaGameMode.h"
#include "Arena/ArenaLayout.h"
#include "Audio/ERCombatAudio.h"
#include "Campaign/Host/ERLayerGameModeBase.h"
#include "Core/ERLog.h"
#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float SweepHalfAngleRad = 1.1868239f; // 68 degrees
	constexpr float LaserHitRadius = 74.f;
	constexpr float LaserJumpClearance = 52.f;
	constexpr float StompForwardOffset = 360.f;
	constexpr float IntroDuration = 2.15f;
	constexpr float StaggerDuration = 1.55f;
	constexpr float DeathWinDelay = 2.25f;
	constexpr float SiloX[] = { -186.f, -231.f, -276.f, -321.f };
	constexpr float SiloY[] = { -48.f, 48.f };
	const FVector LaserMeshOrigin(318.f, 0.f, 202.f);

	void PlayBoss2D(UObject* Ctx, ESanctumSFX Kind, float Volume, float Pitch)
	{
		if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(Ctx))
		{
			Audio->PlaySFX2D(Kind, Volume, Pitch);
		}
	}

	void PlayBossAt(UObject* Ctx, ESanctumSFX Kind, const FVector& Location, float Volume, float Pitch)
	{
		if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(Ctx))
		{
			Audio->PlaySFXAtLocation(Kind, Location, Volume, Pitch);
		}
	}

	float Smooth01(float T)
	{
		T = FMath::Clamp(T, 0.f, 1.f);
		return T * T * (3.f - 2.f * T);
	}
}

AQueenBoss::AQueenBoss()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	SetCanBeDamaged(true);

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);

	BodyPivot = CreateDefaultSubobject<USceneComponent>(TEXT("BodyPivot"));
	BodyPivot->SetMobility(EComponentMobility::Movable);
	BodyPivot->SetupAttachment(Root);

	BodyBlocker = CreateDefaultSubobject<USphereComponent>(TEXT("BodyHit"));
	BodyBlocker->InitSphereRadius(258.f);
	BodyBlocker->SetupAttachment(BodyPivot);
	BodyBlocker->SetRelativeLocation(FVector(0.f, 0.f, 315.f));
	BodyBlocker->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	BodyBlocker->SetCollisionObjectType(ECC_WorldDynamic);
	BodyBlocker->SetCollisionResponseToAllChannels(ECR_Ignore);
	BodyBlocker->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	BodyBlocker->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	BodyBlocker->SetCanEverAffectNavigation(false);

	WeakPoint = CreateDefaultSubobject<USphereComponent>(TEXT("WeakPoint"));
	WeakPoint->InitSphereRadius(88.f);
	WeakPoint->SetupAttachment(Root);
	WeakPoint->SetRelativeLocation(FVector(316.f, 0.f, 272.f));
	WeakPoint->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	WeakPoint->SetCollisionObjectType(ECC_WorldDynamic);
	WeakPoint->SetCollisionResponseToAllChannels(ECR_Ignore);
	WeakPoint->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	WeakPoint->SetCanEverAffectNavigation(false);

	CoreLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("CoreLight"));
	CoreLight->SetupAttachment(Root);
	CoreLight->SetMobility(EComponentMobility::Movable);
	CoreLight->SetRelativeLocation(FVector(320.f, 0.f, 300.f));
	CoreLight->SetUseInverseSquaredFalloff(false);
	CoreLight->SetLightFalloffExponent(2.f);
	CoreLight->SetCastShadows(false);
	CoreLight->SetAttenuationRadius(1600.f);
	CoreLight->SetIntensity(6.f);

	SiloLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("SiloLight"));
	SiloLight->SetupAttachment(BodyPivot);
	SiloLight->SetMobility(EComponentMobility::Movable);
	SiloLight->SetRelativeLocation(FVector(-250.f, 0.f, 540.f));
	SiloLight->SetUseInverseSquaredFalloff(false);
	SiloLight->SetLightFalloffExponent(2.f);
	SiloLight->SetCastShadows(false);
	SiloLight->SetAttenuationRadius(1500.f);
	SiloLight->SetIntensity(1.8f);
	SiloLight->SetLightColor(FLinearColor(1.f, 0.30f, 0.05f));

	LaserLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("LaserLight"));
	LaserLight->SetupAttachment(Root);
	LaserLight->SetMobility(EComponentMobility::Movable);
	LaserLight->SetUseInverseSquaredFalloff(false);
	LaserLight->SetLightFalloffExponent(2.f);
	LaserLight->SetCastShadows(false);
	LaserLight->SetAttenuationRadius(2400.f);
	LaserLight->SetLightColor(FLinearColor(1.f, 0.10f, 0.025f));
	LaserLight->SetIntensity(0.f);
	LaserLight->SetVisibility(false);

	LaserCoreMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LaserCore"));
	LaserCoreMesh->SetupAttachment(Root);
	LaserCoreMesh->SetMobility(EComponentMobility::Movable);
	LaserCoreMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LaserCoreMesh->SetCanEverAffectNavigation(false);
	LaserCoreMesh->SetCastShadow(false);
	LaserCoreMesh->SetVisibility(false);

	LaserGlowMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LaserGlow"));
	LaserGlowMesh->SetupAttachment(Root);
	LaserGlowMesh->SetMobility(EComponentMobility::Movable);
	LaserGlowMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LaserGlowMesh->SetCanEverAffectNavigation(false);
	LaserGlowMesh->SetCastShadow(false);
	LaserGlowMesh->SetVisibility(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderFinder.Succeeded())
	{
		LaserCoreMesh->SetStaticMesh(CylinderFinder.Object);
		LaserGlowMesh->SetStaticMesh(CylinderFinder.Object);
	}

	Legs = {
		{ TEXT("LegFrontL"), 0, 1.f, 0.f },
		{ TEXT("LegFrontR"), 0, -1.f, PI },
		{ TEXT("LegMidFL"), 1, 1.f, PI },
		{ TEXT("LegMidFR"), 1, -1.f, 0.f },
		{ TEXT("LegMidRL"), 2, 1.f, 0.f },
		{ TEXT("LegMidRR"), 2, -1.f, PI },
		{ TEXT("LegRearL"), 3, 1.f, PI },
		{ TEXT("LegRearR"), 3, -1.f, 0.f },
	};
}

void AQueenBoss::BeginPlay()
{
	Super::BeginPlay();
	AssembleVisuals();

	LaserCoreMID = ArenaFX::MakeAdditiveMID(this);
	LaserGlowMID = ArenaFX::MakeAdditiveMID(this);
	if (LaserCoreMesh && LaserCoreMID)
	{
		LaserCoreMesh->SetMaterial(0, LaserCoreMID);
	}
	if (LaserGlowMesh && LaserGlowMID)
	{
		LaserGlowMesh->SetMaterial(0, LaserGlowMID);
	}
}

USceneComponent* AQueenBoss::CreatePartPivot(FName PivotName, const FVector& PivotUE)
{
	if (TObjectPtr<USceneComponent>* Existing = PartPivots.Find(PivotName))
	{
		return Existing->Get();
	}
	USceneComponent* Pivot = NewObject<USceneComponent>(this, NAME_None);
	Pivot->SetMobility(EComponentMobility::Movable);
	Pivot->SetupAttachment(BodyPivot);
	Pivot->SetRelativeLocation(PivotUE);
	AddInstanceComponent(Pivot);
	Pivot->RegisterComponent();
	PartPivots.Add(PivotName, Pivot);
	return Pivot;
}

void AQueenBoss::AttachVisualPart(FName PartName, USceneComponent* Parent, const FVector& PivotUE, bool bUsePivot)
{
	UStaticMesh* Mesh = ArenaFX::LoadQueenMesh(*PartName.ToString());
	if (!Mesh)
	{
		return;
	}
	UStaticMeshComponent* MeshComp = NewObject<UStaticMeshComponent>(this, NAME_None);
	MeshComp->SetMobility(EComponentMobility::Movable);
	MeshComp->SetupAttachment(Parent ? Parent : BodyPivot.Get());
	if (bUsePivot)
	{
		MeshComp->SetRelativeLocation(-PivotUE);
	}
	MeshComp->SetStaticMesh(Mesh);
	MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeshComp->SetCanEverAffectNavigation(false);
	MeshComp->SetCastShadow(true);
	MeshComp->SetGenerateOverlapEvents(false);
	AddInstanceComponent(MeshComp);
	MeshComp->RegisterComponent();
	PartMeshes.Add(MeshComp);
}

void AQueenBoss::AssembleVisuals()
{
	if (bVisualsAssembled)
	{
		return;
	}
	bVisualsAssembled = true;

	AttachVisualPart(TEXT("Body"), BodyPivot, FVector::ZeroVector, false);
	AttachVisualPart(TEXT("Carapace"), BodyPivot, FVector::ZeroVector, false);

	USceneComponent* HeadPivot = CreatePartPivot(TEXT("Head"), HeadPivotLocation);
	AttachVisualPart(TEXT("Head"), HeadPivot, HeadPivotLocation, true);
	if (HeadPivot)
	{
		if (WeakPoint)
		{
			WeakPoint->AttachToComponent(HeadPivot, FAttachmentTransformRules::KeepWorldTransform);
		}
		if (CoreLight)
		{
			CoreLight->AttachToComponent(HeadPivot, FAttachmentTransformRules::KeepWorldTransform);
		}
	}

	USceneComponent* AbdomenPivot = CreatePartPivot(TEXT("Abdomen"), AbdomenPivotLocation);
	AttachVisualPart(TEXT("Abdomen"), AbdomenPivot, AbdomenPivotLocation, true);

	USceneComponent* HatchL = CreatePartPivot(TEXT("HatchL"), HatchLPivotLocation);
	AttachVisualPart(TEXT("HatchL"), HatchL, HatchLPivotLocation, true);
	USceneComponent* HatchR = CreatePartPivot(TEXT("HatchR"), HatchRPivotLocation);
	AttachVisualPart(TEXT("HatchR"), HatchR, HatchRPivotLocation, true);

	const FVector LegPivotsUE[] = {
		FVector(125.f, -148.f, 295.f), FVector(125.f, 148.f, 295.f),
		FVector(35.f, -166.f, 292.f), FVector(35.f, 166.f, 292.f),
		FVector(-65.f, -165.f, 295.f), FVector(-65.f, 165.f, 295.f),
		FVector(-175.f, -146.f, 302.f), FVector(-175.f, 146.f, 302.f),
	};
	for (int32 I = 0; I < Legs.Num() && I < UE_ARRAY_COUNT(LegPivotsUE); ++I)
	{
		// UE +Y is the robot's right in this rig (the Blender +Y left side maps to -Y after FBX mirroring).
		const FName PivotName = Legs[I].PivotName;
		USceneComponent* Pivot = CreatePartPivot(PivotName, LegPivotsUE[I]);
		AttachVisualPart(PivotName, Pivot, LegPivotsUE[I], true);
		Legs[I].LiftSign = LegPivotsUE[I].Y > 0.f ? -1.f : 1.f;
		const bool bLeftModelSide = LegPivotsUE[I].Y < 0.f;
		Legs[I].GaitOffset = ((Legs[I].Role + (bLeftModelSide ? 0 : 1)) % 2 == 0) ? 0.f : PI;
	}
}

void AQueenBoss::InitializeQueen(float InFloorZ)
{
	FloorZ = InFloorZ;
	FVector Loc = GetActorLocation();
	Loc.Z = FloorZ;
	SetActorLocation(Loc);
	bInitialized = true;
}

void AQueenBoss::StartIntro()
{
	if (State != EQueenState::Dormant)
	{
		return;
	}
	State = EQueenState::Intro;
	StateTime = 0.f;
	AttackTimer = 0.f;
	PlayBoss2D(this, ESanctumSFX::RingWarn, 0.9f, 0.62f);
	PlayBoss2D(this, ESanctumSFX::DroneCharge, 0.7f, 0.55f);
	UE_LOG(LogERWFC, Log, TEXT("[Arena] Queen engaged pos=%s"), *GetActorLocation().ToCompactString());
}

APawn* AQueenBoss::FindPlayer() const
{
	const UWorld* W = GetWorld();
	const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	return PC ? PC->GetPawn() : nullptr;
}

FVector AQueenBoss::GetPlayerLocation() const
{
	const APawn* P = FindPlayer();
	return P ? P->GetActorLocation() : (GetActorLocation() + GetActorForwardVector() * 1200.f);
}

float AQueenBoss::GetPlayerDistance2D() const
{
	return FVector::Dist2D(GetPlayerLocation(), GetActorLocation());
}

FVector AQueenBoss::GetCoreWorldLocation() const
{
	return WeakPoint ? WeakPoint->GetComponentLocation() : GetActorLocation() + FVector(0.f, 0.f, 272.f);
}

float AQueenBoss::GetLaserProgress() const
{
	if (State == EQueenState::LaserSweep)
	{
		return FMath::Clamp(StateTime / FMath::Max(0.1f, GetLaserSweepDuration()), 0.f, 1.f);
	}
	if (State == EQueenState::LaserWindup)
	{
		return 0.f;
	}
	return -1.f;
}

FString AQueenBoss::GetStateLabel() const
{
	switch (State)
	{
	case EQueenState::Dormant: return TEXT("Dormant");
	case EQueenState::Intro: return TEXT("Intro");
	case EQueenState::Chase: return TEXT("Chase");
	case EQueenState::StompWindup: return TEXT("StompWindup");
	case EQueenState::StompRecover: return TEXT("StompRecover");
	case EQueenState::MissileWindup: return TEXT("MissileWindup");
	case EQueenState::MissileLaunch: return TEXT("MissileLaunch");
	case EQueenState::LaserWindup: return TEXT("LaserWindup");
	case EQueenState::LaserSweep: return TEXT("LaserSweep");
	case EQueenState::Recover: return TEXT("Recover");
	case EQueenState::Stagger: return TEXT("Stagger");
	case EQueenState::Dead: return TEXT("Dead");
	default: return TEXT("Unknown");
	}
}

float AQueenBoss::GetWindupScale() const
{
	return Phase >= 3 ? 0.80f : (Phase == 2 ? 0.90f : 1.f);
}

float AQueenBoss::GetAttackCooldown() const
{
	return Phase >= 3 ? 1.42f : (Phase == 2 ? 1.92f : 2.35f);
}

int32 AQueenBoss::GetMissileCount() const
{
	return Phase >= 3 ? 12 : (Phase == 2 ? 10 : 8);
}

float AQueenBoss::GetLaserSweepDuration() const
{
	return Phase >= 3 ? 2.25f : (Phase == 2 ? 2.65f : 2.85f);
}

float AQueenBoss::GetChaseMoveSpeed() const
{
	return Phase >= 3 ? 305.f : (Phase == 2 ? 235.f : 175.f);
}

void AQueenBoss::EnterChase(float InAttackTimer)
{
	State = EQueenState::Chase;
	StateTime = 0.f;
	AttackTimer = InAttackTimer;
	bWalking = false;
}

EQueenAction AQueenBoss::ChooseAction(float DistanceToPlayer) const
{
	if (DistanceToPlayer <= GetStompRadius() + 240.f && LastAction != EQueenAction::Stomp)
	{
		return EQueenAction::Stomp;
	}
	if (Phase >= 2)
	{
		return (LastAction == EQueenAction::Missile || LastAction == EQueenAction::Stomp)
			? EQueenAction::Laser : EQueenAction::Missile;
	}
	return EQueenAction::Missile;
}

void AQueenBoss::BeginAction(EQueenAction Action)
{
	if (Action == EQueenAction::None)
	{
		EnterChase(0.6f);
		return;
	}
	LastAction = Action;
	AttackTimer = 0.f;
	StateTime = 0.f;
	bWalking = false;
	APawn* Player = FindPlayer();
	const FVector PlayerLoc = Player ? Player->GetActorLocation() : GetActorLocation() + GetActorForwardVector() * 1000.f;

	if (Action == EQueenAction::Stomp)
	{
		State = EQueenState::StompWindup;
		StompLift = 0.f;
		const FVector Fwd2D = FRotator(0.f, GetActorRotation().Yaw, 0.f).Vector().GetSafeNormal2D();
		StompCenter = FVector(GetActorLocation().X + Fwd2D.X * StompForwardOffset,
			GetActorLocation().Y + Fwd2D.Y * StompForwardOffset, FloorZ);
		const float Windup = 1.20f * GetWindupScale();
		if (UWorld* W = GetWorld())
		{
			const FVector MarkerLoc(StompCenter.X, StompCenter.Y, FloorZ + 4.f);
			UArenaEffectsPoolSubsystem* Pool = UArenaEffectsPoolSubsystem::Get(this);
			if (AArenaMarkerRing* Marker = Pool ? Pool->AcquireMarkerRing(MarkerLoc) : W->SpawnActor<AArenaMarkerRing>(MarkerLoc, FRotator::ZeroRotator))
			{
				Marker->InitMarker(GetStompRadius(), FLinearColor(1.f, 0.30f, 0.045f, 1.f), Windup);
				StompMarker = Marker;
			}
		}
		PlayBoss2D(this, ESanctumSFX::DroneCharge, 0.95f, 0.48f);
		UE_LOG(LogERWFC, Log, TEXT("[Arena] Queen stomp windup phase=%d"), Phase);
	}
	else if (Action == EQueenAction::Missile)
	{
		State = EQueenState::MissileWindup;
		SalvoCount = GetMissileCount();
		MissilesSpawned = 0;
		NextMissileTime = 0.f;
		PlayBoss2D(this, ESanctumSFX::CubeCharge, 0.85f, 0.64f);
		UE_LOG(LogERWFC, Log, TEXT("[Arena] Queen missile windup count=%d phase=%d"), SalvoCount, Phase);
	}
	else
	{
		State = EQueenState::LaserWindup;
		const FVector2D ToPlayer(PlayerLoc.X - GetActorLocation().X, PlayerLoc.Y - GetActorLocation().Y);
		LaserBaseYawRad = FMath::Atan2(ToPlayer.Y, ToPlayer.X);
		LaserCurrentYawRad = LaserBaseYawRad - SweepHalfAngleRad;
		LaserDamageBank = 0.f;
		bLaserVisible = true;
		PlayBoss2D(this, ESanctumSFX::DroneCharge, 0.95f, 0.75f);
		UE_LOG(LogERWFC, Log, TEXT("[Arena] Queen laser windup phase=%d"), Phase);
	}
}

void AQueenBoss::CleanupAction()
{
	if (StompMarker)
	{
		StompMarker->DeactivateToPool();
		StompMarker = nullptr;
	}
	HideLaser();
	StompLift = 0.f;
	LaserDamageBank = 0.f;
	bWalking = false;
}

void AQueenBoss::HideLaser()
{
	bLaserVisible = false;
	if (LaserCoreMesh)
	{
		LaserCoreMesh->SetVisibility(false);
	}
	if (LaserGlowMesh)
	{
		LaserGlowMesh->SetVisibility(false);
	}
	if (LaserLight)
	{
		LaserLight->SetIntensity(0.f);
		LaserLight->SetVisibility(false);
	}
}

void AQueenBoss::TriggerStagger()
{
	if (State == EQueenState::Dead)
	{
		return;
	}
	CleanupAction();
	State = EQueenState::Stagger;
	StateTime = 0.f;
	PhaseFlash = 1.f;
	PlayBoss2D(this, ESanctumSFX::DroneStall, 1.f, 0.58f);
	PlayBoss2D(this, ESanctumSFX::RingDetonate, 0.7f, 0.48f);
	UE_LOG(LogERWFC, Log, TEXT("[Arena] Queen phase -> %d hp=%.0f"), Phase, HP);
}

void AQueenBoss::EnterDead()
{
	CleanupAction();
	// The wreck sinks into the pad; stop blocking invisible space above it.
	if (BodyBlocker)
	{
		BodyBlocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (WeakPoint)
	{
		WeakPoint->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	State = EQueenState::Dead;
	StateTime = 0.f;
	DeathAlpha = 0.f;
	bDefeatBroadcast = false;
	bDeathBurstDone = false;
	HP = 0.f;
	PlayBoss2D(this, ESanctumSFX::DroneDestroy, 1.f, 0.42f);
	PlayBoss2D(this, ESanctumSFX::DroneStall, 0.95f, 0.36f);
	if (UWorld* W = GetWorld())
	{
		const FVector RingLoc(GetActorLocation().X, GetActorLocation().Y, FloorZ + 4.f);
		UArenaEffectsPoolSubsystem* Pool = UArenaEffectsPoolSubsystem::Get(this);
		if (AArenaShockRing* Ring = Pool ? Pool->AcquireShockRing(RingLoc) : W->SpawnActor<AArenaShockRing>(RingLoc, FRotator::ZeroRotator))
		{
			Ring->InitShock(240.f, 2250.f, 0.8f, FLinearColor(1.f, 0.23f, 0.04f, 1.f));
		}
	}
	UE_LOG(LogERWFC, Log, TEXT("[Arena] Queen dead after %.1fs"), GlobalTime);
}

float AQueenBoss::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (State == EQueenState::Dead || DamageAmount <= 0.f)
	{
		return 0.f;
	}
	bool bCrit = false;
	if (DamageEvent.GetTypeID() == FPointDamageEvent::ClassID)
	{
		const FPointDamageEvent* PointEvent = static_cast<const FPointDamageEvent*>(&DamageEvent);
		bCrit = PointEvent->HitInfo.Component == WeakPoint;
	}
	const float FinalDamage = FMath::Max(0.f, DamageAmount) * (bCrit ? 2.f : 1.f);
	HP = FMath::Max(0.f, HP - FinalDamage);
	CritFlash = bCrit ? 0.45f : CritFlash;
	HitFlash = 0.15f;
	if (State == EQueenState::Dormant)
	{
		StartIntro();
	}
	if (AERLayerGameModeBase* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AERLayerGameModeBase>() : nullptr)
	{
		GM->NotifyHitFeedback();
	}
	if (HP <= 0.f)
	{
		EnterDead();
		return FinalDamage;
	}
	static const float Thresholds[2] = { 0.65f, 0.32f };
	const int32 PrevPhase = Phase;
	while (Phase < 3 && HP <= MaxHP * Thresholds[Phase - 1])
	{
		++Phase;
	}
	if (Phase > PrevPhase)
	{
		TriggerStagger();
	}
	return FinalDamage;
}

void AQueenBoss::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Clamp(DeltaSeconds, 0.f, 0.05f);
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	CritFlash = FMath::Max(0.f, CritFlash - Dt);
	HitFlash = FMath::Max(0.f, HitFlash - Dt);
	PhaseFlash = FMath::Max(0.f, PhaseFlash - Dt * 1.6f);

	if (State == EQueenState::Dead)
	{
		StateTime += Dt;
		GlobalTime += Dt;
		DeathAlpha = Smooth01(StateTime / 2.1f);
		if (!bDeathBurstDone && StateTime >= 0.95f)
		{
			bDeathBurstDone = true;
			const FVector RingLoc(GetActorLocation().X, GetActorLocation().Y, FloorZ + 4.f);
			UArenaEffectsPoolSubsystem* Pool = UArenaEffectsPoolSubsystem::Get(this);
			if (AArenaShockRing* Ring = Pool ? Pool->AcquireShockRing(RingLoc) : World->SpawnActor<AArenaShockRing>(RingLoc, FRotator::ZeroRotator))
			{
				Ring->InitShock(160.f, 1650.f, 0.66f, FLinearColor(1.f, 0.66f, 0.30f, 1.f));
			}
			PlayBossAt(this, ESanctumSFX::RingDetonate, GetActorLocation(), 1.f, 0.55f);
		}
		if (!bDefeatBroadcast && StateTime >= DeathWinDelay)
		{
			bDefeatBroadcast = true;
			if (AArenaGameMode* ArenaGM = Cast<AArenaGameMode>(World->GetAuthGameMode()))
			{
				ArenaGM->OnQueenDefeated(this);
			}
		}
		UpdateBodyAnimation(Dt);
		UpdateLights();
		return;
	}

	AERLayerGameModeBase* GM = World->GetAuthGameMode<AERLayerGameModeBase>();
	if (GM && !GM->IsCombatActive())
	{
		return;
	}

	APawn* Player = FindPlayer();
	if (State == EQueenState::Dormant)
	{
		GlobalTime += Dt;
		if (Player && Player->GetActorLocation().X > ArenaLayout::WakeLineX)
		{
			StartIntro();
		}
		else
		{
			UpdateBodyAnimation(Dt);
			UpdateLights();
			return;
		}
	}

	StateTime += Dt;
	GlobalTime += Dt;
	const float Distance = Player ? FVector::Dist2D(Player->GetActorLocation(), GetActorLocation()) : 100000.f;

	switch (State)
	{
	case EQueenState::Intro:
		if (Player)
		{
			const float TargetYaw = (Player->GetActorLocation() - GetActorLocation()).Rotation().Yaw;
			SetActorRotation(FRotator(0.f, FMath::FixedTurn(GetActorRotation().Yaw, TargetYaw, 68.f * Dt), 0.f));
		}
		if (StateTime >= IntroDuration)
		{
			EnterChase(0.35f);
		}
		break;

	case EQueenState::Chase:
		TickChase(Player, Dt, Distance);
		break;

	case EQueenState::StompWindup:
	{
		const float Windup = 1.20f * GetWindupScale();
		StompLift = Smooth01(StateTime / FMath::Max(0.2f, Windup));
		if (StateTime >= Windup)
		{
			if (Player)
			{
				ApplyStompImpact(Player);
			}
			if (StompMarker)
			{
				StompMarker->DeactivateToPool();
				StompMarker = nullptr;
			}
			StompLift = 0.f;
			SlamPulse = 1.f;
			State = EQueenState::StompRecover;
			StateTime = 0.f;
		}
		break;
	}

	case EQueenState::StompRecover:
		if (StateTime >= 0.80f)
		{
			EnterChase(GetAttackCooldown());
		}
		break;

	case EQueenState::MissileWindup:
		if (StateTime >= 0.95f * GetWindupScale())
		{
			State = EQueenState::MissileLaunch;
			StateTime = 0.f;
			NextMissileTime = 0.f;
		}
		break;

	case EQueenState::MissileLaunch:
		if (Player)
		{
			TickMissileLaunch(Player, Dt, Distance);
		}
		else
		{
			// 无有效目标时直接收尾，避免永久死锁在 MissileLaunch 状态
			MissilesSpawned = SalvoCount;
		}
		if (MissilesSpawned >= SalvoCount && StateTime > NextMissileTime + 0.42f)
		{
			State = EQueenState::Recover;
			StateTime = 0.f;
			RecoverDuration = 0.45f;
		}
		break;

	case EQueenState::LaserWindup:
		LaserCurrentYawRad = LaserBaseYawRad - SweepHalfAngleRad;
		UpdateLaserVisual(LaserCurrentYawRad, true, StateTime / FMath::Max(0.2f, 1.25f * GetWindupScale()));
		if (StateTime >= 1.25f * GetWindupScale())
		{
			State = EQueenState::LaserSweep;
			StateTime = 0.f;
			LaserDamageBank = 0.f;
			PlayBoss2D(this, ESanctumSFX::DroneFire, 0.95f, 0.48f);
			PlayBoss2D(this, ESanctumSFX::RingWarn, 0.6f, 0.9f);
			UE_LOG(LogERWFC, Log, TEXT("[Arena] Queen laser sweep phase=%d duration=%.2f"), Phase, GetLaserSweepDuration());
		}
		break;

	case EQueenState::LaserSweep:
	{
		const float Duration = GetLaserSweepDuration();
		const float T = FMath::Clamp(StateTime / Duration, 0.f, 1.f);
		LaserCurrentYawRad = LaserBaseYawRad - SweepHalfAngleRad + (2.f * SweepHalfAngleRad) * T;
		UpdateLaserVisual(LaserCurrentYawRad, false, T);
		if (Player)
		{
			ApplyLaserDamage(Player, Dt, Distance);
		}
		if (StateTime >= Duration)
		{
			HideLaser();
			State = EQueenState::Recover;
			StateTime = 0.f;
			RecoverDuration = 0.55f;
		}
		break;
	}

	case EQueenState::Recover:
		if (StateTime >= RecoverDuration)
		{
			EnterChase(GetAttackCooldown());
		}
		break;

	case EQueenState::Stagger:
		if (StateTime >= StaggerDuration)
		{
			EnterChase(1.15f);
		}
		break;

	default:
		break;
	}

	UpdateBodyAnimation(Dt);
	UpdateLights();
}

void AQueenBoss::TickChase(APawn* Player, float DeltaSeconds, float Distance)
{
	if (!Player)
	{
		return;
	}
	const FVector Loc = GetActorLocation();
	const FVector PlayerLoc = Player->GetActorLocation();
	const float TargetYaw = (PlayerLoc - Loc).Rotation().Yaw;
	SetActorRotation(FRotator(0.f, FMath::FixedTurn(GetActorRotation().Yaw, TargetYaw, (58.f + float(Phase) * 7.f) * DeltaSeconds), 0.f));

	bool bMoved = false;
	if (Distance > 1250.f)
	{
		const FVector Dir = (PlayerLoc - Loc).GetSafeNormal2D();
		const float Speed = GetChaseMoveSpeed();
		FVector Next = Loc + Dir * Speed * DeltaSeconds;
		Next.X = FMath::Clamp(Next.X, -900.f, 2180.f);
		Next.Y = FMath::Clamp(Next.Y, -1500.f, 1500.f);
		Next.Z = FloorZ;
		if (FVector::DistSquared2D(Next, Loc) > 1.f)
		{
			SetActorLocation(Next);
			bMoved = true;
		}
	}
	bWalking = bMoved;
	AttackTimer -= DeltaSeconds;
	if (AttackTimer <= 0.f)
	{
		BeginAction(ChooseAction(Distance));
	}
}

void AQueenBoss::ApplyStompImpact(APawn* Player)
{
	if (!Player)
	{
		return;
	}
	UWorld* World = GetWorld();
	const FVector ImpactLoc(StompCenter.X, StompCenter.Y, FloorZ + 4.f);
	if (World)
	{
		UArenaEffectsPoolSubsystem* Pool = UArenaEffectsPoolSubsystem::Get(this);
		if (AArenaShockRing* Outer = Pool ? Pool->AcquireShockRing(ImpactLoc) : World->SpawnActor<AArenaShockRing>(ImpactLoc, FRotator::ZeroRotator))
		{
			Outer->InitShock(170.f, GetStompRadius() * 1.22f, 0.52f, FLinearColor(1.f, 0.28f, 0.04f, 1.f));
		}
		if (AArenaShockRing* Inner = Pool ? Pool->AcquireShockRing(ImpactLoc) : World->SpawnActor<AArenaShockRing>(ImpactLoc, FRotator::ZeroRotator))
		{
			Inner->InitShock(60.f, GetStompRadius() * 0.62f, 0.30f, FLinearColor(1.f, 0.76f, 0.38f, 1.f));
		}
	}
	PlayBossAt(this, ESanctumSFX::RingDetonate, ImpactLoc, 1.f, 0.52f);
	PlayBossAt(this, ESanctumSFX::DroneImpact, ImpactLoc, 0.9f, 0.42f);

	const FVector P = Player->GetActorLocation();
	if (FVector::Dist2D(P, StompCenter) <= GetStompRadius() + 24.f && FMath::Abs(P.Z - FloorZ) < 240.f)
	{
		const float Damage = 42.f + 6.f * float(Phase - 1);
		FVector Dir = (P - StompCenter).GetSafeNormal2D();
		if (Dir.IsNearlyZero())
		{
			Dir = GetActorForwardVector().GetSafeNormal2D();
		}
		FHitResult Hit;
		Hit.Location = P;
		Hit.ImpactPoint = P;
		Hit.ImpactNormal = Dir;
		FPointDamageEvent Ev(Damage, Hit, Dir, nullptr);
		Player->TakeDamage(Damage, Ev, nullptr, this);
		if (ACharacter* Character = Cast<ACharacter>(Player))
		{
			Character->LaunchCharacter(Dir * 720.f + FVector(0.f, 0.f, 360.f), true, true);
		}
	}
}

void AQueenBoss::TickMissileLaunch(APawn* Player, float DeltaSeconds, float Distance)
{
	if (!Player || MissilesSpawned >= SalvoCount)
	{
		return;
	}
	if (StateTime >= NextMissileTime)
	{
		LaunchMissilePair(Player, Distance);
		MissilesSpawned += 2;
		NextMissileTime = StateTime + 0.13f;
	}
}

void AQueenBoss::LaunchMissilePair(APawn* Player, float Distance)
{
	UWorld* World = GetWorld();
	if (!World || !Player)
	{
		return;
	}
	const FVector PlayerLoc = Player->GetActorLocation();
	const FVector PlayerVel = Player->GetVelocity();
	const float Flight = FMath::Max(2.05f, 2.65f - 0.15f * float(Phase - 1));
	const bool bFirstPair = MissilesSpawned == 0;
	for (int32 I = 0; I < 2; ++I)
	{
		const int32 Idx = MissilesSpawned + I;
		const float Angle = 2.3999632f * float(Idx) + 0.45f;
		const float RingRadius = 85.f + 66.f * FMath::Sqrt(float(Idx) + 0.25f);
		FVector Target = PlayerLoc + FVector(FMath::Cos(Angle) * RingRadius, FMath::Sin(Angle) * RingRadius, 0.f);
		if (Idx < 2)
		{
			Target = PlayerLoc + FVector(Idx == 0 ? -80.f : 80.f, Idx == 0 ? -115.f : 115.f, 0.f);
		}
		const float Lead = (Idx % 3 == 2) ? 0.42f : ((Idx % 3 == 1) ? 0.18f : 0.f);
		Target += PlayerVel * Lead;
		Target.X = FMath::Clamp(Target.X, -3480.f, 3260.f);
		Target.Y = FMath::Clamp(Target.Y, -3080.f, 3080.f);
		Target.Z = FloorZ + 4.f;

		const int32 SiloIdx = (Idx / 2) % 4;
		const FVector LocalStart(SiloX[SiloIdx], SiloY[I], 476.f);
		const FVector Start = GetActorLocation() + GetActorQuat().RotateVector(LocalStart);
		const float Damage = 22.f + 3.f * float(Phase - 1);
		UArenaEffectsPoolSubsystem* Pool = UArenaEffectsPoolSubsystem::Get(this);
		if (AArenaMissile* Missile = Pool ? Pool->AcquireMissile(Start) : World->SpawnActor<AArenaMissile>(Start, FRotator::ZeroRotator))
		{
			Missile->Launch(Start, Target, Flight, Damage, 350.f);
			++LaunchedMissileCount;
		}
	}
	if (bFirstPair)
	{
		UE_LOG(LogERWFC, Log, TEXT("[Arena] Queen salvo launched count=%d flight=%.2f"), SalvoCount, Flight);
	}
	PlayBossAt(this, ESanctumSFX::DroneFire, GetActorLocation() + FVector(0.f, 0.f, 320.f), 0.62f, 0.58f);
}

void AQueenBoss::ApplyLaserDamage(APawn* Player, float DeltaSeconds, float Distance)
{
	if (!Player || !bLaserVisible)
	{
		return;
	}
	const FVector P = Player->GetActorLocation();
	const float FeetZ = P.Z - 88.f;
	const FVector A2D(LaserStartWorld.X, LaserStartWorld.Y, 0.f);
	const FVector B2D(LaserEndWorld.X, LaserEndWorld.Y, 0.f);
	const FVector P2D(P.X, P.Y, 0.f);
	const float SegmentDistance = FMath::PointDistToSegment(P2D, A2D, B2D);
	if (SegmentDistance <= LaserHitRadius + 34.f && FeetZ <= FloorZ + LaserJumpClearance)
	{
		LaserDamageBank += (27.f + 2.f * float(Phase - 2)) * DeltaSeconds;
		// Apply damage in small chunks rather than once per sub-point, so a
		// single hurt sound / flinch is not retriggered 25+ times a second.
		if (LaserDamageBank >= 3.f)
		{
			const int32 Whole = FMath::FloorToInt(LaserDamageBank);
			if (Whole >= 1)
			{
				LaserDamageBank -= float(Whole);
				const FVector Nearest = FMath::ClosestPointOnSegment(P2D, A2D, B2D);
				FVector Knock = (P2D - Nearest).GetSafeNormal();
				if (Knock.IsNearlyZero())
				{
					Knock = GetActorForwardVector();
				}
				FHitResult Hit;
				Hit.Location = P;
				Hit.ImpactPoint = P;
				Hit.ImpactNormal = Knock;
				FPointDamageEvent Ev(float(Whole), Hit, Knock, nullptr);
				Player->TakeDamage(float(Whole), Ev, nullptr, this);
			}
		}
	}
	else
	{
		LaserDamageBank = FMath::Min(LaserDamageBank, 2.5f);
	}
}

void AQueenBoss::UpdateLaserVisual(float YawRad, bool bTelegraph, float Alpha)
{
	const FVector Origin = GetActorLocation();
	const FVector Dir(FMath::Cos(YawRad), FMath::Sin(YawRad), 0.f);
	float TMax = GetLaserRange();
	const float BX = ArenaLayout::ArenaHalfX - 130.f;
	const float BY = ArenaLayout::ArenaHalfY - 130.f;
	if (Dir.X > 1e-4f) TMax = FMath::Min(TMax, (BX - Origin.X) / Dir.X);
	else if (Dir.X < -1e-4f) TMax = FMath::Min(TMax, (-BX - Origin.X) / Dir.X);
	if (Dir.Y > 1e-4f) TMax = FMath::Min(TMax, (BY - Origin.Y) / Dir.Y);
	else if (Dir.Y < -1e-4f) TMax = FMath::Min(TMax, (-BY - Origin.Y) / Dir.Y);
	TMax = FMath::Max(320.f, TMax);

	LaserStartWorld = Origin + GetActorQuat().RotateVector(LaserMeshOrigin);
	LaserEndWorld = FVector(Origin.X + Dir.X * TMax, Origin.Y + Dir.Y * TMax, FloorZ + 86.f);
	const FVector Beam = LaserEndWorld - LaserStartWorld;
	const float Length = FMath::Max(1.f, float(Beam.Size()));
	const FRotator BeamRot = FRotationMatrix::MakeFromZ(Beam.GetSafeNormal()).Rotator();
	const FVector Mid = (LaserStartWorld + LaserEndWorld) * 0.5f;

	const float Flicker = 0.78f + 0.22f * FMath::Sin(GlobalTime * 34.f);
	const float CoreRadius = bTelegraph ? 6.f : 16.f;
	const float GlowRadius = bTelegraph ? 12.f : 28.f;
	if (LaserCoreMesh)
	{
		LaserCoreMesh->SetWorldLocationAndRotation(Mid, BeamRot);
		LaserCoreMesh->SetWorldScale3D(FVector(CoreRadius / 50.f, CoreRadius / 50.f, Length / 100.f));
		LaserCoreMesh->SetVisibility(true);
	}
	if (LaserGlowMesh)
	{
		LaserGlowMesh->SetWorldLocationAndRotation(Mid, BeamRot);
		LaserGlowMesh->SetWorldScale3D(FVector(GlowRadius / 50.f, GlowRadius / 50.f, Length / 100.f));
		LaserGlowMesh->SetVisibility(true);
	}
	const FLinearColor CoreColor = bTelegraph ? FLinearColor(1.f, 0.46f, 0.10f, 1.f) : FLinearColor(1.f, 0.62f, 0.36f, 1.f);
	const FLinearColor GlowColor = bTelegraph ? FLinearColor(1.f, 0.30f, 0.04f, 1.f) : FLinearColor(1.f, 0.055f, 0.012f, 1.f);
	ArenaFX::ApplyAdditive(LaserCoreMID, CoreColor, bTelegraph ? 3.2f * Flicker : 10.5f, bTelegraph ? 0.62f : 0.98f);
	ArenaFX::ApplyAdditive(LaserGlowMID, GlowColor, bTelegraph ? 1.1f : 4.2f, bTelegraph ? 0.26f + 0.10f * Flicker : 0.42f);
	if (LaserLight)
	{
		LaserLight->SetWorldLocation(LaserStartWorld + Dir * 120.f + FVector(0.f, 0.f, 20.f));
		LaserLight->SetVisibility(true);
		LaserLight->SetIntensity(bTelegraph ? (3.f + 1.8f * Flicker) : (22.f + 7.f * Flicker));
		LaserLight->SetLightColor(bTelegraph ? FLinearColor(1.f, 0.34f, 0.06f) : FLinearColor(1.f, 0.10f, 0.025f));
	}
	bLaserVisible = true;
}

void AQueenBoss::UpdateBodyAnimation(float DeltaSeconds)
{
	if (!BodyPivot)
	{
		return;
	}
	const float Windup = 1.20f * GetWindupScale();
	if (State == EQueenState::StompWindup)
	{
		StompLift = Smooth01(StateTime / FMath::Max(0.2f, Windup));
	}
	else if (State != EQueenState::StompRecover)
	{
		StompLift = FMath::FInterpTo(StompLift, 0.f, DeltaSeconds, 12.f);
	}
	if (State != EQueenState::StompRecover && State != EQueenState::StompWindup && State != EQueenState::Dead)
	{
		SlamPulse = FMath::FInterpTo(SlamPulse, 0.f, DeltaSeconds, 7.f);
	}
	if (State == EQueenState::StompRecover)
	{
		StompLift = 0.f;
		SlamPulse = FMath::FInterpTo(SlamPulse, 0.f, DeltaSeconds, 6.5f);
	}

	MoveAlpha = FMath::FInterpTo(MoveAlpha, bWalking ? 1.f : 0.f, DeltaSeconds, 7.f);
	WalkPhase += DeltaSeconds * FMath::Lerp(4.0f, 6.1f, MoveAlpha) * MoveAlpha;

	const bool bRackOpenState = State == EQueenState::MissileWindup || State == EQueenState::MissileLaunch;
	HatchOpen = FMath::FInterpTo(HatchOpen, bRackOpenState ? 1.f : 0.f, DeltaSeconds, bRackOpenState ? 11.f : 5.5f);

	float BodyZ = FMath::Sin(GlobalTime * 1.15f) * 3.f + FMath::Sin(WalkPhase * 2.f) * 9.f * MoveAlpha;
	float Pitch = FMath::Sin(WalkPhase * 2.f + 0.4f) * 1.4f * MoveAlpha;
	float Roll = FMath::Sin(WalkPhase) * 1.6f * MoveAlpha;
	const float StaggerAlpha = State == EQueenState::Stagger ? 1.f - FMath::Clamp(StateTime / StaggerDuration, 0.f, 1.f) : 0.f;

	if (State == EQueenState::StompWindup)
	{
		BodyZ += 34.f * StompLift;
		Pitch += 8.f * StompLift;
	}
	else if (State == EQueenState::StompRecover)
	{
		BodyZ -= 52.f * SlamPulse;
		Pitch -= 10.f * SlamPulse;
	}
	else if (State == EQueenState::MissileWindup || State == EQueenState::MissileLaunch)
	{
		const float Rear = State == EQueenState::MissileWindup
			? Smooth01(StateTime / FMath::Max(0.2f, 0.95f * GetWindupScale())) : 1.f;
		BodyZ += 26.f * Rear;
		Pitch += 7.f * Rear;
	}
	else if (State == EQueenState::LaserWindup || State == EQueenState::LaserSweep)
	{
		BodyZ -= 14.f;
		Pitch -= 1.5f;
	}
	if (StaggerAlpha > 0.f)
	{
		Roll += FMath::Sin(GlobalTime * 21.f) * 3.2f * StaggerAlpha;
		BodyZ -= 22.f * StaggerAlpha;
		Pitch -= 3.f * StaggerAlpha;
	}
	if (State == EQueenState::Dead)
	{
		BodyZ = FMath::Lerp(FMath::Sin(GlobalTime * 1.15f) * 3.f, -178.f, DeathAlpha);
		Pitch = FMath::Lerp(0.f, -13.f, DeathAlpha);
		Roll = FMath::Lerp(0.f, 7.f, DeathAlpha);
	}
	BodyPivot->SetRelativeLocation(FVector(0.f, 0.f, BodyZ));
	BodyPivot->SetRelativeRotation(FRotator(Pitch, 0.f, Roll));

	for (const FLeg& Leg : Legs)
	{
		USceneComponent* Pivot = PartPivots.FindRef(Leg.PivotName);
		if (!Pivot)
		{
			continue;
		}
		const float S = FMath::Sin(WalkPhase + Leg.GaitOffset);
		const float C = FMath::Cos(WalkPhase + Leg.GaitOffset);
		float Lift = FMath::Max(0.f, S) * 7.0f * MoveAlpha;
		float Swing = C * 7.2f * MoveAlpha;
		if (Leg.Role == 0)
		{
			Lift += 35.f * StompLift - 3.f * SlamPulse;
			Swing += 6.f * StompLift;
		}
		if (Leg.Role == 3 && StaggerAlpha > 0.f)
		{
			Lift += 4.f * StaggerAlpha * FMath::Sin(GlobalTime * 18.f + float(Leg.Role));
		}
		if (State == EQueenState::Dead)
		{
			Lift += 8.f * DeathAlpha;
			Swing += (Leg.Role < 2 ? 12.f : -10.f) * DeathAlpha;
		}
		Pivot->SetRelativeRotation(FRotator(0.f, Swing, Leg.LiftSign * Lift));
	}

	if (USceneComponent* HatchL = PartPivots.FindRef(TEXT("HatchL")))
	{
		HatchL->SetRelativeRotation(FRotator(0.f, 0.f, -62.f * HatchOpen));
	}
	if (USceneComponent* HatchR = PartPivots.FindRef(TEXT("HatchR")))
	{
		HatchR->SetRelativeRotation(FRotator(0.f, 0.f, 62.f * HatchOpen));
	}
	if (USceneComponent* AbdomenPivot = PartPivots.FindRef(TEXT("Abdomen")))
	{
		AbdomenPivot->SetRelativeRotation(FRotator(FMath::Sin(GlobalTime * 0.8f) * 1.1f - 2.5f * HatchOpen, 0.f, 0.f));
	}

	FRotator HeadTarget = FRotator::ZeroRotator;
	if (State == EQueenState::Dead)
	{
		HeadTarget = FRotator(-18.f * DeathAlpha, 0.f, 4.f * DeathAlpha);
	}
	else if (State == EQueenState::LaserWindup || State == EQueenState::LaserSweep)
	{
		const float ActorYawRad = FMath::DegreesToRadians(GetActorRotation().Yaw);
		const float DeltaYaw = FMath::UnwindRadians(LaserCurrentYawRad - ActorYawRad);
		HeadTarget.Yaw = FMath::Clamp(FMath::RadiansToDegrees(DeltaYaw), -42.f, 42.f);
		HeadTarget.Pitch = -7.f;
	}
	else if (const APawn* Player = FindPlayer())
	{
		const FVector Local = GetActorRotation().UnrotateVector(Player->GetActorLocation() - GetActorLocation());
		HeadTarget.Yaw = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Local.Y, FMath::Max(1.f, Local.X))), -16.f, 16.f);
		HeadTarget.Pitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Local.Z - 250.f, FMath::Max(1.f, float(Local.Size2D())))), -6.f, 10.f);
	}
	HeadCurrentRotation.Yaw = FMath::FInterpTo(HeadCurrentRotation.Yaw, HeadTarget.Yaw, DeltaSeconds, 5.5f);
	HeadCurrentRotation.Pitch = FMath::FInterpTo(HeadCurrentRotation.Pitch, HeadTarget.Pitch, DeltaSeconds, 5.5f);
	HeadCurrentRotation.Roll = FMath::FInterpTo(HeadCurrentRotation.Roll, HeadTarget.Roll, DeltaSeconds, 5.5f);
	if (USceneComponent* HeadPivot = PartPivots.FindRef(TEXT("Head")))
	{
		HeadPivot->SetRelativeRotation(HeadCurrentRotation);
	}
}

void AQueenBoss::UpdateLights()
{
	const FLinearColor PhaseColor = Phase >= 3 ? FLinearColor(1.f, 0.11f, 0.035f)
		: (Phase == 2 ? FLinearColor(1.f, 0.33f, 0.07f) : FLinearColor(1.f, 0.56f, 0.20f));
	const float Pulse = 0.5f + 0.5f * FMath::Sin(GlobalTime * (State == EQueenState::Dormant ? 1.4f : 2.6f + float(Phase) * 0.5f));
	float CoreIntensity = (State == EQueenState::Dormant ? 4.2f : 7.0f) + 1.8f * Pulse + 8.f * HatchOpen
		+ HitFlash * 28.f + CritFlash * 24.f;
	if (State == EQueenState::LaserWindup || State == EQueenState::LaserSweep)
	{
		CoreIntensity += 5.f;
	}
	if (State == EQueenState::Dead)
	{
		CoreIntensity = FMath::Max(0.f, (1.f - DeathAlpha) * 5.f);
	}
	if (CoreLight)
	{
		CoreLight->SetLightColor(PhaseColor);
		CoreLight->SetIntensity(CoreIntensity);
	}
	if (SiloLight)
	{
		SiloLight->SetLightColor(FLinearColor(1.f, 0.30f, 0.05f));
		SiloLight->SetIntensity(1.4f + 10.f * HatchOpen + (bLaserVisible ? 4.f : 0.f));
	}
	if (!bLaserVisible && LaserLight)
	{
		LaserLight->SetIntensity(0.f);
		LaserLight->SetVisibility(false);
	}
}
