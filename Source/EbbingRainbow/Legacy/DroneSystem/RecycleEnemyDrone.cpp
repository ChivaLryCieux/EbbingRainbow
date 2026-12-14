// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/DroneSystem/RecycleEnemyDrone.h"

#include "Core/ERAssetCatalog.h"
#include "Legacy/DroneSystem/RecycleDrone.h"
#include "Legacy/DroneSystem/RecycleGameMode.h"
#include "Legacy/DroneSystem/RecyclePlayerController.h"
#include "Legacy/DroneSystem/RecycleSoundscapeSubsystem.h"
#include "Legacy/DroneSystem/RecycleUpgradeSubsystem.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

ARecycleEnemyDrone::ARecycleEnemyDrone()
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(48.0f, 60.0f);
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	GetCapsuleComponent()->SetCollisionResponseToAllChannels(ECR_Block);

	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		MeshComp->SetRelativeLocation(FVector(0.0f, 0.0f, -58.0f));
		MeshComp->SetRelativeScale3D(FVector(0.85f));
	}

	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->DefaultLandMovementMode = MOVE_Flying;
		Move->GravityScale = 0.0f;
	}

	HostileLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("HostileLight"));
	HostileLight->SetupAttachment(RootComponent);
	HostileLight->SetRelativeLocation(FVector(0.0f, 0.0f, 35.0f));
	HostileLight->SetIntensityUnits(ELightUnits::Candelas);
	HostileLight->SetLightColor(FLinearColor(1.0f, 0.12f, 0.04f, 1.0f));
	HostileLight->SetIntensity(18.0f);
	HostileLight->SetAttenuationRadius(260.0f);
	HostileLight->SetVolumetricScatteringIntensity(0.25f);
	HostileLight->SetCastShadows(false);

	SearchLight = CreateDefaultSubobject<USpotLightComponent>(TEXT("SearchLight"));
	SearchLight->SetupAttachment(RootComponent);
	SearchLight->SetRelativeLocation(FVector(28.0f, 0.0f, -20.0f));
	SearchLight->SetRelativeRotation(FRotator(-30.0f, 0.0f, 0.0f));
	SearchLight->SetIntensityUnits(ELightUnits::Candelas);
	SearchLight->SetLightColor(FLinearColor(0.82f, 0.93f, 1.0f, 1.0f));
	SearchLight->SetIntensity(4500.0f);
	SearchLight->SetAttenuationRadius(5200.0f);
	SearchLight->SetInnerConeAngle(8.0f);
	SearchLight->SetOuterConeAngle(19.0f);
	SearchLight->SetSourceRadius(12.0f);
	SearchLight->SetCastShadows(true);
	SearchLight->SetVolumetricScatteringIntensity(5.0f);

	LaserBeamMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LaserBeamMesh"));
	LaserBeamMesh->SetupAttachment(RootComponent);
	LaserBeamMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LaserBeamMesh->SetCastShadow(false);
	LaserBeamMesh->SetVisibility(false);

	PatrolAudioComp = CreateDefaultSubobject<UAudioComponent>(TEXT("PatrolAudioComp"));
	PatrolAudioComp->SetupAttachment(RootComponent);
	PatrolAudioComp->bAutoActivate = false;
	PatrolAudioComp->bAllowSpatialization = true;
}

