#include "Sanctum/Mode/NatureGameMode.h"
#include "Campaign/Combat/ERProjectilePoolSubsystem.h"
#include "Campaign/Progression/ERRunSubsystem.h"
#include "Sanctum/Mode/NatureHUD.h"
#include "Audio/ERCombatAudio.h"
#include "Sanctum/Combat/SanctumCharacter.h"
#include "Sanctum/Combat/SanctumEnemy.h"
#include "Sanctum/Combat/SanctumRifle.h"
#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERLog.h"
#include "Engine/StaticMesh.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Environment/LegionWeather.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"

ANatureGameMode::ANatureGameMode()
{
	DefaultPawnClass = ASanctumCharacter::StaticClass();
	HUDClass = ANatureHUD::StaticClass();
}

void ANatureGameMode::BuildNatureStage(int32 Seed)
{
	LayerSeed = Seed;
	UWorld* World = GetWorld();
	FRandomStream Layout(Seed ^ 0x62eab);
	EnemyRandom.Initialize(Seed ^ 0x7b034);
	bDusk = FRandomStream(Seed ^ 0x369f).RandRange(0, 1) != 0;
	FLegionWeatherSystem::Apply(World, bDusk ? ELegionWeatherPreset::DuskGold : ELegionWeatherPreset::HighNoon, 0.f, Seed);

	// Both endpoints use the same hand-cleared ground. Never place the player on a roof or inside a prop.
	TArray<FVector> Sites;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(NatureSite), false);
	if (APlayerController* PC = World->GetFirstPlayerController()) Query.AddIgnoredActor(PC->GetPawn());
	auto AddSite = [&](const FVector& P)
	{
		FHitResult Hit;
		if (!World->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 220), P - FVector(0, 0, 350), ECC_Pawn, Query)
			|| Hit.ImpactNormal.Z < .82 || FMath::Abs(Hit.ImpactPoint.Z - P.Z) > 150.) return;
		const FVector Center = Hit.ImpactPoint + FVector(0, 0, 110);
		if (!World->OverlapBlockingTestByChannel(Center, FQuat::Identity, ECC_Pawn,
			FCollisionShape::MakeCapsule(40.f, 98.f), Query))
		{
			Sites.Add(Hit.ImpactPoint);
		}
	};
	for (TActorIterator<ATargetPoint> It(World); It; ++It)
	{
		if (It->ActorHasTag(TEXT("NatureSite"))) AddSite(It->GetActorLocation());
	}
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		if (It->GetClass() == APlayerStart::StaticClass()) AddSite(It->GetActorLocation());
	}
	Sites.Sort([](const FVector& A, const FVector& B) { return A.X == B.X ? A.Y < B.Y : A.X < B.X; });
	TArray<FIntPoint> Pairs;
	for (int32 A = 0; A < Sites.Num(); ++A)
		for (int32 B = 0; B < Sites.Num(); ++B)
			if (FVector::Dist2D(Sites[A], Sites[B]) >= 5000.) Pairs.Emplace(A, B);
	if (Pairs.IsEmpty())
	{
		UE_LOG(LogERWFC, Error, TEXT("[Nature] No clear spawn/portal pair (%d valid sites)"), Sites.Num());
		return;
	}
	const FIntPoint Pair = Pairs[Layout.RandRange(0, Pairs.Num() - 1)];
	Spawn = Sites[Pair.X] + FVector(0, 0, 110);
	Portal = Sites[Pair.Y];
	BuildPortal();

	int32 Power = 0, Health = 100;
	if (const UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		Power = RunSub->GetPower();
		Health = RunSub->GetHealth();
	}
	UE_LOG(LogERWFC, Log, TEXT("[Nature] seed=%d %s sites=%d spawn=%s portal=%s power=%d hp=%d"),
		Seed, bDusk ? TEXT("dusk") : TEXT("day"), Sites.Num(), *Spawn.ToString(), *Portal.ToString(), Power, Health);
}

