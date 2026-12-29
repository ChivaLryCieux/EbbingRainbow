#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Math/RandomStream.h"
#include "Templates/SubclassOf.h"
#include "UObject/WeakObjectPtr.h"
#include "Orbital/Oasis/OrbitalHabitat.h"
#include "Orbital/World/OrbitalSolarSystem.h"
#include "Sanctum/Architecture/SanctumRoomRegistry.h"
#include "Sanctum/Architecture/SanctumPlan.h"
#include "OrbitalReliquary.generated.h"

class AOrbitalOrbitPivot;
class AOrbitalReliquaryActor;
class AOrbitalReliquaryPillar;
class AOrbitalSpiderBoss;
class UBoxComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UOrbitalLocalISM;
class UOrbitalPillarLinks;
class UPointLightComponent;
class USceneComponent;
class UStaticMeshComponent;
struct FOasisMaterials;

namespace OrbitalReliquaryLayout
{
	inline constexpr int32 NumFaces = 6; // 0:-X, 1:+X, 2:+Y, 3:-Y, 4:+Z, 5:-Z
	inline constexpr int32 PillarsPerFace = 4;
	inline constexpr int32 PillarCount = NumFaces * PillarsPerFace; // 24
	inline constexpr double PillarSurfaceHalf = 39800.0;
	inline constexpr double PillarMaxTangent = 39000.0;

	FVector GetFaceOutwardNormal(int32 FaceIndex);
	FVector GetFaceDefaultTangentX(int32 FaceIndex);
	int32 DetectNearestFace(const FVector& LocalPosCm);
	FTransform SnapLocalTransformToFace(
		const FVector& LocalPosCm,
		const FQuat& CurrentLocalRot,
		int32& InOutFaceIndex,
		bool bUpdateFaceFromPos,
		bool bSnapPosToSurface);
	FTransform ComputeDefaultPillarLocalTransform(int32 PillarIndex, int32& OutFaceIndex, int32& OutSlotIndex);
}

// Distances are in the pivot's coordinate frame, in cm. The shell, ring trench,
// entrance deck and airlock never depend on the graph seed; the post-clear exit
// route is derived deterministically from the graph seed without perturbing it.
struct FOrbitalReliquary
{
	static constexpr double Half = 40000.;
	static constexpr double BayHalf = 4400.;              // 88 m horizontal bay & facade module
	static constexpr double RingHalfHeight = 750.;        // 15 m vertical trench height ([-750, +750])
	static constexpr double BulkheadX = -29000.;
	static constexpr double CoreHalf = -BulkheadX;
	static constexpr double RingDeckZ = -RingHalfHeight;
	static constexpr double RingCeilZ = RingHalfHeight;
	static constexpr double RingDeckOuter = 37800.;
	static constexpr double RingGravOuter = Half;         // cover all walkable deck & outer sill, stop flush at outer facade
	static constexpr double RingCenterLine = (CoreHalf + RingDeckOuter) * .5;
	static constexpr double CoreWallThick = 160.;
	static constexpr float DefaultGravityScale = 1.25f;
	static constexpr float DefaultGravityFalloffStartHalf = 56000.f; // full G up to 160 m above the 400 m face
	static constexpr float DefaultGravityOuterHalf = 96000.f;        // smooth fade to 0 G at 560 m above face
	static constexpr float ShellColActivateDist = 24000.f;
	static constexpr float ShellColReleaseDist = 32000.f;
	static FOrbitalKeplerOrbit MakeDefaultOrbit();
	static float ComputeFrameCaptureRadius(float OuterHalf)
	{
		return FMath::Max(170000.f, OuterHalf * 1.7320508f + 5000.f);
	}
	static FVector Arrival() { return {-23000., 0., RingDeckZ}; }
	static FVector Approach() { return {-Half, 0., 0.}; }
	static FVector EntranceThreshold() { return {BulkheadX, 0., RingDeckZ + 220.}; }
	static FVector WakeCubePos() { return {-35600., 0., RingDeckZ + 115.}; }
	static bool IsInsideCore(const FVector& Local, double Margin = 0.)
	{
		const double Limit = CoreHalf + Margin;
		return FMath::Abs(Local.X) <= Limit && FMath::Abs(Local.Y) <= Limit && FMath::Abs(Local.Z) <= Limit;
	}

