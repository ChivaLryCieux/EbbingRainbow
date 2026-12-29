#include "Orbital/Player/OrbitalZiplineRiderComponent.h"
#include "Audio/ERCombatAudio.h"
#include "Campaign/Combat/ERHealthComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Orbital/Player/OrbitalCharacter.h"
#include "Orbital/Oasis/OrbitalHabitat.h"
#include "Orbital/Player/OrbitalJetpackComponent.h"
#include "Orbital/Player/OrbitalPlayerMovementComponent.h"
#include "Orbital/Structures/OrbitalPillarLinks.h"
#include "Orbital/Framework/OrbitalReferenceFrameComponent.h"
#include "Orbital/Structures/OrbitalReliquary.h"
#include "Orbital/World/OrbitalSceneBuilder.h"

UOrbitalZiplineRiderComponent::UOrbitalZiplineRiderComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

const FOrbitalZiplineTuning& UOrbitalZiplineRiderComponent::GetActiveTuning(const AOrbitalStageActor* Stage) const
{
	if (!CachedOasisHabitat.IsValid() && Stage)
	{
		if (const FOrbitalBodyRuntime* OasisBody = Stage->FindBodyByKind(EOrbitalBodyKind::BarrelStation))
		{
			CachedOasisHabitat = Cast<AOrbitalHabitat>(OasisBody->PrimaryActor.Get());
		}
	}
	if (const AOrbitalHabitat* Hab = CachedOasisHabitat.Get())
	{
		return Hab->ZiplineTuning;
	}
	static const FOrbitalZiplineTuning DefaultTuning;
	return DefaultTuning;
}

FVector UOrbitalZiplineRiderComponent::ComputeRailUpLocal(
	const FVector& RailPointLocal, const FVector& TravelDirLocal, EOrbitalZiplineMode Mode) const
{
	if (Mode == EOrbitalZiplineMode::MeridianRadial)
	{
		const FVector R = FVector(0.0, RailPointLocal.Y, RailPointLocal.Z).GetSafeNormal();
		const FVector Tangent = FVector::CrossProduct(FVector::ForwardVector, R).GetSafeNormal();
		return (FVector::DotProduct(TravelDirLocal, R) >= 0.0) ? Tangent : -Tangent;
	}
	if (Mode == EOrbitalZiplineMode::ReliquaryCube)
	{
		const double H = FOrbitalReliquary::Half;
		const FVector Clamped(
			FMath::Clamp(RailPointLocal.X, -H, H),
			FMath::Clamp(RailPointLocal.Y, -H, H),
			FMath::Clamp(RailPointLocal.Z, -H, H));
		const FVector Outward = (RailPointLocal - Clamped).GetSafeNormal();
		return Outward.IsNearlyZero() ? RailPointLocal.GetSafeNormal() : Outward;
	}
	return FVector(0.0, -RailPointLocal.Y, -RailPointLocal.Z).GetSafeNormal();
}

FVector UOrbitalZiplineRiderComponent::ComputeHangPosLocal(
	const FVector& RailPointLocal, const FVector& TravelDirLocal, bool bIsStem, EOrbitalZiplineMode Mode) const
{
	if (bIsStem)
	{
		return RailPointLocal;
	}
	if (Mode == EOrbitalZiplineMode::MeridianRadial)
	{
		const FVector RailUpLocal = ComputeRailUpLocal(RailPointLocal, TravelDirLocal, Mode);
		return RailPointLocal - RailUpLocal * FMath::Min(double(HangOffset), 110.0);
	}
	if (Mode == EOrbitalZiplineMode::ReliquaryCube)
	{
		const FVector RailUpLocal = ComputeRailUpLocal(RailPointLocal, TravelDirLocal, Mode);
		return RailPointLocal - RailUpLocal * double(HangOffset);
	}
	const FVector Outward = FVector(0.0, RailPointLocal.Y, RailPointLocal.Z).GetSafeNormal();
	return RailPointLocal + Outward * double(HangOffset);
}

