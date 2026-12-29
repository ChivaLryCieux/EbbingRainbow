#include "Orbital/Mode/OrbitalGameMode.h"
#include "Campaign/Host/ERLayerGameModeBase.h"
#include "Campaign/Host/ERModalInputSubsystem.h"
#include "Campaign/Combat/ERHealthComponent.h"
#include "Campaign/Progression/ERInventorySubsystem.h"
#include "Campaign/World/ERNPCActor.h"
#include "Campaign/Progression/ERRunSubsystem.h"
#include "Orbital/Player/OrbitalCharacter.h"
#include "Orbital/Caldera/OrbitalCalderaFracture.h"
#include "Orbital/Caldera/OrbitalCalderaRift.h"
#include "Orbital/World/OrbitalEditableActors.h"
#include "Orbital/Mode/OrbitalFrontEndSubsystem.h"
#include "Orbital/Glacier/OrbitalGlacierSite.h"
#include "Orbital/Framework/OrbitalGravitySubsystem.h"
#include "Orbital/Framework/OrbitalGravityZone.h"
#include "Orbital/Oasis/OrbitalHabitat.h"
#include "Orbital/Oasis/OrbitalOasisHall.h"
#include "Orbital/Mode/OrbitalHUD.h"
#include "Orbital/Player/OrbitalJetpackComponent.h"
#include "Orbital/Framework/OrbitalMovementComponent.h"
#include "Orbital/Oasis/OrbitalOasisGameplay.h"
#include "Orbital/Player/OrbitalPlayerController.h"
#include "Orbital/World/OrbitalSceneBuilder.h"
#include "Orbital/Combat/OrbitalSpiderBoss.h"
#include "Orbital/Player/OrbitalSkiff.h"
#include "Orbital/World/OrbitalSolarSystem.h"
#include "Campaign/Combat/ERProjectile.h"
#include "Audio/ERCombatAudio.h"
#include "UI/Common/ERUITheme.h"
#include "UI/FrontEnd/ERHallHUD.h"
#include "Sanctum/Encounter/SanctumEncounter.h"
#include "Sanctum/Combat/SanctumEnemy.h"
#include "Campaign/Progression/ERRelicDrop.h"
#include "Sanctum/Combat/SanctumRifle.h"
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
		// Keep the authored dock in habitat space while BuildStage moves Oasis
		// from its editor pose to the initial orbit.
		Skiff = Cast<AOrbitalSkiff>(UGameplayStatics::GetActorOfClass(World, AOrbitalSkiff::StaticClass()));
		if (Skiff && !Skiff->GetAttachParentActor())
		{
			if (auto* Oasis = UGameplayStatics::GetActorOfClass(World, AOrbitalHabitat::StaticClass()))
			{
				Skiff->AttachToActor(Oasis, FAttachmentTransformRules::KeepWorldTransform);
			}
		}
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
				FVector LocalSpawn(OrbitalOasisLayout::PadSpawnLocalX, 0.f, OrbitalOasisLayout::LandingPadDeckLocalZ + 100.f);
				FHitResult FloorHit;
				const FVector TraceStart = OasisT.TransformPosition(FVector(OrbitalOasisLayout::PadSpawnLocalX, 0.f, -42200.f));
				const FVector TraceEnd = OasisT.TransformPosition(FVector(OrbitalOasisLayout::PadSpawnLocalX, 0.f, -45500.f));
				if (World->LineTraceSingleByChannel(FloorHit, TraceStart, TraceEnd, ECC_Visibility))
				{
					const float HalfH = Hero->GetSimpleCollisionHalfHeight();
					LocalSpawn = OasisT.InverseTransformPosition(FloorHit.ImpactPoint + FloorHit.ImpactNormal * (HalfH + 8.f));
				}
				FQuat LocalFacing = FRotator(0.f, 180.f, 0.f).Quaternion();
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

						if (Hall->bSpawnGuideRobot && !ShouldSkipGuideNPCSpawn())
						{
							SpawnGuideRobotNPC(Hall);
						}
					}
				}
				Hero->SetSpawnHost(OasisPivot, LocalSpawn, LocalFacing);
				if (Skiff) Skiff->SetHomeDock(*OasisPivot);
				Hero->RecallToStartBay();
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

	// 核心关卡 Cosmos 不使用加载屏：开局显示 Hall 的标题前端（继续 / 新游戏都直接进入本体）。
	if (ShouldSkipLoadingScreen())
	{
		BeginLayerEntry(PC, false);
	}
	else if (UOrbitalFrontEndSubsystem* FrontSub = UOrbitalFrontEndSubsystem::Get(this))
	{
		FrontSub->ShowFrontEnd(*this, PC, false);
	}
	else
	{
		BeginLayerEntry(PC, false);
	}
}

