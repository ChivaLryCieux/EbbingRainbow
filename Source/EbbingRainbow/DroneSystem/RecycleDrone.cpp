// Copyright Epic Games, Inc. All Rights Reserved.

#include "DroneSystem/RecycleDrone.h"

#include "CableComponent.h"
#include "Core/ERAssetCatalog.h"
#include "Core/ERLog.h"
#include "DroneSystem/RecycleDepositZone.h"
#include "DroneSystem/RecycleGameMode.h"
#include "DroneSystem/RecycleJunkActor.h"
#include "DroneSystem/RecyclePlayerController.h"
#include "DroneSystem/RecycleSoundscapeSubsystem.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"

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

	WinchAnchor = CreateDefaultSubobject<USphereComponent>(TEXT("WinchAnchor"));
	WinchAnchor->SetupAttachment(CollisionSphere);
	WinchAnchor->SetRelativeLocation(FVector(0.0f, 0.0f, -HookOffset));
	WinchAnchor->InitSphereRadius(8.0f);
	WinchAnchor->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	WinchAnchor->SetCollisionResponseToAllChannels(ECR_Ignore);
	WinchAnchor->SetSimulatePhysics(false);
	WinchAnchor->SetEnableGravity(false);

	TetherConstraint = CreateDefaultSubobject<UPhysicsConstraintComponent>(TEXT("TetherConstraint"));
	TetherConstraint->SetupAttachment(WinchAnchor);
	TetherConstraint->SetRelativeLocation(FVector::ZeroVector);

	TetherCable = CreateDefaultSubobject<UCableComponent>(TEXT("TetherCable"));
	TetherCable->SetupAttachment(WinchAnchor);
	TetherCable->SetRelativeLocation(FVector::ZeroVector);
	TetherCable->NumSegments = 14;
	TetherCable->NumSides = 6;
	TetherCable->CableWidth = 3.2f;
	TetherCable->SolverIterations = 8;
	TetherCable->bEnableStiffness = true;
	TetherCable->CableGravityScale = 1.25f;
	TetherCable->SubstepTime = 0.012f;
	TetherCable->bAttachStart = true;
	TetherCable->bAttachEnd = true;
	TetherCable->CableLength = MinWinchLength;
	TetherCable->SetVisibility(false);

	HookMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HookMesh"));
	HookMesh->SetupAttachment(CollisionSphere);
	HookMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HookMesh->SetRelativeScale3D(FVector(0.14f, 0.14f, 0.22f));
	HookMesh->SetVisibility(false);

	HookLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("HookLight"));
	HookLight->SetupAttachment(HookMesh);
	HookLight->SetRelativeLocation(FVector(0.0f, 0.0f, -12.0f));
	HookLight->SetLightColor(FLinearColor(0.20f, 0.85f, 1.0f, 1.0f));
	HookLight->SetIntensity(320.0f);
	HookLight->SetAttenuationRadius(180.0f);
	HookLight->SetVisibility(false);

	RotorAudioComp = CreateDefaultSubobject<UAudioComponent>(TEXT("RotorAudioComp"));
	RotorAudioComp->SetupAttachment(CollisionSphere);
	RotorAudioComp->bAutoActivate = false;
	RotorAudioComp->bAllowSpatialization = true;

	WinchAudioComp = CreateDefaultSubobject<UAudioComponent>(TEXT("WinchAudioComp"));
	WinchAudioComp->SetupAttachment(WinchAnchor);
	WinchAudioComp->bAutoActivate = false;
	WinchAudioComp->bAllowSpatialization = true;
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

	if (!HookMesh->GetStaticMesh())
	{
		HookMesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	}

	UMaterialInterface* CableMaterial = nullptr;
	if (UERAssetCatalog* Catalog = UERAssetCatalog::Get(this))
	{
		CableMaterial = Catalog->LoadAsset<UMaterialInterface>(TEXT("/Game/WFCKit/Materials/MI_WFC_Dark.MI_WFC_Dark"));
	}
	if (!CableMaterial)
	{
		CableMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/DefaultMaterial.DefaultMaterial"));
	}
	if (CableMaterial)
	{
		TetherCable->SetMaterial(0, CableMaterial);
		HookMesh->SetMaterial(0, CableMaterial);
	}

	WinchAnchor->SetRelativeLocation(FVector(0.0f, 0.0f, -HookOffset));
	TetherCable->SetAttachEndToComponent(HookMesh);
	TetherCable->EndLocation = FVector::ZeroVector;
	HideWinchVisuals();

	HoverPhase = FMath::FRandRange(0.0f, 2.0f * PI);
	EnsureAudioInitialized();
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
	return WinchAnchor ? WinchAnchor->GetComponentLocation() : (GetActorLocation() - FVector(0.0f, 0.0f, HookOffset));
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

bool ARecycleDrone::IsAvailableForPickupCommand() const
{
	return State == ERecycleDroneState::FollowPlayer && !CargoJunk.IsValid();
}

