#include "Orbital/OrbitalReferenceFrameComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Orbital/OrbitalAudio.h"
#include "Orbital/OrbitalCalderaShifter.h"
#include "Orbital/OrbitalCharacter.h"
#include "Orbital/OrbitalGravitySubsystem.h"
#include "Orbital/OrbitalJetpackComponent.h"
#include "Orbital/OrbitalMovementComponent.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "Orbital/OrbitalSkiff.h"
#include "Orbital/OrbitalSolarSystem.h"
#include "Orbital/OrbitalTargetingComponent.h"

UOrbitalReferenceFrameComponent::UOrbitalReferenceFrameComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UOrbitalReferenceFrameComponent::ResetPose(const FQuat& WorldRot)
{
	BodyQuat = WorldRot.GetNormalized();
	ViewQuat = BodyQuat;
	GravityLocalPitch = 0.f;
	RollAngularVel = 0.f;
}

void UOrbitalReferenceFrameComponent::EnterSkiffAttitude(const FQuat& SkiffQuat)
{
	bInZeroG = true;
	ActiveZone.Reset();
	ActiveGravityDir = FVector::ZeroVector;
	ActiveGravityScale = ActiveSurfaceAltitude = 0.f;
	GravityLocalPitch = RollAngularVel = 0.f;
	BodyQuat = ViewQuat = SkiffQuat.GetNormalized();
}

void UOrbitalReferenceFrameComponent::RefreshAfterTeleport(
	AOrbitalCharacter& Owner,
	AOrbitalStageActor* Stage,
	UOrbitalMovementComponent& Move,
	bool bUpdateGravityZone)
{
	FOrbitalGravitySample Sample;
	if (!Stage)
	{
		ReferenceBodyIndex = INDEX_NONE;
		bRefCoRotating = false;
		if (const auto* Gravity = UOrbitalGravitySubsystem::Get(&Owner))
		{
			Gravity->SampleGravity(Owner.GetActorLocation(), Sample);
		}
	}
	else
	{
		ReferenceBodyIndex = Stage->FindReferenceBody(Owner.GetActorLocation(), INDEX_NONE, bRefCoRotating, &Sample);
	}
	bStandingOnMovingSlab = false;
	LastMovingSlabVelWorld = FVector::ZeroVector;
	Move.SetSuppressBuiltInBaseMovement(ReferenceBodyIndex != INDEX_NONE);
	Move.SyncSavedBaseTransform();
	if (bUpdateGravityZone)
	{
		UpdateGravityZone(Owner, Move, Sample, true);
	}
}

