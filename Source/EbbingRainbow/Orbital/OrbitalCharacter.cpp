#include "Orbital/OrbitalCharacter.h"
#include "Orbital/OrbitalAudio.h"
#include "Orbital/OrbitalGameMode.h"
#include "Orbital/OrbitalGravitySubsystem.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Orbital/OrbitalMovementComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

AOrbitalCharacter::AOrbitalCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UOrbitalMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;

	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	if (UCameraComponent* Cam = GetFirstPersonCameraComponent())
	{
		// Follow the capsule's translation, but take orientation exclusively from ViewQuat.
		Cam->SetUsingAbsoluteRotation(true);
		Cam->bUsePawnControlRotation = false;
	}

	if (UOrbitalMovementComponent* Move = GetOrbitalMovement())
	{
		Move->bOrientRotationToMovement = false;
		Move->bUseControllerDesiredRotation = false;
		Move->GravityScale = 1.25f;
		Move->AirControl = 0.55f;
		Move->JumpZVelocity = 500.f;
	}
}

UOrbitalMovementComponent* AOrbitalCharacter::GetOrbitalMovement() const
{
	return Cast<UOrbitalMovementComponent>(GetCharacterMovement());
}

bool AOrbitalCharacter::AreDampenersEnabled() const
{
	const UOrbitalMovementComponent* Move = GetOrbitalMovement();
	return Move && Move->AreInertialDampenersEnabled();
}

void AOrbitalCharacter::BeginPlay()
{
	Super::BeginPlay();

	BodyQuat = GetActorQuat().GetNormalized();
	ViewQuat = BodyQuat;
	GravityLocalPitch = 0.f;
	SpawnHomeLocation = GetActorLocation();
	SpawnHomeRotation = BodyQuat;

	UpdateGravityZone(0.f, true);
	SyncCameraAndBodyTransform();
}

void AOrbitalCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (PlayerInputComponent)
	{
		PlayerInputComponent->BindKey(EKeys::R, IE_Pressed, this, &ASanctumCharacter::DoReload);
		PlayerInputComponent->BindKey(EKeys::V, IE_Pressed, this, &AOrbitalCharacter::ToggleInertialDampeners);
		PlayerInputComponent->BindKey(EKeys::F, IE_Pressed, this, &AOrbitalCharacter::RecallToStartBay);
		PlayerInputComponent->BindKey(EKeys::H, IE_Pressed, this, &AOrbitalCharacter::ToggleControlsHelp);
	}
}

void AOrbitalCharacter::SetSpawnHome(const FVector& InLocation, const FQuat& InRotation)
{
	SpawnHomeLocation = InLocation;
	SpawnHomeRotation = InRotation.GetNormalized();
}

void AOrbitalCharacter::RecallToStartBay()
{
	SetActorLocation(SpawnHomeLocation, false, nullptr, ETeleportType::TeleportPhysics);
	BodyQuat = SpawnHomeRotation;
	ViewQuat = SpawnHomeRotation;
	GravityLocalPitch = 0.f;
	RollAngularVel = 0.f;
	JetpackFuel = 1.0f;
	if (UOrbitalMovementComponent* Move = GetOrbitalMovement())
	{
		Move->StopMovementImmediately();
	}
	UpdateGravityZone(0.f, true);
	SyncCameraAndBodyTransform();

	if (AOrbitalGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AOrbitalGameMode>() : nullptr)
	{
		GM->ShowToast(TEXT("已紧急召回至舱段 A"));
	}
}

void AOrbitalCharacter::ToggleInertialDampeners()
{
	if (UOrbitalMovementComponent* Move = GetOrbitalMovement())
	{
		const bool bNext = !Move->AreInertialDampenersEnabled();
		Move->SetInertialDampeners(bNext);
		if (AOrbitalGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AOrbitalGameMode>() : nullptr)
		{
			GM->ShowToast(bNext ? TEXT("惯性阻尼：开启（松手自动减速）") : TEXT("惯性阻尼：关闭（纯牛顿零重力滑行）"));
		}
	}
}

void AOrbitalCharacter::ToggleControlsHelp()
{
	if (AOrbitalGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AOrbitalGameMode>() : nullptr)
	{
		GM->ToggleControlsHelp();
	}
}

void AOrbitalCharacter::DoAim(float Yaw, float Pitch)
{
	if (const APlayerController* PC = GetController<APlayerController>())
	{
		if (PC->bShowMouseCursor || PC->IsLookInputIgnored())
		{
			return;
		}
		AddControllerYawInput(Yaw);
		AddControllerPitchInput(Pitch);
	}
}