bool ARecycleDrone::IsTransporting() const
{
	return State == ERecycleDroneState::MovingToJunk
		|| State == ERecycleDroneState::DescendingToJunk
		|| State == ERecycleDroneState::LiftingCargo
		|| State == ERecycleDroneState::EscortingCargo
		|| State == ERecycleDroneState::Delivering
		|| State == ERecycleDroneState::DescendingToDeposit
		|| State == ERecycleDroneState::ReleasingCargo;
}

void ARecycleDrone::RedirectToPortal(const FVector& InDepositCenter)
{
	if (State != ERecycleDroneState::EscortingCargo) { return; }
	DepositCenter = InDepositCenter;
	EnterState(ERecycleDroneState::Delivering);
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
	case ERecycleDroneState::EscortingCargo:      return TEXT("随行护航");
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
	if (State == ERecycleDroneState::LiftingCargo || State == ERecycleDroneState::EscortingCargo
		|| State == ERecycleDroneState::Delivering || State == ERecycleDroneState::DescendingToDeposit)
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

float ARecycleDrone::GetCargoIntegrity() const
{
	return CargoJunk.IsValid() ? CargoJunk->GetIntegrity() : 1.0f;
}

void ARecycleDrone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (const ARecycleGameMode* GM = GetWorld() ? Cast<ARecycleGameMode>(GetWorld()->GetAuthGameMode()) : nullptr)
	{
		if (GM->IsMissionFinished()) { return; }
	}

	DamageCooldown = FMath::Max(0.0f, DamageCooldown - DeltaSeconds);
	UpdateState(DeltaSeconds);
	ApplyPeerSeparation(DeltaSeconds);
	UpdateCargoPhysics(DeltaSeconds);
	UpdateAudio(DeltaSeconds);

	// 潜行关灯时同步压低友方无人机示廓灯与挂钩灯，保持暗夜隐蔽感
	bool bStealthDark = false;
	if (const ARecyclePlayerController* RPC = UGameplayStatics::GetPlayerController(this, 0) ? Cast<ARecyclePlayerController>(UGameplayStatics::GetPlayerController(this, 0)) : nullptr)
	{
		bStealthDark = !RPC->IsFlashlightOn();
	}
	if (DroneLight) { DroneLight->SetIntensity(bStealthDark ? 110.0f : 650.0f); }
	if (HookLight && HookLight->IsVisible()) { HookLight->SetIntensity(bStealthDark ? 60.0f : 320.0f); }

	HoverPhase += DeltaSeconds * 2.4f;
	float WeightFactor = 0.0f;
	if (ARecycleJunkActor* Junk = CargoJunk.Get())
	{
		WeightFactor = FMath::Clamp(Junk->GetMassKg() / 20.0f, 0.0f, 1.0f);
	}
	const float CargoSagZ = CargoJunk.IsValid() ? (-14.0f * WeightFactor * FMath::Clamp(CurrentTension, 0.0f, 1.2f)) : 0.0f;
	DroneMesh->SetRelativeLocation(FVector(0.0f, 0.0f, FMath::Sin(HoverPhase) * 7.0f + CargoSagZ));

	const FVector Acceleration = (Velocity - LastVelocity) / FMath::Max(0.001f, DeltaSeconds);
	LastVelocity = Velocity;
	const FVector LocalAcceleration = GetActorTransform().InverseTransformVector(Acceleration);
	const FVector LocalPull = CargoJunk.IsValid()
		? GetActorTransform().InverseTransformVector(CargoPullDir) * WeightFactor * FMath::Clamp(CurrentTension, 0.0f, 1.25f)
		: FVector::ZeroVector;
	const float VisualPitch = FMath::Clamp(LocalAcceleration.X * 0.012f + LocalPull.X * 9.0f, -16.0f, 16.0f);
	const float VisualRoll = FMath::Clamp(-LocalAcceleration.Y * 0.014f - LocalPull.Y * 11.0f, -20.0f, 20.0f);
	DroneMesh->SetRelativeRotation(FRotator(VisualPitch, 0.0f, VisualRoll));

	if (CargoJunk.IsValid())
	{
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
		StateTimer += DeltaSeconds;
		ARecycleJunkActor* Junk = TargetJunk.Get();
		if (!Junk || !Junk->IsAvailableForPickup())
		{
			HideWinchVisuals();
			TargetJunk = nullptr;
			EnterState(ERecycleDroneState::FollowPlayer);
			return;
		}

		const FVector JunkGrab = Junk->GetGrabPoint();
		const FVector TargetHoverPos = JunkGrab + FVector(0.0f, 0.0f, HoverPickupHeight);
		if (!bWinchDeploying)
		{
			MoveTowards(TargetHoverPos, DeltaSeconds, CruiseSpeed * 0.65f, 120.0f);
			if ((FVector::DistSquared2D(GetActorLocation(), TargetHoverPos) <= 40.0f * 40.0f
					&& FMath::Abs(GetActorLocation().Z - TargetHoverPos.Z) <= 45.0f)
				|| StateTimer >= 4.5f)
			{
				bWinchDeploying = true;
				WinchDeployTimer = 0.0f;
				CurrentWinchLength = MinWinchLength;
				ShowWinchVisuals(FLinearColor(0.20f, 0.85f, 1.0f, 1.0f));
				TetherCable->SetAttachEndToComponent(HookMesh);
				TetherCable->EndLocation = FVector::ZeroVector;
				TetherCable->CableLength = CurrentWinchLength;
			}
			return;
		}

		WinchDeployTimer += DeltaSeconds;
		MoveTowards(TargetHoverPos, DeltaSeconds, CruiseSpeed * 0.35f, 90.0f);
		const FVector HookAnchorWorld = ComputeHookLocation();
		const float TargetLen = FMath::Clamp(FVector::Dist(HookAnchorWorld, JunkGrab), MinWinchLength, MaxWinchLength);
		CurrentWinchLength = FMath::FInterpConstantTo(CurrentWinchLength, TargetLen, DeltaSeconds, WinchLowerSpeed);
		TetherCable->CableLength = CurrentWinchLength;

		const FVector DownDir = (JunkGrab - HookAnchorWorld).GetSafeNormal();
		const float SwayAmp = 4.5f * FMath::Clamp(1.0f - WinchDeployTimer / 1.5f, 0.15f, 1.0f);
		const FVector Sway(FMath::Sin(WinchDeployTimer * 5.0f + HoverPhase) * SwayAmp,
			FMath::Cos(WinchDeployTimer * 4.2f) * SwayAmp, 0.0f);
		const FVector HookWorld = HookAnchorWorld + DownDir * CurrentWinchLength + Sway;
		HookMesh->SetWorldLocation(HookWorld);
		HookMesh->SetWorldRotation(FQuat::FindBetweenNormals(FVector::DownVector, DownDir).Rotator());

		if (StateLogTimer >= 1.0f)
		{
			StateLogTimer = 0.0f;
			UE_LOG(LogERRecycle, Log, TEXT("[Recycle] drone %d winch lowering len=%.1f dist=%.1f"),
				FollowSlot + 1, CurrentWinchLength, FVector::Dist(HookWorld, JunkGrab));
		}

		if (FVector::DistSquared(HookWorld, JunkGrab) <= 24.0f * 24.0f || WinchDeployTimer >= 4.0f)
		{
			AttachCargo(Junk);
		}
		return;
	}

	if (State == ERecycleDroneState::LiftingCargo)
	{
		StateTimer += DeltaSeconds;
		ARecycleJunkActor* Junk = CargoJunk.Get();
		if (!Junk)
		{
			EnterState(ERecycleDroneState::FollowPlayer);
			return;
		}
		if (LatchTimer > 0.0f)
		{
			LatchTimer -= DeltaSeconds;
			MoveVertically(GetActorLocation(), DeltaSeconds, 60.0f);
			return;
		}

		const float WeightFactor = FMath::Clamp(Junk->GetMassKg() / 20.0f, 0.0f, 1.0f);
		const float ReelAlpha = FMath::Clamp((CurrentWinchLength - TransportCableLength) / 45.0f, 0.25f, 1.0f);
		const float ReelSpeed = FMath::Lerp(WinchReelSpeedLight, WinchReelSpeedHeavy, WeightFactor) * ReelAlpha;
		if (CurrentWinchLength > TransportCableLength)
		{
			ApplyWinchLimit(FMath::FInterpConstantTo(CurrentWinchLength, TransportCableLength, DeltaSeconds, ReelSpeed));
		}

		float GroundZ = GetActorLocation().Z;
		TraceGround(GetActorLocation(), GroundZ);
		const float ClimbSpeed = VerticalSpeed * FMath::Lerp(0.95f, 0.62f, WeightFactor);
		const FVector Target(GetActorLocation().X, GetActorLocation().Y, GroundZ + TransportCruiseAltitude);
		MoveVertically(Target, DeltaSeconds, ClimbSpeed);

		if ((FMath::Abs(GetActorLocation().Z - Target.Z) <= 40.0f && CurrentWinchLength <= TransportCableLength + 12.0f)
			|| StateTimer >= 6.5f)
		{
			Velocity.Z *= 0.45f;
			MaxSwingAngle = CurrentSwingAngle;
			const ARecycleGameMode* GM = GetWorld() ? Cast<ARecycleGameMode>(GetWorld()->GetAuthGameMode()) : nullptr;
			if (GM && !GM->IsPortalDiscovered())
			{
				EnterState(ERecycleDroneState::EscortingCargo);
			}
			else
			{
				EnterState(ERecycleDroneState::Delivering);
			}
		}
		return;
	}

	if (State == ERecycleDroneState::EscortingCargo)
	{
		ARecycleJunkActor* Junk = CargoJunk.Get();
		if (!Junk)
		{
			EnterState(ERecycleDroneState::FollowPlayer);
			return;
		}
		if (const ARecycleGameMode* GM = GetWorld() ? Cast<ARecycleGameMode>(GetWorld()->GetAuthGameMode()) : nullptr)
		{
			if (GM->IsPortalDiscovered())
			{
				RedirectToPortal(GM->GetDepositCenter());
				return;
			}
		}
		const FVector Target = ComputeFollowTarget();
		const float WeightFactor = FMath::Clamp(Junk->GetMassKg() / 20.0f, 0.0f, 1.0f);
		const float BaseSpeed = FMath::Lerp(LightCargoSpeed, HeavyCargoSpeed, WeightFactor);
		const float MinClearance = FMath::Max(TransportCruiseAltitude * 0.55f, CurrentWinchLength + Junk->GetBodyHalfHeight() + 140.0f);
		MoveTowards(Target, DeltaSeconds, BaseSpeed * 0.92f, MinClearance, 2.5f);
		return;
	}

	if (State == ERecycleDroneState::Delivering)
	{
		ARecycleJunkActor* Junk = CargoJunk.Get();
		if (!Junk)
		{
			EnterState(ERecycleDroneState::FollowPlayer);
			return;
		}
		const FVector Target = ComputeDepositApproachPoint();
		const float WeightFactor = FMath::Clamp(Junk->GetMassKg() / 20.0f, 0.0f, 1.0f);
		const float BaseSpeed = FMath::Lerp(LightCargoSpeed, HeavyCargoSpeed, WeightFactor);
		const float StabilitySpeedScale = 1.0f - FMath::Clamp((CurrentSwingAngle - 30.0f) / 90.0f, 0.0f, 0.35f);
		const float CustomResponse = FMath::Lerp(2.4f, 1.35f, WeightFactor);
		const float MinClearance = FMath::Max(TransportCruiseAltitude, CurrentWinchLength + Junk->GetBodyHalfHeight() + 180.0f);
		MoveTowards(Target, DeltaSeconds, BaseSpeed * StabilitySpeedScale, MinClearance, CustomResponse);

		if (StateLogTimer >= 2.0f)
		{
			StateLogTimer = 0.0f;
			UE_LOG(LogERRecycle, Log, TEXT("[Recycle] drone %d delivering dist=%.1f tension=%.2f integrity=%.2f cargo=%s"),
				FollowSlot + 1, FVector::Dist(GetActorLocation(), Target), CurrentTension, Junk->GetIntegrity(),
				*Junk->GetActorLocation().ToCompactString());
		}
		if (FVector::DistSquared2D(GetActorLocation(), Target) <= ApproachArrivalRadius * ApproachArrivalRadius * 1.4f
			&& FMath::Abs(GetActorLocation().Z - Target.Z) <= 180.0f)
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

		const float DropHoverZ = DepositDropPoint.Z + Junk->GetBodyHalfHeight() + TransportCableLength + 45.0f;
		const FVector HoverTarget(DepositDropPoint.X, DepositDropPoint.Y, DropHoverZ);
		const float WeightFactor = FMath::Clamp(Junk->GetMassKg() / 20.0f, 0.0f, 1.0f);
		const float BaseSpeed = FMath::Lerp(LightCargoSpeed, HeavyCargoSpeed, WeightFactor);

		if (!bTouchdownSlackStarted && FVector::DistSquared2D(GetActorLocation(), HoverTarget) > 40.0f * 40.0f)
		{
			const FVector AlignTarget(HoverTarget.X, HoverTarget.Y, FMath::Max(GetActorLocation().Z, DropHoverZ));
			MoveTowards(AlignTarget, DeltaSeconds, BaseSpeed * 0.45f, TransportCableLength + Junk->GetBodyHalfHeight() + 90.0f);
			return;
		}

		if (!bTouchdownSlackStarted && CurrentSwingAngle > 24.0f && StateTimer < 2.2f)
		{
			MoveTowards(HoverTarget, DeltaSeconds, BaseSpeed * 0.25f, 80.0f);
			return;
		}

		if (bTouchdownSlackStarted)
		{
			TouchdownSlackTimer -= DeltaSeconds;
			MoveVertically(GetActorLocation(), DeltaSeconds, 40.0f);
			ApplyWinchLimit(FMath::FInterpConstantTo(CurrentWinchLength, SlackTargetLength, DeltaSeconds, WinchLowerSpeed));
			if (TouchdownSlackTimer <= 0.0f)
			{
				ReleaseCargoAtDeposit();
			}
			return;
		}

		const FVector LowerTarget(DepositDropPoint.X, DepositDropPoint.Y,
			DepositDropPoint.Z + Junk->GetBodyHalfHeight() + CurrentWinchLength * 0.72f + 35.0f);
		MoveTowards(LowerTarget, DeltaSeconds, VerticalSpeed * 0.65f, 80.0f);
		ApplyWinchLimit(CurrentWinchLength + 180.0f * DeltaSeconds);

		const float CargoBottomZ = Junk->GetActorLocation().Z - Junk->GetBodyHalfHeight();
		if (StateLogTimer >= 1.5f)
		{
			StateLogTimer = 0.0f;
			UE_LOG(LogERRecycle, Log, TEXT("[Recycle] drone %d deposit descent bottomDiff=%.1f len=%.1f swing=%.1fdeg"),
				FollowSlot + 1, CargoBottomZ - DepositDropPoint.Z, CurrentWinchLength, CurrentSwingAngle);
		}

		if (CargoBottomZ <= DepositDropPoint.Z + 14.0f || StateTimer >= 4.5f)
		{
			bTouchdownSlackStarted = true;
			TouchdownSlackTimer = 0.28f;
			SlackTargetLength = FMath::Min(MaxWinchLength, CurrentWinchLength + 35.0f);
		}
		return;
	}

	if (State == ERecycleDroneState::ReleasingCargo)
	{
		StateTimer += DeltaSeconds;
		CurrentWinchLength = FMath::FInterpConstantTo(CurrentWinchLength, MinWinchLength, DeltaSeconds, 320.0f);
		if (TetherCable) { TetherCable->CableLength = CurrentWinchLength; }
		const FVector HookAnchorWorld = ComputeHookLocation();
		if (HookMesh)
		{
			HookMesh->SetWorldLocation(HookAnchorWorld - FVector(0.0f, 0.0f, CurrentWinchLength));
			HookMesh->SetWorldRotation(FRotator::ZeroRotator);
		}

		float GroundZ = GetActorLocation().Z;
		TraceGround(GetActorLocation(), GroundZ);
		const FVector Target(GetActorLocation().X, GetActorLocation().Y, GroundZ + TransportCruiseAltitude);
		MoveVertically(Target, DeltaSeconds, VerticalSpeed);

		if (CurrentWinchLength <= MinWinchLength + 8.0f && StateTimer >= 0.45f)
		{
			HideWinchVisuals();
			EnterState(ERecycleDroneState::FollowPlayer);
		}
		return;
	}

	MoveTowards(ComputeFollowTarget(), DeltaSeconds, CruiseSpeed, MinGroundClearance);
}

