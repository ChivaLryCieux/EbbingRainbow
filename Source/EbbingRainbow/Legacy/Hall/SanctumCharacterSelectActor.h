// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SanctumCharacterSelectActor.generated.h"

class APlayerController;
class UAnimInstance;
class UCapsuleComponent;
class USceneComponent;
class USkeletalMesh;
class USkeletalMeshComponent;
class UTexture2D;

/** 单个可选角色的展示档案（原画、数值、默认武器）。后续新增角色只需再添加一份档案。 */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FSanctumHeroProfile
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero")
	FText HeroName = INVTEXT("悖论");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero")
	FText HeroTitle = INVTEXT("PARADOX · C3");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero")
	TSoftObjectPtr<UTexture2D> Portrait = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/UI/Textures/T_UI_HeroPortrait_Placeholder.T_UI_HeroPortrait_Placeholder")));

	/** 原画缩放（1 = 默认适配画幅；等比缩放，不会拉伸） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Portrait", meta = (ClampMin = "0.1", ClampMax = "5.0"))
	float PortraitScale = 1.0f;

	/** 原画偏移，按屏幕宽/高的比例（X：+右，Y：+下；0.1 = 10% 屏幕） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Portrait")
	FVector2D PortraitOffset = FVector2D::ZeroVector;

	// ---- 角色数值（与 ERFirstPersonCharacter / ERRunSubsystem 默认值保持一致） ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	int32 MaxHealth = 100;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float WalkSpeed = 620.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float SprintSpeed = 1120.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float JumpVelocity = 460.0f;

	// ---- 默认武器 ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	FText WeaponName = INVTEXT("无天穹步枪");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	float WeaponDamage = 24.0f;

	/** 射击间隔（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	float WeaponRefireSeconds = 0.115f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	int32 MagazineSize = 30;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	float ReloadSeconds = 1.65f;
};

/**
 * 大厅角色选择台：以默认玩家模型（SK_C3_Paradox）站桩展示；走近按 F 打开电影画幅角色选择面板。
 */
UCLASS(Blueprintable, ClassGroup = "EbbingRainbow|Sanctum")
class EBBINGRAINBOW_API ASanctumCharacterSelectActor : public AActor
{
	GENERATED_BODY()

public:
	ASanctumCharacterSelectActor();

	UFUNCTION(BlueprintCallable, Category = "Sanctum|CharacterSelect")
	void Interact(APlayerController* RequestingController);

	bool IsInteractionCandidate(const FVector& ViewLocation, const FVector& ViewForward, float& OutDistanceSq) const;

	UFUNCTION(BlueprintPure, Category = "Sanctum|CharacterSelect")
	FText GetInteractionPrompt() const { return InteractionPrompt; }

	UFUNCTION(BlueprintPure, Category = "Sanctum|CharacterSelect")
	const FSanctumHeroProfile& GetHeroProfile() const { return Hero; }

	UFUNCTION(BlueprintPure, Category = "Sanctum|CharacterSelect")
	UTexture2D* ResolvePortraitTexture() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sanctum|CharacterSelect")
	FSanctumHeroProfile Hero;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sanctum|CharacterSelect", meta = (ClampMin = "40.0", Units = "cm"))
	float InteractionRadius = 320.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sanctum|CharacterSelect", meta = (ClampMin = "-1.0", ClampMax = "1.0"))
	float MinViewDot = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sanctum|CharacterSelect", meta = (ClampMin = "0.0", Units = "cm"))
	float CloseRangeOverride = 150.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sanctum|CharacterSelect")
	FText InteractionPrompt = INVTEXT("F · 交流");

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UCapsuleComponent> Capsule;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USkeletalMeshComponent> HeroMesh;
};
