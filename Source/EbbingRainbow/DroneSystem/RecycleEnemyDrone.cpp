// Copyright Epic Games, Inc. All Rights Reserved.

#include "DroneSystem/RecycleEnemyDrone.h"

#include "Core/ERAssetCatalog.h"
#include "DroneSystem/RecycleDrone.h"
#include "DroneSystem/RecycleGameMode.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"

ARecycleEnemyDrone::ARecycleEnemyDrone()
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(46.0f, 58.0f);
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	GetCapsuleComponent()->SetCollisionResponseToAllChannels(ECR_Block);

	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		MeshComp->SetRelativeLocation(FVector(0.0f, 0.0f, -58.0f));
		MeshComp->SetRelativeScale3D(FVector(0.8f));
	}

	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->DefaultLandMovementMode = MOVE_Flying;
		Move->GravityScale = 0.0f;
	}

	HostileLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("HostileLight"));
	HostileLight->SetupAttachment(RootComponent);
	HostileLight->SetRelativeLocation(FVector(0.0f, 0.0f, 35.0f));
	HostileLight->SetLightColor(FLinearColor(1.0f, 0.06f, 0.015f, 1.0f));
	HostileLight->SetIntensity(1200.0f);
	HostileLight->SetAttenuationRadius(520.0f);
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
	}
}

void ARecycleEnemyDrone::InitializeEnemy(int32 InEnemyIndex)
{
	EnemyIndex = InEnemyIndex;
	HomeLocation = GetActorLocation();
	PatrolPhase = EnemyIndex * 1.37f;
}

AActor* ARecycleEnemyDrone::SelectTarget()
{
	UWorld* World = GetWorld();
	if (!World) { return nullptr; }

	// 优先抢/打正在送货的回收无人机 —— 敌人目标读得懂, 也会自然制造"护货"理由。
	ARecycleDrone* BestDrone = nullptr;
	float BestDistSq = 3400.0f * 3400.0f;
	for (TActorIterator<ARecycleDrone> It(World); It; ++It)
	{
		ARecycleDrone* Drone = *It;
		if (!Drone || !Drone->IsCarryingCargo()) { continue; }
		const float D2 = FVector::DistSquared(Drone->GetActorLocation(), GetActorLocation());
		if (D2 < BestDistSq)
		{
			BestDistSq = D2;
			BestDrone = Drone;
		}
	}
	if (BestDrone) { return BestDrone; }

	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (Player && FVector::DistSquared(Player->GetActorLocation(), GetActorLocation()) < 3000.0f * 3000.0f)
	{
		return Player;
	}
	return nullptr;
}

void ARecycleEnemyDrone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Cooldown = FMath::Max(0.0f, Cooldown - DeltaSeconds);
	RetargetTimer -= DeltaSeconds;
	if (RetargetTimer <= 0.0f)
	{
		RetargetTimer = 0.45f;
		CurrentTarget = SelectTarget();
	}
	MoveAndAttack(DeltaSeconds);
}

bool ARecycleEnemyDrone::TraceGroundZ(const FVector& XYPos, float& OutGroundZ) const
{
	UWorld* World = GetWorld();
	if (!World) { return false; }
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RecycleEnemyGround), false);
	Params.AddIgnoredActor(this);
	const FVector Start(XYPos.X, XYPos.Y, XYPos.Z + 1500.0f);
	const FVector End(XYPos.X, XYPos.Y, XYPos.Z - 2200.0f);
	if (!World->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params)) { return false; }
	OutGroundZ = Hit.ImpactPoint.Z;
	return true;
}

void ARecycleEnemyDrone::MoveAndAttack(float DeltaSeconds)
{
	PatrolPhase += DeltaSeconds * 0.55f;
	FVector TargetPos;
	AActor* Target = CurrentTarget.Get();
	if (Target)
	{
		TargetPos = Target->GetActorLocation() + FVector(0.0f, 0.0f, 120.0f);
	}
	else
	{
		TargetPos = HomeLocation + FVector(FMath::Cos(PatrolPhase) * 950.0f, FMath::Sin(PatrolPhase * 0.83f) * 950.0f, 230.0f);
	}

	float GroundZ = 0.0f;
	if (TraceGroundZ(TargetPos, GroundZ))
	{
		TargetPos.Z = FMath::Max(TargetPos.Z, GroundZ + 150.0f);
	}

	const FVector Current = GetActorLocation();
	const FVector ToTarget = TargetPos - Current;
	FVector DesiredVel = FVector::ZeroVector;
	if (!ToTarget.IsNearlyZero(8.0f))
	{
		DesiredVel = ToTarget.GetSafeNormal() * CruiseSpeed * FMath::Clamp(ToTarget.Size() / 240.0f, 0.2f, 1.0f);
	}
	Velocity = FMath::VInterpTo(Velocity, DesiredVel, DeltaSeconds, 2.8f);
	FVector NewLoc = Current + Velocity * DeltaSeconds;
	if (TraceGroundZ(NewLoc, GroundZ))
	{
		NewLoc.Z = FMath::Max(NewLoc.Z, GroundZ + 145.0f);
	}
	SetActorLocation(NewLoc, true);

	const FVector FlatVel(Velocity.X, Velocity.Y, 0.0f);
	if (FlatVel.SizeSquared() > 16.0f)
	{
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), FlatVel.Rotation(), DeltaSeconds, 4.0f));
	}

	if (!Target || Cooldown > 0.0f) { return; }
	const float DistSq = FVector::DistSquared(Target->GetActorLocation(), GetActorLocation());
	if (DistSq > AttackRange * AttackRange || !HasLineOfSightTo(Target)) { return; }

	Cooldown = AttackCooldown;
	const FVector Start = GetActorLocation();
	const FVector End = Target->GetActorLocation() + FVector(0.0f, 0.0f, 55.0f);
	DrawDebugLine(GetWorld(), Start, End, FColor::Red, false, 0.16f, 0, 3.0f);

	if (ARecycleDrone* FriendlyDrone = Cast<ARecycleDrone>(Target))
	{
		FriendlyDrone->DamageDrone(20.0f, (End - Start).GetSafeNormal());
	}
	else if (APawn* PlayerPawn = Cast<APawn>(Target))
	{
		UGameplayStatics::ApplyDamage(PlayerPawn, 8.0f, nullptr, this, UDamageType::StaticClass());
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
		GetActorLocation(), Target->GetActorLocation(), ECC_WorldStatic, Params);
	return !bHit;
}

float ARecycleEnemyDrone::TakeDamage(float Damage, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	const float Applied = Super::TakeDamage(Damage, DamageEvent, EventInstigator, DamageCauser);
	CurrentHP -= Applied;
	if (CurrentHP <= 0.0f)
	{
		Die(DamageCauser);
	}
	return Applied;
}

void ARecycleEnemyDrone::Die(AActor* DamageCauser)
{
	if (ARecycleGameMode* GM = GetWorld() ? Cast<ARecycleGameMode>(GetWorld()->GetAuthGameMode()) : nullptr)
	{
		GM->NotifyEnemyDroneDestroyed(this, EnemyIndex);
	}
	Destroy();
}
