#include "Campaign/World/ERDialogueSubsystem.h"
#include "Audio/ERCombatAudio.h"
#include "Campaign/Host/ERLayerGameModeBase.h"
#include "Campaign/World/ERNPCActor.h"
#include "Campaign/World/ERWorldRegistrySubsystem.h"
#include "Core/ERLog.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

UERDialogueSubsystem* UERDialogueSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World)
	{
		return nullptr;
	}
	return World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UERDialogueSubsystem>() : nullptr;
}

FERDialogueRect UERDialogueSubsystem::GetPanelRect(float ViewW, float ViewH)
{
	FERDialogueRect Rect;
	if (ViewW <= 0.f || ViewH <= 0.f)
	{
		return Rect;
	}
	const float S = FMath::Min(ViewW / 1520.f, ViewH / 870.f);
	Rect.Width = FMath::Min(ViewW - 96.f * S, 980.f * S);
	Rect.Height = 196.f * S;
	Rect.Left = (ViewW - Rect.Width) * 0.5f;
	Rect.Top = ViewH - Rect.Height - 54.f * S;
	return Rect;
}

FERDialogueRect UERDialogueSubsystem::GetOptionRect(int32 OptionIndex, int32 OptionCount, float ViewW, float ViewH)
{
	FERDialogueRect Rect;
	if (ViewW <= 0.f || ViewH <= 0.f || OptionCount <= 0 || OptionIndex < 0 || OptionIndex >= OptionCount)
	{
		return Rect;
	}
	const float S = FMath::Min(ViewW / 1520.f, ViewH / 870.f);
	const FERDialogueRect Panel = GetPanelRect(ViewW, ViewH);
	const float PadX = 28.f * S;
	const float Gap = 14.f * S;
	const float OptH = 44.f * S;
	const float MaxRowW = Panel.Width - PadX * 2.f;
	const float DesiredW = FMath::Clamp((MaxRowW - Gap * float(OptionCount - 1)) / float(OptionCount), 140.f * S, 240.f * S);
	const float TotalW = DesiredW * float(OptionCount) + Gap * float(OptionCount - 1);

	Rect.Width = DesiredW;
	Rect.Height = OptH;
	Rect.Left = Panel.Left + Panel.Width - PadX - TotalW + float(OptionIndex) * (DesiredW + Gap);
	Rect.Top = Panel.Top + Panel.Height - OptH - 22.f * S;
	return Rect;
}

int32 UERDialogueSubsystem::HitTestOption(float MouseX, float MouseY, int32 OptionCount, float ViewW, float ViewH)
{
	if (ViewW <= 0.f || ViewH <= 0.f || OptionCount <= 0)
	{
		return INDEX_NONE;
	}
	for (int32 I = 0; I < OptionCount; ++I)
	{
		if (GetOptionRect(I, OptionCount, ViewW, ViewH).Contains(MouseX, MouseY))
		{
			return I;
		}
	}
	return INDEX_NONE;
}

bool UERDialogueSubsystem::WasClosedThisFrame() const
{
	return bHasClosedFrame && LastClosedFrame == GFrameCounter;
}

bool UERDialogueSubsystem::HasPassiveTriggered(FName NpcId) const
{
	return !NpcId.IsNone() && TriggeredPassiveNpcIds.Contains(NpcId);
}

void UERDialogueSubsystem::MarkPassiveTriggered(FName NpcId)
{
	if (!NpcId.IsNone())
	{
		TriggeredPassiveNpcIds.Add(NpcId);
	}
}

void UERDialogueSubsystem::ResetPassiveTriggers()
{
	TriggeredPassiveNpcIds.Reset();
	PassiveAnchors.Reset();
}

void UERDialogueSubsystem::RestorePassiveTriggers(const TArray<FName>& SavedIds)
{
	TriggeredPassiveNpcIds.Reset();
	PassiveAnchors.Reset();
	for (const FName& Id : SavedIds)
	{
		if (!Id.IsNone())
		{
			TriggeredPassiveNpcIds.Add(Id);
		}
	}
}

void UERDialogueSubsystem::ResetDialogueState()
{
	bDialogueOpen = false;
	ActiveNPC.Reset();
	ActiveDialogueId = NAME_None;
	ActiveNode = FERDialogueNodeRow();
	ActiveOptions.Reset();
	HoveredOption = INDEX_NONE;
	OpenElapsed = 0.f;
	PassiveAnchors.Reset();
}

bool UERDialogueSubsystem::ShowNode(const FERDialogueNodeRow& Row)
{
	ActiveNode = Row;
	Row.ParseOptions(ActiveOptions);
	HoveredOption = INDEX_NONE;
	OpenElapsed = 0.f;
	return true;
}

