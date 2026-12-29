#include "Orbital/Framework/OrbitalReferenceFrameComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Orbital/Framework/OrbitalGravitySubsystem.h"
#include "Orbital/Framework/OrbitalMovementComponent.h"

namespace
{
	/** Normalize a body/zone label for the capture banner (strip "| ..." descriptor, trim whitespace). */
	FString FormatGravityCaptureLabel(const FString& RawLabel)
	{
		FString Clean = RawLabel;
		int32 PipeIdx = INDEX_NONE;
		if (Clean.FindChar(TEXT('|'), PipeIdx))
		{
			Clean = Clean.Left(PipeIdx);
		}
		Clean.TrimStartAndEndInline();
		return Clean;
	}

	bool ResolveGravityCaptureBody(
		const IOrbitalFrameProvider* Provider,
		const AOrbitalGravityZone* Zone,
		int32& OutKey,
		FString& OutLabel)
	{
		if (!Zone)
		{
			return false;
		}
		if (Provider)
		{
			if (const FOrbitalBodyRuntime* Body = Provider->FindBodyForActor(Zone))
			{
				OutKey = Body->BodyIndex;
				const FString& Raw = Body->Label.IsEmpty() ? Zone->GetZoneLabel() : Body->Label;
				OutLabel = FormatGravityCaptureLabel(Raw);
				return !OutLabel.IsEmpty();
			}
			FString CustomLabel;
			if (Provider->ResolveGravityCaptureInfo(Zone, OutKey, CustomLabel))
			{
				OutLabel = FormatGravityCaptureLabel(CustomLabel);
				return !OutLabel.IsEmpty();
			}
		}
		OutKey = UOrbitalReferenceFrameComponent::StandaloneCaptureKey;
		OutLabel = FormatGravityCaptureLabel(Zone->GetZoneLabel());
		return !OutLabel.IsEmpty();
	}
}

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
	LastRollInput = 0.f;
	bViewAlignedToGravity = true;
	bHadGravityField = false;
	GravityAudioCooldown = 0.f;
	RecentLookInputTime = 0.f;
}

void UOrbitalReferenceFrameComponent::EnterSkiffAttitude(const FQuat& SkiffQuat)
{
	bInZeroG = true;
	bViewAlignedToGravity = false;
	GravityLocalPitch = RollAngularVel = LastRollInput = 0.f;
	BodyQuat = ViewQuat = SkiffQuat.GetNormalized();
}

void UOrbitalReferenceFrameComponent::RestoreViewAfterDisembark(const FQuat& OldViewQuat)
{
	ViewQuat = OldViewQuat.GetNormalized();
	if (!bInZeroG)
	{
		bViewAlignedToGravity = false;
		RollAngularVel = 0.f;
	}
	else
	{
		BodyQuat = ViewQuat;
	}
}

void UOrbitalReferenceFrameComponent::OverrideZeroGAttitude(const FQuat& NewViewQuat)
{
	ViewQuat = NewViewQuat.GetNormalized();
	BodyQuat = ViewQuat;
}

void UOrbitalReferenceFrameComponent::RefreshAfterTeleport(
	ACharacter& Owner,
	const IOrbitalFrameProvider* Provider,
	UOrbitalMovementComponent& Move,
	bool bUpdateGravityZone,
	const FOrbitalFrameStepOptions& Options)
{
	FOrbitalGravitySample Sample;
	if (!Provider)
	{
		ReferenceBodyIndex = INDEX_NONE;
		bRefCoRotating = false;
		if (const auto* Gravity = UOrbitalGravitySubsystem::Get(&Owner))
		{
			Gravity->SampleGravity(Owner.GetActorLocation(), Sample, nullptr);
		}
	}
	else
	{
		ReferenceBodyIndex = Provider->FindReferenceBody(Owner.GetActorLocation(), INDEX_NONE, bRefCoRotating, &Sample, nullptr);
	}
	bStandingOnMovingSlab = false;
	LastMovingSlabVelWorld = FVector::ZeroVector;
	Move.SetSuppressBuiltInBaseMovement(ReferenceBodyIndex != INDEX_NONE);
	Move.SyncSavedBaseTransform();
	if (bUpdateGravityZone)
	{
		UpdateGravityZone(Owner, Provider, Move, Sample, true, Options);
	}
}

