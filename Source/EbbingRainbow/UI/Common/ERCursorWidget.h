// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ERCursorWidget.generated.h"

class SERAnimatedCursor;
class UTexture2D;

/** ER_Cursor_B 动画状态机状态（参数与 Art/UI/Cursor/ER_Cursor_B/Runtime/ER_Cursor_B.json 对齐）。 */
enum class EERCursorState : uint8
{
	Idle,
	Enter,
	Hover,
	Leave,
	Press,
	Release
};

/**
 * 纯 C++ 帧状态机：
 *  - 8x11 雪碧图（768x1056，每格 96x96，无边距），25 fps（40 ms/帧）
 *  - idle 000-039 循环；enter 040-045 单次；hover 046-075 循环；
 *    leave 为 enter 倒播（045->040）回 idle；press 076-081 收紧并在 081 保持；
 *    release 082-087 回弹后按当前悬停状态切入 hover 或 leave。
 *  - 使用单调真实时间驱动，在 SetGamePaused(true) 的暂停菜单下仍正常播帧。
 */
class EBBINGRAINBOW_API FERCursorAnimator
{
public:
	static constexpr int32 Columns = 8;
	static constexpr int32 Rows = 11;
	static constexpr int32 FrameCount = 88;
	static constexpr float TexWidthPx = 768.0f;
	static constexpr float TexHeightPx = 1056.0f;
	static constexpr float DisplaySizePx = 48.0f;
	static constexpr float HotSpotDisplayPx = 5.0f; // 48 * 10 / 96
	static constexpr double FrameRate = 25.0;
	static constexpr double FrameDuration = 1.0 / FrameRate;

	static constexpr int32 IdleFirst = 0;
	static constexpr int32 IdleLast = 39;
	static constexpr int32 EnterFirst = 40;
	static constexpr int32 EnterLast = 45;
	static constexpr int32 HoverFirst = 46;
	static constexpr int32 HoverLast = 75;
	static constexpr int32 PressFirst = 76;
	static constexpr int32 PressLast = 81;
	static constexpr int32 ReleaseFirst = 82;
	static constexpr int32 ReleaseLast = 87;

	static constexpr float HalfExtentPx = (DisplaySizePx - HotSpotDisplayPx > HotSpotDisplayPx)
		? (DisplaySizePx - HotSpotDisplayPx)
		: HotSpotDisplayPx;
	static constexpr float CanvasSizePx = HalfExtentPx * 2.0f;

	static constexpr TCHAR SpriteSheetPath[] = TEXT("/Game/UI/Cursor/T_UI_Cursor_B.T_UI_Cursor_B");

	int32 Advance(double NowSeconds, bool bHovered, bool bPressed);
	int32 Step(double DeltaSeconds, bool bHovered, bool bPressed);

	EERCursorState GetState() const { return State; }
	int32 GetFrameIndex() const { return FrameIndex; }

	static FBox2f ComputeFrameUV(int32 InFrameIndex);

private:
	EERCursorState State = EERCursorState::Idle;
	int32 FrameIndex = IdleFirst;
	double FrameAccum = 0.0;
	double LastTimestamp = 0.0;
	bool bHasTimestamp = false;
	bool bLastPressed = false;
};

/** 进程内按 GameInstance 共享一份光标状态机与雪碧图引用，使 Default/Hand 无缝衔接。 */
UCLASS()
class EBBINGRAINBOW_API UERCursorSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;

	TSharedRef<FERCursorAnimator> GetAnimator();
	UTexture2D* GetOrLoadSpriteSheet();

private:
	TSharedPtr<FERCursorAnimator> Animator;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> SpriteSheet = nullptr;
};

/** 软件光标基类：在 OnPaint 中直接驱动帧动画（Slate DrawCursor 不调用光标控件的 Tick）。 */
UCLASS(Abstract)
class EBBINGRAINBOW_API UERCursorWidgetBase : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool IsHoverCursor() const { return false; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

private:
	TSharedPtr<SERAnimatedCursor> CursorSlateWidget;
	TSharedPtr<FERCursorAnimator> LocalFallbackAnimator;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> CachedTexture = nullptr;
};

/** 常态光标（Default）。 */
UCLASS()
class EBBINGRAINBOW_API UERCursorDefaultWidget : public UERCursorWidgetBase
{
	GENERATED_BODY()

public:
	virtual bool IsHoverCursor() const override { return false; }
};

/** 悬停可交互控件光标（Hand）。 */
UCLASS()
class EBBINGRAINBOW_API UERCursorHandWidget : public UERCursorWidgetBase
{
	GENERATED_BODY()

public:
	virtual bool IsHoverCursor() const override { return true; }
};
