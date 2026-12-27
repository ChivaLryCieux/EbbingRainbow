// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "WindSoundscapeSubsystem.generated.h"

class UAudioComponent;
class USoundAttenuation;
class USoundWave;

/**
 * 动态风场与环境声景参考子系统（原搜打撤风声模块备份，等待后续实装到主线天体）：
 * - 三频正弦阵风包络与双层风声（WindBed 底风 + WindGust 阵风）实时调制；
 * - 配套音频资产暂存于 Content/Audio/Recycle/（核心风声：SW_Recycle_Wind_Bed / SW_Recycle_Wind_Gust）。
 */
UCLASS()
class EBBINGRAINBOW_API URecycleSoundscapeSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static URecycleSoundscapeSubsystem* Get(const UObject* WorldContextObject);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** 当前山谷风场加速度向量 (cm/s^2), 与无人机货物风摆和 HUD 尘埃完全同步 */
	FVector GetCurrentWindVector() const { return CurrentWindVector; }
	float GetGustIntensity() const { return GustIntensity; }
	FVector2D GetWindScreenDir() const { return WindScreenDir; }
	void SetStormPressure(float InPressure01) { StormPressure = FMath::Clamp(InPressure01, 0.0f, 1.0f); }
	void SetDreadIntensity(float InDread01) { TargetDreadIntensity = FMath::Clamp(InDread01, 0.0f, 1.0f); }
	float GetDreadIntensity() const { return CurrentDreadIntensity; }

	bool IsAudioAvailable() const { return bAudioAvailable; }
	USoundWave* GetDroneRotorSound() const { return DroneRotorAsset; }
	USoundWave* GetWinchSpoolSound() const { return WinchSpoolAsset; }
	USoundWave* GetBeaconPulseSound() const { return BeaconPulseAsset; }
	USoundWave* GetPortalHumSound() const { return PortalHumAsset; }
	USoundWave* GetEnemyHumSound() const { return EnemyHumAsset; }
	USoundAttenuation* GetMechanicalAttenuation() const { return MechanicalAttenuation; }
	USoundAttenuation* GetBeaconAttenuation() const { return BeaconAttenuation; }
	USoundAttenuation* GetPortalAttenuation() const { return PortalAttenuation; }
	USoundAttenuation* GetEnemyHumAttenuation() const { return EnemyHumAttenuation; }

	void PlayCommandConfirm();
	void PlayCommandReject();
	void PlayHookLatch(const FVector& Location);
	void PlayHookRelease(const FVector& Location);
	void PlayCargoImpact(const FVector& Location, float Intensity01, float MassKg);
	void PlayScanPulse();
	void PlayExtractAlarm();
	void PlayEnemyLock(const FVector& Location);
	void PlayEnemyFire(const FVector& Location);
	void PlayEnemyExplode(const FVector& Location);
	void PlayHitConfirm(bool bKill);
	void PlayFlashlightToggle(bool bTurnOn);
	void PlaySpottedSting();
	void PlayPortalDiscoveredElegy();

private:
	bool IsRecycleWorld(const UWorld& InWorld) const;
	void LoadAssets(UWorld& InWorld);
	void CreateAttenuations();
	void UpdateWindField(float DeltaTime, UWorld& World);
	void UpdateAmbience(float DeltaTime, UWorld& World);

	bool bIsRecycleScene = false;
	bool bAudioAvailable = false;
	bool bAssetsLoaded = false;
	int32 LoadedCount = 0;

	FVector CurrentWindVector = FVector::ZeroVector;
	FVector2D WindScreenDir = FVector2D(1.0f, 0.15f);
	float GustIntensity = 0.2f;
	float StormPressure = 0.0f;
	float TargetDreadIntensity = 0.0f;
	float CurrentDreadIntensity = 0.0f;
	float WindElapsed = 0.0f;
	float NextDistantMechTimer = 14.0f;
	float NextElegyTimer = 18.0f;
	float LastImpactSfxTime = -10.0f;
	float LastSpottedStingTime = -10.0f;
	FRandomStream SoundRng;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> WindBedAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> WindGustAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> DistantMechAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> CommandConfirmAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> CommandRejectAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> DroneRotorAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> WinchSpoolAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> HookLatchAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> HookReleaseAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> CargoImpactAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> BeaconPulseAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> ScanPulseAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> EnemyLockAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> EnemyFireAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> EnemyExplodeAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> ExtractAlarmAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> BgmDesolationAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> BgmDreadAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> BgmElegyAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> PortalHumAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> EnemyHumAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> SpottedStingAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> WindBedComp = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> WindGustComp = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> BgmDesolationComp = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> BgmDreadComp = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> MechanicalAttenuation = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> BeaconAttenuation = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> DistantAttenuation = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> PortalAttenuation = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> EnemyHumAttenuation = nullptr;
};