void ANatureGameMode::StartPlay()
{
	int32 Seed = UGameplayStatics::GetIntOption(OptionsString, TEXT("SanctumSeed"), 0);
#if !UE_BUILD_SHIPPING
	if (!Seed) FParse::Value(FCommandLine::Get(), TEXT("SanctumSeed="), Seed);
#endif
	if (!Seed) Seed = FMath::Max(1, int32(FPlatformTime::Cycles() & 0x7fffffff));
	LayerSeed = Seed;

	if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		RunSub->SyncFromLayerEntry(OptionsString, 1, Seed);
	}

	BuildNatureStage(Seed);
	Super::StartPlay();

	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC) return;

	auto* Hero = Cast<ASanctumCharacter>(PC->GetPawn());
	if (!Hero || !PortalRoot)
	{
		bEntered = true;
		PC->SetInputMode(FInputModeGameOnly());
		PC->bShowMouseCursor = false;
		return;
	}
	if (auto* Rifle = Hero->GetSanctumRifle()) Rifle->DisableMuzzleLight();

	// Keep the station meshes, silence their old distress beacons.
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (!It->ActorHasTag(TEXT("NatureStation"))) continue;
		It->SetActorTickEnabled(false);
		TInlineComponentArray<ULightComponent*> Lights(*It);
		for (ULightComponent* Light : Lights) Light->SetVisibility(false);
	}

	const FRotator Facing(0, (Portal - Spawn).Rotation().Yaw, 0);
	Hero->GetCharacterMovement()->StopMovementImmediately();
	Hero->SetActorLocationAndRotation(Spawn, Facing, false, nullptr, ETeleportType::TeleportPhysics);
	PC->SetControlRotation(Facing);

	BeginLayerEntry(PC, true);
}

bool ANatureGameMode::IsCombatActive() const
{
	return Super::IsCombatActive() && PortalRoot != nullptr;
}

float ANatureGameMode::GetMusicThreatIntensity() const
{
	if (IsPortalOpen()) return 0.25f;
	return HasEngagedDrone() ? 0.60f : 0.20f;
}

float ANatureGameMode::GetMusicObjectiveIntensity() const
{
	return IsPortalOpen() ? 0.65f : (float(Kills) / float(RequiredKills)) * 0.25f;
}

void ANatureGameMode::BuildPortal()
{
	PortalRoot = GetWorld()->SpawnActor<AActor>();
	auto* Root = NewObject<USceneComponent>(PortalRoot);
	PortalRoot->SetRootComponent(Root);
	Root->RegisterComponent();
	PortalRoot->SetActorLocationAndRotation(Portal + FVector(0, 0, 207), FRotator(0, (Spawn - Portal).Rotation().Yaw, 0));
	auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	// An octagonal charge indicator inside a broken outer ring.
	for (int32 I = 0; I < RequiredKills * 3; ++I)
	{
		const bool bInner = I < RequiredKills;
		const float Angle = 360.f * I / (bInner ? RequiredKills : RequiredKills * 2);
		const FRotator Turn(0, 0, Angle);
		auto* Part = NewObject<UStaticMeshComponent>(PortalRoot);
		Part->SetupAttachment(Root);
		Part->SetStaticMesh(Cube);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		Part->SetRelativeLocationAndRotation(Turn.RotateVector(FVector(0, 0, bInner ? 170 : 203)), Turn);
		Part->SetRelativeScale3D(bInner ? FVector(.14, 1.31, .09) : FVector(.45, .75, .25));
		Part->RegisterComponent();
		Segments.Add(Part);
	}
	UpdatePortal();
}

void ANatureGameMode::UpdatePortal()
{
	UERProjectilePoolSubsystem* Pool = UERProjectilePoolSubsystem::Get(this);
	auto* Dark = Pool ? Pool->GetSharedGlowMaterial(FLinearColor(.028f, .037f, .05f), .4f) : nullptr;
	auto* Lit = Pool ? Pool->GetSharedGlowMaterial(IsPortalOpen() ? FLinearColor(.08f, .87f, 1.f) : FLinearColor(1.f, .43f, .07f), 5.f) : nullptr;
	for (int32 I = 0; I < Segments.Num(); ++I)
		Segments[I]->SetMaterial(0, I < Kills || (I >= RequiredKills && I % 4 == 0) ? Lit : Dark);
}

bool ANatureGameMode::IsNearPortal(const APawn* Pawn) const
{
	return Pawn && FVector::Dist(Pawn->GetActorLocation(), Portal + FVector(0, 0, 100)) <= 325.;
}

