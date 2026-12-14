#include "Legacy/Spine/SpineChibiActor.h"
#include "SpineSkeletonDataAsset.h"

ASpineChibiActor::ASpineChibiActor()
{
	PrimaryActorTick.bCanEverTick = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	SkeletonRenderer = CreateDefaultSubobject<USpineSkeletonRendererComponent>(TEXT("SkeletonRenderer"));
	SkeletonRenderer->SetupAttachment(SceneRoot);
	SkeletonRenderer->DepthOffset = 0.25f;

	SkeletonAnimation = CreateDefaultSubobject<USpineSkeletonAnimationComponent>(TEXT("SkeletonAnimation"));
	SkeletonAnimation->PreviewAnimation = TEXT("idle");
	SkeletonAnimation->PreviewSkin = TEXT("default");
}

void ASpineChibiActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyActorVisualSettings();
}

void ASpineChibiActor::BeginPlay()
{
	Super::BeginPlay();

	ApplyActorVisualSettings();

	if (SkeletonAnimation)
	{
		SkeletonAnimation->AnimationEvent.RemoveDynamic(this, &ASpineChibiActor::HandleSpineAnimationEvent);
		SkeletonAnimation->AnimationEvent.AddDynamic(this, &ASpineChibiActor::HandleSpineAnimationEvent);

		if (SkeletonAnimation->SkeletonData && DefaultMixDuration > 0.f)
		{
			SkeletonAnimation->SkeletonData->DefaultMix = DefaultMixDuration;
		}
		PlayIdle();
	}
}

void ASpineChibiActor::ApplyActorVisualSettings()
{
	if (SkeletonRenderer)
	{
		SkeletonRenderer->SetRelativeScale3D(FVector(ChibiScale, ChibiScale, ChibiScale));
	}
	if (SkeletonAnimation && SkeletonAnimation->Atlas && SkeletonAnimation->SkeletonData)
	{
		SkeletonAnimation->SetScaleX(bFacingRight ? 1.f : -1.f);
	}
}

void ASpineChibiActor::PlayIdle()
{
	if (SkeletonAnimation && SkeletonAnimation->HasAnimation(IdleAnimName))
	{
		SkeletonAnimation->SetAnimation(0, IdleAnimName, true);
	}
}

void ASpineChibiActor::PlayMove()
{
	if (SkeletonAnimation && SkeletonAnimation->HasAnimation(MoveAnimName))
	{
		SkeletonAnimation->SetAnimation(0, MoveAnimName, true);
	}
}

void ASpineChibiActor::PlayAttack()
{
	if (SkeletonAnimation && SkeletonAnimation->HasAnimation(AttackAnimName))
	{
		SkeletonAnimation->SetAnimation(0, AttackAnimName, false);
		if (SkeletonAnimation->HasAnimation(IdleAnimName))
		{
			SkeletonAnimation->AddAnimation(0, IdleAnimName, true, 0.f);
		}
	}
}

void ASpineChibiActor::PlayInteract()
{
	if (SkeletonAnimation && SkeletonAnimation->HasAnimation(InteractAnimName))
	{
		SkeletonAnimation->SetAnimation(0, InteractAnimName, false);
		if (SkeletonAnimation->HasAnimation(IdleAnimName))
		{
			SkeletonAnimation->AddAnimation(0, IdleAnimName, true, 0.f);
		}
	}
}

void ASpineChibiActor::SetFacingRight(bool bRight)
{
	bFacingRight = bRight;
	if (SkeletonAnimation && SkeletonAnimation->Atlas && SkeletonAnimation->SkeletonData)
	{
		SkeletonAnimation->SetScaleX(bFacingRight ? 1.f : -1.f);
	}
}

void ASpineChibiActor::HandleSpineAnimationEvent(UTrackEntry* Entry, FSpineEvent Evt)
{
	if (Evt.Name.Equals(TEXT("hit"), ESearchCase::IgnoreCase))
	{
		OnChibiHitEvent.Broadcast(Evt);
	}
}
