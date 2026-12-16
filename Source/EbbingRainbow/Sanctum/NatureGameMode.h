#pragma once

#include "CoreMinimal.h"
#include "Sanctum/SanctumGameMode.h"
#include "NatureGameMode.generated.h"

UCLASS()
class EBBINGRAINBOW_API ANatureGameMode : public ASanctumGameMode
{
	GENERATED_BODY()

public:
	virtual void StartPlay() override;
	static constexpr int32 RequiredKills = 8;
	int32 GetKills() const { return Kills; }
	bool IsPortalOpen() const { return Kills >= RequiredKills; }
	bool IsNearPortal(const APawn* Pawn) const;
	FVector GetPortalLocation() const { return Portal; }
	bool IsDusk() const { return bDusk; }

private:
	virtual void BuildFloor(int32 Seed) override;
	virtual void TickFloor(APlayerController* PC, float Dt) override;
	bool TrySpawnDrone(APawn* Pawn);
	void BuildPortal();
	void UpdatePortal();

	FRandomStream EnemyRandom;
	FVector Spawn = FVector::ZeroVector;
	FVector Portal = FVector::ZeroVector;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Segments;
	int32 Kills = 0;
	int32 Rewards = 0;
	float NextSpawn = 2.f;
	bool bDusk = false;
#if !UE_BUILD_SHIPPING
	void CampaignSmoke(int32 Frame);
#endif
};
