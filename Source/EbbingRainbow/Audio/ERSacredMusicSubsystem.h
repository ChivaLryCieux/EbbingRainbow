// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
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
	Recycle,
	Legion,
	Route,
	Arena,
	Default
};

/**
 * 绝境北地 / Control / Blackshard 风格动态神性配乐子系统 (UE 5.8)：
 *
 * - 纯程序化 DSP 合成与圣咏片段 (零第三方版权/零 AI 音频，100% 商业合规);
 * - 统一 D Dorian 调性，4 条持续循环层 (管风琴/Synth Drone、北地松林风、威胁震音、撤离钟声)
 *   + 稀疏随机触发的 4 条无词圣咏乐句与 2 条泛音钟声点缀;
 * - 自动随 Lvl_Hall / Lvl_Recycle (威胁强度、物资入库、撤离倒计时、结算收尾) 平滑插值混音。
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

	/** 调试覆盖接口 (负值恢复自动gameplay检测) */
	void SetDebugThreatOverride(float InValue);
	void SetDebugExtractOverride(float InValue);
	FString GetDebugStatusString() const;

private:
	EERSacredMusicScene DetectScene(UWorld& InWorld) const;
	void LoadMusicAssets(UWorld& InWorld);
	void UpdateRecycleState(UWorld& World, float DeltaTime);
	void UpdateSanctumState(UWorld& World, float DeltaTime);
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

	// 10 条程序化音频资产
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
	float DebugThreatOverride = -1.0f;
	float DebugExtractOverride = -1.0f;

	bool bRecycleInitialPhraseScheduled = false;
	bool bRecycleClosurePlayed = false;
	int32 LastObservedSecuredCount = 0;
	float LootAccentCooldown = 0.0f;

	// 稀疏生成式乐句调度
	float ChoirTimer = 0.0f;
	float HarmonicTimer = 0.0f;
	int32 LastChoirIndex = INDEX_NONE;
	int32 LastHarmonicIndex = INDEX_NONE;
	FRandomStream MusicRng;
};