void AOrbitalCharacter::ApplyLookDelta(float YawDeg, float PitchDeg, float RollDeg)
{
	if (bInZeroG)
	{
		const FQuat DeltaYaw = FRotator(0.f, YawDeg, 0.f).Quaternion();
		const FQuat DeltaPitch = FRotator(PitchDeg, 0.f, 0.f).Quaternion();
		const FQuat DeltaRoll = FRotator(0.f, 0.f, RollDeg).Quaternion();
		ViewQuat = (ViewQuat * DeltaYaw * DeltaPitch * DeltaRoll).GetNormalized();
	}
	else
	{
		const FQuat DeltaYaw = FRotator(0.f, YawDeg, 0.f).Quaternion();
		BodyQuat = (BodyQuat * DeltaYaw).GetNormalized();
		GravityLocalPitch = FMath::Clamp(GravityLocalPitch + PitchDeg, -84.f, 84.f);
		ViewQuat = (BodyQuat * FRotator(GravityLocalPitch, 0.f, 0.f).Quaternion()).GetNormalized();
	}

	SyncCameraAndBodyTransform();
}

void AOrbitalCharacter::DoMove(float Right, float Forward)
{
	PendingMoveRight = FMath::Clamp(Right, -1.f, 1.f);
	PendingMoveForward = FMath::Clamp(Forward, -1.f, 1.f);

	if (!bInZeroG && GetController())
	{
		AddMovementInput(BodyQuat.GetRightVector(), PendingMoveRight);
		AddMovementInput(BodyQuat.GetForwardVector(), PendingMoveForward);
	}
}

void AOrbitalCharacter::DoJumpStart()
{
	bJumpHeld = true;
	if (!bInZeroG)
	{
		Jump();
	}
}

void AOrbitalCharacter::DoJumpEnd()
{
	bJumpHeld = false;
	if (!bInZeroG)
	{
		StopJumping();
	}
}

void AOrbitalCharacter::AddWeaponRecoil(float Recoil)
{
	Super::AddWeaponRecoil(Recoil);

	if (bInZeroG)
	{
		if (UOrbitalMovementComponent* Move = GetOrbitalMovement())
		{
			Move->AddZeroGImpulse(-ViewQuat.GetForwardVector() * 48.f);
		}
	}
}

void AOrbitalCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UpdateGravityZone(DeltaSeconds, false);
	UpdateOrientation(DeltaSeconds);
	UpdateThrustersAndFuel(DeltaSeconds);
	SyncCameraAndBodyTransform();

	PendingMoveForward = 0.f;
	PendingMoveRight = 0.f;
}

void AOrbitalCharacter::UpdateMovementFeedback(float DeltaSeconds)
{
	if (const APlayerController* PC = GetController<APlayerController>())
	{
		const bool bShiftDown = PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift);
		const bool bBlocked = PC->IsMoveInputIgnored() || PC->bShowMouseCursor;
		const bool bWantSprint = !bInZeroG && bShiftDown && !bBlocked;
		if (bSprinting != bWantSprint)
		{
			bSprinting = bWantSprint;
			if (UCharacterMovementComponent* Move = GetCharacterMovement())
			{
				Move->MaxWalkSpeed = bSprinting ? SprintSpeed : WalkSpeed;
			}
		}
	}

	if (UCameraComponent* Cam = GetFirstPersonCameraComponent())
	{
		float TargetFOV = BaseFOV;
		if (bInZeroG && bBoostActive)
		{
			TargetFOV = 106.f;
		}
		else if (!bInZeroG && bSprinting && GetVelocity().SizeSquared() > FMath::Square(200.f))
		{
			TargetFOV = SprintFOV;
		}
		Cam->SetFieldOfView(FMath::FInterpTo(Cam->FieldOfView, TargetFOV, DeltaSeconds, 10.f));
	}
}