void ARecycleEnemyDrone::BeginPlay()
{
	Super::BeginPlay();
	CurrentHP = MaxHP;
	HomeLocation = GetActorLocation();
	PatrolPhase = EnemyIndex * 1.37f;

	if (UERAssetCatalog* Catalog = UERAssetCatalog::Get(this))
	{
		if (USkeletalMesh* DroneMesh = Catalog->LoadAsset<USkeletalMesh>(
			TEXT("/Game/AdvancedCompanionDroneSystem/Mesh/Drone/Legacy/SKM_LegacyDrone.SKM_LegacyDrone")))
		{
			GetMesh()->SetSkeletalMesh(DroneMesh);
		}
		if (UAnimationAsset* Idle = Catalog->LoadAsset<UAnimationAsset>(
			TEXT("/Game/AdvancedCompanionDroneSystem/Mesh/Drone/Legacy/Animation/AnimationSequence/AS_DroneIdle.AS_DroneIdle")))
		{
			GetMesh()->SetAnimationMode(EAnimationMode::AnimationSingleNode);
			GetMesh()->SetAnimation(Idle);
			GetMesh()->Play(true);
		}
		if (UMaterialInterface* EmitMat = Catalog->LoadAsset<UMaterialInterface>(
			TEXT("/Game/WFCKit/Materials/M_WFC_Emissive.M_WFC_Emissive")))
		{
			LaserBeamMID = UMaterialInstanceDynamic::Create(EmitMat, this);
			if (LaserBeamMID)
			{
				LaserBeamMID->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(1.0f, 0.08f, 0.04f, 1.0f));
				LaserBeamMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 5.0f);
				LaserBeamMesh->SetMaterial(0, LaserBeamMID);
			}
		}
	}

	if (UStaticMesh* CylShape = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")))
	{
		LaserBeamMesh->SetStaticMesh(CylShape);
	}
	EnsureAudioInitialized();
}

void ARecycleEnemyDrone::EnsureAudioInitialized()
{
	if (bAudioInitialized) { return; }
	URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this);
	if (!Soundscape) { return; }
	if (!Soundscape->IsAudioAvailable())
	{
		bAudioInitialized = true;
		return;
	}
	USoundWave* HumSound = Soundscape->GetEnemyHumSound();
	if (!HumSound) { return; }

	bAudioInitialized = true;
	if (PatrolAudioComp)
	{
		PatrolAudioComp->SetSound(HumSound);
		PatrolAudioComp->AttenuationSettings = Soundscape->GetEnemyHumAttenuation()
			? Soundscape->GetEnemyHumAttenuation()
			: Soundscape->GetMechanicalAttenuation();
		PatrolAudioComp->SetVolumeMultiplier(0.78f);
		PatrolAudioComp->Play();
	}
}

void ARecycleEnemyDrone::InitializeEnemy(int32 InEnemyIndex, ERecycleEnemyRole InRole, bool bStartAlerted)
{
	EnemyIndex = InEnemyIndex;
	Role = InRole;
	HomeLocation = GetActorLocation();
	PatrolPhase = EnemyIndex * 1.37f;

	if (Role == ERecycleEnemyRole::Interceptor)
	{
		MaxHP = 115.0f;
		CurrentHP = MaxHP;
		CruiseSpeed = 460.0f;
		AttackRange = 2000.0f;
		AttackCooldown = 2.00f;
		LockDuration = 1.60f;
		if (USkeletalMeshComponent* MeshComp = GetMesh())
		{
			MeshComp->SetRelativeScale3D(FVector(1.0f));
		}
		if (HostileLight)
		{
			HostileLight->SetLightColor(FLinearColor(1.0f, 0.04f, 0.02f, 1.0f));
			HostileLight->SetIntensity(28.0f);
		}
	}
	else
	{
		MaxHP = 85.0f;
		CurrentHP = MaxHP;
		CruiseSpeed = 370.0f;
		AttackRange = 1850.0f;
		AttackCooldown = 2.40f;
		LockDuration = 1.90f;
	}

	if (bStartAlerted)
	{
		if (APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			AlertToLocation(Player->GetActorLocation());
		}
	}
}

void ARecycleEnemyDrone::AlertToLocation(const FVector& NoiseLocation)
{
	InvestigateLocation = NoiseLocation;
	InvestigateTimer = 14.0f;
	if (EnemyState == ERecycleEnemyState::Patrol)
	{
		EnemyState = ERecycleEnemyState::Investigate;
	}
}

void ARecycleEnemyDrone::SetExtractionAlert(const FVector& DepositLocation)
{
	bExtractionAlert = true;
	ExtractionLocation = DepositLocation;
	InvestigateLocation = DepositLocation;
	InvestigateTimer = 30.0f;
	if (EnemyState == ERecycleEnemyState::Patrol)
	{
		EnemyState = ERecycleEnemyState::Investigate;
	}
}

