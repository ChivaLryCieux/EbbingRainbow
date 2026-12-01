// Copyright Epic Games, Inc. All Rights Reserved.

#include "DroneSystem/RecycleDrone.h"

#include "Core/ERAssetCatalog.h"
#include "Core/ERLog.h"
#include "DroneSystem/RecycleJunkActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"

ARecycleDrone::ARecycleDrone()
{
	PrimaryActorTick.bCanEverTick = true;

	CollisionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionSphere"));
	RootComponent = CollisionSphere;
	CollisionSphere->InitSphereRadius(36.0f);
	CollisionSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	CollisionSphere->SetCollisionObjectType(ECC_WorldDynamic);
	CollisionSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	CollisionSphere->SetCollisionResponseToChannel(ECC_Visibility, ECR_Overlap);

	DroneMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("DroneMesh"));
	DroneMesh->SetupAttachment(CollisionSphere);
	DroneMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DroneMesh->SetRelativeScale3D(FVector(1.05f));
	DroneLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("DroneLight"));
	DroneLight->SetupAttachment(RootComponent);
	DroneLight->SetRelativeLocation(FVector(0.0f, 0.0f, 30.0f));
	DroneLight->SetLightColor(FLinearColor(0.25f, 0.85f, 1.0f, 1.0f));
	DroneLight->SetIntensity(650.0f);
	DroneLight->SetAttenuationRadius(360.0f);
}

void ARecycleDrone::BeginPlay()
{
	Super::BeginPlay();

	if (UERAssetCatalog* Catalog = UERAssetCatalog::Get(this))
	{
		if (USkeletalMesh* Mesh = Catalog->LoadAsset<USkeletalMesh>(
			TEXT("/Game/AdvancedCompanionDroneSystem/Mesh/Drone/Aeris/SKM_AerisDrone.SKM_AerisDrone")))
		{
			DroneMesh->SetSkeletalMesh(Mesh);
		}
		if (UAnimationAsset* Idle = Catalog->LoadAsset<UAnimationAsset>(
			TEXT("/Game/AdvancedCompanionDroneSystem/Mesh/Drone/Aeris/Animation/AnimationSequence/AS_Aeris_Idle.AS_Aeris_Idle")))
		{
			DroneMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
			DroneMesh->SetAnimation(Idle);
			DroneMesh->Play(true);
		}
	}

	HoverPhase = FMath::FRandRange(0.0f, 2.0f * PI);
}

FVector ARecycleDrone::ComputeSlotOffset(int32 Slot) const
{
	switch (Slot % 4)
	{
	case 0: return FVector( 240.0f, -190.0f, 210.0f);
	case 1: return FVector( 240.0f,  190.0f, 230.0f);
	case 2: return FVector(-120.0f,    0.0f, 270.0f);
	default: return FVector( 180.0f,    0.0f, 290.0f);
	}
}

FVector ARecycleDrone::ComputeFollowTarget() const
{
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player) { return GetActorLocation(); }

	const FRotator YawOnly(0.0f, Player->GetActorRotation().Yaw, 0.0f);
	const FVector Local = ComputeSlotOffset(FollowSlot);
	const FVector Offset = YawOnly.RotateVector(Local);
	return Player->GetActorLocation() + Offset;
}

bool ARecycleDrone::IsAvailableForPickupCommand() const
{
	return State == ERecycleDroneState::FollowPlayer && !CargoJunk.IsValid();
}

bool ARecycleDrone::AssignPickup(ARecycleJunkActor* Junk, const FVector& InDepositCenter)
{
	if (!Junk || !Junk->IsAvailableForPickup() || !IsAvailableForPickupCommand()) { return false; }
	TargetJunk = Junk;
	DepositCenter = InDepositCenter;
	State = ERecycleDroneState::MovingToJunk;
	return true;
}

void ARecycleDrone::DamageDrone(float Damage, const FVector& HitDirection)
{
	if (DamageCooldown > 0.0f) { return; }
	DamageCooldown = 1.0f;
	StunTimer = FMath::Max(StunTimer, 1.35f);
	Velocity += HitDirection.GetSafeNormal() * 220.0f + FVector(0.0f, 0.0f, 90.0f);
	ForceDropCargo();
	State = ERecycleDroneState::Stunned;
}

FString ARecycleDrone::GetStateLabel() const
{
	switch (State)
	{
	case ERecycleDroneState::FollowPlayer: return TEXT("待命中");
	case ERecycleDroneState::MovingToJunk:
	case ERecycleDroneState::Delivering:   return TEXT("运输中");
	case ERecycleDroneState::Stunned:      return TEXT("失控");
	default: return TEXT("未知");
	}
}

ARecycleJunkActor* ARecycleDrone::GetTaskJunk() const
{
	if (State == ERecycleDroneState::Delivering) { return CargoJunk.Get(); }
	if (State == ERecycleDroneState::MovingToJunk) { return TargetJunk.Get(); }
	return nullptr;
}

void ARecycleDrone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	DamageCooldown = FMath::Max(0.0f, DamageCooldown - DeltaSeconds);
	UpdateState(DeltaSeconds);

	HoverPhase += DeltaSeconds * 2.4f;
	DroneMesh->SetRelativeLocation(FVector(0.0f, 0.0f, FMath::Sin(HoverPhase) * 7.0f));
}

