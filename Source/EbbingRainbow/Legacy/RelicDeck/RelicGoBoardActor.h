// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Legacy/RelicDeck/RelicCardTypes.h"
#include "Legacy/RelicDeck/RelicGoBoard.h"
#include "RelicGoBoardActor.generated.h"

class AHallPlayerController;
class ARelicPillarActor;
class UBoxComponent;
class UCameraComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class URectLightComponent;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTextRenderComponent;

DECLARE_DELEGATE_OneParam(FOn3DBoardCellClicked, FIntPoint);
DECLARE_DELEGATE_OneParam(FOn3DBoardQuadrantClicked, int32);
DECLARE_DELEGATE(FOn3DBoardSkipAnim);

/**
 * 3D 场景化 9×9 围棋实物桌台 Actor（UI 实物化 Phase 1 + HUD 融合）：
 *  - 独立可摆放于 Lvl_Hall 任意桌面（bShowPedestalTable=false）或地面（bShowPedestalTable=true）；
 *  - 纯棕色一体化实木棋盘、深胡桃木包边、深墨 9×9 刻线与星位，取消永久象限分割块；
 *  - 俯视相机拉远并向右侧偏移构图，在保留顶部/底部/右侧 HUD 留白的同时完整展现棋盘；
 *  - 支持由 UERRelicDeckPanel 接管出牌目标模式（选点/象限）并实时播报落子/翻面/滑移/提子动画。
 */
UCLASS(Blueprintable, ClassGroup = "EbbingRainbow|RelicDeck")
class EBBINGRAINBOW_API ARelicGoBoardActor : public AActor
{
	GENERATED_BODY()

public:
	ARelicGoBoardActor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	/** 视点是否满足交互距离与朝向要求；OutDistanceSq 供多交互物竞争 */
	bool IsInteractionCandidate(const FVector& ViewLocation, const FVector& ViewForward, float& OutDistanceSq) const;

	/** 进入 / 退出桌台聚焦视角 */
	void SetFocused(bool bInFocused, AHallPlayerController* InController);
	bool IsFocused() const { return bFocused; }
	FText GetInteractionPrompt() const { return InteractionPrompt; }

	/** 外部状态驱动接口（由 UERRelicDeckPanel 及后续 Phase 2/3 Actor 调用） */
	void SyncFromBoardSnapshot(
		const FRelicGoBoardSnapshot& InSnapshot,
		const TArray<FRelicPillarState>& InEnemyPillars,
		bool bAnimateDiff = true,
		const TArray<FIntPoint>* InAnimHighlightCells = nullptr,
		int32 InAnimHighlightQuadrant = -1);
	void PlayAnimSteps(const TArray<FRelicBoardAnimStep>& Steps);
	void SetEnemyIntentPreview(FIntPoint Cell, int32 Quadrant);
	void ClearEnemyIntentPreview();
	void SetGhostBoardPreview(const FRelicGoBoardSnapshot* InPrePlaySnapshot, const FRelicGoBoardSnapshot* InPostPlaySnapshot = nullptr);
	bool IsGhostPreviewActive() const { return bGhostPreviewActive; }
	bool IsPlayingAnimSteps() const { return PendingAnimSteps.IsValidIndex(AnimStepIdx); }
	void SkipAnimSteps();

	/** 同步外围 3D Cube 命柱状态（优先认领关卡中手摆的 ARelicPillarActor，不足槽位自动补齐） */
	void SyncPillarActors(
		const TArray<FRelicPillarState>& PlayerPillars,
		const TArray<FRelicPillarState>& EnemyPillars,
		bool bAnimateHit);
	int32 GetBoundPillarCount() const;

	/** HUD 联动控制接口（激活后保留棋子悬停测气与点击跳过演播） */
	void SetHUDTargetingState(ERelicTargetMode Mode, const TSet<int32>& ValidCellIndices, bool bCanClick);
	void ClearHUDTargetingState();
	bool IsHUDControlled() const { return bHUDControlled; }

