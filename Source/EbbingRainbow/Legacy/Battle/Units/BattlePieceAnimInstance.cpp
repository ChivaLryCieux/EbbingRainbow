// Copyright Ebbing Rainbow. All Rights Reserved.

#include "Legacy/Battle/Units/BattlePieceAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "BonePose.h"

void FBattlePieceAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);

	if (const UBattlePieceAnimInstance* Piece = Cast<UBattlePieceAnimInstance>(InAnimInstance))
	{
		IdleAnim = IsValid(Piece->IdleAnim) ? Piece->IdleAnim : nullptr;
		MoveAnim = IsValid(Piece->MoveAnim) ? Piece->MoveAnim : nullptr;
		AttackAnim = IsValid(Piece->AttackAnim) ? Piece->AttackAnim : nullptr;

		IdleTime = Piece->IdleTime;
		MoveTime = Piece->MoveTime;
		MoveWeight = Piece->MoveWeight;

		AttackTime = Piece->AttackElapsed;
		AttackWeight = 0.0f;
		if (Piece->AttackDuration > KINDA_SMALL_NUMBER && AttackAnim)
		{
			const double Norm = Piece->AttackElapsed / Piece->AttackDuration;
			const float FadeIn = FMath::Clamp(static_cast<float>(Piece->AttackElapsed / 0.08), 0.0f, 1.0f);
			const float FadeOut = FMath::Clamp(static_cast<float>((Piece->AttackDuration - Piece->AttackElapsed) / 0.10), 0.0f, 1.0f);
			AttackWeight = (Norm >= 0.0 && Norm < 1.0) ? FMath::Min(FadeIn, FadeOut) : 0.0f;
		}

		HitAlpha = (Piece->HitDuration > KINDA_SMALL_NUMBER)
			? FMath::Clamp(Piece->HitRemaining / Piece->HitDuration, 0.0f, 1.0f)
			: 0.0f;
		HitFromDirCS = Piece->HitFromDirCS;
	}
}

bool FBattlePieceAnimInstanceProxy::Evaluate(FPoseContext& Output)
{
	Output.ResetToRefPose();

	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	if (!Bones.IsValid())
	{
		return true;
	}

	FAnimationPoseData OutData(Output);
	if (IdleAnim)
	{
		IdleAnim->GetAnimationPose(OutData, FAnimExtractContext(IdleTime, false));
	}

	if (MoveWeight > 0.005f && MoveAnim)
	{
		FCompactPose MovePose;
		MovePose.SetBoneContainer(&Bones);
		FBlendedCurve MoveCurve;
		MoveCurve.InitFrom(Output.Curve);
		UE::Anim::FStackAttributeContainer MoveAttrs;
		FAnimationPoseData MoveData(MovePose, MoveCurve, MoveAttrs);

		MoveAnim->GetAnimationPose(MoveData, FAnimExtractContext(MoveTime, false));
		FAnimationRuntime::BlendTwoPosesTogetherInPlace(OutData, MoveData, 1.0f - MoveWeight);
	}

	if (AttackWeight > 0.005f && AttackAnim)
	{
		FCompactPose AttackPose;
		AttackPose.SetBoneContainer(&Bones);
		FBlendedCurve AttackCurve;
		AttackCurve.InitFrom(Output.Curve);
		UE::Anim::FStackAttributeContainer AttackAttrs;
		FAnimationPoseData AttackData(AttackPose, AttackCurve, AttackAttrs);

		AttackAnim->GetAnimationPose(AttackData, FAnimExtractContext(AttackTime, false));
		FAnimationRuntime::BlendTwoPosesTogetherInPlace(OutData, AttackData, 1.0f - AttackWeight);
	}

	// 受击顿挫: 绕来袭垂直轴向后轻倾
	if (HitAlpha > 0.005f && Output.Pose.GetNumBones() > 1)
	{
		const float StaggerEnv = FMath::Pow(HitAlpha, 0.7f);
		const float Rattle = 1.0f + 0.16f * FMath::Sin(HitAlpha * 24.0f);
		const float TiltAngle = FMath::DegreesToRadians(12.0f) * StaggerEnv * Rattle;

		FVector FlatFrom(HitFromDirCS.X, HitFromDirCS.Y, 0.0f);
		if (!FlatFrom.Normalize())
		{
			FlatFrom = FVector(1.0f, 0.0f, 0.0f);
		}
		FVector HitAxisCS = FVector::CrossProduct(FlatFrom, FVector::UpVector).GetSafeNormal();
		if (HitAxisCS.IsNearlyZero())
		{
			HitAxisCS = FVector(0.0f, 1.0f, 0.0f);
		}

		FCSPose<FCompactPose> RefCSPose;
		RefCSPose.InitPose(Output.Pose);

		const FCompactPoseBoneIndex BodyIdx(1);
		const FCompactPoseBoneIndex ParentIdx = Output.Pose.GetParentBoneIndex(BodyIdx);
		const FQuat ParentCSRot = (ParentIdx != INDEX_NONE)
			? RefCSPose.GetComponentSpaceTransform(ParentIdx).GetRotation()
			: FQuat::Identity;

		const FVector AxisInParent = ParentCSRot.UnrotateVector(HitAxisCS).GetSafeNormal();
		if (!AxisInParent.IsNearlyZero())
		{
			FTransform& LocalT = Output.Pose[BodyIdx];
			LocalT.SetRotation((FQuat(AxisInParent, TiltAngle) * LocalT.GetRotation()).GetNormalized());
		}
	}

	return true;
}

void UBattlePieceAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	const double IdleLen = IdleAnim ? FMath::Max(0.1, static_cast<double>(IdleAnim->GetPlayLength())) : 2.0;
	IdleTime = FMath::Fmod(IdleTime + static_cast<double>(DeltaSeconds), IdleLen);

	const float TargetWeight = bIsMoving ? 1.0f : 0.0f;
	MoveWeight = FMath::FInterpTo(MoveWeight, TargetWeight, DeltaSeconds, bIsMoving ? 12.0f : 9.0f);
	if (MoveWeight > 0.005f)
	{
		const double MoveLen = MoveAnim ? FMath::Max(0.1, static_cast<double>(MoveAnim->GetPlayLength())) : 1.0;
		const float SpeedRatio = bIsMoving ? FMath::Clamp(CurrentMoveSpeed / 480.0f, 0.75f, 1.75f) : 1.0f;
		MoveTime = FMath::Fmod(MoveTime + static_cast<double>(DeltaSeconds) * SpeedRatio, MoveLen);
	}

	if (AttackDuration > KINDA_SMALL_NUMBER)
	{
		AttackElapsed += static_cast<double>(DeltaSeconds);
		if (AttackElapsed >= AttackDuration)
		{
			AttackElapsed = 0.0;
			AttackDuration = 0.0;
		}
	}

	if (HitRemaining > 0.0f)
	{
		HitRemaining = FMath::Max(0.0f, HitRemaining - DeltaSeconds);
	}
}

void UBattlePieceAnimInstance::ConfigureAnimations(
	UAnimSequence* InIdle, UAnimSequence* InMove, UAnimSequence* InAttack, float InSeedPhase)
{
	IdleAnim = InIdle;
	MoveAnim = InMove;
	AttackAnim = InAttack;

	const double IdleLen = IdleAnim ? FMath::Max(0.1, static_cast<double>(IdleAnim->GetPlayLength())) : 2.0;
	IdleTime = FMath::Fmod(static_cast<double>(FMath::Abs(InSeedPhase)), IdleLen);
	MoveTime = 0.0;
}

void UBattlePieceAnimInstance::SetMoving(bool bInMoving, float InMoveSpeed)
{
	bIsMoving = bInMoving;
	CurrentMoveSpeed = InMoveSpeed;
}

float UBattlePieceAnimInstance::TriggerAttack()
{
	if (!AttackAnim)
	{
		return 0.0f;
	}
	AttackDuration = FMath::Max(0.2, static_cast<double>(AttackAnim->GetPlayLength()));
	AttackElapsed = 0.001;
	return static_cast<float>(AttackDuration);
}

void UBattlePieceAnimInstance::TriggerHit(const FVector& ComponentSpaceFromDir, float Duration)
{
	HitDuration = FMath::Max(Duration, 0.12f);
	HitRemaining = HitDuration;
	HitFromDirCS = ComponentSpaceFromDir.GetSafeNormal();
	if (HitFromDirCS.IsNearlyZero())
	{
		HitFromDirCS = FVector(1.0f, 0.0f, 0.0f);
	}
}
