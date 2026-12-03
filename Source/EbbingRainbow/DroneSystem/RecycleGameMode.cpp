// Copyright Epic Games, Inc. All Rights Reserved.

#include "DroneSystem/RecycleGameMode.h"

#include "Core/ERLog.h"
#include "DroneSystem/RecycleDepositZone.h"
#include "DroneSystem/RecycleDrone.h"
#include "DroneSystem/RecycleEnemyDrone.h"
#include "DroneSystem/RecycleJunkActor.h"
#include "DroneSystem/RecycleHUD.h"
#include "DroneSystem/RecyclePlayerController.h"
#include "DroneSystem/RecycleStashSubsystem.h"
#include "Experimental/LegionBattle/FPS/LegionCommanderCharacter.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Parse.h"
#include "UObject/ConstructorHelpers.h"

ARecycleGameMode::ARecycleGameMode()
{
	static ConstructorHelpers::FClassFinder<APawn> CommanderBP(
		TEXT("/Game/Variant_Shooter/Blueprints/BP_ShooterCharacter.BP_ShooterCharacter_C"));
	if (CommanderBP.Succeeded()) { DefaultPawnClass = CommanderBP.Class; }
	else { DefaultPawnClass = ALegionCommanderCharacter::StaticClass(); }
	PlayerControllerClass = ARecyclePlayerController::StaticClass();
	HUDClass = ARecycleHUD::StaticClass();

	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	TimeRemaining = MissionDuration;
}

void ARecycleGameMode::StartPlay()
{
	Super::StartPlay();
	GetWorldTimerManager().SetTimer(InitTimer, this, &ARecycleGameMode::InitializeMission, 0.75f, false);
}

void ARecycleGameMode::BeginMission()
{
	if (bMissionStarted || bMissionFinished) { return; }
	bMissionStartRequested = true;
	if (!bMissionInitialized) { return; }

	bMissionStarted = true;
	TimeRemaining = MissionDuration;
	MissionElapsed = 0.0f;
	SecureScanTimer = 0.0f;
	UE_LOG(LogERRecycle, Log, TEXT("[Recycle] mission started after loading"));
}

void ARecycleGameMode::InitializeMission()
{
	int32 Seed = 20261;
	FParse::Value(FCommandLine::Get(), TEXT("-RecycleSeed="), Seed);
	MissionRng.Initialize(Seed);
	TimeRemaining = MissionDuration;
	MissionElapsed = 0.0f;

	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	FVector StartPos = Player ? Player->GetActorLocation() : FVector::ZeroVector;
	FRotator StartRot = Player ? Player->GetActorRotation() : FRotator::ZeroRotator;
	if (!Player)
	{
		if (AActor* PS = FindPlayerStart(nullptr)) {
			StartPos = PS->GetActorLocation();
			StartRot = PS->GetActorRotation();
		}
	}

	FVector ProbeGround;
	if (!TraceGroundLocation(StartPos, ProbeGround) && InitAttempts < 12)
	{
		++InitAttempts;
		UE_LOG(LogERRecycle, Log, TEXT("[Recycle] waiting for terrain collision, attempt %d"), InitAttempts);
		GetWorldTimerManager().SetTimer(InitTimer, this, &ARecycleGameMode::InitializeMission, 0.5f, false);
		return;
	}

	FVector DepositXY = StartPos + StartRot.Vector() * 1000.0f;
	FVector DepositGround = StartPos;
	if (!TraceGroundLocation(DepositXY, DepositGround))
	{
		DepositGround = StartPos;
	}

	DepositZone = GetWorld()->SpawnActor<ARecycleDepositZone>(ARecycleDepositZone::StaticClass(),
		DepositGround, FRotator::ZeroRotator);
	if (DepositZone)
	{
		DepositZone->InitializeZone(DepositRadius);
	}

	bSmokeTest = FParse::Param(FCommandLine::Get(), TEXT("RecycleSmoke"));
	if (bSmokeTest)
	{
		JunkCount = 8;
		ScatterMaxRadius = 4200.0f;
		MissionDuration = 90.0f;
		TimeRemaining = MissionDuration;
		UE_LOG(LogERRecycle, Log, TEXT("[RecycleSmoke] enabled"));
	}

	SpawnDrones(StartPos);
	ScatterJunk(StartPos);
	SpawnEnemyDrones(StartPos);
	bMissionInitialized = true;
	SetCommandFeedback(TEXT("虹膜回收协议上线：标记废料，无人机开始作业"));
	UE_LOG(LogERRecycle, Log, TEXT("[Recycle] mission init seed=%d junk=%d drones=%d enemies=%d"),
		Seed, JunkItems.Num(), Drones.Num(), EnemyDrones.Num());
	if (bMissionStartRequested)
	{
		BeginMission();
	}
}

