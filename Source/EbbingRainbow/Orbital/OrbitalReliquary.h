#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"
#include "Templates/SubclassOf.h"
#include "UObject/WeakObjectPtr.h"
#include "Sanctum/Architecture/SanctumBuilder.h"
#include "Sanctum/SanctumPlan.h"

class AOrbitalOrbitPivot;
class AOrbitalSpiderBoss;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMeshComponent;

// Distances are in the pivot's coordinate frame, in cm. The shell, ring trench,
// entrance deck and airlock never depend on the graph seed; the post-clear exit
// route is derived deterministically from the graph seed without perturbing it.
struct FOrbitalReliquary
{
	static constexpr double Half = 40000.;
	static constexpr double BayHalf = 4400.;
	static constexpr double BulkheadX = -29000.;
	static constexpr double CoreHalf = -BulkheadX;
	static constexpr double RingDeckZ = -BayHalf;
	static constexpr double RingCeilZ = BayHalf;
	static constexpr double RingDeckOuter = 37800.;
	static constexpr double RingGravOuter = 36500.;
	static constexpr double RingCenterLine = (CoreHalf + RingDeckOuter) * .5;
	static constexpr double CoreWallThick = 160.;
	static FVector Arrival() { return {-23000., 0., -BayHalf}; }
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
		TWeakObjectPtr<UMaterialInterface> Ivory;
		TWeakObjectPtr<UMaterialInterface> Basalt;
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

	void Initialize(AOrbitalOrbitPivot& Host, UStaticMeshComponent& Door, int32 Seed, const FMaterials& InMaterials);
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

private:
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
	FMaterials Mats;
	ER::Sanctum::FFloor Layout;
	FExitPlan ExitPlan;
	TArray<ER::Sanctum::FMonolithSpawn> MonolithSpawns;
	TOptional<ER::Sanctum::FFloor> PendingLayout;
	TArray<TWeakObjectPtr<AActor>> Sections;
	bool bLoading = false;
	bool bOpen = false;
	bool bExitOpen = false;
	int32 CachedDoorClosed = -1;
	int32 CachedWakeVisualMode = -1;
};
