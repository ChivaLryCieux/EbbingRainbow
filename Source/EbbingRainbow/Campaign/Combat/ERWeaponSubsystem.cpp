#include "Campaign/Combat/ERWeaponSubsystem.h"
#include "Audio/ERCombatAudio.h"
#include "Campaign/Host/ERLayerGameModeBase.h"
#include "Campaign/Catalogs/ERWeaponCatalog.h"
#include "Campaign/Combat/ERWeaponStation.h"
#include "Campaign/World/ERWorldRegistrySubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

UERWeaponSubsystem* UERWeaponSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World)
	{
		return nullptr;
	}
	return World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UERWeaponSubsystem>() : nullptr;
}

FName UERWeaponSubsystem::GetDefaultWeaponId()
{
	return FName(TEXT("Fifth_Vesper"));
}

void UERWeaponSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	ResetForNewCampaign();
}

void UERWeaponSubsystem::ResetForNewCampaign()
{
	const ER::Campaign::FERWeaponCatalog& Catalog = ER::Campaign::FERWeaponCatalog::Get();
	UnlockedWeaponIds.Reset();
	for (int32 I = 0; I < Catalog.GetWeaponIds().Num(); ++I)
	{
		if (Catalog.GetWeapons()[I].bDefaultUnlocked)
		{
			UnlockedWeaponIds.Add(Catalog.GetWeaponIds()[I]);
		}
	}
	const FName PrevEquipped = EquippedWeaponId;
	EquippedWeaponId = NAME_None;
	const FName DefaultId = GetDefaultWeaponId();
	if (Catalog.FindWeapon(DefaultId) && UnlockedWeaponIds.Contains(DefaultId))
	{
		EquippedWeaponId = DefaultId;
	}
	else
	{
		TArray<FName> Unlocked;
		GetUnlockedWeaponIds(Unlocked);
		if (!Unlocked.IsEmpty())
		{
			EquippedWeaponId = Unlocked[0];
		}
		else if (!Catalog.GetWeaponIds().IsEmpty())
		{
			EquippedWeaponId = Catalog.GetWeaponIds()[0];
		}
	}
	ResetStationState();
	if (PrevEquipped != EquippedWeaponId)
	{
		OnEquippedWeaponChanged.Broadcast(EquippedWeaponId);
	}
}

bool UERWeaponSubsystem::IsWeaponKnown(FName WeaponId) const
{
	return ER::Campaign::FERWeaponCatalog::Get().FindWeapon(WeaponId) != nullptr;
}

bool UERWeaponSubsystem::IsUnlocked(FName WeaponId) const
{
	return UnlockedWeaponIds.Contains(WeaponId);
}

void UERWeaponSubsystem::SetWeaponUnlocked(FName WeaponId, bool bUnlocked)
{
	if (!IsWeaponKnown(WeaponId))
	{
		return;
	}
	if (bUnlocked)
	{
		UnlockedWeaponIds.Add(WeaponId);
	}
	else
	{
		UnlockedWeaponIds.Remove(WeaponId);
		if (EquippedWeaponId == WeaponId)
		{
			// 当前装备被锁定：回落到目录中第一把已解锁武器
			const TArray<FName> Unlocked = GetUnlockedWeaponIds();
			EquippedWeaponId = Unlocked.IsEmpty() ? NAME_None : Unlocked[0];
			OnEquippedWeaponChanged.Broadcast(EquippedWeaponId);
		}
	}
}

bool UERWeaponSubsystem::EquipWeapon(FName WeaponId)
{
	if (!IsUnlocked(WeaponId))
	{
		return false;
	}
	if (EquippedWeaponId == WeaponId)
	{
		return true;
	}
	EquippedWeaponId = WeaponId;
	OnEquippedWeaponChanged.Broadcast(WeaponId);
	return true;
}

const FERWeaponRow* UERWeaponSubsystem::GetEquippedWeaponRow() const
{
	return ER::Campaign::FERWeaponCatalog::Get().FindWeapon(EquippedWeaponId);
}

TArray<FName> UERWeaponSubsystem::GetUnlockedWeaponIds() const
{
	TArray<FName> Result;
	GetUnlockedWeaponIds(Result);
	return Result;
}

void UERWeaponSubsystem::GetUnlockedWeaponIds(TArray<FName>& OutIds) const
{
	OutIds.Reset();
	const ER::Campaign::FERWeaponCatalog& Catalog = ER::Campaign::FERWeaponCatalog::Get();
	for (const FName& WeaponId : Catalog.GetWeaponIds())
	{
		if (UnlockedWeaponIds.Contains(WeaponId))
		{
			OutIds.Add(WeaponId);
		}
	}
}

int32 UERWeaponSubsystem::GetUnlockedWeaponCount() const
{
	int32 Count = 0;
	const ER::Campaign::FERWeaponCatalog& Catalog = ER::Campaign::FERWeaponCatalog::Get();
	for (const FName& WeaponId : Catalog.GetWeaponIds())
	{
		if (UnlockedWeaponIds.Contains(WeaponId))
		{
			++Count;
		}
	}
	return Count;
}