void ARecycleGameMode::SpawnDrones(const FVector& PlayerPos)
{
	Drones.Reset();
	for (int32 i = 0; i < DroneCount; ++i)
	{
		const float Angle = (120.0f + i * 70.0f) * PI / 180.0f;
		FVector Pos = PlayerPos + FVector(FMath::Cos(Angle) * 260.0f, FMath::Sin(Angle) * 260.0f, 230.0f + i * 35.0f);
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ARecycleDrone* Drone = GetWorld()->SpawnActor<ARecycleDrone>(ARecycleDrone::StaticClass(), Pos, FRotator::ZeroRotator, Params))
		{
			Drone->SetFollowSlot(i);
			Drones.Add(Drone);
		}
	}
}

ERecycleJunkType ARecycleGameMode::PickNaturalJunkType(FRandomStream& Rng) const
{
	const float Roll = Rng.FRand();
	if (Roll < 0.24f) return ERecycleJunkType::ScrapTin;
	if (Roll < 0.45f) return ERecycleJunkType::CardboardBox;
	if (Roll < 0.63f) return ERecycleJunkType::Barrel;
	if (Roll < 0.78f) return ERecycleJunkType::FishingGear;
	if (Roll < 0.91f) return ERecycleJunkType::MachinePart;
	return ERecycleJunkType::ClockworkRelic;
}

void ARecycleGameMode::ScatterJunk(const FVector& Center)
{
	JunkItems.Reset();
	int32 Attempts = JunkCount * 8;
	while (JunkItems.Num() < JunkCount && Attempts-- > 0)
	{
		const float Angle = MissionRng.FRandRange(0.0f, 2.0f * PI);
		const float Radius = MissionRng.FRandRange(ScatterMinRadius, ScatterMaxRadius);
		const FVector XY = Center + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.0f);
		FVector Ground;
		if (!TraceGroundLocation(XY, Ground)) { continue; }
		// 交付区附近不放, 保证玩家至少要指挥无人机跑一段路。
		if (DepositZone && FVector::DistSquared2D(Ground, DepositZone->GetActorLocation()) < (DepositRadius + 250.0f) * (DepositRadius + 250.0f)) { continue; }
		if (ARecycleJunkActor* Junk = ARecycleJunkActor::SpawnJunk(GetWorld(), PickNaturalJunkType(MissionRng), Ground, MissionRng.FRandRange(0.0f, 360.0f)))
		{
			JunkItems.Add(Junk);
		}
	}
}

