#include "Campaign/Host/ERLayerPlayerController.h"
#include "Blueprint/UserWidget.h"
#include "Campaign/World/ERDialogueSubsystem.h"
#include "Campaign/Host/ERFirstPersonCharacter.h"
#include "Campaign/Progression/ERInventorySubsystem.h"
#include "Campaign/Host/ERLayerGameModeBase.h"
#include "Campaign/Host/ERModalInputSubsystem.h"
#include "Campaign/Progression/ERRewardSubsystem.h"
#include "Campaign/Combat/ERWeaponSubsystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/ERAssetCatalog.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"

namespace
{
	// 武器挂在手部骨骼下，中间有非渲染节点，换枪时也会重新创建配件。
	void HideViewModelTree(const USceneComponent* Node, TSet<FPrimitiveComponentId>& HiddenComponents)
	{
		if (const auto* Primitive = Cast<UPrimitiveComponent>(Node); Primitive && Primitive->IsRegistered())
		{
			HiddenComponents.Add(Primitive->GetPrimitiveSceneId());
		}
		for (const USceneComponent* Child : Node->GetAttachChildren())
		{
			if (Child)
			{
				HideViewModelTree(Child, HiddenComponents);
			}
		}
	}
}

void AERLayerPlayerController::UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& HiddenComponents)
{
	Super::UpdateHiddenComponents(ViewLocation, HiddenComponents);
	if (bCameraMode)
	{
		// 只过滤本地视图，保留驾驶、离船等流程对角色和武器的可见性控制。
		const auto* Hero = Cast<AERFirstPersonCharacter>(GetPawn());
		if (Hero && Hero->GetFirstPersonMesh())
		{
			HideViewModelTree(Hero->GetFirstPersonMesh(), HiddenComponents);
		}
	}
}

void AERLayerPlayerController::BeginPlay()
{
	Super::BeginPlay();
	RegisterCombatInputs();
}

void AERLayerPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	UnregisterCombatInputs();
	Super::EndPlay(Reason);
}

void AERLayerPlayerController::RegisterCombatInputs()
{
	UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
	if (!Sub)
	{
		return;
	}

	struct FInputSpec { const TCHAR* Path; int32 Priority; };
	const FInputSpec Specs[] = {
		{TEXT("/Game/Input/IMC_Default.IMC_Default"), 0},
		{TEXT("/Game/Input/IMC_MouseLook.IMC_MouseLook"), 0},
		{TEXT("/Game/Variant_Shooter/Input/IMC_Weapons.IMC_Weapons"), 1}
	};
	UERAssetCatalog* AssetCat = UERAssetCatalog::Get(this);
	for (const FInputSpec& Spec : Specs)
	{
		UInputMappingContext* MC = AssetCat ? AssetCat->LoadAsset<UInputMappingContext>(Spec.Path) : nullptr;
		if (!MC)
		{
			MC = LoadObject<UInputMappingContext>(nullptr, Spec.Path);
		}
		if (MC && !Sub->HasMappingContext(MC))
		{
			Sub->AddMappingContext(MC, Spec.Priority);
			RegisteredInputs.Add(MC);
		}
	}
}

void AERLayerPlayerController::UnregisterCombatInputs()
{
	if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		for (UInputMappingContext* MC : RegisteredInputs)
		{
			if (MC)
			{
				Sub->RemoveMappingContext(MC);
			}
		}
	}
	RegisteredInputs.Reset();
}

void AERLayerPlayerController::SetGameplayInputMode()
{
	bShowMouseCursor = false;
	bEnableClickEvents = false;
	bEnableMouseOverEvents = false;
	CurrentMouseCursor = EMouseCursor::Default;
	SetInputMode(FInputModeGameOnly());
}

void AERLayerPlayerController::SetLoadingInputMode(UUserWidget* ScreenWidget)
{
	SetMovementPaused(true, TEXT("Loading"));
	bShowMouseCursor = true;
	bEnableClickEvents = true;
	bEnableMouseOverEvents = true;
	CurrentMouseCursor = EMouseCursor::Default;
	FInputModeUIOnly Mode;
	if (ScreenWidget)
	{
		Mode.SetWidgetToFocus(ScreenWidget->TakeWidget());
	}
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);
}

void AERLayerPlayerController::SetRewardInputMode(bool bActive)
{
	SetModalInputMode(bActive);
}