void AOrbitalCharacter::UpdateGravityZone(float DeltaSeconds, bool bInitialSnap)
{
	UWorld* World = GetWorld();
	UOrbitalMovementComponent* Move = GetOrbitalMovement();
	if (!World || !Move)
	{
		return;
	}

	FOrbitalGravitySample Sample;
	if (const UOrbitalGravitySubsystem* GravSub = UOrbitalGravitySubsystem::Get(this))
	{
		GravSub->SampleGravity(GetActorLocation(), Sample);
	}

	const bool bPrevZeroG = bInZeroG;
	AOrbitalGravityZone* PrevZone = ActiveZone.Get();
	AOrbitalGravityZone* BestZone = Sample.bHasGravity ? Sample.SourceZone.Get() : nullptr;
	ActiveZone = BestZone;

	if (BestZone && Sample.bHasGravity)
	{
		const FVector TargetG = Sample.GravityDir;
		const float TargetScale = Sample.GravityScale;
		const bool bEnteringGravity = bPrevZeroG || bInitialSnap;
		const bool bChangedZone = (PrevZone != BestZone);

		bInZeroG = false;
		ActiveGravityDir = TargetG;
		ActiveGravityScale = TargetScale;
		ActiveSurfaceAltitude = Sample.SurfaceAltitude;
		ActiveGravityShape = Sample.Shape;

		if (bEnteringGravity)
		{
			Move->ExitZeroG(TargetG, TargetScale);
			if (!bInitialSnap)
			{
				BodyQuat = ViewQuat;
				GravityLocalPitch = 0.f;
			}
		}
		else
		{
			Move->GravityScale = TargetScale;
			if (!Move->GetGravityDirection().Equals(TargetG, 1e-4f))
			{
				Move->SetGravityDirection(TargetG);
			}
		}

		if (bInitialSnap)
		{
			const FVector TargetUp = -TargetG;
			const FVector CurrentUp = BodyQuat.GetUpVector();
			const float Dot = FVector::DotProduct(CurrentUp, TargetUp);
			if (Dot < -0.9999f)
			{
				BodyQuat = (FQuat(BodyQuat.GetForwardVector(), PI) * BodyQuat).GetNormalized();
			}
			else if (Dot < 0.99999f)
			{
				BodyQuat = (FQuat::FindBetweenNormals(CurrentUp, TargetUp) * BodyQuat).GetNormalized();
			}
			ViewQuat = (BodyQuat * FRotator(GravityLocalPitch, 0.f, 0.f).Quaternion()).GetNormalized();
		}

		if (!bInitialSnap && (bPrevZeroG || bChangedZone))
		{
			if (UOrbitalAudioSubsystem* Audio = UOrbitalAudioSubsystem::Get(this))
			{
				Audio->PlayGravityEnter();
			}
			if (AOrbitalGameMode* GM = World->GetAuthGameMode<AOrbitalGameMode>())
			{
				GM->ShowToast(FString::Printf(TEXT("进入人工重力场 · %s"), *BestZone->GetZoneLabel()));
			}
		}
	}
	else
	{
		ActiveSurfaceAltitude = 0.f;
		if (!bPrevZeroG || bInitialSnap)
		{
			bInZeroG = true;
			ActiveGravityDir = FVector::ZeroVector;
			ActiveGravityScale = 0.f;
			Move->EnterZeroG();
			BodyQuat = FMath::QInterpTo(BodyQuat, ViewQuat, 1.f, 1.f);

			if (!bInitialSnap)
			{
				if (UOrbitalAudioSubsystem* Audio = UOrbitalAudioSubsystem::Get(this))
				{
					Audio->PlayGravityExit();
				}
				if (AOrbitalGameMode* GM = World->GetAuthGameMode<AOrbitalGameMode>())
				{
					GM->ShowToast(TEXT("离开人工重力场 · 0G 太空飘浮激活"));
				}
			}
		}
	}
}

void AOrbitalCharacter::UpdateOrientation(float DeltaSeconds)
{
	if (bInZeroG)
	{
		float RollInput = 0.f;
		if (const APlayerController* PC = GetController<APlayerController>())
		{
			if (!PC->bShowMouseCursor && !PC->IsLookInputIgnored())
			{
				if (PC->IsInputKeyDown(EKeys::Q)) { RollInput -= 1.f; }
				if (PC->IsInputKeyDown(EKeys::E)) { RollInput += 1.f; }
			}
		}
#if !UE_BUILD_SHIPPING
		if (bSmokeOverride)
		{
			RollInput = SmokeRollInput;
		}
#endif
		const float TargetRollVel = RollInput * 95.f;
		RollAngularVel = FMath::FInterpTo(RollAngularVel, TargetRollVel, DeltaSeconds, 8.f);
		if (!FMath::IsNearlyZero(RollAngularVel, 0.05f))
		{
			ViewQuat = (ViewQuat * FRotator(0.f, 0.f, RollAngularVel * DeltaSeconds).Quaternion()).GetNormalized();
		}

		BodyQuat = FMath::QInterpTo(BodyQuat, ViewQuat, DeltaSeconds, 12.f).GetNormalized();
	}
	else
	{
		RollAngularVel = 0.f;
		const FVector TargetUp = -ActiveGravityDir.GetSafeNormal();
		if (!TargetUp.IsNearlyZero())
		{
			const FVector CurrentUp = BodyQuat.GetUpVector();
			const float Dot = FVector::DotProduct(CurrentUp, TargetUp);
			if (Dot < 0.99999f)
			{
				FQuat AlignDelta = FQuat::Identity;
				if (Dot < -0.9995f)
				{
					AlignDelta = FQuat(BodyQuat.GetForwardVector(), PI);
				}
				else
				{
					AlignDelta = FQuat::FindBetweenNormals(CurrentUp, TargetUp);
				}
				const FQuat TargetBody = (AlignDelta * BodyQuat).GetNormalized();
				if (Dot > 0.99995f)
				{
					BodyQuat = TargetBody;
				}
				else
				{
					const float AlignSpeed = (Dot > 0.96f) ? 24.f : 7.5f;
					BodyQuat = FMath::QInterpTo(BodyQuat, TargetBody, DeltaSeconds, AlignSpeed).GetNormalized();
				}
			}
		}
		ViewQuat = (BodyQuat * FRotator(GravityLocalPitch, 0.f, 0.f).Quaternion()).GetNormalized();
	}
}