void ARecycleDrone::MoveTowards(const FVector& TargetPos, float DeltaSeconds, float MaxSpeed, float MinClearance, float CustomResponse)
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
		if (CargoJunk.IsValid() && State == ERecycleDroneState::Delivering)
		{
			DesiredVel.Z = FMath::Max(DesiredVel.Z, -110.0f);
		}
	}

	const float Response = (CustomResponse > 0.0f) ? CustomResponse : (State == ERecycleDroneState::Delivering ? 2.2f : 3.2f);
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
	bWinchDeploying = false;
	WinchDeployTimer = 0.0f;
	bTouchdownSlackStarted = false;
	TouchdownSlackTimer = 0.0f;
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

void ARecycleDrone::ApplyWinchLimit(float NewLength)
{
	CurrentWinchLength = FMath::Clamp(NewLength, MinWinchLength, MaxWinchLength);
	if (TetherConstraint)
	{
		TetherConstraint->SetLinearXLimit(ELinearConstraintMotion::LCM_Limited, CurrentWinchLength);
		TetherConstraint->SetLinearYLimit(ELinearConstraintMotion::LCM_Limited, CurrentWinchLength);
		TetherConstraint->SetLinearZLimit(ELinearConstraintMotion::LCM_Limited, CurrentWinchLength);
	}
	if (TetherCable)
	{
		float ActualDist = CurrentWinchLength;
		if (ARecycleJunkActor* Junk = CargoJunk.Get())
		{
			ActualDist = FVector::Dist(ComputeHookLocation(), Junk->GetGrabPoint());
		}
		TetherCable->CableLength = (ActualDist >= CurrentWinchLength * 0.94f)
			? CurrentWinchLength * 0.94f
			: CurrentWinchLength;
	}
}

