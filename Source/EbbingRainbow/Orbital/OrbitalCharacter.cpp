#include "Orbital/OrbitalCharacter.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Orbital/OrbitalGameMode.h"
#include "Orbital/OrbitalJetpackComponent.h"
#include "Orbital/OrbitalMovementComponent.h"
#include "Orbital/OrbitalReferenceFrameComponent.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "Orbital/OrbitalSeismicBomb.h"
#include "Orbital/OrbitalSkiff.h"
#include "Orbital/OrbitalTargetingComponent.h"
#include "Sanctum/SanctumRifle.h"

AOrbitalCharacter::AOrbitalCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UOrbitalMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;

	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	ReferenceFrame = CreateDefaultSubobject<UOrbitalReferenceFrameComponent>(TEXT("ReferenceFrame"));
	Jetpack = CreateDefaultSubobject<UOrbitalJetpackComponent>(TEXT("Jetpack"));
	Targeting = CreateDefaultSubobject<UOrbitalTargetingComponent>(TEXT("Targeting"));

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

bool AOrbitalCharacter::IsInZeroG() const { return ReferenceFrame && ReferenceFrame->IsInZeroG(); }
const FQuat& AOrbitalCharacter::GetViewQuat() const { return ReferenceFrame->GetViewQuat(); }
const FQuat& AOrbitalCharacter::GetBodyQuat() const { return ReferenceFrame->GetBodyQuat(); }
const FVector& AOrbitalCharacter::GetActiveGravityDir() const { return ReferenceFrame->GetActiveGravityDir(); }
float AOrbitalCharacter::GetActiveGravityScale() const { return ReferenceFrame->GetActiveGravityScale(); }
float AOrbitalCharacter::GetActiveSurfaceAltitude() const { return ReferenceFrame->GetActiveSurfaceAltitude(); }
EOrbitalGravityShape AOrbitalCharacter::GetActiveGravityShape() const { return ReferenceFrame->GetActiveGravityShape(); }
AOrbitalGravityZone* AOrbitalCharacter::GetActiveZone() const { return ReferenceFrame->GetActiveZone(); }
int32 AOrbitalCharacter::GetReferenceBodyIndex() const { return ReferenceFrame ? ReferenceFrame->GetReferenceBodyIndex() : INDEX_NONE; }
bool AOrbitalCharacter::IsReferenceCoRotating() const { return ReferenceFrame && ReferenceFrame->IsReferenceCoRotating(); }
uint32 AOrbitalCharacter::GetGravityCaptureSerial() const { return ReferenceFrame ? ReferenceFrame->GetGravityCaptureSerial() : 0u; }
int32 AOrbitalCharacter::GetLastCapturedBodyKey() const { return ReferenceFrame ? ReferenceFrame->GetLastCapturedBodyKey() : INDEX_NONE; }
const FString& AOrbitalCharacter::GetLastCapturedBodyLabel() const
{
	static const FString EmptyLabel;
	return ReferenceFrame ? ReferenceFrame->GetLastCapturedBodyLabel() : EmptyLabel;
}

float AOrbitalCharacter::GetJetpackFuel() const { return Jetpack ? Jetpack->GetJetpackFuel() : 0.f; }
const FVector& AOrbitalCharacter::GetLocalThrustAxes() const { return Jetpack->GetLocalThrustAxes(); }
bool AOrbitalCharacter::IsThrusterActive() const { return Jetpack && Jetpack->IsThrusterActive(); }
bool AOrbitalCharacter::IsBoostActive() const { return Jetpack && Jetpack->IsBoostActive(); }
bool AOrbitalCharacter::IsRetroBrakeActive() const { return Jetpack && Jetpack->IsRetroBrakeActive(); }
float AOrbitalCharacter::GetSunHeatAlpha() const { return Jetpack ? Jetpack->GetSunHeatAlpha() : 0.f; }

int32 AOrbitalCharacter::GetLockedTargetIndex() const { return Targeting ? Targeting->GetLockedTargetIndex() : INDEX_NONE; }
FVector AOrbitalCharacter::GetLockedTargetWorldLocation() const { return Targeting ? Targeting->GetLockedTargetWorldLocation(StageActor.Get()) : FVector::ZeroVector; }
FVector AOrbitalCharacter::GetLockedTargetVelocity() const { return Targeting ? Targeting->GetLockedTargetVelocity(StageActor.Get()) : FVector::ZeroVector; }
FLinearColor AOrbitalCharacter::GetLockedTargetAccent() const { return Targeting ? Targeting->GetLockedTargetAccent(StageActor.Get()) : FLinearColor(0.18f, 0.85f, 1.0f); }
FString AOrbitalCharacter::GetLockedTargetLabel() const { return Targeting ? Targeting->GetLockedTargetLabel(StageActor.Get()) : FString(); }