void ARecycleEnemyDrone::StopCombatOnMissionEnd()
{
	CurrentTarget = nullptr;
	LockTimer = 0.0f;
	EvadeProgress = 0.0f;
	FireBeamTimer = 0.0f;
	EnemyState = ERecycleEnemyState::Patrol;
	bPlayerInSearchlight = false;
	bHadSpottedPlayer = false;
	if (LaserBeamMesh)
	{
		LaserBeamMesh->SetVisibility(false);
	}
	if (PatrolAudioComp && PatrolAudioComp->IsPlaying())
	{
		PatrolAudioComp->Stop();
	}
}

bool ARecycleEnemyDrone::IsPlayerInSearchlightCone(const APawn* Player, float& OutDist) const
{
	OutDist = MAX_FLT;
	if (!Player || !SearchLight) { return false; }

	const FVector TargetPt = Player->GetActorLocation() + FVector(0.0f, 0.0f, 40.0f);
	const FVector BeamOrigin = SearchLight->GetComponentLocation();
	const FVector ToPlayer = TargetPt - BeamOrigin;
	OutDist = ToPlayer.Size();
	if (OutDist > 4800.0f || OutDist <= KINDA_SMALL_NUMBER) { return false; }

	const float CosAngle = FVector::DotProduct(SearchLight->GetForwardVector(), ToPlayer / OutDist);
	const float ConeCos = FMath::Cos(FMath::DegreesToRadians(SearchLight->OuterConeAngle + 3.0f));
	return (CosAngle >= ConeCos) && HasLineOfSightTo(Player);
}

bool ARecycleEnemyDrone::EvaluatePlayerSpotted(const APawn* Player, bool& bOutInSearchlight) const
{
	bOutInSearchlight = false;
	if (!Player || !SearchLight) { return false; }

	float Dist = MAX_FLT;
	bOutInSearchlight = IsPlayerInSearchlightCone(Player, Dist);
	if (Dist > 4900.0f || Dist <= KINDA_SMALL_NUMBER) { return false; }
	if (!HasLineOfSightTo(Player)) { return false; }

	const ARecyclePlayerController* PC = Cast<ARecyclePlayerController>(Player->GetController());
	const bool bFlashlightExposing = PC ? PC->IsFlashlightExposing() : true;
	const bool bCrouched = PC ? PC->IsStealthCrouched() : false;
	const bool bSprinting = (Player->GetVelocity().Size2D() > 620.0f);
	const URecycleUpgradeSubsystem* Upgrades = URecycleUpgradeSubsystem::Get(this);
	const float StealthMult = Upgrades ? Upgrades->GetStealthDetectionMultiplier() : 1.0f;

	// 刚成功甩掉追击并保持非暴露状态脱离光束时，给予短暂脱离宽限避免立刻复锁
	if (PostEscapeGraceTimer > 0.0f && !bFlashlightExposing && !bOutInSearchlight)
	{
		return false;
	}

	float SpotRadius = 1450.0f * StealthMult;
	if (bOutInSearchlight)
	{
		SpotRadius = (!bFlashlightExposing && bCrouched) ? (2100.0f * StealthMult) : 4200.0f;
	}
	else if (bFlashlightExposing)
	{
		SpotRadius = PC ? PC->GetFlashlightSpotRadius() : 3500.0f;
	}
	else if (bCrouched)
	{
		SpotRadius = 800.0f * StealthMult;
	}
	else if (bSprinting)
	{
		SpotRadius = 1950.0f * StealthMult;
	}

	// 暗红档属非暴露状态, 与关灯同等探测半径(不再额外加成)

	if (bExtractionAlert)
	{
		SpotRadius = FMath::Max(SpotRadius, 3200.0f);
	}
	return Dist <= SpotRadius;
}

