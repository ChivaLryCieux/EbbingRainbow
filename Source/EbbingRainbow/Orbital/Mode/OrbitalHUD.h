#pragma once

#include "CoreMinimal.h"
#include "CanvasItem.h"
#include "Sanctum/Mode/SanctumHUD.h"
#include "OrbitalHUD.generated.h"

class AOrbitalCharacter;
class AOrbitalStageActor;
class UTexture2D;
struct FOrbitalBodyRuntime;

/**
 * 第三层（轨道失重区）HUD：
 * 继承共通战斗底座 AERLayerHUD（血条、遗物栏、弹匣、掉落藏品交互与三选一），
 * 叠加面罩曲面 chrome、6DOF 运动仪（平移三轴 + 转动三轴 + 速度球）、重力场状态指示、
 * 星系实时星图雷达、目标锁定与相对速度矢量。
 *
 * 弯曲约定：屏幕 chrome 走面罩曲面（GetVisorStrength），世界空间标记 bypass，
 * 保证标记始终指向真实世界位置。
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalHUD : public ASanctumHUD
{
	GENERATED_BODY()

protected:
	virtual bool ShouldDrawLayerHUD(const AERLayerGameModeBase* GM) const override;
	virtual float GetVisorStrength() const override { return 1.0f; }
	virtual float GetChromeScale() const override;
	virtual float GetInteractPromptY(float H, float S) const override;
	virtual bool IsMonochromeHUD() const override;
	virtual void DrawCrosshair(AERLayerGameModeBase* GM, float CX, float CY, float S) override;
	virtual void DrawLayerPlayingHUD(AERLayerGameModeBase* GM, float W, float H, float S) override;
	virtual void DrawLayerMapOverlay(AERLayerGameModeBase* GM, float W, float H, float S) override;
	virtual FString GetVictoryTitle(const AERLayerGameModeBase* GM) const override { return TEXT("三层通关"); }
	virtual FString GetVictorySubtitle(const AERLayerGameModeBase* GM) const override { return TEXT("正在返回大厅"); }

private:
	void DrawSolarOrrery(
		const AOrbitalStageActor* Stage,
		const AOrbitalCharacter* Hero,
		float CenterX,
		float CenterY,
		float RadiusPx,
		float S,
		bool bFullMap);

	/** 面罩边框：柔和边缘暗角 + 曲面发丝 + 受光照薄膜彩虹干涉（不走曲面映射） */
	void DrawVisorFrame(const AOrbitalStageActor* Stage, const FOrbitalBodyRuntime* OasisBody, const AOrbitalCharacter* Hero, float W, float H, float S);

	/** 受强光（恒星阑宿五/近距强光源）照度、遮挡与直视角度驱动的局部面罩彩虹折射（隐形女力场式淡红黄蓝光晕） */
	void DrawVisorIridescence(const AOrbitalStageActor* Stage, const FOrbitalBodyRuntime* OasisBody, const AOrbitalCharacter* Hero, float W, float H, float S);

	UTexture2D* GetOrCreateVisorIridescenceTexture();

	/** 6DOF 运动仪：底部三根平移刻度 + 三段转动弧 + 速度读数 + 燃料发丝线 */
	void DrawSixDofCluster(const AOrbitalCharacter* Hero, const FVector& LocalVelocity, float W, float H, float S);

	/** 准星外的速度球：机体系横向漂移方向与幅度 */
	void DrawDriftBall(const FVector& LocalVelocity, float CX, float CY, float S);

	/** 被天体引力捕获时显示《控制：共振》风格的硕大白字黑影地名并渐隐 */
	void DrawGravityCaptureTitle(const AOrbitalCharacter* Hero, float W, float H, float S);

	/** 由相邻两帧视角四元数求机体系角速度（度/秒），带平滑 */
	void UpdateAngularVelocity(const AOrbitalCharacter* Hero, float DeltaSeconds);

	struct FVisorAdaptState
	{
		float ExposureSec = 0.f;
		float SmoothedMul = 1.f;
		FVector PrevLightWorldDir = FVector::ForwardVector;
		bool bHasPrevLightDir = false;
	};

	struct FCachedOrbitSamples
	{
		TArray<FVector> MiniPoints;
		TArray<FVector> FullPoints;
	};

	void EnsureOrbitSamplesCached(const AOrbitalStageActor* Stage, const FVector& SunLoc);

	FQuat PrevViewQuat = FQuat::Identity;
	bool bHasPrevView = false;
	double PrevViewTime = 0.0;
	FVector SmoothedAngVel = FVector::ZeroVector;

	float SmoothedSunLit = 0.f;
	float CachedSunLit = 0.f;
	double NextSunTraceTime = 0.0;
	double NextAxialTraceTime = 0.0;
	bool bCachedAxialClear = false;
	float SmoothedIridescence = 0.f;
	FVector2D SmoothedIridescenceDir = FVector2D(-0.78f, -0.62f);
	FVisorAdaptState VisorAdaptState;

	TWeakObjectPtr<const AOrbitalStageActor> CachedOrbitStage;
	FVector CachedOrbitSunLoc = FVector::ZeroVector;
	double CachedFirstSemiMajorAxis = -1.0;
	TArray<FCachedOrbitSamples> CachedOrbitPaths;
	mutable bool bCachedInSanctum = false;
	mutable uint64 CachedSanctumFrame = MAX_uint64;
	bool IsInSanctumCached() const;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> VisorIridescenceTex;

	// Per-frame reusable scratch buffers to avoid Canvas/Visor heap churn.
	TArray<FCanvasUVTri> ScratchVignetteTris;
	TArray<FCanvasUVTri> ScratchIridescenceTris;
	TArray<FVector2D> ScratchOrbitLoop;
	TArray<FVector2D> ScratchFramePts;
	TArray<FLinearColor> ScratchFrameCols;
	TArray<FVector2D> ScratchPolyPts;

	TWeakObjectPtr<const AOrbitalCharacter> ObservedCaptureHero;
	uint32 SeenGravityCaptureSerial = 0;
	FString ActiveGravityTitle;
	double GravityTitleStartTime = -100.0;
};
