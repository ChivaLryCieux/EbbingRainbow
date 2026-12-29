#include "Arena/ArenaEffects.h"
#include "Audio/ERCombatAudio.h"
#include "Campaign/Host/ERLayerGameModeBase.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERAssetCatalog.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace ArenaFX
{
	UStaticMesh* LoadBasicShape(const TCHAR* ShapeName)
	{
		const FString Path = FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), ShapeName, ShapeName);
		return LoadObject<UStaticMesh>(nullptr, *Path);
	}

	UStaticMesh* LoadQueenMesh(const TCHAR* MeshName)
	{
		const FString Path = FString::Printf(TEXT("/Game/Arena/Queen/SM_Queen_%s.SM_Queen_%s"), MeshName, MeshName);
		return LoadObject<UStaticMesh>(nullptr, *Path);
	}

	UMaterialInstanceDynamic* MakeAdditiveMID(UObject* Outer)
	{
		UMaterialInterface* Base = nullptr;
		if (Outer)
		{
			if (UArenaEffectsPoolSubsystem* Pool = UArenaEffectsPoolSubsystem::Get(Outer))
			{
				Base = Pool->GetAdditiveBaseMaterial();
			}
			else if (UERAssetCatalog* Cat = UERAssetCatalog::Get(Outer))
			{
				Base = Cat->LoadAsset<UMaterialInterface>(TEXT("/Game/Arena/Materials/M_Arena_Additive.M_Arena_Additive"));
			}
		}
		if (!Base)
		{
			Base = LoadObject<UMaterialInterface>(nullptr,
				TEXT("/Game/Arena/Materials/M_Arena_Additive.M_Arena_Additive"));
		}
		return Base && Outer ? UMaterialInstanceDynamic::Create(Base, Outer) : nullptr;
	}

	void ApplyAdditive(UMaterialInstanceDynamic* MID, const FLinearColor& Color, float Intensity, float Opacity)
	{
		if (!MID)
		{
			return;
		}
		MID->SetVectorParameterValue(TEXT("Color"), Color);
		MID->SetScalarParameterValue(TEXT("Intensity"), Intensity);
		MID->SetScalarParameterValue(TEXT("Opacity"), Opacity);
	}
}

// ============================================================================
// AArenaMarkerRing
// ============================================================================

AArenaMarkerRing::AArenaMarkerRing()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetCanBeDamaged(false);

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);

	RingMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RingMesh"));
	RingMesh->SetupAttachment(Root);
	RingMesh->SetMobility(EComponentMobility::Movable);
	RingMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RingMesh->SetCanEverAffectNavigation(false);
	RingMesh->SetCastShadow(false);
}

void AArenaMarkerRing::EnsureVisualResources()
{
	if (RingMesh && !RingMesh->GetStaticMesh())
	{
		UStaticMesh* Mesh = nullptr;
		if (UArenaEffectsPoolSubsystem* Pool = UArenaEffectsPoolSubsystem::Get(this))
		{
			Mesh = Pool->GetMarkerRingMesh();
		}
		if (!Mesh)
		{
			Mesh = ArenaFX::LoadQueenMesh(TEXT("MarkerRing"));
		}
		if (Mesh)
		{
			RingMesh->SetStaticMesh(Mesh);
		}
	}
	if (!RingMID)
	{
		RingMID = ArenaFX::MakeAdditiveMID(this);
		if (RingMID && RingMesh)
		{
			const int32 Slots = RingMesh->GetNumMaterials();
			for (int32 Slot = 0; Slot < Slots; ++Slot)
			{
				RingMesh->SetMaterial(Slot, RingMID);
			}
		}
	}
}

void AArenaMarkerRing::InitMarker(float InRadius, const FLinearColor& InColor, float InDuration)
{
	EnsureVisualResources();
	Radius = FMath::Max(40.f, InRadius);
	Color = InColor;
	Duration = FMath::Max(0.2f, InDuration);
	Elapsed = 0.f;
	bMarkerActive = true;
	SetActorHiddenInGame(false);
	SetActorScale3D(FVector(Radius / 100.f));
	ArenaFX::ApplyAdditive(RingMID, Color, 3.4f, 0.85f);
	SetLifeSpan(0.f);
	SetActorTickEnabled(true);
}