bool AOrbitalGameMode::ShouldSkipGuideNPCSpawn() const
{
#if !UE_BUILD_SHIPPING
	const TCHAR* Cmd = FCommandLine::Get();
	if (FParse::Param(Cmd, TEXT("NPCDialogueSmoke")))
	{
		return false;
	}
	if (IsAutomatedSmoke() || FParse::Param(Cmd, TEXT("OrbitalFrontEndSmoke")))
	{
		return true;
	}
#endif
	return false;
}

void AOrbitalGameMode::SpawnGuideRobotNPC(AOrbitalOasisHall* Hall)
{
	UWorld* World = GetWorld();
	if (!World || !Hall)
	{
		return;
	}
	if (IsValid(GuideNPC))
	{
		GuideNPC->Destroy();
		GuideNPC = nullptr;
	}
	FTransform SpawnWorld;
	if (!Hall->GetGuideRobotSpawnPose(SpawnWorld))
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AERNPCActor* NPC = World->SpawnActor<AERNPCActor>(SpawnWorld.GetLocation(), SpawnWorld.Rotator(), Params);
	if (!NPC)
	{
		return;
	}
	NPC->AttachToActor(Hall, FAttachmentTransformRules::KeepWorldTransform);
	NPC->ConfigureGuideRobot(
		TEXT("Oasis_GuideBot"),
		Hall->GuideRobotDialogueId,
		Hall->GuideRobotWanderRadius,
		Hall->GuideRobotPassiveRadius,
		Hall->GuideRobotInteractRadius,
		Hall->GuideRobotScale,
		Hall->GuideRobotYawOffset);
	if (StageActor)
	{
		NPC->AddTickPrerequisiteActor(StageActor.Get());
	}
	GuideNPC = NPC;
	UE_LOG(LogERWFC, Log, TEXT("[Orbital] Spawned guide robot NPC '%s' in Oasis Hall"), *NPC->GetEffectiveNpcId().ToString());
}

bool AOrbitalGameMode::IsFrontEndOpen() const
{
	const UOrbitalFrontEndSubsystem* FrontSub = UOrbitalFrontEndSubsystem::Get(this);
	return FrontSub && FrontSub->IsFrontEndOpen();
}

bool AOrbitalGameMode::IsFrontEndPaused() const
{
	const UOrbitalFrontEndSubsystem* FrontSub = UOrbitalFrontEndSubsystem::Get(this);
	return FrontSub && FrontSub->IsFrontEndPaused();
}

UERHallHUD* AOrbitalGameMode::GetFrontEndScreen() const
{
	const UOrbitalFrontEndSubsystem* FrontSub = UOrbitalFrontEndSubsystem::Get(this);
	return FrontSub ? FrontSub->GetFrontEndScreen() : nullptr;
}

void AOrbitalGameMode::HandleEscapeRequest(AOrbitalPlayerController* PC)
{
	if (UOrbitalFrontEndSubsystem* FrontSub = UOrbitalFrontEndSubsystem::Get(this))
	{
		FrontSub->HandleEscapeRequest(*this, PC);
	}
}

void AOrbitalGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(GuideNPC))
	{
		GuideNPC->Destroy();
		GuideNPC = nullptr;
	}
	if (UOrbitalFrontEndSubsystem* FrontSub = UOrbitalFrontEndSubsystem::Get(this))
	{
		FrontSub->Cleanup();
	}
	Super::EndPlay(EndPlayReason);
}