void AOrbitalCharacter::BindStageActor(AOrbitalStageActor* InStage)
{
	if (!InStage || StageActor.Get() == InStage)
	{
		return;
	}
	StageActor = InStage;
	AddTickPrerequisiteActor(InStage);
	if (UOrbitalMovementComponent* Move = GetOrbitalMovement())
	{
		Move->PrimaryComponentTick.AddPrerequisite(InStage, InStage->PrimaryActorTick);
	}
}

void AOrbitalCharacter::EnsureStageBinding()
{
	if (StageActor.IsValid())
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		if (const AOrbitalGameMode* GM = World->GetAuthGameMode<AOrbitalGameMode>())
		{
			if (GM->GetStageActor())
			{
				BindStageActor(GM->GetStageActor());
				return;
			}
		}
		for (TActorIterator<AOrbitalStageActor> It(World); It; ++It)
		{
			if (IsValid(*It))
			{
				BindStageActor(*It);
				return;
			}
		}
	}
}

void AOrbitalCharacter::BeginPlay()
{
	Super::BeginPlay();

	EnsureStageBinding();

	ReferenceFrame->ResetPose(GetActorQuat());
	SpawnHomeLocation = GetActorLocation();
	SpawnHomeRotation = ReferenceFrame->GetBodyQuat();

	RefreshOrbitalFrameAfterTeleport();
	SyncCameraAndBodyTransform(true);
}

void AOrbitalCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (PlayerInputComponent)
	{
		PlayerInputComponent->BindKey(EKeys::V, IE_Pressed, this, &AOrbitalCharacter::ToggleInertialDampeners);
		PlayerInputComponent->BindKey(EKeys::K, IE_Pressed, this, &AOrbitalCharacter::RecallToStartBay);
		PlayerInputComponent->BindKey(EKeys::G, IE_Pressed, this, &AOrbitalCharacter::OnThrowBombPressed);
		PlayerInputComponent->BindKey(EKeys::T, IE_Pressed, this, &AOrbitalCharacter::ToggleTargetLock);
		PlayerInputComponent->BindKey(EKeys::MiddleMouseButton, IE_Pressed, this, &AOrbitalCharacter::ToggleTargetLock);
	}
}

void AOrbitalCharacter::SetSpawnHome(const FVector& InLocation, const FQuat& InRotation)
{
	SpawnHostActor.Reset();
	SpawnHomeLocation = InLocation;
	SpawnHomeRotation = InRotation.GetNormalized();
}

void AOrbitalCharacter::SetSpawnHost(AActor* InHost, const FVector& InLocalLocation, const FQuat& InLocalRotation)
{
	SpawnHostActor = InHost;
	SpawnHomeLocation = InLocalLocation;
	SpawnHomeRotation = InLocalRotation.GetNormalized();
}

AOrbitalSkiff* AOrbitalCharacter::GetPilotedSkiff() const
{
	return PilotedSkiff.Get();
}

bool AOrbitalCharacter::CanFireWeapon() const
{
	return !IsPiloting() && Super::CanFireWeapon();
}

void AOrbitalCharacter::LeaveSeat(AOrbitalSkiff& Skiff)
{
	AOrbitalStageActor* Stage = StageActor.Get();
	Skiff.Park(Stage && IsReferenceCoRotating() ? Stage->GetBodyHostActor(GetReferenceBodyIndex()) : nullptr);
	PilotedSkiff.Reset();
	GetFirstPersonCameraComponent()->SetRelativeLocation(StandingCameraOffset);
	SetActorHiddenInGame(false);
	if (auto* Rifle = GetSanctumRifle()) Rifle->SetActorHiddenInGame(false);
	auto* Move = GetOrbitalMovement();
	Move->StopMovementImmediately();
	Move->ClearAtmosphereForce();
	Move->SetInertialDampeners(bSuitDampeners);
	Move->SetMatchTargetVelocity(false, FVector::ZeroVector);
	Move->EnterZeroG();
	ReferenceFrame->ClearRollVelocity();
	bJumpHeld = false;
}

