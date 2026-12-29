#include "Orbital/Player/OrbitalPlayerMovementComponent.h"
#include "Orbital/Mode/OrbitalAudio.h"
#include "Orbital/Player/OrbitalCharacter.h"
#include "Orbital/Player/OrbitalSkiff.h"
#include "Orbital/World/OrbitalSceneBuilder.h"

void UOrbitalPlayerMovementComponent::EnterZipline()
{
	PendingZeroGAccel = FVector::ZeroVector;
	PendingZeroGGravityAccel = FVector::ZeroVector;
	bSkiffGrounded = false;
	bBoosting = false;
	bBraking = false;
	ClearAtmosphereForce();
	SetMovementMode(MOVE_Custom, static_cast<uint8>(EOrbitalCustomMoveMode::Zipline));
}

bool UOrbitalPlayerMovementComponent::IsRidingZipline() const
{
	return MovementMode == MOVE_Custom
		&& CustomMovementMode == static_cast<uint8>(EOrbitalCustomMoveMode::Zipline);
}

FVector UOrbitalPlayerMovementComponent::GetSkiffSeatOffset() const
{
	// Critically damped displacement in seat space, without rotating aim.
	const float T = SeatImpactTime / .045f;
	return T < 10.f ? SeatCompression * (T * FMath::Exp(1.f - T)) : FVector::ZeroVector;
}

bool UOrbitalPlayerMovementComponent::IsPilotingSkiff() const
{
	const AOrbitalCharacter* Hero = Cast<AOrbitalCharacter>(GetCharacterOwner());
	return Hero && Hero->IsPiloting();
}

void UOrbitalPlayerMovementComponent::OnEnterZeroG()
{
	SeatCompression = FVector::ZeroVector;
	SkiffImpactAudioCooldown = 0.f;
	bSkiffGrounded = false;
}

void UOrbitalPlayerMovementComponent::OnExitZeroG()
{
	bSkiffGrounded = false;
}

void UOrbitalPlayerMovementComponent::OnClearZeroGGravityAccel()
{
	bSkiffGrounded = false;
}

void UOrbitalPlayerMovementComponent::OnPreMovementStep(float DeltaTime)
{
	if (AOrbitalCharacter* OrbitalChar = Cast<AOrbitalCharacter>(GetCharacterOwner()))
	{
		OrbitalChar->PreMovementOrbitalStep(DeltaTime);
	}
}

bool UOrbitalPlayerMovementComponent::ShouldDisableFallingBraking(bool& bOutDisableLateralFriction) const
{
	bOutDisableLateralFriction = false;
	const AOrbitalCharacter* OrbitalChar = Cast<AOrbitalCharacter>(GetCharacterOwner());
	if (!OrbitalChar)
	{
		return false;
	}
	if (OrbitalChar->IsInRadialArrivalGlide())
	{
		bOutDisableLateralFriction = true;
		return true;
	}
	if (OrbitalChar->GetActiveSurfaceAltitude() < 170.f)
	{
		const AOrbitalStageActor* Stage = OrbitalChar->GetStageActor();
		const FOrbitalBodyRuntime* Body = Stage ? Stage->GetBody(OrbitalChar->GetReferenceBodyIndex()) : nullptr;
		if (Body && Body->BodyKind == EOrbitalBodyKind::Satellite)
		{
			return true;
		}
	}
	return false;
}

float UOrbitalPlayerMovementComponent::GetZeroGCruiseSpeedCap() const
{
	if (IsPilotingSkiff())
	{
		return bBoosting ? ActiveZeroGCruiseCap : 6400.f;
	}
	return Super::GetZeroGCruiseSpeedCap();
}

float UOrbitalPlayerMovementComponent::GetZeroGBrakeDecelRate(float RelSpeed) const
{
	if (IsPilotingSkiff())
	{
		return FMath::Max(12500.f, RelSpeed * 1.25f);
	}
	return Super::GetZeroGBrakeDecelRate(RelSpeed);
}