void AERLayerPlayerController::SetModalInputMode(bool bActive)
{
	if (bActive)
	{
		if (AERFirstPersonCharacter* Hero = Cast<AERFirstPersonCharacter>(GetPawn()))
		{
			Hero->DoStopFiring();
		}
		bShowMouseCursor = true;
		bEnableClickEvents = true;
		bEnableMouseOverEvents = true;
		CurrentMouseCursor = EMouseCursor::Default;
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Mode.SetHideCursorDuringCapture(false);
		SetInputMode(Mode);
	}
	else
	{
		SetGameplayInputMode();
	}
}

void AERLayerPlayerController::SetMovementPaused(bool bPaused, FName Token, bool bStopMovement)
{
	if (UERModalInputSubsystem* ModalSub = UERModalInputSubsystem::Get(this))
	{
		ModalSub->SetInputLockToken(this, Token, bPaused, bStopMovement);
		return;
	}
	if (bPaused)
	{
		if (AERFirstPersonCharacter* Hero = Cast<AERFirstPersonCharacter>(GetPawn()))
		{
			Hero->DoStopFiring();
		}
	}
	SetIgnoreMoveInput(bPaused);
	SetIgnoreLookInput(bPaused);
	if (bPaused && bStopMovement && GetCharacter() && GetCharacter()->GetCharacterMovement())
	{
		GetCharacter()->GetCharacterMovement()->StopMovementImmediately();
	}
}