void ARecycleGameMode::SpawnEnemyDrones(const FVector& Center)
{
	EnemyDrones.Reset();
	for (int32 i = 0; i < EnemyDroneCount; ++i)
	{
		FVector Ground = Center;
		bool bFound = false;
		for (int32 Attempt = 0; Attempt < 12 && !bFound; ++Attempt)
		{
			const float Angle = MissionRng.FRandRange(0.0f, 2.0f * PI);
			const float Radius = MissionRng.FRandRange(3600.0f, ScatterMaxRadius + 1600.0f);
			bFound = TraceGroundLocation(Center + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.0f), Ground);
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ARecycleEnemyDrone* Enemy = GetWorld()->SpawnActor<ARecycleEnemyDrone>(ARecycleEnemyDrone::StaticClass(),
			Ground + FVector(0.0f, 0.0f, 280.0f), FRotator::ZeroRotator, Params))
		{
			Enemy->InitializeEnemy(i);
			EnemyDrones.Add(Enemy);
		}
	}
}

bool ARecycleGameMode::TraceGroundLocation(const FVector& XYPos, FVector& OutGround) const
{
	UWorld* World = GetWorld();
	if (!World) { return false; }
	const FVector Start(XYPos.X, XYPos.Y, XYPos.Z + 8000.0f);
	const FVector End(XYPos.X, XYPos.Y, XYPos.Z - 12000.0f);
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RecycleGroundSpawn), false);
	if (!World->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params)) { return false; }
	OutGround = Hit.ImpactPoint;
	return true;
}

void ARecycleGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bMissionFinished || !bMissionStarted) { return; }

	MissionElapsed += DeltaSeconds;
	TimeRemaining = FMath::Max(0.0f, TimeRemaining - DeltaSeconds);
	SecureScanTimer -= DeltaSeconds;
	if (SecureScanTimer <= 0.0f)
	{
		SecureScanTimer = 0.25f;
		UpdateSecuredItems();
	}

	if (bSmokeTest)
	{
		SmokeCommandTimer += DeltaSeconds;
		if (SmokeCommandTimer >= 1.5f)
		{
			SmokeCommandTimer = 0.0f;
			AutoCommandNearestJunk();
		}
	}

	if (TimeRemaining <= 0.0f)
	{
		FinishMission();
		return;
	}

	// 全部回收则提前结算, 让效率本身成为奖励, 而不是强迫玩家干等倒计时。
	if (GetTotalJunkCount() > 0 && GetSecuredJunkCount() >= GetTotalJunkCount())
	{
		SetCommandFeedback(TEXT("全部物资已入库，提前回收"));
		FinishMission();
	}
}

void ARecycleGameMode::UpdateSecuredItems()
{
	if (!DepositZone) { return; }
	for (ARecycleJunkActor* Junk : JunkItems)
	{
		if (!Junk || Junk->IsSecured()) { continue; }
		if (DepositZone->ContainsLocation(Junk->GetActorLocation()))
		{
			Junk->SetSecured(true);
		}
	}
}

bool ARecycleGameMode::IsJunkAssigned(const ARecycleJunkActor* Junk) const
{
	for (ARecycleDrone* Drone : Drones)
	{
		if (Drone && Drone->IsTransporting() && Drone->GetTaskJunk() == Junk)
		{
			return true;
		}
	}
	return false;
}

