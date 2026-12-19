#include "Orbital/OrbitalGameMode.h"
#include "Campaign/ERHealthComponent.h"
#include "Campaign/ERRunSubsystem.h"
#include "Orbital/OrbitalCharacter.h"
#include "Orbital/OrbitalGravitySubsystem.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Orbital/OrbitalHabitat.h"
#include "Orbital/OrbitalOasisHall.h"
#include "Orbital/OrbitalHUD.h"
#include "Orbital/OrbitalMovementComponent.h"
#include "Orbital/OrbitalPlayerController.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "Orbital/OrbitalSkiff.h"
#include "Orbital/OrbitalSolarSystem.h"
#include "Sanctum/SanctumAudio.h"
#include "Sanctum/SanctumEncounter.h"
#include "Sanctum/SanctumEnemy.h"
#include "Sanctum/SanctumRelicDrop.h"
#include "Sanctum/SanctumRifle.h"
#include "Camera/CameraComponent.h"
#include "Core/ERLog.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

AOrbitalGameMode::AOrbitalGameMode()
{
	DefaultPawnClass = AOrbitalCharacter::StaticClass();
	PlayerControllerClass = AOrbitalPlayerController::StaticClass();
	HUDClass = AOrbitalHUD::StaticClass();
}

void AOrbitalGameMode::StartPlay()
{
	int32 Seed = UGameplayStatics::GetIntOption(OptionsString, TEXT("SanctumSeed"), 0);
#if !UE_BUILD_SHIPPING
	if (!Seed) FParse::Value(FCommandLine::Get(), TEXT("SanctumSeed="), Seed);
#endif
	if (!Seed) Seed = FMath::Max(1, int32(FPlatformTime::Cycles() & 0x7fffffff));
	LayerSeed = Seed;

	if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		RunSub->SyncFromLayerEntry(OptionsString, 2, Seed);
	}

	if (UWorld* World = GetWorld())
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		StageActor = World->SpawnActor<AOrbitalStageActor>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
		if (StageActor)
		{
			StageActor->BuildStage(Seed);
			AddTickPrerequisiteActor(StageActor);
#if !UE_BUILD_SHIPPING
			if (FParse::Param(FCommandLine::Get(), TEXT("ViewSmoke")))
			{
				StageActor->SetOrbitsPaused(true);
			}
#endif
		}
	}

	Super::StartPlay();

	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return;
	}

	if (AOrbitalCharacter* Hero = Cast<AOrbitalCharacter>(PC->GetPawn()))
	{
		Hero->BindStageActor(StageActor.Get());
		if (const FOrbitalBodyRuntime* OasisBody = StageActor ? StageActor->FindBodyByKind(EOrbitalBodyKind::BarrelStation) : nullptr)
		{
			if (AActor* OasisPivot = OasisBody->Pivot.Get())
			{
				const FTransform OasisT = OasisPivot->GetActorTransform();
				FVector LocalSpawn(0.f, 1468.f, -44760.f);
				FHitResult FloorHit;
				const FVector TraceStart = OasisT.TransformPosition(FVector(0.f, 1468.f, -42200.f));
				const FVector TraceEnd = OasisT.TransformPosition(FVector(0.f, 1468.f, -45500.f));
				if (World->LineTraceSingleByChannel(FloorHit, TraceStart, TraceEnd, ECC_Visibility))
				{
					const float HalfH = Hero->GetSimpleCollisionHalfHeight();
					LocalSpawn = OasisT.InverseTransformPosition(FloorHit.ImpactPoint + FloorHit.ImpactNormal * (HalfH + 8.f));
				}
				FQuat LocalFacing = FQuat::Identity;
				if (const auto* Habitat = Cast<AOrbitalHabitat>(OasisBody->PrimaryActor.Get()))
				{
					const bool bHall = UGameplayStatics::GetIntOption(OptionsString, TEXT("HallBase"), Habitat->bStartInHall ? 1 : 0) != 0;
					if (auto* Hall = Habitat->HallBase.Get(); Hall && bHall)
					{
						FTransform Spawn;
						if (Hall->GetSpawnPose(Hero->GetSimpleCollisionHalfHeight(), Spawn))
						{
							LocalSpawn = OasisT.InverseTransformPosition(Spawn.GetLocation());
							LocalFacing = OasisT.InverseTransformRotation(Spawn.GetRotation());
						}
						else UE_LOG(LogERWFC, Warning, TEXT("[Orbital] Hall floor unavailable, using trail spawn"));
					}
				}
				Hero->SetSpawnHost(OasisPivot, LocalSpawn, LocalFacing);
				Hero->RecallToStartBay();

				// Park on the curved trail with the boarding stair facing the player.
				FHitResult Pad;
				const FVector PadTop = OasisT.TransformPosition({1250, 2400, -42000});
				const FVector PadBottom = OasisT.TransformPosition({1250, 2400, -45500});
				if (World->LineTraceSingleByChannel(Pad, PadTop, PadBottom, ECC_Visibility))
				{
					const FVector Along = OasisT.TransformVectorNoScale({1250, 932, 0});
					const FRotator Facing = FRotationMatrix::MakeFromZX(Pad.ImpactNormal, Along).Rotator();
					Skiff = World->SpawnActor<AOrbitalSkiff>(Pad.ImpactPoint + Pad.ImpactNormal * 150., Facing);
					if (Skiff) Skiff->SetHomeDock(*OasisPivot);
				}
			}
		}
		else
		{
			Hero->SetSpawnHome(Hero->GetActorLocation(), Hero->GetActorQuat());
		}
	}

	SpawnOrbitalDrones(Seed);

	bCampaign = UGameplayStatics::HasOption(OptionsString, TEXT("FromNature"));
	if (bCampaign)
	{
		int32 Power = 0, Haste = 0, Health = 100;
		if (const UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
		{
			Power = RunSub->GetPower();
			Haste = RunSub->GetHaste();
			Health = RunSub->GetHealth();
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Campaign power=%d haste=%d hp=%d"), Power, Haste, Health);
	}

	BeginLayerEntry(PC, false);
}

void AOrbitalGameMode::SpawnOrbitalDrones(int32 Seed)
{
	UWorld* World = GetWorld();
	if (!World || !StageActor)
	{
		return;
	}
	const int32 Pressure = UERRunSubsystem::Get(this) ? UERRunSubsystem::Get(this)->GetPressure() : 0;

	struct FOrbitalDroneSpec
	{
		int32 BodyIndex;
		FVector LocalOffset;
		float RoomHalf;
		EDroneKind Kind;
	};
	const FOrbitalDroneSpec Specs[] = {
		{ 0, FVector(0.f, 0.f, 30500.f), 2200.f, EDroneKind::Concept },         // Orbit 1: Caldera
		{ 1, FVector(-34000.f, 0.f, 0.f), 2600.f, EDroneKind::SciFi },          // Orbit 2: Oasis interior void
		{ 2, FVector(28500.f, 0.f, 6500.f), 2400.f, EDroneKind::Concept },      // Orbit 3: Glacier ring gap
		{ 3, FVector(-142000.f, 0.f, 7500.f), 2800.f, EDroneKind::SciFi }       // Orbit 4: Meridian docking approach
	};
	for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Specs)); ++I)
	{
		const FOrbitalBodyRuntime* Body = StageActor->GetBody(Specs[I].BodyIndex);
		AActor* Host = Body ? Body->Pivot.Get() : nullptr;
		const FVector WorldPos = Host
			? Host->GetActorTransform().TransformPosition(Specs[I].LocalOffset)
			: Specs[I].LocalOffset;

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ASanctumDrone* Drone = World->SpawnActor<ASanctumDrone>(WorldPos, FRotator::ZeroRotator, Params))
		{
			Drone->InitDrone(Specs[I].Kind, WorldPos, Specs[I].RoomHalf, Specs[I].RoomHalf, INDEX_NONE, Seed ^ (0x5011 + I * 97), Pressure);
			Drone->SetZeroGMode(true);
			if (Host)
			{
				Drone->SetOrbitHost(Host);
			}
			Drone->AddTickPrerequisiteActor(StageActor.Get());
			Drones.Add(Drone);
		}
	}
}