	struct FMaterials
	{
		TWeakObjectPtr<UMaterialInterface> Ivory;      // Bright warm gray-white precast
		TWeakObjectPtr<UMaterialInterface> Limestone;  // Neutral light gray precast
		TWeakObjectPtr<UMaterialInterface> MistAshlar; // Cool silvery-white honed ashlar
		TWeakObjectPtr<UMaterialInterface> Concrete;   // Mid weathered cool-gray ashlar
		TWeakObjectPtr<UMaterialInterface> Basalt;     // Dark cool-slate accent (void apertures & Boss)
		TWeakObjectPtr<UMaterialInterface> Gold;
		TWeakObjectPtr<UMaterialInterface> Cyan;
		TWeakObjectPtr<UMaterialInterface> Violet;
		TWeakObjectPtr<UMaterialInterface> Mint;
		TWeakObjectPtr<UMaterialInterface> Amber;
	};

	struct FExitPlan
	{
		int32 Face = 1;            // 1=+X, 2=+Y, 3=-Y (outer ring trench face)
		int32 GateWallDir = 1;     // 1=+Y, 3=-Y (leaves Gate's +X Eclipse altar intact)
		double TrenchCoord = 0.;   // Exit bay center along the trench wall (Y if Face==1, X if Face==2/3)
		TArray<FVector> Waypoints; // Orthogonal polyline in pivot space from Gate wall to trench mouth
		bool IsValid() const { return Waypoints.Num() >= 2; }
		FVector GateDoorPoint() const { return IsValid() ? Waypoints[0] : FVector::ZeroVector; }
		FVector TrenchMouth() const { return IsValid() ? Waypoints.Last() : FVector::ZeroVector; }
		FVector GateOutward() const { return GateWallDir == 1 ? FVector::RightVector : -FVector::RightVector; }
		FVector TrenchOutward() const
		{
			return Face == 1 ? FVector::ForwardVector : (Face == 2 ? FVector::RightVector : -FVector::RightVector);
		}
	};

	static FExitPlan PlanExit(const ER::Sanctum::FFloor& Plan);

	struct FShellReliefSector
	{
		TWeakObjectPtr<UOrbitalLocalISM> Batch;
		FBox LocalBounds = FBox(ForceInit);
		bool bCollisionActive = false;
	};

	void Initialize(AOrbitalOrbitPivot& Host, UStaticMeshComponent& Door, int32 Seed, const FMaterials& InMaterials, AOrbitalReliquaryActor* PlacedActor = nullptr);
	void Shutdown();
	void SetShellReliefSectors(TArray<FShellReliefSector>&& InSectors);
	void UpdateShellReliefCollision(const FVector& LocalViewer, bool bForceSync = false);
	int32 GetShellReliefSectorCount() const { return ShellReliefSectors.Num(); }
	int32 GetActiveShellReliefSectorCount() const;
	bool RequestLayout(int32 Seed, const FVector& LocalViewer);
	void Update(const FVector& LocalViewer);
	void SetExitOpen(bool bShouldOpen);
	bool CanWakeBoss(const FVector& LocalViewer) const;
	bool TryWakeBoss(const FVector& LocalViewer);
	bool IsBossDefeated() const;
	bool IsEntranceOpen() const { return bOpen && IsBossDefeated(); }
	bool IsReady() const { return bOpen; }
	bool IsExitOpen() const { return bExitOpen; }
	bool IsExitTunnelSpawned() const { return ExitTunnelActor.IsValid(); }
	int32 ResidentSections() const { return Sections.Num(); }
	const ER::Sanctum::FFloor& GetLayout() const { return Layout; }
	const FExitPlan& GetExitPlan() const { return ExitPlan; }
	const TArray<ER::Sanctum::FMonolithSpawn>& GetMonolithSpawns() const { return MonolithSpawns; }
	AOrbitalSpiderBoss* GetSpiderBoss() const { return SpiderBoss.Get(); }
	UStaticMeshComponent* GetWakeCube() const { return WakeCubeMesh.Get(); }
	UStaticMeshComponent* GetEntranceShutter() const { return Shutter.Get(); }
	UStaticMeshComponent* GetExitInnerShutter() const { return ExitInnerShutter.Get(); }
	UStaticMeshComponent* GetExitOuterShutter() const { return ExitOuterShutter.Get(); }
	UOrbitalPillarLinks* GetPillarLinks() const { return PillarLinks.Get(); }
	const TArray<TWeakObjectPtr<AOrbitalReliquaryPillar>>& GetPillars() const { return Pillars; }
	bool IsUsingPlacedPillars() const { return bUsingPlacedPillars; }

private:
	void ClearPillars();
	void InitializePillars(AOrbitalOrbitPivot& Host, AOrbitalReliquaryActor* PlacedActor);
	void SetOpen(bool bReady);
	void SyncEntranceDoor();
	void SyncWakeCubeVisual();
	void SyncExitShutters();
	void RebuildWallHost();
	void EnsureExitTunnel();
	void DestroyExitTunnel();