	FOn3DBoardCellClicked On3DCellClicked;
	FOn3DBoardQuadrantClicked On3DQuadrantClicked;
	FOn3DBoardSkipAnim On3DSkipAnim;

	/** 坐桌交互接口（鼠标悬停射线 + 独立沙盒操作） */
	void UpdateCursorHit(const FHitResult& Hit);
	void ClearCursorHover();
	bool HandleLeftClick();
	bool HandleRightClick();
	bool SandboxQuadrantFlip(int32 QuadrantIdx = -1);
	bool SandboxQuadrantRotate(int32 QuadrantIdx = -1);
	void SandboxCyclePreset();
	void SandboxClearBoard();

	const FRelicGoBoard& GetBoard() const { return Board; }
	int32 GetActiveStoneCount() const;
	FIntPoint GetHoveredCell() const { return HoveredCell; }
	int32 GetHoveredQuadrant() const { return HoveredQuadrant; }

	/** 同桌配对标识 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Table")
	FName TableId = TEXT("Default");

	/** 若场景中未手摆满 3+3 根命柱 Cube，是否在棋盘左右自动生成默认命柱 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Pillars")
	bool bAutoSpawnMissingPillars = true;

	/** 9×9 棋盘外壳总宽 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Board", meta = (ClampMin = "40.0", Units = "cm"))
	float BoardWidthCm = 84.0f;

	/** 棋盘厚度 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Board", meta = (ClampMin = "2.0", Units = "cm"))
	float BoardThicknessCm = 6.0f;

	/** 纯棕色棋盘盘面颜色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Board")
	FLinearColor BoardWoodColor = FLinearColor::FromSRGBColor(FColor(158, 108, 56));

	/** 深胡桃木包边与底座颜色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Board")
	FLinearColor BoardBezelColor = FLinearColor::FromSRGBColor(FColor(84, 52, 26));

	/** 深墨色 9×9 网格线与星位颜色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Board")
	FLinearColor GridInkColor = FLinearColor::FromSRGBColor(FColor(28, 18, 10));

	/** 象牙白棋子颜色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Board")
	FLinearColor WhiteStoneColor = FLinearColor::FromSRGBColor(FColor(242, 238, 228));

	/** 哑光墨黑棋子颜色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Board")
	FLinearColor BlackStoneColor = FLinearColor::FromSRGBColor(FColor(18, 20, 24));

	/** true = 自带落地石柱桌座（地面兜底使用）；false = 仅棋盘本体，方便直接摆在自定义桌面上 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Board")
	bool bShowPedestalTable = false;

	/** 带底座时的桌底离地高度 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Board", meta = (ClampMin = "40.0", Units = "cm", EditCondition = "bShowPedestalTable"))
	float PedestalHeightCm = 82.0f;

	/** 聚焦推镜相对棋盘顶面中心的局部偏移（正对中轴对称俯视构图，消除歪斜并完整避让四周 HUD） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Camera")
	FVector FocusCameraOffset = FVector(-60.0f, 0.0f, 260.0f);

	/** 聚焦推镜注视点相对棋盘顶面中心的局部偏移 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Camera")
	FVector FocusCameraLookAtOffset = FVector(-10.0f, 0.0f, 0.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Camera", meta = (ClampMin = "30.0", ClampMax = "75.0"))
	float FocusCameraFOV = 54.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Lighting")
	bool bEnableTableLight = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Lighting", meta = (ClampMin = "0.0"))
	float TableLightIntensity = 12.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Interaction", meta = (ClampMin = "60.0", Units = "cm"))
	float InteractionRadius = 300.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Interaction", meta = (ClampMin = "-1.0", ClampMax = "1.0"))
	float MinViewDot = 0.20f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Interaction", meta = (ClampMin = "0.0", Units = "cm"))
	float CloseRangeOverride = 135.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|Interaction")
	FText InteractionPrompt = INVTEXT("E · 坐上 9×9 棋盘校验台");

	/** 可选美术资产覆盖槽位（留空则使用内置几何体与纯色 PBR 材质） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|ArtOverrides")
	TObjectPtr<UStaticMesh> BoardSlabMeshOverride;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|ArtOverrides")
	TObjectPtr<UStaticMesh> WhiteStoneMeshOverride;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|ArtOverrides")
	TObjectPtr<UStaticMesh> BlackStoneMeshOverride;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|ArtOverrides")
	TObjectPtr<UStaticMesh> BoardPillarMeshOverride;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|ArtOverrides")
	TObjectPtr<UMaterialInterface> BoardSlabMaterialOverride;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|ArtOverrides")
	TObjectPtr<UMaterialInterface> WhiteStoneMaterialOverride;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|ArtOverrides")
	TObjectPtr<UMaterialInterface> BlackStoneMaterialOverride;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RelicDeck|ArtOverrides")
	TObjectPtr<UMaterialInterface> BoardPillarMaterialOverride;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> RootScene;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> BoardPivot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> PedestalBaseMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> PedestalColumnMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BoardSlabMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BezelNorth;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BezelSouth;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BezelEast;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BezelWest;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> BoardHitBox;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> QuadrantPlatesISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> GridLinesISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> AxisLinesISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> StarPointsISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> HoverCursorISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> LibertyMarkersISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> AtariRingsISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> AtariEyesISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> EnemyIntentISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> PillarCapsISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> GhostWhiteStonesISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> GhostBlackStonesISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> GhostPillarsISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> GhostDiffRingsISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UCameraComponent> FocusCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<URectLightComponent> TableLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> SpawnFlashLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UTextRenderComponent> RimReadoutText;

private:
	enum class EStoneAnimType : uint8
	{
		None,
		DropIn,
		FlipInAir,
		SlideMove
	};

	struct FStoneSlotAnim
	{
		EStoneAnimType Type = EStoneAnimType::None;
		float Elapsed = 0.0f;
		float Duration = 0.24f;
		FVector StartRelPos = FVector::ZeroVector;
		FVector TargetRelPos = FVector::ZeroVector;
		ERelicGoCell StartVisualCell = ERelicGoCell::Empty;
		ERelicGoCell TargetVisualCell = ERelicGoCell::Empty;
		bool bSwappedMidFlip = false;
	};

	struct FGhostCaptureAnim
	{
		TObjectPtr<UStaticMeshComponent> MeshComp = nullptr;
		float Elapsed = 0.0f;
		float Duration = 0.28f;
		FVector StartRelPos = FVector::ZeroVector;
		FVector BaseScale = FVector::OneVector;
	};

	struct FSpawnPulseVFX
	{
		TObjectPtr<UStaticMeshComponent> RingMeshComp = nullptr;
		TObjectPtr<UStaticMeshComponent> BeamMeshComp = nullptr;
		TObjectPtr<UMaterialInstanceDynamic> RingMID = nullptr;
		TObjectPtr<UMaterialInstanceDynamic> BeamMID = nullptr;
		float Elapsed = 0.0f;
		float Duration = 0.38f;
		float BeamDuration = 0.22f;
		float StartScaleXY = 0.05f;
		float EndScaleXY = 0.16f;
		float BeamBaseScaleXY = 0.025f;
		float BeamHeightCm = 24.0f;
		float PeakStrength = 5.5f;
		FVector BaseRelPos = FVector::ZeroVector;
	};

	struct FBoardShardAnim
	{
		TObjectPtr<UStaticMeshComponent> MeshComp = nullptr;
		FVector RelPos = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		FRotator Rot = FRotator::ZeroRotator;
		FRotator AngVel = FRotator::ZeroRotator;
		FVector BaseScale = FVector::OneVector;
		float HalfExtentZ = 0.8f;
		float Elapsed = 0.0f;
		float Duration = 0.85f;
	};

	void RebuildGeometry();
	void EnsureDynamicMaterials();
	void InitStaticMeshComp(UStaticMeshComponent* Comp, UStaticMesh* Mesh, UMaterialInterface* Mat, bool bBlockPawn) const;
	void InitIndicatorISM(UInstancedStaticMeshComponent* ISM, UStaticMesh* Mesh) const;

	float GetCellStep() const;
	FVector GetBoardLocalCellPos(int32 X, int32 Y, float ExtraZ = 0.0f) const;
	float GetOnBoardPillarHeightCm(int32 X, int32 Y) const;
	FVector GetRestingStoneScale(ERelicGoCell CellType, int32 X = -1, int32 Y = -1) const;
	void ApplyStoneAppearance(UStaticMeshComponent* Comp, ERelicGoCell CellType) const;
	UStaticMeshComponent* GetOrCreateStoneSlot(int32 Index);

	void ApplyBoardSnapshotInternal(
		const FRelicGoBoardSnapshot& NewSnap,
		const TArray<FRelicPillarState>& NewEnemyPillars,
		bool bAnimateDiff,
		const TMap<int32, FIntPoint>* SlideFromMap = nullptr);
	void SpawnCaptureGhost(const FVector& StartRelPos, ERelicGoCell OldCell);
	void SpawnStoneArrivalVFX(const FVector& CellTopRelPos, ERelicGoCell CellType, bool bWithDropBeam, bool bIsCaptureBurst);
	void DiscoverOrSpawnPeripheralPillars();
	void CleanupTransientVisuals();

	void UpdateStoneAnimations(float DeltaSeconds);
	void RefreshDynamicIndicators();
	void UpdateRimReadout();
	void LoadPresetIndex(int32 PresetIdx);

	FRelicGoBoard Board;
	FRelicGoBoardSnapshot DisplayedSnapshot;
	TArray<FRelicPillarState> DisplayedEnemyPillars;

	TArray<TObjectPtr<UStaticMeshComponent>> StonePool;
	TArray<FStoneSlotAnim> StoneAnims;
	TArray<FGhostCaptureAnim> GhostAnims;
	TArray<FSpawnPulseVFX> SpawnVFXList;
	TArray<FBoardShardAnim> BoardShards;

	float SpawnFlashTimer = 0.0f;
	float SpawnFlashDuration = 0.24f;
	FLinearColor SpawnFlashColor = FLinearColor(1.0f, 0.86f, 0.55f, 1.0f);

	bool bPillarsDiscovered = false;
	TWeakObjectPtr<ARelicPillarActor> PlayerPillarActors[3];
	TWeakObjectPtr<ARelicPillarActor> EnemyPillarActors[3];

	TArray<FRelicBoardAnimStep> PendingAnimSteps;
	int32 AnimStepIdx = 0;
	float AnimStepTimer = 0.0f;

	FIntPoint HoveredCell = FIntPoint(-1, -1);
	int32 HoveredQuadrant = -1;
	FIntPoint EnemyIntentCell = FIntPoint(-1, -1);
	int32 EnemyIntentQuadrant = -1;
	TArray<FIntPoint> AnimHighlightCells;
	int32 AnimHighlightQuadrant = -1;

	bool bGhostPreviewActive = false;
	FRelicGoBoardSnapshot GhostPreviewSnapshot;
	TArray<FIntPoint> GhostDiffCells;

	bool bHUDControlled = false;
	ERelicTargetMode HUDTargetMode = ERelicTargetMode::None;
	TSet<int32> HUDValidCellIndices;
	bool bHUDCanClick = false;

	TWeakObjectPtr<AHallPlayerController> FocusedController;
	bool bFocused = false;
	int32 CurrentPresetIdx = 2;
	float PulseAccumTime = 0.0f;

	// 默认内置网格与材质缓存
	UPROPERTY() TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> SphereMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> CylinderMesh;

	UPROPERTY() TObjectPtr<UMaterialInterface> SolidPBRBaseMat;
	UPROPERTY() TObjectPtr<UMaterialInterface> EmissiveBaseMat;
	UPROPERTY() TObjectPtr<UMaterialInterface> GlassBaseMat;

	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BoardWoodMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BoardBezelMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GridInkMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> WhiteStoneMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BlackStoneMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BoardPillarMID;

	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GoldGlowMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CyanGlowMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> AmberGlowMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CrimsonGlowMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GhostWhiteMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GhostBlackMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GhostPillarMID;
};
