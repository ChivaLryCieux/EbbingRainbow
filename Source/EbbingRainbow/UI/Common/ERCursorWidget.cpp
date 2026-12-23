// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/Common/ERCursorWidget.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "Styling/SlateBrush.h"
#include "Widgets/SLeafWidget.h"

namespace
{
	constexpr double MaxCursorStepSeconds = 0.1;
	constexpr double CursorHiddenResetSeconds = 0.5;
}

int32 FERCursorAnimator::Advance(double NowSeconds, bool bHovered, bool bPressed)
{
	if (!bHasTimestamp)
	{
		bHasTimestamp = true;
		LastTimestamp = NowSeconds;
		bLastPressed = bPressed;
		FrameAccum = 0.0;
		if (bPressed)
		{
			State = EERCursorState::Press;
			FrameIndex = PressFirst;
		}
		else
		{
			State = bHovered ? EERCursorState::Hover : EERCursorState::Idle;
			FrameIndex = bHovered ? HoverFirst : IdleFirst;
		}
		return FrameIndex;
	}

	const double RawDt = NowSeconds - LastTimestamp;
	LastTimestamp = NowSeconds;

	if (RawDt > CursorHiddenResetSeconds)
	{
		FrameAccum = 0.0;
		bLastPressed = bPressed;
		if (bPressed)
		{
			State = EERCursorState::Press;
			FrameIndex = PressLast;
		}
		else
		{
			State = bHovered ? EERCursorState::Hover : EERCursorState::Idle;
			FrameIndex = bHovered ? HoverFirst : IdleFirst;
		}
		return FrameIndex;
	}

	return Step(FMath::Clamp(RawDt, 0.0, MaxCursorStepSeconds), bHovered, bPressed);
}

int32 FERCursorAnimator::Step(double DeltaSeconds, bool bHovered, bool bPressed)
{
	const bool bJustPressed = bPressed && !bLastPressed;
	bLastPressed = bPressed;

	if (bJustPressed && State != EERCursorState::Press)
	{
		State = EERCursorState::Press;
		FrameIndex = PressFirst;
		FrameAccum = 0.0;
		return FrameIndex;
	}

	// 即时响应悬停进出，消除最多一帧的过渡延迟
	switch (State)
	{
	case EERCursorState::Idle:
		if (bHovered)
		{
			State = EERCursorState::Enter;
			FrameIndex = EnterFirst;
			FrameAccum = 0.0;
		}
		break;
	case EERCursorState::Hover:
		if (!bHovered)
		{
			State = EERCursorState::Leave;
			FrameIndex = EnterLast;
			FrameAccum = 0.0;
		}
		break;
	case EERCursorState::Enter:
		if (!bHovered)
		{
			State = EERCursorState::Leave;
			FrameIndex = FMath::Clamp(FrameIndex, EnterFirst, EnterLast);
		}
		break;
	case EERCursorState::Leave:
		if (bHovered)
		{
			State = EERCursorState::Enter;
			FrameIndex = FMath::Clamp(FrameIndex, EnterFirst, EnterLast);
		}
		break;
	default:
		break;
	}

	if (DeltaSeconds > 0.0)
	{
		FrameAccum += DeltaSeconds;
	}

	while (FrameAccum >= FrameDuration)
	{
		FrameAccum -= FrameDuration;
		switch (State)
		{
		case EERCursorState::Idle:
			FrameIndex = (FrameIndex >= IdleLast || FrameIndex < IdleFirst) ? IdleFirst : (FrameIndex + 1);
			break;

		case EERCursorState::Enter:
			if (!bHovered)
			{
				State = EERCursorState::Leave;
				FrameIndex = FMath::Clamp(FrameIndex, EnterFirst, EnterLast);
				if (FrameIndex <= EnterFirst)
				{
					State = EERCursorState::Idle;
					FrameIndex = IdleFirst;
				}
				else
				{
					--FrameIndex;
				}
			}
			else if (FrameIndex >= EnterLast)
			{
				State = EERCursorState::Hover;
				FrameIndex = HoverFirst;
			}
			else
			{
				++FrameIndex;
			}
			break;

		case EERCursorState::Hover:
			FrameIndex = (FrameIndex >= HoverLast || FrameIndex < HoverFirst) ? HoverFirst : (FrameIndex + 1);
			break;

		case EERCursorState::Leave:
			if (bHovered)
			{
				State = EERCursorState::Enter;
				FrameIndex = FMath::Clamp(FrameIndex, EnterFirst, EnterLast);
				if (FrameIndex >= EnterLast)
				{
					State = EERCursorState::Hover;
					FrameIndex = HoverFirst;
				}
				else
				{
					++FrameIndex;
				}
			}
			else if (FrameIndex <= EnterFirst)
			{
				State = EERCursorState::Idle;
				FrameIndex = IdleFirst;
			}
			else
			{
				--FrameIndex;
			}
			break;

		case EERCursorState::Press:
			if (FrameIndex < PressLast)
			{
				++FrameIndex;
			}
			else if (!bPressed)
			{
				State = EERCursorState::Release;
				FrameIndex = ReleaseFirst;
			}
			break;

		case EERCursorState::Release:
			if (FrameIndex < ReleaseLast)
			{
				++FrameIndex;
			}
			else if (bPressed)
			{
				State = EERCursorState::Press;
				FrameIndex = PressFirst;
			}
			else if (bHovered)
			{
				State = EERCursorState::Hover;
				FrameIndex = HoverFirst;
			}
			else
			{
				State = EERCursorState::Leave;
				FrameIndex = EnterLast;
			}
			break;
		}
	}

	return FrameIndex;
}

