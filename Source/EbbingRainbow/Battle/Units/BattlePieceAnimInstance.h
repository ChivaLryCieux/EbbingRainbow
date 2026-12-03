// Copyright Ebbing Rainbow. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "BattlePieceAnimInstance.generated.h"

class UAnimSequence;

/**
 * 战棋定制骨骼棋子动画代理:
 * 工作线程只读写 PreUpdate 同步后的时间戳与动画序列指针。
 */
struct FBattlePieceAnimInstanceProxy : public FAnimInstanceProxy
{
public:
	FBattlePieceAnimInstanceProxy() = default;
	explicit FBattlePieceAnimInstanceProxy(UAnimInstance* InAnimInstance)
		: FAnimInstanceProxy(InAnimInstance)
	{
	}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	TObjectPtr<UAnimSequence> IdleAnim = nullptr;
	TObjectPtr<UAnimSequence> MoveAnim = nullptr;
	TObjectPtr<UAnimSequence> AttackAnim = nullptr;

	double IdleTime = 0.0;
	double MoveTime = 0.0;
	float MoveWeight = 0.0f;
	double AttackTime = 0.0;
	float AttackWeight = 0.0f;

	float HitAlpha = 0.0f;
	FVector HitFromDirCS = FVector(1.0f, 0.0f, 0.0f);
};

/**
 * 战棋四款定制棋子 (磐/燧/霆/蚀) 的纯 C++ 骨骼动画实例:
 * - 待机: 循环播放 AS_Unit*_Idle（加随机初始相位错峰）
 * - 移动: 按移动速度缩放播放速率并平滑混合到 AS_Unit*_Move
 * - 攻击: 触发一次性 AS_Unit*_Attack 叠加混合
 * - 受击: 基于来袭方向施加程序化骨架顿挫倾斜
 */
UCLASS(Transient)
class EBBINGRAINBOW_API UBattlePieceAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	/** 绑定待机/移动/攻击动画序列与初始相位偏移 */
	void ConfigureAnimations(UAnimSequence* InIdle, UAnimSequence* InMove, UAnimSequence* InAttack, float InSeedPhase);

	/** 同步移动状态与速度 (cm/s) */
	void SetMoving(bool bInMoving, float InMoveSpeed);

	/** 触发一次攻击动作，返回有效动画时长 (秒) */
	float TriggerAttack();

	/** 触发一次方向性受击顿挫 (组件空间来源方向) */
	void TriggerHit(const FVector& ComponentSpaceFromDir, float Duration = 0.35f);

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override
	{
		return new FBattlePieceAnimInstanceProxy(this);
	}

	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override
	{
		delete InProxy;
	}

private:
	friend struct FBattlePieceAnimInstanceProxy;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> IdleAnim = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> MoveAnim = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AttackAnim = nullptr;

	double IdleTime = 0.0;
	double MoveTime = 0.0;
	bool bIsMoving = false;
	float CurrentMoveSpeed = 0.0f;
	float MoveWeight = 0.0f;

	double AttackElapsed = 0.0;
	double AttackDuration = 0.0;

	float HitRemaining = 0.0f;
	float HitDuration = 0.35f;
	FVector HitFromDirCS = FVector(1.0f, 0.0f, 0.0f);
};