void AArenaMarkerRing::DeactivateToPool()
{
	if (!bMarkerActive && IsHidden())
	{
		return;
	}
	bMarkerActive = false;
	SetActorHiddenInGame(true);
	SetActorTickEnabled(false);
	if (UArenaEffectsPoolSubsystem* Pool = UArenaEffectsPoolSubsystem::Get(this))
	{
		Pool->ReleaseMarkerRing(this);
	}
	else
	{
		Destroy();
	}
}

void AArenaMarkerRing::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bMarkerActive)
	{
		return;
	}
	Elapsed += DeltaSeconds;
	if (Elapsed >= Duration + 0.35f)
	{
		DeactivateToPool();
		return;
	}
	const float T = FMath::Clamp(Elapsed / Duration, 0.f, 1.f);
	const float Pulse = 0.5f + 0.5f * FMath::Sin(Elapsed * (7.f + 9.f * T));
	const float Urgency = FMath::Lerp(0.62f, 1.f, T);
	ArenaFX::ApplyAdditive(RingMID, Color, 2.6f + 4.8f * Pulse * Urgency, 0.56f + 0.36f * Pulse);
	if (RingMesh)
	{
		RingMesh->SetRelativeRotation(FRotator(0.f, Elapsed * 34.f, 0.f));
	}
	SetActorScale3D(FVector((Radius / 100.f) * (1.f + 0.018f * Pulse)));
}

// ============================================================================
// AArenaShockRing
// ============================================================================

AArenaShockRing::AArenaShockRing()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetCanBeDamaged(false);

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);

	RingMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RingMesh"));
	RingMesh->SetupAttachment(Root);
	RingMesh->SetMobility(EComponentMobility::Movable);
	RingMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RingMesh->SetCanEverAffectNavigation(false);
	RingMesh->SetCastShadow(false);
}

void AArenaShockRing::EnsureVisualResources()
{
	if (RingMesh && !RingMesh->GetStaticMesh())
	{
		UStaticMesh* Mesh = nullptr;
		if (UArenaEffectsPoolSubsystem* Pool = UArenaEffectsPoolSubsystem::Get(this))
		{
			Mesh = Pool->GetMarkerRingMesh();
		}
		if (!Mesh)
		{
			Mesh = ArenaFX::LoadQueenMesh(TEXT("MarkerRing"));
		}
		if (Mesh)
		{
			RingMesh->SetStaticMesh(Mesh);
		}
	}
	if (!RingMID)
	{
		RingMID = ArenaFX::MakeAdditiveMID(this);
		if (RingMID && RingMesh)
		{
			const int32 Slots = RingMesh->GetNumMaterials();
			for (int32 Slot = 0; Slot < Slots; ++Slot)
			{
				RingMesh->SetMaterial(Slot, RingMID);
			}
		}
	}
}

void AArenaShockRing::InitShock(float InStartRadius, float InEndRadius, float InDuration, const FLinearColor& InColor)
{
	EnsureVisualResources();
	StartRadius = FMath::Max(30.f, InStartRadius);
	EndRadius = FMath::Max(StartRadius + 30.f, InEndRadius);
	Duration = FMath::Max(0.15f, InDuration);
	Color = InColor;
	Elapsed = 0.f;
	bShockActive = true;
	SetActorHiddenInGame(false);
	SetActorScale3D(FVector(StartRadius / 100.f));
	ArenaFX::ApplyAdditive(RingMID, Color, 4.f, 0.9f);
	SetActorTickEnabled(true);
}

void AArenaShockRing::DeactivateToPool()
{
	if (!bShockActive)
	{
		return;
	}
	bShockActive = false;
	SetActorHiddenInGame(true);
	SetActorTickEnabled(false);
	if (UArenaEffectsPoolSubsystem* Pool = UArenaEffectsPoolSubsystem::Get(this))
	{
		Pool->ReleaseShockRing(this);
	}
	else
	{
		Destroy();
	}
}

