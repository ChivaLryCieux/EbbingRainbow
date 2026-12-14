// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/DroneSystem/RecycleDrone.h"

#include "CableComponent.h"
#include "Core/ERAssetCatalog.h"
#include "Core/ERLog.h"
#include "Legacy/DroneSystem/RecycleDepositZone.h"
#include "Legacy/DroneSystem/RecycleGameMode.h"
#include "Legacy/DroneSystem/RecycleJunkActor.h"
#include "Legacy/DroneSystem/RecyclePlayerController.h"
#include "Legacy/DroneSystem/RecycleSoundscapeSubsystem.h"
#include "Legacy/DroneSystem/RecycleUpgradeSubsystem.h"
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

	const URecycleUpgradeSubsystem* Upgrades = URecycleUpgradeSubsystem::Get(this);
	const float WindScale = Upgrades ? Upgrades->GetWinchWindScale() : 1.0f;
	const float DampingScale = Upgrades ? Upgrades->GetWinchDampingScale() : 1.0f;

	if (TetherCable)
	{
		TetherCable->CableForce = WindForce * (2.5f * WindScale);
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
	const float DragCoeff = 0.45f * DampingScale;
	const FVector AeroForce = (WindForce * WindScale) * Mass - RelVel * DragCoeff * Mass;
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
	const float WeightFactor = CargoJunk.IsValid() ? CargoJunk->GetWinchLoadFactor() : 0.0f;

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