bool AERLayerPlayerController::ProcessLayerInput(AERLayerGameModeBase& GM)
{
	const EERModalKind ActiveModal = UERModalInputSubsystem::ResolveActiveModal(GM);
	const bool bMapOpen = GM.ShouldToggleMapWithTab() && ActiveModal == EERModalKind::None && IsInputKeyDown(EKeys::Tab);
	GM.SetMapOpen(bMapOpen);
	if (ActiveModal == EERModalKind::None && !bMapOpen && WasInputKeyJustPressed(EKeys::C))
	{
		bCameraMode = !bCameraMode;
	}

	if (ActiveModal == EERModalKind::DeathOverlay)
	{
		if (WasInputKeyJustPressed(EKeys::H) || WasInputKeyJustPressed(EKeys::Escape))
		{
			GM.ReturnToHall();
			return true;
		}
		const bool bNew = WasInputKeyJustPressed(EKeys::N);
		if (bNew || WasInputKeyJustPressed(EKeys::R))
		{
			GM.RequestRetryFromInput(bNew);
		}
		return true;
	}

	if (bMapOpen && WasInputKeyJustPressed(EKeys::H))
	{
		GM.ReturnToHall();
		return true;
	}

	if (ActiveModal == EERModalKind::Dialogue)
	{
		if (UERDialogueSubsystem* DialogueSub = UERDialogueSubsystem::Get(this))
		{
			if (WasInputKeyJustPressed(EKeys::Escape))
			{
				if (UERModalInputSubsystem* ModalSub = UERModalInputSubsystem::Get(this))
				{
					ModalSub->HandleEscape(GM, this);
				}
				else
				{
					DialogueSub->CloseDialogue(GM, this);
				}
				return true;
			}

			int32 VW = 0, VH = 0;
			float MX = 0.f, MY = 0.f;
			GetViewportSize(VW, VH);
			const bool bHasMouse = GetMousePosition(MX, MY);
			const int32 OptCount = DialogueSub->GetActiveOptions().Num();
			const int32 Hovered = (bHasMouse && OptCount > 0)
				? UERDialogueSubsystem::HitTestOption(MX, MY, OptCount, float(VW), float(VH))
				: INDEX_NONE;
			DialogueSub->SetHoveredOption(Hovered);
			CurrentMouseCursor = (Hovered != INDEX_NONE) ? EMouseCursor::Hand : EMouseCursor::Default;

			int32 ChosenOption = INDEX_NONE;
			if (Hovered != INDEX_NONE && WasInputKeyJustPressed(EKeys::LeftMouseButton))
			{
				ChosenOption = Hovered;
			}
			else if (OptCount > 0)
			{
				int32 Slot = 0;
				for (const FKey& Key : {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five,
					EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine})
				{
					if (Slot >= OptCount)
					{
						break;
					}
					if (WasInputKeyJustPressed(Key))
					{
						ChosenOption = Slot;
						break;
					}
					++Slot;
				}
			}
			else if (WasInputKeyJustPressed(EKeys::LeftMouseButton) || WasInputKeyJustPressed(EKeys::SpaceBar) || WasInputKeyJustPressed(EKeys::Enter))
			{
				DialogueSub->CloseDialogue(GM, this);
				return true;
			}

			if (ChosenOption != INDEX_NONE)
			{
				DialogueSub->SelectOption(ChosenOption, GM, this);
			}
			return true;
		}
	}

	if (ActiveModal == EERModalKind::Reward)
	{
		if (WasInputKeyJustPressed(EKeys::Escape))
		{
			if (UERModalInputSubsystem* ModalSub = UERModalInputSubsystem::Get(this))
			{
				ModalSub->HandleEscape(GM, this);
			}
			return true;
		}
		int32 VW = 0, VH = 0;
		float MX = 0.f, MY = 0.f;
		GetViewportSize(VW, VH);
		const bool bHasMouse = GetMousePosition(MX, MY);
		const int32 Hovered = bHasMouse ? UERRewardSubsystem::HitTestRewardCard(MX, MY, float(VW), float(VH)) : INDEX_NONE;
		if (UERRewardSubsystem* RewardSub = UERRewardSubsystem::Get(this))
		{
			RewardSub->SetHoveredReward(Hovered);
		}
		CurrentMouseCursor = (Hovered != INDEX_NONE) ? EMouseCursor::Hand : EMouseCursor::Default;

		int32 ChosenSlot = INDEX_NONE;
		if (Hovered != INDEX_NONE && WasInputKeyJustPressed(EKeys::LeftMouseButton))
		{
			ChosenSlot = Hovered;
		}
		else
		{
			int32 Slot = 0;
			for (const FKey& Key : {EKeys::One, EKeys::Two, EKeys::Three})
			{
				if (WasInputKeyJustPressed(Key))
				{
					ChosenSlot = Slot;
					break;
				}
				++Slot;
			}
		}

		if (ChosenSlot != INDEX_NONE)
		{
			const TArray<int32>& Options = GM.GetActiveRewardOptions();
			const int32 OptionIndex = Options.IsValidIndex(ChosenSlot) ? Options[ChosenSlot] : (ChosenSlot + 1);
			if (UERRewardSubsystem* RewardSub = UERRewardSubsystem::Get(this))
			{
				RewardSub->ApplyRewardSelection(GM, this, OptionIndex);
			}
		}
		return true;
	}

	if (ActiveModal == EERModalKind::WeaponStation)
	{
		UERWeaponSubsystem* WeaponSub = UERWeaponSubsystem::Get(this);
		if (!WeaponSub)
		{
			return true;
		}
		if (WasInputKeyJustPressed(EKeys::Escape))
		{
			if (UERModalInputSubsystem* ModalSub = UERModalInputSubsystem::Get(this))
			{
				ModalSub->HandleEscape(GM, this);
			}
			else
			{
				WeaponSub->CloseWeaponStation(GM, this);
			}
			return true;
		}
		if (WasInputKeyJustPressed(AERLayerGameModeBase::InteractKey))
		{
			WeaponSub->CloseWeaponStation(GM, this);
			return true;
		}

		int32 VW = 0, VH = 0;
		float MX = 0.f, MY = 0.f;
		GetViewportSize(VW, VH);
		const bool bHasMouse = GetMousePosition(MX, MY);
		const int32 Total = WeaponSub->GetUnlockedWeaponCount();
		const int32 Hovered = bHasMouse ? UERWeaponSubsystem::HitTestWeaponCard(MX, MY, float(VW), float(VH), Total) : INDEX_NONE;
		WeaponSub->SetHoveredWeaponSlot(Hovered);
		CurrentMouseCursor = (Hovered != INDEX_NONE) ? EMouseCursor::Hand : EMouseCursor::Default;

		int32 ChosenSlot = INDEX_NONE;
		if (Hovered != INDEX_NONE && WasInputKeyJustPressed(EKeys::LeftMouseButton))
		{
			ChosenSlot = Hovered;
		}
		else
		{
			int32 Slot = 0;
			for (const FKey& Key : {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five,
				EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine, EKeys::Zero})
			{
				if (WasInputKeyJustPressed(Key))
				{
					ChosenSlot = Slot;
					break;
				}
				++Slot;
			}
		}

		if (ChosenSlot != INDEX_NONE)
		{
			WeaponSub->ApplyWeaponSelection(GM, this, ChosenSlot);
		}
		return true;
	}

	if (UERInventorySubsystem* InvSub = UERInventorySubsystem::Get(this))
	{
		if (ActiveModal == EERModalKind::Inventory)
		{
			if (WasInputKeyJustPressed(EKeys::B))
			{
				InvSub->CloseInventory(GM, this);
				return true;
			}
			if (WasInputKeyJustPressed(EKeys::Escape))
			{
				if (UERModalInputSubsystem* ModalSub = UERModalInputSubsystem::Get(this))
				{
					ModalSub->HandleEscape(GM, this);
				}
				else if (InvSub->IsContextMenuOpen())
				{
					InvSub->CloseContextMenu();
				}
				else
				{
					InvSub->CloseInventory(GM, this);
				}
				return true;
			}

			int32 VW = 0, VH = 0;
			float MX = 0.f, MY = 0.f;
			GetViewportSize(VW, VH);
			const bool bHasMouse = GetMousePosition(MX, MY);

			if (InvSub->IsContextMenuOpen())
			{
				const int32 MenuHit = bHasMouse ? InvSub->HitTestContextMenu(MX, MY, float(VW), float(VH)) : INDEX_NONE;
				InvSub->SetContextMenuHovered(MenuHit);
				CurrentMouseCursor = (MenuHit != INDEX_NONE) ? EMouseCursor::Hand : EMouseCursor::Default;

				if (WasInputKeyJustPressed(EKeys::LeftMouseButton))
				{
					if (MenuHit != INDEX_NONE)
					{
						InvSub->ExecuteContextMenuAction(MenuHit, GM, this);
					}
					else
					{
						InvSub->CloseContextMenu();
					}
				}
				else if (WasInputKeyJustPressed(EKeys::RightMouseButton))
				{
					const int32 HoveredSlot = bHasMouse ? UERInventorySubsystem::HitTestSlot(MX, MY, float(VW), float(VH)) : INDEX_NONE;
					if (HoveredSlot != INDEX_NONE && !InvSub->GetSlots()[HoveredSlot].IsEmpty() && InvSub->GetCursorStack().IsEmpty())
					{
						InvSub->OpenContextMenu(HoveredSlot, MX, MY);
					}
					else
					{
						InvSub->CloseContextMenu();
					}
				}
				return true;
			}

			const bool bOverClose = bHasMouse && UERInventorySubsystem::GetCloseButtonRect(float(VW), float(VH)).Contains(MX, MY);
			const bool bOverSort = bHasMouse && UERInventorySubsystem::GetSortButtonRect(float(VW), float(VH)).Contains(MX, MY);
			const int32 Hovered = (bHasMouse && !bOverClose && !bOverSort)
				? UERInventorySubsystem::HitTestSlot(MX, MY, float(VW), float(VH))
				: INDEX_NONE;
			InvSub->SetCloseHovered(bOverClose);
			InvSub->SetSortHovered(bOverSort);
			InvSub->SetHoveredSlot(Hovered);
			CurrentMouseCursor = (bOverClose || bOverSort || Hovered != INDEX_NONE) ? EMouseCursor::Hand : EMouseCursor::Default;

			if (WasInputKeyJustPressed(EKeys::LeftMouseButton))
			{
				if (bOverClose)
				{
					InvSub->CloseInventory(GM, this);
				}
				else if (bOverSort)
				{
					InvSub->QuickSortInventory();
				}
				else if (Hovered != INDEX_NONE)
				{
					InvSub->HandleSlotLeftClick(Hovered);
				}
				else if (bHasMouse && !UERInventorySubsystem::IsInsidePanel(MX, MY, float(VW), float(VH)) && !InvSub->GetCursorStack().IsEmpty())
				{
					InvSub->DropCursorItem(GM, this);
				}
			}
			else if (WasInputKeyJustPressed(EKeys::RightMouseButton) && Hovered != INDEX_NONE)
			{
				if (InvSub->GetCursorStack().IsEmpty() && !InvSub->GetSlots()[Hovered].IsEmpty())
				{
					InvSub->OpenContextMenu(Hovered, MX, MY);
				}
				else
				{
					InvSub->HandleSlotRightClick(Hovered);
				}
			}
			return true;
		}

		if (GM.IsEntered() && !GM.IsLayerWon() && !GM.IsRewardOpen() && !GM.IsWeaponStationOpen() && !GM.IsDialogueOpen() && WasInputKeyJustPressed(EKeys::B))
		{
			InvSub->OpenInventory(GM, this);
			return true;
		}
	}

	if (GM.IsCombatActive() && WasInputKeyJustPressed(EKeys::R))
	{
		if (AERFirstPersonCharacter* Hero = Cast<AERFirstPersonCharacter>(GetPawn()))
		{
			Hero->DoReload();
		}
	}

	if (GM.IsCombatActive() && WasInputKeyJustPressed(AERLayerGameModeBase::InteractKey))
	{
		if (GM.TryOpenRelicDrop(this))
		{
			return true;
		}
		if (GM.TryOpenWeaponStation(this))
		{
			return true;
		}
		if (GM.TryStartDialogue(this))
		{
			return true;
		}
		if (GM.DispatchLayerInteract(this))
		{
			return true;
		}
	}

	return false;
}