FERWeaponCardRect UERWeaponSubsystem::GetWeaponCardRect(int32 SlotIndex, int32 TotalCount, float ViewW, float ViewH)
{
	FERWeaponCardRect Rect;
	if (ViewW <= 0.f || ViewH <= 0.f || TotalCount <= 0 || SlotIndex < 0)
	{
		return Rect;
	}
	const float S = FMath::Min(ViewW / 1520.f, ViewH / 870.f);
	const int32 Cols = FMath::Min(4, TotalCount);
	const int32 Rows = (TotalCount + Cols - 1) / Cols;
	const float CardW = 284.f * S;
	const float CardH = 168.f * S;
	const float StepX = 308.f * S;
	const float StepY = 192.f * S;
	const float BlockH = CardH + float(Rows - 1) * StepY;
	const float X = ViewW * 0.5f;
	const float BlockTop = ViewH * 0.5f - BlockH * 0.5f - 36.f * S;

	const int32 Row = SlotIndex / Cols;
	const int32 Col = SlotIndex % Cols;
	const int32 RowCount = FMath::Min(Cols, TotalCount - Row * Cols);
	Rect.CenterX = X + (float(Col) - float(RowCount - 1) * 0.5f) * StepX;
	Rect.Width = CardW;
	Rect.Height = CardH;
	Rect.Left = Rect.CenterX - CardW * 0.5f;
	Rect.Top = BlockTop + float(Row) * StepY;
	Rect.CenterY = Rect.Top + CardH * 0.5f;
	return Rect;
}

int32 UERWeaponSubsystem::HitTestWeaponCard(float MouseX, float MouseY, float ViewW, float ViewH, int32 TotalCount)
{
	if (ViewW <= 0.f || ViewH <= 0.f || TotalCount <= 0)
	{
		return INDEX_NONE;
	}
	for (int32 Slot = 0; Slot < TotalCount; ++Slot)
	{
		if (GetWeaponCardRect(Slot, TotalCount, ViewW, ViewH).Contains(MouseX, MouseY))
		{
			return Slot;
		}
	}
	return INDEX_NONE;
}

AERWeaponStation* UERWeaponSubsystem::FindNearestWeaponStation(const AERLayerGameModeBase& GM, const APawn* Pawn) const
{
	if (!Pawn || bStationOpen || GM.IsLayerWon() || GM.IsPlayerDead())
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
	AERWeaponStation* BestStation = nullptr;

	const UERWorldRegistrySubsystem* Registry = UERWorldRegistrySubsystem::Get(World);
	if (!Registry)
	{
		return nullptr;
	}
	for (const TWeakObjectPtr<AERWeaponStation>& StationPtr : Registry->GetWeaponStations())
	{
		AERWeaponStation* Station = StationPtr.Get();
		if (!IsValid(Station) || Station->IsHidden())
		{
			continue;
		}
		const FVector Target = Station->GetActorLocation();
		const double DistSq = FVector::DistSquared(PawnLoc, Target);
		if (DistSq > FMath::Square(Station->GetInteractRadius()) || DistSq > BestDistSq)
		{
			continue;
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ERWeaponStation), false, Pawn);
		Params.AddIgnoredActor(Station);
		if (!World->LineTraceTestByChannel(Eye, Target, ECC_Visibility, Params))
		{
			BestDistSq = DistSq;
			BestStation = Station;
		}
	}
	return BestStation;
}

bool UERWeaponSubsystem::TryOpenWeaponStation(AERLayerGameModeBase& GM, APlayerController* PC)
{
	AERWeaponStation* Station = FindNearestWeaponStation(GM, PC ? PC->GetPawn() : nullptr);
	if (!Station)
	{
		return false;
	}
	bStationOpen = true;
	HoveredWeaponSlot = INDEX_NONE;
	GM.PauseMovement(true, TEXT("WeaponStation"));
	GM.SetWeaponStationInput(PC, true);
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::RelicPickup, 0.88f);
	}
	return true;
}

void UERWeaponSubsystem::CloseWeaponStation(AERLayerGameModeBase& GM, APlayerController* PC)
{
	if (!bStationOpen)
	{
		return;
	}
	bStationOpen = false;
	HoveredWeaponSlot = INDEX_NONE;
	GM.SetWeaponStationInput(PC, false);
	GM.PauseMovement(false, TEXT("WeaponStation"));
}

bool UERWeaponSubsystem::ApplyWeaponSelection(AERLayerGameModeBase& GM, APlayerController* PC, int32 SlotIndex)
{
	const TArray<FName> Unlocked = GetUnlockedWeaponIds();
	if (!Unlocked.IsValidIndex(SlotIndex))
	{
		return false;
	}
	if (!EquipWeapon(Unlocked[SlotIndex]))
	{
		return false;
	}
	CloseWeaponStation(GM, PC);
	return true;
}

void UERWeaponSubsystem::ResetStationState()
{
	bStationOpen = false;
	HoveredWeaponSlot = INDEX_NONE;
}
