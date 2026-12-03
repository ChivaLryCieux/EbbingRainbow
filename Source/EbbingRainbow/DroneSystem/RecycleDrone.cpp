// Copyright Epic Games, Inc. All Rights Reserved.

#include "DroneSystem/RecycleDrone.h"

#include "Core/ERAssetCatalog.h"
#include "Core/ERLog.h"
#include "DroneSystem/RecycleDepositZone.h"
#include "DroneSystem/RecycleGameMode.h"
#include "DroneSystem/RecycleJunkActor.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "PhysicsEngine/PhysicsHandleComponent.h"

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

	PhysicsHandle = CreateDefaultSubobject<UPhysicsHandleComponent>(TEXT("CargoPhysicsHandle"));
	PhysicsHandle->LinearStiffness = HandleLinearStiffness;
	PhysicsHandle->LinearDamping = HandleLinearDamping;
	PhysicsHandle->AngularStiffness = HandleAngularStiffness;
	PhysicsHandle->AngularDamping = HandleAngularDamping;
	PhysicsHandle->InterpolationSpeed = 18.0f;

	CableMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CableMesh"));
	CableMesh->SetupAttachment(CollisionSphere);
	CableMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CableMesh->SetVisibility(false);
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

	if (!CableMesh->GetStaticMesh())
	{
		CableMesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	}
	if (UMaterialInterface* CableMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/DefaultMaterial.DefaultMaterial")))
	{
		CableMesh->SetMaterial(0, CableMaterial);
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
	const FVector Offset = YawOnly.RotateVector(ComputeSlotOffset(FollowSlot));
	return Player->GetActorLocation() + Offset;
}

FVector ARecycleDrone::ComputeHookLocation() const
{
	return GetActorLocation() - FVector(0.0f, 0.0f, HookOffset);
}

FVector ARecycleDrone::ComputeJunkApproachPoint(const ARecycleJunkActor& Junk) const
{
	const FVector JunkPos = Junk.GetActorLocation();
	float GroundZ = JunkPos.Z - Junk.GetBodyHalfHeight();
	TraceGround(JunkPos, GroundZ);
	return FVector(JunkPos.X, JunkPos.Y, FMath::Max(JunkPos.Z, GroundZ) + TransportCruiseAltitude);
}

FVector ARecycleDrone::ComputeDepositDropPoint() const
{
	const float Angle = (FollowSlot + 1) * 2.1f;
	const float Radius = 90.0f + 20.0f * FollowSlot;
	FVector DropXY = DepositCenter + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.0f);
	float GroundZ = DepositCenter.Z;
	if (TraceGround(DropXY, GroundZ)) { DropXY.Z = GroundZ; }
	else { DropXY.Z = DepositCenter.Z; }
	return DropXY;
}

FVector ARecycleDrone::ComputeDepositApproachPoint() const
{
	return DepositDropPoint + FVector(0.0f, 0.0f, TransportCruiseAltitude);
}

FVector ARecycleDrone::ComputeDroneTargetForCargoCenter(const FVector& CargoCenter) const
{
	return CargoCenter + FVector(0.0f, 0.0f, CableLength);
}

bool ARecycleDrone::IsAvailableForPickupCommand() const
{
	return State == ERecycleDroneState::FollowPlayer && !CargoJunk.IsValid();
}

bool ARecycleDrone::IsTransporting() const
{
	return State == ERecycleDroneState::MovingToJunk
		|| State == ERecycleDroneState::DescendingToJunk
		|| State == ERecycleDroneState::LiftingCargo
		|| State == ERecycleDroneState::Delivering
		|| State == ERecycleDroneState::DescendingToDeposit
		|| State == ERecycleDroneState::ReleasingCargo;
}

bool ARecycleDrone::AssignPickup(ARecycleJunkActor* Junk, const FVector& InDepositCenter)
{
	if (!Junk || !Junk->IsAvailableForPickup() || !IsAvailableForPickupCommand()) { return false; }
	TargetJunk = Junk;
	DepositCenter = InDepositCenter;
	EnterState(ERecycleDroneState::MovingToJunk);
	return true;
}

void ARecycleDrone::DamageDrone(float Damage, const FVector& HitDirection)
{
	if (DamageCooldown > 0.0f) { return; }
	DamageCooldown = 1.0f;
	StunTimer = FMath::Max(StunTimer, 1.35f);
	Velocity += HitDirection.GetSafeNormal() * 220.0f + FVector(0.0f, 0.0f, 90.0f);
	ForceDropCargo();
	EnterState(ERecycleDroneState::Stunned);
}