bool ANatureGameMode::TrySpawnDrone(APawn* Pawn)
{
	UWorld* World = GetWorld();
	const FVector Here = Pawn->GetActorLocation();
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(NatureDrone), false, Pawn);
	const int32 Pressure = UERRunSubsystem::Get(this) ? UERRunSubsystem::Get(this)->GetPressure() : 0;

	for (int32 Attempt = 0; Attempt < 24; ++Attempt)
	{
		const FVector Dir = FRotator(0, EnemyRandom.FRandRange(-180.f, 180.f), 0).Vector();
		const FVector Point = Here + Dir * EnemyRandom.FRandRange(1650.f, 3100.f);
		FHitResult Hit;
		if (!World->LineTraceSingleByChannel(Hit, Point + FVector(0, 0, 1200), Point - FVector(0, 0, 1600), ECC_Pawn, Params)) continue;
		const FVector Air = Hit.ImpactPoint + FVector(0, 0, EnemyRandom.FRandRange(340.f, 610.f));
		if (FVector::Dist(Air, Here) > 3320. || FVector::Dist2D(Air, Portal) < 500. ||
			World->OverlapBlockingTestByChannel(Air, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(165), Params) ||
			World->LineTraceTestByChannel(Here + FVector(0, 0, 48), Air, ECC_Visibility, Params)) continue;
		auto* Drone = World->SpawnActor<ASanctumDrone>(Air, (Here - Air).Rotation());
		if (!Drone) continue;
		const EDroneKind Kind = EnemyRandom.FRand() < .35f ? EDroneKind::SciFi : EDroneKind::Concept;
		Drone->InitDrone(Kind, Here - FVector(0, 0, 96), 4100.f, 2600.f, INDEX_NONE, EnemyRandom.GetUnsignedInt(), Pressure);
		if (auto* Light = Drone->FindComponentByClass<ULightComponent>()) Light->SetVisibility(false);
		Drones.Add(Drone);
		return true;
	}
	return false;
}

bool ANatureGameMode::HandleLayerInteract(APlayerController* PC)
{
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (IsPortalOpen() && IsNearPortal(Pawn))
	{
		PauseMovement(true);
		SetActorTickEnabled(false);
		MountTransitScreen();
		if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
		{
			RunSub->TravelToOrbital(this, LayerSeed, true);
		}
		else
		{
			UGameplayStatics::OpenLevel(this, TEXT("/Game/Battle/Maps/Lvl_Cosmos"), true, TEXT("?FromNature=1"));
		}
		return true;
	}
	return false;
}

void ANatureGameMode::TickLayer(APlayerController* PC, float Dt)
{
	if (!IsCombatActive()) return;
	APawn* Pawn = PC->GetPawn();
	FVector LastDeadDroneLoc = FVector::ZeroVector;
	for (int32 I = Drones.Num() - 1; I >= 0; --I)
	{
		ASanctumDrone* Drone = Drones[I];
		if (IsValid(Drone) && !Drone->IsDead())
		{
			// Replace patrols left behind or stuck behind terrain. Only actual kills charge the gate.
			if (FVector::Dist(Pawn->GetActorLocation(), Drone->GetActorLocation()) < 5500. &&
				(Drone->IsEngaged() || Drone->GetGameTimeSinceCreation() < 18.f)) continue;
			Drone->Destroy();
		}
		else if (Drone && Drone->IsDead())
		{
			LastDeadDroneLoc = Drone->GetActorLocation();
			++Kills;
			UpdatePortal();
		}
		Drones.RemoveAtSwap(I);
	}
	if (Kills >= (Rewards + 1) * (RequiredKills / 2))
	{
		++Rewards;
		if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
		{
			RunSub->AddPressure(1);
		}
		SpawnRelicDrop(LastDeadDroneLoc.IsNearlyZero() ? Pawn->GetActorLocation() + FVector(0.f, 0.f, 120.f) : LastDeadDroneLoc);
		if (auto* Audio = USanctumAudioSubsystem::Get(this))
			Audio->PlaySFX2D(IsPortalOpen() ? ESanctumSFX::DoorUnlock : ESanctumSFX::RelicPickup, .9f);
	}
	if (IsPortalOpen())
	{
		return;
	}
	NextSpawn -= Dt;
	const int32 Pressure = UERRunSubsystem::Get(this) ? UERRunSubsystem::Get(this)->GetPressure() : Rewards;
	const int32 Limit = FMath::Min(3 + Pressure, RequiredKills - Kills);
	if (NextSpawn <= 0 && Drones.Num() < Limit)
	{
		NextSpawn = TrySpawnDrone(Pawn) ? EnemyRandom.FRandRange(1.3f, 3.f) : .5f;
	}
}

void ANatureGameMode::DestroyAllDrones()
{
	for (const TObjectPtr<ASanctumDrone>& DronePtr : Drones)
	{
		if (ASanctumDrone* Drone = DronePtr.Get())
		{
			Drone->Destroy();
		}
	}
	Drones.Reset();
}

bool ANatureGameMode::HasEngagedDrone() const
{
	for (const TObjectPtr<ASanctumDrone>& DronePtr : Drones)
	{
		if (const ASanctumDrone* Drone = DronePtr.Get())
		{
			if (!Drone->IsDead() && Drone->IsEngaged())
			{
				return true;
			}
		}
	}
	return false;
}

void ANatureGameMode::GatherCombatEnemies(TArray<AActor*>& OutEnemies) const
{
	for (const TObjectPtr<ASanctumDrone>& DronePtr : Drones)
	{
		if (IsValid(DronePtr))
		{
			OutEnemies.Add(DronePtr.Get());
		}
	}
}