void ARecycleDrone::UpdateState(float DeltaSeconds)
{
	if (State == ERecycleDroneState::Stunned)
	{
		StunTimer -= DeltaSeconds;
		MoveTowards(GetActorLocation() + FVector(0.0f, 0.0f, 60.0f), DeltaSeconds, 180.0f);
		if (StunTimer <= 0.0f)
		{
			State = ERecycleDroneState::FollowPlayer;
		}
		return;
	}

	if (State == ERecycleDroneState::MovingToJunk)
	{
		ARecycleJunkActor* Junk = TargetJunk.Get();
		if (!Junk || !Junk->IsAvailableForPickup())
		{
			TargetJunk = nullptr;
			State = ERecycleDroneState::FollowPlayer;
			return;
		}

		const FVector Target = Junk->GetActorLocation() + FVector(0.0f, 0.0f, 105.0f);
		MoveTowards(Target, DeltaSeconds, CruiseSpeed);
		if (FVector::DistSquared(GetActorLocation(), Target) < 70.0f * 70.0f && Junk->IsAvailableForPickup())
		{
			AttachCargo(Junk);
		}
		return;
	}

	if (State == ERecycleDroneState::Delivering)
	{
		if (!CargoJunk.IsValid())
		{
			State = ERecycleDroneState::FollowPlayer;
			return;
		}
		const FVector Offset = ComputeSlotOffset(FollowSlot) * 0.18f;
		const FVector Target = DepositCenter + FVector(Offset.X, Offset.Y, 190.0f);
		MoveTowards(Target, DeltaSeconds, CargoSpeed);
		if (FVector::DistSquared2D(GetActorLocation(), DepositCenter) < 130.0f * 130.0f)
		{
			DropCargoAtDeposit();
		}
		return;
	}

	MoveTowards(ComputeFollowTarget(), DeltaSeconds, CruiseSpeed);
}

void ARecycleDrone::MoveTowards(const FVector& TargetPos, float DeltaSeconds, float MaxSpeed)
{
	const FVector Current = GetActorLocation();
	FVector Target = TargetPos;

	float GroundZ = 0.0f;
	if (TraceGround(Target, GroundZ))
	{
		Target.Z = FMath::Max(Target.Z, GroundZ + MinGroundClearance);
	}

	const FVector ToTarget = Target - Current;
	const float Dist = ToTarget.Size();
	FVector DesiredVel = FVector::ZeroVector;
	if (Dist > 4.0f)
	{
		const float SpeedScale = FMath::Clamp(Dist / 160.0f, 0.18f, 1.0f);
		DesiredVel = ToTarget.GetSafeNormal() * MaxSpeed * SpeedScale;
	}

	Velocity = FMath::VInterpTo(Velocity, DesiredVel, DeltaSeconds, 3.2f);
	FVector NewLoc = Current + Velocity * DeltaSeconds;
	if (TraceGround(NewLoc, GroundZ))
	{
		NewLoc.Z = FMath::Max(NewLoc.Z, GroundZ + MinGroundClearance);
	}
	SetActorLocation(NewLoc, true);

	const FVector FlatVel(Velocity.X, Velocity.Y, 0.0f);
	if (FlatVel.SizeSquared() > 25.0f)
	{
		const FRotator DesiredRot = FlatVel.Rotation();
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), DesiredRot, DeltaSeconds, 5.0f));
	}
}

void ARecycleDrone::AttachCargo(ARecycleJunkActor* Junk)
{
	if (!Junk) { return; }
	TargetJunk = nullptr;
	CargoJunk = Junk;
	Junk->BeginCarry(this);
	Junk->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
	Junk->SetActorRelativeLocation(FVector(0.0f, 0.0f, -95.0f));
	State = ERecycleDroneState::Delivering;
	UE_LOG(LogERRecycle, Log, TEXT("[Recycle] drone %d picked %s"), FollowSlot + 1, *Junk->GetDisplayName());
}

void ARecycleDrone::DropCargoAtDeposit()
{
	ARecycleJunkActor* Junk = CargoJunk.Get();
	if (!Junk)
	{
		State = ERecycleDroneState::FollowPlayer;
		return;
	}

	const float Angle = (FollowSlot + 1) * 2.1f;
	const float Radius = 130.0f + 45.0f * FollowSlot;
	FVector DropXY = DepositCenter + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.0f);
	float GroundZ = DepositCenter.Z;
	if (TraceGround(DropXY, GroundZ)) { DropXY.Z = GroundZ; }
	else { DropXY.Z = DepositCenter.Z; }

	CargoJunk = nullptr;
	Junk->DropAt(DropXY);
	State = ERecycleDroneState::FollowPlayer;
	UE_LOG(LogERRecycle, Log, TEXT("[Recycle] drone %d delivered %s"), FollowSlot + 1, *Junk->GetDisplayName());
}

void ARecycleDrone::ForceDropCargo()
{
	if (ARecycleJunkActor* Junk = CargoJunk.Get())
	{
		CargoJunk = nullptr;
		FVector Drop = GetActorLocation();
		float GroundZ = 0.0f;
		if (TraceGround(Drop, GroundZ)) { Drop.Z = GroundZ; }
		Junk->DropAt(Drop);
	}
	TargetJunk = nullptr;
}

bool ARecycleDrone::TraceGround(const FVector& XYPos, float& OutGroundZ) const
{
	UWorld* World = GetWorld();
	if (!World) { return false; }
	const FVector Start(XYPos.X, XYPos.Y, XYPos.Z + 1800.0f);
	const FVector End(XYPos.X, XYPos.Y, XYPos.Z - 2500.0f);
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RecycleDroneGround), false);
	Params.AddIgnoredActor(this);
	if (!World->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params)) { return false; }
	OutGroundZ = Hit.ImpactPoint.Z;
	return true;
}