AActor* AOrbitalGameMode::GetCombatFrame() const
{
	return GetSanctum();
}

void AOrbitalGameMode::TickAmbient(float Dt)
{
	if (!StageActor) return;
	const FOrbitalReliquary& Box = StageActor->GetReliquary();
	if (Interior && Interior->GetSeed() != Box.GetLayout().Seed)
	{
		bInReliquary = false;
		Interior->ReleaseInterior();
		Interior = nullptr;
	}
	if (!Interior && Box.IsReady())
	{
		const auto* Body = StageActor->FindBodyByKind(EOrbitalBodyKind::Reliquary);
		if (!Body || !Body->Pivot) return;
		Interior = GetWorld()->SpawnActor<ASanctumEncounter>();
		if (!Interior) return;
		Interior->AttachToActor(Body->Pivot.Get(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		Interior->SetActorRelativeLocation(FOrbitalReliquary::Arrival());
		Interior->Initialize(*this, Box.GetLayout(), ER::Sanctum::FRun(), StageActor, &Box.GetMonolithSpawns());
	}
	if (!Interior) return;

	auto* Hero = Cast<AOrbitalCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	bInReliquary = false;
	if (Box.IsReady() && Hero && !Hero->IsPiloting())
	{
		const FVector P = Interior->ToLocal(Hero->GetActorLocation()) + FOrbitalReliquary::Arrival();
		bInReliquary = P.X >= FOrbitalReliquary::BulkheadX && P.GetAbsMax() < FOrbitalReliquary::Half;
	}
	Interior->UpdateResidence(Box.IsReady(), bInReliquary ? Hero : nullptr);
	if (bInReliquary) Interior->TickAmbient(Dt);
}

void AOrbitalGameMode::OnRewardModalOpened()
{
	if (auto* Room = GetSanctum()) Room->OnRewardModalOpened();
}

void AOrbitalGameMode::OnRelicChosen(int32 OptionIndex)
{
	// Recall can move the player out of the room with the menu still open.
	if (Interior) Interior->OnRelicChosen(OptionIndex);
}

bool AOrbitalGameMode::HandleLayerInteract(APlayerController* PC)
{
	if (auto* Room = GetSanctum()) return Room->HandleLayerInteract(PC);
	auto* Hero = PC ? Cast<AOrbitalCharacter>(PC->GetPawn()) : nullptr;
	return Hero && Skiff && Hero->TogglePilot(*Skiff);
}

bool AOrbitalGameMode::IsCombatActive() const
{
	return Super::IsCombatActive() && StageActor != nullptr;
}

float AOrbitalGameMode::GetMusicThreatIntensity() const
{
	if (const auto* Room = GetSanctum())
	{
		if (Room->IsFinalTrialActive()) return 1.f;
		if (Room->IsTrialActive()) return .80f;
		for (auto& Drone : Room->GetRoomDrones())
			if (IsValid(Drone) && !Drone->IsHidden() && !Drone->IsDead() && Drone->IsEngaged()) return .38f;
		return 0.f;
	}
	if (HasEngagedDrone())
	{
		return 0.72f;
	}
	if (StageActor && StageActor->GetTotalTargetCount() > 0)
	{
		const float RemainRatio = 1.f - float(StageActor->GetShatteredCount()) / float(StageActor->GetTotalTargetCount());
		return 0.15f + 0.20f * RemainRatio;
	}
	return 0.12f;
}

float AOrbitalGameMode::GetMusicObjectiveIntensity() const
{
	if (const auto* Room = GetSanctum()) return Room->IsFinalTrialActive() ? .62f : 0.f;
	if (StageActor && StageActor->GetTotalTargetCount() > 0)
	{
		const float Ratio = float(StageActor->GetShatteredCount()) / float(StageActor->GetTotalTargetCount());
		return Ratio >= 0.70f ? 0.65f : Ratio * 0.35f;
	}
	return 0.f;
}

void AOrbitalGameMode::TickVictoryTransition(float DeltaSeconds)
{
	if (ReturnDelay > 0.f)
	{
		ReturnDelay -= DeltaSeconds;
		if (ReturnDelay <= 0.f)
		{
			ReturnToHall();
		}
	}
}

void AOrbitalGameMode::TickLayer(APlayerController* PC, float Dt)
{
	if (!IsCombatActive())
	{
		return;
	}

	if (auto* Room = GetSanctum()) Room->TickLayer(PC, Dt);

	FVector LastDeadLoc = FVector::ZeroVector;
	bool bKilledAny = false;
	for (int32 I = Drones.Num() - 1; I >= 0; --I)
	{
		ASanctumDrone* Drone = Drones[I];
		if (IsValid(Drone) && !Drone->IsDead())
		{
			continue;
		}
		if (Drone && Drone->IsDead())
		{
			LastDeadLoc = Drone->GetActorLocation();
			++DroneKills;
			bKilledAny = true;
		}
		Drones.RemoveAtSwap(I);
	}

	if (bKilledAny && (DroneKills == 2 || DroneKills == 4))
	{
		if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
		{
			RunSub->AddPressure(1);
		}
		SpawnRelicDrop(LastDeadLoc);
		if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
		{
			Audio->PlaySFX2D(ESanctumSFX::RelicPickup, 0.88f);
		}
	}
}

void AOrbitalGameMode::NotifyTargetHit()
{
	NotifyHitFeedback();
}

void AOrbitalGameMode::OnProjectileActivated(AActor* Projectile)
{
	if (Projectile && StageActor)
	{
		Projectile->AddTickPrerequisiteActor(StageActor.Get());
	}
}

bool AOrbitalGameMode::TryHitCustomProjectileTarget(
	const FVector& Start,
	const FVector& End,
	float Radius,
	float Damage,
	AActor* ShooterActor,
	AActor* ProjectileActor,
	float MaxFraction)
{
	UWorld* World = GetWorld();
	if (!World || !StageActor || StageActor->GetSolarSimTime() <= 0.0 || StageActor->AreOrbitsPaused())
	{
		return false;
	}

	float BestFrac = MaxFraction + 1e-4f;
	AOrbitalTargetCore* BestTarget = nullptr;
	FVector BestRelStart = Start;
	FVector BestHitPt = End;

	for (AOrbitalTargetCore* Target : StageActor->GetTargets())
	{
		if (!IsValid(Target) || Target->IsShattered())
		{
			continue;
		}
		FTransform PrevT, CurrT;
		if (!StageActor->TryGetBodyTransformsForActor(Target, PrevT, CurrT) || CurrT.Equals(PrevT, 1e-4f))
		{
			continue;
		}

		// Express the projectile's tick-start position in the body's current rest frame so discrete orbital steps never miss.
		const FVector RelStart = CurrT.TransformPosition(PrevT.InverseTransformPosition(Start));
		const FVector Seg = End - RelStart;
		const FVector CoreCenter = Target->GetActorLocation();
		const float HitRad = Target->GetHitRadius() + Radius;

		const float SegLenSq = Seg.SizeSquared();
		const float S = (SegLenSq > 1e-4f)
			? FMath::Clamp(FVector::DotProduct(CoreCenter - RelStart, Seg) / SegLenSq, 0.f, MaxFraction)
			: 0.f;
		const FVector ClosestPt = RelStart + Seg * S;
		if (FVector::DistSquared(ClosestPt, CoreCenter) > FMath::Square(HitRad))
		{
			continue;
		}

		FCollisionQueryParams Params(SCENE_QUERY_STAT(OrbitalCoreRestTrace), false);
		if (ProjectileActor)
		{
			Params.AddIgnoredActor(ProjectileActor);
		}
		if (ShooterActor)
		{
			Params.AddIgnoredActor(ShooterActor);
		}
		FHitResult RestHit;
		const FVector RestEnd = FMath::Lerp(RelStart, End, MaxFraction);
		const bool bHitRest = World->SweepSingleByChannel(
			RestHit, RelStart, RestEnd, FQuat::Identity, ECC_Visibility,
			FCollisionShape::MakeSphere(Radius), Params);
		if (bHitRest && RestHit.GetActor() != Target)
		{
			continue;
		}

		if (S < BestFrac)
		{
			BestFrac = S;
			BestTarget = Target;
			BestRelStart = RelStart;
			BestHitPt = bHitRest ? FVector(RestHit.ImpactPoint) : ClosestPt;
		}
	}

	if (!BestTarget)
	{
		return false;
	}

	FHitResult SynthHit(BestTarget, nullptr, BestHitPt, (BestRelStart - End).GetSafeNormal());
	FPointDamageEvent DamageEvent(Damage, SynthHit, (End - BestRelStart).GetSafeNormal(), nullptr);
	AController* InstigatorCtrl = ShooterActor ? ShooterActor->GetInstigatorController() : nullptr;
	BestTarget->TakeDamage(Damage, DamageEvent, InstigatorCtrl, ProjectileActor ? ProjectileActor : ShooterActor);
	return true;
}

void AOrbitalGameMode::NotifyTargetShattered(AOrbitalTargetCore* Target)
{
	if (StageActor)
	{
		const int32 Done = StageActor->GetShatteredCount();
		const int32 Total = StageActor->GetTotalTargetCount();
		if (Target && (Done == 3 || Done == 6) && !IsAutomatedSmoke())
		{
			SpawnRelicDrop(Target->GetActorLocation());
		}
		if (bCampaign && Total > 0 && Done == Total)
		{
			bLayerWon = true;
			ReturnDelay = 4.f;
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Campaign complete cores=%d"), Done);
			return;
		}
	}
}
