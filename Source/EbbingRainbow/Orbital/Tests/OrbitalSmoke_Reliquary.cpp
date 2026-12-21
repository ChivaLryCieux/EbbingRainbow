#include "Campaign/Tests/ERSmokeDriverSubsystem.h"

#if !UE_BUILD_SHIPPING
#include "Campaign/ERHealthComponent.h"
#include "Campaign/ERProjectilePoolSubsystem.h"
#include "Sanctum/SanctumEncounter.h"
#include "Campaign/ERRunSubsystem.h"
#include "Camera/CameraComponent.h"
#include "Core/ERLog.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PostProcessVolume.h"
#include "EngineUtils.h"
#include "Components/PointLightComponent.h"
#include "Components/ArrowComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Orbital/OrbitalOasisAtmosphere.h"
#include "Components/LocalFogVolumeComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/InstancedSkinnedMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/Material.h"
#include "ProceduralMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Orbital/OrbitalCharacter.h"
#include "Orbital/OrbitalCalderaRift.h"
#include "Orbital/OrbitalDetailGrid.h"
#include "Misc/CommandLine.h"
#include "Orbital/OrbitalGameMode.h"
#include "Orbital/OrbitalGravitySubsystem.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Orbital/OrbitalHabitat.h"
#include "Orbital/OrbitalOasisHall.h"
#include "Kismet/GameplayStatics.h"
#include "Orbital/OrbitalMeadowStreamer.h"
#include "Orbital/OrbitalMovementComponent.h"
#include "Orbital/OrbitalPlayerController.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "Orbital/OrbitalSkiff.h"
#include "Orbital/OrbitalSolarSystem.h"
#include "Sanctum/SanctumEnemy.h"
#include "Campaign/ERRelicDrop.h"
#include "Sanctum/SanctumRifle.h"
#include "UI/FrontEnd/ERHallHUD.h"

#include "Orbital/Tests/OrbitalSmokeInternal.h"