void ARecycleDrone::HideWinchVisuals()
{
	if (TetherCable) { TetherCable->SetVisibility(false); }
	if (HookMesh) { HookMesh->SetVisibility(false); }
	if (HookLight) { HookLight->SetVisibility(false); }
}

void ARecycleDrone::ShowWinchVisuals(const FLinearColor& LightColor)
{
	if (TetherCable) { TetherCable->SetVisibility(true); }
	if (HookMesh) { HookMesh->SetVisibility(true); }
	if (HookLight)
	{
		HookLight->SetLightColor(LightColor);
		HookLight->SetVisibility(true);
	}
}

void ARecycleDrone::AttachCargo(ARecycleJunkActor* Junk)
{
	if (!Junk) { return; }
	TargetJunk = nullptr;
	CargoJunk = Junk;
	Junk->BeginCarry(this);

	const FVector AnchorLoc = ComputeHookLocation();
	const FVector GrabLoc = Junk->GetGrabPoint();
	CurrentWinchLength = FMath::Clamp(FVector::Dist(AnchorLoc, GrabLoc), MinWinchLength, MaxWinchLength);

	if (TetherConstraint && WinchAnchor && Junk->GetPhysicsBody())
	{
		TetherConstraint->TermComponentConstraint();
		TetherConstraint->SetDisableCollision(true);
		TetherConstraint->ConstraintInstance.ProfileInstance.LinearLimit.bSoftConstraint = false;
		TetherConstraint->SetLinearXLimit(ELinearConstraintMotion::LCM_Limited, CurrentWinchLength);
		TetherConstraint->SetLinearYLimit(ELinearConstraintMotion::LCM_Limited, CurrentWinchLength);
		TetherConstraint->SetLinearZLimit(ELinearConstraintMotion::LCM_Limited, CurrentWinchLength);
		TetherConstraint->SetAngularSwing1Limit(EAngularConstraintMotion::ACM_Free, 0.0f);
		TetherConstraint->SetAngularSwing2Limit(EAngularConstraintMotion::ACM_Free, 0.0f);
		TetherConstraint->SetAngularTwistLimit(EAngularConstraintMotion::ACM_Free, 0.0f);
		TetherConstraint->SetProjectionEnabled(true);
		TetherConstraint->SetProjectionParams(0.6f, 0.0f, 4.0f, 10.0f);
		TetherConstraint->SetConstrainedComponents(WinchAnchor, NAME_None, Junk->GetPhysicsBody(), NAME_None);
		// 必须在 SetConstrainedComponents 初始化约束之后设置局部锚点偏移
		TetherConstraint->SetConstraintReferencePosition(EConstraintFrame::Frame1, FVector::ZeroVector);
		TetherConstraint->SetConstraintReferencePosition(EConstraintFrame::Frame2, Junk->GetGrabLocalOffset());
	}

	if (TetherCable && Junk->GetPhysicsBody())
	{
		TetherCable->SetAttachEndToComponent(Junk->GetPhysicsBody());
		TetherCable->EndLocation = Junk->GetGrabLocalOffset();
		TetherCable->CableLength = CurrentWinchLength * 0.94f;
	}

	if (HookMesh)
	{
		HookMesh->SetWorldLocation(GrabLoc);
	}
	if (HookLight)
	{
		HookLight->SetLightColor(FLinearColor(1.0f, 0.72f, 0.16f, 1.0f));
	}
	ShowWinchVisuals(FLinearColor(1.0f, 0.72f, 0.16f, 1.0f));
	if (URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this))
	{
		Soundscape->PlayHookLatch(GrabLoc);
	}

	LatchTimer = 0.22f;
	Velocity.Z -= 45.0f;
	CurrentTension = 0.5f;
	CurrentSwingAngle = 0.0f;
	MaxSwingAngle = 0.0f;
	SwingLogTimer = 0.0f;
	EnterState(ERecycleDroneState::LiftingCargo);
	UE_LOG(LogERRecycle, Log, TEXT("[Recycle] drone %d latched %s mass=%.1fkg len=%.1f"),
		FollowSlot + 1, *Junk->GetDisplayName(), Junk->GetMassKg(), CurrentWinchLength);
}