bool AOrbitalCharacter::TogglePilot(AOrbitalSkiff& Skiff)
{
	auto* Move = GetOrbitalMovement();
	if (!Move) return false;
	if (IsPiloting())
	{
		FVector Exit;
		if (&Skiff != GetPilotedSkiff() || !Skiff.FindExit(*this, Exit)) return false;
		const FVector ShipVel = Move->Velocity;
		const FQuat PilotView = GetViewQuat();
		const int32 RefIdx = GetReferenceBodyIndex();
		const bool bCoRot = IsReferenceCoRotating();
		// Hand the hull its current frame and velocity even at a standstill.
		// Only sustained physical support can put it to sleep.
		LeaveSeat(Skiff);
		Skiff.BeginUnpilotedFlight(StageActor.Get(), RefIdx, bCoRot, ShipVel, GetActiveZone());
		SetActorLocation(Exit, false, nullptr, ETeleportType::TeleportPhysics);
		RefreshOrbitalFrameAfterTeleport();
		ReferenceFrame->RestoreViewAfterDisembark(PilotView);
		Move->Velocity = ShipVel;
		if (const AOrbitalStageActor* Stage = StageActor.Get())
		{
			// The exit point can be on the other side of a capture boundary.
			Move->Velocity += Stage->GetBodyVelocityAt(RefIdx, Skiff.GetActorLocation(), bCoRot)
				- Stage->GetBodyVelocityAt(GetReferenceBodyIndex(), Exit, IsReferenceCoRotating());
		}
	}
	else
	{
		if (!Skiff.CanBoard(*this)) return false;
		const FVector ShipVel = Skiff.GetUnpilotedVelocity();
		DoStopFiring();
		StopJumping();
		SetBase(static_cast<FMovementBaseInterfaceData*>(nullptr));
		SetActorHiddenInGame(true);
		if (auto* Rifle = GetSanctumRifle()) Rifle->SetActorHiddenInGame(true);
		Move->StopMovementImmediately();
		bSuitDampeners = Move->AreInertialDampenersEnabled();
		Move->SetInertialDampeners(false);
		Move->EnterZeroG();
		PilotedSkiff = &Skiff;
		auto* Eye = GetFirstPersonCameraComponent();
		StandingCameraOffset = Eye->GetRelativeLocation();
		Eye->SetRelativeLocation(Skiff.GetPilotEyeOffset());
		Jetpack->ClearAirborneHold();
		ReferenceFrame->EnterSkiffAttitude(Skiff.GetActorQuat());
		SetActorLocationAndRotation(Skiff.GetActorLocation(), GetBodyQuat(), false, nullptr, ETeleportType::TeleportPhysics);
		Skiff.Board(*this);
		RefreshOrbitalFrameAfterTeleport();
		if (!ShipVel.IsNearlyZero())
		{
			Move->Velocity = ShipVel;
		}
	}
	SyncCameraAndBodyTransform(true);
	return true;
}

void AOrbitalCharacter::RecallToStartBay()
{
	if (auto* Ship = GetPilotedSkiff()) LeaveSeat(*Ship);
	if (const auto* Mode = GetWorld()->GetAuthGameMode<AOrbitalGameMode>())
	{
		if (auto* Ship = Mode->GetSkiff()) Ship->RecallToDock();
	}
	FVector WorldLoc = SpawnHomeLocation;
	FQuat WorldRot = SpawnHomeRotation;
	if (AActor* Host = SpawnHostActor.Get())
	{
		const FTransform HostT = Host->GetActorTransform();
		WorldLoc = HostT.TransformPosition(SpawnHomeLocation);
		WorldRot = (HostT.GetRotation() * SpawnHomeRotation).GetNormalized();
	}

	SetActorLocation(WorldLoc, false, nullptr, ETeleportType::TeleportPhysics);
	ReferenceFrame->ResetPose(WorldRot);
	Jetpack->ResetFuel();
	if (UOrbitalMovementComponent* Move = GetOrbitalMovement())
	{
		Move->ClearAtmosphereForce();
		Move->StopMovementImmediately();
	}
	RefreshOrbitalFrameAfterTeleport();
	SyncCameraAndBodyTransform(true);
}

void AOrbitalCharacter::ToggleInertialDampeners()
{
	if (UOrbitalMovementComponent* Move = GetOrbitalMovement())
	{
		Move->SetInertialDampeners(!Move->AreInertialDampenersEnabled());
	}
}

void AOrbitalCharacter::ToggleTargetLock()
{
	EnsureStageBinding();
	Targeting->ToggleTargetLock(StageActor.Get(), GetFirstPersonCameraComponent(), GetReferenceBodyIndex());
}

void AOrbitalCharacter::SetLockedTargetIndex(int32 InTargetIndex)
{
	EnsureStageBinding();
	Targeting->SetLockedTargetIndex(StageActor.Get(), InTargetIndex);
}

void AOrbitalCharacter::OnThrowBombPressed()
{
	ThrowSeismicBomb(false);
}

