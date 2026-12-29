#include "Campaign/World/ERWorldRegistrySubsystem.h"
#include "Campaign/World/ERItemPickup.h"
#include "Campaign/World/ERNPCActor.h"
#include "Campaign/Combat/ERWeaponStation.h"
#include "Core/ERAssetCatalog.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	constexpr TCHAR GRegistryPickupGlowMatPath[] = TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow");

	template <typename TActor>
	void RegisterUniqueActor(TArray<TWeakObjectPtr<TActor>>& List, TActor* Actor)
	{
		if (!IsValid(Actor))
		{
			return;
		}
		for (int32 I = List.Num() - 1; I >= 0; --I)
		{
			if (!List[I].IsValid())
			{
				List.RemoveAtSwap(I, EAllowShrinking::No);
			}
			else if (List[I].Get() == Actor)
			{
				return;
			}
		}
		List.Add(Actor);
	}

	template <typename TActor>
	void UnregisterActor(TArray<TWeakObjectPtr<TActor>>& List, TActor* Actor)
	{
		for (int32 I = List.Num() - 1; I >= 0; --I)
		{
			if (!List[I].IsValid() || List[I].Get() == Actor)
			{
				List.RemoveAtSwap(I, EAllowShrinking::No);
			}
		}
	}
}

UERWorldRegistrySubsystem* UERWorldRegistrySubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UERWorldRegistrySubsystem>() : nullptr;
}

bool UERWorldRegistrySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld();
}

void UERWorldRegistrySubsystem::Deinitialize()
{
	Pickups.Reset();
	NPCs.Reset();
	WeaponStations.Reset();
	SharedPickupMIDs.Reset();
	Super::Deinitialize();
}

void UERWorldRegistrySubsystem::RegisterPickup(AERItemPickup* Pickup)
{
	RegisterUniqueActor(Pickups, Pickup);
}

void UERWorldRegistrySubsystem::UnregisterPickup(AERItemPickup* Pickup)
{
	UnregisterActor(Pickups, Pickup);
}

void UERWorldRegistrySubsystem::RegisterNPC(AERNPCActor* NPC)
{
	RegisterUniqueActor(NPCs, NPC);
}

void UERWorldRegistrySubsystem::UnregisterNPC(AERNPCActor* NPC)
{
	UnregisterActor(NPCs, NPC);
}

void UERWorldRegistrySubsystem::RegisterWeaponStation(AERWeaponStation* Station)
{
	RegisterUniqueActor(WeaponStations, Station);
}

void UERWorldRegistrySubsystem::UnregisterWeaponStation(AERWeaponStation* Station)
{
	UnregisterActor(WeaponStations, Station);
}

UMaterialInstanceDynamic* UERWorldRegistrySubsystem::GetOrCreatePickupMaterial(FName ItemId, const FLinearColor& Tint)
{
	if (TObjectPtr<UMaterialInstanceDynamic>* Found = SharedPickupMIDs.Find(ItemId))
	{
		if (UMaterialInstanceDynamic* Existing = Found->Get())
		{
			return Existing;
		}
	}

	UMaterialInterface* GlowBase = nullptr;
	if (UERAssetCatalog* Cat = UERAssetCatalog::Get(this))
	{
		GlowBase = Cat->LoadAsset<UMaterialInterface>(GRegistryPickupGlowMatPath);
	}
	if (!GlowBase)
	{
		GlowBase = LoadObject<UMaterialInterface>(nullptr, GRegistryPickupGlowMatPath);
	}
	if (!GlowBase)
	{
		return nullptr;
	}

	UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(GlowBase, this);
	if (MID)
	{
		const FLinearColor DarkBase(Tint.R * 0.08f, Tint.G * 0.08f, Tint.B * 0.08f, 1.f);
		MID->SetVectorParameterValue(TEXT("ColorA"), DarkBase);
		MID->SetVectorParameterValue(TEXT("ColorB"), Tint);
		MID->SetVectorParameterValue(TEXT("GradientDir"), FLinearColor(0.45f, 0.35f, 0.85f, 0.f));
		MID->SetScalarParameterValue(TEXT("GradientScale"), 120.f);
		MID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.22f);
		MID->SetScalarParameterValue(TEXT("EmissiveStrength"), 1.65f);
		SharedPickupMIDs.Add(ItemId, MID);
	}
	return MID;
}