void AOrbitalCharacter::UpdateThrustersAndFuel(float DeltaSeconds)
{
	UOrbitalMovementComponent* Move = GetOrbitalMovement();
	const APlayerController* PC = GetController<APlayerController>();
	if (!Move)
	{
		return;
	}

	const bool bInputBlocked = PC && (PC->bShowMouseCursor || PC->IsMoveInputIgnored());

	if (bInZeroG)
	{
		AirborneHoldTime = 0.f;
		float Fwd = PendingMoveForward;
		float Right = PendingMoveRight;
		float Up = 0.f;
		bool bBoost = false;
		bool bBrake = false;

		if (PC && !bInputBlocked)
		{
			if (FMath::IsNearlyZero(Fwd) && FMath::IsNearlyZero(Right))
			{
				if (PC->IsInputKeyDown(EKeys::W)) { Fwd += 1.f; }
				if (PC->IsInputKeyDown(EKeys::S)) { Fwd -= 1.f; }
				if (PC->IsInputKeyDown(EKeys::D)) { Right += 1.f; }
				if (PC->IsInputKeyDown(EKeys::A)) { Right -= 1.f; }
			}
			if (PC->IsInputKeyDown(EKeys::SpaceBar)) { Up += 1.f; }
			if (PC->IsInputKeyDown(EKeys::LeftControl) || PC->IsInputKeyDown(EKeys::C)) { Up -= 1.f; }
			bBoost = PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift);
			bBrake = PC->IsInputKeyDown(EKeys::RightMouseButton) || PC->IsInputKeyDown(EKeys::X);
		}

#if !UE_BUILD_SHIPPING
		if (bSmokeOverride)
		{
			Fwd = SmokeLocalThrust.X;
			Right = SmokeLocalThrust.Y;
			Up = SmokeLocalThrust.Z;
			bBoost = bSmokeBoost;
			bBrake = bSmokeBrake;
		}
#endif

		LocalThrustAxes = FVector(
			FMath::Clamp(Fwd, -1.f, 1.f),
			FMath::Clamp(Right, -1.f, 1.f),
			FMath::Clamp(Up, -1.f, 1.f));

		FVector ThrustDir =
			ViewQuat.GetForwardVector() * LocalThrustAxes.X +
			ViewQuat.GetRightVector() * LocalThrustAxes.Y +
			ViewQuat.GetUpVector() * LocalThrustAxes.Z;
		if (ThrustDir.SizeSquared() > 1.f)
		{
			ThrustDir.Normalize();
		}

		const bool bHasThrust = !ThrustDir.IsNearlyZero(0.01f);
		const bool bHasFuel = JetpackFuel > 0.005f;
		const bool bApplyThrust = bHasThrust && bHasFuel;
		const bool bApplyBrake = bBrake && bHasFuel && Move->Velocity.SizeSquared() > 64.f;

		bThrusterActive = bApplyThrust;
		bBoostActive = bApplyThrust && bBoost;
		bRetroBrakeActive = bApplyBrake;

		const float AccelMag = bBoostActive ? 1700.f : 940.f;
		const FVector WorldAccel = bApplyThrust ? (ThrustDir * AccelMag) : FVector::ZeroVector;
		Move->SetZeroGThrustInput(WorldAccel, bBoostActive, bApplyBrake);

		if (bApplyThrust || bApplyBrake)
		{
			const float DrainRate = bBoostActive ? 0.15f : (bApplyThrust ? 0.06f : 0.04f);
			JetpackFuel = FMath::Max(0.f, JetpackFuel - DrainRate * DeltaSeconds);
			FuelRegenDelay = 0.85f;

			if (UOrbitalAudioSubsystem* Audio = UOrbitalAudioSubsystem::Get(this))
			{
				Audio->PlayThrusterPulse(bBoostActive ? 1.0f : 0.65f, bBoostActive, bApplyBrake);
			}
		}
		else
		{
			FuelRegenDelay = FMath::Max(0.f, FuelRegenDelay - DeltaSeconds);
			if (FuelRegenDelay <= 0.f)
			{
				JetpackFuel = FMath::Min(1.0f, JetpackFuel + 0.22f * DeltaSeconds);
			}
		}
	}
	else
	{
		LocalThrustAxes = FVector::ZeroVector;
		bRetroBrakeActive = false;
		bBoostActive = false;
		bThrusterActive = false;

		const bool bSpaceHeld = PC && !bInputBlocked && PC->IsInputKeyDown(EKeys::SpaceBar);
		if (Move->IsFalling() && (bJumpHeld || bSpaceHeld))
		{
			AirborneHoldTime += DeltaSeconds;
			if (AirborneHoldTime > 0.22f && JetpackFuel > 0.04f)
			{
				const FVector UpVec = -ActiveGravityDir.GetSafeNormal();
				Move->Velocity += UpVec * 1450.f * DeltaSeconds;
				JetpackFuel = FMath::Max(0.f, JetpackFuel - 0.24f * DeltaSeconds);
				FuelRegenDelay = 0.5f;
				bThrusterActive = true;
				LocalThrustAxes.Z = 1.f;
				if (UOrbitalAudioSubsystem* Audio = UOrbitalAudioSubsystem::Get(this))
				{
					Audio->PlayThrusterPulse(0.6f, false, false);
				}
			}
		}
		else
		{
			AirborneHoldTime = 0.f;
			FuelRegenDelay = FMath::Max(0.f, FuelRegenDelay - DeltaSeconds);
			if (FuelRegenDelay <= 0.f)
			{
				JetpackFuel = FMath::Min(1.0f, JetpackFuel + 0.45f * DeltaSeconds);
			}
		}
	}
}