AActor* ARecycleEnemyDrone::SelectTarget()
{
	UWorld* World = GetWorld();
	if (!World) { return nullptr; }

	const URecycleUpgradeSubsystem* Upgrades = URecycleUpgradeSubsystem::Get(this);
	const float NoiseMult = Upgrades ? Upgrades->GetDroneNoiseDetectMultiplier() : 1.0f;
	const float BaseCargoRadius = (Role == ERecycleEnemyRole::Interceptor) ? 4800.0f : (bExtractionAlert ? 4600.0f : 3600.0f);
	const float CargoDetectRadius = BaseCargoRadius * NoiseMult;

	// 拦截型优先追打正在运货的友方无人机，侦察型结合探照灯/手电/潜行暴露半径判定玩家
	ARecycleDrone* BestDrone = nullptr;
	float BestDroneDistSq = CargoDetectRadius * CargoDetectRadius;
	for (TActorIterator<ARecycleDrone> It(World); It; ++It)
	{
		ARecycleDrone* Drone = *It;
		if (!Drone || !Drone->IsCarryingCargo()) { continue; }
		const float D2 = FVector::DistSquared(Drone->GetActorLocation(), GetActorLocation());
		if (D2 < BestDroneDistSq)
		{
			BestDroneDistSq = D2;
			BestDrone = Drone;
		}
	}

	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	bool bInBeam = false;
	const bool bPlayerSpotted = EvaluatePlayerSpotted(Player, bInBeam);
	bPlayerInSearchlight = bInBeam;

	if (bPlayerSpotted && !bHadSpottedPlayer)
	{
		if (URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this))
		{
			Soundscape->PlaySpottedSting();
		}
	}
	bHadSpottedPlayer = bPlayerSpotted;

	if (Role == ERecycleEnemyRole::Interceptor)
	{
		if (BestDrone) { return BestDrone; }
		if (bPlayerSpotted) { return Player; }
	}
	else
	{
		if (bPlayerSpotted) { return Player; }
		if (BestDrone) { return BestDrone; }
	}
	return nullptr;
}

void ARecycleEnemyDrone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (const ARecycleGameMode* GM = GetWorld() ? Cast<ARecycleGameMode>(GetWorld()->GetAuthGameMode()) : nullptr)
	{
		if (GM->IsMissionFinished())
		{
			StopCombatOnMissionEnd();
			return;
		}
	}
	if (!bAudioInitialized)
	{
		EnsureAudioInitialized();
	}
	if (PatrolAudioComp && PatrolAudioComp->IsPlaying())
	{
		const float TargetPitch = (EnemyState == ERecycleEnemyState::Locking || EnemyState == ERecycleEnemyState::Attacking)
			? 1.22f
			: ((EnemyState == ERecycleEnemyState::Investigate) ? 1.08f : 0.98f);
		PatrolAudioComp->SetPitchMultiplier(TargetPitch);
	}
	Cooldown = FMath::Max(0.0f, Cooldown - DeltaSeconds);
	InvestigateTimer = FMath::Max(0.0f, InvestigateTimer - DeltaSeconds);
	PostEscapeGraceTimer = FMath::Max(0.0f, PostEscapeGraceTimer - DeltaSeconds);
	if (HitSparkTimer > 0.0f)
	{
		HitSparkTimer = FMath::Max(0.0f, HitSparkTimer - DeltaSeconds);
		if (HostileLight)
		{
			if (HitSparkTimer > 0.0f)
			{
				HostileLight->SetLightColor(FLinearColor(1.0f, 0.85f, 0.45f, 1.0f));
				HostileLight->SetIntensity(120.0f);
			}
			else
			{
				HostileLight->SetLightColor(Role == ERecycleEnemyRole::Interceptor
					? FLinearColor(1.0f, 0.04f, 0.02f, 1.0f)
					: FLinearColor(1.0f, 0.12f, 0.04f, 1.0f));
				HostileLight->SetIntensity(Role == ERecycleEnemyRole::Interceptor ? 28.0f : 18.0f);
			}
		}
	}
	if (FireBeamTimer > 0.0f)
	{
		FireBeamTimer = FMath::Max(0.0f, FireBeamTimer - DeltaSeconds);
		if (FireBeamTimer <= 0.0f && EnemyState == ERecycleEnemyState::Attacking)
		{
			EnemyState = CurrentTarget.IsValid() ? ERecycleEnemyState::Investigate : ERecycleEnemyState::Patrol;
			if (LaserBeamMesh) { LaserBeamMesh->SetVisibility(false); }
		}
	}

	RetargetTimer -= DeltaSeconds;
	if (RetargetTimer <= 0.0f && EnemyState != ERecycleEnemyState::Locking)
	{
		RetargetTimer = 0.45f;
		CurrentTarget = SelectTarget();
	}
	UpdateMovementAndCombat(DeltaSeconds);
}

