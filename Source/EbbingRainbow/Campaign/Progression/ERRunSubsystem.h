#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ERRunSubsystem.generated.h"

USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FERComputedStats
{
	GENERATED_BODY()

	static constexpr float BaseWeaponDamage = 24.f;

	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	float WeaponDamage = BaseWeaponDamage;

	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	float FireRateMult = 1.f;

	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	float ReloadSpeedMult = 1.f;

	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	int32 MagazineBonus = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	float MoveSpeedMult = 1.f;

	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	float JetpackFuelMult = 1.f;
};

USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FERRunSnapshot
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	int32 CampaignSeed = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	int32 Health = 100;

	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	int32 MaxHealth = 100;

	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	int32 Power = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	int32 Haste = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	int32 Vitality = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	int32 Pressure = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	TMap<FName, int32> RelicStacks;

	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	bool bCampaignActive = false;
};

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnERHealthChanged, int32 /*NewHealth*/, int32 /*NewMaxHealth*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnERPlayerDamaged, int32 /*DamageDelta*/);
DECLARE_MULTICAST_DELEGATE(FOnERRelicsChanged);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnERStatsRecalculated, const FERComputedStats& /*Stats*/);
DECLARE_MULTICAST_DELEGATE(FOnERPlayerDied);

/**
 * 跨三层主线战役唯一真相源：维护整局血量、藏品构筑、动态属性与单层重试快照。
 * 同时兼容大厅直入、单关 PIE 直启与无头自动化烟测的 URL 参数同步。
 */
UCLASS()
class EBBINGRAINBOW_API UERRunSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UERRunSubsystem* Get(const UObject* WorldContextObject);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	void BeginNewCampaign(int32 Seed = 0);
	void SyncFromLayerEntry(const FString& OptionsString, int32 LayerIndex, int32 ResolvedSeed);
	void RestoreLayerEntrySnapshot(int32 NewSeed);
	void EndCampaign();

	int32 ApplyDamage(int32 Amount);
	void Heal(int32 Amount);
	void HealToFull();
#if !UE_BUILD_SHIPPING
	void SetGodMode(bool bEnabled);
	bool IsGodMode() const { return bGodMode; }
#endif

	bool ApplyRelicByOption(int32 OptionIndex);
	bool ApplyRelicById(FName RelicId);
	TArray<int32> RollRelicOptionIndices(int32 Count, FName LayerTag, FRandomStream& Rng) const;

	void SetHealthAndMax(int32 NewHealth, int32 NewMaxHealth);
	void SetLegacyBuildCounters(int32 InPower, int32 InHaste, int32 InVitality);
	void AddPressure(int32 Delta = 1);
	void SetPressure(int32 NewPressure);

	FString BuildTravelOptions(int32 Seed) const;
	void TravelToSanctum(const UObject* WorldContextObject, int32 Seed = 0);
	void TravelToNature(const UObject* WorldContextObject, int32 Seed);
	void TravelToOrbital(const UObject* WorldContextObject, int32 Seed, bool bFromNature);
	void ReturnToHall(const UObject* WorldContextObject);

	int32 GetHealth() const { return CurrentState.Health; }
	int32 GetMaxHealth() const { return CurrentState.MaxHealth; }
	bool IsDead() const { return CurrentState.Health <= 0; }
	int32 GetPower() const { return CurrentState.Power; }
	int32 GetHaste() const { return CurrentState.Haste; }
	int32 GetVitality() const { return CurrentState.Vitality; }
	int32 GetPressure() const { return CurrentState.Pressure; }
	int32 GetCampaignSeed() const { return CurrentState.CampaignSeed; }
	int32 GetCurrentLayerIndex() const { return CurrentLayerIndex; }
	bool IsCampaignActive() const { return CurrentState.bCampaignActive; }
	const TMap<FName, int32>& GetRelicStacks() const { return CurrentState.RelicStacks; }
	const FERComputedStats& GetStats() const { return ComputedStats; }
	const FERRunSnapshot& GetEntrySnapshot() const { return LayerEntrySnapshot; }

	FOnERHealthChanged OnHealthChanged;
	FOnERPlayerDamaged OnPlayerDamaged;
	FOnERRelicsChanged OnRelicsChanged;
	FOnERStatsRecalculated OnStatsRecalculated;
	FOnERPlayerDied OnPlayerDied;

private:
	void RecalculateStats();
	void PopulateDefaultStacksFromLegacyCounters();

	FDelegateHandle CatalogReloadedHandle;

	UPROPERTY(Transient)
	FERRunSnapshot CurrentState;

	UPROPERTY(Transient)
	FERRunSnapshot LayerEntrySnapshot;

	UPROPERTY(Transient)
	FERComputedStats ComputedStats;

	int32 CurrentLayerIndex = INDEX_NONE;
	bool bHasEntrySnapshot = false;
#if !UE_BUILD_SHIPPING
	bool bGodMode = false;
#endif
};
