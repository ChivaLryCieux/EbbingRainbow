#include "Sanctum/Combat/SanctumEnemy.h"
#include "Audio/ERCombatAudio.h"
#include "Sanctum/Combat/SanctumDroneExhaust.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

void ASanctumDrone::SetFlightActive(bool bActive)
{
	if (BodySphere->IsSimulatingPhysics() == bActive) return;
	// Map, reward and entry screens suspend combat. Don't let gravity run on its own.
	BodySphere->SetSimulatePhysics(bActive);
	if (bActive)
	{
		BodySphere->WakeRigidBody();
	}
	else
	{
		CancelVolley();
	}
}

void ASanctumDrone::CancelVolley()
{
	if (bTelegraphing || !PendingShots.IsEmpty() || BurstElapsed >= 0.f)
	{
		HideWeaponEffects();
		bBraking = false;
		bTelegraphing = false;
		BurstElapsed = -1.f;
		PendingShots.Reset();
		AttackCooldown = FMath::Max(AttackCooldown, .55f);
	}
}

float ASanctumDrone::GetFlightDamage() const
{
	const float HullLoss = 1.f - HP / MaxHP;
	return FMath::Clamp(FMath::Max(HullLoss - .13f, .82f * FMath::Max(LeftDamage, RightDamage)) * 1.2f, 0.f, 1.f);
}

void ASanctumDrone::DamageFlight(float Amount, const FVector& Direction, const FHitResult* Hit)
{
	const FVector Center = GetActorLocation();
	const float Radius = GetBodyRadius();
	const FVector Offset = Hit && Hit->bBlockingHit
		? (Hit->ImpactPoint - Center).GetClampedToMaxSize(Radius)
		: -Direction * Radius;
	const FVector Local = GetActorQuat().UnrotateVector(Offset) / Radius;
	const float Side = FMath::Clamp(float(Local.Y), -1.f, 1.f);
	const float Loss = FMath::Min(1.f, Amount / MaxHP);
	const float WingHit = FMath::GetMappedRangeValueClamped(FVector2f(.22f, .78f), FVector2f(0, 1), FMath::Abs(Side));
	float& Motor = Side < 0.f ? LeftDamage : RightDamage;
	const float Before = Motor;
	Motor = FMath::Min(1.f, Motor + Loss * WingHit * 2.8f);
	const bool bMotorFailed = Before < .75f && Motor >= .75f;
	Shock = FMath::Min(1.f, Shock + Loss * (2.1f + WingHit));
	if (bMotorFailed || Shock >= .8f)
	{
		RecoveryTime = FMath::Max(RecoveryTime, bMotorFailed ? .82f : .4f);
		CancelVolley();
	}
	// An unseen shooter gives a bearing, not a live reference to the pawn.
	LastSighting = Center - Direction * 1450.f;

	// Switch to the wreck's collision shape before applying the killing round.
	// Otherwise the subsequent velocity reset can swallow the last impulse.
	if (HP <= 0.f) EnterRagdoll(Direction);
	if (BodySphere->IsSimulatingPhysics())
	{
		// 24 damage delivers 165.6 N*s. Limit only added momentum along the
		// shot axis so bursts can't launch the drone across the whole room.
		const float SpeedAlongShot = BodySphere->GetPhysicsLinearVelocity().Dot(Direction);
		const float Headroom = FMath::Max(0.f, 1050.f - SpeedAlongShot);
		const float Momentum = FMath::Min3(Amount * 690.f, 23000.f, Headroom * BodySphere->GetMass());
		BodySphere->AddImpulseAtLocation(Direction * Momentum, Center + Offset);
		ImpactRelease = FMath::Max(ImpactRelease, FMath::Min(1.f, Amount / 24.f));
	}

	const float WorstSide = LeftDamage > RightDamage ? -1.f : 1.f;
	VentOffset = FMath::Max(LeftDamage, RightDamage) > .1f
		? FVector(-.18f, .66f * WorstSide, .18f) * Radius
		: FVector(Local.X * .55f, Local.Y * .55f, .32f) * Radius;

	if (!Exhaust && ExhaustMaterial && GetNetMode() != NM_DedicatedServer)
	{
		Exhaust = NewObject<USanctumDroneExhaust>(this);
		Exhaust->SetMaterial(0, ExhaustMaterial);
		Exhaust->RegisterComponent();
	}
	if (Exhaust)
	{
		Exhaust->Strike(Center + Offset, Offset.GetSafeNormal(), HP <= 0.f);
	}
	if (HP > 0.f)
	{
		if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
		{
			const float Pitch = Kind == EDroneKind::Concept ? 1.07f : .78f;
			Audio->PlaySFXAtLocation(bMotorFailed ? ESanctumSFX::DroneStall : ESanctumSFX::DroneImpact,
				Center + Offset, bMotorFailed ? .93f : .62f, Pitch + .07f * Side);
		}
	}
}

void ASanctumDrone::UpdateExhaust(float Dt)
{
	if (!Exhaust) return;
	const float Smoke = bDead ? FMath::Clamp((DeathTimer - 4.f) / 2.f, 0.f, 1.f) : GetFlightDamage();
	Exhaust->Advance(Dt, GetActorTransform().TransformPosition(VentOffset), BodySphere->GetPhysicsLinearVelocity(), Smoke);
}

