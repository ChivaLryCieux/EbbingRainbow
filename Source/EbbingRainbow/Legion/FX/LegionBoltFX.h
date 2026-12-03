// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Experimental/LegionBattle/LegionTypes.h"
#include "LegionBoltFX.generated.h"

class ALegionGameMode;
class UInstancedStaticMeshComponent;

/**
 * 光弹显示层 —— 唯一职责是把模拟数据 (Bullets / BoltGhosts / TracerBeams / BoltEvents)
 * 逐帧翻译成实例化面片, 不回写模拟, 不碰随机数。
 *
 * 渲染载体: 单个 UInstancedStaticMeshComponent (/Engine/BasicShapes/Plane 面片)。
 * 朝向数学全部在 C++ 完成: 弹体面片局部 X 轴对准飞行方向, 绕 X 轴 roll 使面片法线
 * 尽量对准相机 (ISM 材质 WPO 在实例变换之前求值、拿不到逐实例旋转, 材质内做朝向是绕路;
 * 反正每帧都要重写全部实例变换, roll 计算零额外成本)。材质只做 UV 塑形。
 *
 * 实例池固定 512 槽, 每帧顺序填充: 在飞子弹 → 命中收尾 → 齐射曳光 → 事件闪光,
 * 余槽零缩放隐藏。逐实例自定义数据: [0]=阵营(0我/1敌) [1]=透明度 [2]=类型(0光弹/1闪光) [3]=随机种子。
 */
UCLASS()
class EBBINGRAINBOW_API ULegionBoltFX : public UObject
{
	GENERATED_BODY()

public:
	/** 由 GameMode 在 BeginPlay 调用: 创建并注册实例组件到世界 */
	void Initialize(ALegionGameMode* Owner);

	/** 由 GameMode 在 Tick 的 SimulateBullets 之后调用: 重写全部实例 */
	void UpdateVisuals(float DeltaSeconds);

private:
	struct FFlash
	{
		FVector Pos = FVector::ZeroVector;
		float Age = 0.0f;
		float Life = 0.1f;
		float BaseSize = 40.0f;
		ELegionTeam Team = ELegionTeam::Player;
		float Seed = 0.0f;
	};

	/** 构造绕飞行轴面向相机的实例变换 (X=飞行方向, 面片法线尽量对准相机) */
	FTransform MakeBoltTransform(const FVector& HeadPos, const FVector& DirN, float LenCm,
		float WidthCm, const FVector& CamPos) const;

	void WriteInstance(int32 Slot, const FTransform& T, float Faction, float Alpha, float Type, float Seed);
	void ConsumeEvents(ALegionGameMode* GM, const FVector& CamPos);

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> InstComp;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> BoltMaterial;

	TArray<FFlash> Flashes;
	int32 PoolSize = 0;
	int32 FrameSeedCounter = 0;

	/** 光弹设定长度 (cm) —— 1.6m 发光体 */
	float BoltLengthCm = 200.0f;
	/** 面片宽度基准 (cm): 辉光总宽约 12cm + 余量 */
	float BoltWidthCm = 30.0f;
	/** 最远多少 cm 内保证屏幕宽度不窄于 1.5px 的宽度放大上限 (倍率) */
	float MaxWidthBoost = 6.0f;
};
