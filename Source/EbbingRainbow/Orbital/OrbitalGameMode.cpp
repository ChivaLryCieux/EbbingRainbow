#include "Orbital/OrbitalGameMode.h"
#include "Campaign/ERLayerGameModeBase.h"
#include "Campaign/ERModalInputSubsystem.h"
#include "Campaign/ERHealthComponent.h"
#include "Campaign/ERInventorySubsystem.h"
#include "Campaign/ERNPCActor.h"
#include "Campaign/ERRunSubsystem.h"
#include "Orbital/OrbitalCharacter.h"
#include "Orbital/OrbitalCalderaFracture.h"
#include "Orbital/OrbitalCalderaRift.h"
#include "Orbital/OrbitalGlacierSite.h"
#include "Orbital/OrbitalGravitySubsystem.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Orbital/OrbitalHabitat.h"
#include "Orbital/OrbitalOasisHall.h"
#include "Orbital/OrbitalHUD.h"
#include "Orbital/OrbitalJetpackComponent.h"
#include "Orbital/OrbitalMovementComponent.h"
#include "Orbital/OrbitalOasisGameplay.h"
#include "Orbital/OrbitalPlayerController.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "Orbital/OrbitalSpiderBoss.h"
#include "Orbital/OrbitalSkiff.h"
#include "Orbital/OrbitalSolarSystem.h"
#include "Campaign/ERProjectile.h"
#include "Audio/ERCombatAudio.h"
#include "UI/Common/ERUITheme.h"
#include "UI/FrontEnd/ERHallHUD.h"
#include "Sanctum/SanctumEncounter.h"
#include "Sanctum/SanctumEnemy.h"
#include "Campaign/ERRelicDrop.h"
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
	else
	{
		ShowFrontEnd(PC, false);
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

void AOrbitalGameMode::ShowFrontEnd(APlayerController* PC, bool bFromPause)
{
	if (!PC)
	{
		return;
	}
	if (!FrontEndScreen)
	{
		TSubclassOf<UUserWidget> WidgetClass = UERHallHUD::StaticClass();
		if (const UERUISettings* UISettings = UERUISettings::Get())
		{
			if (!UISettings->HallHUDWidgetClass.IsNull())
			{
				if (UClass* Loaded = UISettings->HallHUDWidgetClass.LoadSynchronous())
				{
					WidgetClass = Loaded;
				}
			}
		}
		FrontEndScreen = CreateWidget<UERHallHUD>(PC, WidgetClass);
		if (!FrontEndScreen)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Failed to create Hall front-end widget; entering gameplay directly"));
			bEntered = true;
			PauseMovement(false);
			if (AERLayerPlayerController* LayerPC = Cast<AERLayerPlayerController>(PC))
			{
				LayerPC->SetGameplayInputMode();
			}
			return;
		}
		FrontEndScreen->SetLayerFrontEndMode(true);
		FrontEndScreen->OnEnterRequested.AddUObject(this, &AOrbitalGameMode::EnterOrbitalFromFrontEnd);
#if !UE_BUILD_SHIPPING
		{
			TArray<UERHallHUD::FERFrontEndDebugAction> DebugActions;

			// 1. Toggle God Mode (invincibility and unlimited suit fuel)
			{
				UERHallHUD::FERFrontEndDebugAction Act;
				Act.Id = TEXT("ToggleGodMode");
				Act.LabelProvider = [this]() -> FText
				{
					const UERRunSubsystem* RunSub = UERRunSubsystem::Get(this);
					return (RunSub && RunSub->IsGodMode()) ? INVTEXT("关闭无敌与无限体力") : INVTEXT("开启无敌与无限体力");
				};
				Act.ActiveProvider = [this]() -> bool
				{
					const UERRunSubsystem* RunSub = UERRunSubsystem::Get(this);
					return RunSub && RunSub->IsGodMode();
				};
				Act.Action = [this]()
				{
					if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
					{
						const bool bNext = !RunSub->IsGodMode();
						RunSub->SetGodMode(bNext);
						if (bNext)
						{
							// The pause menu stops the normal jetpack update.
							if (auto* Hero = Cast<AOrbitalCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
							{
								if (auto* Jet = Hero->GetJetpackComponent()) Jet->ResetFuel();
							}
						}
						UE_LOG(LogERWFC, Log, TEXT("[Orbital] Debug GodMode -> %s"), bNext ? TEXT("ON") : TEXT("OFF"));
					}
				};
				DebugActions.Add(MoveTemp(Act));
			}

			// 2. Summon Oasis Orrery Boss
			{
				UERHallHUD::FERFrontEndDebugAction Act;
				Act.Id = TEXT("SummonOasisBoss");
				Act.LabelProvider = []() { return INVTEXT("召唤生态筒 Boss"); };
				Act.ActiveProvider = [this]() -> bool
				{
					const AOrbitalOasisBoss* Boss = StageActor ? StageActor->GetOasisTrial().GetBoss() : nullptr;
					return IsValid(Boss) && Boss->IsEnemyEngaged();
				};
				Act.Action = [this]()
				{
					if (StageActor)
					{
						StageActor->GetOasisTrialMutable().ForceSummonBoss(this);
						EnterOrbitalFromFrontEnd();
					}
				};
				DebugActions.Add(MoveTemp(Act));
			}

			// 3. Complete Oasis Trial (activate all 12 pillars, defeat Boss, open door, stop spawning)
			{
				UERHallHUD::FERFrontEndDebugAction Act;
				Act.Id = TEXT("CompleteOasisTrial");
				Act.LabelProvider = [this]() -> FText
				{
					return (StageActor && StageActor->GetOasisTrial().IsComplete())
						? INVTEXT("生态筒已通过")
						: INVTEXT("直接通过生态筒");
				};
				Act.ActiveProvider = [this]() -> bool
				{
					return StageActor && StageActor->GetOasisTrial().IsComplete();
				};
				Act.Action = [this]()
				{
					if (StageActor)
					{
						StageActor->GetOasisTrialMutable().ForceCompleteTrial(this);
						EnterOrbitalFromFrontEnd();
					}
				};
				DebugActions.Add(MoveTemp(Act));
			}

			// 4. Repair Skiff immediately
			{
				UERHallHUD::FERFrontEndDebugAction Act;
				Act.Id = TEXT("RepairSkiff");
				Act.LabelProvider = [this]() -> FText
				{
					return (Skiff && Skiff->IsRepaired()) ? INVTEXT("飞船已修复") : INVTEXT("直接修复飞船");
				};
				Act.ActiveProvider = [this]() -> bool
				{
					return Skiff && Skiff->IsRepaired();
				};
				Act.Action = [this]()
				{
					if (Skiff)
					{
						Skiff->SetRepaired(true);
						if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
						{
							Audio->PlaySFX2D(ESanctumSFX::DoorUnlock, 0.95f, 1.08f);
						}
						UE_LOG(LogERWFC, Log, TEXT("[Orbital] Debug RepairSkiff -> repaired"));
						EnterOrbitalFromFrontEnd();
					}
				};
				DebugActions.Add(MoveTemp(Act));
			}

			// 5. Toggle Caldera borehole detonation / intact reset
			{
				UERHallHUD::FERFrontEndDebugAction Act;
				Act.Id = TEXT("ToggleCalderaShatter");
				Act.LabelProvider = [this]() -> FText
				{
					const UOrbitalCalderaFractureComponent* Frac = StageActor ? StageActor->GetCalderaFracture() : nullptr;
					return (Frac && Frac->GetState() != ECalderaFractureState::Intact)
						? INVTEXT("复原赤砾星")
						: INVTEXT("引爆赤砾星");
				};
				Act.ActiveProvider = [this]() -> bool
				{
					const UOrbitalCalderaFractureComponent* Frac = StageActor ? StageActor->GetCalderaFracture() : nullptr;
					return Frac && Frac->GetState() == ECalderaFractureState::Shattered;
				};
				Act.Action = [this]()
				{
					if (UOrbitalCalderaFractureComponent* Frac = StageActor ? StageActor->GetCalderaFracture() : nullptr)
					{
						if (Frac->GetState() == ECalderaFractureState::Intact)
						{
							Frac->TriggerDetonation(nullptr, false);
						}
						else
						{
							Frac->ResetToIntact();
						}
						EnterOrbitalFromFrontEnd();
					}
				};
				DebugActions.Add(MoveTemp(Act));
			}

			FrontEndScreen->SetDebugActions(MoveTemp(DebugActions));
		}
#endif
		FrontEndScreen->AddToViewport(50);
	}

	bFrontEndOpen = true;
	bFrontEndPaused = bFromPause;
	bEntered = false;
	FrontEndScreen->SetVisibility(ESlateVisibility::Visible);
	FrontEndScreen->ShowTitleMenu();
#if !UE_BUILD_SHIPPING
	FrontEndScreen->SetDebugPanelVisible(bFromPause);
#endif
	if (AOrbitalPlayerController* OrbPC = Cast<AOrbitalPlayerController>(PC))
	{
		OrbPC->UnregisterCombatInputs();
		// SetFrontEndInputMode 内部只调用一次 SetMovementPaused(true)：
		// SetIgnoreMoveInput / SetIgnoreLookInput 是计数，重复调用会令进入后仍被忽略。
		OrbPC->SetFrontEndInputMode();
	}
	else if (AERLayerPlayerController* LayerPC = Cast<AERLayerPlayerController>(PC))
	{
		LayerPC->UnregisterCombatInputs();
		LayerPC->SetLoadingInputMode(FrontEndScreen);
	}
	else
	{
		PauseMovement(true);
	}
	// 开局标题不暂停世界，让生态筒流送与轨道在背景里继续预热；Esc 暂停菜单才真正冻结合成时间。
	if (bFromPause)
	{
		UGameplayStatics::SetGamePaused(this, true);
	}
}

void AOrbitalGameMode::EnterOrbitalFromFrontEnd()
{
	if (!bFrontEndOpen)
	{
		return;
	}
	bFrontEndOpen = false;
	bFrontEndPaused = false;
	if (UGameplayStatics::IsGamePaused(this))
	{
		UGameplayStatics::SetGamePaused(this, false);
	}
	if (FrontEndScreen)
	{
		FrontEndScreen->SetVisibility(ESlateVisibility::Collapsed);
	}
	bEntered = true;
	PauseMovement(false);
	if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		if (AERLayerPlayerController* LayerPC = Cast<AERLayerPlayerController>(PC))
		{
			// 彻底清掉前端期间可能残留的 ignore 计数，确保 WASD 与视角立即生效。
			LayerPC->ResetIgnoreMoveInput();
			LayerPC->ResetIgnoreLookInput();
			LayerPC->RegisterCombatInputs();
			LayerPC->SetGameplayInputMode();
		}
	}
}