FString ARecycleDrone::GetStateLabel() const
{
	switch (State)
	{
	case ERecycleDroneState::FollowPlayer:        return TEXT("待命中");
	case ERecycleDroneState::MovingToJunk:        return TEXT("接近物资");
	case ERecycleDroneState::DescendingToJunk:    return TEXT("下放吊钩");
	case ERecycleDroneState::LiftingCargo:        return TEXT("起吊中");
	case ERecycleDroneState::Delivering:          return TEXT("高空运输");
	case ERecycleDroneState::DescendingToDeposit: return TEXT("垂直卸货");
	case ERecycleDroneState::ReleasingCargo:      return TEXT("释放货物");
	case ERecycleDroneState::Stunned:             return TEXT("失控");
	default:                                      return TEXT("未知");
	}
}

ARecycleJunkActor* ARecycleDrone::GetTaskJunk() const
{
	if (State == ERecycleDroneState::MovingToJunk || State == ERecycleDroneState::DescendingToJunk)
	{
		return TargetJunk.Get();
	}
	if (State == ERecycleDroneState::LiftingCargo || State == ERecycleDroneState::Delivering
		|| State == ERecycleDroneState::DescendingToDeposit)
	{
		return CargoJunk.Get();
	}
	return nullptr;
}

float ARecycleDrone::GetCargoSpeed() const
{
	if (ARecycleJunkActor* Junk = CargoJunk.Get())
	{
		if (UBoxComponent* Body = Junk->GetPhysicsBody())
		{
			return Body->GetPhysicsLinearVelocity().Size();
		}
	}
	return 0.0f;
}

void ARecycleDrone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	DamageCooldown = FMath::Max(0.0f, DamageCooldown - DeltaSeconds);
	UpdateState(DeltaSeconds);

	HoverPhase += DeltaSeconds * 2.4f;
	DroneMesh->SetRelativeLocation(FVector(0.0f, 0.0f, FMath::Sin(HoverPhase) * 7.0f));

	const FVector Acceleration = (Velocity - LastVelocity) / FMath::Max(0.001f, DeltaSeconds);
	LastVelocity = Velocity;
	const FVector LocalAcceleration = GetActorTransform().InverseTransformVector(Acceleration);
	const float VisualPitch = FMath::Clamp(LocalAcceleration.X * 0.012f, -12.0f, 12.0f);
	const float VisualRoll = FMath::Clamp(-LocalAcceleration.Y * 0.014f, -16.0f, 16.0f);
	DroneMesh->SetRelativeRotation(FRotator(VisualPitch, 0.0f, VisualRoll));

	if (CargoJunk.IsValid())
	{
		UpdateCargoHandle();
		UpdateCable();
		UpdateSwingTelemetry(DeltaSeconds);
	}
}

