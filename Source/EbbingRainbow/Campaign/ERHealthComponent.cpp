#include "Campaign/ERHealthComponent.h"
#include "Campaign/ERLayerGameModeBase.h"
#include "Campaign/ERRunSubsystem.h"
#include "Engine/World.h"
#include "Sanctum/SanctumAudio.h"

UERHealthComponent::UERHealthComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

int32 UERHealthComponent::ApplyDamage(int32 Amount, AActor* DamageCauser)
{
	if (Amount <= 0)
	{
		return 0;
	}

	UWorld* World = GetWorld();
	AERLayerGameModeBase* GM = World ? World->GetAuthGameMode<AERLayerGameModeBase>() : nullptr;
	if (GM && !GM->IsCombatActive())
	{
		return 0;
	}

	int32 Delta = 0;
	if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		Delta = RunSub->ApplyDamage(Amount);
	}
	else
	{
		const int32 Prev = FallbackHealth;
		FallbackHealth = FMath::Max(0, FallbackHealth - Amount);
		Delta = Prev - FallbackHealth;
	}

	if (Delta > 0)
	{
		if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
		{
			Audio->PlaySFX2D(ESanctumSFX::PlayerHurt, 0.85f);
		}
		if (GM)
		{
			GM->NotifyPlayerHurt();
			if (IsDead())
			{
				GM->PauseMovement(true);
			}
		}
	}
	return Delta;
}

void UERHealthComponent::Heal(int32 Amount)
{
	if (Amount <= 0)
	{
		return;
	}
	if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		RunSub->Heal(Amount);
	}
	else if (FallbackHealth > 0)
	{
		FallbackHealth = FMath::Min(FallbackMaxHealth, FallbackHealth + Amount);
	}
}

void UERHealthComponent::HealToFull()
{
	if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		RunSub->HealToFull();
	}
	else if (FallbackHealth > 0)
	{
		FallbackHealth = FallbackMaxHealth;
	}
}

int32 UERHealthComponent::GetHealth() const
{
	if (const UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		return RunSub->GetHealth();
	}
	return FallbackHealth;
}

int32 UERHealthComponent::GetMaxHealth() const
{
	if (const UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		return RunSub->GetMaxHealth();
	}
	return FallbackMaxHealth;
}

float UERHealthComponent::GetHealthRatio() const
{
	const int32 MaxHP = FMath::Max(1, GetMaxHealth());
	return FMath::Clamp(float(GetHealth()) / float(MaxHP), 0.f, 1.f);
}
