#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ERNPCActor.generated.h"

class UStaticMesh;
class UStaticMeshComponent;

/**
 * 通用可摆放 NPC Actor（支持静止关卡与公转轨道关卡）：
 * - 在 Home 周围 WanderRadius 半径内随机游走（全在父级局部空间计算，随星体公转无漂移）
 * - 靠近按 F 交互，NPC 平滑转向玩家并进入对话系统
 * - 可选被动触发对话（bEnablePassiveTrigger）：玩家进入触发半径（可选需先迈步）自动开聊
 * - 支持挂载 BendylabStudios 配送机器人等任意静态网格体
 */
UCLASS(Placeable, Blueprintable)
class EBBINGRAINBOW_API AERNPCActor : public AActor
{
	GENERATED_BODY()

public:
	static constexpr TCHAR DefaultDeliveryBotMeshPath[] =
		TEXT("/Game/BendylabStudios/BLS_DeliveryRobot_v1/Mesh/SM_DeliveryRobot_v1.SM_DeliveryRobot_v1");

	AERNPCActor();

	virtual void PostRegisterAllComponents() override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	/** 由代码动态生成后调用：刷新模型、记录父级局部初始姿态并重置游走状态。 */
	UFUNCTION(BlueprintCallable, Category = "NPC")
	void InitializeNPC();

	UFUNCTION(BlueprintPure, Category = "NPC")
	FName GetEffectiveNpcId() const;

	UFUNCTION(BlueprintPure, Category = "NPC")
	FName GetDialogueId() const { return DialogueId; }

	UFUNCTION(BlueprintPure, Category = "NPC")
	FName GetPassiveDialogueId() const { return PassiveDialogueId.IsNone() ? DialogueId : PassiveDialogueId; }

	UFUNCTION(BlueprintPure, Category = "NPC")
	FString GetDisplayName() const { return DisplayName; }

	UFUNCTION(BlueprintPure, Category = "NPC")
	float GetInteractRadius() const { return InteractRadius; }

	UFUNCTION(BlueprintPure, Category = "NPC")
	bool IsPassiveTriggerEnabled() const { return bEnablePassiveTrigger; }

	UFUNCTION(BlueprintPure, Category = "NPC")
	float GetPassiveTriggerRadius() const { return PassiveTriggerRadius; }

	UFUNCTION(BlueprintPure, Category = "NPC")
	bool DoesPassiveRequireMove() const { return bPassiveTriggerRequiresMove; }

	UFUNCTION(BlueprintPure, Category = "NPC")
	float GetPassiveMoveThreshold() const { return PassiveMoveThresholdCm; }

	UFUNCTION(BlueprintPure, Category = "NPC")
	bool IsPassiveTriggerOnce() const { return bPassiveTriggerOnce; }

	UFUNCTION(BlueprintPure, Category = "NPC")
	bool DoesPassiveRequireLOS() const { return bPassiveRequireLineOfSight; }

	UFUNCTION(BlueprintPure, Category = "NPC")
	bool IsInteractable() const { return bInteractable; }

	UFUNCTION(BlueprintPure, Category = "NPC")
	FVector GetFocalWorldLocation() const;

	UFUNCTION(BlueprintPure, Category = "NPC")
	FVector GetMarkerWorldLocation() const;

	/** 返回 NPC 所在的参考坐标系变换（若挂在父级 Actor/组件下则返回父级世界变换，否则返回 Identity）。 */
	FTransform GetParentSpaceTransform() const;

	/** 当前局部朝向（度，绕父级 Z 轴），供烟测与调试读取。 */
	float GetCurrentLocalYaw() const { return CurrentLocalYaw; }
	FVector GetHomeLocalLocation() const { return HomeLocalLocation; }
	FVector GetCurrentLocalLocation() const;
	bool IsMovingToWanderTarget() const { return !bIsWaitingAtTarget && bEnableWander; }

	/** 立即开始面向指定世界坐标（对话开始时由子系统调用）。 */
	void FaceWorldLocation(const FVector& WorldLocation, float DeltaSeconds, float OverrideTurnSpeedDeg = -1.f);

	void ConfigureGuideRobot(
		FName InNpcId,
		FName InDialogueId,
		float InWanderRadius,
		float InPassiveRadius,
		float InInteractRadius,
		float InMeshScale,
		float InMeshYawOffset);