AOrbitalSeismicBomb* AOrbitalCharacter::ThrowSeismicBomb(bool bBypassInputLock)
{
	if (IsPiloting() || BombCooldown > 0.f) return nullptr;
	if (!bBypassInputLock)
	{
		if (const APlayerController* PC = GetController<APlayerController>())
		{
			if (PC->bShowMouseCursor || PC->IsMoveInputIgnored()) return nullptr;
		}
	}
	UWorld* World = GetWorld();
	UCameraComponent* Cam = GetFirstPersonCameraComponent();
	if (!World || !Cam) return nullptr;

	EnsureStageBinding();
	const FVector CamLoc = Cam->GetComponentLocation();
	const FVector Fwd = GetViewQuat().GetForwardVector();
	const FVector Up = GetViewQuat().GetUpVector();
	const FVector SpawnLoc = CamLoc + Fwd * 90.0 - Up * 16.0;
	const FVector BaseVel = GetOrbitalMovement() ? GetOrbitalMovement()->Velocity : FVector::ZeroVector;
	const FVector RelVel = BaseVel + Fwd * 1550.0 + Up * 260.0;

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AOrbitalSeismicBomb* Bomb = World->SpawnActor<AOrbitalSeismicBomb>(SpawnLoc, GetViewQuat().Rotator(), Params);
	if (!Bomb) return nullptr;

	Bomb->Launch(StageActor.Get(), this, GetReferenceBodyIndex(), SpawnLoc, RelVel);
	BombCooldown = 1.0f;
	return Bomb;
}

float AOrbitalCharacter::GetDisplaySpeedCmPerSec() const
{
	const UOrbitalMovementComponent* Move = GetOrbitalMovement();
	if (!Move)
	{
		return 0.f;
	}
	if (IsInZeroG() && GetReferenceBodyIndex() == INDEX_NONE && GetLockedTargetIndex() != INDEX_NONE)
	{
		return (Move->Velocity - GetLockedTargetVelocity()).Size();
	}
	return Move->Velocity.Size();
}

AActor* AOrbitalCharacter::GetMuzzleVFXFrame() const
{
	const AOrbitalStageActor* Stage = StageActor.Get();
	return Stage && IsReferenceCoRotating() ? Stage->GetBodyHostActor(GetReferenceBodyIndex()) : nullptr;
}

FVector AOrbitalCharacter::GetProjectileInertialVelocity() const
{
	const AOrbitalStageActor* Stage = StageActor.Get();
	const int32 RefBody = GetReferenceBodyIndex();
	if (Stage && RefBody != INDEX_NONE)
	{
		return Stage->GetBodyVelocityAt(RefBody, GetActorLocation(), IsReferenceCoRotating());
	}
	return FVector::ZeroVector;
}