bool ARecycleGameMode::CommandPickup(ARecycleJunkActor* Junk)
{
	if (!bMissionStarted || bMissionFinished) { return false; }
	if (!Junk || !Junk->IsAvailableForPickup())
	{
		SetCommandFeedback(TEXT("该物资不可回收：已被搬运或已入库"));
		return false;
	}
	if (IsJunkAssigned(Junk))
	{
		SetCommandFeedback(TEXT("已有无人机前往该物资"));
		UE_LOG(LogERRecycle, Log, TEXT("[Recycle] command rejected: already assigned junk=%s"), *Junk->GetDisplayName());
		return false;
	}
	if (!DepositZone)
	{
		SetCommandFeedback(TEXT("回收区离线"));
		return false;
	}

	ARecycleDrone* BestDrone = nullptr;
	float BestDistSq = MAX_FLT;
	for (ARecycleDrone* Drone : Drones)
	{
		if (!Drone || !Drone->IsAvailableForPickupCommand()) { continue; }
		const float D2 = FVector::DistSquared(Drone->GetActorLocation(), Junk->GetActorLocation());
		if (D2 < BestDistSq)
		{
			BestDistSq = D2;
			BestDrone = Drone;
		}
	}
	if (!BestDrone)
	{
		SetCommandFeedback(TEXT("无人机全部在运输中，等待返航"));
		UE_LOG(LogERRecycle, Log, TEXT("[Recycle] command rejected: all drones transporting"));
		return false;
	}
	if (!BestDrone->AssignPickup(Junk, DepositZone->GetActorLocation()))
	{
		SetCommandFeedback(TEXT("无人机拒绝接单：目标状态异常"));
		UE_LOG(LogERRecycle, Log, TEXT("[Recycle] command rejected: assign failed junk=%s"), *Junk->GetDisplayName());
		return false;
	}

	SetCommandFeedback(FString::Printf(TEXT("无人机%d 出发：%s · 估价 %d"),
		BestDrone->GetFollowSlot() + 1, *Junk->GetDisplayName(), Junk->GetEstimatedValue()));
	UE_LOG(LogERRecycle, Log, TEXT("[Recycle] command drone=%d junk=%s value=%d"),
		BestDrone->GetFollowSlot() + 1, *Junk->GetDisplayName(), Junk->GetEstimatedValue());
	return true;
}

void ARecycleGameMode::FinishMissionEarly()
{
	if (!bMissionStarted || bMissionFinished) { return; }
	SetCommandFeedback(TEXT("提前结束回收窗口"));
	FinishMission();
}

void ARecycleGameMode::NotifyEnemyDroneDestroyed(ARecycleEnemyDrone* EnemyDrone, int32 EnemyIndex)
{
	for (int32 i = EnemyDrones.Num() - 1; i >= 0; --i)
	{
		if (!EnemyDrones[i] || EnemyDrones[i] == EnemyDrone) { EnemyDrones.RemoveAt(i); }
	}
	if (!EnemyDrone) { return; }

	FVector Ground = EnemyDrone->GetActorLocation();
	FVector Traced;
	if (TraceGroundLocation(Ground, Traced)) { Ground = Traced; }
	const ERecycleJunkType Type = (EnemyIndex % 3 == 0) ? ERecycleJunkType::DroneCore : ERecycleJunkType::MachinePart;
	if (ARecycleJunkActor* Junk = ARecycleJunkActor::SpawnJunk(GetWorld(), Type, Ground, MissionRng.FRandRange(0.0f, 360.0f)))
	{
		JunkItems.Add(Junk);
		SetCommandFeedback(Type == ERecycleJunkType::DroneCore
			? TEXT("掠夺者坠毁：掉落无人机核心")
			: TEXT("掠夺者坠毁：掉落损坏机械件"));
	}
}

void ARecycleGameMode::FinishMission()
{
	if (bMissionFinished) { return; }
	bMissionFinished = true;
	UpdateSecuredItems();

	MissionResult = FRecycleMissionResult();
	MissionResult.bValid = true;
	MissionResult.SecondsUsed = FMath::FloorToInt(MissionElapsed);
	MissionResult.LooseCount = 0;

	TMap<ERecycleJunkType, int32> Counts;
	for (ARecycleJunkActor* Junk : JunkItems)
	{
		if (!Junk) { continue; }
		if (Junk->IsSecured() || (DepositZone && DepositZone->ContainsLocation(Junk->GetActorLocation())))
		{
			Counts.FindOrAdd(Junk->GetJunkType())++;
		}
		else
		{
			++MissionResult.LooseCount;
		}
	}

	for (const TPair<ERecycleJunkType, int32>& Pair : Counts)
	{
		FRecycleJunkStock Stock;
		Stock.Type = Pair.Key;
		Stock.Count = Pair.Value;
		Stock.TotalValue = ERecycleJunkCatalog::GetInfo(Pair.Key).BaseValue * Pair.Value;
		MissionResult.Items.Add(Stock);
		MissionResult.RecoveredCount += Pair.Value;
		MissionResult.RecoveredValue += Stock.TotalValue;
	}

	if (URecycleStashSubsystem* Stash = URecycleStashSubsystem::Get(this))
	{
		Stash->AddRecoveredItems(MissionResult);
	}

	UE_LOG(LogERRecycle, Log, TEXT("[Recycle] mission finished: recovered=%d value=%d loose=%d"),
		MissionResult.RecoveredCount, MissionResult.RecoveredValue, MissionResult.LooseCount);
	GetWorldTimerManager().SetTimer(TravelTimer, this, &ARecycleGameMode::TravelBackToHall, 3.2f, false);
}