bool ARecycleEnemyDrone::TraceGroundZ(const FVector& XYPos, float& OutGroundZ) const
{
	UWorld* World = GetWorld();
	if (!World) { return false; }
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RecycleEnemyGround), false);
	Params.AddIgnoredActor(this);
	const FVector Start(XYPos.X, XYPos.Y, XYPos.Z + 2200.0f);
	const FVector End(XYPos.X, XYPos.Y, XYPos.Z - 3200.0f);
	if (!World->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params)) { return false; }
	OutGroundZ = Hit.ImpactPoint.Z;
	return true;
}

void ARecycleEnemyDrone::UpdateBeamVisual(const FVector& Start, const FVector& End, float RadiusScale, float EmissiveStrength)
{
	if (!LaserBeamMesh) { return; }
	const FVector Delta = End - Start;
	const float Dist = Delta.Size();
	if (Dist < 4.0f)
	{
		LaserBeamMesh->SetVisibility(false);
		return;
	}
	LaserBeamMesh->SetVisibility(true);
	LaserBeamMesh->SetWorldLocation((Start + End) * 0.5f);
	LaserBeamMesh->SetWorldRotation(FQuat::FindBetweenNormals(FVector::UpVector, Delta / Dist).Rotator());
	LaserBeamMesh->SetWorldScale3D(FVector(RadiusScale, RadiusScale, Dist / 100.0f));
	if (LaserBeamMID)
	{
		LaserBeamMID->SetScalarParameterValue(TEXT("EmissiveStrength"), EmissiveStrength);
	}
}