void UOrbitalReferenceFrameComponent::UpdateReferenceFrame(
	ACharacter& Owner,
	const IOrbitalFrameProvider* Provider,
	UOrbitalMovementComponent& Move,
	float DeltaSeconds,
	FOrbitalGravitySample& OutSample,
	const FOrbitalFrameStepOptions& Options)
{
	if (!Provider)
	{
		if (const auto* Gravity = UOrbitalGravitySubsystem::Get(&Owner))
		{
			Gravity->SampleGravity(Owner.GetActorLocation(), OutSample, ActiveZone.Get());
		}
		return;
	}

	// Guard against external teleports so we never carry by the old body's delta.
	// Scale the tolerance by frame travel so high-speed frame hitches do not falsely strip orbital carry.
	if (ReferenceBodyIndex != INDEX_NONE)
	{
		const FOrbitalBodyRuntime* PrevBody = Provider->GetBody(ReferenceBodyIndex);
		const float TeleportMargin = FMath::Max(12000.f, Move.Velocity.Size() * FMath::Max(DeltaSeconds, 0.f) + 12000.f);
		if (!PrevBody || !PrevBody->ContainsReferencePoint(Owner.GetActorLocation(), TeleportMargin, true))
		{
			ReferenceBodyIndex = Provider->FindReferenceBody(Owner.GetActorLocation(), INDEX_NONE, bRefCoRotating, &OutSample, nullptr);
			Move.SetSuppressBuiltInBaseMovement(ReferenceBodyIndex != INDEX_NONE);
			Move.SyncSavedBaseTransform();
			return;
		}
	}

	if (ReferenceBodyIndex != INDEX_NONE && DeltaSeconds > 0.f)
	{
		if (const FOrbitalBodyRuntime* Body = Provider->GetBody(ReferenceBodyIndex))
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
	const int32 NextBody = Provider->FindReferenceBody(Owner.GetActorLocation(), ReferenceBodyIndex, bNextCoRotate, &OutSample, ActiveZone.Get());
	if (NextBody != ReferenceBodyIndex || bNextCoRotate != bRefCoRotating)
	{
		const int32 OldBodyIndex = ReferenceBodyIndex;
		const FVector Loc = Owner.GetActorLocation();
		const FVector OldFrameVel = Provider->GetBodyVelocityAt(ReferenceBodyIndex, Loc, bRefCoRotating);
		const FVector NewFrameVel = Provider->GetBodyVelocityAt(NextBody, Loc, bNextCoRotate);
		Move.Velocity = (Move.Velocity + OldFrameVel) - NewFrameVel;

		ReferenceBodyIndex = NextBody;
		bRefCoRotating = bNextCoRotate;
		Move.SetSuppressBuiltInBaseMovement(ReferenceBodyIndex != INDEX_NONE);
		Move.SyncSavedBaseTransform();

		OnReferenceBodyChanged.Broadcast(OldBodyIndex, ReferenceBodyIndex, bRefCoRotating);
	}

	// Optional single-application moving-floor carry and jump velocity inheritance (e.g. planetary shifting slab).
	if (!Options.bForceSixDof && MovingFloorQuery && ReferenceBodyIndex != INDEX_NONE && DeltaSeconds > 1e-4f)
	{
		const FOrbitalBodyRuntime* Body = Provider->GetBody(ReferenceBodyIndex);
		FTransform PrevS = FTransform::Identity;
		FTransform CurrS = FTransform::Identity;
		const bool bOnSlab = Body && Move.IsMovingOnGround()
			&& MovingFloorQuery(*Body, Move.CurrentFloor.HitResult.GetComponent(), PrevS, CurrS);
		if (bOnSlab)
		{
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
	ACharacter& Owner,
	const IOrbitalFrameProvider* Provider,
	UOrbitalMovementComponent& Move,
	const FOrbitalGravitySample& Sample,
	bool bInitialSnap,
	const FOrbitalFrameStepOptions& Options)
{
	const bool bPrevZeroG = bInZeroG;
	const bool bPrevHadGrav = bHadGravityField;
	const bool bSuppressModes = Options.bSuppressMovementModeChanges;
	const FVector PrevGravityDir = ActiveGravityDir;
	AOrbitalGravityZone* PrevZone = ActiveZone.Get();
	AOrbitalGravityZone* BestZone = Sample.bHasGravity ? Sample.SourceZone.Get() : nullptr;
	ActiveZone = BestZone;

	if (BestZone && Sample.bHasGravity)
	{
		const FVector TargetG = Sample.GravityDir;
		const float TargetScale = Sample.GravityScale;
		const bool bChangedZone = (PrevZone != BestZone);
		const bool bSixDofGravity = Options.bForceSixDof || Sample.bKeepSixDof;

		ActiveGravityDir = TargetG;
		ActiveGravityScale = TargetScale;
		ActiveSurfaceAltitude = Sample.SurfaceAltitude;
		// Interior screens or rifts can become floors too. Trace only for the character's
		// altimeter, leaving gravity and projectile queries analytic.
		const bool bInCabin = BestZone->IsOctagonalCabin();
		if (bInCabin || BestZone->HasInteriorRift())
		{
			const FVector Start = Owner.GetActorLocation();
			FHitResult Hit;
			FCollisionQueryParams AltimeterParams(SCENE_QUERY_STAT(OrbitalAltimeter), false, &Owner);
			if (Options.IgnoredAltimeterActor)
			{
				AltimeterParams.AddIgnoredActor(Options.IgnoredAltimeterActor);
			}
			const FVector End = bInCabin ? Start + TargetG * (Sample.SurfaceAltitude + 2.) : BestZone->GetActorLocation();
			if (UWorld* World = Owner.GetWorld(); World && World->LineTraceSingleByChannel(Hit, Start, End,
				ECC_Pawn, AltimeterParams))
			{
				ActiveSurfaceAltitude = Hit.Distance;
			}
		}
		ActiveGravityShape = Sample.Shape;

		if (bSuppressModes)
		{
			bInZeroG = bSixDofGravity;
			if (!bSixDofGravity && (bPrevZeroG || (!bInitialSnap && !PrevGravityDir.IsNearlyZero() && FVector::DotProduct(PrevGravityDir, TargetG) < 0.96f)))
			{
				bViewAlignedToGravity = false;
			}
		}
		else if (bSixDofGravity)
		{
			bInZeroG = true;
			if (!Move.IsInZeroG())
			{
				Move.EnterZeroG();
			}
			Move.SetZeroGGravityAccel(TargetG * (TargetScale * 980.f));
		}
		else
		{
			Move.ClearZeroGGravityAccel();
			const bool bEnteringBipedGravity = bPrevZeroG || bInitialSnap;
			const bool bLargeDirShift = !bPrevZeroG && !bInitialSnap
				&& !PrevGravityDir.IsNearlyZero()
				&& FVector::DotProduct(PrevGravityDir, TargetG) < 0.96f;

			bInZeroG = false;

			if (bEnteringBipedGravity)
			{
				Move.ExitZeroG(TargetG, TargetScale);
				if (!bInitialSnap)
				{
					// Never snap or level ViewQuat when captured by gravity; only decouple
					// it from BodyQuat so motion switches cleanly while gaze stays exact.
					bViewAlignedToGravity = false;
					OnBipedGravityCaptured.Broadcast();
				}
			}
			else
			{
				Move.GravityScale = TargetScale;
				if (!Move.GetGravityDirection().Equals(TargetG, 1e-4f))
				{
					Move.SetGravityDirection(TargetG);
				}
				if (bLargeDirShift)
				{
					bViewAlignedToGravity = false;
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
				bViewAlignedToGravity = true;
			}
		}

		if (!bInitialSnap && (!bPrevHadGrav || bChangedZone) && GravityAudioCooldown <= 0.f)
		{
			OnGravityFieldTransition.Broadcast(true, BestZone);
			GravityAudioCooldown = 0.35f;
		}

		int32 BodyKey = INDEX_NONE;
		FString BodyLabel;
		// Resolve attachment and format the label on capture, not every physics step.
		if ((bInitialSnap || !bPrevHadGrav || bChangedZone || LastCapturedBodyKey == INDEX_NONE)
			&& ResolveGravityCaptureBody(Provider, BestZone, BodyKey, BodyLabel))
		{
			const bool bSameBody = (BodyKey == LastCapturedBodyKey)
				&& (BodyKey != StandaloneCaptureKey || LastCapturedFallbackZone.Get() == BestZone);
			LastCapturedBodyKey = BodyKey;
			LastCapturedFallbackZone = (BodyKey == StandaloneCaptureKey) ? BestZone : nullptr;
			LastCapturedBodyLabel = MoveTemp(BodyLabel);
			bPendingGravityExitReset = false;
			if (!bInitialSnap && !bSameBody)
			{
				++GravityCaptureSerial;
			}
		}
		bHadGravityField = true;
	}
	else
	{
		ActiveSurfaceAltitude = 0.f;
		ActiveGravityDir = FVector::ZeroVector;
		ActiveGravityScale = 0.f;
		Move.ClearZeroGGravityAccel();

		if (bSuppressModes)
		{
			bInZeroG = true;
			bViewAlignedToGravity = false;
		}
		else if (!bPrevZeroG || bInitialSnap)
		{
			bInZeroG = true;
			bViewAlignedToGravity = false;
			Move.EnterZeroG();
		}

		if (!bInitialSnap && bPrevHadGrav && GravityAudioCooldown <= 0.f)
		{
			OnGravityFieldTransition.Broadcast(false, PrevZone);
			GravityAudioCooldown = 0.35f;
		}

		const double NowSec = Owner.GetWorld() ? Owner.GetWorld()->GetTimeSeconds() : 0.0;
		if (bInitialSnap)
		{
			LastCapturedBodyKey = INDEX_NONE;
			LastCapturedFallbackZone.Reset();
			LastCapturedBodyLabel.Reset();
			bPendingGravityExitReset = false;
		}
		else
		{
			if (bPrevHadGrav)
			{
				LastGravityExitTime = NowSec;
				bPendingGravityExitReset = true;
			}
			if (ReferenceBodyIndex == LastCapturedBodyKey && LastCapturedBodyKey != INDEX_NONE)
			{
				// Still within the same body's orbital frame (e.g. Oasis 0G axis or grazing the outer edge).
				LastGravityExitTime = NowSec;
			}
			else if (bPendingGravityExitReset && (NowSec - LastGravityExitTime) >= 1.5)
			{
				LastCapturedBodyKey = INDEX_NONE;
				LastCapturedFallbackZone.Reset();
				LastCapturedBodyLabel.Reset();
				bPendingGravityExitReset = false;
			}
		}
		bHadGravityField = false;
	}
}

void UOrbitalReferenceFrameComponent::UpdateOrientation(
	ACharacter& Owner,
	const UOrbitalMovementComponent* Move,
	float DeltaSeconds,
	const FOrbitalFrameStepOptions& Options)
{
	GravityAudioCooldown = FMath::Max(0.f, GravityAudioCooldown - DeltaSeconds);
	RecentLookInputTime = FMath::Max(0.f, RecentLookInputTime - DeltaSeconds);

	auto ReadRollInput = [&]() -> float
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
		if (Options.bHasRollInputOverride)
		{
			RollInput = Options.RollInputOverride;
		}
		return RollInput;
	};

	if (bInZeroG)
	{
		const float RollInput = ReadRollInput();
		LastRollInput = RollInput;
		const float TargetRollVel = RollInput * 95.f;
		RollAngularVel = FMath::FInterpTo(RollAngularVel, TargetRollVel, DeltaSeconds, 8.f);
		if (!FMath::IsNearlyZero(RollAngularVel, 0.05f))
		{
			const FQuat Next = (ViewQuat * FRotator(0.f, 0.f, RollAngularVel * DeltaSeconds).Quaternion()).GetNormalized();
			if (AllowsAttitude(Next))
			{
				ViewQuat = Next;
			}
		}

		if (Options.bSnapBodyToViewInZeroG)
		{
			BodyQuat = ViewQuat;
		}
		else
		{
			BodyQuat = FMath::QInterpTo(BodyQuat, ViewQuat, DeltaSeconds, 12.f).GetNormalized();
		}
	}
	else
	{
		LastRollInput = 0.f;
		const FVector TargetUp = -ActiveGravityDir.GetSafeNormal();
		if (!bViewAlignedToGravity)
		{
			const bool bGrounded = Move && Move->IsMovingOnGround();
			if (!bGrounded)
			{
				const float RollInput = ReadRollInput();
				LastRollInput = RollInput;
				const float TargetRollVel = RollInput * 95.f;
				RollAngularVel = FMath::FInterpTo(RollAngularVel, TargetRollVel, DeltaSeconds, 8.f);
				if (!FMath::IsNearlyZero(RollAngularVel, 0.05f))
				{
					ViewQuat = (ViewQuat * FRotator(0.f, 0.f, RollAngularVel * DeltaSeconds).Quaternion()).GetNormalized();
				}
			}
			else
			{
				RollAngularVel = 0.f;
			}

			if (!TargetUp.IsNearlyZero())
			{
				// Silently align the physics capsule upright toward gravity without touching gaze.
				const FVector ViewFwd = ViewQuat.GetForwardVector();
				FVector FloorFwd = FVector::VectorPlaneProject(ViewFwd, TargetUp).GetSafeNormal();
				if (FloorFwd.IsNearlyZero())
				{
					FloorFwd = FVector::VectorPlaneProject(ViewQuat.GetUpVector(), TargetUp).GetSafeNormal();
				}
				if (FloorFwd.IsNearlyZero())
				{
					FloorFwd = FVector::VectorPlaneProject(BodyQuat.GetForwardVector(), TargetUp).GetSafeNormal();
				}
				if (!FloorFwd.IsNearlyZero())
				{
					const FVector FloorRight = FVector::CrossProduct(TargetUp, FloorFwd).GetSafeNormal();
					const FQuat TargetBody = FMatrix(FloorFwd, FloorRight, TargetUp, FVector::ZeroVector).ToQuat().GetNormalized();
					BodyQuat = FMath::QInterpTo(BodyQuat, TargetBody, DeltaSeconds, 10.f).GetNormalized();
				}

				if (bGrounded)
				{
					// Unwind ONLY roll around ViewForward once grounded; preserve pitch & yaw.
					constexpr float MaxPitchRad = FMath::DegreesToRadians(85.f);
					const float SinMaxPitch = FMath::Sin(MaxPitchRad);
					const float RawSinP = FVector::DotProduct(ViewFwd, TargetUp);
					const float ClampedSinP = FMath::Clamp(RawSinP, -SinMaxPitch, SinMaxPitch);
					const float ClampedPitchRad = FMath::Asin(ClampedSinP);
					const FVector DesiredFwd = (FloorFwd * FMath::Cos(ClampedPitchRad) + TargetUp * ClampedSinP).GetSafeNormal();
					const FVector DesiredRight = FVector::CrossProduct(TargetUp, DesiredFwd).GetSafeNormal();
					if (!DesiredFwd.IsNearlyZero() && !DesiredRight.IsNearlyZero())
					{
						const FVector DesiredUp = FVector::CrossProduct(DesiredFwd, DesiredRight).GetSafeNormal();
						const FQuat UprightView = FMatrix(DesiredFwd, DesiredRight, DesiredUp, FVector::ZeroVector).ToQuat().GetNormalized();
						ViewQuat = FMath::QInterpTo(ViewQuat, UprightView, DeltaSeconds, 6.5f).GetNormalized();

						if (FVector::DotProduct(ViewQuat.GetUpVector(), DesiredUp) > 0.9999f
							&& FMath::Abs(RawSinP) <= SinMaxPitch + 0.002f)
						{
							const FVector FinalRight = FVector::CrossProduct(TargetUp, FloorFwd).GetSafeNormal();
							BodyQuat = FMatrix(FloorFwd, FinalRight, TargetUp, FVector::ZeroVector).ToQuat().GetNormalized();
							GravityLocalPitch = FMath::Clamp(FMath::RadiansToDegrees(ClampedPitchRad), -85.f, 85.f);
							ViewQuat = (BodyQuat * FRotator(GravityLocalPitch, 0.f, 0.f).Quaternion()).GetNormalized();
							bViewAlignedToGravity = true;
						}
					}
				}
			}
		}
		else
		{
			RollAngularVel = 0.f;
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
}

void UOrbitalReferenceFrameComponent::ApplyZiplineViewAlignment(
	const FVector& RailUpWorld,
	const FVector& TravelDirWorld,
	bool bAlignPitchYaw,
	float DeltaSeconds)
{
	GravityAudioCooldown = FMath::Max(0.f, GravityAudioCooldown - DeltaSeconds);
	RecentLookInputTime = FMath::Max(0.f, RecentLookInputTime - DeltaSeconds);
	RollAngularVel = 0.f;

	const FVector DesiredUp = RailUpWorld.GetSafeNormal();
	if (DesiredUp.IsNearlyZero())
	{
		return;
	}

	if (bAlignPitchYaw)
	{
		// Slight downward bias (~3.1 deg) relative to the rope keeps the overhead rail clearly above crosshair.
		FVector TargetFwd = (TravelDirWorld.GetSafeNormal() - DesiredUp * 0.055f).GetSafeNormal();
		if (TargetFwd.IsNearlyZero() || FMath::Abs(FVector::DotProduct(TargetFwd, DesiredUp)) > 0.99)
		{
			TargetFwd = FVector::VectorPlaneProject(ViewQuat.GetForwardVector(), DesiredUp).GetSafeNormal();
		}
		if (!TargetFwd.IsNearlyZero())
		{
			const FVector TargetRight = FVector::CrossProduct(DesiredUp, TargetFwd).GetSafeNormal();
			const FVector TargetUp = FVector::CrossProduct(TargetFwd, TargetRight).GetSafeNormal();
			const FQuat TargetView = FMatrix(TargetFwd, TargetRight, TargetUp, FVector::ZeroVector).ToQuat().GetNormalized();
			ViewQuat = FMath::QInterpTo(ViewQuat, TargetView, DeltaSeconds, 7.5f).GetNormalized();
		}
	}
	else
	{
		// Free mouse look: unwind ONLY roll around ViewForward so the rail-up direction stays at 12 o'clock.
		const FVector ViewFwd = ViewQuat.GetForwardVector();
		const FVector DesiredRight = FVector::CrossProduct(DesiredUp, ViewFwd).GetSafeNormal();
		if (!DesiredRight.IsNearlyZero())
		{
			const FVector DesiredViewUp = FVector::CrossProduct(ViewFwd, DesiredRight).GetSafeNormal();
			const FQuat TargetView = FMatrix(ViewFwd, DesiredRight, DesiredViewUp, FVector::ZeroVector).ToQuat().GetNormalized();
			ViewQuat = FMath::QInterpTo(ViewQuat, TargetView, DeltaSeconds, 6.5f).GetNormalized();
		}
	}

	FVector BodyFwd = FVector::VectorPlaneProject(ViewQuat.GetForwardVector(), DesiredUp).GetSafeNormal();
	if (BodyFwd.IsNearlyZero())
	{
		BodyFwd = FVector::VectorPlaneProject(BodyQuat.GetForwardVector(), DesiredUp).GetSafeNormal();
	}
	if (!BodyFwd.IsNearlyZero())
	{
		const FVector BodyRight = FVector::CrossProduct(DesiredUp, BodyFwd).GetSafeNormal();
		BodyQuat = FMatrix(BodyFwd, BodyRight, DesiredUp, FVector::ZeroVector).ToQuat().GetNormalized();
	}

	const float SinPitch = FMath::Clamp(float(FVector::DotProduct(ViewQuat.GetForwardVector(), DesiredUp)), -0.996f, 0.996f);
	GravityLocalPitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Asin(SinPitch)), -85.f, 85.f);

	if (bAlignPitchYaw)
	{
		bViewAlignedToGravity = false;
	}
	else if (!bInZeroG)
	{
		const FVector ViewFwd = ViewQuat.GetForwardVector();
		const FVector DesiredRight = FVector::CrossProduct(DesiredUp, ViewFwd).GetSafeNormal();
		if (!DesiredRight.IsNearlyZero())
		{
			const FVector DesiredViewUp = FVector::CrossProduct(ViewFwd, DesiredRight).GetSafeNormal();
			if (FVector::DotProduct(ViewQuat.GetUpVector(), DesiredViewUp) > 0.995f)
			{
				bViewAlignedToGravity = true;
			}
		}
	}
}

void UOrbitalReferenceFrameComponent::ApplyLookDelta(float YawDeg, float PitchDeg, float RollDeg, bool bSnapBodyToViewInZeroG)
{
	if (!FMath::IsNearlyZero(YawDeg) || !FMath::IsNearlyZero(PitchDeg) || !FMath::IsNearlyZero(RollDeg))
	{
		RecentLookInputTime = 0.18f;
	}
	if (bInZeroG || !bViewAlignedToGravity)
	{
		const FQuat DeltaYaw = FRotator(0.f, YawDeg, 0.f).Quaternion();
		const FQuat DeltaPitch = FRotator(PitchDeg, 0.f, 0.f).Quaternion();
		const FQuat DeltaRoll = FRotator(0.f, 0.f, RollDeg).Quaternion();
		const FQuat Next = (ViewQuat * DeltaYaw * DeltaPitch * DeltaRoll).GetNormalized();
		if (bSnapBodyToViewInZeroG)
		{
			if (!Next.Equals(ViewQuat) && AllowsAttitude(Next))
			{
				BodyQuat = ViewQuat = Next;
			}
		}
		else if (AllowsAttitude(Next))
		{
			ViewQuat = Next;
		}
	}
	else
	{
		const FQuat DeltaYaw = FRotator(0.f, YawDeg, 0.f).Quaternion();
		BodyQuat = (BodyQuat * DeltaYaw).GetNormalized();
		GravityLocalPitch = FMath::Clamp(GravityLocalPitch + PitchDeg, -85.f, 85.f);
		ViewQuat = (BodyQuat * FRotator(GravityLocalPitch, 0.f, 0.f).Quaternion()).GetNormalized();
	}
}

#if !UE_BUILD_SHIPPING
void UOrbitalReferenceFrameComponent::SetSmokeViewDirection(const FVector& WorldDir)
{
	const FVector Fwd = WorldDir.GetSafeNormal();
	if (Fwd.IsNearlyZero())
	{
		return;
	}
	if (!bInZeroG && !ActiveGravityDir.IsNearlyZero())
	{
		const FVector TargetUp = -ActiveGravityDir.GetSafeNormal();
		FVector FloorFwd = FVector::VectorPlaneProject(Fwd, TargetUp).GetSafeNormal();
		if (FloorFwd.IsNearlyZero())
		{
			FloorFwd = FVector::VectorPlaneProject(BodyQuat.GetForwardVector(), TargetUp).GetSafeNormal();
		}
		if (FloorFwd.IsNearlyZero())
		{
			FVector FallbackRight;
			TargetUp.FindBestAxisVectors(FloorFwd, FallbackRight);
		}
		const FVector FloorRight = FVector::CrossProduct(TargetUp, FloorFwd).GetSafeNormal();
		BodyQuat = FMatrix(FloorFwd, FloorRight, TargetUp, FVector::ZeroVector).ToQuat().GetNormalized();
		const float SinP = FMath::Clamp(FVector::DotProduct(Fwd, TargetUp), -0.99f, 0.99f);
		GravityLocalPitch = FMath::RadiansToDegrees(FMath::Asin(SinP));
		ViewQuat = (BodyQuat * FRotator(GravityLocalPitch, 0.f, 0.f).Quaternion()).GetNormalized();
		bViewAlignedToGravity = true;
	}
	else
	{
		ViewQuat = Fwd.ToOrientationQuat().GetNormalized();
		BodyQuat = ViewQuat;
		bViewAlignedToGravity = false;
	}
}
#endif
