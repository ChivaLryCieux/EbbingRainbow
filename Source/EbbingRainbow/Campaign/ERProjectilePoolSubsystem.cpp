#include "Campaign/ERProjectilePoolSubsystem.h"
#include "Core/ERAssetCatalog.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Sanctum/SanctumEnemy.h"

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
		ASanctumProjectile* Recycled = FreeProjectiles.Pop().Get();
		if (IsValid(Recycled))
		{
			Recycled->SetActorLocationAndRotation(Location, Rotation, false, nullptr, ETeleportType::TeleportPhysics);
			return Recycled;
		}
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParams.Owner = FallbackOwner;
	ASanctumProjectile* Spawned = World->SpawnActor<ASanctumProjectile>(Location, Rotation, SpawnParams);
	if (Spawned && AllProjectiles.Num() < MaxPooledProjectiles)
	{
		AllProjectiles.Add(Spawned);
	}
	return Spawned;
}

void UERProjectilePoolSubsystem::ReleaseProjectile(ASanctumProjectile* Projectile)
{
	if (!IsValid(Projectile))
	{
		return;
	}
	if (AllProjectiles.Contains(Projectile))
	{
		if (!FreeProjectiles.Contains(Projectile))
		{
			FreeProjectiles.Add(Projectile);
		}
	}
	else
	{
		Projectile->Destroy();
	}
}

void UERProjectilePoolSubsystem::DeactivateAllProjectiles()
{
	for (int32 I = AllProjectiles.Num() - 1; I >= 0; --I)
	{
		if (ASanctumProjectile* Proj = AllProjectiles[I].Get())
		{
			if (Proj->IsPoolActive())
			{
				Proj->Deactivate();
			}
		}
		else
		{
			AllProjectiles.RemoveAtSwap(I);
		}
	}
	FreeProjectiles.RemoveAll([](const TObjectPtr<ASanctumProjectile>& Ptr) { return !IsValid(Ptr.Get()); });
}

void UERProjectilePoolSubsystem::DestroyAllProjectiles()
{
	for (const TObjectPtr<ASanctumProjectile>& ProjPtr : AllProjectiles)
	{
		if (ASanctumProjectile* Proj = ProjPtr.Get())
		{
			Proj->Destroy();
		}
	}
	AllProjectiles.Reset();
	FreeProjectiles.Reset();

	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ASanctumProjectile> It(World); It; ++It)
		{
			It->Destroy();
		}
	}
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
	UMaterialInterface* GlowBase = nullptr;
	if (UERAssetCatalog* Cat = UERAssetCatalog::Get(this))
	{
		GlowBase = Cat->LoadAsset<UMaterialInterface>(GlowMatPath);
	}
	if (!GlowBase)
	{
		GlowBase = LoadObject<UMaterialInterface>(nullptr, GlowMatPath);
	}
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
