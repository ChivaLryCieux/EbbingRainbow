#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "OrbitalZiplineRiderComponent.generated.h"

class AOrbitalCharacter;
class AOrbitalHabitat;
class AOrbitalStageActor;
class UOrbitalMovementComponent;
class UOrbitalPillarLinks;
enum class EOrbitalZiplineMode : uint8;
struct FOrbitalZiplineHit;
struct FOrbitalZiplineTuning;

/**
 * 轨道角色滑索搭乘与脱离惯性控制组件（UActorComponent）：
 * 从 AOrbitalCharacter 拆出完整的滑索拉入/滑行/换线/径向端站滑翔/脱离空气阻尼状态机，
 * 与 ReferenceFrame / Jetpack / Targeting 保持四组件职责正交。
 */
UCLASS(ClassGroup = (Orbital), meta = (BlueprintSpawnableComponent))
class EBBINGRAINBOW_API UOrbitalZiplineRiderComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UOrbitalZiplineRiderComponent();

	bool BoardZipline(AOrbitalCharacter& Owner, const FOrbitalZiplineHit& Hit);
	void DismountZipline(AOrbitalCharacter& Owner, bool bApplyExitMomentum = true);
	void TickRiding(AOrbitalCharacter& Owner, float DeltaSeconds);
	void TickDismountDrag(AOrbitalCharacter& Owner, UOrbitalMovementComponent& Move,
		float PendingMoveForward, float PendingMoveRight, float DeltaSeconds);
	void TickTimers(const AOrbitalCharacter& Owner, float DeltaSeconds);
	void CancelViewAlignment() { ViewAlignTimer = 0.f; }
	void ClearDismountDrag() { DismountDragTimer = 0.f; }
	void ClearHabitatCache() { CachedOasisHabitat.Reset(); }

	bool IsRiding() const { return Phase != EZiplinePhase::None; }
	bool IsLatching() const { return Phase == EZiplinePhase::Latching; }
	int32 GetEdgeIndex() const { return EdgeIndex; }
	int32 GetTravelSign() const { return TravelSign; }
	float GetReboardCooldown() const { return ReboardCooldown; }
	bool IsInRadialArrivalGlide() const { return RadialArrivalGlideTimer > 0.f; }

private:
	enum class EZiplinePhase : uint8 { None = 0, Latching, Riding };

	FVector ComputeRailUpLocal(const FVector& RailPointLocal, const FVector& TravelDirLocal, EOrbitalZiplineMode Mode) const;
	FVector ComputeHangPosLocal(const FVector& RailPointLocal, const FVector& TravelDirLocal, bool bIsStem, EOrbitalZiplineMode Mode) const;
	const FOrbitalZiplineTuning& GetActiveTuning(const AOrbitalStageActor* Stage) const;

	EZiplinePhase Phase = EZiplinePhase::None;
	TWeakObjectPtr<UOrbitalPillarLinks> Network;
	int32 EdgeIndex = INDEX_NONE;
	double SegmentT = 0.0;
	int32 TravelSign = 1;
	float Speed = 0.f;
	float LatchSpeed = 9000.f;
	float HangOffset = 145.f;
	float ReboardCooldown = 0.f;
	float DismountDragTimer = 0.f;
	float RadialArrivalGlideTimer = 0.f;
	float ViewAlignTimer = 0.f;
	FVector RiderLocalPos = FVector::ZeroVector;
	FVector LastTravelDirLocal = FVector::ForwardVector;
	mutable TWeakObjectPtr<AOrbitalHabitat> CachedOasisHabitat;
};