void ARecycleDrone::ReleaseCargoAtDeposit()
{
	ARecycleJunkActor* Junk = CargoJunk.Get();
	const float ReleaseSpeed = GetCargoSpeed();
	const float Integrity = Junk ? Junk->GetIntegrity() : 1.0f;
	if (TetherConstraint)
	{
		TetherConstraint->BreakConstraint();
		TetherConstraint->TermComponentConstraint();
	}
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
	CurrentTension = 0.0f;
	CargoPullDir = FVector::ZeroVector;
	if (TetherCable && HookMesh)
	{
		TetherCable->SetAttachEndToComponent(HookMesh);
		TetherCable->EndLocation = FVector::ZeroVector;
	}
	if (HookLight)
	{
		HookLight->SetLightColor(FLinearColor(0.20f, 0.85f, 1.0f, 1.0f));
	}
	if (URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this))
	{
		Soundscape->PlayHookRelease(GetActorLocation());
	}
	EnterState(ERecycleDroneState::ReleasingCargo);
	if (Junk)
	{
		UE_LOG(LogERRecycle, Log, TEXT("[Recycle] drone %d delivered %s swing=%.1fdeg tension=%.2f integrity=%.2f cargoSpeed=%.1f"),
			FollowSlot + 1, *Junk->GetDisplayName(), MaxSwingAngle, CurrentTension, Integrity, ReleaseSpeed);
	}
}