AERNPCActor* UERDialogueSubsystem::FindNearestInteractableNPC(const AERLayerGameModeBase& GM, const APawn* Pawn) const
{
	if (!Pawn || bDialogueOpen || GM.IsLayerWon() || GM.IsPlayerDead())
	{
		return nullptr;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	const FVector Eye = Pawn->GetPawnViewLocation();
	const FVector PawnLoc = Pawn->GetActorLocation();
	double BestDistSq = TNumericLimits<double>::Max();
	AERNPCActor* BestNPC = nullptr;

	const UERWorldRegistrySubsystem* Registry = UERWorldRegistrySubsystem::Get(World);
	if (!Registry)
	{
		return nullptr;
	}
	for (const TWeakObjectPtr<AERNPCActor>& NPCPtr : Registry->GetNPCs())
	{
		AERNPCActor* NPC = NPCPtr.Get();
		if (!IsValid(NPC) || NPC->IsHidden() || !NPC->IsInteractable())
		{
			continue;
		}
		const FVector Target = NPC->GetFocalWorldLocation();
		const double DistSq = FVector::DistSquared(PawnLoc, NPC->GetActorLocation());
		if (DistSq > FMath::Square(NPC->GetInteractRadius()) || DistSq > BestDistSq)
		{
			continue;
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ERNPCInteract), false, Pawn);
		Params.AddIgnoredActor(NPC);
		if (!World->LineTraceTestByChannel(Eye, Target, ECC_Visibility, Params))
		{
			BestDistSq = DistSq;
			BestNPC = NPC;
		}
	}
	return BestNPC;
}

bool UERDialogueSubsystem::TryStartDialogueWithNearest(AERLayerGameModeBase& GM, APlayerController* PC)
{
	AERNPCActor* NPC = FindNearestInteractableNPC(GM, PC ? PC->GetPawn() : nullptr);
	if (!NPC)
	{
		return false;
	}
	return StartDialogue(NPC, NPC->GetDialogueId(), GM, PC, false);
}

bool UERDialogueSubsystem::StartDialogue(
	AERNPCActor* NPC,
	FName DialogueId,
	AERLayerGameModeBase& GM,
	APlayerController* PC,
	bool bFromPassive)
{
	if (bDialogueOpen || !PC || DialogueId.IsNone())
	{
		return false;
	}

	const ER::Campaign::FERDialogueCatalog& Catalog = ER::Campaign::FERDialogueCatalog::Get();
	const FERDialogueNodeRow* Entry = Catalog.FindEntryNode(DialogueId);
	if (!Entry)
	{
		UE_LOG(LogERWFC, Warning, TEXT("[Dialogue] Missing entry node for DialogueId='%s'"), *DialogueId.ToString());
		return false;
	}

	if (NPC)
	{
		if (bFromPassive || (NPC->IsPassiveTriggerEnabled() && NPC->IsPassiveTriggerOnce() && NPC->GetPassiveDialogueId() == DialogueId))
		{
			MarkPassiveTriggered(NPC->GetEffectiveNpcId());
		}
		if (const APawn* Pawn = PC->GetPawn())
		{
			// 立即朝玩家转一次大步，其余平滑转动在 NPC Tick 中完成。
			NPC->FaceWorldLocation(Pawn->GetActorLocation(), 0.05f, 720.f);
		}
	}

	bDialogueOpen = true;
	ActiveNPC = NPC;
	ActiveDialogueId = DialogueId;
	ShowNode(*Entry);

	GM.PauseMovement(true, TEXT("Dialogue"));
	GM.SetDialogueInput(PC, true);

	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::RelicPickup, 0.55f, 1.12f);
	}

	UE_LOG(LogERWFC, Log, TEXT("[Dialogue] Open id='%s' node='%s' npc='%s' passive=%d"),
		*DialogueId.ToString(),
		*Entry->NodeId.ToString(),
		NPC ? *NPC->GetEffectiveNpcId().ToString() : TEXT("None"),
		bFromPassive ? 1 : 0);

	OnDialogueStarted.Broadcast(DialogueId, NPC);
	return true;
}

bool UERDialogueSubsystem::SelectOption(int32 OptionIndex, AERLayerGameModeBase& GM, APlayerController* PC)
{
	if (!bDialogueOpen || !ActiveOptions.IsValidIndex(OptionIndex))
	{
		return false;
	}

	const FERDialogueOption Chosen = ActiveOptions[OptionIndex];
	AERNPCActor* NPC = ActiveNPC.Get();

	if (!Chosen.ActionTag.IsNone())
	{
		OnDialogueAction.Broadcast(Chosen.ActionTag, NPC);
	}

	if (Chosen.NextNodeId.IsNone())
	{
		CloseDialogue(GM, PC);
		return true;
	}

	const ER::Campaign::FERDialogueCatalog& Catalog = ER::Campaign::FERDialogueCatalog::Get();
	if (const FERDialogueNodeRow* Next = Catalog.FindNode(ActiveDialogueId, Chosen.NextNodeId))
	{
		ShowNode(*Next);
		return true;
	}

	UE_LOG(LogERWFC, Warning, TEXT("[Dialogue] NextNodeId='%s' not found in '%s'; closing"),
		*Chosen.NextNodeId.ToString(), *ActiveDialogueId.ToString());
	CloseDialogue(GM, PC);
	return true;
}