void AArenaShockRing::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bShockActive)
	{
		return;
	}
	Elapsed += DeltaSeconds;
	const float T = FMath::Clamp(Elapsed / Duration, 0.f, 1.f);
	const float Eased = 1.f - FMath::Square(1.f - T);
	SetActorScale3D(FVector(FMath::Lerp(StartRadius, EndRadius, Eased) / 100.f));
	ArenaFX::ApplyAdditive(RingMID, Color, 5.4f * (1.f - T) + 0.8f, FMath::Square(1.f - T) * 0.95f);
	if (RingMesh)
	{
		RingMesh->SetRelativeRotation(FRotator(0.f, T * 22.f, 0.f));
	}
	if (T >= 1.f)
	{
		DeactivateToPool();
	}
}

// ============================================================================
// AArenaMissile
// ============================================================================

AArenaMissile::AArenaMissile()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetCanBeDamaged(false);

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);

	MissileMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MissileMesh"));
	MissileMesh->SetupAttachment(Root);
	MissileMesh->SetMobility(EComponentMobility::Movable);
	MissileMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MissileMesh->SetCanEverAffectNavigation(false);
	MissileMesh->SetCastShadow(false);
	MissileMesh->SetRelativeScale3D(FVector(1.25f));

	FlameLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FlameLight"));
	FlameLight->SetupAttachment(Root);
	FlameLight->SetMobility(EComponentMobility::Movable);
	FlameLight->SetCastShadows(false);
	FlameLight->SetUseInverseSquaredFalloff(false);
	FlameLight->SetLightFalloffExponent(2.f);
	FlameLight->SetLightColor(FLinearColor(1.f, 0.32f, 0.07f));
	FlameLight->SetIntensity(14.f);
	FlameLight->SetAttenuationRadius(620.f);
}

void AArenaMissile::EnsureVisualResources()
{
	if (MissileMesh && !MissileMesh->GetStaticMesh())
	{
		UStaticMesh* Mesh = nullptr;
		if (UArenaEffectsPoolSubsystem* Pool = UArenaEffectsPoolSubsystem::Get(this))
		{
			Mesh = Pool->GetMissileMesh();
		}
		if (!Mesh)
		{
			Mesh = ArenaFX::LoadQueenMesh(TEXT("Missile"));
		}
		if (Mesh)
		{
			MissileMesh->SetStaticMesh(Mesh);
		}
	}
}

void AArenaMissile::Launch(const FVector& InStart, const FVector& InGroundTarget, float InFlightTime, float InDamage, float InBlastRadius)
{
	EnsureVisualResources();
	StartLoc = InStart;
	TargetLoc = InGroundTarget;
	FlightTime = FMath::Max(0.8f, InFlightTime);
	Damage = FMath::Max(1.f, InDamage);
	BlastRadius = FMath::Max(80.f, InBlastRadius);
	Age = 0.f;
	bExploded = false;
	bDangerous = true;
	InitialVelocity = (TargetLoc - StartLoc) / FlightTime + FVector(0.f, 0.f, 0.5f * Gravity * FlightTime);

	SetActorHiddenInGame(false);
	SetActorLocationAndRotation(StartLoc, InitialVelocity.Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
	if (MissileMesh)
	{
		MissileMesh->SetVisibility(true);
	}
	if (FlameLight)
	{
		FlameLight->SetVisibility(true);
		FlameLight->SetIntensity(14.f);
	}

	if (Marker)
	{
		Marker->DeactivateToPool();
		Marker = nullptr;
	}
	if (UArenaEffectsPoolSubsystem* Pool = UArenaEffectsPoolSubsystem::Get(this))
	{
		if (AArenaMarkerRing* NewMarker = Pool->AcquireMarkerRing(TargetLoc))
		{
			NewMarker->InitMarker(BlastRadius, FLinearColor(1.f, 0.10f, 0.025f, 1.f), FlightTime);
			Marker = NewMarker;
		}
	}
	else if (UWorld* World = GetWorld())
	{
		if (AArenaMarkerRing* NewMarker = World->SpawnActor<AArenaMarkerRing>(TargetLoc, FRotator::ZeroRotator))
		{
			NewMarker->InitMarker(BlastRadius, FLinearColor(1.f, 0.10f, 0.025f, 1.f), FlightTime);
			Marker = NewMarker;
		}
	}
	SetLifeSpan(0.f);
	SetActorTickEnabled(true);
}

void AArenaMissile::DeactivateToPool()
{
	if (!bDangerous && bExploded && IsHidden())
	{
		return;
	}
	bDangerous = false;
	bExploded = true;
	if (Marker)
	{
		Marker->DeactivateToPool();
		Marker = nullptr;
	}
	if (FlameLight)
	{
		FlameLight->SetVisibility(false);
	}
	SetActorHiddenInGame(true);
	SetActorTickEnabled(false);
	if (UArenaEffectsPoolSubsystem* Pool = UArenaEffectsPoolSubsystem::Get(this))
	{
		Pool->ReleaseMissile(this);
	}
	else
	{
		Destroy();
	}
}

void AArenaMissile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bDangerous)
	{
		return;
	}
	Age += DeltaSeconds;
	if (Age >= FlightTime)
	{
		SetActorLocation(TargetLoc);
		Explode();
		return;
	}
	const FVector GravityVec(0.f, 0.f, -Gravity);
	const FVector Pos = StartLoc + InitialVelocity * Age + 0.5f * GravityVec * Age * Age;
	const FVector Vel = InitialVelocity + GravityVec * Age;
	SetActorLocationAndRotation(Pos, Vel.Rotation());
	if (FlameLight)
	{
		FlameLight->SetIntensity(11.f + 5.f * FMath::Sin(Age * 42.f));
	}
}

