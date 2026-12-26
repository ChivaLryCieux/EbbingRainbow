// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/Interface.h"
#include "ERSacredMusicSubsystem.generated.h"

class UAudioComponent;
class USoundWave;

/**
 * 音乐情景分类：依据当前关卡与玩法模式切换圣咏/氛围分层权重。
 */
UENUM(BlueprintType)
enum class EERSacredMusicScene : uint8
{
	Hall,
	Sanctum,
	Nature,
	Orbital,
	Recycle,
	Legion,
	Route,
	Arena,
	Default
};

UINTERFACE(MinimalAPI)
class UERSacredMusicProvider : public UInterface
{
	GENERATED_BODY()
};

/**
 * 玩法层向 UERSacredMusicSubsystem 提供配乐情景与战斗态势的只读协议，
 * 避免 Audio/ 反向 #include Campaign/。
 */
class EBBINGRAINBOW_API IERSacredMusicProvider
{
	GENERATED_BODY()

public:
	virtual EERSacredMusicScene GetSacredMusicScene() const = 0;
	virtual float GetSacredMusicThreatIntensity() const = 0;
	virtual float GetSacredMusicObjectiveIntensity() const = 0;
	virtual bool IsSacredMusicInSubSanctum() const { return false; }
};

/**
 * 轨道探索播放《第五轨道的回信》，进入圣匣时切回动态神性配乐。
 * 两种编配共用音乐主音量、静音和战斗态势。
 */
UCLASS()
class EBBINGRAINBOW_API UERSacredMusicSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UERSacredMusicSubsystem* Get(const UObject* WorldContextObject);

	//~ Begin UWorldSubsystem
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	//~ End UWorldSubsystem

	//~ Begin FTickableGameObject
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	//~ End FTickableGameObject

	UFUNCTION(BlueprintCallable, Category = "ER|Audio")
	void SetMasterMusicVolume(float InVolume);

	UFUNCTION(BlueprintPure, Category = "ER|Audio")
	float GetMasterMusicVolume() const;

	UFUNCTION(BlueprintCallable, Category = "ER|Audio")
	void SetMuted(bool bInMuted);

	UFUNCTION(BlueprintPure, Category = "ER|Audio")
	bool IsMuted() const;

	/** 手动触发一次高空玻璃泛音/圣所钟声点缀 */
	UFUNCTION(BlueprintCallable, Category = "ER|Audio")
	void TriggerSacredAccent();

	/** 手动触发一条无词圣咏/大提琴短乐句 */
	UFUNCTION(BlueprintCallable, Category = "ER|Audio")
	void TriggerChoirPhrase();

	/** 外部系统推入态势强度（非 AERLayerGameModeBase 关卡使用） */
	void SetExternalTelemetry(float InThreat, float InExtract);

	/** 调试覆盖接口 (负值恢复自动gameplay检测) */
	void SetDebugThreatOverride(float InValue);
	void SetDebugExtractOverride(float InValue);
	FString GetDebugStatusString() const;

private:
	EERSacredMusicScene DetectScene(UWorld& InWorld) const;
	void LoadMusicAssets(UWorld& InWorld);
	void UpdateLayerState(UWorld& World, float DeltaTime);
	void UpdateLayerComponent(
		TObjectPtr<UAudioComponent>& Comp,
		USoundWave* Asset,
		float& CurrentVolume,
		float TargetVolume,
		float InterpSpeed,
		float DeltaTime);
	void StopAndDestroyComponent(TObjectPtr<UAudioComponent>& Comp);
	void ScheduleNextChoirPhrase(float MinDelay, float MaxDelay);
	void ScheduleNextHarmonic(float MinDelay, float MaxDelay);
	void PlayOneShot2D(USoundWave* Asset, float Volume);

	EERSacredMusicScene CurrentScene = EERSacredMusicScene::Default;
	bool bAudioAvailable = false;
	bool bAssetsLoaded = false;
	int32 LoadedAssetCount = 0;

	// 仅轨道关加载，进出圣匣时保留播放位置。
	UPROPERTY(Transient)
	TObjectPtr<USoundWave> FifthOrbitAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> FifthOrbitComp = nullptr;

	float CurrentFifthOrbitVol = 0.0f;
	bool bPlayFifthOrbit = false;
	TArray<TWeakObjectPtr<UAudioComponent>> OrbitalAccents;

	// 10 条神性配乐资产
	UPROPERTY(Transient)
	TObjectPtr<USoundWave> DroneBaseAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> WindNorthAsset = nullptr;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundWave>> ChoirPhraseAssets;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundWave>> HarmonicAssets;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> ThreatLayerAsset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundWave> ExtractPulseAsset = nullptr;

	// 4 个持续层组件
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> DroneComp = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> WindComp = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> ThreatComp = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> ExtractComp = nullptr;

	// 当前/目标层音量 (未乘主音量前)
	float CurrentDroneVol = 0.0f;
	float CurrentWindVol = 0.0f;
	float CurrentThreatVol = 0.0f;
	float CurrentExtractVol = 0.0f;

	float TargetDroneVol = 0.0f;
	float TargetWindVol = 0.0f;
	float TargetThreatVol = 0.0f;
	float TargetExtractVol = 0.0f;

	// 玩法联动状态
	float ThreatIntensity = 0.0f;
	float ExtractIntensity = 0.0f;
	float ExternalThreat = 0.0f;
	float ExternalExtract = 0.0f;
	float DebugThreatOverride = -1.0f;
	float DebugExtractOverride = -1.0f;

	// 稀疏生成式乐句调度
	float ChoirTimer = 0.0f;
	float HarmonicTimer = 0.0f;
	int32 LastChoirIndex = INDEX_NONE;
	int32 LastHarmonicIndex = INDEX_NONE;
	FRandomStream MusicRng;
};
