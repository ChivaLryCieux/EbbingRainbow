#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sanctum/Architecture/SanctumBuilder.h"
#include "Sanctum/Architecture/SanctumPlan.h"
#include "SanctumEncounter.generated.h"

class AERLayerGameModeBase;
class ASanctumDrone;
class UPointLightComponent;
class UStaticMeshComponent;

// One floor's combat, interactions and progression. All plan coordinates
// are relative to this actor, including the centre of a pending ring.
UCLASS()
class EBBINGRAINBOW_API ASanctumEncounter : public AActor
{
	GENERATED_BODY()

public:
	struct FMonolithAnim
	{
		FVector BaseLoc = FVector::ZeroVector;
		float BaseYaw = 0.f;
		float BobAmp = 48.f;
		float BobSpeed = 0.72f;
		float YawSpeed = 4.0f;
		float TiltAmp = 1.6f;
		float Phase = 0.f;
	};

	ASanctumEncounter();
	void Initialize(AERLayerGameModeBase& Mode, const ER::Sanctum::FFloor& Plan,
		const ER::Sanctum::FRun& InitialRun, AActor* MotionSource = nullptr,
		const TArray<ER::Sanctum::FMonolithSpawn>* EmbeddedMonolithSpawns = nullptr);
	void UpdateResidence(bool bResident, const APawn* Viewer);
	void ReleaseInterior();
	int32 GetSeed() const { return Floor.Seed; }
	const auto& GetRoomDrones() const { return Drones; }
	FVector ToWorld(const FVector& P) const { return GetActorTransform().TransformPosition(P); }
	FVector ToLocal(const FVector& P) const { return GetActorTransform().InverseTransformPosition(P); }
	void TickAmbient(float DeltaSeconds);
	void TickLayer(APlayerController* PC, float Dt);
	bool HandleLayerInteract(APlayerController* PC);
	void OnRewardModalOpened() { Run.bReward = true; }
	void OnRelicChosen(int32 OptionIndex);
	void ApplyPlayerDamage(int32 Amount);
	bool TryHitTrialCore(const FVector& SegmentStart, const FVector& SegmentEnd, int32 Damage);
	int32 GetPowerBonus() const { return Run.Power; }
	int32 GetHasteBonus() const { return Run.Haste; }
	int32 GetPressure() const { return Run.Pressure; }
	bool IsTrialActive() const { return Active != INDEX_NONE; }
	bool IsFinalTrialActive() const { return Active != INDEX_NONE && Active == Floor.Exit; }
	bool IsWon() const { return Run.bWon; }
	const TArray<TObjectPtr<UStaticMeshComponent>>& GetMonoliths() const { return Monoliths; }

private:
	friend class ASanctumHUD;
	friend class ASanctumGameMode;
	friend class UERSmokeDriverSubsystem;
	UPROPERTY() TObjectPtr<AERLayerGameModeBase> Host;
	UPROPERTY() TObjectPtr<AActor> Motion;
	UPROPERTY() TArray<TObjectPtr<ASanctumDrone>> Drones;
	uint32 SpawnedRooms = 0;
	uint32 AwakeRooms = 0;
	bool bInside = false;
	ER::Sanctum::FFloor Floor;
	ER::Sanctum::FRun Run;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Door;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Cores;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Warning;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Relics;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> TrialKeys;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> TrialKeyLights;
	TArray<FVector> TrialKeyBaseLocs;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Monoliths;

	struct FCoreCombatState
	{
		float AttackCooldown = 1.5f;
		float TelegraphTimer = 0.f;
		bool bTelegraphing = false;
		int32 PatternToggle = 0;
		float HitFlashTimer = 0.f;
	};
	struct FCorePendingShot
	{
		float Delay = 0.f;
		int32 CoreIndex = INDEX_NONE;
		FVector Dir = FVector::ForwardVector;
		float Speed = 1350.f;
		float Radius = 22.f;
		float Damage = 9.f;
	};
	TArray<FCoreCombatState> CoreStates;
	TArray<FCorePendingShot> CorePendingShots;
	TArray<FMonolithAnim> MonolithAnims;

	int32 Current = INDEX_NONE, Active = INDEX_NONE, Focus = INDEX_NONE;
	float Clock = 0.f, RingTime = 0.f, AmbientClock = 0.f;
	FVector Impact = FVector::ZeroVector;
	TArray<FVector> CachedWarningLocalLocs;
	TArray<uint8> CachedWarningVisible;
	TArray<int32> Integrity;

	void Build(const TArray<ER::Sanctum::FMonolithSpawn>* EmbeddedMonolithSpawns);
	void WakeRoom(int32 Id);
	void SyncRunFromSubsystem();
	void SetDoor();
	void Encounter(int32 Id);
	void UpdateTrial(APlayerController* PC, float Dt);
	void FireCoreBarrage(int32 CoreIdx, const FVector& AimDir);
	void SpawnCoreOrb(const FVector& Origin, const FVector& Dir, float Speed, float Radius, float Damage);
	void CompleteTrial(APlayerController* PC, const FVector& LastCoreLoc);
	bool NearRelic(const APawn* Pawn) const;
	bool TakeRelic(const APawn* Pawn);
	bool NearTrialKey(const APawn* Pawn) const;
	bool TryTakeTrialKey(const APawn* Pawn);
};