void ARecycleDrone::UpdateState(float DeltaSeconds)
{
	StateLogTimer += DeltaSeconds;
	if (State == ERecycleDroneState::Stunned)
	{
		StunTimer -= DeltaSeconds;
		MoveVertically(GetActorLocation() + FVector(0.0f, 0.0f, 60.0f), DeltaSeconds, 180.0f);
		if (StunTimer <= 0.0f) { EnterState(ERecycleDroneState::FollowPlayer); }
		return;
	}

	if (State == ERecycleDroneState::MovingToJunk)
	{
		ARecycleJunkActor* Junk = TargetJunk.Get();
		if (!Junk || !Junk->IsAvailableForPickup())
		{
			TargetJunk = nullptr;
			EnterState(ERecycleDroneState::FollowPlayer);
			return;
		}

		const FVector Approach = ComputeJunkApproachPoint(*Junk);
		MoveTowards(Approach, DeltaSeconds, CruiseSpeed, TransportCruiseAltitude);
		if (FVector::DistSquared2D(GetActorLocation(), Approach) <= ApproachArrivalRadius * ApproachArrivalRadius
			&& FMath::Abs(GetActorLocation().Z - Approach.Z) <= 140.0f)
		{
			EnterState(ERecycleDroneState::DescendingToJunk);
		}
		return;
	}

	if (State == ERecycleDroneState::DescendingToJunk)
	{
		ARecycleJunkActor* Junk = TargetJunk.Get();
		if (!Junk || !Junk->IsAvailableForPickup())
		{
			TargetJunk = nullptr;
			EnterState(ERecycleDroneState::FollowPlayer);
			return;
		}

		const FVector Target = ComputeDroneTargetForCargoCenter(Junk->GetActorLocation());
		if (FVector::DistSquared2D(GetActorLocation(), Target) > 30.0f * 30.0f)
		{
			const FVector AlignTarget(Target.X, Target.Y, GetActorLocation().Z);
			MoveTowards(AlignTarget, DeltaSeconds, CruiseSpeed * 0.35f, TransportCruiseAltitude);
			return;
		}
		MoveVertically(Target, DeltaSeconds, VerticalSpeed);
		if (StateLogTimer >= 1.0f)
		{
			StateLogTimer = 0.0f;
			float GroundZ = GetActorLocation().Z;
			TraceGround(GetActorLocation(), GroundZ);
			UE_LOG(LogERRecycle, Log, TEXT("[Recycle] drone %d descending junk dist=%.1f pos=%s target=%s vel=%s ground=%.1f"),
				FollowSlot + 1, FVector::Dist(GetActorLocation(), Target), *GetActorLocation().ToCompactString(),
				*Target.ToCompactString(), *Velocity.ToCompactString(), GroundZ);
		}
		if (FVector::DistSquared(GetActorLocation(), Target) <= DescentArrivalRadius * DescentArrivalRadius)
		{
			AttachCargo(Junk);
		}
		return;
	}

	if (State == ERecycleDroneState::LiftingCargo)
	{
		if (!CargoJunk.IsValid())
		{
			EnterState(ERecycleDroneState::FollowPlayer);
			return;
		}
		float GroundZ = GetActorLocation().Z;
		TraceGround(GetActorLocation(), GroundZ);
		const FVector Target(GetActorLocation().X, GetActorLocation().Y, GroundZ + TransportCruiseAltitude);
		MoveVertically(Target, DeltaSeconds, VerticalSpeed * 0.85f);
		if (FMath::Abs(GetActorLocation().Z - Target.Z) <= 35.0f)
		{
			MaxSwingAngle = CurrentSwingAngle;
			EnterState(ERecycleDroneState::Delivering);
		}
		return;
	}

	if (State == ERecycleDroneState::Delivering)
	{
		if (!CargoJunk.IsValid())
		{
			EnterState(ERecycleDroneState::FollowPlayer);
			return;
		}
		const FVector Target = ComputeDepositApproachPoint();
		const float StabilitySpeedScale = 1.0f - FMath::Clamp((CurrentSwingAngle - 50.0f) / 90.0f, 0.0f, 0.30f);
		MoveTowards(Target, DeltaSeconds, CargoSpeed * StabilitySpeedScale, TransportCruiseAltitude);
		if (StateLogTimer >= 2.0f)
		{
			StateLogTimer = 0.0f;
			UE_LOG(LogERRecycle, Log, TEXT("[Recycle] drone %d delivering dist=%.1f pos=%s target=%s vel=%s cargo=%s"),
				FollowSlot + 1, FVector::Dist(GetActorLocation(), Target), *GetActorLocation().ToCompactString(),
				*Target.ToCompactString(), *Velocity.ToCompactString(),
				CargoJunk.IsValid() ? *CargoJunk->GetActorLocation().ToCompactString() : TEXT("null"));
		}
		if (FVector::DistSquared2D(GetActorLocation(), Target) <= ApproachArrivalRadius * ApproachArrivalRadius * 1.4f
			&& FMath::Abs(GetActorLocation().Z - Target.Z) <= 160.0f)
		{
			EnterState(ERecycleDroneState::DescendingToDeposit);
		}
		return;
	}

	if (State == ERecycleDroneState::DescendingToDeposit)
	{
		StateTimer += DeltaSeconds;
		ARecycleJunkActor* Junk = CargoJunk.Get();
		if (!Junk)
		{
			EnterState(ERecycleDroneState::FollowPlayer);
			return;
		}
		if (CurrentSwingAngle > 120.0f)
		{
			MoveVertically(GetActorLocation(), DeltaSeconds, 0.0f);
			return;
		}
		const FVector DesiredCargoCenter = DepositDropPoint + FVector(0.0f, 0.0f, Junk->GetBodyHalfHeight() + 2.0f);
		const FVector Target = ComputeDroneTargetForCargoCenter(DesiredCargoCenter);
		if (FVector::DistSquared2D(GetActorLocation(), Target) > 30.0f * 30.0f)
		{
			const FVector AlignTarget(Target.X, Target.Y, GetActorLocation().Z);
			const float AlignSpeed = CargoSpeed * 0.3f * (CurrentSwingAngle > 70.0f ? 0.5f : 1.0f);
			MoveTowards(AlignTarget, DeltaSeconds, AlignSpeed, TransportCruiseAltitude);
			return;
		}
		const float DescentSpeed = VerticalSpeed * 0.60f * (CurrentSwingAngle > 75.0f ? 0.65f : 1.0f);
		MoveVertically(Target, DeltaSeconds, DescentSpeed);
		if (StateLogTimer >= 2.0f)
		{
			StateLogTimer = 0.0f;
			UE_LOG(LogERRecycle, Log, TEXT("[Recycle] drone %d deposit descent dist=%.1f pos=%s target=%s vel=%s cargo=%s"),
				FollowSlot + 1, FVector::Dist(GetActorLocation(), Target), *GetActorLocation().ToCompactString(),
				*Target.ToCompactString(), *Velocity.ToCompactString(), *Junk->GetActorLocation().ToCompactString());
		}
		const bool bSettled = CurrentSwingAngle <= 75.0f || StateTimer >= 5.0f;
		if (bSettled && FVector::DistSquared(GetActorLocation(), Target) <= (DescentArrivalRadius + 8.0f) * (DescentArrivalRadius + 8.0f))
		{
			ReleaseCargoAtDeposit();
		}
		return;
	}

	if (State == ERecycleDroneState::ReleasingCargo)
	{
		StateTimer += DeltaSeconds;
		float GroundZ = GetActorLocation().Z;
		TraceGround(GetActorLocation(), GroundZ);
		const FVector Target(GetActorLocation().X, GetActorLocation().Y, GroundZ + TransportCruiseAltitude);
		MoveVertically(Target, DeltaSeconds, VerticalSpeed);
		if (StateTimer >= 0.75f && FMath::Abs(GetActorLocation().Z - Target.Z) <= 40.0f)
		{
			EnterState(ERecycleDroneState::FollowPlayer);
		}
		return;
	}

	MoveTowards(ComputeFollowTarget(), DeltaSeconds, CruiseSpeed, MinGroundClearance);
}