void ARecycleEnemyDrone::UpdateMovementAndCombat(float DeltaSeconds)
{
	PatrolPhase += DeltaSeconds * 0.65f;
	AActor* Target = CurrentTarget.Get();
	const float DesiredAlt = (Role == ERecycleEnemyRole::Interceptor) ? 310.0f : 380.0f;

	FVector MoveGoal;
	if (Target)
	{
		MoveGoal = Target->GetActorLocation() + FVector(0.0f, 0.0f, 190.0f);
	}
	else if (bExtractionAlert)
	{
		const float OrbitAngle = PatrolPhase * 0.9f + EnemyIndex * 1.6f;
		MoveGoal = ExtractionLocation + FVector(FMath::Cos(OrbitAngle) * 1400.0f, FMath::Sin(OrbitAngle) * 1400.0f, DesiredAlt);
	}
	else if (InvestigateTimer > 0.0f)
	{
		MoveGoal = InvestigateLocation + FVector(0.0f, 0.0f, DesiredAlt);
		if (EnemyState == ERecycleEnemyState::Patrol) { EnemyState = ERecycleEnemyState::Investigate; }
	}
	else
	{
		EnemyState = ERecycleEnemyState::Patrol;
		const float PatrolR = 1350.0f;
		MoveGoal = HomeLocation + FVector(FMath::Cos(PatrolPhase) * PatrolR, FMath::Sin(PatrolPhase * 0.78f) * PatrolR, DesiredAlt);
	}

	float GroundZ = 0.0f;
	if (TraceGroundZ(MoveGoal, GroundZ))
	{
		MoveGoal.Z = FMath::Max(MoveGoal.Z, GroundZ + DesiredAlt * 0.65f);
	}

	const FVector Current = GetActorLocation();
	const FVector ToGoal = MoveGoal - Current;
	const float GoalDist = ToGoal.Size();
	const float SpeedMul = (EnemyState == ERecycleEnemyState::Locking) ? 0.35f : (Target ? 1.08f : 0.85f);
	FVector DesiredVel = FVector::ZeroVector;
	if (GoalDist > 120.0f)
	{
		DesiredVel = (ToGoal / GoalDist) * CruiseSpeed * SpeedMul * FMath::Clamp(GoalDist / 320.0f, 0.25f, 1.0f);
	}
	Velocity = FMath::VInterpTo(Velocity, DesiredVel, DeltaSeconds, 2.8f);
	FVector NewLoc = Current + Velocity * DeltaSeconds;
	if (TraceGroundZ(NewLoc, GroundZ))
	{
		NewLoc.Z = FMath::Max(NewLoc.Z, GroundZ + 180.0f);
	}
	SetActorLocation(NewLoc, true);

	// 机身朝向目标或飞行方向
	if (Target)
	{
		const FVector LookFlat(Target->GetActorLocation().X - NewLoc.X, Target->GetActorLocation().Y - NewLoc.Y, 0.0f);
		if (LookFlat.SizeSquared() > 16.0f)
		{
			SetActorRotation(FMath::RInterpTo(GetActorRotation(), LookFlat.Rotation(), DeltaSeconds, 6.5f));
		}
		if (SearchLight)
		{
			const FVector ToTarget = (Target->GetActorLocation() - SearchLight->GetComponentLocation()).GetSafeNormal();
			// 云台平滑转向，玩家关灯侧向疾跑可甩开光锥
			SearchLight->SetWorldRotation(FMath::RInterpTo(SearchLight->GetComponentRotation(), ToTarget.Rotation(), DeltaSeconds, 1.85f));
		}
	}
	else
	{
		const FVector FlatVel(Velocity.X, Velocity.Y, 0.0f);
		if (FlatVel.SizeSquared() > 16.0f)
		{
			SetActorRotation(FMath::RInterpTo(GetActorRotation(), FlatVel.Rotation(), DeltaSeconds, 4.0f));
		}
		if (SearchLight)
		{
			const float SweepYaw = FMath::Sin(PatrolPhase * 1.4f) * 34.0f;
			const float SweepPitch = -30.0f + FMath::Sin(PatrolPhase * 0.9f) * 8.0f;
			SearchLight->SetRelativeRotation(FRotator(SweepPitch, SweepYaw, 0.0f));
		}
	}

	// 冷白色真实探照灯：巡逻稳定照明，锁定/交火时增亮聚焦
	if (SearchLight)
	{
		const bool bHostile = (EnemyState == ERecycleEnemyState::Locking || EnemyState == ERecycleEnemyState::Attacking);
		SearchLight->SetLightColor(FLinearColor(0.82f, 0.93f, 1.0f, 1.0f));
		SearchLight->SetIntensity(bHostile ? 7500.0f : 4500.0f);
	}

	// 攻击刚开火的瞬间持续绘制火线光束
	if (FireBeamTimer > 0.0f)
	{
		UpdateBeamVisual(GetActorLocation(), LastBeamEnd, 0.09f, 15.0f);
		return;
	}

	if (!Target)
	{
		EvadeProgress = 0.0f;
		if (EnemyState == ERecycleEnemyState::Locking)
		{
			EnemyState = (InvestigateTimer > 0.0f) ? ERecycleEnemyState::Investigate : ERecycleEnemyState::Patrol;
			LockTimer = 0.0f;
			if (LaserBeamMesh) { LaserBeamMesh->SetVisibility(false); }
		}
		return;
	}

	// 若目标是玩家：允许关手电 + 脱离探照灯光柱 / 疾跑拉开距离甩脱锁定
	bool bPlayerEvading = false;
	bool bPlayerInBeamNow = false;
	float DistToPlayer = MAX_FLT;
	bool bFlashlightOn = true;
	if (const APawn* PlayerPawn = Cast<APawn>(Target))
	{
		bPlayerInBeamNow = IsPlayerInSearchlightCone(PlayerPawn, DistToPlayer);
		bPlayerInSearchlight = bPlayerInBeamNow;

		const ARecyclePlayerController* PC = Cast<ARecyclePlayerController>(PlayerPawn->GetController());
		bFlashlightOn = PC ? PC->IsFlashlightExposing() : true;
		const bool bSprinting = (PlayerPawn->GetVelocity().Size2D() > 620.0f);
		const bool bHasPlayerLOS = HasLineOfSightTo(PlayerPawn);

		bPlayerEvading = (!bFlashlightOn && !bPlayerInBeamNow)
			|| (!bFlashlightOn && bSprinting && DistToPlayer > 1450.0f)
			|| !bHasPlayerLOS;

		if (bPlayerEvading)
		{
			LockTimer = FMath::Max(0.0f, LockTimer - DeltaSeconds * 2.0f);
			EvadeProgress += DeltaSeconds * ((!bFlashlightOn && bSprinting) ? 1.60f : 1.05f);
			if (EvadeProgress >= 1.0f)
			{
				CurrentTarget = nullptr;
				EnemyState = ERecycleEnemyState::Investigate;
				LockTimer = 0.0f;
				EvadeProgress = 0.0f;
				bHadSpottedPlayer = false;
				bPlayerInSearchlight = false;
				Cooldown = 2.2f;
				PostEscapeGraceTimer = 3.5f;
				InvestigateLocation = LastKnownPlayerLoc;
				InvestigateTimer = 4.5f;
				if (LaserBeamMesh) { LaserBeamMesh->SetVisibility(false); }
				return;
			}
		}
		else
		{
			EvadeProgress = FMath::Max(0.0f, EvadeProgress - DeltaSeconds * 0.6f);
			LastKnownPlayerLoc = PlayerPawn->GetActorLocation();
		}
	}

	const float DistSq = FVector::DistSquared(Target->GetActorLocation(), GetActorLocation());
	const float MaxEngageRange = (EnemyState == ERecycleEnemyState::Locking) ? (AttackRange * 1.25f) : AttackRange;
	const bool bHasLOS = (DistSq <= MaxEngageRange * MaxEngageRange) && HasLineOfSightTo(Target);

	if (!bHasLOS || bPlayerEvading)
	{
		if (EnemyState == ERecycleEnemyState::Locking)
		{
			if (LockTimer > 0.01f)
			{
				const FVector AimEnd = Target->GetActorLocation() + FVector(0.0f, 0.0f, 45.0f);
				const float LockProgress = GetLockProgress();
				UpdateBeamVisual(GetActorLocation(), AimEnd, 0.015f + 0.012f * LockProgress, 2.0f + 4.0f * LockProgress);
			}
			else
			{
				EnemyState = ERecycleEnemyState::Investigate;
				if (LaserBeamMesh) { LaserBeamMesh->SetVisibility(false); }
			}
		}
		return;
	}

	if (EnemyState != ERecycleEnemyState::Locking)
	{
		if (Cooldown > 0.0f) { return; }
		EnemyState = ERecycleEnemyState::Locking;
		LockTimer = 0.0f;
		if (URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this))
		{
			Soundscape->PlayEnemyLock(GetActorLocation());
		}
	}

	// 锁定蓄力预警 (1.6-1.9s 细激光瞄准线；仅在开手电、光柱内或极近距离持续累加)
	if (!Target->IsA<APawn>() || bFlashlightOn || bPlayerInBeamNow || DistToPlayer <= 1350.0f)
	{
		LockTimer += DeltaSeconds;
	}
	const FVector AimEnd = Target->GetActorLocation() + FVector(0.0f, 0.0f, 45.0f);
	const float LockProgress = GetLockProgress();
	UpdateBeamVisual(GetActorLocation(), AimEnd, 0.018f + 0.015f * LockProgress, 2.5f + 5.5f * LockProgress);

	if (LockTimer < LockDuration) { return; }

	// 开火打击
	EnemyState = ERecycleEnemyState::Attacking;
	LockTimer = 0.0f;
	Cooldown = AttackCooldown;
	FireBeamTimer = 0.18f;
	LastBeamEnd = AimEnd;
	UpdateBeamVisual(GetActorLocation(), LastBeamEnd, 0.095f, 16.0f);

	if (URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this))
	{
		Soundscape->PlayEnemyFire(GetActorLocation());
	}

	if (ARecycleDrone* FriendlyDrone = Cast<ARecycleDrone>(Target))
	{
		FriendlyDrone->DamageDrone(24.0f, (AimEnd - GetActorLocation()).GetSafeNormal());
	}
	else if (APawn* PlayerPawn = Cast<APawn>(Target))
	{
		const URecycleUpgradeSubsystem* Upgrades = URecycleUpgradeSubsystem::Get(this);
		const float ArmorDR = Upgrades ? Upgrades->GetArmorDamageReduction() : 0.0f;
		const float FinalDamage = 26.0f * FMath::Clamp(1.0f - ArmorDR, 0.1f, 1.0f);
		UGameplayStatics::ApplyDamage(PlayerPawn, FinalDamage, nullptr, this, UDamageType::StaticClass());
	}
}