void AOrbitalCharacter::RefreshOrbitalFrameAfterTeleport()
{
	Jetpack->ClearCalderaWell();
	EnsureStageBinding();
	if (UOrbitalMovementComponent* Move = GetOrbitalMovement())
	{
		ReferenceFrame->RefreshAfterTeleport(*this, StageActor.Get(), *Move, true);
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
	ReferenceFrame->ApplyLookDelta(*this, YawDeg, PitchDeg, RollDeg);
	SyncCameraAndBodyTransform();
}

void AOrbitalCharacter::DoMove(float Right, float Forward)
{
	PendingMoveRight = FMath::Clamp(Right, -1.f, 1.f);
	PendingMoveForward = FMath::Clamp(Forward, -1.f, 1.f);

	if (!IsInZeroG() && GetController())
	{
		AddMovementInput(GetBodyQuat().GetRightVector(), PendingMoveRight);
		AddMovementInput(GetBodyQuat().GetForwardVector(), PendingMoveForward);
	}
}

void AOrbitalCharacter::DoJumpStart()
{
	bJumpHeld = true;
	if (!IsInZeroG())
	{
		Jump();
	}
}

void AOrbitalCharacter::DoJumpEnd()
{
	bJumpHeld = false;
	if (!IsInZeroG())
	{
		StopJumping();
	}
}

void AOrbitalCharacter::AddWeaponRecoil(float Recoil)
{
	Super::AddWeaponRecoil(Recoil);

	if (IsInZeroG())
	{
		if (UOrbitalMovementComponent* Move = GetOrbitalMovement())
		{
			Move->AddZeroGImpulse(-GetViewQuat().GetForwardVector() * 48.f);
		}
	}
}

void AOrbitalCharacter::PreMovementOrbitalStep(float DeltaSeconds)
{
	// Tick order between the character actor and its movement component is not guaranteed; keying off the frame
	// counter keeps the co-rotating carry / gravity / thruster update at exactly one pass per frame.
	if (LastOrbitalStepFrame == GFrameCounter)
	{
		return;
	}
	LastOrbitalStepFrame = GFrameCounter;

	EnsureStageBinding();
	AOrbitalStageActor* Stage = StageActor.Get();
	Jetpack->UpdateSolarHazard(*this, Stage, DeltaSeconds);

	if (UOrbitalMovementComponent* Move = GetOrbitalMovement())
	{
		FOrbitalGravitySample Sample;
		ReferenceFrame->UpdateReferenceFrame(*this, Stage, *Move, Targeting.Get(), DeltaSeconds, Sample);
		// Apply gravity to both on-foot players and piloted Skiffs.
		ReferenceFrame->UpdateGravityZone(*this, *Move, Sample, false);
		ReferenceFrame->UpdateOrientation(*this, Jetpack.Get(), DeltaSeconds);
		Jetpack->UpdateThrustersAndFuel(*this, *Move, GetController<APlayerController>(),
			PendingMoveForward, PendingMoveRight, bJumpHeld, DeltaSeconds);
	}
	SyncCameraAndBodyTransform(false);
}

void AOrbitalCharacter::Tick(float DeltaSeconds)
{
	BombCooldown = FMath::Max(0.f, BombCooldown - DeltaSeconds);
	PreMovementOrbitalStep(DeltaSeconds);
	Super::Tick(DeltaSeconds);
	SyncCameraAndBodyTransform(false);

	PendingMoveForward = 0.f;
	PendingMoveRight = 0.f;
}

void AOrbitalCharacter::UpdateMovementFeedback(float DeltaSeconds)
{
	if (const APlayerController* PC = GetController<APlayerController>())
	{
		const bool bShiftDown = PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift);
		const bool bBlocked = PC->IsMoveInputIgnored() || PC->bShowMouseCursor;
		const bool bWantSprint = !IsInZeroG() && bShiftDown && !bBlocked;
		if (bSprinting != bWantSprint)
		{
			bSprinting = bWantSprint;
			if (UCharacterMovementComponent* Move = GetCharacterMovement())
			{
				Move->MaxWalkSpeed = (bSprinting ? SprintSpeed : WalkSpeed) * MoveSpeedMultiplier;
			}
		}
	}

	if (UCameraComponent* Cam = GetFirstPersonCameraComponent())
	{
		float TargetFOV = BaseFOV;
		if (IsPiloting())
		{
			TargetFOV = 100.f;
		}
		else if (IsInZeroG() && IsBoostActive())
		{
			TargetFOV = (GetReferenceBodyIndex() == INDEX_NONE) ? 110.f : 104.f;
		}
		else if (!IsInZeroG() && bSprinting && GetVelocity().SizeSquared() > FMath::Square(200.f))
		{
			TargetFOV = SprintFOV;
		}
		Cam->SetFieldOfView(FMath::FInterpTo(Cam->FieldOfView, TargetFOV, DeltaSeconds, 10.f));
	}
}

void AOrbitalCharacter::SyncCameraAndBodyTransform(bool bTeleport)
{
	const ETeleportType TeleportMode = bTeleport ? ETeleportType::TeleportPhysics : ETeleportType::None;
	SetActorRotation(GetBodyQuat(), TeleportMode);
	if (UCameraComponent* Cam = GetFirstPersonCameraComponent())
	{
		if (const auto* Ship = GetPilotedSkiff())
		{
			Cam->SetRelativeLocation(Ship->GetPilotEyeOffset() + GetOrbitalMovement()->GetSkiffSeatOffset());
		}
		Cam->SetWorldRotation(GetViewQuat(), false, nullptr, TeleportMode);
	}
	if (APlayerController* PC = GetController<APlayerController>())
	{
		PC->SetControlRotation(GetViewQuat().Rotator());
	}
}

#if !UE_BUILD_SHIPPING
void AOrbitalCharacter::SetSmokeControlOverride(
	bool bEnable, const FVector& InLocalThrust, bool bInBoost, bool bInBrake, float InRollInput)
{
	Jetpack->SetSmokeControlOverride(bEnable, InLocalThrust, bInBoost, bInBrake, InRollInput);
}

void AOrbitalCharacter::SetSmokeViewDirection(const FVector& WorldDir)
{
	ReferenceFrame->SetSmokeViewDirection(*this, WorldDir);
	SyncCameraAndBodyTransform(true);
}

void AOrbitalCharacter::SetSmokeJumpHeld(bool bHeld)
{
	if (bHeld)
	{
		DoJumpStart();
	}
	else
	{
		DoJumpEnd();
	}
}
#endif