void ASanctumDrone::FlyWithThrust(float Dt, FVector DesiredVelocity, float Yaw, float FloorZ, float CeilingZ)
{
	const float Damage = GetFlightDamage();
	const float Time = GetWorld()->GetTimeSeconds();
	const float Phase = Time * 4.3f + HoverPhase;
	const float Surge = FMath::Sin(Phase) * .62f + FMath::Sin(Phase * 2.27f) * .38f;
	const float Stall = FMath::Square(FMath::Max(0.f, FMath::Sin(Phase * .76f))) * Damage;
	const FVector Pos = GetActorLocation();
	Velocity = BodySphere->GetPhysicsLinearVelocity();
	Shock *= FMath::Exp(-3.2f * Dt);
	// Let Chaos carry the hit for ~55 ms, then blend the stabilizers back in
	// over 105 ms. Gravity and the two damaged motors remain live throughout.
	const float Control = 1.f - .94f * FMath::SmoothStep(0.f, .65f, ImpactRelease);
	ImpactRelease = FMath::Max(0.f, ImpactRelease - Dt / .16f);

	// Brake before the room perimeter even when chasing a target through a doorway.
	const float Span = FMath::Max(400.f, RoomHalf - 340.f);
	const FVector LookAhead = Pos + Velocity * .38f;
	const FQuat Basis = OrbitHost.IsValid() ? OrbitHost->GetActorQuat() : FQuat::Identity;
	const FVector LocalLookAhead = Basis.UnrotateVector(LookAhead - RoomCenter);
	const FVector Safe = RoomCenter + Basis.RotateVector(LocalLookAhead.BoundToBox(
		FVector(-Span, -Span, FloorZ - RoomCenter.Z),
		FVector(Span, Span, CeilingZ - RoomCenter.Z)));
	DesiredVelocity *= 1.f - .32f * Damage;
	DesiredVelocity.Z += 32.f * FMath::Sin(Time * 2.4f + HoverPhase) + 100.f * Damage * Surge;
	DesiredVelocity += ((Safe - LookAhead) * 4.5f).GetClampedToMaxSize(950.f);

	const bool bLight = Kind == EDroneKind::Concept;
	const bool bAnchored = bTelegraphing || BurstElapsed >= 0.f;
	if (bAnchored)
	{
		DesiredVelocity = ((HoverAnchor - Pos) * 4.f).GetClampedToMaxSize(290.f);
	}
	const float Response = (bAnchored ? 12.f : (bLight ? 4.3f : 3.5f)) * (1.f - .48f * Shock);
	const FVector Accel = ((DesiredVelocity - Velocity) * Response).GetClampedToMaxSize(bLight ? 1550.f : 1250.f) * Control;
	const float Gravity = -GetWorld()->GetGravityZ();
	const float Lift = FMath::Clamp(Gravity + float(Accel.Z), 0.f, Gravity * 2.15f)
		* (1.f - .58f * Shock - .29f * Stall);
	const FVector Up = GetActorUpVector();
	const FVector Arm = GetActorRightVector() * (GetBodyRadius() * .73f);
	const FVector Thrust = Up * (.5f * Lift * BodySphere->GetMass());
	// A damaged motor cuts in and out. Its opposite keeps lifting, inducing a real roll.
	const float Dropout = .26f + .62f * (.5f + .5f * Surge);
	BodySphere->AddForceAtLocation(Thrust * (1.f - LeftDamage * Dropout), Pos - Arm);
	BodySphere->AddForceAtLocation(Thrust * (1.f - RightDamage * Dropout), Pos + Arm);
	BodySphere->AddForce(FVector(Accel.X, Accel.Y, 0) * .78f, NAME_None, true);
	if (bAnchored)
	{
		// Counter the lateral thrust of a pitched emitter without pinning the rigid body.
		BodySphere->AddForce((FVector::UpVector - Up) * Lift * Control, NAME_None, true);
	}

	// Damped attitude controller in world space. Never overwrite the simulated pose.
	const FVector Local = FRotator(0, Yaw, 0).UnrotateVector(Accel);
	const bool bFaceTarget = Kind == EDroneKind::SciFi && bTelegraphing;
	const float Pitch = bFaceTarget ? FMath::Clamp(float((LockedAim - Pos).Rotation().Pitch), -42.f, 42.f)
		: FMath::Clamp(float(-Local.X * .013), -16.f, 16.f) + Damage * Surge * 10.f;
	const float Roll = FMath::Clamp(float(Local.Y * .017), -21.f, 21.f) + Damage * FMath::Sin(Phase) * 11.f;
	FQuat Error = FRotator(Pitch, Yaw, Roll).Quaternion() * GetActorQuat().Inverse();
	Error.EnforceShortestArcWith(FQuat::Identity);
	const FVector Omega = BodySphere->GetPhysicsAngularVelocityInRadians();
	const float Frequency = (bLight ? 7.4f : 6.f) * (1.f - .37f * Shock - .24f * Damage);
	// Limit commanded yaw rate separately from external impulses and roll recovery.
	const float MaxYawRate = (bLight ? 3.4f : 2.25f) * (1.f - .55f * Shock);
	FVector TargetRate = Error.ToRotationVector() * (Frequency / 1.48f);
	TargetRate.Z = FMath::Clamp(TargetRate.Z, -MaxYawRate, MaxYawRate);
	const FVector Torque = (TargetRate - Omega) * (1.48f * Frequency);
	BodySphere->AddTorqueInRadians(Torque.GetClampedToMaxSize(38.f) * Control, NAME_None, true);
}
