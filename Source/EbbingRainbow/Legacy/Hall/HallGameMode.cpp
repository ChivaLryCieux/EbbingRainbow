// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/Hall/HallGameMode.h"
#include "Core/ERLog.h"
#include "Core/ERDebug.h"
#include "Legacy/Hall/HallCameraPawn.h"
#include "Legacy/Hall/HallDiegeticScreenActor.h"
#include "Legacy/Hall/HallFirstPersonCharacter.h"
#include "Legacy/Hall/HallPlayerController.h"
#include "Legacy/Hall/HallPhysicsPickup.h"
#include "Legacy/Hall/HallResourceMachine.h"
#include "Legacy/Hall/HallStockpileActor.h"
#include "Legacy/RelicDeck/RelicGoBoardActor.h"
#include "Legacy/Hall/SanctumCharacterSelectActor.h"
#include "Legacy/Hall/SanctumDispatchActor.h"
#include "Legacy/DroneSystem/RecycleStashSubsystem.h"
#include "Legacy/DroneSystem/RecycleUpgradeSubsystem.h"
#include "Legacy/Hall/HallHUD.h"
#include "EngineUtils.h"
#include "Components/BoxComponent.h"
#include "Misc/Parse.h"

AHallGameMode::AHallGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	// 默认复用军团指挥官输入/相机栈的大厅第一人称化身; -HallShowcase 回到旧的 HallCameraPawn 观景模式
	DefaultPawnClass = ER::Debug::IsHallShowcase()
		? AHallCameraPawn::StaticClass()
		: AHallFirstPersonCharacter::StaticClass();
	PlayerControllerClass = AHallPlayerController::StaticClass();
	HUDClass = AHallHUD::StaticClass();
}

AActor* AHallGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	if (ER::Debug::IsHallShowcase())
	{
		// 优先将摆放好的 AHallCameraPawn 作为出生点，这样 SpawnTransform 和 SpawnRotation 会 100% 精确保留其位置与朝向
		if (UWorld* World = GetWorld())
		{
			for (TActorIterator<AHallCameraPawn> It(World); It; ++It)
			{
				if (AHallCameraPawn* ExistingPawn = *It)
				{
					return ExistingPawn;
				}
			}
		}
	}
	return Super::ChoosePlayerStart_Implementation(Player);
}

APawn* AHallGameMode::SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform)
{
	// 观景模式: 如果场景中已经手动摆放了 AHallCameraPawn，优先接管该 Pawn，不再在默认原点重复生成
	if (ER::Debug::IsHallShowcase())
	{
		if (UWorld* World = GetWorld())
		{
			for (TActorIterator<AHallCameraPawn> It(World); It; ++It)
			{
				if (AHallCameraPawn* ExistingPawn = *It)
				{
					UE_LOG(LogERHall, Log, TEXT("[HallGameMode] Possessing manually placed HallCameraPawn at %s"),
						*ExistingPawn->GetActorLocation().ToString());
					return ExistingPawn;
				}
			}
		}
	}
	return Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer, SpawnTransform);
}