bool UOrbitalZiplineRiderComponent::BoardZipline(AOrbitalCharacter& Owner, const FOrbitalZiplineHit& Hit)
{
	if (Owner.IsPiloting() || IsRiding() || ReboardCooldown > 0.f
		|| (Owner.GetHealthComponent() && Owner.GetHealthComponent()->IsDead()))
	{
		return false;
	}
	UOrbitalPillarLinks* Net = Hit.Network.Get();
	UOrbitalPlayerMovementComponent* Move = Owner.GetPlayerMovement();
	if (!Net || !Move)
	{
		return false;
	}

	FVector A, B;
	int32 NodeA = INDEX_NONE, NodeB = INDEX_NONE;
	bool bIsStem = false;
	if (!Net->GetEdgeEndpointsLocal(Hit.EdgeIndex, A, B, NodeA, NodeB, bIsStem))
	{
		return false;
	}

	Owner.StopJumping();
	DismountDragTimer = 0.f;
	RadialArrivalGlideTimer = 0.f;
	Owner.SetBase(static_cast<FMovementBaseInterfaceData*>(nullptr));
	Move->EnterZipline();
	if (UOrbitalJetpackComponent* Jet = Owner.GetJetpackComponent())
	{
		Jet->ClearAirborneHold();
	}

	Network = Net;
	EdgeIndex = Hit.EdgeIndex;
	SegmentT = FMath::Clamp(double(Hit.SegmentT), 0.0, 1.0);
	TravelSign = bIsStem ? 1 : ((Hit.TravelSign >= 0) ? 1 : -1);
	const FOrbitalZiplineTuning& Tune = GetActiveTuning(Owner.GetStageActor());
	HangOffset = bIsStem ? 0.f : Tune.HangOffsetCm;
	LastTravelDirLocal = Hit.ChosenTravelDirLocal.GetSafeNormal();
	RiderLocalPos = Net->GetComponentTransform().InverseTransformPosition(Owner.GetActorLocation());

	const EOrbitalZiplineMode ZipMode = Net->GetMode();
	const FVector TargetPos = ComputeHangPosLocal(FMath::Lerp(A, B, SegmentT), LastTravelDirLocal, bIsStem, ZipMode);
	const double DistToRail = FVector::Distance(RiderLocalPos, TargetPos);
	LatchSpeed = float(FMath::Max(7500.0, DistToRail / 0.45));
	Speed = FMath::Max(2800.f, float(Move->Velocity.Size()));
	Phase = (DistToRail <= 120.0) ? EZiplinePhase::Riding : EZiplinePhase::Latching;
	ViewAlignTimer = bIsStem ? 0.f : 0.85f;

	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(&Owner))
	{
		Audio->PlaySFX2D(ESanctumSFX::DroneLock, 0.75f, 1.35f);
	}
	return true;
}

void UOrbitalZiplineRiderComponent::DismountZipline(AOrbitalCharacter& Owner, bool bApplyExitMomentum)
{
	if (!IsRiding())
	{
		return;
	}

	const bool bWasLatching = (Phase == EZiplinePhase::Latching);
	const FOrbitalZiplineTuning& Tune = GetActiveTuning(Owner.GetStageActor());
	FVector ExitVel = FVector::ZeroVector;
	// 拉入阶段立刻双按 F 下索不施加满速前冲，防止原地起飞弹射
	if (bApplyExitMomentum && !bWasLatching)
	{
		const UOrbitalPillarLinks* Net = Network.Get();
		const FVector DirWorld = Net
			? Net->GetComponentTransform().TransformVectorNoScale(LastTravelDirLocal).GetSafeNormal()
			: Owner.GetViewQuat().GetForwardVector();
		ExitVel = DirWorld * FMath::Min(Speed * Tune.DismountSpeedRatio, Tune.DismountMaxSpeed);
		if (!Owner.IsInZeroG() && !Owner.GetActiveGravityDir().IsNearlyZero())
		{
			ExitVel += Owner.GetActiveGravityDir() * Tune.DismountDropKick;
		}
	}

	Phase = EZiplinePhase::None;
	Network.Reset();
	EdgeIndex = INDEX_NONE;
	ReboardCooldown = Tune.ReboardCooldown;
	DismountDragTimer = (bApplyExitMomentum && !bWasLatching) ? Tune.DismountDragDuration : 0.f;
	ViewAlignTimer = 0.f;

	if (UOrbitalMovementComponent* Move = Owner.GetOrbitalMovement())
	{
		if (Owner.IsInZeroG())
		{
			Move->EnterZeroG();
		}
		else
		{
			Move->ExitZeroG(Owner.GetActiveGravityDir(), Owner.GetActiveGravityScale());
		}
		Move->Velocity = ExitVel;
		Move->SyncSavedBaseTransform();
	}

	if (bApplyExitMomentum)
	{
		if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(&Owner))
		{
			Audio->PlaySFX2D(ESanctumSFX::DroneStall, 0.45f, 1.15f);
		}
	}
}

