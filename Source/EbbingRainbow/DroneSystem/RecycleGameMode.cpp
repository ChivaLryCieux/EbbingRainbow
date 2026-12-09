// Copyright Epic Games, Inc. All Rights Reserved.

#include "DroneSystem/RecycleGameMode.h"

#include "Audio/ERSacredMusicSubsystem.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Core/ERLog.h"
#include "DroneSystem/RecycleDepositZone.h"
#include "DroneSystem/RecycleDrone.h"
#include "DroneSystem/RecycleEnemyDrone.h"
#include "DroneSystem/RecycleJunkActor.h"
#include "DroneSystem/RecycleHUD.h"
#include "DroneSystem/RecyclePlayerController.h"
#include "DroneSystem/RecycleSoundscapeSubsystem.h"
#include "DroneSystem/RecycleStashSubsystem.h"
#include "Stock/StockMarketSubsystem.h"
#include "Experimental/LegionBattle/FPS/LegionCommanderCharacter.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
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
	Phase = ERecycleMissionPhase::Scavenging;
	TimeRemaining = MissionDuration;
	ExtractionHoldRemaining = ExtractionHoldDuration;
	MissionElapsed = 0.0f;
	SecureScanTimer = 0.0f;
	ReinforcementTimer = 65.0f;
	UE_LOG(LogERRecycle, Log, TEXT("[Recycle] mission started after loading"));
}

void ARecycleGameMode::InitializeMission()
{
	int32 Seed = 20261;
	FParse::Value(FCommandLine::Get(), TEXT("-RecycleSeed="), Seed);
	MissionRng.Initialize(Seed);
	TimeRemaining = MissionDuration;
	ExtractionHoldRemaining = ExtractionHoldDuration;
	MissionElapsed = 0.0f;
	Phase = ERecycleMissionPhase::Scavenging;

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

	bSmokeTest = FParse::Param(FCommandLine::Get(), TEXT("RecycleSmoke"));

	FVector DepositGround = StartPos;
	FRotator DepositRot = FRotator::ZeroRotator;
	if (bSmokeTest)
	{
		const FVector DepositXY = StartPos + StartRot.Vector() * 1100.0f;
		if (!TraceGroundLocation(DepositXY, DepositGround))
		{
			DepositGround = StartPos;
		}
		bPortalDiscovered = true;
	}
	else
	{
		bool bFoundPortalGround = false;
		for (int32 Attempt = 0; Attempt < 16 && !bFoundPortalGround; ++Attempt)
		{
			const float Angle = MissionRng.FRandRange(0.0f, 2.0f * PI);
			const float Radius = MissionRng.FRandRange(6200.0f, 8800.0f);
			const FVector CandidateXY = StartPos + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.0f);
			bFoundPortalGround = TraceGroundLocation(CandidateXY, DepositGround);
		}
		if (!bFoundPortalGround)
		{
			const FVector FallbackXY = StartPos + StartRot.Vector() * 5000.0f;
			if (!TraceGroundLocation(FallbackXY, DepositGround))
			{
				DepositGround = StartPos + StartRot.Vector() * 5000.0f;
			}
		}
		DepositRot = FRotator(0.0f, (StartPos - DepositGround).Rotation().Yaw, 0.0f);
		bPortalDiscovered = false;
	}

	DepositZone = GetWorld()->SpawnActor<ARecycleDepositZone>(ARecycleDepositZone::StaticClass(),
		DepositGround, DepositRot);
	if (DepositZone)
	{
		DepositZone->InitializeZone(DepositRadius);
	}

	bool bShortageActive = false;
	if (bSmokeTest)
	{
		JunkCount = 8;
		EnemyDroneCount = 0;
		ScatterMinRadius = 1600.0f;
		ScatterMaxRadius = 4200.0f;
		MissionDuration = 90.0f;
		TimeRemaining = MissionDuration;
		UE_LOG(LogERRecycle, Log, TEXT("[RecycleSmoke] enabled"));
	}
	else if (const URecycleStashSubsystem* Stash = URecycleStashSubsystem::Get(this))
	{
		if (Stash->HasResourceShortage())
		{
			bShortageActive = true;
			DroneCount = FMath::Min(DroneCount, 2);
		}
	}

	SpawnDrones(StartPos);
	ScatterJunk(StartPos);
	SpawnEnemyDrones(StartPos);

	int32 ForcedWeather = -1;
	if (FParse::Value(FCommandLine::Get(), TEXT("-RecycleWeather="), ForcedWeather) && ForcedWeather >= 0 && ForcedWeather <= 5)
	{
		ActiveWeatherPreset = static_cast<ELegionWeatherPreset>(ForcedWeather);
	}
	else
	{
		const float WeatherRoll = MissionRng.FRand();
		if (WeatherRoll < 0.50f)      { ActiveWeatherPreset = ELegionWeatherPreset::DuskGold; }
		else if (WeatherRoll < 0.75f) { ActiveWeatherPreset = ELegionWeatherPreset::MountainMist; }
		else if (WeatherRoll < 0.90f) { ActiveWeatherPreset = ELegionWeatherPreset::ClearMorning; }
		else                          { ActiveWeatherPreset = ELegionWeatherPreset::OvercastStorm; }
	}
	FLegionWeatherSystem::Apply(GetWorld(), ActiveWeatherPreset, StartRot.Yaw, Seed);
	ApplyRecycleTwilightMood();
	UE_LOG(LogERRecycle, Log, TEXT("[Recycle] weather applied preset=%s"),
		*FLegionWeatherSystem::GetPresetName(ActiveWeatherPreset));

	bMissionInitialized = true;
	SetCommandFeedback(bShortageActive
		? TEXT("维生/电力短缺：仅 2 架无人机可出勤 · 寻觅深林折跃门并回收补给")
		: TEXT("搜寻深林折跃传送门 · 关手电(F)潜行(C)躲避探照灯，按 Q 脉冲测向"));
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