void UOrbitalReferenceFrameComponent::UpdateReferenceFrame(
	AOrbitalCharacter& Owner,
	AOrbitalStageActor* Stage,
	UOrbitalMovementComponent& Move,
	UOrbitalTargetingComponent* Targeting,
	float DeltaSeconds,
	FOrbitalGravitySample& OutSample)
{
	if (!Stage)
	{
		if (const auto* Gravity = UOrbitalGravitySubsystem::Get(&Owner))
		{
			Gravity->SampleGravity(Owner.GetActorLocation(), OutSample);
		}
		return;
	}

	// Guard against external teleports (smoke tests or recall) so we never carry by the old body's delta.
	if (ReferenceBodyIndex != INDEX_NONE)
	{
		const FOrbitalBodyRuntime* PrevBody = Stage->GetBody(ReferenceBodyIndex);
		if (!PrevBody || !PrevBody->ContainsReferencePoint(Owner.GetActorLocation(), 12000.f, true))
		{
			ReferenceBodyIndex = Stage->FindReferenceBody(Owner.GetActorLocation(), INDEX_NONE, bRefCoRotating, &OutSample);
			Move.SetSuppressBuiltInBaseMovement(ReferenceBodyIndex != INDEX_NONE);
			Move.SyncSavedBaseTransform();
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
				FVector NewLoc = Owner.GetActorLocation() + (CurrT.GetLocation() - PrevT.GetLocation());
				if (bRefCoRotating)
				{
					NewLoc = CurrT.TransformPosition(PrevT.InverseTransformPosition(Owner.GetActorLocation()));
					const FQuat DeltaQuat = (CurrT.GetRotation() * PrevT.GetRotation().Inverse()).GetNormalized();
					BodyQuat = (DeltaQuat * BodyQuat).GetNormalized();
					ViewQuat = (DeltaQuat * ViewQuat).GetNormalized();
					Move.Velocity = DeltaQuat.RotateVector(Move.Velocity);
				}
				// Preserve PreviousLocalToWorld on the camera and viewmodel across continuous co-orbital carry.
				Owner.SetActorLocation(NewLoc, false, nullptr, ETeleportType::None);
				Move.SyncSavedBaseTransform();
			}
		}
	}

	bool bNextCoRotate = false;
	const int32 NextBody = Stage->FindReferenceBody(Owner.GetActorLocation(), ReferenceBodyIndex, bNextCoRotate, &OutSample);
	if (NextBody != ReferenceBodyIndex || bNextCoRotate != bRefCoRotating)
	{
		const FVector Loc = Owner.GetActorLocation();
		const FVector OldFrameVel = Stage->GetBodyVelocityAt(ReferenceBodyIndex, Loc, bRefCoRotating);
		const FVector NewFrameVel = Stage->GetBodyVelocityAt(NextBody, Loc, bNextCoRotate);
		Move.Velocity = (Move.Velocity + OldFrameVel) - NewFrameVel;

		ReferenceBodyIndex = NextBody;
		bRefCoRotating = bNextCoRotate;
		Move.SetSuppressBuiltInBaseMovement(ReferenceBodyIndex != INDEX_NONE);
		Move.SyncSavedBaseTransform();

		if (Targeting)
		{
			Targeting->ClearIfMatching(ReferenceBodyIndex);
		}
	}

	// Single-application moving-slab carry and jump velocity inheritance (Caldera A3).
	if (!Owner.IsPiloting() && ReferenceBodyIndex == 0 && DeltaSeconds > 1e-4f)
	{
		const UOrbitalCalderaShiftComponent* Shifter = Stage->GetCalderaShifter();
		const FOrbitalBodyRuntime* Body = Stage->GetBody(0);
		const bool bOnSlab = Shifter && Body && Move.IsMovingOnGround()
			&& Shifter->IsMovingSlabComponent(Move.CurrentFloor.HitResult.GetComponent());
		if (bOnSlab)
		{
			const FTransform& PrevS = Shifter->GetPrevLocalTransform();
			const FTransform& CurrS = Shifter->GetCurrLocalTransform();
			if (!CurrS.Equals(PrevS, 1e-4f))
			{
				const FVector OldWorldLoc = Owner.GetActorLocation();
				const FVector PlanetLocal = Body->CurrTransform.InverseTransformPosition(OldWorldLoc);
				const FVector SlabLocal = PrevS.InverseTransformPosition(PlanetLocal);
				const FVector NextPlanetLocal = CurrS.TransformPosition(SlabLocal);
				const FVector NextWorldLoc = Body->CurrTransform.TransformPosition(NextPlanetLocal);

				const FQuat DeltaSlabLocalQ = (CurrS.GetRotation() * PrevS.GetRotation().Inverse()).GetNormalized();
				const FQuat DeltaWorldQ = (Body->CurrTransform.GetRotation() * DeltaSlabLocalQ * Body->CurrTransform.GetRotation().Inverse()).GetNormalized();
				const FVector UpAxis = (-ActiveGravityDir).GetSafeNormal();
				if (!UpAxis.IsNearlyZero())
				{
					FVector RotVec;
					float RotAngle = 0.f;
					DeltaWorldQ.ToAxisAndAngle(RotVec, RotAngle);
					const float YawAngle = RotAngle * float(FVector::DotProduct(RotVec, UpAxis));
					if (FMath::Abs(YawAngle) > 1e-6f)
					{
						const FQuat YawQ(UpAxis, YawAngle);
						BodyQuat = (YawQ * BodyQuat).GetNormalized();
						ViewQuat = (YawQ * ViewQuat).GetNormalized();
					}
				}
				Owner.SetActorLocation(NextWorldLoc, false, nullptr, ETeleportType::None);
				Move.SyncSavedBaseTransform();
				LastMovingSlabVelWorld = (NextWorldLoc - OldWorldLoc) / DeltaSeconds;
			}
			else
			{
				LastMovingSlabVelWorld = FVector::ZeroVector;
			}
			bStandingOnMovingSlab = true;
		}
		else if (bStandingOnMovingSlab)
		{
			if (!Move.IsMovingOnGround() && !LastMovingSlabVelWorld.IsNearlyZero())
			{
				Move.Velocity += LastMovingSlabVelWorld;
			}
			bStandingOnMovingSlab = false;
			LastMovingSlabVelWorld = FVector::ZeroVector;
		}
	}
	else
	{
		bStandingOnMovingSlab = false;
		LastMovingSlabVelWorld = FVector::ZeroVector;
	}
}