void UERDialogueSubsystem::CloseDialogue(AERLayerGameModeBase& GM, APlayerController* PC)
{
	if (!bDialogueOpen)
	{
		return;
	}

	const FName EndedId = ActiveDialogueId;
	AERNPCActor* EndedNPC = ActiveNPC.Get();

	bDialogueOpen = false;
	ActiveNPC.Reset();
	ActiveDialogueId = NAME_None;
	ActiveNode = FERDialogueNodeRow();
	ActiveOptions.Reset();
	HoveredOption = INDEX_NONE;
	OpenElapsed = 0.f;
	LastClosedFrame = GFrameCounter;
	bHasClosedFrame = true;

	GM.SetDialogueInput(PC, false);
	GM.PauseMovement(false, TEXT("Dialogue"));

	UE_LOG(LogERWFC, Log, TEXT("[Dialogue] Close id='%s' npc='%s'"),
		*EndedId.ToString(),
		EndedNPC ? *EndedNPC->GetEffectiveNpcId().ToString() : TEXT("None"));

	OnDialogueEnded.Broadcast(EndedId, EndedNPC);
}

void UERDialogueSubsystem::TickDialogueReveal(float DeltaSeconds)
{
	if (bDialogueOpen && DeltaSeconds > 0.f)
	{
		OpenElapsed += DeltaSeconds;
	}
}

void UERDialogueSubsystem::TickPassiveTriggers(AERLayerGameModeBase& GM, APlayerController* PC, float DeltaSeconds)
{
	if (bDialogueOpen || !PC || !GM.IsCombatActive())
	{
		return;
	}
	APawn* Pawn = PC->GetPawn();
	UWorld* World = GetWorld();
	if (!Pawn || !World)
	{
		return;
	}

	const FVector PawnEye = Pawn->GetPawnViewLocation();
	const FVector PawnWorldLoc = Pawn->GetActorLocation();

	const UERWorldRegistrySubsystem* Registry = UERWorldRegistrySubsystem::Get(World);
	if (!Registry)
	{
		return;
	}
	for (const TWeakObjectPtr<AERNPCActor>& NPCPtr : Registry->GetNPCs())
	{
		AERNPCActor* NPC = NPCPtr.Get();
		if (!IsValid(NPC) || NPC->IsHidden() || !NPC->IsPassiveTriggerEnabled())
		{
			continue;
		}
		const FName Id = NPC->GetEffectiveNpcId();
		if (NPC->IsPassiveTriggerOnce() && HasPassiveTriggered(Id))
		{
			continue;
		}

		// 在 NPC 父级局部空间记录玩家初始位置，防止星体公转被误判为玩家迈步。
		const FTransform ParentT = NPC->GetParentSpaceTransform();
		const FVector PawnLocalPos = ParentT.InverseTransformPosition(PawnWorldLoc);
		FPassiveMoveAnchor& Anchor = PassiveAnchors.FindOrAdd(Id);
		if (Anchor.Pawn.Get() != Pawn)
		{
			Anchor.Pawn = Pawn;
			Anchor.StartLocalPos = PawnLocalPos;
			Anchor.bHasMoved = false;
			Anchor.bPlayerInsideRange = false;
		}
		if (!Anchor.bHasMoved && FVector::Dist2D(PawnLocalPos, Anchor.StartLocalPos) >= NPC->GetPassiveMoveThreshold())
		{
			Anchor.bHasMoved = true;
		}

		const float Radius = NPC->GetPassiveTriggerRadius();
		const float DistSq = FVector::DistSquared(PawnWorldLoc, NPC->GetActorLocation());
		if (DistSq > FMath::Square(Radius + (Anchor.bPlayerInsideRange ? 80.f : 0.f)))
		{
			Anchor.bPlayerInsideRange = false;
			continue;
		}

		if (DistSq > FMath::Square(Radius))
		{
			continue;
		}

		// 可重复触发的 NPC 在玩家离开触发圈后再进来才允许再次自动触发。
		if (!NPC->IsPassiveTriggerOnce() && Anchor.bPlayerInsideRange)
		{
			continue;
		}

		if (NPC->DoesPassiveRequireMove() && !Anchor.bHasMoved)
		{
			continue;
		}

		if (NPC->DoesPassiveRequireLOS())
		{
			FCollisionQueryParams Params(SCENE_QUERY_STAT(ERNPCPassiveLOS), false, Pawn);
			Params.AddIgnoredActor(NPC);
			if (World->LineTraceTestByChannel(PawnEye, NPC->GetFocalWorldLocation(), ECC_Visibility, Params))
			{
				continue;
			}
		}

		Anchor.bPlayerInsideRange = true;
		if (StartDialogue(NPC, NPC->GetPassiveDialogueId(), GM, PC, true))
		{
			return;
		}
	}
}