ERecycleJunkType ARecycleGameMode::PickNaturalJunkType(FRandomStream& Rng, float Dist01) const
{
	const float Roll = Rng.FRand();
	if (Dist01 > 0.55f)
	{
		// 外围深林高风险区：高价值机械件、遗珍与核心占比显著提升
		if (Roll < 0.08f) return ERecycleJunkType::ScrapTin;
		if (Roll < 0.14f) return ERecycleJunkType::CardboardBox;
		if (Roll < 0.30f) return ERecycleJunkType::Barrel;
		if (Roll < 0.42f) return ERecycleJunkType::FishingGear;
		if (Roll < 0.66f) return ERecycleJunkType::MachinePart;
		if (Roll < 0.90f) return ERecycleJunkType::ClockworkRelic;
		return ERecycleJunkType::DroneCore;
	}

	if (Roll < 0.26f) return ERecycleJunkType::ScrapTin;
	if (Roll < 0.48f) return ERecycleJunkType::CardboardBox;
	if (Roll < 0.66f) return ERecycleJunkType::Barrel;
	if (Roll < 0.82f) return ERecycleJunkType::FishingGear;
	if (Roll < 0.94f) return ERecycleJunkType::MachinePart;
	return ERecycleJunkType::ClockworkRelic;
}

void ARecycleGameMode::ScatterJunk(const FVector& Center)
{
	JunkItems.Reset();
	int32 Attempts = JunkCount * 10;
	const float RadiusSpan = FMath::Max(100.0f, ScatterMaxRadius - ScatterMinRadius);
	while (JunkItems.Num() < JunkCount && Attempts-- > 0)
	{
		const float Angle = MissionRng.FRandRange(0.0f, 2.0f * PI);
		const float Radius = MissionRng.FRandRange(ScatterMinRadius, ScatterMaxRadius);
		const FVector XY = Center + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.0f);
		FVector Ground;
		if (!TraceGroundLocation(XY, Ground)) { continue; }
		// 交付区附近不放, 保证玩家至少要指挥无人机跑一段路。
		if (DepositZone && FVector::DistSquared2D(Ground, DepositZone->GetActorLocation()) < (DepositRadius + 350.0f) * (DepositRadius + 350.0f)) { continue; }
		const float Dist01 = FMath::Clamp((Radius - ScatterMinRadius) / RadiusSpan, 0.0f, 1.0f);
		if (ARecycleJunkActor* Junk = ARecycleJunkActor::SpawnJunk(GetWorld(), PickNaturalJunkType(MissionRng, Dist01), Ground, MissionRng.FRandRange(0.0f, 360.0f)))
		{
			JunkItems.Add(Junk);
		}
	}
}