void UOrbitalReferenceFrameComponent::UpdateGravityZone(
	AOrbitalCharacter& Owner,
	UOrbitalMovementComponent& Move,
	const FOrbitalGravitySample& Sample,
	bool bInitialSnap)
{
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
		// Caldera has several surfaces along a radius. Trace only for the player's
		// altimeter, leaving gravity and projectile queries analytic.
		if (BestZone->GetTerrain().HasRift())
		{
			const FVector Start = Owner.GetActorLocation();
			FHitResult Hit;
			if (Owner.GetWorld()->LineTraceSingleByChannel(Hit, Start, BestZone->GetActorLocation(),
				ECC_Pawn, FCollisionQueryParams(SCENE_QUERY_STAT(CalderaDeck), false, &Owner)))
			{
				ActiveSurfaceAltitude = Hit.Distance;
			}
		}
		ActiveGravityShape = Sample.Shape;

		if (bEnteringGravity)
		{
			Move.ExitZeroG(TargetG, TargetScale);
			if (!bInitialSnap)
			{
				BodyQuat = ViewQuat;
				GravityLocalPitch = 0.f;
			}
		}
		else
		{
			Move.GravityScale = TargetScale;
			if (!Move.GetGravityDirection().Equals(TargetG, 1e-4f))
			{
				Move.SetGravityDirection(TargetG);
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
			if (UOrbitalAudioSubsystem* Audio = UOrbitalAudioSubsystem::Get(&Owner))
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
			Move.EnterZeroG();
			BodyQuat = FMath::QInterpTo(BodyQuat, ViewQuat, 1.f, 1.f);

			if (!bInitialSnap)
			{
				if (UOrbitalAudioSubsystem* Audio = UOrbitalAudioSubsystem::Get(&Owner))
				{
					Audio->PlayGravityExit();
				}
			}
		}
	}
}

void UOrbitalReferenceFrameComponent::UpdateOrientation(
	AOrbitalCharacter& Owner,
	const UOrbitalJetpackComponent* Jetpack,
	float DeltaSeconds)
{
	if (bInZeroG)
	{
		float RollInput = 0.f;
		if (const APlayerController* PC = Owner.GetController<APlayerController>())
		{
			if (!PC->bShowMouseCursor && !PC->IsLookInputIgnored())
			{
				if (PC->IsInputKeyDown(EKeys::Q)) { RollInput -= 1.f; }
				if (PC->IsInputKeyDown(EKeys::E)) { RollInput += 1.f; }
			}
		}
#if !UE_BUILD_SHIPPING
		if (Jetpack)
		{
			bool bSmokeActive = false;
			const float SmokeRoll = Jetpack->GetSmokeRollInput(bSmokeActive);
			if (bSmokeActive)
			{
				RollInput = SmokeRoll;
			}
		}
#endif
		const float TargetRollVel = RollInput * 95.f;
		RollAngularVel = FMath::FInterpTo(RollAngularVel, TargetRollVel, DeltaSeconds, 8.f);
		if (!FMath::IsNearlyZero(RollAngularVel, 0.05f))
		{
			const FQuat Next = (ViewQuat * FRotator(0.f, 0.f, RollAngularVel * DeltaSeconds).Quaternion()).GetNormalized();
			auto* Ship = Owner.GetPilotedSkiff();
			if (!Ship || Ship->AllowsAttitude(Next)) ViewQuat = Next;
		}

		BodyQuat = Owner.IsPiloting() ? ViewQuat : FMath::QInterpTo(BodyQuat, ViewQuat, DeltaSeconds, 12.f).GetNormalized();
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

void UOrbitalReferenceFrameComponent::ApplyLookDelta(AOrbitalCharacter& Owner, float YawDeg, float PitchDeg, float RollDeg)
{
	if (bInZeroG)
	{
		const FQuat DeltaYaw = FRotator(0.f, YawDeg, 0.f).Quaternion();
		const FQuat DeltaPitch = FRotator(PitchDeg, 0.f, 0.f).Quaternion();
		const FQuat DeltaRoll = FRotator(0.f, 0.f, RollDeg).Quaternion();
		const FQuat Next = (ViewQuat * DeltaYaw * DeltaPitch * DeltaRoll).GetNormalized();
		if (auto* Ship = Owner.GetPilotedSkiff())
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
}

#if !UE_BUILD_SHIPPING
void UOrbitalReferenceFrameComponent::SetSmokeViewDirection(AOrbitalCharacter& Owner, const FVector& WorldDir)
{
	const FVector Fwd = WorldDir.GetSafeNormal();
	if (Fwd.IsNearlyZero())
	{
		return;
	}
	Owner.RefreshOrbitalFrameAfterTeleport();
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
}
#endif
