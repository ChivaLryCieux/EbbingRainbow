#include "Orbital/OrbitalCharacter.h"
#include "Campaign/ERLayerGameModeBase.h"
#include "Campaign/ERRunSubsystem.h"
#include "Orbital/OrbitalAudio.h"
#include "Orbital/OrbitalGameMode.h"
#include "Orbital/OrbitalGravitySubsystem.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Orbital/OrbitalMovementComponent.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "Orbital/OrbitalSkiff.h"
#include "Sanctum/SanctumRifle.h"
#include "Orbital/OrbitalSolarSystem.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

AOrbitalCharacter::AOrbitalCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UOrbitalMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;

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

	BodyQuat = GetActorQuat().GetNormalized();
	ViewQuat = BodyQuat;
	GravityLocalPitch = 0.f;
	SpawnHomeLocation = GetActorLocation();
	SpawnHomeRotation = BodyQuat;

	RefreshOrbitalFrameAfterTeleport();
	SyncCameraAndBodyTransform(true);
}

void AOrbitalCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (PlayerInputComponent)
	{
		PlayerInputComponent->BindKey(EKeys::V, IE_Pressed, this, &AOrbitalCharacter::ToggleInertialDampeners);
		PlayerInputComponent->BindKey(EKeys::B, IE_Pressed, this, &AOrbitalCharacter::RecallToStartBay);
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
	Skiff.Park(Stage ? Stage->GetBodyHostActor(ReferenceBodyIndex) : nullptr);
	PilotedSkiff.Reset();
	GetFirstPersonCameraComponent()->SetRelativeLocation(StandingCameraOffset);
	SetActorHiddenInGame(false);
	if (auto* Rifle = GetSanctumRifle()) Rifle->SetActorHiddenInGame(false);
	auto* Move = GetOrbitalMovement();
	Move->StopMovementImmediately();
	Move->SetInertialDampeners(bSuitDampeners);
	Move->SetMatchTargetVelocity(false, FVector::ZeroVector);
	Move->EnterZeroG();
	RollAngularVel = 0.f;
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
		LeaveSeat(Skiff);
		SetActorLocation(Exit, false, nullptr, ETeleportType::TeleportPhysics);
		RefreshOrbitalFrameAfterTeleport();
	}
	else
	{
		if (!Skiff.CanBoard(*this)) return false;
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
		Eye->SetRelativeLocation(FVector(-13., 0., 56.));
		bInZeroG = true;
		ActiveZone.Reset();
		ActiveGravityDir = FVector::ZeroVector;
		ActiveGravityScale = ActiveSurfaceAltitude = 0.f;
		GravityLocalPitch = RollAngularVel = AirborneHoldTime = 0.f;
		BodyQuat = ViewQuat = Skiff.GetActorQuat();
		SetActorLocationAndRotation(Skiff.GetActorLocation(), BodyQuat, false, nullptr, ETeleportType::TeleportPhysics);
		Skiff.Board(*this);
		RefreshOrbitalFrameAfterTeleport();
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
	BodyQuat = WorldRot;
	ViewQuat = WorldRot;
	GravityLocalPitch = 0.f;
	RollAngularVel = 0.f;
	JetpackFuel = 1.0f;
	if (UOrbitalMovementComponent* Move = GetOrbitalMovement())
	{
		Move->StopMovementImmediately();
	}
	RefreshOrbitalFrameAfterTeleport();
	SyncCameraAndBodyTransform(true);
}

void AOrbitalCharacter::ToggleInertialDampeners()
{
	if (UOrbitalMovementComponent* Move = GetOrbitalMovement())
	{
		const bool bNext = !Move->AreInertialDampenersEnabled();
		Move->SetInertialDampeners(bNext);
	}
}

