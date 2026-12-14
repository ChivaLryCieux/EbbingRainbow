// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Legacy/RelicDeck/RelicCardTypes.h"
#include "RelicPillarActor.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * 3D 实物命柱 Cube Actor（可由用户在 Lvl_Hall 棋盘四周随意摆放，亦可由 ARelicGoBoardActor 自动补齐）：
 *  - 通过 TableId + OwnerTeam + PillarSlotIndex(0..2) 与 9×9 棋盘校验台绑定；
 *  - 零数字纯实物表达：柱体高度与顶部发光能量带随 HP/MaxHP 等比缩降；
 *  - 受击触发短暂高光闪烁与微震，归零时熄灭并倾斜塌缩为灰烬残骸；
 *  - 若该命柱当前直接生长在棋盘内部（State.bOnBoard=true），外围 Cube 自动隐藏，由盘内柱接管表现。
 */
UCLASS(Blueprintable, ClassGroup = "EbbingRainbow|RelicDeck")
class EBBINGRAINBOW_API ARelicPillarActor : public AActor
{
	GENERATED_BODY()

public:
	ARelicPillarActor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	/** 同步当前命柱实时血量状态 */
	void ApplyPillarState(const FRelicPillarState& State, bool bAnimateHit);

	bool IsHiddenForBoard() const { return bOnBoardHidden; }
	bool IsShattered() const { return CurrentHP <= 0; }
	int32 GetActiveShardCount() const { return ActiveShards.Num(); }
	int32 GetCurrentHP() const { return CurrentHP; }
	int32 GetCurrentMaxHP() const { return CurrentMaxHP; }

	/** 同桌配对标识（需与 ARelicGoBoardActor::TableId 一致） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Table")
	FName TableId = TEXT("Default");

	/** 归属阵营（Player=左下/左侧己方柱；Enemy=右侧敌方柱） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Pillar")
	ERelicGoTeam OwnerTeam = ERelicGoTeam::Enemy;

	/** 命柱槽位序号 (0..2) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Pillar", meta = (ClampMin = "0", ClampMax = "2"))
	int32 PillarSlotIndex = 0;

	/** 基础 Cube 边长 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Pillar", meta = (ClampMin = "4.0", Units = "cm"))
	float CubeSizeCm = 11.5f;

	/** 己方完好柱体颜色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Appearance")
	FLinearColor PlayerBodyColor = FLinearColor::FromSRGBColor(FColor(28, 66, 62));

	/** 己方顶部发光带颜色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Appearance")
	FLinearColor PlayerGlowColor = FLinearColor(0.12f, 0.88f, 0.56f, 1.0f);

	/** 敌方完好柱体颜色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Appearance")
	FLinearColor EnemyBodyColor = FLinearColor::FromSRGBColor(FColor(74, 24, 28));

	/** 敌方顶部发光带颜色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Appearance")
	FLinearColor EnemyGlowColor = FLinearColor(0.96f, 0.16f, 0.14f, 1.0f);

	/** 碎裂后的灰烬残骸颜色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Appearance")
	FLinearColor BrokenBodyColor = FLinearColor::FromSRGBColor(FColor(34, 34, 38));

	/** 可选外部静态网格覆盖 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|ArtOverrides")
	TObjectPtr<UStaticMesh> PillarMeshOverride;

	/** 可选外部材质覆盖 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|ArtOverrides")
	TObjectPtr<UMaterialInterface> PillarMaterialOverride;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> RootScene;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BasePedestalMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> VisualPivot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> PillarCubeMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> GlowBandMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> RubbleMeshISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> ShatterFlashLight;

private:
	struct FPillarShard
	{
		TObjectPtr<UStaticMeshComponent> MeshComp = nullptr;
		FVector RelPos = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		FRotator Rot = FRotator::ZeroRotator;
		FRotator AngVel = FRotator::ZeroRotator;
		FVector BaseScale = FVector::OneVector;
		float HalfExtentZ = 1.0f;
		float Elapsed = 0.0f;
		float Duration = 1.05f;
	};

	void EnsureDynamicMaterials();
	void RebuildVisuals(float AlphaHeight);
	void TriggerShatterBurst();
	void UpdateShatterBurst(float DeltaSeconds);
	void CleanupShatterShards();

	UPROPERTY() TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> CylinderMesh;
	UPROPERTY() TObjectPtr<UMaterialInterface> SolidPBRBaseMat;
	UPROPERTY() TObjectPtr<UMaterialInterface> EmissiveBaseMat;

	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BaseMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BodyMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GlowMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> RubbleMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ShatterRingMID;

	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ShatterRingMesh;
	TArray<FPillarShard> ActiveShards;
	float ShatterRingElapsed = 0.0f;
	float ShatterRingDuration = 0.38f;
	float ShatterFlashTimer = 0.0f;
	float ShatterFlashDuration = 0.28f;

	int32 CurrentHP = 1;
	int32 CurrentMaxHP = 1;
	bool bOnBoardHidden = false;
	bool bHasAppliedStateOnce = false;

	float TargetHeightAlpha = 1.0f;
	float DisplayedHeightAlpha = 1.0f;
	float HitFlashTimer = 0.0f;
	float HitShakePhase = 0.0f;
	float PulseAccum = 0.0f;
};