bool ARecycleEnemyDrone::HasLineOfSightTo(const AActor* Target) const
{
	if (!Target || !GetWorld()) { return false; }
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RecycleEnemyLOS), false);
	Params.AddIgnoredActor(this);
	Params.AddIgnoredActor(Target);
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit,
		GetActorLocation(), Target->GetActorLocation() + FVector(0.0f, 0.0f, 40.0f), ECC_WorldStatic, Params);
	return !bHit;
}

float ARecycleEnemyDrone::TakeDamage(float Damage, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	const float Applied = Super::TakeDamage(Damage, DamageEvent, EventInstigator, DamageCauser);
	if (Applied <= 0.0f || CurrentHP <= 0.0f) { return Applied; }

	CurrentHP -= Applied;
	HitSparkTimer = 0.10f;

	// 受击击退硬直 + 打断敌机激光锁定蓄力
	FVector PushDir = FVector::ZeroVector;
	if (DamageCauser)
	{
		PushDir = (GetActorLocation() - DamageCauser->GetActorLocation()).GetSafeNormal();
	}
	else if (APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		PushDir = (GetActorLocation() - Player->GetActorLocation()).GetSafeNormal();
	}
	Velocity += PushDir * 280.0f + FVector(0.0f, 0.0f, 55.0f);

	if (EnemyState == ERecycleEnemyState::Locking)
	{
		LockTimer = FMath::Max(0.0f, LockTimer - 0.28f);
	}

	const FVector AttackerLoc = DamageCauser
		? DamageCauser->GetActorLocation()
		: (UGameplayStatics::GetPlayerPawn(this, 0) ? UGameplayStatics::GetPlayerPawn(this, 0)->GetActorLocation() : GetActorLocation());
	AlertToLocation(AttackerLoc);

	ARecycleGameMode* GM = GetWorld() ? Cast<ARecycleGameMode>(GetWorld()->GetAuthGameMode()) : nullptr;
	if (GM)
	{
		GM->NotifyEnemyHit(CurrentHP <= 0.0f);
		for (ARecycleEnemyDrone* Peer : GM->GetEnemyDrones())
		{
			if (IsValid(Peer) && Peer != this && FVector::DistSquared(Peer->GetActorLocation(), GetActorLocation()) <= 4000.0f * 4000.0f)
			{
				Peer->AlertToLocation(AttackerLoc);
			}
		}
	}

	if (CurrentHP <= 0.0f)
	{
		Die(DamageCauser);
	}
	return Applied;
}

void ARecycleEnemyDrone::Die(AActor* DamageCauser)
{
	if (URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this))
	{
		Soundscape->PlayEnemyExplode(GetActorLocation());
	}
	if (ARecycleGameMode* GM = GetWorld() ? Cast<ARecycleGameMode>(GetWorld()->GetAuthGameMode()) : nullptr)
	{
		GM->NotifyEnemyDroneDestroyed(this, EnemyIndex);
	}
	Destroy();
}