void AArenaMissile::Explode()
{
	if (bExploded)
	{
		return;
	}
	bExploded = true;
	bDangerous = false;
	UWorld* World = GetWorld();
	if (Marker)
	{
		Marker->DeactivateToPool();
		Marker = nullptr;
	}
	if (World)
	{
		UArenaEffectsPoolSubsystem* Pool = UArenaEffectsPoolSubsystem::Get(this);
		AArenaShockRing* Ring = Pool ? Pool->AcquireShockRing(TargetLoc) : World->SpawnActor<AArenaShockRing>(TargetLoc, FRotator::ZeroRotator);
		if (Ring)
		{
			Ring->InitShock(BlastRadius * 0.24f, BlastRadius * 1.28f, 0.46f, FLinearColor(1.f, 0.18f, 0.03f, 1.f));
		}
		AArenaShockRing* CoreRing = Pool ? Pool->AcquireShockRing(TargetLoc) : World->SpawnActor<AArenaShockRing>(TargetLoc, FRotator::ZeroRotator);
		if (CoreRing)
		{
			CoreRing->InitShock(BlastRadius * 0.10f, BlastRadius * 0.74f, 0.28f, FLinearColor(1.f, 0.72f, 0.34f, 1.f));
		}
		if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
		{
			Audio->PlaySFXAtLocation(ESanctumSFX::RingDetonate, TargetLoc, 1.0f, 0.72f);
		}

		APlayerController* PC = World->GetFirstPlayerController();
		APawn* Player = PC ? PC->GetPawn() : nullptr;
		const AERLayerGameModeBase* GM = World->GetAuthGameMode<AERLayerGameModeBase>();
		if (Player && (!GM || GM->IsCombatActive()))
		{
			const FVector P = Player->GetActorLocation();
			const float Dist = FVector::Dist2D(P, TargetLoc);
			const float Vertical = FMath::Abs((P.Z - 92.f) - TargetLoc.Z);
			if (Dist <= BlastRadius + 18.f && Vertical <= 250.f)
			{
				const float Falloff = FMath::Lerp(1.f, 0.58f, FMath::Clamp(Dist / BlastRadius, 0.f, 1.f));
				FHitResult Hit;
				Hit.Location = TargetLoc;
				Hit.ImpactPoint = TargetLoc;
				FVector Knock = (P - TargetLoc).GetSafeNormal2D();
				if (Knock.IsNearlyZero())
				{
					Knock = FVector::ForwardVector;
				}
				Hit.ImpactNormal = Knock;
				FPointDamageEvent Ev(FMath::Max(1.f, Damage * Falloff), Hit, Knock, nullptr);
				Player->TakeDamage(FMath::Max(1.f, Damage * Falloff), Ev, nullptr, this);
			}
		}
	}
	DeactivateToPool();
}

// ============================================================================
// UArenaEffectsPoolSubsystem
// ============================================================================

