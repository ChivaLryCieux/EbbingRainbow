#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "Sanctum/SanctumPlan.h"
#include "SanctumGameMode.generated.h"

class ASanctumDrone;
class UInputMappingContext;
class ULegionDeployScreen;
class UStaticMeshComponent;

UCLASS()
class EBBINGRAINBOW_API ASanctumGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ASanctumGameMode();
	virtual void StartPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	bool IsCombatActive() const;
	bool IsAutomatedSmoke() const;
	void ApplyPlayerDamage(int32 Amount);
	void NotifyHitFeedback();
	bool TryHitTrialCore(const FVector& SegmentStart, const FVector& SegmentEnd, int32 Damage);
	int32 GetPowerBonus() const { return Run.Power; }
	int32 GetHasteBonus() const { return Run.Haste; }
	const TArray<TObjectPtr<ASanctumDrone>>& GetDrones() const { return Drones; }
	const TArray<TObjectPtr<UStaticMeshComponent>>& GetMonoliths() const { return Monoliths; }

private:
	friend class ASanctumHUD;
	ER::Sanctum::FFloor Floor;
	ER::Sanctum::FRun Run;
	UPROPERTY() TObjectPtr<AActor> Stage;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Door;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Cores;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Warning;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Relics;
	UPROPERTY() TArray<TObjectPtr<ASanctumDrone>> Drones;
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
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Monoliths;
	TArray<FMonolithAnim> MonolithAnims;
	UPROPERTY() TArray<TObjectPtr<UInputMappingContext>> Inputs;
	UPROPERTY() TObjectPtr<ULegionDeployScreen> DeployScreen;

	int32 Current = INDEX_NONE, Active = INDEX_NONE, Focus = INDEX_NONE, HoveredReward = INDEX_NONE;
	float Clock = 0, RingTime = 0, Hurt = 0, Feedback = 0, NoticeTime = 0, AmbientClock = 0, HitMarkerTime = 0;
	FVector Impact = FVector::ZeroVector;
	FString Notice;
	bool bMap = false;
	bool bEntered = false;
	TArray<int32> Integrity;
	void Build();
	void SetDoor();
	void Encounter(int32 Id);
	void UpdateTrial(APlayerController* PC, float Dt);
	void Message(const FString& Text);
	void PauseMovement(bool bPaused);
	void SetRewardInput(APlayerController* PC, bool bActive);
	static int32 HitTestRewardCard(float MouseX, float MouseY, float ViewW, float ViewH);
	void MountTransitScreen();
	void ReturnToHall();
	bool NearRelic(const APawn* Pawn) const;
	bool TakeRelic(const APawn* Pawn);
#if !UE_BUILD_SHIPPING
	void Smoke();
	void InputSmoke(int32 Step,int32 Frames);
#endif
};

UCLASS()
class EBBINGRAINBOW_API ASanctumHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
private:
	UPROPERTY() TObjectPtr<UFont> Typeface;
};