void UOrbitalZiplineRiderComponent::TickRiding(AOrbitalCharacter& Owner, float DeltaSeconds)
{
	if ((Owner.GetHealthComponent() && Owner.GetHealthComponent()->IsDead()) || !Network.IsValid())
	{
		DismountZipline(Owner, false);
		return;
	}

	UOrbitalPillarLinks* Net = Network.Get();
	FVector A, B;
	int32 NodeA = INDEX_NONE, NodeB = INDEX_NONE;
	bool bIsStem = false;
	if (!Net->GetEdgeEndpointsLocal(EdgeIndex, A, B, NodeA, NodeB, bIsStem))
	{
		DismountZipline(Owner, false);
		return;
	}

	const FTransform& NetT = Net->GetComponentTransform();
	bool bWantBoost = false;
	if (const APlayerController* PC = Owner.GetController<APlayerController>())
	{
		if (!PC->bShowMouseCursor && !PC->IsMoveInputIgnored())
		{
			bWantBoost = PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift);
		}
	}
	const FOrbitalZiplineTuning& Tune = GetActiveTuning(Owner.GetStageActor());
	const float TargetSpeed = bWantBoost ? Tune.BoostSpeed : Tune.CruiseSpeed;
	Speed = FMath::FInterpConstantTo(Speed, TargetSpeed, DeltaSeconds, Tune.Accel);
	HangOffset = FMath::FInterpTo(HangOffset, bIsStem ? 0.f : Tune.HangOffsetCm, DeltaSeconds, 10.f);

	const FVector InitEdgeVec = B - A;
	const double InitEdgeLen = FMath::Max(1.0, InitEdgeVec.Size());
	LastTravelDirLocal = (InitEdgeVec / InitEdgeLen) * double(TravelSign);
	const bool bWasStem = bIsStem;
	const EOrbitalZiplineMode ZipMode = Net->GetMode();
	const bool bRadial = (ZipMode == EOrbitalZiplineMode::MeridianRadial);
	bool bReachedShuttleEnd = false;
	bool bReachedDeadEndLeaf = false;

	auto AdvanceAlongRail = [&](double StepCm)
	{
		double Remaining = StepCm;
		for (int32 Iter = 0; Iter < 4 && Remaining > 1e-2; ++Iter)
		{
			if (!Net->GetEdgeEndpointsLocal(EdgeIndex, A, B, NodeA, NodeB, bIsStem))
			{
				break;
			}
			const FVector EdgeVec = B - A;
			const double EdgeLen = FMath::Max(1.0, EdgeVec.Size());
			const double DistToEnd = (TravelSign > 0)
				? (1.0 - SegmentT) * EdgeLen
				: SegmentT * EdgeLen;

			if (Remaining < DistToEnd)
			{
				SegmentT = FMath::Clamp(SegmentT + double(TravelSign) * (Remaining / EdgeLen), 0.0, 1.0);
				LastTravelDirLocal = (EdgeVec / EdgeLen) * double(TravelSign);
				break;
			}

			Remaining -= DistToEnd;
			const int32 ArrivedNode = (TravelSign > 0) ? NodeB : NodeA;
			const FVector LookDirLocal = NetT.InverseTransformVectorNoScale(Owner.GetViewQuat().GetForwardVector()).GetSafeNormal();
			int32 NextSign = 1;
			const int32 NextEdge = Net->ChooseNextOverheadEdge(ArrivedNode, EdgeIndex, LookDirLocal, NextSign);
			if (NextEdge == INDEX_NONE)
			{
				SegmentT = (TravelSign > 0) ? 1.0 : 0.0;
				if (bRadial)
				{
					bReachedShuttleEnd = true;
				}
				else if (!bIsStem)
				{
					// 圣匣正反面（Face 0 / Face 1）的叶节点无出边，自动平顺下索避免无限卡死在端点
					bReachedDeadEndLeaf = true;
				}
				break;
			}

			EdgeIndex = NextEdge;
			TravelSign = NextSign;
			if (Net->GetEdgeEndpointsLocal(EdgeIndex, A, B, NodeA, NodeB, bIsStem))
			{
				SegmentT = (NextSign > 0) ? 0.0 : 1.0;
				LastTravelDirLocal = (B - A).GetSafeNormal() * double(NextSign);
			}
			if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(&Owner))
			{
				Audio->PlaySFX2D(ESanctumSFX::DroneLock, 0.32f, 1.55f);
			}
		}
	};

	if (Phase == EZiplinePhase::Latching)
	{
		if (!bRadial)
		{
			AdvanceAlongRail(double(Speed) * 0.35 * double(DeltaSeconds));
		}
		Net->GetEdgeEndpointsLocal(EdgeIndex, A, B, NodeA, NodeB, bIsStem);
		const FVector TargetLocal = ComputeHangPosLocal(FMath::Lerp(A, B, SegmentT), LastTravelDirLocal, bIsStem, ZipMode);
		const FVector ToTarget = TargetLocal - RiderLocalPos;
		const double Dist = ToTarget.Size();
		const double PullStep = double(LatchSpeed) * double(DeltaSeconds);
		if (Dist <= FMath::Max(60.0, PullStep))
		{
			RiderLocalPos = TargetLocal;
			Phase = EZiplinePhase::Riding;
		}
		else
		{
			RiderLocalPos += (ToTarget / Dist) * PullStep;
		}
	}
	else
	{
		AdvanceAlongRail(double(Speed) * double(DeltaSeconds));
		if (bRadial)
		{
			// 根据实际边长（含 HullScale）计算起止停靠位置，不再写死 33900 cm
			const double SpanLen = FMath::Max(1000.0, FVector::Distance(A, B));
			const double InnerStopT = 250.0 / SpanLen;
			const double OuterStopT = 1.0 - (100.0 / SpanLen);
			if (TravelSign < 0 && SegmentT <= InnerStopT)
			{
				SegmentT = InnerStopT;
				bReachedShuttleEnd = true;
			}
			else if (TravelSign > 0 && SegmentT >= OuterStopT)
			{
				SegmentT = OuterStopT;
				bReachedShuttleEnd = true;
			}
		}
		Net->GetEdgeEndpointsLocal(EdgeIndex, A, B, NodeA, NodeB, bIsStem);
		RiderLocalPos = ComputeHangPosLocal(FMath::Lerp(A, B, SegmentT), LastTravelDirLocal, bIsStem, ZipMode);
	}

	const FVector TargetWorld = NetT.TransformPosition(RiderLocalPos);
	Owner.SetActorLocation(TargetWorld, false, nullptr, ETeleportType::None);
	if (UOrbitalMovementComponent* Move = Owner.GetOrbitalMovement())
	{
		Move->Velocity = NetT.TransformVectorNoScale(LastTravelDirLocal).GetSafeNormal() * Speed;
		Move->SyncSavedBaseTransform();
	}

	if (bRadial && bReachedShuttleEnd && Phase == EZiplinePhase::Riding)
	{
		const int32 ArrivalSign = TravelSign;
		const FVector R = FVector(0.0, RiderLocalPos.Y, RiderLocalPos.Z).GetSafeNormal();
		const FVector Tangent = FVector::CrossProduct(FVector::ForwardVector, R).GetSafeNormal();
		const FVector LookLocal = NetT.InverseTransformVectorNoScale(Owner.GetViewQuat().GetForwardVector());
		const double LookDot = FVector::DotProduct(LookLocal, Tangent);
		// 正视/背视切线夹角极小时采用确定性 +1.0（顺行方向），避免原 Dot(Pos, Tangent)==0 浮点噪声
		const double TSign = (FMath::Abs(LookDot) >= 0.1) ? ((LookDot >= 0.0) ? 1.0 : -1.0) : 1.0;
		const FVector ExitLocalVel = (ArrivalSign < 0)
			? (Tangent * (TSign * 950.0))
			: (Tangent * (TSign * 500.0));
		const FVector ExitWorldVel = NetT.TransformVectorNoScale(ExitLocalVel);
		DismountZipline(Owner, false);
		if (UOrbitalMovementComponent* Move = Owner.GetOrbitalMovement())
		{
			Move->Velocity = ExitWorldVel;
			Move->SyncSavedBaseTransform();
		}
		DismountDragTimer = 0.f;
		RadialArrivalGlideTimer = (ArrivalSign < 0) ? 2.2f : 1.2f;
		if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(&Owner))
		{
			Audio->PlaySFX2D(ESanctumSFX::DroneStall, 0.38f, 1.2f);
		}
		return;
	}

	if (bReachedDeadEndLeaf && Phase == EZiplinePhase::Riding)
	{
		DismountZipline(Owner, true);
		return;
	}

	if (bWasStem && !bIsStem)
	{
		ViewAlignTimer = 0.85f;
	}
	if (UOrbitalReferenceFrameComponent* RefFrame = Owner.GetReferenceFrameComponent())
	{
		if (bIsStem)
		{
			RefFrame->UpdateOrientation(Owner, Owner.GetOrbitalMovement(), DeltaSeconds);
		}
		else
		{
			const FVector RailPointLocal = FMath::Lerp(A, B, SegmentT);
			const FVector RailUpLocal = ComputeRailUpLocal(RailPointLocal, LastTravelDirLocal, ZipMode);
			const FVector RailUpWorld = NetT.TransformVectorNoScale(RailUpLocal).GetSafeNormal();
			const FVector TravelDirWorld = NetT.TransformVectorNoScale(LastTravelDirLocal).GetSafeNormal();
			const bool bAlignPitchYaw = (ViewAlignTimer > 0.f);
			ViewAlignTimer = FMath::Max(0.f, ViewAlignTimer - DeltaSeconds);
			RefFrame->ApplyZiplineViewAlignment(RailUpWorld, TravelDirWorld, bAlignPitchYaw, DeltaSeconds);
		}
	}
}

