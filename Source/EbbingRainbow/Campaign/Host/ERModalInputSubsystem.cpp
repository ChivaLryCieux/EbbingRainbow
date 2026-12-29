#include "Campaign/Host/ERModalInputSubsystem.h"
#include "Campaign/World/ERDialogueSubsystem.h"
#include "Campaign/Host/ERFirstPersonCharacter.h"
#include "Campaign/Progression/ERInventorySubsystem.h"
#include "Campaign/Host/ERLayerGameModeBase.h"
#include "Campaign/Combat/ERWeaponSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

UERModalInputSubsystem* UERModalInputSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UERModalInputSubsystem>() : nullptr;
}

bool UERModalInputSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld();
}

void UERModalInputSubsystem::Deinitialize()
{
	ActiveLockTokens.Reset();
	bLockAppliedToPC = false;
	LastEscapeConsumedFrame = MAX_uint64;
	Super::Deinitialize();
}

EERModalKind UERModalInputSubsystem::ResolveActiveModal(const AERLayerGameModeBase& GM)
{
	if (GM.IsLayerWon())
	{
		return EERModalKind::VictoryOverlay;
	}
	if (GM.IsPlayerDead())
	{
		return EERModalKind::DeathOverlay;
	}
	if (GM.IsDialogueOpen())
	{
		return EERModalKind::Dialogue;
	}
	if (GM.IsRewardOpen())
	{
		return EERModalKind::Reward;
	}
	if (GM.IsWeaponStationOpen())
	{
		return EERModalKind::WeaponStation;
	}
	if (GM.IsInventoryOpen())
	{
		return EERModalKind::Inventory;
	}
	return EERModalKind::None;
}

bool UERModalInputSubsystem::HandleEscape(AERLayerGameModeBase& GM, APlayerController* PC)
{
	const EERModalKind Active = ResolveActiveModal(GM);
	switch (Active)
	{
	case EERModalKind::Dialogue:
		if (UERDialogueSubsystem* DialogueSub = UERDialogueSubsystem::Get(this))
		{
			DialogueSub->CloseDialogue(GM, PC);
			LastEscapeConsumedFrame = GFrameCounter;
			return true;
		}
		return false;

	case EERModalKind::WeaponStation:
		if (UERWeaponSubsystem* WeaponSub = UERWeaponSubsystem::Get(this))
		{
			WeaponSub->CloseWeaponStation(GM, PC);
			LastEscapeConsumedFrame = GFrameCounter;
			return true;
		}
		return false;

	case EERModalKind::Inventory:
		if (UERInventorySubsystem* InvSub = UERInventorySubsystem::Get(this))
		{
			if (InvSub->IsContextMenuOpen())
			{
				InvSub->CloseContextMenu();
			}
			else
			{
				InvSub->CloseInventory(GM, PC);
			}
			LastEscapeConsumedFrame = GFrameCounter;
			return true;
		}
		return false;

	case EERModalKind::Reward:
	case EERModalKind::VictoryOverlay:
	case EERModalKind::DeathOverlay:
		// 奖励三选一与结算界面的 Esc 行为由各自界面策略决定（不透传到暂停前端）。
		LastEscapeConsumedFrame = GFrameCounter;
		return true;

	case EERModalKind::None:
	default:
		return false;
	}
}

bool UERModalInputSubsystem::WasEscapeConsumedThisFrame(const UObject* WorldContextObject) const
{
	if (LastEscapeConsumedFrame == GFrameCounter)
	{
		return true;
	}
	if (const UERDialogueSubsystem* DialogueSub = UERDialogueSubsystem::Get(WorldContextObject))
	{
		if (DialogueSub->WasClosedThisFrame())
		{
			return true;
		}
	}
	if (const UERInventorySubsystem* InvSub = UERInventorySubsystem::Get(WorldContextObject))
	{
		if (InvSub->WasClosedThisFrame())
		{
			return true;
		}
	}
	return false;
}

void UERModalInputSubsystem::SetInputLockToken(APlayerController* PC, FName Token, bool bLocked, bool bStopMovement)
{
	if (Token.IsNone())
	{
		return;
	}
	if (bLocked)
	{
		ActiveLockTokens.Add(Token);
	}
	else
	{
		ActiveLockTokens.Remove(Token);
	}
	const bool bShouldBeLocked = !ActiveLockTokens.IsEmpty();

	if (!PC)
	{
		return;
	}
	if (bShouldBeLocked && !bLockAppliedToPC)
	{
		if (AERFirstPersonCharacter* Hero = Cast<AERFirstPersonCharacter>(PC->GetPawn()))
		{
			Hero->DoStopFiring();
		}
		PC->SetIgnoreMoveInput(true);
		PC->SetIgnoreLookInput(true);
		if (bStopMovement)
		{
			if (ACharacter* Char = PC->GetCharacter())
			{
				if (UCharacterMovementComponent* Move = Char->GetCharacterMovement())
				{
					Move->StopMovementImmediately();
				}
			}
		}
		bLockAppliedToPC = true;
	}
	else if (!bShouldBeLocked && bLockAppliedToPC)
	{
		PC->ResetIgnoreMoveInput();
		PC->ResetIgnoreLookInput();
		bLockAppliedToPC = false;
	}
}

void UERModalInputSubsystem::ClearAllInputLocks(APlayerController* PC)
{
	ActiveLockTokens.Reset();
	bLockAppliedToPC = false;
	if (PC)
	{
		PC->ResetIgnoreMoveInput();
		PC->ResetIgnoreLookInput();
	}
}