void AOrbitalGameMode::SpawnOrbitalDrones(int32 Seed)
{
	UWorld* World = GetWorld();
	if (!World || !StageActor)
	{
		return;
	}
	const int32 Pressure = UERRunSubsystem::Get(this) ? UERRunSubsystem::Get(this)->GetPressure() : 0;

	// 按天体类型/标签动态解析，禁止硬编码 BodyIndex 0/1/2/3（遵守 Docs/Architecture.md）
	const FOrbitalBodyRuntime* CalderaBody = nullptr;
	const FOrbitalBodyRuntime* GlacierBody = nullptr;
	for (const FOrbitalBodyRuntime& Body : StageActor->GetBodies())
	{
		if (Body.BodyKind == EOrbitalBodyKind::Planet)
		{
			if (const AOrbitalPlanetActor* Planet = Cast<AOrbitalPlanetActor>(Body.PrimaryActor.Get()))
			{
				if (Planet->bIceWorld) GlacierBody = &Body;
				else if (!CalderaBody) CalderaBody = &Body;
			}
		}
	}
	const FOrbitalBodyRuntime* OasisBody = StageActor->FindBodyByKind(EOrbitalBodyKind::BarrelStation);
	const FOrbitalBodyRuntime* MeridianBody = StageActor->FindBodyByKind(EOrbitalBodyKind::WheelStation);

	auto SpawnBodyDrone = [&](const FOrbitalBodyRuntime* Body, const FVector& PlanetLocalCm, float RoomHalf, EDroneKind Kind, int32 Salt)
	{
		AActor* Host = Body ? Body->Pivot.Get() : nullptr;
		if (!Host) return;
		const FVector WorldPos = Host->GetActorTransform().TransformPosition(PlanetLocalCm);
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ASanctumDrone* Drone = World->SpawnActor<ASanctumDrone>(WorldPos, FRotator::ZeroRotator, Params))
		{
			Drone->InitDrone(Kind, WorldPos, RoomHalf, RoomHalf, INDEX_NONE, Seed ^ Salt, Pressure);
			Drone->SetZeroGMode(true);
			Drone->SetOrbitHost(Host);
			Drone->AddTickPrerequisiteActor(StageActor.Get());
			Drones.Add(Drone);
		}
	};

	SpawnBodyDrone(CalderaBody, FVector(0.f, 0.f, 30500.f), 2200.f, EDroneKind::Concept, 0x5011 + 0 * 97);
	SpawnBodyDrone(OasisBody, FVector(-34000.f, 0.f, 0.f), 2600.f, EDroneKind::SciFi, 0x5011 + 1 * 97);
	SpawnBodyDrone(GlacierBody, FVector(26000.f, 0.f, 6500.f), 2400.f, EDroneKind::Concept, 0x5011 + 2 * 97);
	SpawnBodyDrone(MeridianBody, FVector(-142000.f, 0.f, 7500.f), 2800.f, EDroneKind::SciFi, 0x5011 + 3 * 97);

	// Caldera patrol drones orbiting above the intact borehole (outside terrain in both states).
	if (CalderaBody && CalderaBody->PrimaryZone.IsValid())
	{
		const double Radius = CalderaBody->PrimaryZone->GetSurfaceRadius();
		FVector TangentA, TangentB;
		OrbitalCalderaRift::VentDir.FindBestAxisVectors(TangentA, TangentB);
		SpawnBodyDrone(CalderaBody, OrbitalCalderaRift::VentDir * (Radius + 4800.0) + TangentA * 3200.0, 1800.f, EDroneKind::Concept, 0x51A1);
		SpawnBodyDrone(CalderaBody, OrbitalCalderaRift::VentDir * (Radius + 4800.0) - TangentA * 3200.0, 1800.f, EDroneKind::SciFi, 0x51A2);
	}

	// Glacier B3 patrol drones inside the sunken city plaza and ice plain ruin.
	if (GlacierBody && GlacierBody->PrimaryZone.IsValid())
	{
		const float SurfaceR = GlacierBody->PrimaryZone->GetSurfaceRadius();
		const float GroundR = GlacierBody->PrimaryZone->GetSurfaceRadiusAt(OrbitalGlacierSite::SiteNormal);
		const FTransform Site = OrbitalGlacierSite::Frame(GroundR, SurfaceR);
		SpawnBodyDrone(GlacierBody, Site.TransformPosition({20., 16., 18.}), 1500.f, EDroneKind::Concept, 0x52B1);
		SpawnBodyDrone(GlacierBody, Site.TransformPosition({26., -32., 12.}), 1400.f, EDroneKind::SciFi, 0x52B2);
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
		UWorld* World = GetWorld();
		if (!Body || !Body->Pivot.IsValid() || !World) return;
		Interior = World->SpawnActor<ASanctumEncounter>();
		if (!Interior) return;
		Interior->AttachToActor(Body->Pivot.Get(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		Interior->SetActorRelativeLocation(FOrbitalReliquary::Arrival());
		Interior->Initialize(*this, Box.GetLayout(), ER::Sanctum::FRun(), StageActor, &Box.GetMonolithSpawns());
	}
	if (!Interior)
	{
		if (Box.IsExitOpen()) StageActor->SetReliquaryExitOpen(false);
		return;
	}

	auto* Hero = Cast<AOrbitalCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	bInReliquary = false;
	if (Box.IsReady() && Hero && !Hero->IsPiloting())
	{
		const FVector P = Interior->ToLocal(Hero->GetActorLocation()) + FOrbitalReliquary::Arrival();
		bInReliquary = FOrbitalReliquary::IsInsideCore(P, -KINDA_SMALL_NUMBER);
	}
	if (Box.IsExitOpen() != Interior->IsWon())
	{
		StageActor->SetReliquaryExitOpen(Interior->IsWon());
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
	auto* Hero = PC ? Cast<AOrbitalCharacter>(PC->GetPawn()) : nullptr;
	if (Hero && Hero->IsRidingZipline())
	{
		Hero->DismountZipline(true);
		return true;
	}
	if (Hero && Hero->IsPiloting())
	{
		return Skiff && Hero->TogglePilot(*Skiff);
	}
	if (auto* Room = GetSanctum()) return Room->HandleLayerInteract(PC);
	if (StageActor && StageActor->TryWakeReliquaryBoss()) return true;
	if (StageActor && Hero && StageActor->GetOasisTrialMutable().TryInteractPillar(*Hero, *this)) return true;
	if (StageActor && Hero && Skiff && !Skiff->IsRepaired() && Skiff->CanRepair(*Hero))
	{
		return StageActor->GetOasisTrial().TryRepairSkiff(*Hero, *Skiff);
	}
	if (Hero && Skiff && Hero->TogglePilot(*Skiff)) return true;
	if (StageActor && Hero && StageActor->TryBoardZipline(*Hero)) return true;
	return false;
}

bool AOrbitalGameMode::IsCombatActive() const
{
	return Super::IsCombatActive() && StageActor != nullptr;
}

bool AOrbitalGameMode::HasEngagedEnemy() const
{
	if (HasEngagedDrone())
	{
		return true;
	}
	if (StageActor)
	{
		if (const AOrbitalOasisBoss* OasisBoss = StageActor->GetOasisTrial().GetBoss(); IsValid(OasisBoss) && OasisBoss->IsEnemyEngaged())
		{
			return true;
		}
		if (const AOrbitalSpiderBoss* Boss = StageActor->GetReliquary().GetSpiderBoss(); IsValid(Boss) && Boss->IsEnemyEngaged())
		{
			return true;
		}
	}
	return false;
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
	if (StageActor)
	{
		if (const AOrbitalOasisBoss* OasisBoss = StageActor->GetOasisTrial().GetBoss(); IsValid(OasisBoss) && OasisBoss->IsEnemyEngaged())
		{
			return 0.96f;
		}
		if (const AOrbitalSpiderBoss* Boss = StageActor->GetReliquary().GetSpiderBoss(); IsValid(Boss) && Boss->IsEnemyEngaged())
		{
			return 0.95f;
		}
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
	if (StageActor && StageActor->GetOasisTrial().GetActiveDefensePillar())
	{
		return 0.58f;
	}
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

	AOrbitalCharacter* Hero = PC ? Cast<AOrbitalCharacter>(PC->GetPawn()) : nullptr;
	if (StageActor)
	{
		StageActor->GetOasisTrialMutable().Tick(Dt, *this, Hero);
	}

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
			if (OasisStickDrones.Contains(Drone) && StageActor)
			{
				StageActor->GetOasisTrialMutable().HandleOasisDroneKilled(LastDeadLoc, *this);
			}
		}
		OasisStickDrones.Remove(Drone);
		Drones.RemoveAtSwap(I);
	}
	for (auto It = OasisStickDrones.CreateIterator(); It; ++It)
	{
		if (!It->IsValid()) It.RemoveCurrent();
	}

	if (bKilledAny && DroneKills >= NextDroneRelicKillThreshold)
	{
		NextDroneRelicKillThreshold = (NextDroneRelicKillThreshold < 4) ? 4 : MAX_int32;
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
		if (ASanctumProjectile* Proj = Cast<ASanctumProjectile>(Projectile))
		{
			// Allow player shots inside the 900 m diameter cylinder / open space to reach the Orrery Boss.
			if (Proj->IsFromPlayer() && !GetCombatFrame())
			{
				Proj->SetLifeRemaining(12.f);
			}
		}
	}
}

bool AOrbitalGameMode::TryHitCustomEnemyProjectileTarget(AActor* HitActor, float Damage, AActor* ShooterActor)
{
	if (AOrbitalEnergyPillar* Pillar = Cast<AOrbitalEnergyPillar>(HitActor))
	{
		Pillar->ApplyEnemyProjectileDamage(Damage);
		return true;
	}
	return false;
}

ASanctumDrone* AOrbitalGameMode::SpawnOasisStickDrone(const FVector& WorldPos, const FVector& RoomCenterWorld, float RoomHalf, int32 Seed, int32 Pressure)
{
	UWorld* World = GetWorld();
	if (!World || !StageActor) return nullptr;
	const FOrbitalBodyRuntime* Oasis = StageActor->FindBodyByKind(EOrbitalBodyKind::BarrelStation);
	AActor* Host = Oasis ? Oasis->Pivot.Get() : nullptr;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ASanctumDrone* Drone = World->SpawnActor<ASanctumDrone>(WorldPos, FRotator::ZeroRotator, Params);
	if (!Drone) return nullptr;
	Drone->InitDrone(EDroneKind::Concept, RoomCenterWorld, RoomHalf, RoomHalf, INDEX_NONE, Seed, Pressure);
	Drone->SetZeroGMode(true);
	if (Host)
	{
		Drone->SetOrbitHost(Host);
	}
	Drone->AddTickPrerequisiteActor(StageActor.Get());
	Drones.Add(Drone);
	OasisStickDrones.Add(Drone);
	return Drone;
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
	return StageActor && StageActor->TryHitTargetCoreInRestFrame(
		Start, End, Radius, Damage, ShooterActor, ProjectileActor, MaxFraction);
}

void AOrbitalGameMode::DestroyAllDrones()
{
	for (const TObjectPtr<ASanctumDrone>& DronePtr : Drones)
	{
		if (ASanctumDrone* Drone = DronePtr.Get(); IsValid(Drone))
		{
			Drone->Destroy();
		}
	}
	OasisStickDrones.Reset();
	Drones.Reset();
}

bool AOrbitalGameMode::HasEngagedDrone() const
{
	for (const TObjectPtr<ASanctumDrone>& DronePtr : Drones)
	{
		if (const ASanctumDrone* Drone = DronePtr.Get(); IsValid(Drone))
		{
			if (!Drone->IsDead() && Drone->IsEngaged())
			{
				return true;
			}
		}
	}
	return false;
}

void AOrbitalGameMode::GatherCombatEnemies(TArray<AActor*>& OutEnemies) const
{
	if (const ASanctumEncounter* Room = GetSanctum())
	{
		for (const TObjectPtr<ASanctumDrone>& DronePtr : Room->GetRoomDrones())
		{
			if (IsValid(DronePtr))
			{
				OutEnemies.Add(DronePtr.Get());
			}
		}
		return;
	}
	if (StageActor)
	{
		if (AOrbitalOasisBoss* OasisBoss = StageActor->GetOasisTrial().GetBoss(); OasisBoss && OasisBoss->IsEnemyEngaged())
		{
			OutEnemies.Add(OasisBoss);
		}
		if (AOrbitalSpiderBoss* Boss = StageActor->GetReliquary().GetSpiderBoss(); Boss && Boss->IsEnemyEngaged())
		{
			OutEnemies.Add(Boss);
		}
	}
	for (const TObjectPtr<ASanctumDrone>& DronePtr : Drones)
	{
		if (IsValid(DronePtr))
		{
			OutEnemies.Add(DronePtr.Get());
		}
	}
}

bool AOrbitalGameMode::HasCustomGravityEnvironment() const
{
	const UOrbitalGravitySubsystem* GravSub = UOrbitalGravitySubsystem::Get(GetWorld());
	return GravSub && !GravSub->GetRegisteredZones().IsEmpty();
}

bool AOrbitalGameMode::SampleCustomGravityAt(const FVector& WorldPoint, FVector& OutGravityDir, float& OutGravityScale, AActor*& OutAttachHost) const
{
	OutAttachHost = nullptr;
	const UOrbitalGravitySubsystem* GravSub = UOrbitalGravitySubsystem::Get(GetWorld());
	if (!GravSub)
	{
		return false;
	}
	FOrbitalGravitySample Sample;
	if (!GravSub->SampleGravity(WorldPoint, Sample) || !Sample.bHasGravity)
	{
		return false;
	}
	OutGravityDir = Sample.GravityDir;
	OutGravityScale = Sample.GravityScale;
	if (Sample.SourceZone.IsValid())
	{
		OutAttachHost = Sample.SourceZone->GetAttachParentActor();
	}
	return true;
}

AActor* AOrbitalGameMode::ResolveImpactVFXFrame(const FHitResult& Hit, FVector& InOutVelocity) const
{
	if (!StageActor) return nullptr;
	// A surface can sit outside its gravity zone or inside an overlapping capture volume.
	const FOrbitalBodyRuntime* Body = StageActor->FindBodyForActor(Hit.GetActor());
	if (!Body)
	{
		bool bCoRotate = false;
		const int32 Index = StageActor->FindReferenceBody(Hit.ImpactPoint, INDEX_NONE, bCoRotate);
		Body = StageActor->GetBody(Index);
	}
	if (!Body || !Body->Pivot.IsValid()) return nullptr;
	InOutVelocity -= Body->GetVelocityAtPoint(Hit.ImpactPoint, true);
	return Body->Pivot.Get();
}

AActor* AOrbitalGameMode::FindOrbitHostForLocation(const FVector& WorldPoint) const
{
	if (!StageActor)
	{
		return nullptr;
	}
	bool bCoRotate = false;
	const int32 BodyIdx = StageActor->FindReferenceBody(WorldPoint, INDEX_NONE, bCoRotate);
	return StageActor->GetBodyHostActor(BodyIdx);
}

bool AOrbitalGameMode::TryHitEncounterProjectileTarget(AActor* CombatFrame, const FVector& Start, const FVector& End, float Damage)
{
	if (ASanctumEncounter* Trial = GetSanctum(); Trial && GetCombatFrame() == CombatFrame)
	{
		return Trial->TryHitTrialCore(Start, End, FMath::Max(1, FMath::RoundToInt(Damage / 12.f)));
	}
	return false;
}

AActor* AOrbitalGameMode::ResolveActorCombatFrame(const AActor* HitActor) const
{
	if (const ASanctumEncounter* Room = HitActor ? Cast<ASanctumEncounter>(HitActor->GetOwner()) : nullptr)
	{
		return Room->GetAttachParentActor() ? const_cast<ASanctumEncounter*>(Room) : nullptr;
	}
	return nullptr;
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