void ARecycleDrone::ForceDropCargo()
{
	if (TetherConstraint)
	{
		TetherConstraint->BreakConstraint();
		TetherConstraint->TermComponentConstraint();
	}
	if (ARecycleJunkActor* Junk = CargoJunk.Get())
	{
		Junk->EndCarry();
		CargoJunk = nullptr;
		UE_LOG(LogERRecycle, Log, TEXT("[Recycle] drone %d dropped cargo after damage"), FollowSlot + 1);
	}
	CurrentTension = 0.0f;
	CargoPullDir = FVector::ZeroVector;
	TargetJunk = nullptr;
	if (TetherCable && HookMesh)
	{
		TetherCable->SetAttachEndToComponent(HookMesh);
		TetherCable->EndLocation = FVector::ZeroVector;
	}
	HideWinchVisuals();
	if (URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this))
	{
		Soundscape->PlayHookRelease(GetActorLocation());
	}
}

void ARecycleDrone::UpdateCargoPhysics(float DeltaSeconds)
{
	const float Time = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	FVector WindForce = FVector(
		FMath::Sin(Time * 0.7f + HoverPhase),
		FMath::Cos(Time * 0.53f + HoverPhase * 0.5f),
		0.0f) * (160.0f + 90.0f * FMath::Sin(Time * 1.3f));
	if (const URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this))
	{
		const FVector SharedWind = Soundscape->GetCurrentWindVector();
		if (!SharedWind.IsNearlyZero())
		{
			WindForce = SharedWind;
		}
	}

	if (TetherCable)
	{
		TetherCable->CableForce = WindForce * 2.5f;
	}

	ARecycleJunkActor* Junk = CargoJunk.Get();
	if (!Junk)
	{
		CurrentTension = 0.0f;
		CargoPullDir = FVector::ZeroVector;
		return;
	}

	UBoxComponent* Body = Junk->GetPhysicsBody();
	if (!Body) { return; }

	const float Mass = FMath::Max(0.5f, Body->GetMass());
	const FVector CargoVel = Body->GetPhysicsLinearVelocity();
	const FVector RelVel = CargoVel - Velocity;
	const float DragCoeff = 0.45f;
	const FVector AeroForce = WindForce * Mass - RelVel * DragCoeff * Mass;
	Body->AddForce(AeroForce);

	if (CargoVel.SizeSquared() > MaxCargoSpeed * MaxCargoSpeed)
	{
		Body->SetPhysicsLinearVelocity(CargoVel.GetSafeNormal() * MaxCargoSpeed);
	}
	const FVector AngularVel = Body->GetPhysicsAngularVelocityInRadians();
	if (AngularVel.SizeSquared() > MaxCargoAngularSpeed * MaxCargoAngularSpeed)
	{
		Body->SetPhysicsAngularVelocityInRadians(AngularVel.GetSafeNormal() * MaxCargoAngularSpeed);
	}

	const FVector AnchorWorld = ComputeHookLocation();
	const FVector GrabWorld = Junk->GetGrabPoint();
	const FVector TetherVec = GrabWorld - AnchorWorld;
	const float ActualDist = TetherVec.Size();
	const FVector TetherDir = ActualDist > 1.0f ? (TetherVec / ActualDist) : FVector::DownVector;

	const float StretchRatio = ActualDist / FMath::Max(1.0f, CurrentWinchLength);
	const float TautFactor = FMath::Clamp((StretchRatio - 0.85f) / 0.16f, 0.0f, 1.3f);
	const float SwingSurge = FMath::Clamp(RelVel.Size() / 450.0f, 0.0f, 0.4f);
	CurrentTension = FMath::FInterpTo(CurrentTension, TautFactor * (0.75f + SwingSurge), DeltaSeconds, 10.0f);
	CargoPullDir = FVector(TetherDir.X, TetherDir.Y, 0.0f);

	if (TetherCable)
	{
		TetherCable->CableLength = (ActualDist >= CurrentWinchLength * 0.94f)
			? CurrentWinchLength * 0.94f
			: CurrentWinchLength;
	}

	if (HookMesh)
	{
		HookMesh->SetWorldLocation(GrabWorld);
		HookMesh->SetWorldRotation(FQuat::FindBetweenNormals(FVector::DownVector, TetherDir).Rotator());
	}

	if (HookLight)
	{
		if (CurrentTension > 1.05f || Junk->GetIntegrity() < 0.5f)
		{
			HookLight->SetLightColor(FLinearColor(1.0f, 0.14f, 0.08f, 1.0f));
		}
		else
		{
			HookLight->SetLightColor(FLinearColor(1.0f, 0.72f, 0.16f, 1.0f));
		}
	}
}