UArenaEffectsPoolSubsystem* UArenaEffectsPoolSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UArenaEffectsPoolSubsystem>() : nullptr;
}

bool UArenaEffectsPoolSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld();
}

void UArenaEffectsPoolSubsystem::Deinitialize()
{
	TSet<AActor*> Destroyed;
	for (const TObjectPtr<AArenaMarkerRing>& Ptr : AllMarkers)
	{
		if (IsValid(Ptr))
		{
			Destroyed.Add(Ptr.Get());
			Ptr->Destroy();
		}
	}
	for (const TObjectPtr<AArenaShockRing>& Ptr : AllShocks)
	{
		if (IsValid(Ptr))
		{
			Destroyed.Add(Ptr.Get());
			Ptr->Destroy();
		}
	}
	for (const TObjectPtr<AArenaMissile>& Ptr : AllMissiles)
	{
		if (IsValid(Ptr))
		{
			Destroyed.Add(Ptr.Get());
			Ptr->Destroy();
		}
	}
	for (const TWeakObjectPtr<AArenaMissile>& Ptr : ActiveMissiles)
	{
		if (AArenaMissile* Missile = Ptr.Get(); IsValid(Missile) && !Destroyed.Contains(Missile))
		{
			Missile->Destroy();
		}
	}
	AllMarkers.Reset();
	FreeMarkers.Reset();
	AllShocks.Reset();
	FreeShocks.Reset();
	AllMissiles.Reset();
	FreeMissiles.Reset();
	ActiveMissiles.Reset();
	CachedMarkerRingMesh = nullptr;
	CachedMissileMesh = nullptr;
	CachedAdditiveBaseMat = nullptr;
	Super::Deinitialize();
}

UStaticMesh* UArenaEffectsPoolSubsystem::GetMarkerRingMesh()
{
	if (!CachedMarkerRingMesh)
	{
		constexpr TCHAR Path[] = TEXT("/Game/Arena/Queen/SM_Queen_MarkerRing.SM_Queen_MarkerRing");
		if (UERAssetCatalog* Cat = UERAssetCatalog::Get(this))
		{
			CachedMarkerRingMesh = Cat->LoadAsset<UStaticMesh>(Path);
		}
		if (!CachedMarkerRingMesh)
		{
			CachedMarkerRingMesh = LoadObject<UStaticMesh>(nullptr, Path);
		}
	}
	return CachedMarkerRingMesh;
}

UStaticMesh* UArenaEffectsPoolSubsystem::GetMissileMesh()
{
	if (!CachedMissileMesh)
	{
		constexpr TCHAR Path[] = TEXT("/Game/Arena/Queen/SM_Queen_Missile.SM_Queen_Missile");
		if (UERAssetCatalog* Cat = UERAssetCatalog::Get(this))
		{
			CachedMissileMesh = Cat->LoadAsset<UStaticMesh>(Path);
		}
		if (!CachedMissileMesh)
		{
			CachedMissileMesh = LoadObject<UStaticMesh>(nullptr, Path);
		}
	}
	return CachedMissileMesh;
}

UMaterialInterface* UArenaEffectsPoolSubsystem::GetAdditiveBaseMaterial()
{
	if (!CachedAdditiveBaseMat)
	{
		constexpr TCHAR Path[] = TEXT("/Game/Arena/Materials/M_Arena_Additive.M_Arena_Additive");
		if (UERAssetCatalog* Cat = UERAssetCatalog::Get(this))
		{
			CachedAdditiveBaseMat = Cat->LoadAsset<UMaterialInterface>(Path);
		}
		if (!CachedAdditiveBaseMat)
		{
			CachedAdditiveBaseMat = LoadObject<UMaterialInterface>(nullptr, Path);
		}
	}
	return CachedAdditiveBaseMat;
}