ARecycleEnemyDrone* ARecycleGameMode::SpawnSingleEnemyAtPerimeter(const FVector& Center, float MinR, float MaxR,
	int32 InIndex, bool bInterceptor, bool bStartAlerted)
{
	FVector Ground = Center;
	bool bFound = false;
	for (int32 Attempt = 0; Attempt < 14 && !bFound; ++Attempt)
	{
		const float Angle = MissionRng.FRandRange(0.0f, 2.0f * PI);
		const float Radius = MissionRng.FRandRange(MinR, MaxR);
		bFound = TraceGroundLocation(Center + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.0f), Ground);
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARecycleEnemyDrone* Enemy = GetWorld()->SpawnActor<ARecycleEnemyDrone>(ARecycleEnemyDrone::StaticClass(),
		Ground + FVector(0.0f, 0.0f, 360.0f), FRotator::ZeroRotator, Params);
	if (Enemy)
	{
		Enemy->InitializeEnemy(InIndex, bInterceptor ? ERecycleEnemyRole::Interceptor : ERecycleEnemyRole::Scout, bStartAlerted);
		EnemyDrones.Add(Enemy);
	}
	return Enemy;
}

void ARecycleGameMode::SpawnEnemyDrones(const FVector& Center)
{
	EnemyDrones.Reset();
	NextEnemySpawnIndex = 0;
	for (int32 i = 0; i < EnemyDroneCount; ++i)
	{
		const bool bInterceptor = (i % 3 == 2);
		SpawnSingleEnemyAtPerimeter(Center, 4500.0f, FMath::Max(6500.0f, ScatterMaxRadius * 0.8f),
			NextEnemySpawnIndex++, bInterceptor, false);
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
	ScanCooldownRemaining = FMath::Max(0.0f, ScanCooldownRemaining - DeltaSeconds);
	ScanActiveRemaining = FMath::Max(0.0f, ScanActiveRemaining - DeltaSeconds);
	PortalPingRemaining = FMath::Max(0.0f, PortalPingRemaining - DeltaSeconds);
	if (ScanActiveRemaining <= 0.0f && ScannedJunkItems.Num() > 0)
	{
		ScannedJunkItems.Reset();
	}

	UpdatePortalDiscoveryAndDread(DeltaSeconds);

	SecureScanTimer -= DeltaSeconds;
	if (SecureScanTimer <= 0.0f)
	{
		SecureScanTimer = 0.25f;
		UpdateSecuredItems();
	}

	// 风暴压力同步给声场与风力系统
	const float StormPressure = (Phase == ERecycleMissionPhase::ExtractionHold)
		? 1.0f
		: FMath::Clamp(MissionElapsed / FMath::Max(1.0f, MissionDuration), 0.0f, 0.85f);
	if (URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this))
	{
		Soundscape->SetStormPressure(StormPressure);
	}

	// 检查玩家重伤倒地
	if (const ALegionCommanderCharacter* Commander = Cast<ALegionCommanderCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		if (Commander->IsDead())
		{
			SetCommandFeedback(TEXT("信号失联 · 紧急脱离协议启动"));
			FinishMission(false, true);
			return;
		}
	}

	if (bSmokeTest)
	{
		if (!bSmokeScanTriggered && MissionElapsed >= 2.5f)
		{
			bSmokeScanTriggered = true;
			TriggerScanPulse();
		}
		SmokeCommandTimer += DeltaSeconds;
		if (SmokeCommandTimer >= 1.5f)
		{
			SmokeCommandTimer = 0.0f;
			AutoCommandNearestJunk();
		}
		if (GetTotalJunkCount() > 0 && GetSecuredJunkCount() >= GetTotalJunkCount())
		{
			SetCommandFeedback(TEXT("全部物资已入库，提前回收"));
			FinishMission(true, false);
			return;
		}
	}

	if (Phase == ERecycleMissionPhase::Scavenging)
	{
		TimeRemaining = FMath::Max(0.0f, TimeRemaining - DeltaSeconds);
		if (!bSmokeTest && EnemyDroneCount > 0)
		{
			ReinforcementTimer -= DeltaSeconds;
			if (ReinforcementTimer <= 0.0f)
			{
				ReinforcementTimer = 65.0f;
				if (EnemyDrones.Num() < 6)
				{
					const FVector Center = GetDepositCenter();
					SpawnSingleEnemyAtPerimeter(Center, 5500.0f, 9500.0f,
						NextEnemySpawnIndex++, (NextEnemySpawnIndex % 2 == 0), true);
					SetCommandFeedback(TEXT("侦测到空降巡逻机切入山谷"));
				}
			}
		}
		if (TimeRemaining <= 0.0f)
		{
			SetCommandFeedback(TEXT("风暴封锁 · 强制紧急撤离"));
			FinishMission(IsPlayerInDepositZone(), false);
		}
	}
	else if (Phase == ERecycleMissionPhase::ExtractionHold)
	{
		ExtractionHoldRemaining = FMath::Max(0.0f, ExtractionHoldRemaining - DeltaSeconds);
		if (ExtractionHoldRemaining <= 0.0f)
		{
			FinishMission(IsPlayerInDepositZone(), false);
		}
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

bool ARecycleGameMode::TriggerScanPulse()
{
	if (!bMissionStarted || bMissionFinished) { return false; }
	URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this);
	if (ScanCooldownRemaining > 0.0f)
	{
		if (Soundscape) { Soundscape->PlayCommandReject(); }
		SetCommandFeedback(FString::Printf(TEXT("扫描模块冷却中（%.0f秒）"), FMath::CeilToFloat(ScanCooldownRemaining)));
		return false;
	}

	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const FVector Origin = Player ? Player->GetActorLocation() : GetDepositCenter();
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	LastScanTime = Now;
	ScanActiveRemaining = ScanActiveDuration;
	ScanCooldownRemaining = ScanCooldownDuration;
	if (!bPortalDiscovered)
	{
		PortalPingRemaining = ScanActiveDuration;
	}

	ScannedJunkItems.Reset();
	const float ScanRSq = ScanRadius * ScanRadius;
	for (ARecycleJunkActor* Junk : JunkItems)
	{
		if (!Junk || Junk->IsSecured() || Junk->IsCarried()) { continue; }
		if (FVector::DistSquared(Junk->GetActorLocation(), Origin) <= ScanRSq)
		{
			ScannedJunkItems.Add(Junk);
		}
	}

	int32 AlertedCount = 0;
	const float AlertRSq = ScanAlertRadius * ScanAlertRadius;
	for (ARecycleEnemyDrone* Enemy : EnemyDrones)
	{
		if (IsValid(Enemy) && FVector::DistSquared(Enemy->GetActorLocation(), Origin) <= AlertRSq)
		{
			Enemy->AlertToLocation(Origin);
			++AlertedCount;
		}
	}

	if (Soundscape) { Soundscape->PlayScanPulse(); }
	const FString PortalPingSuffix = !bPortalDiscovered ? TEXT(" · 已捕捉远方裂隙方位") : TEXT("");
	SetCommandFeedback(AlertedCount > 0
		? FString::Printf(TEXT("声波扫描 · 发现 %d 处信号%s（惊动 %d 架敌机）"), ScannedJunkItems.Num(), *PortalPingSuffix, AlertedCount)
		: FString::Printf(TEXT("声波扫描 · 发现 %d 处信号%s"), ScannedJunkItems.Num(), *PortalPingSuffix));
	UE_LOG(LogERRecycle, Log, TEXT("[Recycle] scan pulse found=%d alerted=%d portalDiscovered=%d"),
		ScannedJunkItems.Num(), AlertedCount, (int32)bPortalDiscovered);
	return true;
}

bool ARecycleGameMode::TryStartExtractionHold()
{
	if (!bMissionStarted || bMissionFinished || Phase != ERecycleMissionPhase::Scavenging) { return false; }
	if (!IsNearDepositBeacon())
	{
		if (URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this))
		{
			Soundscape->PlayCommandReject();
		}
		SetCommandFeedback(TEXT("需靠近折跃传送门方可启动稳定程序"));
		return false;
	}

	if (!bPortalDiscovered)
	{
		DiscoverPortal();
	}

	Phase = ERecycleMissionPhase::ExtractionHold;
	ExtractionHoldRemaining = ExtractionHoldDuration;
	if (DepositZone)
	{
		DepositZone->SetExtractionHoldActive(true);
	}
	if (URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this))
	{
		Soundscape->PlayExtractAlarm();
	}

	const FVector BeaconCenter = GetDepositCenter();
	if (!bSmokeTest)
	{
		SpawnSingleEnemyAtPerimeter(BeaconCenter, 5800.0f, 7600.0f, NextEnemySpawnIndex++, false, true);
		SpawnSingleEnemyAtPerimeter(BeaconCenter, 5800.0f, 7600.0f, NextEnemySpawnIndex++, true, true);
	}
	for (ARecycleEnemyDrone* Enemy : EnemyDrones)
	{
		if (IsValid(Enemy))
		{
			Enemy->SetExtractionAlert(BeaconCenter);
		}
	}

	SetCommandFeedback(FString::Printf(TEXT("折跃传送门稳定中 · 坚守 %.0f 秒"), ExtractionHoldDuration));
	UE_LOG(LogERRecycle, Log, TEXT("[Recycle] extraction hold started duration=%.1f"), ExtractionHoldDuration);
	return true;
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
	URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this);
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	auto RecordReject = [&](const TCHAR* Msg) -> bool
	{
		LastCommandTime = Now;
		bLastCommandAccepted = false;
		SetCommandFeedback(Msg);
		if (Soundscape) { Soundscape->PlayCommandReject(); }
		return false;
	};

	if (!Junk || !Junk->IsAvailableForPickup())
	{
		return RecordReject(TEXT("该物资不可回收：已被搬运或已入库"));
	}
	if (IsJunkAssigned(Junk))
	{
		UE_LOG(LogERRecycle, Log, TEXT("[Recycle] command rejected: already assigned junk=%s"), *Junk->GetDisplayName());
		return RecordReject(TEXT("已有无人机前往该物资"));
	}
	if (!DepositZone)
	{
		return RecordReject(TEXT("回收区离线"));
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
		UE_LOG(LogERRecycle, Log, TEXT("[Recycle] command rejected: all drones transporting"));
		return RecordReject(TEXT("无人机全部在运输中，等待返航"));
	}
	if (!BestDrone->AssignPickup(Junk, DepositZone->GetActorLocation()))
	{
		UE_LOG(LogERRecycle, Log, TEXT("[Recycle] command rejected: assign failed junk=%s"), *Junk->GetDisplayName());
		return RecordReject(TEXT("无人机拒绝接单：目标状态异常"));
	}

	LastCommandTime = Now;
	bLastCommandAccepted = true;
	if (Soundscape) { Soundscape->PlayCommandConfirm(); }
	SetCommandFeedback(FString::Printf(TEXT("无人机%d 出发：%s · 估价 %d"),
		BestDrone->GetFollowSlot() + 1, *Junk->GetDisplayName(), Junk->GetEstimatedValue()));
	UE_LOG(LogERRecycle, Log, TEXT("[Recycle] command drone=%d junk=%s value=%d"),
		BestDrone->GetFollowSlot() + 1, *Junk->GetDisplayName(), Junk->GetEstimatedValue());
	return true;
}