void ARecycleDrone::EnsureAudioInitialized()
{
	if (bAudioInitialized) { return; }
	URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this);
	if (!Soundscape) { return; }
	if (!Soundscape->IsAudioAvailable())
	{
		bAudioInitialized = true;
		return;
	}
	USoundWave* RotorSound = Soundscape->GetDroneRotorSound();
	USoundWave* WinchSound = Soundscape->GetWinchSpoolSound();
	if (!RotorSound && !WinchSound) { return; }

	bAudioInitialized = true;
	if (RotorAudioComp && RotorSound)
	{
		RotorAudioComp->SetSound(RotorSound);
		RotorAudioComp->AttenuationSettings = Soundscape->GetMechanicalAttenuation();
		RotorAudioComp->SetVolumeMultiplier(0.45f);
		RotorAudioComp->SetPitchMultiplier(0.95f + FollowSlot * 0.02f);
		RotorAudioComp->Play();
	}
	if (WinchAudioComp && WinchSound)
	{
		WinchAudioComp->SetSound(WinchSound);
		WinchAudioComp->AttenuationSettings = Soundscape->GetMechanicalAttenuation();
		WinchAudioComp->SetVolumeMultiplier(0.01f);
	}
}

void ARecycleDrone::UpdateAudio(float DeltaSeconds)
{
	if (!bAudioInitialized)
	{
		EnsureAudioInitialized();
	}
	URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this);
	if (!Soundscape || !Soundscape->IsAudioAvailable()) { return; }

	const float SpeedRatio = FMath::Clamp(Velocity.Size() / FMath::Max(1.0f, CruiseSpeed), 0.0f, 1.0f);
	const float ClimbRatio = FMath::Clamp(Velocity.Z / FMath::Max(1.0f, VerticalSpeed), -0.5f, 1.0f);
	const float WeightFactor = CargoJunk.IsValid() ? FMath::Clamp(CargoJunk->GetMassKg() / 20.0f, 0.0f, 1.0f) : 0.0f;

	if (RotorAudioComp && RotorAudioComp->IsPlaying())
	{
		const float TargetVol = FMath::Clamp(0.40f + 0.25f * SpeedRatio + 0.18f * FMath::Clamp(CurrentTension, 0.0f, 1.2f) + 0.08f * WeightFactor, 0.35f, 0.88f);
		const float TargetPitch = FMath::Clamp(0.90f + 0.18f * SpeedRatio + 0.09f * ClimbRatio - 0.08f * WeightFactor + FollowSlot * 0.015f, 0.80f, 1.24f);
		RotorAudioComp->SetVolumeMultiplier(TargetVol);
		RotorAudioComp->SetPitchMultiplier(TargetPitch);
	}

	if (WinchAudioComp && WinchAudioComp->Sound)
	{
		const bool bWinchActive = bWinchDeploying
			|| (State == ERecycleDroneState::LiftingCargo && LatchTimer <= 0.0f && CurrentWinchLength > TransportCableLength + 2.0f)
			|| (State == ERecycleDroneState::DescendingToDeposit && !bTouchdownSlackStarted && CurrentWinchLength < MaxWinchLength - 2.0f)
			|| (State == ERecycleDroneState::ReleasingCargo && CurrentWinchLength > MinWinchLength + 4.0f);

		if (bWinchActive)
		{
			if (!WinchAudioComp->IsPlaying())
			{
				WinchAudioComp->Play();
			}
			WinchAudioComp->SetVolumeMultiplier(0.62f);
			WinchAudioComp->SetPitchMultiplier(FMath::Clamp(0.90f + 0.28f * CurrentTension, 0.85f, 1.28f));
		}
		else if (WinchAudioComp->IsPlaying())
		{
			WinchAudioComp->Stop();
		}
	}
}