	TWeakObjectPtr<AOrbitalOrbitPivot> Pivot;
	TWeakObjectPtr<UStaticMeshComponent> Shutter;
	TWeakObjectPtr<UStaticMeshComponent> WakeCubeMesh;
	TWeakObjectPtr<UPointLightComponent> WakeCubeLight;
	TWeakObjectPtr<UMaterialInstanceDynamic> WakeCubeMID;
	TWeakObjectPtr<AOrbitalSpiderBoss> SpiderBoss;
	TWeakObjectPtr<AActor> WallHost;
	TWeakObjectPtr<AActor> ExitTunnelActor;
	TWeakObjectPtr<UStaticMeshComponent> ExitInnerShutter;
	TWeakObjectPtr<UStaticMeshComponent> ExitOuterShutter;
	TArray<TWeakObjectPtr<AOrbitalReliquaryPillar>> Pillars;
	TWeakObjectPtr<UOrbitalPillarLinks> PillarLinks;
	TArray<FShellReliefSector> ShellReliefSectors;
	FMaterials Mats;
	ER::Sanctum::FFloor Layout;
	FExitPlan ExitPlan;
	TArray<ER::Sanctum::FMonolithSpawn> MonolithSpawns;
	TOptional<ER::Sanctum::FFloor> PendingLayout;
	ER::Sanctum::FFloor CachedBuildPlan;
	TUniquePtr<ER::Sanctum::FSanctumStructure> CachedStructure;
	int32 CachedStructureSeed = INDEX_NONE;
	TArray<TWeakObjectPtr<AActor>> Sections;
	bool bLoading = false;
	bool bOpen = false;
	bool bExitOpen = false;
	bool bUsingPlacedPillars = false;
	int32 CachedDoorClosed = -1;
	int32 CachedWakeVisualMode = -1;
};

/**
 * Editable brutalist energy pillar mounted orthogonally on any of the 6 Reliquary cube faces.
 * Reuses Oasis pillar visuals and feeds UOrbitalPillarLinks in ReliquaryCube mode.
 * Moving the actor in the editor automatically snaps to the nearest face normal & 90-degree axes.
 */
UCLASS(Placeable)
class EBBINGRAINBOW_API AOrbitalReliquaryPillar : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalReliquaryPillar();
	virtual void BeginPlay() override;
	virtual void PostRegisterAllComponents() override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
	virtual void PostEditMove(bool bFinished) override;

	/** 将当前圣匣能量柱吸附到最近的立方体表面并严格正交对齐（法线与切向 90°），刷新滑索激光预览。 */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Reliquary|Pillar")
	void SnapToReliquaryFace();

	void EnsureEditorPreview();
#endif

	UFUNCTION(BlueprintCallable, Category = "Reliquary|Pillar")
	static FTransform GetDefaultPillarLocalTransform(int32 InPillarIndex, int32& OutFaceIndex, int32& OutSlotIndex);

	void InitializePillar(
		AOrbitalOrbitPivot& HostPivot,
		int32 InPillarIndex,
		int32 InFaceIndex,
		int32 InSlotIndex,
		const FTransform& LocalPose,
		const FOasisMaterials& Mats);

	void InitializePlacedPillar(
		AOrbitalOrbitPivot& HostPivot,
		int32 InPillarIndex,
		const FOasisMaterials& Mats);

	int32 GetPillarIndex() const { return PillarIndex; }
	int32 GetFaceIndex() const { return FaceIndex; }
	int32 GetSlotIndex() const { return SlotIndex; }
	UStaticMeshComponent* GetEmitterTetra() const { return TetraMesh.Get(); }

