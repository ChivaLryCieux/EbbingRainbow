#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "Sanctum/SanctumPlan.h"
#include "SanctumGameMode.generated.h"

class UInputMappingContext;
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

private:
	friend class ASanctumHUD;
	ER::Sanctum::FFloor Floor;
	ER::Sanctum::FRun Run;
	UPROPERTY() TObjectPtr<AActor> Stage;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Door;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Cores;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Warning;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Relics;
	UPROPERTY() TArray<TObjectPtr<UInputMappingContext>> Inputs;

	int32 Current = INDEX_NONE, Active = INDEX_NONE, Focus = INDEX_NONE;
	float Clock = 0, RingTime = 0, Hurt = 0, Feedback = 0, NoticeTime = 0;
	FVector Impact = FVector::ZeroVector;
	FString Notice;
	bool bMap = false;
	TArray<int32> Integrity;
	void Build();
	void SetDoor();
	void Encounter(int32 Id);
	void UpdateTrial(APlayerController* PC, float Dt);
	void Message(const FString& Text);
	void PauseMovement(bool bPaused);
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