	void SetBodyMeshPath(const FString& InMeshPath);
	void SetWanderEnabled(bool bEnabled) { bEnableWander = bEnabled; }
	void SetWanderRadius(float InRadius) { WanderRadius = FMath::Max(0.f, InRadius); }
	void SetPassiveTriggerConfig(
		bool bEnabled,
		float InRadius,
		bool bRequiresMove,
		bool bOnce,
		bool bHoldUntilTriggered,
		FName InDialogueId = NAME_None);

protected:
	/** 唯一标识（用于记录被动触发是否已执行）；为空时回退到 Actor 名称。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Identity")
	FName NpcId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Identity")
	FString DisplayName = TEXT("配送机器人");

	/** 主动按 F 交互时进入的对话 ID（对应 DT_Dialogue.csv）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Dialogue")
	FName DialogueId = TEXT("GuideBot_Intro");

	/** 被动触发时的对话 ID（为空时复用 DialogueId）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Dialogue")
	FName PassiveDialogueId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Dialogue")
	bool bInteractable = true;

	/** 按 F 触发对话的距离上限（厘米）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Dialogue", meta = (ClampMin = "80.0"))
	float InteractRadius = 260.f;

	/** 是否启用靠近被动触发对话（新游戏引导 NPC 或后续伏击/剧情 NPC 共用）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|PassiveTrigger")
	bool bEnablePassiveTrigger = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|PassiveTrigger", meta = (EditCondition = "bEnablePassiveTrigger", ClampMin = "40.0"))
	float PassiveTriggerRadius = 315.f;

	/** 为 true 时玩家必须在进入后有位移才触发被动对话，防止刚进关卡站立不动时瞬间弹出。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|PassiveTrigger", meta = (EditCondition = "bEnablePassiveTrigger"))
	bool bPassiveTriggerRequiresMove = true;

	/** 判定“迈出一步”的父级局部水平位移阈值（厘米）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|PassiveTrigger", meta = (EditCondition = "bEnablePassiveTrigger && bPassiveTriggerRequiresMove", ClampMin = "5.0"))
	float PassiveMoveThresholdCm = 22.f;

	/** 为 true 时同一局内仅被动触发一次（之后仍可按 F 主动对话）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|PassiveTrigger", meta = (EditCondition = "bEnablePassiveTrigger"))
	bool bPassiveTriggerOnce = true;

	/** 为 true 时在被动触发完成前保持原地待命，不随机走开。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|PassiveTrigger", meta = (EditCondition = "bEnablePassiveTrigger"))
	bool bHoldPositionUntilPassiveTriggered = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|PassiveTrigger", meta = (EditCondition = "bEnablePassiveTrigger"))
	bool bPassiveRequireLineOfSight = true;

	/** 是否在出生点附近随机游走。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Wander")
	bool bEnableWander = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Wander", meta = (ClampMin = "0.0"))
	float WanderRadius = 260.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Wander", meta = (ClampMin = "10.0"))
	float WanderSpeed = 115.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Wander", meta = (ClampMin = "0.1"))
	float WanderPauseMin = 1.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Wander", meta = (ClampMin = "0.1"))
	float WanderPauseMax = 3.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Wander", meta = (ClampMin = "30.0"))
	float TurnSpeedDeg = 180.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Wander", meta = (ClampMin = "60.0"))
	float DialogueTurnSpeedDeg = 320.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Wander")
	bool bFacePlayerWhenClose = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Wander")
	bool bSnapToGround = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Visual")
	FString BodyMeshPath = TEXT("/Game/BendylabStudios/BLS_DeliveryRobot_v1/Mesh/SM_DeliveryRobot_v1.SM_DeliveryRobot_v1");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Visual", meta = (ClampMin = "0.1"))
	float MeshScale = 1.25f;

	/** 若网格体正面朝向不是 +X，可在此旋转修正（SM_DeliveryRobot_v1 正面为 -X，故默认 180）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Visual")
	float MeshYawOffset = 180.f;

	/** 视线与交互射线瞄准高度（未缩放厘米）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Visual", meta = (ClampMin = "10.0"))
	float FocusHeight = 42.f;

	/** 头顶世界空间微标高度（未缩放厘米）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Visual", meta = (ClampMin = "20.0"))
	float MarkerHeight = 82.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Wander")
	int32 WanderSeed = 0;

private:
	void ApplyVisuals();
	void CaptureHomePose();
	bool PickNextWanderTarget(const FVector& CurrentLocal);
	bool TraceGroundHeight(const FVector& LocalPos, float& OutLocalZ) const;
	bool RotateTowardLocalYaw(float TargetLocalYaw, float DeltaSeconds, float SpeedDeg);

	UPROPERTY(VisibleAnywhere, Category = "NPC")
	TObjectPtr<USceneComponent> RootScene;

	UPROPERTY(VisibleAnywhere, Category = "NPC")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> LoadedBodyMesh;
	FString LoadedBodyMeshPath;

	FVector HomeLocalLocation = FVector::ZeroVector;
	FRotator HomeLocalRotation = FRotator::ZeroRotator;
	FVector WanderTargetLocal = FVector::ZeroVector;
	float CurrentLocalYaw = 0.f;
	float WanderWaitTimer = 0.f;
	bool bIsWaitingAtTarget = true;
	bool bInitialized = false;
	FRandomStream WanderRng;
};
