// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/Hall/SanctumCharacterSelectActor.h"

#include "Animation/AnimInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"
#include "UObject/ConstructorHelpers.h"

ASanctumCharacterSelectActor::ASanctumCharacterSelectActor()
{
	PrimaryActorTick.bCanEverTick = false;

	// 根胶囊与玩家同尺寸：原点 = 胶囊中心，所以网格下移 96cm 贴地
	Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	Capsule->InitCapsuleSize(34.0f, 96.0f);
	Capsule->SetCollisionProfileName(TEXT("BlockAll"));
	Capsule->SetGenerateOverlapEvents(false);
	SetRootComponent(Capsule);

	HeroMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("HeroMesh"));
	HeroMesh->SetupAttachment(Capsule);
	HeroMesh->SetRelativeLocation(FVector(-10.0f, 0.0f, -96.0f));
	HeroMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	HeroMesh->SetCollisionProfileName(TEXT("NoCollision"));

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> MeshFinder(
		TEXT("/Game/Characters/Meridian/SK_C3_Paradox/SK_C3_Paradox.SK_C3_Paradox"));
	if (MeshFinder.Succeeded())
	{
		HeroMesh->SetSkeletalMesh(MeshFinder.Object);
	}

	static ConstructorHelpers::FObjectFinder<UClass> AnimFinder(
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed_C"));
	if (AnimFinder.Succeeded())
	{
		HeroMesh->SetAnimationMode(EAnimationMode::AnimationBlueprint);
		HeroMesh->SetAnimInstanceClass(AnimFinder.Object);
	}
}

void ASanctumCharacterSelectActor::Interact(APlayerController* RequestingController)
{
	// 面板由 AHallHUD 打开；此处保留为蓝图可扩展入口。
}

bool ASanctumCharacterSelectActor::IsInteractionCandidate(const FVector& ViewLocation, const FVector& ViewForward, float& OutDistanceSq) const
{
	const FVector Center = GetActorLocation();
	OutDistanceSq = FVector::DistSquared(ViewLocation, Center);

	const float Radius = FMath::Max(40.0f, InteractionRadius);
	if (OutDistanceSq > FMath::Square(Radius))
	{
		return false;
	}
	if (OutDistanceSq <= FMath::Square(FMath::Max(0.0f, CloseRangeOverride)))
	{
		return true;
	}

	FVector ToActor2D = Center - ViewLocation;
	ToActor2D.Z = 0.0f;
	FVector View2D = ViewForward;
	View2D.Z = 0.0f;
	if (!ToActor2D.Normalize() || !View2D.Normalize())
	{
		return true;
	}
	return FVector::DotProduct(View2D, ToActor2D) >= MinViewDot;
}

UTexture2D* ASanctumCharacterSelectActor::ResolvePortraitTexture() const
{
	return Hero.Portrait.LoadSynchronous();
}