void ARecycleGameMode::FinishMissionEarly()
{
	if (!bMissionStarted || bMissionFinished) { return; }
	SetCommandFeedback(TEXT("紧急中止 · 执行撤离结算"));
	FinishMission(IsPlayerInDepositZone(), false);
}

void ARecycleGameMode::NotifyEnemyHit(bool bKilled)
{
	LastHitConfirmTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	bLastHitWasKill = bKilled;
	if (URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this))
	{
		Soundscape->PlayHitConfirm(bKilled);
	}
}

void ARecycleGameMode::NotifyEnemyDroneDestroyed(ARecycleEnemyDrone* EnemyDrone, int32 EnemyIndex)
{
	bool bWasInterceptor = false;
	for (int32 i = EnemyDrones.Num() - 1; i >= 0; --i)
	{
		if (!EnemyDrones[i] || EnemyDrones[i] == EnemyDrone)
		{
			if (EnemyDrones[i] == EnemyDrone && EnemyDrone->GetRole() == ERecycleEnemyRole::Interceptor)
			{
				bWasInterceptor = true;
			}
			EnemyDrones.RemoveAt(i);
		}
	}
	if (!EnemyDrone) { return; }

	++EnemiesDestroyed;
	FVector Ground = EnemyDrone->GetActorLocation();
	FVector Traced;
	if (TraceGroundLocation(Ground, Traced)) { Ground = Traced; }
	const ERecycleJunkType Type = (bWasInterceptor || EnemyIndex % 2 == 0) ? ERecycleJunkType::DroneCore : ERecycleJunkType::MachinePart;
	if (ARecycleJunkActor* Junk = ARecycleJunkActor::SpawnJunk(GetWorld(), Type, Ground, MissionRng.FRandRange(0.0f, 360.0f)))
	{
		JunkItems.Add(Junk);
		SetCommandFeedback(Type == ERecycleJunkType::DroneCore
			? TEXT("掠夺机击毁：高价值无人机核心已坠地")
			: TEXT("掠夺机击毁：掉落损坏机械件"));
	}
}

