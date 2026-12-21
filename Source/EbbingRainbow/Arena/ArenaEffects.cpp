#include "Arena/ArenaEffects.h"
#include "Audio/ERCombatAudio.h"
#include "Campaign/ERLayerGameModeBase.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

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
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Game/Arena/Materials/M_Arena_Additive.M_Arena_Additive"));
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
	if (UStaticMesh* Mesh = ArenaFX::LoadQueenMesh(TEXT("MarkerRing")))
	{
		RingMesh->SetStaticMesh(Mesh);
	}
}

void AArenaMarkerRing::InitMarker(float InRadius, const FLinearColor& InColor, float InDuration)
{
	Radius = FMath::Max(40.f, InRadius);
	Color = InColor;
	Duration = FMath::Max(0.2f, InDuration);
	Elapsed = 0.f;
	bMarkerActive = true;
	SetActorScale3D(FVector(Radius / 100.f));
	RingMID = ArenaFX::MakeAdditiveMID(this);
	if (RingMID && RingMesh)
	{
		const int32 Slots = RingMesh->GetNumMaterials();
		for (int32 Slot = 0; Slot < Slots; ++Slot)
		{
			RingMesh->SetMaterial(Slot, RingMID);
		}
	}
	ArenaFX::ApplyAdditive(RingMID, Color, 3.4f, 0.85f);
	SetLifeSpan(Duration + 0.35f);
	SetActorTickEnabled(true);
}

void AArenaMarkerRing::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bMarkerActive)
	{
		return;
	}
	Elapsed += DeltaSeconds;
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
	if (UStaticMesh* Mesh = ArenaFX::LoadQueenMesh(TEXT("MarkerRing")))
	{
		RingMesh->SetStaticMesh(Mesh);
	}
}

void AArenaShockRing::InitShock(float InStartRadius, float InEndRadius, float InDuration, const FLinearColor& InColor)
{
	StartRadius = FMath::Max(30.f, InStartRadius);
	EndRadius = FMath::Max(StartRadius + 30.f, InEndRadius);
	Duration = FMath::Max(0.15f, InDuration);
	Color = InColor;
	Elapsed = 0.f;
	bShockActive = true;
	SetActorScale3D(FVector(StartRadius / 100.f));
	RingMID = ArenaFX::MakeAdditiveMID(this);
	if (RingMID && RingMesh)
	{
		const int32 Slots = RingMesh->GetNumMaterials();
		for (int32 Slot = 0; Slot < Slots; ++Slot)
		{
			RingMesh->SetMaterial(Slot, RingMID);
		}
	}
	ArenaFX::ApplyAdditive(RingMID, Color, 4.f, 0.9f);
	SetActorTickEnabled(true);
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
		bShockActive = false;
		Destroy();
	}
}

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
	if (UStaticMesh* Mesh = ArenaFX::LoadQueenMesh(TEXT("Missile")))
	{
		MissileMesh->SetStaticMesh(Mesh);
	}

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

void AArenaMissile::Launch(const FVector& InStart, const FVector& InGroundTarget, float InFlightTime, float InDamage, float InBlastRadius)
{
	StartLoc = InStart;
	TargetLoc = InGroundTarget;
	FlightTime = FMath::Max(0.8f, InFlightTime);
	Damage = FMath::Max(1.f, InDamage);
	BlastRadius = FMath::Max(80.f, InBlastRadius);
	Age = 0.f;
	bExploded = false;
	bDangerous = true;
	InitialVelocity = (TargetLoc - StartLoc) / FlightTime + FVector(0.f, 0.f, 0.5f * Gravity * FlightTime);

	SetActorLocationAndRotation(StartLoc, InitialVelocity.Rotation());
	if (MissileMesh)
	{
		MissileMesh->SetVisibility(true);
	}
	if (FlameLight)
	{
		FlameLight->SetVisibility(true);
		FlameLight->SetIntensity(14.f);
	}

	if (UWorld* World = GetWorld())
	{
		if (AArenaMarkerRing* NewMarker = World->SpawnActor<AArenaMarkerRing>(TargetLoc, FRotator::ZeroRotator))
		{
			NewMarker->InitMarker(BlastRadius, FLinearColor(1.f, 0.10f, 0.025f, 1.f), FlightTime);
			Marker = NewMarker;
		}
	}
	SetLifeSpan(FlightTime + 2.f);
	SetActorTickEnabled(true);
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
		Marker->Destroy();
		Marker = nullptr;
	}
	if (World)
	{
		if (AArenaShockRing* Ring = World->SpawnActor<AArenaShockRing>(TargetLoc, FRotator::ZeroRotator))
		{
			Ring->InitShock(BlastRadius * 0.24f, BlastRadius * 1.28f, 0.46f, FLinearColor(1.f, 0.18f, 0.03f, 1.f));
		}
		if (AArenaShockRing* CoreRing = World->SpawnActor<AArenaShockRing>(TargetLoc, FRotator::ZeroRotator))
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
	Destroy();
}