void UERSmokeDriverSubsystem::TickOrbitalReliquarySmoke(
	UWorld* World,
	AOrbitalGameMode* GM,
	AOrbitalStageActor* StageActor,
	AOrbitalCharacter* Hero,
	UOrbitalMovementComponent* Move,
	APlayerController* PC,
	float DeltaSeconds)
{
	using namespace ER::OrbitalSmoke;
	const auto Key = [PC](const FKey& K, bool bDown)
	{
		PC->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), K,
			bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
	};
	auto Fail = [&](const FString& Reason)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Smoke FAIL phase=%d: %s"), SmokePhase, *Reason);
		bOrbitalSmokeActive = false;
		UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, true);
	};
	switch (SmokePhase)
	{
	case 30:
	{
		if (!StageActor->GetReliquary().IsReady() || !Move->IsMovingOnGround()) break;
		const auto& Cube = *StageActor->GetBody(4);
		if (Hero->GetActiveZone() != Cube.PrimaryZone.Get())
		{
			Fail(TEXT("Missing artificial gravity on the landing pad"));
			return;
		}
		const int32 Seed = StageActor->GetReliquary().GetLayout().Seed == 10 ? 3 : 10;
		if (!StageActor->RequestReliquaryLayout(Seed) || StageActor->GetReliquary().IsReady() ||
			StageActor->RequestReliquaryLayout(Seed+1))
		{
			Fail(TEXT("Reliquary dock reset failed to lock the interior"));
			return;
		}
		FHitResult DoorHit;
		if (!World->LineTraceSingleByChannel(DoorHit, Cube.CurrTransform.TransformPosition({-30000.,0.,-4200.}),
			Cube.CurrTransform.TransformPosition({-28000.,0.,-4200.}), ECC_Pawn))
		{
			Fail(TEXT("Reliquary reset left the threshold open"));
			return;
		}
		SmokePhase = Seed == 10 ? 35 : 36;
		SmokePhaseTime = 0.f;
		return;
	}
	case 35:
	case 36:
	{
		const auto& Cube = *StageActor->GetBody(4);
		const auto& Interior = StageActor->GetReliquary();
		const int32 Expected = SmokePhase == 35 ? 10 : 3;
		if (!Interior.IsReady()) break;
		if (!(Interior.GetLayout() == ER::Sanctum::Generate(Expected)) ||
			Interior.ResidentSections() != Interior.GetLayout().Rooms.Num() + 1 ||
			Hero->GetActiveZone() != Cube.PrimaryZone.Get() || !Move->IsMovingOnGround() ||
			StageActor->GetShatteredCount() != 1 || StageActor->GetTotalTargetCount() != 9)
		{
			Fail(TEXT("Reliquary reset lost layout, deck or campaign progress"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary reseed PASS seed=%d, dock and beacons preserved"), Expected);
		// Start outside the arrival room's collision range. Then approach the
		// threshold and exercise both directions with normal character movement.
		Hero->SetActorLocation(Cube.CurrTransform.TransformPosition({-26800.,0.,-4220.}),
			false, nullptr, ETeleportType::TeleportPhysics);
		Move->StopMovementImmediately();
		Hero->RefreshOrbitalFrameAfterTeleport();
		SmokePhase = 34;
		SmokePhaseTime = 0.f;
		return;
	}
	case 34:
	{
		const FOrbitalBodyRuntime& Cube = *StageActor->GetBody(4);
		const FOrbitalReliquary& Interior = StageActor->GetReliquary();
		if (SmokePhaseTime < .6f || !Interior.IsReady()) break;
		if (!CheckReliquaryMaterials(*StageActor))
		{
			Fail(TEXT("Reliquary interior still uses world-projected materials"));
			return;
		}
		const auto& Plan = Interior.GetLayout();
		const FTransform& T = Cube.CurrTransform;
		const FVector Origin = FOrbitalReliquary::Arrival();
		const FVector P = T.InverseTransformPosition(Hero->GetActorLocation());
		bool bRotate = false;
		FOrbitalGravitySample Field;
		if (!Plan.Check() || !Move->IsMovingOnGround() || Hero->GetActiveZone() != Cube.PrimaryZone.Get() ||
			Hero->GetReferenceBodyIndex() != Cube.BodyIndex || FMath::Abs(P.X+26800.) > 25. ||
			StageActor->FindReferenceBody(T.TransformPosition({-41000,0,0}), INDEX_NONE, bRotate, &Field) != Cube.BodyIndex ||
			bRotate || Field.bHasGravity)
		{
			Fail(FString::Printf(TEXT("Reliquary frame, plan or gravity mismatch %s"), *P.ToCompactString()));
			return;
		}
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(ReliquaryRoute), false, Hero);
		auto Blocked = [&](FVector A, FVector B, FCollisionShape Shape)
		{
			FHitResult Hit;
			return World->SweepSingleByChannel(Hit, T.TransformPosition(A), T.TransformPosition(B),
				T.GetRotation(), ECC_Pawn, Shape, Query);
		};
		const FCollisionShape Capsule = FCollisionShape::MakeCapsule(Hero->GetSimpleCollisionRadius(), Hero->GetSimpleCollisionHalfHeight());
		const FVector Waist(0, 0, 125);
		if (Blocked({-43000,0,0}, {-31000,0,0}, FCollisionShape::MakeBox(FVector(500,720,250))) ||
			!Blocked({-43000,6500,0}, {-36000,6500,0}, Capsule) ||
			!Blocked({-31000,0,0}, {-27000,0,0}, Capsule) ||
			Blocked({-34600,0,-4275}, Origin + Waist, Capsule))
		{
			Fail(TEXT("Reliquary inlet, hull, bulkhead or Arrival passage invalid"));
			return;
		}
		for (const FIntPoint& E : Plan.Links)
		{
			const auto& A = Plan.Rooms[E.X];
			const auto& B = Plan.Rooms[E.Y];
			const FVector Dir = (B.Center()-A.Center()).GetSafeNormal();
			const FVector Start = Origin + A.Center() + Dir*(A.Half-100) + Waist;
			const FVector End = Origin + B.Center() - Dir*(B.Half-100) + Waist;
			const FVector Center = (Start+End)*.5;
			const bool bLocked = E.X == Plan.Exit || E.Y == Plan.Exit;
			const bool bBlocked = Blocked(Start, End, Capsule);
			if (bBlocked != bLocked || !Blocked(Center, Center-FVector(0,0,190), Capsule) ||
				!Blocked(Center, Center+FVector(0,0,510), Capsule))
			{
				Fail(FString::Printf(TEXT("Reliquary corridor %d -> %d locked=%d blocked=%d"), E.X, E.Y, bLocked, bBlocked));
				return;
			}
		}
		SmokePhase = 31;
		SmokePhaseTime = 0.f;
		return;
	}
	case 31:
	case 32:
	{
		const auto& Cube = *StageActor->GetBody(4);
		const FVector Local = Cube.CurrTransform.InverseTransformPosition(Hero->GetActorLocation());
		const bool bEnter = SmokePhase == 31;
		if (bEnter ? Local.X < -25400 : Local.X > -26700)
		{
			Hero->AddMovementInput(Cube.CurrTransform.GetUnitAxis(EAxis::X), bEnter ? 1.f : -1.f, true);
			break;
		}
		if (!Move->IsMovingOnGround() || Hero->GetActiveZone() != Cube.PrimaryZone.Get())
		{
			Fail(TEXT("Lost Reliquary deck while walking through threshold"));
			return;
		}
		Move->StopMovementImmediately();
		if (bEnter && (StageActor->RequestReliquaryLayout(17) || !StageActor->GetReliquary().IsReady()))
		{
			Fail(TEXT("Reliquary accepted a reset inside Arrival"));
			return;
		}
		auto* Room = GM->GetSanctum();
		if (!Room || Room->Run.Seals || Room->Run.Pressure || Room->Door->GetCollisionEnabled() == ECollisionEnabled::NoCollision)
		{
			Fail(TEXT("Missing fresh embedded floor or locked gate"));
			return;
		}
		const int32 ExpectedMonoliths = ExpectedFloatingMonoliths(Room->Floor);
		if (!ExpectedMonoliths || Room->GetMonoliths().Num() != ExpectedMonoliths ||
			CountMonolithMeshes(Room) != ExpectedMonoliths * 7)
		{
			Fail(FString::Printf(TEXT("Embedded floor monoliths expected=%d mains=%d meshes=%d"),
				ExpectedMonoliths, Room->GetMonoliths().Num(), CountMonolithMeshes(Room)));
			return;
		}
		for (const TObjectPtr<UStaticMeshComponent>& MonoPtr : Room->GetMonoliths())
		{
			const UStaticMeshComponent* Mono = MonoPtr.Get();
			const int32 RoomIndex = Mono ? Room->Floor.Locate(Room->ToLocal(Mono->GetComponentLocation())) : INDEX_NONE;
			if (!Room->Floor.Rooms.IsValidIndex(RoomIndex))
			{
				Fail(TEXT("Embedded floor monolith is outside the generated rooms"));
				return;
			}
		}
		if (!bEnter)
		{
			const int32 Id = Room->Floor.Rooms.IndexOfByPredicate([](const ER::Sanctum::FRoom& R)
			{
				return R.Role == ER::Sanctum::ERole::Seal;
			});
			Hero->SetActorLocation(Room->TrialKeys[Id]->GetComponentLocation(), false, nullptr, ETeleportType::TeleportPhysics);
			Hero->RefreshOrbitalFrameAfterTeleport();
		}
		SmokePhase = bEnter ? 32 : 37;
		SmokePhaseTime = 0.f;
		return;
	}
	case 37:
	case 39:
	{
		if (SmokePhaseTime < .15f) break;
		auto* Room = GM->GetSanctum();
		if (!Room || Room->Current < 0 || !GM->HandleLayerInteract(PC) || Room->Active != Room->Current)
		{
			Fail(TEXT("Cannot take trial key inside moving room"));
			return;
		}
		ASanctumDrone* Guard = nullptr;
		for (auto& D : Room->Drones)
			if (IsValid(D) && !D->IsHidden() && D->GetRoomIndex() == Room->Current) Guard = D;
		if (!Guard || Guard->IsZeroGMode() || GM->GetDrones().Contains(Guard))
		{
			Fail(TEXT("Room guards missing or mixed into space roster"));
			return;
		}
		Guard->ApplyDroneDamage(10000.f, FVector::UpVector);
		if (!Guard->IsDead()) { Fail(TEXT("Room guard damage")); return; }
		++SmokePhase;
		SmokePhaseTime = 0.f;
		return;
	}
	case 38:
	case 40:
	{
		if (SmokePhaseTime < .2f) break;
		auto* Room = GM->GetSanctum();
		auto* Pool = UERProjectilePoolSubsystem::Get(World);
		const auto* Stats = UERRunSubsystem::Get(World);
		if (!Room || !Pool || !Stats || !Room->IsTrialActive()) { Fail(TEXT("Trial unavailable")); return; }
		for (int32 J = 0; J < Room->Integrity.Num(); ++J)
		{
			const FVector C = Room->Cores[J]->GetComponentLocation();
			auto* Shot = Pool->AcquireProjectile(C, FRotator::ZeroRotator, Hero);
			Shot->InitProjectile(Hero, true, FVector(6800,0,0), 1200.f, 8.f, FLinearColor::White, 1.f, FVector(.1), 1.f);
			if (Shot->GetAttachParentActor() != Room) { Fail(TEXT("Shot not in room frame")); return; }
			Shot->Tick(.01f);
			if (Room->Integrity[J] > 0 || Shot->IsPoolActive() || Shot->GetAttachParentActor())
			{
				Fail(TEXT("Core hit or recycled projectile frame invalid"));
				return;
			}
		}
		if (Room->IsTrialActive() || Room->Run.Seals != 1 || Room->Door->GetCollisionEnabled() != ECollisionEnabled::NoCollision ||
			Stats->GetPressure() != 0 || GM->IsLayerWon() || GM->GetOrbitalDroneKills() != 0 ||
			StageActor->GetShatteredCount() != 1 || StageActor->GetTotalTargetCount() != 9)
		{
			Fail(TEXT("Trial completion leaked into orbital campaign"));
			return;
		}
		if (SmokePhase == 38)
		{
			Hero->SetActorLocation(Room->ToWorld({-11000,0,170}), false, nullptr, ETeleportType::TeleportPhysics);
			SmokePhase = 41;
		}
		else
		{
			if (!Room->Run.bWon || Room->Run.Pressure != 2) { Fail(TEXT("Local victory missing")); return; }
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary combat PASS guards, keys, core shots, seal, gate, loot, local victory"));
			Hero->RecallToStartBay();
			SmokePhase = 33;
		}
		Move->StopMovementImmediately();
		Hero->RefreshOrbitalFrameAfterTeleport();
		SmokePhaseTime = 0.f;
		return;
	}
	case 41:
	case 42:
	case 44:
	{
		if (SmokePhaseTime < .2f) break;
		auto* Room = GM->Interior.Get();
		auto* Drop = GM->GetRelicDrops().IsEmpty() ? nullptr : GM->GetRelicDrops().Last().Get();
		if (!Room || !Drop || Drop->GetOwner() != Room || Room->Run.Seals != 1)
		{
			Fail(TEXT("Lost trial loot or seal when leaving the floor"));
			return;
		}
		if (SmokePhase == 41)
		{
			if (GM->GetSanctum() || Room->AwakeRooms || Drop->GetAttachParentActor() != Room || !Drop->IsHidden())
			{
				Fail(TEXT("Guards or drop still active on dock"));
				return;
			}
			Hero->SetActorLocation(Drop->GetActorLocation() + FVector(0,0,145), false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			Hero->RefreshOrbitalFrameAfterTeleport();
			SmokePhase = 42;
			SmokePhaseTime = 0.f;
			return;
		}
		if (GM->GetSanctum() != Room || Drop->IsHidden() || Drop->GetAttachParentActor() || !Room->AwakeRooms)
		{
			Fail(TEXT("Room did not resume on return"));
			return;
		}
		if (SmokePhase == 42)
		{
			if (FVector::Dist2D(Drop->GetActorLocation(), Hero->GetActorLocation()) > 180.)
			{
				Fail(TEXT("Resumed drop inherited deck velocity"));
				return;
			}
			SmokePhase = 44;
			SmokePhaseTime = 0.f;
			return;
		}
		if (SmokePhaseTime < 2.f) break;
		// The random impulse and bounce can legitimately put the cube beyond
		// the 290 cm pickup radius. Check for drift before approaching it.
		if (FVector::Dist2D(Drop->GetActorLocation(), Hero->GetActorLocation()) > 650. ||
			Room->ToLocal(Drop->GetActorLocation()).Z < -700.)
		{
			Fail(TEXT("Loot escaped the room after landing"));
			return;
		}
		Hero->SetActorLocation(Drop->GetActorLocation() + FVector(0,0,125), false, nullptr, ETeleportType::TeleportPhysics);
		auto* Pool = UERProjectilePoolSubsystem::Get(World);
		const auto* Stats = UERRunSubsystem::Get(World);
		auto* External = Pool->AcquireProjectile(Hero->GetActorLocation(), FRotator::ZeroRotator, GM->GetDrones()[0]);
		External->InitProjectile(GM->GetDrones()[0], false, FVector(0,0,1), 1.f, 5.f, FLinearColor::White, 1.f, FVector(.1), 1.f);
		Room->SpawnCoreOrb(Hero->GetActorLocation(), FVector::UpVector, 1200, 20, 9);
		const int32 Before = Stats->GetHaste();
		if (GM->FindNearestRelicDrop(Hero) != Drop)
		{
			Fail(FString::Printf(TEXT("Pickup after resume player=%s drop=%s velocity=%s local=%d"),
				*Room->ToLocal(Hero->GetActorLocation()).ToCompactString(),
				*Room->ToLocal(Drop->GetActorLocation()).ToCompactString(),
				*Drop->GetVelocity().ToCompactString(), GM->IsLocalDrop(Drop)));
			return;
		}
		if (!GM->TryOpenRelicDrop(PC) || !Room->Run.bReward || !External->IsPoolActive())
		{
			Fail(TEXT("Trial reward menu or projectile isolation"));
			return;
		}
		External->Deactivate();
		Hero->SetActorLocation(Room->ToWorld({-11000,0,170}), false, nullptr, ETeleportType::TeleportPhysics);
		GM->TickAmbient(0.f);
		if (GM->GetSanctum() || !GM->ApplyRewardSelection(PC, 2) || Room->Run.bReward || Stats->GetHaste() != Before + 1)
		{
			Fail(TEXT("Reward source lost on leaving the room"));
			return;
		}
		Hero->SetActorLocation(Room->TrialKeys[Room->Floor.Exit]->GetComponentLocation(), false, nullptr, ETeleportType::TeleportPhysics);
		Move->StopMovementImmediately();
		Hero->RefreshOrbitalFrameAfterTeleport();
		SmokePhase = 39;
		SmokePhaseTime = 0.f;
		return;
	}
	case 33:
	{
		const auto& Interior = StageActor->GetReliquary();
		if (Interior.IsReady() || Interior.ResidentSections() || !Move->IsMovingOnGround()) break;
		if (GM->GetSanctum() || !GM->Interior || !GM->Interior->Run.bWon || GM->Interior->AwakeRooms ||
			GM->IsLayerWon() || GM->GetOrbitalDroneKills()) { Fail(TEXT("Interior unload isolation")); return; }
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary PASS shell, dock, gravity, %d corridors, two-way walk and unload"),
			Interior.GetLayout().Links.Num());

		if (!StageActor->RequestReliquaryLayout(18)) { Fail(TEXT("Cannot reset cleared floor")); return; }
		SmokePhase = 43;
		SmokePhaseTime = 0.f;
		return;
	}
	case 43:
	{
		if (SmokePhaseTime < .1f) break;
		if (GM->Interior || StageActor->GetReliquary().GetLayout().Seed != 18 ||
			StageActor->GetShatteredCount() != 1 || UERRunSubsystem::Get(World)->GetHaste() != 1)
		{
			Fail(TEXT("Reset leaked room state or removed player build"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary revisit PASS dormant drop, pickup, reset, build and beacons preserved"));

		if (GM->GetDrones().Num() < 4 || !GM->GetDrones()[0] || !GM->GetDrones()[0]->IsZeroGMode())
		{
			Fail(FString::Printf(TEXT("Expected >= 4 Zero-G orbital drones, got %d"), GM->GetDrones().Num()));
			return;
		}

		UERHealthComponent* HealthComp = Hero->GetHealthComponent();
		if (!HealthComp || HealthComp->GetHealth() <= 20)
		{
			Fail(TEXT("Missing or invalid HealthComponent on OrbitalCharacter"));
			return;
		}
		const int32 BeforeHP = HealthComp->GetHealth();
		HealthComp->ApplyDamage(20, nullptr);
		if (HealthComp->GetHealth() != BeforeHP - 20)
		{
			Fail(TEXT("HealthComponent damage check failed in Orbital"));
			return;
		}
		HealthComp->HealToFull();

		const FVector DropLoc = Hero->GetActorLocation() + Hero->GetActorForwardVector() * 90.f;
		ASanctumRelicDrop* Drop = GM->SpawnRelicDrop(DropLoc);
		if (!Drop || !GM->NearRelicDrop(Hero) || !GM->TryOpenRelicDrop(PC) || !GM->IsRewardOpen())
		{
			Fail(TEXT("Orbital relic drop or reward modal check failed"));
			return;
		}
		if (!GM->ApplyRewardSelection(PC, 1) || GM->IsRewardOpen())
		{
			Fail(TEXT("Orbital reward selection failed"));
			return;
		}
		const UERRunSubsystem* RunSub = UERRunSubsystem::Get(World);
		if (!RunSub || RunSub->GetPower() < 1)
		{
			Fail(TEXT("Orbital relic stat bonus not applied to UERRunSubsystem"));
			return;
		}

		// Cosmos 核心关卡：Esc 复用 Hall 的标题/暂停前端；继续游戏与开始新游戏等价，都恢复玩家 HUD 输入。
		if (AOrbitalPlayerController* OrbPC = Cast<AOrbitalPlayerController>(PC))
		{
			if (GM->IsFrontEndOpen() || GM->GetFrontEndScreen() || GM->IsFrontEndPaused() || UGameplayStatics::IsGamePaused(World))
			{
				Fail(TEXT("Cosmos front-end unexpectedly open before the Esc pause check"));
				return;
			}
			GM->HandleEscapeRequest(OrbPC);
			UERHallHUD* Front = GM->GetFrontEndScreen();
			if (!GM->IsFrontEndOpen() || !GM->IsFrontEndPaused() || GM->IsEntered() || !Front || !Front->IsInViewport()
				|| !Front->IsLayerFrontEndMode() || Front->GetVisibility() != ESlateVisibility::Visible
				|| !UGameplayStatics::IsGamePaused(World) || !OrbPC->bShowMouseCursor)
			{
				Fail(TEXT("Esc did not open the Cosmos pause front-end"));
				return;
			}
			Front->ClickContinueEntry();
			if (GM->IsFrontEndOpen() || GM->IsFrontEndPaused() || !GM->IsEntered() || UGameplayStatics::IsGamePaused(World)
				|| Front->GetVisibility() != ESlateVisibility::Collapsed || OrbPC->bShowMouseCursor
				|| OrbPC->IsMoveInputIgnored() || OrbPC->IsLookInputIgnored())
			{
				Fail(TEXT("Continue entry did not resume Cosmos gameplay and HUD input"));
				return;
			}
			GM->HandleEscapeRequest(OrbPC);
			if (!GM->IsFrontEndOpen() || !GM->IsFrontEndPaused() || !UGameplayStatics::IsGamePaused(World))
			{
				Fail(TEXT("Second Esc did not reopen the Cosmos pause front-end"));
				return;
			}
			GM->GetFrontEndScreen()->ClickNewGameEntry();
			if (GM->IsFrontEndOpen() || !GM->IsEntered() || UGameplayStatics::IsGamePaused(World) || OrbPC->bShowMouseCursor
				|| OrbPC->IsMoveInputIgnored() || OrbPC->IsLookInputIgnored())
			{
				Fail(TEXT("New Game entry did not resume Cosmos gameplay and HUD input"));
				return;
			}
			GM->HandleEscapeRequest(OrbPC);
			GM->HandleEscapeRequest(OrbPC);
			if (GM->IsFrontEndOpen() || !GM->IsEntered() || UGameplayStatics::IsGamePaused(World))
			{
				Fail(TEXT("Esc inside the pause front-end did not resume Cosmos gameplay"));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Cosmos Hall front-end pause/resume PASS (Continue == New Game == enter HUD)"));
		}

		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Smoke PASS (Bodies=%d Zones=%d Shattered=%d Drones=%d Power=%d)"),
			StageActor->GetBodies().Num(),
			StageActor->GetZones().Num(),
			StageActor->GetShatteredCount(),
			GM->GetDrones().Num(),
			RunSub->GetPower());
		bOrbitalSmokeActive = false;
		UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, false);
		return;
	}
	default:
		break;
	}
}
#endif