FBox2f FERCursorAnimator::ComputeFrameUV(int32 InFrameIndex)
{
	const int32 Clamped = FMath::Clamp(InFrameIndex, 0, FrameCount - 1);
	const int32 Col = Clamped % Columns;
	const int32 Row = Clamped / Columns;
	const float InvCols = 1.0f / static_cast<float>(Columns);
	const float InvRows = 1.0f / static_cast<float>(Rows);
	return FBox2f(
		FVector2f(Col * InvCols, Row * InvRows),
		FVector2f((Col + 1) * InvCols, (Row + 1) * InvRows));
}

class SERAnimatedCursor : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SERAnimatedCursor)
		: _bIsHoverCursor(false)
		, _Texture(nullptr)
	{}
		SLATE_ARGUMENT(bool, bIsHoverCursor)
		SLATE_ARGUMENT(UTexture2D*, Texture)
		SLATE_ARGUMENT(TSharedPtr<FERCursorAnimator>, Animator)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		bIsHoverCursor = InArgs._bIsHoverCursor;
		Animator = InArgs._Animator;

		Brush.DrawAs = ESlateBrushDrawType::Image;
		Brush.Tiling = ESlateBrushTileType::NoTile;
		Brush.ImageSize = FVector2D(FERCursorAnimator::TexWidthPx, FERCursorAnimator::TexHeightPx);
		Brush.TintColor = FSlateColor(FLinearColor::White);
		Brush.SetResourceObject(InArgs._Texture);
		Brush.SetUVRegion(FERCursorAnimator::ComputeFrameUV(FERCursorAnimator::IdleFirst));
		SetVisibility(EVisibility::HitTestInvisible);
	}

	void SetTexture(UTexture2D* InTexture)
	{
		Brush.SetResourceObject(InTexture);
	}

	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override
	{
		// DrawCursor 会把控件中心对齐到鼠标指针位置；这里用对称画布 (86x86 @1x) 使点击点 (5,5) 精准落在中心
		const float Size = FERCursorAnimator::CanvasSizePx * LayoutScaleMultiplier;
		return FVector2D(Size, Size);
	}

	virtual int32 OnPaint(
		const FPaintArgs& Args,
		const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled) const override
	{
		if (!Brush.GetResourceObject() || !Animator.IsValid())
		{
			return LayerId;
		}

		const bool bLeftDown = FSlateApplication::IsInitialized()
			&& FSlateApplication::Get().GetPressedMouseButtons().Contains(EKeys::LeftMouseButton);
		const int32 Frame = Animator->Advance(FPlatformTime::Seconds(), bIsHoverCursor, bLeftDown);
		if (Frame != CachedFrameIndex)
		{
			CachedFrameIndex = Frame;
			Brush.SetUVRegion(FERCursorAnimator::ComputeFrameUV(Frame));
		}

		const FVector2f LocalSize = AllottedGeometry.GetLocalSize();
		const float Scale = (FERCursorAnimator::CanvasSizePx > 0.0f)
			? (LocalSize.X / FERCursorAnimator::CanvasSizePx)
			: 1.0f;
		const FVector2f DrawSize(
			FERCursorAnimator::DisplaySizePx * Scale,
			FERCursorAnimator::DisplaySizePx * Scale);
		const FVector2f HotSpotScaled(
			FERCursorAnimator::HotSpotDisplayPx * Scale,
			FERCursorAnimator::HotSpotDisplayPx * Scale);
		const FVector2f DrawOffset = LocalSize * 0.5f - HotSpotScaled;

		FSlateDrawElement::MakeBox(
			OutDrawElements,
			LayerId,
			AllottedGeometry.ToPaintGeometry(DrawSize, FSlateLayoutTransform(DrawOffset)),
			&Brush,
			ESlateDrawEffect::None,
			InWidgetStyle.GetColorAndOpacityTint());
		return LayerId;
	}