void ARecycleDrone::MoveTowards(const FVector& TargetPos, float DeltaSeconds, float MaxSpeed, float MinClearance)
{
	const FVector Current = GetActorLocation();
	FVector Target = TargetPos;
	float GroundZ = 0.0f;
	if (TraceGround(Target, GroundZ))
	{
		Target.Z = FMath::Max(Target.Z, GroundZ + MinClearance);
	}

	const FVector ToTarget = Target - Current;
	const float Dist = ToTarget.Size();
	FVector DesiredVel = FVector::ZeroVector;
	if (Dist > 4.0f)
	{
		const float BrakingDistance = FMath::Max(180.0f, MaxSpeed * 0.85f);
		const float SpeedScale = FMath::Clamp(Dist / BrakingDistance, 0.12f, 1.0f);
		DesiredVel = ToTarget.GetSafeNormal() * MaxSpeed * SpeedScale;
	}

	const float Response = State == ERecycleDroneState::Delivering ? 2.2f : 3.2f;
	Velocity = FMath::VInterpTo(Velocity, DesiredVel, DeltaSeconds, Response);
	FVector NewLoc = Current + Velocity * DeltaSeconds;
	if (TraceGround(NewLoc, GroundZ))
	{
		NewLoc.Z = FMath::Max(NewLoc.Z, GroundZ + MinClearance);
	}
	SetActorLocation(NewLoc, true);

	const FVector FlatVel(Velocity.X, Velocity.Y, 0.0f);
	if (FlatVel.SizeSquared() > 25.0f)
	{
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), FlatVel.Rotation(), DeltaSeconds, 5.0f));
	}
}

