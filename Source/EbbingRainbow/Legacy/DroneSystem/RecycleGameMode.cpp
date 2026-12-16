// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/DroneSystem/RecycleGameMode.h"

#include "Audio/ERSacredMusicSubsystem.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Core/ERLog.h"
#include "Legacy/DroneSystem/RecycleDepositZone.h"
#include "Legacy/DroneSystem/RecycleDrone.h"
#include "Legacy/DroneSystem/RecycleEnemyDrone.h"
#include "Legacy/DroneSystem/RecycleJunkActor.h"
#include "Legacy/DroneSystem/RecycleHUD.h"
#include "Legacy/DroneSystem/RecyclePlayerController.h"
#include "Legacy/DroneSystem/RecyclePoiActor.h"
#include "Legacy/DroneSystem/RecycleValley.h"
#include "Legacy/DroneSystem/RecycleSoundscapeSubsystem.h"
#include "Legacy/DroneSystem/RecycleStashSubsystem.h"
#include "Legacy/DroneSystem/RecycleUpgradeSubsystem.h"
#include "Legacy/Stock/StockMarketSubsystem.h"
#include "Legacy/Legion/FPS/LegionCommanderCharacter.h"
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
	if (URecycleUpgradeSubsystem* Upgrades = URecycleUpgradeSubsystem::Get(this))
	{
		UpgradesChangedHandle = Upgrades->OnUpgradesChanged.AddUObject(this, &ARecycleGameMode::HandleUpgradesChanged);
	}
	GetWorldTimerManager().SetTimer(InitTimer, this, &ARecycleGameMode::InitializeMission, 0.75f, false);
}

void ARecycleGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UpgradesChangedHandle.IsValid())
	{
		if (URecycleUpgradeSubsystem* Upgrades = URecycleUpgradeSubsystem::Get(this))
		{
			Upgrades->OnUpgradesChanged.Remove(UpgradesChangedHandle);
		}
		UpgradesChangedHandle.Reset();
	}
	Super::EndPlay(EndPlayReason);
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
	Valley = Cast<ARecycleValley>(UGameplayStatics::GetActorOfClass(this, ARecycleValley::StaticClass()));
	if (Valley)
	{
		UE_LOG(LogERRecycle, Log, TEXT("[Valley] loaded monuments=%d aprons=%d sites=%d portals=%d"),
			Valley->Monuments.Num(), Valley->LoadingAprons.Num(), Valley->MissionSites.Num(), Valley->PortalSites.Num());
	}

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
		if (Valley && !Valley->PortalSites.IsEmpty())
		{
			const int32 Pad = MissionRng.RandRange(0, Valley->PortalSites.Num()-1);
			bFoundPortalGround = TraceGroundLocation(Valley->PortalSites[Pad], DepositGround);
			UE_LOG(LogERRecycle, Log, TEXT("[Valley] portal pad=%d ground=%s"), Pad, *DepositGround.ToString());
		}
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

	// Day 4 场景 POI：传送门落位后生成（避让传送门），并先于物资散布完成排除区登记。
	SpawnPoiStructures(StartPos, DepositGround);

	const URecycleUpgradeSubsystem* Upgrades = URecycleUpgradeSubsystem::Get(this);
	if (Upgrades)
	{
		ScanCooldownDuration = Upgrades->GetScanCooldownDuration();
		ScanRadius = Upgrades->GetScanRadius();
		ScanAlertRadius = Upgrades->GetScanAlertRadius();
	}

	bool bShortageActive = false;
	if (bSmokeTest)
	{
		DroneCount = 4;
		JunkCount = ERecycleJunkCatalog::ExpectedTypeCount;
		EnemyDroneCount = 0;
		ScatterMinRadius = 1600.0f;
		ScatterMaxRadius = 4200.0f;
		MissionDuration = 90.0f;
		TimeRemaining = MissionDuration;
		UE_LOG(LogERRecycle, Log, TEXT("[RecycleSmoke] enabled"));
	}
	else
	{
		DroneCount = Upgrades ? Upgrades->GetDroneFleetCap() : 2;
		if (const URecycleStashSubsystem* Stash = URecycleStashSubsystem::Get(this))
		{
			if (Stash->HasResourceShortage())
			{
				bShortageActive = true;
				DroneCount = FMath::Clamp(DroneCount - 1, 1, 2);
			}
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
		? FString::Printf(TEXT("维生/电力短缺：仅 %d 架无人机可出勤 · 寻觅深林折跃门并回收补给"), DroneCount)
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

bool ARecycleGameMode::IsPointInsidePoiExclusion(const FVector& WorldPos, float ExtraMarginCm) const
{
	if (Valley && Valley->InsideMonument(WorldPos, ExtraMarginCm)) { return true; }
	for (const ARecyclePoiActor* Poi : PoiActors)
	{
		if (Poi && Poi->IsPointInsideExclusion(WorldPos, ExtraMarginCm)) { return true; }
	}
	return false;
}

void ARecycleGameMode::SpawnPoiStructures(const FVector& StartPos, const FVector& PortalGround)
{
	PoiActors.Reset();

	// 确定性候选表：半径沿用散布环带（近中圈木屋 / 中圈掩体 / 中远圈残骸带），角度逐次旋转 15° 试探落点。
	struct FPoiSpec { ERecyclePoiKind Kind; float RadiusCm; float AngleDeg; float YawOffsetDeg; };
	const FPoiSpec Specs[] = {
		{ ERecyclePoiKind::ObservationCabin, 3800.0f, 40.0f, 15.0f },
		{ ERecyclePoiKind::ObservationCabin, 4600.0f, 165.0f, -10.0f },
		{ ERecyclePoiKind::Bunker07, 6400.0f, 285.0f, -5.0f },
		{ ERecyclePoiKind::WreckageField, 8600.0f, 210.0f, 25.0f },
	};
	const float RadiusOffsets[] = { 0.0f, -500.0f, 500.0f, -1000.0f, 1000.0f };
	const FVector StartXY(StartPos.X, StartPos.Y, 0.0f);

	const auto SpawnAtGround = [this](int32 StationIndex, const FVector& Ground, const FRotator& YawRot) -> bool
	{
		const FTransform Transform(YawRot, Ground + FVector(0.0f, 0.0f, -10.0f), FVector::OneVector);
		ARecyclePoiActor* Poi = GetWorld()->SpawnActorDeferred<ARecyclePoiActor>(
			ARecyclePoiActor::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Poi) { return false; }
		if (!Poi->ConfigureStation(StationIndex)) { Poi->Destroy(); return false; }
		Poi->FinishSpawning(Transform);
		PoiActors.Add(Poi);
		return true;
	};

	// Use the authored stations in this map. Only missing anchors need the old spawn search.
	TMap<int32,ARecyclePoiActor*> Placed;
	for (TActorIterator<ARecyclePoiActor> It(GetWorld()); It; ++It)
	{
		const int32 Slot = It->GetStationIndex();
		if (Slot >= 0 && Slot < UE_ARRAY_COUNT(Specs) && It->GetPoiKind()==Specs[Slot].Kind)
		{
			Placed.Add(Slot,*It);
		}
	}
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Specs); ++Index)
	{
		const FPoiSpec& Spec = Specs[Index];
		if (ARecyclePoiActor* Station = Placed.FindRef(Index))
		{
			PoiActors.Add(Station);
			continue;
		}
		if (Valley && Valley->MissionSites.Num() == UE_ARRAY_COUNT(Specs))
		{
			const FVector Pad = Valley->MissionSites[Index].GetLocation();
			if (FVector::Dist2D(Pad,PortalGround) > DepositRadius + ARecyclePoiActor::GetExclusionRadiusForKind(Spec.Kind)
				&& SpawnAtGround(Index,Pad,Valley->MissionSites[Index].Rotator()))
			{
				UE_LOG(LogERRecycle, Log, TEXT("[RecyclePoi] baked kind=%d loc=%s"), static_cast<int32>(Spec.Kind), *Pad.ToString());
				continue;
			}
		}
		bool bSpawned = false;
		FVector BestGround = FVector::ZeroVector;
		float BestSlopeCm = MAX_FLT;
		bool bHasBest = false;

		for (int32 Attempt = 0; Attempt < 24 && !bSpawned; ++Attempt)
		{
			const float AngleRad = FMath::DegreesToRadians(Spec.AngleDeg + Attempt * 15.0f);
			const float Radius = Spec.RadiusCm + RadiusOffsets[Attempt % UE_ARRAY_COUNT(RadiusOffsets)];
			const FVector CandidateXY = StartXY + FVector(FMath::Cos(AngleRad) * Radius, FMath::Sin(AngleRad) * Radius, 0.0f);

			FVector Ground;
			if (!TraceGroundLocation(CandidateXY, Ground)) { continue; }
			if (FVector::Dist2D(Ground, PortalGround) < 2300.0f ||
				IsPointInsidePoiExclusion(Ground, ARecyclePoiActor::GetExclusionRadiusForKind(Spec.Kind) + 800.f)) { continue; }

			// 中心与四向采样点的高差即坡度代理；前半程严格、后半程放宽，仍失败则用最优候选兜底。
			float MinZ = Ground.Z;
			float MaxZ = Ground.Z;
			bool bSamplesOk = true;
			const FVector SampleOffsets[] = {
				FVector(550, 0, 0), FVector(-550, 0, 0), FVector(0, 550, 0), FVector(0, -550, 0),
			};
			for (const FVector& Offset : SampleOffsets)
			{
				FVector SampleGround;
				if (!TraceGroundLocation(FVector(Ground.X + Offset.X, Ground.Y + Offset.Y, Ground.Z), SampleGround))
				{
					bSamplesOk = false;
					break;
				}
				MinZ = FMath::Min(MinZ, SampleGround.Z);
				MaxZ = FMath::Max(MaxZ, SampleGround.Z);
			}
			const float SlopeCm = bSamplesOk ? (MaxZ - MinZ) : MAX_FLT;
			if (SlopeCm < BestSlopeCm)
			{
				BestSlopeCm = SlopeCm;
				BestGround = Ground;
				bHasBest = true;
			}

			const float SlopeLimit = (Attempt < 12) ? 320.0f : 560.0f;
			if (SlopeCm > SlopeLimit) { continue; }

			bSpawned = SpawnAtGround(Index, Ground, FRotator(0,(StartPos-Ground).Rotation().Yaw+Spec.YawOffsetDeg,0));
			if (bSpawned)
			{
				UE_LOG(LogERRecycle, Log, TEXT("[RecyclePoi] placed kind=%d radius=%.0f attempt=%d slope=%.0f loc=%s"),
					static_cast<int32>(Spec.Kind), Radius, Attempt, SlopeCm, *Ground.ToString());
			}
		}

		if (!bSpawned && bHasBest)
		{
			bSpawned = SpawnAtGround(Index, BestGround, FRotator(0,(StartPos-BestGround).Rotation().Yaw+Spec.YawOffsetDeg,0));
			if (bSpawned)
			{
				UE_LOG(LogERRecycle, Log, TEXT("[RecyclePoi] placed kind=%d fallback best slope=%.0f loc=%s"),
					static_cast<int32>(Spec.Kind), BestSlopeCm, *BestGround.ToString());
			}
			else
			{
				UE_LOG(LogERRecycle, Error, TEXT("[RecyclePoi] FAIL kind=%d fallback spawn failed loc=%s"),
					static_cast<int32>(Spec.Kind), *BestGround.ToString());
			}
		}
		if (!bSpawned)
		{
			UE_LOG(LogERRecycle, Error, TEXT("[RecyclePoi] FAIL kind=%d no ground candidate"), static_cast<int32>(Spec.Kind));
		}
	}

	const int32 TotalSpecs = static_cast<int32>(UE_ARRAY_COUNT(Specs));
	const bool bPassed = (PoiActors.Num() == TotalSpecs);
	if (bPassed)
	{
		UE_LOG(LogERRecycle, Log, TEXT("[RecyclePoi] PASS spawned=%d/%d"), PoiActors.Num(), TotalSpecs);
	}
	else
	{
		UE_LOG(LogERRecycle, Error, TEXT("[RecyclePoi] FAIL spawned=%d/%d"), PoiActors.Num(), TotalSpecs);
	}
}