void ARecycleGameMode::FinishMission(bool bExtractedCleanly, bool bPlayerDowned)
{
	if (bMissionFinished) { return; }
	bMissionFinished = true;
	Phase = ERecycleMissionPhase::Finished;
	UpdateSecuredItems();

	MissionResult = FRecycleMissionResult();
	MissionResult.bValid = true;
	MissionResult.SecondsUsed = FMath::FloorToInt(MissionElapsed);
	MissionResult.LooseCount = 0;
	MissionResult.bExtractedCleanly = bExtractedCleanly;
	MissionResult.bPlayerDowned = bPlayerDowned;
	MissionResult.EnemiesDestroyed = EnemiesDestroyed;

	TMap<ERecycleJunkType, int32> Counts;
	TMap<ERecycleJunkType, int32> ValueByType;
	for (ARecycleJunkActor* Junk : JunkItems)
	{
		if (!Junk) { continue; }
		if (Junk->IsSecured() || (DepositZone && DepositZone->ContainsLocation(Junk->GetActorLocation())))
		{
			Counts.FindOrAdd(Junk->GetJunkType())++;
			ValueByType.FindOrAdd(Junk->GetJunkType()) += Junk->GetEstimatedValue();
			if (Junk->GetIntegrity() < 0.99f)
			{
				++MissionResult.DamagedItemsCount;
			}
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
		Stock.TotalValue = ValueByType.FindRef(Pair.Key);
		MissionResult.Items.Add(Stock);
		MissionResult.RecoveredCount += Pair.Value;
		MissionResult.RecoveredValue += Stock.TotalValue;
	}

	if (URecycleStashSubsystem* Stash = URecycleStashSubsystem::Get(this))
	{
		Stash->AddRecoveredItems(MissionResult);
	}
	if (UStockMarketSubsystem* Market = UStockMarketSubsystem::Get(this))
	{
		Market->ApplyRecycleMissionReport(MissionResult);
	}

	for (ARecycleEnemyDrone* Enemy : EnemyDrones)
	{
		if (IsValid(Enemy))
		{
			Enemy->StopCombatOnMissionEnd();
		}
	}

	UE_LOG(LogERRecycle, Log, TEXT("[Recycle] mission finished: recovered=%d value=%d loose=%d clean=%d downed=%d enemies=%d"),
		MissionResult.RecoveredCount, MissionResult.RecoveredValue, MissionResult.LooseCount,
		bExtractedCleanly ? 1 : 0, bPlayerDowned ? 1 : 0, EnemiesDestroyed);

	if (bSmokeTest)
	{
		GetWorldTimerManager().SetTimer(TravelTimer, this, &ARecycleGameMode::TravelBackToHall, 3.6f, false);
	}
	else if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		if (ARecycleHUD* RHUD = Cast<ARecycleHUD>(PC->GetHUD()))
		{
			RHUD->EnterMissionFinishedUI();
		}
		else if (ARecyclePlayerController* RPC = Cast<ARecyclePlayerController>(PC))
		{
			RPC->SetMissionFinishedInput(true);
		}
		if (UWorld* World = GetWorld())
		{
			UGameplayStatics::SetGamePaused(World, true);
		}
	}
}