void AOrbitalCharacter::ToggleTargetLock()
{
	EnsureStageBinding();
	AOrbitalStageActor* Stage = StageActor.Get();
	const UCameraComponent* Cam = GetFirstPersonCameraComponent();
	if (!Stage || !Cam)
	{
		LockedTargetIndex = INDEX_NONE;
		return;
	}

	const FVector CamLoc = Cam->GetComponentLocation();
	const FVector CamFwd = Cam->GetForwardVector();
	const float MinDot = FMath::Cos(FMath::DegreesToRadians(20.f));

	int32 BestIdx = INDEX_NONE;
	float BestDot = MinDot;

	const TArray<FOrbitalBodyRuntime>& Bodies = Stage->GetBodies();
	for (int32 I = 0; I < Bodies.Num(); ++I)
	{
		if (I == ReferenceBodyIndex)
		{
			continue;
		}
		const FVector ToTarget = (Bodies[I].CurrTransform.GetLocation() - CamLoc).GetSafeNormal();
		const float Dot = FVector::DotProduct(CamFwd, ToTarget);
		if (Dot > BestDot)
		{
			BestDot = Dot;
			BestIdx = I;
		}
	}

	if (Stage->GetSunActor())
	{
		const FVector ToSun = (Stage->GetSunLocation() - CamLoc).GetSafeNormal();
		const float Dot = FVector::DotProduct(CamFwd, ToSun);
		if (Dot > BestDot)
		{
			BestDot = Dot;
			BestIdx = Bodies.Num(); // Sun index
		}
	}

	if (BestIdx == LockedTargetIndex)
	{
		LockedTargetIndex = INDEX_NONE;
	}
	else
	{
		LockedTargetIndex = BestIdx;
	}
}

void AOrbitalCharacter::SetLockedTargetIndex(int32 InTargetIndex)
{
	EnsureStageBinding();
	const AOrbitalStageActor* Stage = StageActor.Get();
	const int32 MaxIdx = Stage ? Stage->GetBodies().Num() : -1;
	LockedTargetIndex = (InTargetIndex >= 0 && InTargetIndex <= MaxIdx) ? InTargetIndex : INDEX_NONE;
}

FVector AOrbitalCharacter::GetLockedTargetWorldLocation() const
{
	const AOrbitalStageActor* Stage = StageActor.Get();
	if (!Stage || LockedTargetIndex < 0)
	{
		return FVector::ZeroVector;
	}
	if (const FOrbitalBodyRuntime* Body = Stage->GetBody(LockedTargetIndex))
	{
		return Body->CurrTransform.GetLocation();
	}
	if (LockedTargetIndex == Stage->GetBodies().Num())
	{
		return Stage->GetSunLocation();
	}
	return FVector::ZeroVector;
}

FVector AOrbitalCharacter::GetLockedTargetVelocity() const
{
	const AOrbitalStageActor* Stage = StageActor.Get();
	if (!Stage || LockedTargetIndex < 0)
	{
		return FVector::ZeroVector;
	}
	if (const FOrbitalBodyRuntime* Body = Stage->GetBody(LockedTargetIndex))
	{
		return Body->LinearVelocity;
	}
	return FVector::ZeroVector;
}

FLinearColor AOrbitalCharacter::GetLockedTargetAccent() const
{
	const AOrbitalStageActor* Stage = StageActor.Get();
	if (!Stage || LockedTargetIndex < 0)
	{
		return FLinearColor(0.18f, 0.85f, 1.0f);
	}
	if (const FOrbitalBodyRuntime* Body = Stage->GetBody(LockedTargetIndex))
	{
		return Body->AccentColor;
	}
	if (const AOrbitalSunActor* Sun = Stage->GetSunActor())
	{
		return Sun->SunColor;
	}
	return FLinearColor(1.0f, 0.62f, 0.16f);
}

FString AOrbitalCharacter::GetLockedTargetLabel() const
{
	const AOrbitalStageActor* Stage = StageActor.Get();
	if (!Stage || LockedTargetIndex < 0)
	{
		return FString();
	}
	if (const FOrbitalBodyRuntime* Body = Stage->GetBody(LockedTargetIndex))
	{
		return Body->Label;
	}
	return TEXT("Sol");
}

float AOrbitalCharacter::GetDisplaySpeedCmPerSec() const
{
	const UOrbitalMovementComponent* Move = GetOrbitalMovement();
	if (!Move)
	{
		return 0.f;
	}
	if (bInZeroG && ReferenceBodyIndex == INDEX_NONE && LockedTargetIndex != INDEX_NONE)
	{
		return (Move->Velocity - GetLockedTargetVelocity()).Size();
	}
	return Move->Velocity.Size();
}

FVector AOrbitalCharacter::GetProjectileInertialVelocity() const
{
	const AOrbitalStageActor* Stage = StageActor.Get();
	if (Stage && ReferenceBodyIndex != INDEX_NONE)
	{
		return Stage->GetBodyVelocityAt(ReferenceBodyIndex, GetActorLocation(), bRefCoRotating);
	}
	return FVector::ZeroVector;
}