void AOrbitalCharacter::SyncCameraAndBodyTransform()
{
	SetActorRotation(BodyQuat, ETeleportType::TeleportPhysics);
	if (UCameraComponent* Cam = GetFirstPersonCameraComponent())
	{
		Cam->SetWorldRotation(ViewQuat, false, nullptr, ETeleportType::TeleportPhysics);
	}
	if (APlayerController* PC = GetController<APlayerController>())
	{
		PC->SetControlRotation(ViewQuat.Rotator());
	}
}

#if !UE_BUILD_SHIPPING
void AOrbitalCharacter::SetSmokeControlOverride(
	bool bEnable, const FVector& InLocalThrust, bool bInBoost, bool bInBrake, float InRollInput)
{
	bSmokeOverride = bEnable;
	SmokeLocalThrust = InLocalThrust;
	bSmokeBoost = bInBoost;
	bSmokeBrake = bInBrake;
	SmokeRollInput = InRollInput;
}

void AOrbitalCharacter::SetSmokeViewDirection(const FVector& WorldDir)
{
	const FVector Fwd = WorldDir.GetSafeNormal();
	if (Fwd.IsNearlyZero())
	{
		return;
	}
	UpdateGravityZone(0.f, true);
	if (!bInZeroG && !ActiveGravityDir.IsNearlyZero())
	{
		const FVector TargetUp = -ActiveGravityDir.GetSafeNormal();
		FVector FloorFwd = FVector::VectorPlaneProject(Fwd, TargetUp).GetSafeNormal();
		if (FloorFwd.IsNearlyZero())
		{
			FloorFwd = BodyQuat.GetForwardVector();
		}
		const FVector FloorRight = FVector::CrossProduct(TargetUp, FloorFwd).GetSafeNormal();
		BodyQuat = FMatrix(FloorFwd, FloorRight, TargetUp, FVector::ZeroVector).ToQuat().GetNormalized();
		const float SinP = FMath::Clamp(FVector::DotProduct(Fwd, TargetUp), -0.99f, 0.99f);
		GravityLocalPitch = FMath::RadiansToDegrees(FMath::Asin(SinP));
		ViewQuat = (BodyQuat * FRotator(GravityLocalPitch, 0.f, 0.f).Quaternion()).GetNormalized();
	}
	else
	{
		ViewQuat = Fwd.ToOrientationQuat().GetNormalized();
		BodyQuat = ViewQuat;
	}
	SyncCameraAndBodyTransform();
}
#endif