void ARecycleDrone::MoveVertically(const FVector& TargetPos, float DeltaSeconds, float MaxSpeed)
{
	const FVector Current = GetActorLocation();
	FVector ToTarget = TargetPos - Current;
	ToTarget.X = 0.0f;
	ToTarget.Y = 0.0f;

	FVector DesiredVel = FVector::ZeroVector;
	if (FMath::Abs(ToTarget.Z) > 3.0f)
	{
		const float SpeedScale = FMath::Clamp(FMath::Abs(ToTarget.Z) / 140.0f, 0.12f, 1.0f);
		DesiredVel.Z = FMath::Sign(ToTarget.Z) * MaxSpeed * SpeedScale;
	}

	Velocity = FMath::VInterpTo(Velocity, DesiredVel, DeltaSeconds, 4.0f);
	FVector NewLoc = Current + Velocity * DeltaSeconds;
	float GroundZ = 0.0f;
	if (TraceGround(NewLoc, GroundZ))
	{
		NewLoc.Z = FMath::Max(NewLoc.Z, GroundZ + 45.0f);
	}
	SetActorLocation(NewLoc, true);
}

void ARecycleDrone::EnterState(ERecycleDroneState NewState)
{
	if (State == NewState) { return; }
	State = NewState;
	StateTimer = 0.0f;
	StateLogTimer = 0.0f;
	if (NewState == ERecycleDroneState::DescendingToJunk || NewState == ERecycleDroneState::DescendingToDeposit)
	{
		Velocity.X = 0.0f;
		Velocity.Y = 0.0f;
	}
	if (NewState == ERecycleDroneState::Delivering)
	{
		DepositDropPoint = ComputeDepositDropPoint();
		MaxSwingAngle = CurrentSwingAngle;
		SwingLogTimer = 0.0f;
	}
	UE_LOG(LogERRecycle, Log, TEXT("[Recycle] drone %d state=%s"), FollowSlot + 1, *GetStateLabel());
}

void ARecycleDrone::AttachCargo(ARecycleJunkActor* Junk)
{
	if (!Junk) { return; }
	TargetJunk = nullptr;
	CargoJunk = Junk;
	Junk->BeginCarry(this);

	HandleStartLocation = Junk->GetGrabPoint();
	PhysicsHandle->GrabComponentAtLocationWithRotation(Junk->GetPhysicsBody(), NAME_None,
		HandleStartLocation, Junk->GetActorRotation());
	PhysicsHandle->SetTargetLocationAndRotation(HandleStartLocation, FRotator(0.0f, Junk->GetActorRotation().Yaw, 0.0f));
	CableMesh->SetVisibility(true);
	CurrentSwingAngle = 0.0f;
	MaxSwingAngle = 0.0f;
	SwingLogTimer = 0.0f;
	EnterState(ERecycleDroneState::LiftingCargo);
	UpdateCable();
	UE_LOG(LogERRecycle, Log, TEXT("[Recycle] drone %d picked %s"), FollowSlot + 1, *Junk->GetDisplayName());
}

void ARecycleDrone::ReleaseCargoAtDeposit()
{
	ARecycleJunkActor* Junk = CargoJunk.Get();
	const float ReleaseSpeed = GetCargoSpeed();
	PhysicsHandle->ReleaseComponent();
	if (Junk)
	{
		Junk->EndCarry();
		if (const ARecycleGameMode* GameMode = GetWorld() ? Cast<ARecycleGameMode>(GetWorld()->GetAuthGameMode()) : nullptr)
		{
			if (const ARecycleDepositZone* Zone = GameMode->GetDepositZone())
			{
				Junk->SetSecured(Zone->ContainsLocation(Junk->GetActorLocation()));
			}
		}
	}
	CargoJunk = nullptr;
	CableMesh->SetVisibility(false);
	EnterState(ERecycleDroneState::ReleasingCargo);
	if (Junk)
	{
		UE_LOG(LogERRecycle, Log, TEXT("[Recycle] drone %d delivered %s swing=%.1fdeg cargoSpeed=%.1f"),
			FollowSlot + 1, *Junk->GetDisplayName(), MaxSwingAngle, ReleaseSpeed);
	}
}

void ARecycleDrone::ForceDropCargo()
{
	if (ARecycleJunkActor* Junk = CargoJunk.Get())
	{
		PhysicsHandle->ReleaseComponent();
		Junk->EndCarry();
		CargoJunk = nullptr;
		CableMesh->SetVisibility(false);
		UE_LOG(LogERRecycle, Log, TEXT("[Recycle] drone %d dropped cargo after damage"), FollowSlot + 1);
	}
	TargetJunk = nullptr;
}