private:
	bool bIsHoverCursor = false;
	TSharedPtr<FERCursorAnimator> Animator;
	mutable FSlateBrush Brush;
	mutable int32 CachedFrameIndex = FERCursorAnimator::IdleFirst;
};

void UERCursorSubsystem::Deinitialize()
{
	Animator.Reset();
	SpriteSheet = nullptr;
	Super::Deinitialize();
}

TSharedRef<FERCursorAnimator> UERCursorSubsystem::GetAnimator()
{
	if (!Animator.IsValid())
	{
		Animator = MakeShared<FERCursorAnimator>();
	}
	return Animator.ToSharedRef();
}

UTexture2D* UERCursorSubsystem::GetOrLoadSpriteSheet()
{
	if (!SpriteSheet)
	{
		SpriteSheet = LoadObject<UTexture2D>(nullptr, FERCursorAnimator::SpriteSheetPath);
	}
	return SpriteSheet;
}

TSharedRef<SWidget> UERCursorWidgetBase::RebuildWidget()
{
	if (HasAnyFlags(RF_ClassDefaultObject))
	{
		return SNew(SERAnimatedCursor);
	}

	TSharedPtr<FERCursorAnimator> Anim;
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UERCursorSubsystem* Sub = GI->GetSubsystem<UERCursorSubsystem>())
		{
			Anim = Sub->GetAnimator();
			CachedTexture = Sub->GetOrLoadSpriteSheet();
		}
	}

	if (!Anim.IsValid())
	{
		if (!LocalFallbackAnimator.IsValid())
		{
			LocalFallbackAnimator = MakeShared<FERCursorAnimator>();
		}
		Anim = LocalFallbackAnimator;
	}

	if (!CachedTexture)
	{
		CachedTexture = LoadObject<UTexture2D>(nullptr, FERCursorAnimator::SpriteSheetPath);
	}

	SAssignNew(CursorSlateWidget, SERAnimatedCursor)
		.bIsHoverCursor(IsHoverCursor())
		.Texture(CachedTexture)
		.Animator(Anim);
	return CursorSlateWidget.ToSharedRef();
}

void UERCursorWidgetBase::ReleaseSlateResources(bool bReleaseChildren)
{
	CursorSlateWidget.Reset();
	Super::ReleaseSlateResources(bReleaseChildren);
}