ERecycleJunkType ARecycleGameMode::PickNaturalJunkType(FRandomStream& Rng, float Dist01) const
{
	return ERecycleJunkCatalog::PickNaturalType(Rng, Dist01);
}

void ARecycleGameMode::ScatterJunk(const FVector& Center)
{
	JunkItems.Reset();
	int32 Attempts = JunkCount * 20;
	const float RadiusSpan = FMath::Max(100.0f, ScatterMaxRadius - ScatterMinRadius);
	const TArray<ERecycleJunkType> CatalogTypes = ERecycleJunkCatalog::GetAllTypes();
	// Spend one normal slot per open apron. Preserve the catalog
	// smoke fixture, the total budget and the existing radial value curve.
	if (Valley && !bSmokeTest)
	{
		for (const FVector& Apron : Valley->LoadingAprons)
		{
			if (JunkItems.Num() >= JunkCount) { break; }
			FVector Ground;
			if (!TraceGroundLocation(Apron,Ground) || FMath::Abs(Apron.Z-Ground.Z)>35.f) { continue; }
			if (DepositZone && FVector::Dist2D(Ground,DepositZone->GetActorLocation()) < DepositRadius+350.f) { continue; }
			const float Dist01 = FMath::Clamp((FVector::Dist2D(Center,Ground)-ScatterMinRadius)/RadiusSpan,0.,1.);
			const ERecycleJunkType Type = PickNaturalJunkType(MissionRng,Dist01);
			if (auto* Junk = ARecycleJunkActor::SpawnJunk(GetWorld(),Type,Ground,MissionRng.FRandRange(0,360))) { JunkItems.Add(Junk); }
		}
		UE_LOG(LogERRecycle, Log, TEXT("[Valley] apron cargo=%d/%d"), JunkItems.Num(),Valley->LoadingAprons.Num());
	}
	while (JunkItems.Num() < JunkCount && Attempts-- > 0)
	{
		const float Angle = MissionRng.FRandRange(0.0f, 2.0f * PI);
		const float Radius = MissionRng.FRandRange(ScatterMinRadius, ScatterMaxRadius);
		const FVector XY = Center + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.0f);
		FVector Ground;
		if (!TraceGroundLocation(XY, Ground)) { continue; }
		// 交付区附近不放, 保证玩家至少要指挥无人机跑一段路。
		if (DepositZone && FVector::DistSquared2D(Ground, DepositZone->GetActorLocation()) < (DepositRadius + 350.0f) * (DepositRadius + 350.0f)) { continue; }
		// Random slots stay off the roofs and out of the dedicated aprons.
		if (IsPointInsidePoiExclusion(Ground)) { continue; }
		const float Dist01 = FMath::Clamp((Radius - ScatterMinRadius) / RadiusSpan, 0.0f, 1.0f);
		// 无头回归按目录顺序强制每型一件，不拿随机样本冒充 14 类覆盖。
		const ERecycleJunkType Type = bSmokeTest && CatalogTypes.IsValidIndex(JunkItems.Num())
			? CatalogTypes[JunkItems.Num()]
			: PickNaturalJunkType(MissionRng, Dist01);
		if (ARecycleJunkActor* Junk = ARecycleJunkActor::SpawnJunk(GetWorld(), Type, Ground, MissionRng.FRandRange(0.0f, 360.0f)))
		{
			JunkItems.Add(Junk);
		}
	}

	if (!bSmokeTest) { return; }
	FString CatalogError;
	if (!ERecycleJunkCatalog::ValidateCatalog(CatalogError))
	{
		UE_LOG(LogERRecycle, Error, TEXT("[RecycleCatalog] FAIL %s"), *CatalogError);
		return;
	}

	TSet<ERecycleJunkType> SpawnedTypes;
	int32 LoadedMeshCount = 0;
	int32 RadiantCount = 0;
	for (const ARecycleJunkActor* Junk : JunkItems)
	{
		if (!Junk) { continue; }
		SpawnedTypes.Add(Junk->GetJunkType());
		LoadedMeshCount += Junk->UsesCatalogMesh() ? 1 : 0;
		if (Junk->GetTypeInfo().Tier >= ERecycleJunkTier::T3Precision)
		{
			const FRecycleJunkTypeInfo& Info = Junk->GetTypeInfo();
			RadiantCount += (Info.GlowStrength > 0.0f && Info.RadiationVolume > 0.0f) ? 1 : 0;
		}
	}
	const bool bAllTypesSpawned = SpawnedTypes.Num() == CatalogTypes.Num();
	const bool bCatalogPassed = bAllTypesSpawned && LoadedMeshCount == JunkItems.Num() && RadiantCount == 7;
	UE_LOG(LogERRecycle, Log,
		TEXT("[RecycleCatalog] %s types=%d mesh=%d/%d tierCounts=3/4/4/3 valueRange=15..600 radiantT3T4=%d/7"),
		bCatalogPassed ? TEXT("PASS") : TEXT("FAIL"), SpawnedTypes.Num(), LoadedMeshCount, JunkItems.Num(), RadiantCount);
	if (!bCatalogPassed) { UE_LOG(LogERRecycle, Error, TEXT("[RecycleCatalog] mission catalog validation failed")); }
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
		bFound = TraceGroundLocation(Center + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.0f), Ground)
			&& !IsPointInsidePoiExclusion(Ground, 400.0f);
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
	if (Valley && Hit.GetActor() == Valley) { return false; }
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

	const URecycleUpgradeSubsystem* Upgrades = URecycleUpgradeSubsystem::Get(this);
	const float EffectiveCooldown = Upgrades ? Upgrades->GetScanCooldownDuration() : ScanCooldownDuration;
	const float EffectiveScanRadius = Upgrades ? Upgrades->GetScanRadius() : ScanRadius;
	const float EffectiveAlertRadius = Upgrades ? Upgrades->GetScanAlertRadius() : ScanAlertRadius;

	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const FVector Origin = Player ? Player->GetActorLocation() : GetDepositCenter();
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	LastScanTime = Now;
	ScanActiveRemaining = ScanActiveDuration;
	ScanCooldownRemaining = EffectiveCooldown;
	if (!bPortalDiscovered)
	{
		PortalPingRemaining = ScanActiveDuration;
	}

	ScannedJunkItems.Reset();
	const float ScanRSq = EffectiveScanRadius * EffectiveScanRadius;
	for (ARecycleJunkActor* Junk : JunkItems)
	{
		if (!Junk || Junk->IsSecured() || Junk->IsCarried()) { continue; }
		if (FVector::DistSquared(Junk->GetActorLocation(), Origin) <= ScanRSq)
		{
			ScannedJunkItems.Add(Junk);
		}
	}

	int32 AlertedCount = 0;
	const float AlertRSq = EffectiveAlertRadius * EffectiveAlertRadius;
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
			: TEXT("掠夺机击毁：掉落受损散热器"));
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