void ARecycleGameMode::RequestReturnToHall()
{
	if (!bMissionFinished) { return; }
	if (UWorld* World = GetWorld())
	{
		UGameplayStatics::SetGamePaused(World, false);
	}
	TravelBackToHall();
}

void ARecycleGameMode::TravelBackToHall()
{
	if (UWorld* World = GetWorld())
	{
		UGameplayStatics::OpenLevel(World, FName(TEXT("/Game/Battle/Maps/Lvl_Hall")));
	}
}

float ARecycleGameMode::GetTimeRemaining() const
{
	return (Phase == ERecycleMissionPhase::ExtractionHold) ? ExtractionHoldRemaining : TimeRemaining;
}

float ARecycleGameMode::GetScanPulseElapsed() const
{
	return GetWorld() ? (GetWorld()->GetTimeSeconds() - LastScanTime) : 99.0f;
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

bool ARecycleGameMode::IsPlayerInDepositZone() const
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	return DepositZone && Player && DepositZone->ContainsLocation(Player->GetActorLocation());
}

bool ARecycleGameMode::IsNearDepositBeacon() const
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!DepositZone || !Player) { return false; }
	return FVector::Dist2D(Player->GetActorLocation(), DepositZone->GetActorLocation()) <= DepositRadius + 300.0f;
}