void ARecycleDrone::UpdateSwingTelemetry(float DeltaSeconds)
{
	ARecycleJunkActor* Junk = CargoJunk.Get();
	if (!Junk) { return; }

	const FVector Cable = Junk->GetGrabPoint() - ComputeHookLocation();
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
		UE_LOG(LogERRecycle, Log, TEXT("[Recycle] drone %d swing=%.1fdeg max=%.1fdeg tension=%.2f len=%.1f droneSpeed=%.1f cargoSpeed=%.1f state=%s"),
			FollowSlot + 1, CurrentSwingAngle, MaxSwingAngle, CurrentTension, CurrentWinchLength, Velocity.Size(), GetCargoSpeed(), *GetStateLabel());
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

void ARecycleDrone::ApplyPeerSeparation(float DeltaSeconds)
{
	if (State != ERecycleDroneState::FollowPlayer
		&& State != ERecycleDroneState::MovingToJunk
		&& State != ERecycleDroneState::Delivering)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World) { return; }

	const FVector MyLoc = GetActorLocation();
	FVector Push = FVector::ZeroVector;
	constexpr float SepRadius = 150.0f;
	for (TActorIterator<ARecycleDrone> It(World); It; ++It)
	{
		const ARecycleDrone* Peer = *It;
		if (!Peer || Peer == this) { continue; }
		const FVector Delta = MyLoc - Peer->GetActorLocation();
		const float Dist = Delta.Size();
		if (Dist > 1.0f && Dist < SepRadius)
		{
			Push += (Delta / Dist) * (SepRadius - Dist);
		}
	}
	if (!Push.IsNearlyZero())
	{
		Velocity += Push * (2.6f * DeltaSeconds);
	}
}