void ARecycleGameMode::TravelBackToHall()
{
	if (UWorld* World = GetWorld())
	{
		UGameplayStatics::OpenLevel(World, FName(TEXT("/Game/Battle/Maps/Lvl_Hall")));
	}
}

int32 ARecycleGameMode::GetTotalJunkCount() const
{
	int32 Count = 0;
	for (ARecycleJunkActor* Junk : JunkItems) { if (Junk) { ++Count; } }
	return Count;
}

int32 ARecycleGameMode::GetSecuredJunkCount() const
{
	int32 Count = 0;
	for (ARecycleJunkActor* Junk : JunkItems) { if (Junk && Junk->IsSecured()) { ++Count; } }
	return Count;
}

int32 ARecycleGameMode::GetCarriedJunkCount() const
{
	int32 Count = 0;
	for (ARecycleJunkActor* Junk : JunkItems) { if (Junk && Junk->IsCarried()) { ++Count; } }
	return Count;
}

int32 ARecycleGameMode::GetLooseJunkCount() const
{
	return FMath::Max(0, GetTotalJunkCount() - GetSecuredJunkCount() - GetCarriedJunkCount());
}

int32 ARecycleGameMode::GetSecuredValuePreview() const
{
	int32 Value = 0;
	for (ARecycleJunkActor* Junk : JunkItems)
	{
		if (Junk && Junk->IsSecured()) { Value += Junk->GetEstimatedValue(); }
	}
	return Value;
}

FString ARecycleGameMode::GetCommandFeedback() const
{
	if (!GetWorld() || GetWorld()->GetTimeSeconds() > CommandFeedbackUntilTime) { return FString(); }
	return CommandFeedback;
}

FVector ARecycleGameMode::GetDepositCenter() const
{
	return DepositZone ? DepositZone->GetActorLocation() : FVector::ZeroVector;
}

void ARecycleGameMode::SetCommandFeedback(const FString& Text)
{
	CommandFeedback = Text;
	CommandFeedbackUntilTime = GetWorld() ? GetWorld()->GetTimeSeconds() + 3.5f : 0.0f;
	UE_LOG(LogERRecycle, Verbose, TEXT("[Recycle] %s"), *Text);
}

bool ARecycleGameMode::AutoCommandNearestJunk()
{
	ARecycleJunkActor* BestJunk = nullptr;
	float BestDistSq = MAX_FLT;
	const FVector Center = GetDepositCenter();
	for (ARecycleJunkActor* Junk : JunkItems)
	{
		if (!Junk || !Junk->IsAvailableForPickup() || IsJunkAssigned(Junk)) { continue; }
		const float D2 = FVector::DistSquared(Junk->GetActorLocation(), Center);
		if (D2 < BestDistSq)
		{
			BestDistSq = D2;
			BestJunk = Junk;
		}
	}
	if (!BestJunk) { return false; }
	const bool bOk = CommandPickup(BestJunk);
	UE_LOG(LogERRecycle, Log, TEXT("[RecycleSmoke] command %s -> %d"), *BestJunk->GetDisplayName(), bOk ? 1 : 0);
	return bOk;
}