float UOrbitalPlayerMovementComponent::GetZeroGHardSafetySpeed() const
{
	return IsPilotingSkiff() ? 100000.f : Super::GetZeroGHardSafetySpeed();
}

bool UOrbitalPlayerMovementComponent::ShouldCancelGravityInDampeners(float& OutMaxCancelAccel) const
{
	if (IsPilotingSkiff())
	{
		OutMaxCancelAccel = 2750.f;
		return true;
	}
	return Super::ShouldCancelGravityInDampeners(OutMaxCancelAccel);
}

bool UOrbitalPlayerMovementComponent::ShouldApplyAtmosphereForce() const
{
	// Atmospheric drag and wind act only on the piloted Skiff relative to local air.
	return IsPilotingSkiff() && Super::ShouldApplyAtmosphereForce();
}

void UOrbitalPlayerMovementComponent::PhysCustom(float deltaTime, int32 Iterations)
{
	if (CustomMovementMode == static_cast<uint8>(EOrbitalCustomMoveMode::Zipline))
	{
		return;
	}
	Super::PhysCustom(deltaTime, Iterations);
}

void UOrbitalPlayerMovementComponent::MoveCustomZeroG(
	FVector& InOutDelta,
	const FVector& GravityAccel,
	float DeltaTime,
	bool bHasThrust)
{
	SkiffImpactAudioCooldown = FMath::Max(0.f, SkiffImpactAudioCooldown - DeltaTime);

	const AOrbitalCharacter* Hero = Cast<AOrbitalCharacter>(GetCharacterOwner());
	AOrbitalSkiff* Ship = Hero ? Hero->GetPilotedSkiff() : nullptr;
	if (!Ship)
	{
		bSkiffGrounded = false;
		Super::MoveCustomZeroG(InOutDelta, GravityAccel, DeltaTime, bHasThrust);
		return;
	}

	const bool bHasGravity = !GravityAccel.IsNearlyZero(0.1f);
	FSkiffContactResult Contact;
	const FVector GravityDir = bHasGravity ? GravityAccel.GetSafeNormal() : FVector::ZeroVector;
	const float GravityMag = bHasGravity ? GravityAccel.Size() : 0.f;
	Ship->ResolveFlightTravel(
		InOutDelta, Velocity, GravityDir, GravityMag, DeltaTime,
		bHasThrust, Contact, false);
	bSkiffGrounded = Contact.bGrounded;
	const AOrbitalStageActor* Stage = Hero->GetStageActor();
	Ship->ApplyContact(Contact, GravityAccel, Stage && Hero->IsReferenceCoRotating()
		? Stage->GetBodyHostActor(Hero->GetReferenceBodyIndex()) : nullptr);
	if (Contact.bGrounded)
	{
		SkiffGroundNormal = Contact.GroundNormal;
	}
	SeatImpactTime += DeltaTime;
	if (Contact.bHit && Contact.ImpactSpeed > 220.f && SkiffImpactAudioCooldown <= 0.f)
	{
		if (Contact.ImpactSpeed > 400.f)
		{
			const float Stroke = FMath::Min(2.8f, (Contact.ImpactSpeed - 400.f) * .002f);
			SeatCompression = Ship->GetActorQuat().UnrotateVector(-Contact.ImpactNormal) * Stroke;
			SeatImpactTime = 0.f;
		}
		if (UOrbitalAudioSubsystem* Audio = UOrbitalAudioSubsystem::Get(GetCharacterOwner()))
		{
			Audio->PlayHullImpact(FMath::Clamp(Contact.ImpactSpeed / 1800.f, 0.25f, 1.f));
		}
		SkiffImpactAudioCooldown = 0.22f;
	}

	FHitResult Hit(1.f);
	SafeMoveUpdatedComponent(InOutDelta, UpdatedComponent->GetComponentQuat(), true, Hit);
}