const FLegionWeatherSpec& ARecycleGameMode::GetWeatherSpec() const
{
	return FLegionWeatherSystem::GetSpec(ActiveWeatherPreset);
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

void ARecycleGameMode::ApplyRecycleTwilightMood()
{
	UWorld* World = GetWorld();
	if (!World) { return; }

	auto ApplyDarkPostProcess = [](FPostProcessSettings& Settings)
	{
		Settings.bOverride_AutoExposureBias = true;
		Settings.AutoExposureBias = -0.90f;
		Settings.bOverride_AutoExposureMinBrightness = true;
		Settings.AutoExposureMinBrightness = -0.35f;
		Settings.bOverride_AutoExposureMaxBrightness = true;
		Settings.AutoExposureMaxBrightness = 3.5f;
		Settings.bOverride_ColorSaturation = true;
		Settings.ColorSaturation = FVector4(0.66f, 0.70f, 0.78f, 1.0f);
		Settings.bOverride_ColorGain = true;
		Settings.ColorGain = FVector4(0.94f, 0.97f, 1.03f, 1.0f);
		Settings.bOverride_VignetteIntensity = true;
		Settings.VignetteIntensity = 0.62f;
	};

	bool bFoundUnboundPPV = false;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!Actor) { continue; }

		if (ADirectionalLight* Sun = Cast<ADirectionalLight>(Actor))
		{
			if (UDirectionalLightComponent* LC = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
			{
				LC->SetMobility(EComponentMobility::Movable);
				FRotator SunRot = Sun->GetActorRotation();
				SunRot.Pitch = FMath::Clamp(SunRot.Pitch, -9.0f, -5.5f);
				Sun->SetActorRotation(SunRot);
				LC->SetIntensity(FMath::Clamp(LC->Intensity * 0.24f, 0.70f, 1.45f));
				const FLinearColor CoolTwilight = FMath::Lerp(LC->GetLightColor(), FLinearColor(0.50f, 0.64f, 0.88f, 1.0f), 0.55f);
				LC->SetLightColor(CoolTwilight);
			}
		}
		else if (ASkyLight* Sky = Cast<ASkyLight>(Actor))
		{
			if (USkyLightComponent* SC = Sky->GetLightComponent())
			{
				SC->SetMobility(EComponentMobility::Movable);
				SC->SetIntensity(FMath::Clamp(SC->Intensity * 0.22f, 0.14f, 0.25f));
				SC->SetLightColor(FLinearColor(0.40f, 0.50f, 0.68f, 1.0f));
				SC->RecaptureSky();
			}
		}
		else if (AExponentialHeightFog* Fog = Cast<AExponentialHeightFog>(Actor))
		{
			if (UExponentialHeightFogComponent* FC = Fog->GetComponent())
			{
				FC->SetMobility(EComponentMobility::Movable);
				FC->SetVolumetricFog(true);
				FC->SetFogDensity(FMath::Max(FC->FogDensity, 0.020f));
				FC->SetVolumetricFogExtinctionScale(2.0f);
				FC->SetVolumetricFogScatteringDistribution(0.65f);
				FC->SetVolumetricFogDistance(7500.0f);
				FC->SetFogInscatteringColor(FC->FogInscatteringLuminance * FLinearColor(0.20f, 0.23f, 0.30f, 1.0f));
				FC->SetVolumetricFogAlbedo(FColor(150, 170, 195, 255));
			}
		}
		else if (APostProcessVolume* PPV = Cast<APostProcessVolume>(Actor))
		{
			if (PPV->bUnbound)
			{
				bFoundUnboundPPV = true;
			}
			ApplyDarkPostProcess(PPV->Settings);
		}
	}

	if (!bFoundUnboundPPV)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (APostProcessVolume* DarkPPV = World->SpawnActor<APostProcessVolume>(APostProcessVolume::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params))
		{
			DarkPPV->bUnbound = true;
			DarkPPV->Priority = 10.0f;
			ApplyDarkPostProcess(DarkPPV->Settings);
		}
	}

	UE_LOG(LogERRecycle, Log, TEXT("[Recycle] twilight mood applied (volumetric fog + dark EV)"));
}

void ARecycleGameMode::DiscoverPortal()
{
	if (bPortalDiscovered) { return; }
	bPortalDiscovered = true;
	PortalPingRemaining = 0.0f;

	if (URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this))
	{
		Soundscape->PlayPortalDiscoveredElegy();
	}
	if (UERSacredMusicSubsystem* Sacred = UERSacredMusicSubsystem::Get(this))
	{
		Sacred->TriggerSacredAccent();
	}

	const FVector PortalCenter = GetDepositCenter();
	for (ARecycleDrone* Drone : Drones)
	{
		if (IsValid(Drone) && Drone->GetState() == ERecycleDroneState::EscortingCargo)
		{
			Drone->RedirectToPortal(PortalCenter);
		}
	}

	SetCommandFeedback(TEXT("已发现折跃传送门 · 无人机转运入库，抵达后按 E 启动折跃稳定"));
	UE_LOG(LogERRecycle, Log, TEXT("[Recycle] portal discovered at %s"), *PortalCenter.ToCompactString());
}