void AOrbitalCharacter::RefreshOrbitalFrameAfterTeleport()
{
	EnsureStageBinding();
	AOrbitalStageActor* Stage = StageActor.Get();
	UOrbitalMovementComponent* Move = GetOrbitalMovement();
	if (!Move) return;
	FOrbitalGravitySample Sample;
	if (!Stage)
	{
		ReferenceBodyIndex = INDEX_NONE;
		bRefCoRotating = false;
		if (const auto* Gravity = UOrbitalGravitySubsystem::Get(this)) Gravity->SampleGravity(GetActorLocation(), Sample);
	}
	else
	{
		ReferenceBodyIndex = Stage->FindReferenceBody(GetActorLocation(), INDEX_NONE, bRefCoRotating, &Sample);
	}
	Move->SetSuppressBuiltInBaseMovement(ReferenceBodyIndex != INDEX_NONE);
	Move->SyncSavedBaseTransform();
	if (!IsPiloting()) UpdateGravityZone(Sample, true);
}

void AOrbitalCharacter::UpdateOrbitalReferenceFrame(float DeltaSeconds, FOrbitalGravitySample& Sample)
{
	EnsureStageBinding();
	AOrbitalStageActor* Stage = StageActor.Get();
	UOrbitalMovementComponent* Move = GetOrbitalMovement();
	if (!Stage || !Move)
	{
		if (const auto* Gravity = UOrbitalGravitySubsystem::Get(this)) Gravity->SampleGravity(GetActorLocation(), Sample);
		return;
	}

	// Guard against external teleports (smoke tests or recall) so we never carry by the old body's delta.
	if (ReferenceBodyIndex != INDEX_NONE)
	{
		const FOrbitalBodyRuntime* PrevBody = Stage->GetBody(ReferenceBodyIndex);
		if (!PrevBody || !PrevBody->ContainsReferencePoint(GetActorLocation(), 12000.f, true))
		{
			ReferenceBodyIndex = Stage->FindReferenceBody(GetActorLocation(), INDEX_NONE, bRefCoRotating, &Sample);
			Move->SetSuppressBuiltInBaseMovement(ReferenceBodyIndex != INDEX_NONE);
			Move->SyncSavedBaseTransform();
			return;
		}
	}

	if (ReferenceBodyIndex != INDEX_NONE && DeltaSeconds > 0.f)
	{
		if (const FOrbitalBodyRuntime* Body = Stage->GetBody(ReferenceBodyIndex))
		{
			const FTransform& PrevT = Body->PrevTransform;
			const FTransform& CurrT = Body->CurrTransform;
			if (!CurrT.Equals(PrevT, 1e-4f))
			{
				FVector NewLoc = GetActorLocation() + (CurrT.GetLocation() - PrevT.GetLocation());
				if (bRefCoRotating)
				{
					NewLoc = CurrT.TransformPosition(PrevT.InverseTransformPosition(GetActorLocation()));
					const FQuat DeltaQuat = (CurrT.GetRotation() * PrevT.GetRotation().Inverse()).GetNormalized();
					BodyQuat = (DeltaQuat * BodyQuat).GetNormalized();
					ViewQuat = (DeltaQuat * ViewQuat).GetNormalized();
					Move->Velocity = DeltaQuat.RotateVector(Move->Velocity);
				}
				// Preserve PreviousLocalToWorld on the camera and viewmodel across continuous co-orbital carry.
				SetActorLocation(NewLoc, false, nullptr, ETeleportType::None);
				Move->SyncSavedBaseTransform();
			}
		}
	}

	bool bNextCoRotate = false;
	const int32 NextBody = Stage->FindReferenceBody(GetActorLocation(), ReferenceBodyIndex, bNextCoRotate, &Sample);
	if (NextBody != ReferenceBodyIndex || bNextCoRotate != bRefCoRotating)
	{
		const FVector Loc = GetActorLocation();
		const FVector OldFrameVel = Stage->GetBodyVelocityAt(ReferenceBodyIndex, Loc, bRefCoRotating);
		const FVector NewFrameVel = Stage->GetBodyVelocityAt(NextBody, Loc, bNextCoRotate);
		Move->Velocity = (Move->Velocity + OldFrameVel) - NewFrameVel;

		ReferenceBodyIndex = NextBody;
		bRefCoRotating = bNextCoRotate;
		Move->SetSuppressBuiltInBaseMovement(ReferenceBodyIndex != INDEX_NONE);
		Move->SyncSavedBaseTransform();

		if (ReferenceBodyIndex != INDEX_NONE && LockedTargetIndex == ReferenceBodyIndex)
		{
			LockedTargetIndex = INDEX_NONE;
		}
	}
}