AArenaMarkerRing* UArenaEffectsPoolSubsystem::AcquireMarkerRing(const FVector& Location)
{
	while (!FreeMarkers.IsEmpty())
	{
		AArenaMarkerRing* Recycled = FreeMarkers.Pop(EAllowShrinking::No).Get();
		if (IsValid(Recycled))
		{
			Recycled->SetActorLocationAndRotation(Location, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
			return Recycled;
		}
	}
	UWorld* World = GetWorld();
	if (!World) return nullptr;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AArenaMarkerRing* Spawned = World->SpawnActor<AArenaMarkerRing>(Location, FRotator::ZeroRotator, Params);
	if (Spawned)
	{
		if (AllMarkers.Num() >= MaxPooledMarkers)
		{
			AllMarkers.RemoveAllSwap([](const TObjectPtr<AArenaMarkerRing>& Ptr) { return !IsValid(Ptr); });
		}
		if (AllMarkers.Num() < MaxPooledMarkers)
		{
			AllMarkers.Add(Spawned);
		}
	}
	return Spawned;
}

void UArenaEffectsPoolSubsystem::ReleaseMarkerRing(AArenaMarkerRing* Ring)
{
	if (!IsValid(Ring)) return;
	if (AllMarkers.Contains(Ring))
	{
		FreeMarkers.AddUnique(Ring);
	}
	else
	{
		Ring->Destroy();
	}
}

AArenaShockRing* UArenaEffectsPoolSubsystem::AcquireShockRing(const FVector& Location)
{
	while (!FreeShocks.IsEmpty())
	{
		AArenaShockRing* Recycled = FreeShocks.Pop(EAllowShrinking::No).Get();
		if (IsValid(Recycled))
		{
			Recycled->SetActorLocationAndRotation(Location, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
			return Recycled;
		}
	}
	UWorld* World = GetWorld();
	if (!World) return nullptr;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AArenaShockRing* Spawned = World->SpawnActor<AArenaShockRing>(Location, FRotator::ZeroRotator, Params);
	if (Spawned)
	{
		if (AllShocks.Num() >= MaxPooledShocks)
		{
			AllShocks.RemoveAllSwap([](const TObjectPtr<AArenaShockRing>& Ptr) { return !IsValid(Ptr); });
		}
		if (AllShocks.Num() < MaxPooledShocks)
		{
			AllShocks.Add(Spawned);
		}
	}
	return Spawned;
}

void UArenaEffectsPoolSubsystem::ReleaseShockRing(AArenaShockRing* Ring)
{
	if (!IsValid(Ring)) return;
	if (AllShocks.Contains(Ring))
	{
		FreeShocks.AddUnique(Ring);
	}
	else
	{
		Ring->Destroy();
	}
}

AArenaMissile* UArenaEffectsPoolSubsystem::AcquireMissile(const FVector& Location)
{
	while (!FreeMissiles.IsEmpty())
	{
		AArenaMissile* Recycled = FreeMissiles.Pop(EAllowShrinking::No).Get();
		if (IsValid(Recycled))
		{
			Recycled->SetActorLocationAndRotation(Location, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
			ActiveMissiles.AddUnique(Recycled);
			return Recycled;
		}
	}
	UWorld* World = GetWorld();
	if (!World) return nullptr;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AArenaMissile* Spawned = World->SpawnActor<AArenaMissile>(Location, FRotator::ZeroRotator, Params);
	if (Spawned)
	{
		if (AllMissiles.Num() >= MaxPooledMissiles)
		{
			AllMissiles.RemoveAllSwap([](const TObjectPtr<AArenaMissile>& Ptr) { return !IsValid(Ptr); });
		}
		if (AllMissiles.Num() < MaxPooledMissiles)
		{
			AllMissiles.Add(Spawned);
		}
		ActiveMissiles.AddUnique(Spawned);
	}
	return Spawned;
}

void UArenaEffectsPoolSubsystem::ReleaseMissile(AArenaMissile* Missile)
{
	if (!IsValid(Missile)) return;
	ActiveMissiles.RemoveAllSwap([Missile](const TWeakObjectPtr<AArenaMissile>& Ptr)
	{
		return !Ptr.IsValid() || Ptr.Get() == Missile;
	});
	if (AllMissiles.Contains(Missile))
	{
		FreeMissiles.AddUnique(Missile);
	}
	else
	{
		Missile->Destroy();
	}
}

int32 UArenaEffectsPoolSubsystem::GetActiveMissileCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AArenaMissile>& Ptr : ActiveMissiles)
	{
		if (const AArenaMissile* M = Ptr.Get(); IsValid(M) && M->IsDangerous())
		{
			++Count;
		}
	}
	return Count;
}