void AHallGameMode::StartPlay()
{
	bHallLoopSmoke = FParse::Param(FCommandLine::Get(), TEXT("HallLoopSmoke"));
	if (bHallLoopSmoke)
	{
		if (URecycleStashSubsystem* Stash = URecycleStashSubsystem::Get(this))
		{
			Stash->DebugSeedForSmoke();
		}
	}

	Super::StartPlay();

	UWorld* World = GetWorld();
	AActor* PlayerStart = FindPlayerStart(nullptr);
	const FTransform StartTransform = PlayerStart ? PlayerStart->GetActorTransform() : FTransform::Identity;
	const FVector Forward = StartTransform.GetRotation().GetForwardVector();
	const FVector Right = StartTransform.GetRotation().GetRightVector();

	// 若大厅未手动摆放 3D 股价终端, 在玩家出生点前侧空地兜底生成一台纯 3D 场景化行情终端
	if (World && !ER::Debug::IsHallShowcase())
	{
		bool bHasStockScreen = false;
		for (TActorIterator<AHallDiegeticScreenActor> It(World); It; ++It)
		{
			bHasStockScreen = true;
			break;
		}
		if (!bHasStockScreen)
		{
			const FVector StartLoc = StartTransform.GetLocation();
			FVector Candidate = StartLoc + Forward * 460.0f - Right * 200.0f;
			FHitResult WallHit;
			FCollisionQueryParams WallParams(SCENE_QUERY_STAT(HallScreenWall), false);
			if (World->LineTraceSingleByChannel(WallHit, StartLoc + FVector(0.0f, 0.0f, 90.0f), Candidate + FVector(0.0f, 0.0f, 90.0f), ECC_WorldStatic, WallParams))
			{
				Candidate = WallHit.ImpactPoint - (Candidate - StartLoc).GetSafeNormal2D() * 90.0f;
			}
			FHitResult FloorHit;
			FCollisionQueryParams FloorParams(SCENE_QUERY_STAT(HallScreenGround), false);
			if (World->LineTraceSingleByChannel(FloorHit, Candidate + FVector(0.0f, 0.0f, 220.0f), Candidate - FVector(0.0f, 0.0f, 1200.0f), ECC_WorldStatic, FloorParams))
			{
				Candidate = FloorHit.ImpactPoint;
			}
			const FRotator FacingRot = (StartLoc - Candidate).GetSafeNormal2D().Rotation();
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (AHallDiegeticScreenActor* SpawnedScreen = World->SpawnActor<AHallDiegeticScreenActor>(Candidate, FacingRot, SpawnParams))
			{
				UE_LOG(LogERHall, Log, TEXT("[Hall] diegetic stock screen fallback spawned at %s"), *Candidate.ToString());
			}
		}

		// 若大厅未手动摆放 3D 9×9 棋盘校验台, 在出生点前右侧地面兜底生成一台带底座的实物棋盘
		bool bHasGoBoard = false;
		for (TActorIterator<ARelicGoBoardActor> It(World); It; ++It)
		{
			bHasGoBoard = true;
			break;
		}
		if (!bHasGoBoard)
		{
			const FVector StartLoc = StartTransform.GetLocation();
			FVector Candidate = StartLoc + Forward * 420.0f + Right * 220.0f;
			FHitResult WallHit;
			FCollisionQueryParams WallParams(SCENE_QUERY_STAT(HallGoBoardWall), false);
			if (World->LineTraceSingleByChannel(WallHit, StartLoc + FVector(0.0f, 0.0f, 90.0f), Candidate + FVector(0.0f, 0.0f, 90.0f), ECC_WorldStatic, WallParams))
			{
				Candidate = WallHit.ImpactPoint - (Candidate - StartLoc).GetSafeNormal2D() * 90.0f;
			}
			FHitResult FloorHit;
			FCollisionQueryParams FloorParams(SCENE_QUERY_STAT(HallGoBoardGround), false);
			if (World->LineTraceSingleByChannel(FloorHit, Candidate + FVector(0.0f, 0.0f, 220.0f), Candidate - FVector(0.0f, 0.0f, 1200.0f), ECC_WorldStatic, FloorParams))
			{
				Candidate = FloorHit.ImpactPoint;
			}
			// 让棋盘南侧 (-X) 面向玩家出生点，方便从正面接近并入座
			const FRotator FacingRot = (Candidate - StartLoc).GetSafeNormal2D().Rotation();
			const FTransform SpawnTM(FacingRot, Candidate);
			if (ARelicGoBoardActor* SpawnedBoard = World->SpawnActorDeferred<ARelicGoBoardActor>(
				ARelicGoBoardActor::StaticClass(), SpawnTM, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				SpawnedBoard->bShowPedestalTable = true;
				SpawnedBoard->FinishSpawning(SpawnTM);
				UE_LOG(LogERHall, Log, TEXT("[Hall] 3D RelicGoBoard fallback spawned at %s"), *Candidate.ToString());
			}
		}

		// 若大厅未手动摆放无天穹出击接驳占位台, 在玩家出生点正前方地面兜底生成一台
		bool bHasSanctumDispatch = false;
		for (TActorIterator<ASanctumDispatchActor> It(World); It; ++It)
		{
			bHasSanctumDispatch = true;
			break;
		}
		if (!bHasSanctumDispatch)
		{
			const FVector StartLoc = StartTransform.GetLocation();
			FVector Candidate = StartLoc + Forward * 340.0f;
			FHitResult WallHit;
			FCollisionQueryParams WallParams(SCENE_QUERY_STAT(HallSanctumDispatchWall), false);
			if (World->LineTraceSingleByChannel(WallHit, StartLoc + FVector(0.0f, 0.0f, 90.0f), Candidate + FVector(0.0f, 0.0f, 90.0f), ECC_WorldStatic, WallParams))
			{
				Candidate = WallHit.ImpactPoint - (Candidate - StartLoc).GetSafeNormal2D() * 90.0f;
			}
			FHitResult FloorHit;
			FCollisionQueryParams FloorParams(SCENE_QUERY_STAT(HallSanctumDispatchGround), false);
			if (World->LineTraceSingleByChannel(FloorHit, Candidate + FVector(0.0f, 0.0f, 220.0f), Candidate - FVector(0.0f, 0.0f, 1200.0f), ECC_WorldStatic, FloorParams))
			{
				Candidate = FloorHit.ImpactPoint;
			}
			const FRotator FacingRot = (StartLoc - Candidate).GetSafeNormal2D().Rotation();
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (ASanctumDispatchActor* SpawnedDispatch = World->SpawnActor<ASanctumDispatchActor>(Candidate, FacingRot, SpawnParams))
			{
				UE_LOG(LogERHall, Log, TEXT("[Hall] SanctumDispatch fallback spawned at %s"), *Candidate.ToString());
			}
		}

		// 若大厅未手动摆放角色选择台, 在出生点右前方兜底生成一个 (胶囊中心离地 96cm)
		bool bHasCharacterSelect = false;
		for (TActorIterator<ASanctumCharacterSelectActor> It(World); It; ++It)
		{
			bHasCharacterSelect = true;
			break;
		}
		if (!bHasCharacterSelect)
		{
			const FVector StartLoc = StartTransform.GetLocation();
			FVector Candidate = StartLoc + Forward * 300.0f + Right * 280.0f;
			FHitResult FloorHit;
			FCollisionQueryParams FloorParams(SCENE_QUERY_STAT(HallCharacterSelectGround), false);
			if (World->LineTraceSingleByChannel(FloorHit, Candidate + FVector(0.0f, 0.0f, 220.0f), Candidate - FVector(0.0f, 0.0f, 1200.0f), ECC_WorldStatic, FloorParams))
			{
				Candidate = FloorHit.ImpactPoint;
			}
			Candidate.Z += 96.0f;
			const FRotator FacingRot = (StartLoc - Candidate).GetSafeNormal2D().Rotation();
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (World->SpawnActor<ASanctumCharacterSelectActor>(Candidate, FacingRot, SpawnParams))
			{
				UE_LOG(LogERHall, Log, TEXT("[Hall] CharacterSelect fallback spawned at %s"), *Candidate.ToString());
			}
		}
	}

	URecycleStashSubsystem* Stash = URecycleStashSubsystem::Get(this);
	if (!Stash || !World) { return; }

	AHallStockpileActor* ExistingStockpile = nullptr;
	for (TActorIterator<AHallStockpileActor> It(World); It; ++It)
	{
		ExistingStockpile = *It;
		break;
	}
	SmokeStockpile = ExistingStockpile;

	if (!ExistingStockpile && Stash->GetTotalCount() > 0)
	{
		FVector Candidate = StartTransform.GetLocation() + Forward * 280.0f + Right * 470.0f + FVector(0.0f, 0.0f, 300.0f);
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(HallStockpileGround), false);
		if (World->LineTraceSingleByChannel(Hit, Candidate, Candidate - FVector(0.0f, 0.0f, 1200.0f), ECC_WorldStatic, Params))
		{
			Candidate = Hit.ImpactPoint + FVector(0.0f, 0.0f, 8.0f);
		}
		else if (PlayerStart)
		{
			Candidate = StartTransform.GetLocation();
		}
		Candidate += FVector(0.0f, 0.0f, 250.0f);

		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ExistingStockpile = World->SpawnActor<AHallStockpileActor>(Candidate, FRotator::ZeroRotator, SpawnParams);
		SmokeStockpile = ExistingStockpile;
		if (ExistingStockpile)
		{
			UE_LOG(LogERHall, Log, TEXT("[Hall] stockpile fallback spawned at %s"), *Candidate.ToString());
		}
	}

	if (bHallLoopSmoke)
	{
		auto SpawnMachineAt = [&](TSubclassOf<AHallResourceMachine> Class, float RightOffset) -> AHallResourceMachine*
		{
			FVector Candidate = StartTransform.GetLocation() + Forward * 220.0f + Right * RightOffset + FVector(0.0f, 0.0f, 250.0f);
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(HallMachineGround), false);
			if (World->LineTraceSingleByChannel(Hit, Candidate, Candidate - FVector(0.0f, 0.0f, 1200.0f), ECC_WorldStatic, Params))
			{
				Candidate = Hit.ImpactPoint;
			}
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AHallResourceMachine* Machine = Cast<AHallResourceMachine>(World->SpawnActor(Class, &Candidate, &FRotator::ZeroRotator, SpawnParams));
			if (Machine)
			{
				UE_LOG(LogERHall, Log, TEXT("[HallLoopSmoke] machine fallback %s at %s"), *Machine->GetName(), *Candidate.ToString());
			}
			return Machine;
		};

		bool bHasOxygen = false;
		bool bHasPower = false;
		for (TActorIterator<AHallResourceMachine> It(World); It; ++It)
		{
			bHasOxygen |= It->GetResourceKind() == ERecycleResourceKind::Oxygen;
			bHasPower |= It->GetResourceKind() == ERecycleResourceKind::Power;
		}
		if (!bHasOxygen) { SpawnMachineAt(AHallOxygenGenerator::StaticClass(), 120.0f); }
		if (!bHasPower) { SpawnMachineAt(AHallPowerGenerator::StaticClass(), -120.0f); }

		UE_LOG(LogERHall, Log, TEXT("[HallLoopSmoke] begin"));
		SetActorTickEnabled(true);
	}
}

void AHallGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bHallLoopSmoke)
	{
		UpdateHallLoopSmoke(DeltaSeconds);
	}
}

void AHallGameMode::UpdateHallLoopSmoke(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	if (!World) { return; }

	AHallPlayerController* PC = Cast<AHallPlayerController>(World->GetFirstPlayerController());
	if (!SmokeStockpile.IsValid())
	{
		for (TActorIterator<AHallStockpileActor> It(World); It; ++It)
		{
			SmokeStockpile = *It;
			break;
		}
	}

	auto FindMachine = [&](ERecycleResourceKind Kind) -> AHallResourceMachine*
	{
		for (TActorIterator<AHallResourceMachine> It(World); It; ++It)
		{
			if (It->GetResourceKind() == Kind) { return *It; }
		}
		return nullptr;
	};
	auto FindNearestPickup = [&](const FVector& Location) -> AHallPhysicsPickup*
	{
		AHallPhysicsPickup* Best = nullptr;
		float BestDistanceSq = TNumericLimits<float>::Max();
		for (TActorIterator<AHallPhysicsPickup> It(World); It; ++It)
		{
			const float DistanceSq = FVector::DistSquared(Location, It->GetActorLocation());
			if (DistanceSq < BestDistanceSq)
			{
				Best = *It;
				BestDistanceSq = DistanceSq;
			}
		}
		return Best;
	};
	auto AlignWithMachine = [&](AHallResourceMachine* Machine)
	{
		if (!Machine || !PC || !PC->GetPawn()) { return; }
		APawn* Pawn = PC->GetPawn();
		FVector ToMachine = Machine->GetActorLocation() - Pawn->GetActorLocation();
		ToMachine.Z = 0.0f;
		if (ToMachine.Normalize())
		{
			Pawn->SetActorLocation(Pawn->GetActorLocation() + ToMachine * 65.0f, false, nullptr, ETeleportType::TeleportPhysics);
		}
		FVector EyeLocation = FVector::ZeroVector;
		FRotator EyeRotation = FRotator::ZeroRotator;
		PC->GetPlayerViewPoint(EyeLocation, EyeRotation);
		PC->SetControlRotation((Machine->GetActorLocation() + FVector(0.0f, 0.0f, 80.0f) - EyeLocation).Rotation());
	};

	auto InsertHeld = [&](ERecycleResourceKind Kind) -> bool
	{
		AHallResourceMachine* Machine = FindMachine(Kind);
		URecycleStashSubsystem* Stash = URecycleStashSubsystem::Get(this);
		if (!Machine || !PC || !Stash || !PC->GetHeldPickup()) { return false; }
		const float BeforeDays = Stash->GetResourceDays(Kind);
		const int32 BeforeStash = Stash->GetTotalCount();
		const AHallPhysicsPickup* Held = PC->GetHeldPickup();
		const URecycleUpgradeSubsystem* Upgrades = URecycleUpgradeSubsystem::Get(this);
		const float Efficiency = Upgrades ? Upgrades->GetHallMachineEfficiencyMultiplier() : 1.0f;
		const float ExpectedAdded = ERecycleJunkCatalog::GetInfo(Held->GetJunkType()).GetResourceDays(Kind) * Efficiency;
		const int32 ExpectedStockDelta = Held->IsFromStash() ? 1 : 0;
		const float Added = PC->DebugAcceptHeldIntoMachine(Machine);
		const bool bPassed = FMath::IsNearlyEqual(Added, ExpectedAdded, 0.001f)
			&& FMath::IsNearlyEqual(Stash->GetResourceDays(Kind), BeforeDays + ExpectedAdded, 0.02f)
			&& Stash->GetTotalCount() == BeforeStash - ExpectedStockDelta;
		UE_LOG(LogERHall, Log,
			TEXT("[HallLoopSmoke] %s insert %s added=%.2f expected=%.2f stash=%d->%d"),
			bPassed ? TEXT("PASS") : TEXT("FAIL"), Kind == ERecycleResourceKind::Oxygen ? TEXT("oxygen") : TEXT("power"),
			Added, ExpectedAdded, BeforeStash, Stash->GetTotalCount());
		if (!bPassed) { UE_LOG(LogERHall, Error, TEXT("[HallLoopSmoke] machine catalog validation failed")); }
		return true;
	};

	switch (HallLoopSmokePhase)
	{
	case 0:
		if (PC)
		{
			PC->EnterFirstPerson();
			UE_LOG(LogERHall, Log, TEXT("[HallLoopSmoke] entered first person"));
			HallLoopSmokePhase = 1;
			HallLoopSmokeTimer = 0.0f;
		}
		break;
	case 1:
		if (PC && SmokeStockpile.IsValid() && !SmokeStockpile->IsSpawnComplete())
		{
			FVector EyeLocation = FVector::ZeroVector;
			FRotator EyeRotation = FRotator::ZeroRotator;
			PC->GetPlayerViewPoint(EyeLocation, EyeRotation);
			PC->SetControlRotation((SmokeStockpile->GetActorLocation() - EyeLocation).Rotation());
		}
		if (SmokeStockpile.IsValid() && SmokeStockpile->IsSpawnComplete())
		{
			HallLoopSmokeTimer += DeltaSeconds;
			if (HallLoopSmokeTimer >= 3.0f)
			{
				int32 Count = 0;
				int32 AsleepOrSlow = 0;
				TSet<ERecycleJunkType> SpawnedTypes;
				int32 LoadedMeshCount = 0;
				for (TActorIterator<AHallPhysicsPickup> It(World); It; ++It)
				{
					++Count;
					SpawnedTypes.Add(It->GetJunkType());
					LoadedMeshCount += It->UsesCatalogMesh() ? 1 : 0;
					UBoxComponent* Box = It->GetPhysicsBox();
					if (Box && (!Box->IsAnyRigidBodyAwake() || Box->GetPhysicsLinearVelocity().Size() < 5.0f))
					{
						++AsleepOrSlow;
					}
				}
				UE_LOG(LogERHall, Log, TEXT("[HallLoopSmoke] pickups=%d asleep_or_slow=%d"), Count, AsleepOrSlow);
				const bool bCatalogPassed = SpawnedTypes.Num() == ERecycleJunkCatalog::ExpectedTypeCount && LoadedMeshCount == Count;
				UE_LOG(LogERHall, Log,
					TEXT("[RecycleCatalog] hall %s types=%d/14 mesh=%d/%d"),
					bCatalogPassed ? TEXT("PASS") : TEXT("FAIL"), SpawnedTypes.Num(), LoadedMeshCount, Count);
				if (!bCatalogPassed) { UE_LOG(LogERHall, Error, TEXT("[RecycleCatalog] hall catalog validation failed")); }
				HallLoopSmokePhase = 2;
				HallLoopSmokeTimer = 0.0f;
			}
		}
		break;
	case 2:
		if (AHallResourceMachine* Machine = FindMachine(ERecycleResourceKind::Oxygen))
		{
			if (AHallPhysicsPickup* Pickup = FindNearestPickup(Machine->GetActorLocation()))
			{
				if (PC && PC->DebugGrabPickup(Pickup))
				{
					UE_LOG(LogERHall, Log, TEXT("[HallLoopSmoke] grabbed oxygen candidate %s"), *Pickup->GetDisplayName().ToString());
					AlignWithMachine(Machine);
					HallLoopSmokePhase = 3;
					HallLoopSmokeTimer = 0.0f;
				}
			}
		}
		break;
	case 3:
		HallLoopSmokeTimer += DeltaSeconds;
		if (HallLoopSmokeTimer >= 1.0f && InsertHeld(ERecycleResourceKind::Oxygen))
		{
			HallLoopSmokePhase = 4;
			HallLoopSmokeTimer = 0.0f;
		}
		break;
	case 4:
		if (AHallResourceMachine* Machine = FindMachine(ERecycleResourceKind::Power))
		{
			if (AHallPhysicsPickup* Pickup = FindNearestPickup(Machine->GetActorLocation()))
			{
				if (PC && PC->DebugGrabPickup(Pickup))
				{
					UE_LOG(LogERHall, Log, TEXT("[HallLoopSmoke] grabbed power candidate %s"), *Pickup->GetDisplayName().ToString());
					AlignWithMachine(Machine);
					HallLoopSmokePhase = 5;
					HallLoopSmokeTimer = 0.0f;
				}
			}
		}
		break;
	case 5:
		HallLoopSmokeTimer += DeltaSeconds;
		if (HallLoopSmokeTimer >= 1.0f && InsertHeld(ERecycleResourceKind::Power))
		{
			HallLoopSmokePhase = 6;
			HallLoopSmokeTimer = 0.0f;
		}
		break;
	case 6:
		if (PC && PC->GetPawn())
		{
			if (AHallPhysicsPickup* Pickup = FindNearestPickup(PC->GetPawn()->GetActorLocation()))
			{
				if (PC->DebugGrabPickup(Pickup))
				{
					SmokeThrowPickup = Pickup;
					ThrowHitStart = Pickup->GetHitEventCount();
					ThrowStartLocation = Pickup->GetActorLocation();
					const float ReleaseSpeed = PC->DebugThrowHeldPickup();
					UE_LOG(LogERHall, Log, TEXT("[HallLoopSmoke] throw release speed=%.0f"), ReleaseSpeed);
					HallLoopSmokePhase = 7;
					HallLoopSmokeTimer = 0.0f;
				}
			}
		}
		break;
	case 7:
		HallLoopSmokeTimer += DeltaSeconds;
		if (HallLoopSmokeTimer >= 1.5f)
		{
			if (AHallPhysicsPickup* Pickup = SmokeThrowPickup.Get())
			{
				const float Displacement = FVector::Dist(ThrowStartLocation, Pickup->GetActorLocation());
				const int32 Hits = Pickup->GetHitEventCount() - ThrowHitStart;
				UE_LOG(LogERHall, Log, TEXT("[HallLoopSmoke] throw displacement=%.1f hits=%d"), Displacement, Hits);
			}
			UE_LOG(LogERHall, Log, TEXT("[HallLoopSmoke] done"));
			HallLoopSmokePhase = 8;
			HallLoopSmokeTimer = 0.0f;
		}
		break;
	case 8:
		HallLoopSmokeTimer += DeltaSeconds;
		if (HallLoopSmokeTimer >= 4.0f)
		{
			FPlatformMisc::RequestExit(false);
			HallLoopSmokePhase = 9;
		}
		break;
	default:
		break;
	}
}
