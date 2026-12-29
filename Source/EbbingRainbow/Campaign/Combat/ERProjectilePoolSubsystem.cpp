#include "Campaign/Combat/ERProjectilePoolSubsystem.h"
#include "Campaign/Combat/ERProjectile.h"
#include "Core/ERAssetCatalog.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

UERProjectilePoolSubsystem* UERProjectilePoolSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UERProjectilePoolSubsystem>() : nullptr;
}

bool UERProjectilePoolSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld();
}

void UERProjectilePoolSubsystem::Deinitialize()
{
	DestroyAllProjectiles();
	SharedGlowMaterials.Reset();
	CachedDronePulseMaterial = nullptr;
	Super::Deinitialize();
}

ASanctumProjectile* UERProjectilePoolSubsystem::AcquireProjectile(
	const FVector& Location, const FRotator& Rotation, AActor* FallbackOwner)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	while (!FreeProjectiles.IsEmpty())
	{
		ASanctumProjectile* Recycled = FreeProjectiles.Pop(EAllowShrinking::No).Get();
		if (Recycled)
		{
			Recycled->SetOwner(FallbackOwner);
			Recycled->SetActorLocationAndRotation(Location, Rotation, false, nullptr, ETeleportType::TeleportPhysics);
			ActiveSet.Add(Recycled);
			return Recycled;
		}
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParams.Owner = FallbackOwner;
	ASanctumProjectile* Spawned = World->SpawnActor<ASanctumProjectile>(Location, Rotation, SpawnParams);
	if (Spawned)
	{
		if (PooledSet.Num() < MaxPooledProjectiles)
		{
			PooledSet.Add(Spawned);
		}
		ActiveSet.Add(Spawned);
	}
	return Spawned;
}

void UERProjectilePoolSubsystem::ReleaseProjectile(ASanctumProjectile* Projectile)
{
	if (!IsValid(Projectile))
	{
		return;
	}
	if (PooledSet.Contains(Projectile))
	{
		if (ActiveSet.Remove(Projectile))
		{
			Projectile->SetOwner(nullptr);
			FreeProjectiles.Add(Projectile);
		}
	}
	else
	{
		// Overflow and directly spawned fallback shots are never retained.
		Projectile->Destroy();
	}
}

void UERProjectilePoolSubsystem::ForgetProjectile(ASanctumProjectile* Projectile)
{
	const bool bWasActive = ActiveSet.Remove(Projectile) != 0;
	if (PooledSet.Remove(Projectile) && !bWasActive)
	{
		// An unloaded actor can still resolve through a weak pointer until GC.
		FreeProjectiles.RemoveSingleSwap(Projectile, EAllowShrinking::No);
	}
}

void UERProjectilePoolSubsystem::DeactivateInFrame(const AActor* Frame)
{
	// Snapshot active projectiles (including overflow shots) so Deactivate() can mutate ActiveSet safely.
	TArray<TWeakObjectPtr<ASanctumProjectile>> Snapshot = ActiveSet.Array();
	for (const TWeakObjectPtr<ASanctumProjectile>& Ptr : Snapshot)
	{
		ASanctumProjectile* Proj = Ptr.Get();
		if (IsValid(Proj) && Proj->IsPoolActive() && Proj->GetAttachParentActor() == Frame)
		{
			Proj->Deactivate();
		}
		else if (!IsValid(Proj))
		{
			ActiveSet.Remove(Ptr);
		}
	}
}

void UERProjectilePoolSubsystem::DestroyAllProjectiles()
{
	// The level-wide teardown also covers fallback shots spawned without AcquireProjectile.
	FreeProjectiles.Reset();
	PooledSet.Reset();
	ActiveSet.Reset();

	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ASanctumProjectile> It(World); It; ++It)
		{
			It->Destroy();
		}
	}
}

UMaterialInterface* UERProjectilePoolSubsystem::GetDronePulseMaterial()
{
	if (CachedDronePulseMaterial)
	{
		return CachedDronePulseMaterial;
	}
	constexpr TCHAR PulseMatPath[] = TEXT("/Game/Sanctum/Art/M_DronePulse.M_DronePulse");
	CachedDronePulseMaterial = UERAssetCatalog::Load<UMaterialInterface>(this, PulseMatPath);
	return CachedDronePulseMaterial;
}

UMaterialInstanceDynamic* UERProjectilePoolSubsystem::GetSharedGlowMaterial(
	const FLinearColor& Color, float EmissiveStrength)
{
	const uint32 Key =
		(uint32(FMath::Clamp(FMath::RoundToInt(Color.R * 255.f), 0, 255))) |
		(uint32(FMath::Clamp(FMath::RoundToInt(Color.G * 255.f), 0, 255)) << 8) |
		(uint32(FMath::Clamp(FMath::RoundToInt(Color.B * 255.f), 0, 255)) << 16) |
		(uint32(FMath::Clamp(FMath::RoundToInt(EmissiveStrength * 10.f), 0, 255)) << 24);

	if (TObjectPtr<UMaterialInstanceDynamic>* Found = SharedGlowMaterials.Find(Key))
	{
		if (UMaterialInstanceDynamic* Existing = Found->Get())
		{
			return Existing;
		}
	}

	constexpr TCHAR GlowMatPath[] = TEXT("/Game/Voxel/Materials/M_Voxel_Glow.M_Voxel_Glow");
	UMaterialInterface* GlowBase = UERAssetCatalog::Load<UMaterialInterface>(this, GlowMatPath);
	if (!GlowBase)
	{
		return nullptr;
	}

	UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(GlowBase, this);
	if (MID)
	{
		MID->SetVectorParameterValue(TEXT("ColorA"), Color);
		MID->SetVectorParameterValue(TEXT("ColorB"), Color);
		MID->SetScalarParameterValue(TEXT("EmissiveStrength"), EmissiveStrength);
		MID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
		SharedGlowMaterials.Add(Key, MID);
	}
	return MID;
}