void AOrbitalCharacter::UpdateSolarHazard(float DeltaSeconds)
{
	SunScorchCooldown = FMath::Max(0.f, SunScorchCooldown - DeltaSeconds);
	AOrbitalStageActor* Stage = StageActor.Get();
	if (!Stage)
	{
		SunHeatAlpha = 0.f;
		return;
	}
	const AOrbitalSunActor* Sun = Stage->GetSunActor();
	if (!Sun)
	{
		SunHeatAlpha = 0.f;
		return;
	}

	const FVector SunLoc = Sun->GetActorLocation();
	SunHeatAlpha = Sun->GetHeatAlphaAtLocation(GetActorLocation());

	const float Dist = FVector::Dist(GetActorLocation(), SunLoc);
	const float SafeMinDist = Sun->SunRadius + 2400.f;
	if (Dist < SafeMinDist)
	{
		const FVector OutDir = (GetActorLocation() - SunLoc).GetSafeNormal(1e-4f, FVector::UpVector);
		SetActorLocation(SunLoc + OutDir * SafeMinDist, false, nullptr, ETeleportType::TeleportPhysics);
		if (UOrbitalMovementComponent* Move = GetOrbitalMovement())
		{
			Move->Velocity = OutDir * 2400.f;
		}
		if (SunScorchCooldown <= 0.f)
		{
			SunScorchCooldown = 0.65f;
			FPointDamageEvent Dmg(12.f, FHitResult(), -OutDir, nullptr);
			TakeDamage(12.f, Dmg, nullptr, const_cast<AOrbitalSunActor*>(Sun));
		}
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
		const FQuat Next = (ViewQuat * DeltaYaw * DeltaPitch * DeltaRoll).GetNormalized();
		if (auto* Ship = GetPilotedSkiff())
		{
			if (!Next.Equals(ViewQuat) && Ship->AllowsAttitude(Next)) BodyQuat = ViewQuat = Next;
		}
		else ViewQuat = Next;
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

void AOrbitalCharacter::PreMovementOrbitalStep(float DeltaSeconds)
{
	// Tick order between the character actor and its movement component is not guaranteed; keying off the frame
	// counter keeps the co-rotating carry / gravity / thruster update at exactly one pass per frame.
	if (LastOrbitalStepFrame == GFrameCounter)
	{
		return;
	}
	LastOrbitalStepFrame = GFrameCounter;

	UpdateSolarHazard(DeltaSeconds);
	FOrbitalGravitySample Sample;
	UpdateOrbitalReferenceFrame(DeltaSeconds, Sample);
	// The skiff counteracts local gravity, retaining orbital carry and frame changes.
	if (!IsPiloting()) UpdateGravityZone(Sample, false);
	UpdateOrientation(DeltaSeconds);
	UpdateThrustersAndFuel(DeltaSeconds);
	SyncCameraAndBodyTransform(false);
}

void AOrbitalCharacter::Tick(float DeltaSeconds)
{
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
		const bool bWantSprint = !bInZeroG && bShiftDown && !bBlocked;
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
		else if (bInZeroG && bBoostActive)
		{
			TargetFOV = (ReferenceBodyIndex == INDEX_NONE) ? 110.f : 104.f;
		}
		else if (!bInZeroG && bSprinting && GetVelocity().SizeSquared() > FMath::Square(200.f))
		{
			TargetFOV = SprintFOV;
		}
		Cam->SetFieldOfView(FMath::FInterpTo(Cam->FieldOfView, TargetFOV, DeltaSeconds, 10.f));
	}
}

void AOrbitalCharacter::UpdateGravityZone(const FOrbitalGravitySample& Sample, bool bInitialSnap)
{
	UOrbitalMovementComponent* Move = GetOrbitalMovement();
	if (!Move) return;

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
			const FQuat Next = (ViewQuat * FRotator(0.f, 0.f, RollAngularVel * DeltaSeconds).Quaternion()).GetNormalized();
			auto* Ship = GetPilotedSkiff();
			if (!Ship || Ship->AllowsAttitude(Next)) ViewQuat = Next;
		}

		BodyQuat = IsPiloting() ? ViewQuat : FMath::QInterpTo(BodyQuat, ViewQuat, DeltaSeconds, 12.f).GetNormalized();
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
	const bool bDeepSpace = (ReferenceBodyIndex == INDEX_NONE);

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

		const bool bMatchMode = bDeepSpace && LockedTargetIndex != INDEX_NONE;
		const FVector MatchVel = bMatchMode ? GetLockedTargetVelocity() : FVector::ZeroVector;
		Move->SetMatchTargetVelocity(bMatchMode, MatchVel);

		const bool bHasThrust = !ThrustDir.IsNearlyZero(0.01f);
		const bool bHasFuel = IsPiloting() || JetpackFuel > 0.005f;
		const bool bApplyThrust = bHasThrust && bHasFuel;
		const bool bApplyBrake = bBrake && bHasFuel && (Move->Velocity - MatchVel).SizeSquared() > 144.f;

		bThrusterActive = bApplyThrust;
		bBoostActive = bApplyThrust && bBoost;
		bRetroBrakeActive = bApplyBrake;

		if (auto* Ship = GetPilotedSkiff())
		{
			const float Accel = bBoostActive ? (bDeepSpace ? 9500.f : 5300.f) : 2450.f;
			Move->SetZeroGThrustInput(ThrustDir * Accel, bBoostActive, bApplyBrake, bDeepSpace ? 36000.f : 13000.f);
			Ship->SetJets(LocalThrustAxes, bBoostActive);
			if (bApplyThrust || bApplyBrake)
			{
				if (auto* Audio = UOrbitalAudioSubsystem::Get(this))
					Audio->PlayThrusterPulse(bBoostActive ? 1.f : .82f, bBoostActive, bApplyBrake);
			}
			return;
		}
		const float CruiseCap = bDeepSpace ? 16000.f : 4800.f;
		const float AccelMag = bBoostActive ? (bDeepSpace ? 3800.f : 1850.f) : (bDeepSpace ? 1400.f : 940.f);
		const FVector WorldAccel = bApplyThrust ? (ThrustDir * AccelMag) : FVector::ZeroVector;
		Move->SetZeroGThrustInput(WorldAccel, bBoostActive, bApplyBrake, CruiseCap);

		const float FuelMult = (UERRunSubsystem::Get(this))
			? FMath::Max(0.5f, UERRunSubsystem::Get(this)->GetStats().JetpackFuelMult)
			: 1.0f;

		if (bApplyThrust || bApplyBrake)
		{
			const float BaseDrain = bBoostActive ? (bDeepSpace ? 0.075f : 0.12f) : (bApplyThrust ? 0.045f : 0.035f);
			const float DrainRate = BaseDrain / FuelMult;
			JetpackFuel = FMath::Max(0.f, JetpackFuel - DrainRate * DeltaSeconds);
			FuelRegenDelay = 0.75f;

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
				JetpackFuel = FMath::Min(1.0f, JetpackFuel + 0.25f * FuelMult * DeltaSeconds);
			}
		}
	}
	else
	{
		Move->SetMatchTargetVelocity(false, FVector::ZeroVector);
		LocalThrustAxes = FVector::ZeroVector;
		bRetroBrakeActive = false;
		bBoostActive = false;
		bThrusterActive = false;

		const float FuelMult = (UERRunSubsystem::Get(this))
			? FMath::Max(0.5f, UERRunSubsystem::Get(this)->GetStats().JetpackFuelMult)
			: 1.0f;

		const bool bSpaceHeld = PC && !bInputBlocked && PC->IsInputKeyDown(EKeys::SpaceBar);
		if (Move->IsFalling() && (bJumpHeld || bSpaceHeld))
		{
			AirborneHoldTime += DeltaSeconds;
			if (AirborneHoldTime > 0.22f && JetpackFuel > 0.04f)
			{
				const FVector UpVec = -ActiveGravityDir.GetSafeNormal();
				Move->Velocity += UpVec * 1450.f * DeltaSeconds;
				JetpackFuel = FMath::Max(0.f, JetpackFuel - (0.24f / FuelMult) * DeltaSeconds);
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
				JetpackFuel = FMath::Min(1.0f, JetpackFuel + 0.45f * FuelMult * DeltaSeconds);
			}
		}
	}
}

void AOrbitalCharacter::SyncCameraAndBodyTransform(bool bTeleport)
{
	const ETeleportType TeleportMode = bTeleport ? ETeleportType::TeleportPhysics : ETeleportType::None;
	SetActorRotation(BodyQuat, TeleportMode);
	if (UCameraComponent* Cam = GetFirstPersonCameraComponent())
	{
		Cam->SetWorldRotation(ViewQuat, false, nullptr, TeleportMode);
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
	RefreshOrbitalFrameAfterTeleport();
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