void ARecycleGameMode::HandleUpgradesChanged()
{
	const URecycleUpgradeSubsystem* Upgrades = URecycleUpgradeSubsystem::Get(this);
	if (!Upgrades) { return; }

	ScanCooldownDuration = Upgrades->GetScanCooldownDuration();
	ScanRadius = Upgrades->GetScanRadius();
	ScanAlertRadius = Upgrades->GetScanAlertRadius();

	if (!bMissionInitialized || bMissionFinished || bSmokeTest || !GetWorld()) { return; }

	int32 TargetCount = Upgrades->GetDroneFleetCap();
	if (const URecycleStashSubsystem* Stash = URecycleStashSubsystem::Get(this))
	{
		if (Stash->HasResourceShortage())
		{
			TargetCount = FMath::Clamp(TargetCount - 1, 1, 2);
		}
	}
	DroneCount = TargetCount;

	if (Drones.Num() < TargetCount)
	{
		const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
		const FVector BasePos = Player ? Player->GetActorLocation() : GetDepositCenter();
		for (int32 i = Drones.Num(); i < TargetCount; ++i)
		{
			const float Angle = (120.0f + i * 70.0f) * PI / 180.0f;
			const FVector Pos = BasePos + FVector(FMath::Cos(Angle) * 260.0f, FMath::Sin(Angle) * 260.0f, 230.0f + i * 35.0f);
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (ARecycleDrone* Drone = GetWorld()->SpawnActor<ARecycleDrone>(ARecycleDrone::StaticClass(), Pos, FRotator::ZeroRotator, Params))
			{
				Drone->SetFollowSlot(i);
				Drones.Add(Drone);
			}
		}
	}
}