private:
	void ClearVisuals();
	void RebuildEditorPreview();
	void BuildVisualsInternal(const FOasisMaterials& Mats, bool bEditorPreview);
	void NotifyReliquaryPreviewChanged() const;
#if WITH_EDITOR
	void AlignAndSnapToReliquary(bool bSnapPosToSurface);
#endif

	UPROPERTY()
	TObjectPtr<USceneComponent> PillarRoot;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> HitColumn;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> BeaconLight;

	UPROPERTY(Transient, DuplicateTransient)
	TArray<TObjectPtr<USceneComponent>> VisualComponents;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UStaticMeshComponent> TetraMesh;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UMaterialInstanceDynamic> GlowMID;

	TWeakObjectPtr<AOrbitalOrbitPivot> Pivot;
	bool bRuntimeInitialized = false;
	float SpinAngle = 0.f;
	float BobPhase = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reliquary|Pillar", meta = (AllowPrivateAccess = "true", ClampMin = "0", ClampMax = "23"))
	int32 PillarIndex = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reliquary|Pillar", meta = (AllowPrivateAccess = "true", ClampMin = "0", ClampMax = "5"))
	int32 FaceIndex = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reliquary|Pillar", meta = (AllowPrivateAccess = "true", ClampMin = "0", ClampMax = "3"))
	int32 SlotIndex = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reliquary|Pillar", meta = (AllowPrivateAccess = "true", DisplayName = "移动时自动吸附正交"))
	bool bAutoSnapOrthogonal = true;
};

/**
 * Outliner-placeable persistent Reliquary actor in Lvl_Cosmos.
 * Renders the exact same shell, 6 m recessed ring trench, dock, and inner core walls
 * via transient editor-only preview components; consumed at runtime by FOrbitalBuilder.
 */
UCLASS(Blueprintable, Placeable)
class EBBINGRAINBOW_API AOrbitalReliquaryActor : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalReliquaryActor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	void ConsumeForRuntime();
	int32 GetPreviewComponentCount() const { return PreviewComponents.Num(); }

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
	void RefreshPillarLinksPreview();
#endif

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Reliquary", meta = (ClampMin = "0.1"))
	float GravityScale = FOrbitalReliquary::DefaultGravityScale;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Reliquary", meta = (ClampMin = "40000.0"))
	float GravityFalloffStartHalf = FOrbitalReliquary::DefaultGravityFalloffStartHalf;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Reliquary", meta = (ClampMin = "41000.0"))
	float GravityOuterHalf = FOrbitalReliquary::DefaultGravityOuterHalf;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Reliquary|Zipline", meta = (DisplayName = "Zipline | 黑白故障光束"))
	FOrbitalZiplineVisuals ZiplineVisuals;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Orbit")
	bool bUseOrbit = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbital|Orbit", meta = (EditCondition = "bUseOrbit"))
	FOrbitalKeplerOrbit Orbit;

private:
	void UpdateGravityPreviewBoxes();
	void RebuildEditorPreview();

#if WITH_EDITORONLY_DATA
	UPROPERTY(VisibleAnywhere, Category = "Orbital|Reliquary")
	TObjectPtr<UBoxComponent> FalloffStartPreviewBox;

	UPROPERTY(VisibleAnywhere, Category = "Orbital|Reliquary")
	TObjectPtr<UBoxComponent> OuterGravityPreviewBox;

	UPROPERTY(Transient, DuplicateTransient)
	TArray<TObjectPtr<USceneComponent>> FallbackPillarPreviewComponents;

	UPROPERTY(Transient, DuplicateTransient)
	TArray<TObjectPtr<USceneComponent>> PillarLinksPreviewComponents;
#endif

	UPROPERTY(Transient)
	TArray<TObjectPtr<USceneComponent>> PreviewComponents;

	bool bBuiltPreview = false;
};