void UOrbitalZiplineRiderComponent::TickDismountDrag(
	AOrbitalCharacter& Owner,
	UOrbitalMovementComponent& Move,
	float PendingMoveForward,
	float PendingMoveRight,
	float DeltaSeconds)
{
	if (DismountDragTimer <= 0.f)
	{
		return;
	}
	const FOrbitalZiplineTuning& Tune = GetActiveTuning(Owner.GetStageActor());
	DismountDragTimer = FMath::Max(0.f, DismountDragTimer - DeltaSeconds);
	if (Owner.IsPiloting() || Move.IsMovingOnGround())
	{
		DismountDragTimer = 0.f;
		return;
	}
	if (!Owner.IsInZeroG() && Move.IsFalling())
	{
		const FVector GravDir = Owner.GetActiveGravityDir().GetSafeNormal();
		if (!GravDir.IsNearlyZero())
		{
			const float VertSpeed = float(FVector::DotProduct(Move.Velocity, GravDir));
			FVector LateralVel = Move.Velocity - GravDir * double(VertSpeed);
			const float LatSpeed = float(LateralVel.Size());
			if (LatSpeed > 1.f)
			{
				const bool bHasMoveInput = !FMath::IsNearlyZero(PendingMoveForward, 0.05f)
					|| !FMath::IsNearlyZero(PendingMoveRight, 0.05f);
				if (LatSpeed > Tune.DismountAirControlFloor)
				{
					const float Excess = LatSpeed - Tune.DismountAirControlFloor;
					const float NewSpeed = Tune.DismountAirControlFloor
						+ Excess * FMath::Exp(-Tune.DismountExcessDragRate * DeltaSeconds);
					LateralVel *= double(NewSpeed / LatSpeed);
				}
				else if (!bHasMoveInput)
				{
					LateralVel *= double(FMath::Exp(-Tune.DismountIdleDragRate * DeltaSeconds));
				}
				Move.Velocity = LateralVel + GravDir * double(VertSpeed);
			}
		}
	}
	else if (Owner.IsInZeroG() && !Owner.IsThrusterActive())
	{
		const float CurSpeed = float(Move.Velocity.Size());
		if (CurSpeed > Tune.DismountZeroGFloor)
		{
			const float NewSpeed = Tune.DismountZeroGFloor
				+ (CurSpeed - Tune.DismountZeroGFloor) * FMath::Exp(-Tune.DismountZeroGDragRate * DeltaSeconds);
			Move.Velocity *= double(NewSpeed / CurSpeed);
		}
	}
}

void UOrbitalZiplineRiderComponent::TickTimers(const AOrbitalCharacter& Owner, float DeltaSeconds)
{
	ReboardCooldown = FMath::Max(0.f, ReboardCooldown - DeltaSeconds);
	if (RadialArrivalGlideTimer > 0.f)
	{
		const UOrbitalMovementComponent* Move = Owner.GetOrbitalMovement();
		if (Owner.IsPiloting() || Owner.IsInZeroG() || IsRiding() || (Move && Move->IsMovingOnGround()))
		{
			RadialArrivalGlideTimer = 0.f;
		}
		else
		{
			RadialArrivalGlideTimer = FMath::Max(0.f, RadialArrivalGlideTimer - DeltaSeconds);
		}
	}
}
