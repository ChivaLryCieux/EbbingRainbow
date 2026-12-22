#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ERSmokeDriverSubsystem.generated.h"

/**
 * 独立自动化烟测驱动子系统（仅非 Shipping 且带烟测命令行参数时创建）：
 * 将 Sanctum / Nature(Campaign) / Orbital / View 烟测状态机与业务逻辑完全隔离。
 */
UCLASS()
class EBBINGRAINBOW_API UERSmokeDriverSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
#if !UE_BUILD_SHIPPING
	void RunSanctumSmoke();
	void TickSanctumInputSmoke(int32 Step, int32 Frames);
	void TickDroneSmoke(int32 Frame);
	TWeakObjectPtr<class ASanctumDrone> TestDrone;
	FVector TestSighting = FVector::ZeroVector;
	FVector ShotAxis = FVector::ZeroVector;
	FVector PreHitVelocity = FVector::ZeroVector;
	FVector PreHitSpin = FVector::ZeroVector;
	FVector PreHitPosition = FVector::ZeroVector;
	float PeakKick = 0.f;
	float PeakSpin = 0.f;
	int32 ScanFrames = 0;
	int32 LockFrames = 0;
	int32 DarkFrames = 0;
	int32 FormFrames = 0;
	int32 HoldFrames = 0;
	float MaxChargeSpeed = 0.f;
	FVector HeldBall = FVector::ZeroVector;
	FTransform FixedRay;
	int32 BurstFrames = 0;
	bool bSawPulse = false;
	void TickCampaignSmoke(int32 Frame);
	void TickWeaponSmoke(int32 Frame);
	void TickInventorySmoke(int32 Frame);
	void StartOrbitalViewSmoke();
	void TickOrbitalSmoke(float DeltaSeconds);
	void TickOrbitalFrontEndSmoke(float DeltaSeconds);
	void TickNPCDialogueSmoke(float DeltaSeconds);
	void TickOrbitalReliquarySmoke(
		UWorld* World,
		class AOrbitalGameMode* GM,
		class AOrbitalStageActor* StageActor,
		class AOrbitalCharacter* Hero,
		class UOrbitalMovementComponent* Move,
		APlayerController* PC,
		float DeltaSeconds);

	bool bOrbitalSmokeActive = false;
	bool bOrbitalFrontEndSmokeActive = false;
	bool bNPCDialogueSmokeActive = false;
	int32 NPCDStep = 0;
	float NPCDTime = 0.f;
	float OrbFrontEndTime = 0.f;
	int32 OrbFrontEndStep = 0;
	int32 SmokePhase = 0;
	float SmokePhaseTime = 0.f;
	int32 SmokeInitialAmmo = 30;
	int32 SmokeFrames = 0;
	float SmokePeakPitchCos = 1.f;
	bool bSmokeSawRoll = false;
	bool bSmokeSawBrake = false;
#endif
};