void AOrbitalGameMode::HandleEscapeRequest(AOrbitalPlayerController* PC)
{
	if (bFrontEndOpen)
	{
		if (FrontEndScreen && FrontEndScreen->IsSettingsPanelOpen())
		{
			// Esc 先关闭设置界面，再关闭暂停前端。
			FrontEndScreen->CloseSettingsPanel();
			return;
		}
		if (bFrontEndPaused)
		{
			// 暂停界面再按 Esc = 继续游戏。
			EnterOrbitalFromFrontEnd();
		}
		return;
	}
	if (UERModalInputSubsystem* ModalSub = UERModalInputSubsystem::Get(this))
	{
		if (ModalSub->HandleEscape(*this, PC) || ModalSub->WasEscapeConsumedThisFrame(this))
		{
			return;
		}
	}
	if (!bEntered || bLayerWon || IsPlayerDead() || IsRewardOpen() || IsWeaponStationOpen() || IsInventoryOpen() || IsDialogueOpen())
	{
		return;
	}
	ShowFrontEnd(PC, true);
}

void AOrbitalGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(GuideNPC))
	{
		GuideNPC->Destroy();
		GuideNPC = nullptr;
	}
	if (FrontEndScreen)
	{
		FrontEndScreen->RemoveFromParent();
		FrontEndScreen = nullptr;
	}
	bFrontEndOpen = false;
	if (bFrontEndPaused)
	{
		bFrontEndPaused = false;
		if (UWorld* World = GetWorld(); World && World->IsPaused())
		{
			UGameplayStatics::SetGamePaused(this, false);
		}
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
		{ 2, FVector(26000.f, 0.f, 6500.f), 2400.f, EDroneKind::Concept },      // Orbit 3: keep the full patrol below the low-tide shell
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

	auto SpawnSiteDrone = [&](int32 BodyIndex, const FVector& PlanetLocalCm, float RoomHalf, EDroneKind Kind, int32 Salt)
	{
		const FOrbitalBodyRuntime* Body = StageActor->GetBody(BodyIndex);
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

	// Caldera patrol drones orbiting above the intact borehole (outside terrain in both states).
	if (const FOrbitalBodyRuntime* Caldera = StageActor->GetBody(0); Caldera && Caldera->PrimaryZone.IsValid())
	{
		const double Radius = Caldera->PrimaryZone->GetSurfaceRadius();
		FVector TangentA, TangentB;
		OrbitalCalderaRift::VentDir.FindBestAxisVectors(TangentA, TangentB);
		SpawnSiteDrone(0, OrbitalCalderaRift::VentDir * (Radius + 4800.0) + TangentA * 3200.0, 1800.f, EDroneKind::Concept, 0x51A1);
		SpawnSiteDrone(0, OrbitalCalderaRift::VentDir * (Radius + 4800.0) - TangentA * 3200.0, 1800.f, EDroneKind::SciFi, 0x51A2);
	}

	// Glacier B3 patrol drones inside the sunken city plaza and ice plain ruin.
	if (const FOrbitalBodyRuntime* Glacier = StageActor->GetBody(2); Glacier && Glacier->PrimaryZone.IsValid())
	{
		const float SurfaceR = Glacier->PrimaryZone->GetSurfaceRadius();
		const float GroundR = Glacier->PrimaryZone->GetSurfaceRadiusAt(OrbitalGlacierSite::SiteNormal);
		const FTransform Site = OrbitalGlacierSite::Frame(GroundR, SurfaceR);
		SpawnSiteDrone(2, Site.TransformPosition({20., 16., 18.}), 1500.f, EDroneKind::Concept, 0x52B1);
		SpawnSiteDrone(2, Site.TransformPosition({26., -32., 12.}), 1400.f, EDroneKind::SciFi, 0x52B2);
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
		if (ASanctumDrone* Drone = DronePtr.Get())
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
	if (!Body || !Body->Pivot) return nullptr;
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
