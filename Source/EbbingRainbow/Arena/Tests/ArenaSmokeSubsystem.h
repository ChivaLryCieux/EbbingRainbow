#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ArenaSmokeSubsystem.generated.h"

/**
 * Headless Arena + Queen boss logic smoke test. Created only in non-shipping
 * builds launched with -ArenaSmoke (see Scripts/Arena/arena_smoke.ps1).
 */
UCLASS()
class EBBINGRAINBOW_API UArenaSmokeSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	void Fail(const FString& Reason);
	void Go(int32 NewStep, double Now);
	void MovePlayer(APawn* Player, const FVector& Location) const;
	void KeepAlive(double Now);

	bool bSmokeActive = false;
	bool bFinished = false;
	int32 Step = 0;
	double StepStart = 0.0;
	bool bFlagA = false;
	bool bFlagB = false;
	int32 SeenLaunched = 0;
	int32 BootChamberParts = 0;
};