void ARecycleGameMode::NotifyPlayerGunshot(const FVector& ShotLocation)
{
	if (!bMissionStarted || bMissionFinished) { return; }
	constexpr float GunshotAlertRadiusSq = 5500.0f * 5500.0f;
	for (ARecycleEnemyDrone* Enemy : EnemyDrones)
	{
		if (IsValid(Enemy) && FVector::DistSquared(Enemy->GetActorLocation(), ShotLocation) <= GunshotAlertRadiusSq)
		{
			Enemy->AlertToLocation(ShotLocation);
		}
	}
}

void ARecycleGameMode::UpdatePortalDiscoveryAndDread(float DeltaSeconds)
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const ARecyclePlayerController* PC = Cast<ARecyclePlayerController>(UGameplayStatics::GetPlayerController(this, 0));

	if (!bPortalDiscovered && DepositZone && Player)
	{
		const FVector PlayerPos = Player->GetActorLocation();
		const FVector PortalPos = DepositZone->GetActorLocation();
		const float Dist2D = FVector::Dist2D(PlayerPos, PortalPos);
		bool bLookingAtPortal = false;
		if (PC && Dist2D <= 4200.0f)
		{
			FVector ViewLoc;
			FRotator ViewRot;
			PC->GetPlayerViewPoint(ViewLoc, ViewRot);
			const FVector ToPortalDir = ((PortalPos + FVector(0.0f, 0.0f, 440.0f)) - ViewLoc).GetSafeNormal();
			bLookingAtPortal = (FVector::DotProduct(ViewRot.Vector(), ToPortalDir) > 0.78f);
		}
		if (Dist2D <= 2800.0f || bLookingAtPortal)
		{
			DiscoverPortal();
		}
	}

	float NearestDist = 100000.0f;
	bool bAnyInSearchlight = false;
	bool bAnyLockingPlayer = false;
	bool bAnyInvestigatingNear = false;

	if (Player)
	{
		const FVector PlayerPos = Player->GetActorLocation();
		for (ARecycleEnemyDrone* Enemy : EnemyDrones)
		{
			if (!IsValid(Enemy)) { continue; }
			const float Dist = FVector::Dist(Enemy->GetActorLocation(), PlayerPos);
			NearestDist = FMath::Min(NearestDist, Dist);
			if (Enemy->IsPlayerInSearchlight()) { bAnyInSearchlight = true; }
			if ((Enemy->GetEnemyState() == ERecycleEnemyState::Locking || Enemy->GetEnemyState() == ERecycleEnemyState::Attacking)
				&& Enemy->GetCurrentTarget() == Player)
			{
				bAnyLockingPlayer = true;
			}
			if (Enemy->GetEnemyState() == ERecycleEnemyState::Investigate && Dist <= 4200.0f)
			{
				bAnyInvestigatingNear = true;
			}
		}
	}

	if (bAnyLockingPlayer)
	{
		PlayerStealthState = ERecycleStealthState::Locked;
	}
	else if (bAnyInSearchlight)
	{
		PlayerStealthState = ERecycleStealthState::SearchlightExposed;
	}
	else if (PC && PC->IsFlashlightOn())
	{
		PlayerStealthState = ERecycleStealthState::FlashlightExposed;
	}
	else
	{
		PlayerStealthState = ERecycleStealthState::Hidden;
	}

	float TargetDread = FMath::Clamp(1.0f - (NearestDist - 900.0f) / 3600.0f, 0.0f, 0.68f);
	if (bAnyInvestigatingNear)
	{
		TargetDread = FMath::Min(0.85f, TargetDread + 0.25f);
	}
	if (bAnyInSearchlight)
	{
		TargetDread = FMath::Max(TargetDread, 0.90f);
	}
	if (bAnyLockingPlayer || Phase == ERecycleMissionPhase::ExtractionHold)
	{
		TargetDread = 1.0f;
	}

	CurrentDreadIntensity = FMath::FInterpTo(CurrentDreadIntensity, TargetDread, DeltaSeconds, 2.0f);
	if (URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this))
	{
		Soundscape->SetDreadIntensity(CurrentDreadIntensity);
	}
}