void ARecycleDrone::UpdateCargoHandle()
{
	ARecycleJunkActor* Junk = CargoJunk.Get();
	if (!Junk) { return; }

	const FVector Hook = ComputeHookLocation();
	FVector Target = Hook;
	if (State == ERecycleDroneState::LiftingCargo)
	{
		const float Alpha = FMath::Clamp(StateTimer / 0.85f, 0.0f, 1.0f);
		Target = FMath::Lerp(HandleStartLocation, Hook, Alpha);
	}
	PhysicsHandle->SetTargetLocationAndRotation(Target, FRotator(0.0f, GetActorRotation().Yaw, 0.0f));

	if (UBoxComponent* Body = Junk->GetPhysicsBody())
	{
		const FVector LinearVelocity = Body->GetPhysicsLinearVelocity();
		if (LinearVelocity.SizeSquared() > MaxCargoSpeed * MaxCargoSpeed)
		{
			Body->SetPhysicsLinearVelocity(LinearVelocity.GetSafeNormal() * MaxCargoSpeed);
		}
		const FVector AngularVelocity = Body->GetPhysicsAngularVelocityInRadians();
		if (AngularVelocity.SizeSquared() > MaxCargoAngularSpeed * MaxCargoAngularSpeed)
		{
			Body->SetPhysicsAngularVelocityInRadians(AngularVelocity.GetSafeNormal() * MaxCargoAngularSpeed);
		}
	}
}

void ARecycleDrone::UpdateCable()
{
	ARecycleJunkActor* Junk = CargoJunk.Get();
	if (!Junk || !CableMesh) { return; }

	const FVector StartLocal(0.0f, 0.0f, -HookOffset);
	const FVector EndLocal = GetActorTransform().InverseTransformPosition(Junk->GetGrabPoint());
	const FVector CableDelta = EndLocal - StartLocal;
	const float CableDistance = CableDelta.Size();
	if (CableDistance < 2.0f) { return; }

	const FVector Mid = (StartLocal + EndLocal) * 0.5f;
	const FQuat Align = FQuat::FindBetweenNormals(FVector::UpVector, CableDelta.GetSafeNormal());
	CableMesh->SetRelativeLocation(Mid);
	CableMesh->SetRelativeRotation(Align.Rotator());
	CableMesh->SetRelativeScale3D(FVector(0.035f, 0.035f, CableDistance / 100.0f));
}

void ARecycleDrone::UpdateSwingTelemetry(float DeltaSeconds)
{
	ARecycleJunkActor* Junk = CargoJunk.Get();
	if (!Junk) { return; }

	const FVector Cable = Junk->GetActorLocation() - ComputeHookLocation();
	const float CableDistance = Cable.Size();
	if (CableDistance > 1.0f)
	{
		CurrentSwingAngle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(-Cable.Z / CableDistance, -1.0f, 1.0f)));
	}
	MaxSwingAngle = FMath::Max(MaxSwingAngle, CurrentSwingAngle);
	SwingLogTimer += DeltaSeconds;
	if (SwingLogTimer >= 1.0f)
	{
		SwingLogTimer = 0.0f;
		UE_LOG(LogERRecycle, Log, TEXT("[Recycle] drone %d swing=%.1fdeg max=%.1fdeg droneSpeed=%.1f cargoSpeed=%.1f state=%s"),
			FollowSlot + 1, CurrentSwingAngle, MaxSwingAngle, Velocity.Size(), GetCargoSpeed(), *GetStateLabel());
	}
}

bool ARecycleDrone::TraceGround(const FVector& XYPos, float& OutGroundZ) const
{
	UWorld* World = GetWorld();
	if (!World) { return false; }
	const FVector Start(XYPos.X, XYPos.Y, 100000.0f);
	const FVector End(XYPos.X, XYPos.Y, -100000.0f);
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RecycleDroneGround), false);
	Params.AddIgnoredActor(this);
	if (TargetJunk.IsValid()) { Params.AddIgnoredActor(TargetJunk.Get()); }
	if (CargoJunk.IsValid()) { Params.AddIgnoredActor(CargoJunk.Get()); }
	if (!World->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params)) { return false; }
	OutGroundZ = Hit.ImpactPoint.Z;
	return true;
}
