#include "Orbital/World/OrbitalSceneBuilder.h"
#include "Orbital/Framework/OrbitalReferenceFrameComponent.h"
#include "Campaign/Combat/ERCombatVFX.h"
#include "Orbital/World/OrbitalBuilder.h"
#include "Orbital/Combat/OrbitalSpiderBoss.h"
#include "Orbital/Caldera/OrbitalCalderaFracture.h"
#include "Orbital/Caldera/OrbitalCalderaShifter.h"
#include "Orbital/Player/OrbitalCharacter.h"
#include "Orbital/Framework/OrbitalDetailGrid.h"
#include "Orbital/World/OrbitalEditableActors.h"
#include "Orbital/Mode/OrbitalGameMode.h"
#include "Orbital/Glacier/OrbitalGlacierAtmosphere.h"
#include "Orbital/Framework/OrbitalGravitySubsystem.h"
#include "Orbital/Oasis/OrbitalHabitat.h"
#include "Orbital/Structures/OrbitalMonolithCube.h"
#include "Orbital/Structures/OrbitalPillarLinks.h"
#include "Orbital/World/OrbitalSolarLightingSubsystem.h"
#include "Orbital/World/OrbitalSolarSystem.h"
#include "Orbital/Structures/OrbitalZiplineSubsystem.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Core/ERLog.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

#if !UE_BUILD_SHIPPING
static FAutoConsoleCommandWithWorldAndArgs CmdShatterCaldera(
	TEXT("Orbital.ShatterCaldera"),
	TEXT("Orbital.ShatterCaldera [instant] - trigger Caldera borehole detonation."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const auto* Mode = World ? World->GetAuthGameMode<AOrbitalGameMode>() : nullptr;
		const auto* Stage = Mode ? Mode->GetStageActor() : nullptr;
		auto* Fracture = Stage ? Stage->GetCalderaFracture() : nullptr;
		if (!Fracture) return;
		const bool bInstant = Args.Num() > 0 && Args[0].Equals(TEXT("instant"), ESearchCase::IgnoreCase);
		Fracture->TriggerDetonation(nullptr, bInstant);
	}),
	ECVF_Cheat);

static FAutoConsoleCommandWithWorldAndArgs CmdResetCaldera(
	TEXT("Orbital.ResetCaldera"),
	TEXT("Orbital.ResetCaldera - restore Caldera to its intact borehole state."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const auto* Mode = World ? World->GetAuthGameMode<AOrbitalGameMode>() : nullptr;
		const auto* Stage = Mode ? Mode->GetStageActor() : nullptr;
		if (auto* Fracture = Stage ? Stage->GetCalderaFracture() : nullptr)
		{
			Fracture->ResetToIntact();
		}
	}),
	ECVF_Cheat);

static FAutoConsoleCommandWithWorldAndArgs CmdReliquarySeed(
	TEXT("Orbital.ReliquarySeed"),
	TEXT("Orbital.ReliquarySeed <positive seed> - rebuild the interior from the dock or outside."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const auto* Mode = World ? World->GetAuthGameMode<AOrbitalGameMode>() : nullptr;
		auto* Stage = Mode ? Mode->GetStageActor() : nullptr;
		int32 Seed = 0;
		if (!Stage || Args.Num() != 1 || !LexTryParseString(Seed, *Args[0]) || !Stage->RequestReliquaryLayout(Seed))
		{
			UE_LOG(LogERWFC, Warning, TEXT("[Orbital] Use a new positive seed outside or at least 10 m back from the dock door. Wait for any pending reset."));
		}
	}),
	ECVF_Cheat);

static TAutoConsoleVariable<int32> CVarOrbitalFreezeOrbits(
	TEXT("Orbital.FreezeOrbits"),
	0,
	TEXT("Freeze solar system orbital motion when nonzero."),
	ECVF_Cheat);

static TAutoConsoleVariable<float> CVarOrbitalTimeScale(
	TEXT("Orbital.TimeScale"),
	1.0f,
	TEXT("Time scale multiplier for orbital revolution and axial spin."),
	ECVF_Cheat);
#endif

AOrbitalStageActor::AOrbitalStageActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;
}

void AOrbitalStageActor::DestroySpawnedStageActors()
{
	if (UOrbitalPillarLinks* Links = MeridianZiplines.Get())
	{
		Links->DestroyComponent();
	}
	MeridianZiplines.Reset();
	if (UOrbitalSolarLightingSubsystem* LightSub = UOrbitalSolarLightingSubsystem::Get(this))
	{
		LightSub->Shutdown();
	}
	Satellite.Shutdown();
	Reliquary.Shutdown();
	OasisTrial.Reset();

	ProjectileTargets.Reset();
	for (const TObjectPtr<AOrbitalTargetCore>& Target : Targets)
	{
		if (IsValid(Target)) Target->Destroy();
	}
	for (const TObjectPtr<AOrbitalMonolithCube>& Cube : MonolithCubes)
	{
		if (IsValid(Cube)) Cube->Destroy();
	}
	for (const TObjectPtr<AOrbitalGravityZone>& Zone : Zones)
	{
		if (IsValid(Zone)) Zone->Destroy();
	}
	for (FOrbitalBodyRuntime& Body : Bodies)
	{
		if (AOrbitalOrbitPivot* Pivot = Body.Pivot.Get(); IsValid(Pivot))
		{
			Pivot->Destroy();
		}
	}
	if (AOrbitalGlacierAtmosphere* Atmo = GlacierAtmosphere.Get(); IsValid(Atmo))
	{
		Atmo->Destroy();
	}
	Bodies.Reset();
	Zones.Reset();
	Targets.Reset();
	MonolithCubes.Reset();
	RootedMaterials.Reset();
	CalderaFracture.Reset();
	CalderaShifter.Reset();
	GlacierAtmosphere.Reset();
}

void AOrbitalStageActor::BuildStage(int32 Seed)
{
	const double Start = FPlatformTime::Seconds();
	SolarSimTime = 0.0;
	DestroySpawnedStageActors();

	FOrbitalBuilder Builder(*this);
	Builder.BuildSky();
	Builder.BuildSolarSystem(Seed);
	if (UOrbitalSolarLightingSubsystem* LightSub = UOrbitalSolarLightingSubsystem::Get(this))
	{
		LightSub->InitializeForStage(*this, SolarKey.Get());
	}

	if (const FOrbitalBodyRuntime* OasisBody = FindBodyByKind(EOrbitalBodyKind::BarrelStation))
	{
		if (OasisBody->Pivot.IsValid())
		{
			// 恒星目标锁定固定占用 Bodies.Num()，伴飞卫星使用 Bodies.Num() + 1 避免 BodyIndex 冲突！
			Satellite.Initialize(*this, *OasisBody, Bodies.Num() + 1);
			if (auto* Field = Satellite.Frame.PrimaryZone.Get()) Zones.Add(Field);
			OasisTrial.Initialize(*this, *OasisBody->Pivot, Cast<AOrbitalHabitat>(OasisBody->PrimaryActor.Get()), Seed);
		}
	}

	for (FOrbitalBodyRuntime& Body : Bodies)
	{
		AOrbitalOrbitPivot* Pivot = Body.Pivot.Get();
		if (!IsValid(Pivot)) continue;
		Pivot->BodyIndex = Body.BodyIndex;
		if (AActor* Source = Body.PrimaryActor.Get())
		{
			TInlineComponentArray<UOrbitalDetailSource*> Sources(Source);
			for (const UOrbitalDetailSource* Details : Sources)
			{
				for (const FOrbitalDetailPlacement& Placement : Details->Placements)
				{
					if (Pivot->DetailGrid)
					{
						Pivot->DetailGrid->RegisterDetail(Placement);
					}
				}
			}
		}
	}

	ProjectileTargets.Rebuild(*this);
	UE_LOG(LogERWFC, Log, TEXT("[Orbital] SolarStage seed=%d bodies=%d zones=%d cores=%d build=%.1fms"),
		Seed, Bodies.Num(), Zones.Num(), Targets.Num(), 1000. * (FPlatformTime::Seconds() - Start));
}

void AOrbitalStageActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UOrbitalPillarLinks* Links = MeridianZiplines.Get())
	{
		Links->DestroyComponent();
	}
	MeridianZiplines.Reset();
	if (UOrbitalSolarLightingSubsystem* LightSub = UOrbitalSolarLightingSubsystem::Get(this))
	{
		LightSub->Shutdown();
	}
	Satellite.Shutdown();
	Reliquary.Shutdown();
	OasisTrial.Reset();
	ProjectileTargets.Reset();
	RootedMaterials.Reset();
	Super::EndPlay(EndPlayReason);
}

bool AOrbitalStageActor::FindAimedZipline(const AOrbitalCharacter& Hero, FOrbitalZiplineHit& OutHit) const
{
	if (UOrbitalZiplineSubsystem* ZipSub = UOrbitalZiplineSubsystem::Get(this))
	{
		return ZipSub->FindAimedZipline(Hero, OutHit, false);
	}
	return false;
}

bool AOrbitalStageActor::TryBoardZipline(AOrbitalCharacter& Hero) const
{
	if (UOrbitalZiplineSubsystem* ZipSub = UOrbitalZiplineSubsystem::Get(this))
	{
		return ZipSub->TryBoardZipline(Hero);
	}
	return false;
}

void AOrbitalStageActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	float EffectiveScale = 1.f;
#if !UE_BUILD_SHIPPING
	if (CVarOrbitalFreezeOrbits.GetValueOnGameThread() != 0)
	{
		EffectiveScale = 0.f;
	}
	else
	{
		EffectiveScale = FMath::Max(0.f, CVarOrbitalTimeScale.GetValueOnGameThread());
	}
#endif

	const double EffectiveDt = bOrbitsPaused ? 0.0 : (double(DeltaSeconds) * double(EffectiveScale));
	if (EffectiveDt <= 1e-6)
	{
		for (FOrbitalBodyRuntime& Body : Bodies)
		{
			Body.PrevTransform = Body.CurrTransform;
			Body.LinearVelocity = FVector::ZeroVector;
			Body.AngularVelocityWorld = FVector::ZeroVector;
		}
		Satellite.Frame.PrevTransform = Satellite.Frame.CurrTransform;
		Satellite.Frame.LinearVelocity = Satellite.Frame.AngularVelocityWorld = FVector::ZeroVector;
		if (UOrbitalCalderaShiftComponent* Shifter = CalderaShifter.Get())
		{
			Shifter->SnapToTime(SolarSimTime);
		}
		if (AOrbitalGlacierAtmosphere* Atmo = GlacierAtmosphere.Get())
		{
			const UWorld* World = GetWorld();
			const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			const APawn* Viewer = PC ? PC->GetPawn() : nullptr;
			Atmo->Update(SolarSimTime, GetSunLocation(), Viewer ? Viewer->GetActorLocation() : FVector::ZeroVector);
		}
		StreamDetails();
		return;
	}

	const double FrameStartSeconds = SolarSimTime;
	SolarSimTime += EffectiveDt;
	const FVector SunLoc = GetSunLocation();

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Orbital_EvaluateBodies);
		for (FOrbitalBodyRuntime& Body : Bodies)
		{
			if (Body.BodyKind == EOrbitalBodyKind::Planet)
			{
				if (const auto* Planet = Cast<AOrbitalPlanetActor>(Body.PrimaryActor.Get());
					Planet && !Planet->bIceWorld && Planet->bUseOrbit)
				{
					Body.RebaseAxialSpinRate(Planet->Orbit.AxialSpinDegPerSec, FrameStartSeconds);
				}
			}
			Body.AdvanceKinematics(SolarSimTime, SunLoc, EffectiveScale);
		}
		if (const auto* Oasis = FindBodyByKind(EOrbitalBodyKind::BarrelStation))
		{
			Satellite.Evaluate(*Oasis, SolarSimTime, EffectiveScale);
		}
	}

	// Publish all ephemerides before any component transform or overlap callbacks run.
	for (FOrbitalBodyRuntime& Body : Bodies)
	{
		AOrbitalOrbitPivot* Pivot = Body.Pivot.Get();
		if (!IsValid(Pivot)) continue;
		TRACE_CPUPROFILER_EVENT_SCOPE(Orbital_MoveHierarchy);
		const FTransform& NextTransform = Body.CurrTransform;
		// Use ETeleportType::None during continuous orbital revolution so UE5 preserves PreviousLocalToWorld
		// for TSR and Motion Blur velocity buffers (making co-moving trees/structures stationary in the pilot's view).
		Pivot->SetActorLocationAndRotation(
			NextTransform.GetLocation(),
			NextTransform.GetRotation(),
			false,
			nullptr,
			ETeleportType::None);
	}
	Satellite.Publish(EffectiveDt);
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (UOrbitalCalderaFractureComponent* Fracture = CalderaFracture.Get())
	{
		AOrbitalCharacter* Hero = PC ? Cast<AOrbitalCharacter>(PC->GetPawn()) : nullptr;
		Fracture->Update(EffectiveDt, Hero);
	}
	if (UOrbitalCalderaShiftComponent* Shifter = CalderaShifter.Get())
	{
		Shifter->Update(SolarSimTime);
	}
	if (AOrbitalGlacierAtmosphere* Atmo = GlacierAtmosphere.Get())
	{
		const APawn* Viewer = PC ? PC->GetPawn() : nullptr;
		Atmo->Update(SolarSimTime, SunLoc, Viewer ? Viewer->GetActorLocation() : FVector::ZeroVector);
	}
	StreamDetails();
}

#if !UE_BUILD_SHIPPING
void AOrbitalStageActor::SetSmokeSolarSimTime(double NewTime)
{
	SolarSimTime = NewTime;
	if (UOrbitalCalderaShiftComponent* Shifter = CalderaShifter.Get())
	{
		Shifter->SnapToTime(SolarSimTime);
	}
	if (AOrbitalGlacierAtmosphere* Atmo = GlacierAtmosphere.Get())
	{
		const UWorld* World = GetWorld();
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		const APawn* Viewer = PC ? PC->GetPawn() : nullptr;
		Atmo->Update(SolarSimTime, GetSunLocation(), Viewer ? Viewer->GetActorLocation() : FVector::ZeroVector);
	}
	SyncLocalSolarLight();
}
#endif

bool AOrbitalStageActor::RequestReliquaryLayout(int32 Seed)
{
	const auto* Cube = FindBodyByKind(EOrbitalBodyKind::Reliquary);
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Viewer = PC ? PC->GetPawn() : nullptr;
	return Cube && Viewer && Reliquary.RequestLayout(Seed,
		Cube->CurrTransform.InverseTransformPositionNoScale(Viewer->GetActorLocation()));
}

void AOrbitalStageActor::SetReliquaryExitOpen(bool bShouldOpen)
{
	Reliquary.SetExitOpen(bShouldOpen);
}

bool AOrbitalStageActor::CanWakeReliquaryBoss() const
{
	const auto* Cube = FindBodyByKind(EOrbitalBodyKind::Reliquary);
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const APawn* Viewer = PC ? PC->GetPawn() : nullptr;
	return Cube && Viewer && Reliquary.CanWakeBoss(
		Cube->CurrTransform.InverseTransformPositionNoScale(Viewer->GetActorLocation()));
}

bool AOrbitalStageActor::TryWakeReliquaryBoss()
{
	const auto* Cube = FindBodyByKind(EOrbitalBodyKind::Reliquary);
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const APawn* Viewer = PC ? PC->GetPawn() : nullptr;
	return Cube && Viewer && Reliquary.TryWakeBoss(
		Cube->CurrTransform.InverseTransformPositionNoScale(Viewer->GetActorLocation()));
}

void AOrbitalStageActor::StreamDetails()
{
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Viewer = PC ? PC->GetPawn() : nullptr;
	if (!Viewer || Bodies.IsEmpty()) return;

	int32 RemainingOps = 24;
	const FVector Location = Viewer->GetActorLocation();
	if (const FOrbitalBodyRuntime* Cube = FindBodyByKind(EOrbitalBodyKind::Reliquary))
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Orbital_StreamReliquary);
		Reliquary.Update(Cube->CurrTransform.InverseTransformPositionNoScale(Location));
	}
	for (int32 I = 0; I < Bodies.Num() && RemainingOps > 0; ++I)
	{
		const FOrbitalBodyRuntime& Body = Bodies[(FirstStreamBody + I) % Bodies.Num()];
		AOrbitalOrbitPivot* Pivot = Body.Pivot.Get();
		if (!IsValid(Pivot) || !Pivot->DetailGrid) continue;
		Pivot->DetailGrid->UpdateViewer(Body.CurrTransform.InverseTransformPositionNoScale(Location), RemainingOps);
	}
	FirstStreamBody = (FirstStreamBody + 1) % Bodies.Num();
}

FVector AOrbitalStageActor::GetSunLocation() const
{
	return IsValid(SunActor) ? SunActor->GetActorLocation() : FVector::ZeroVector;
}

float AOrbitalStageActor::GetSunHeatAlpha(const FVector& WorldPoint) const
{
	return IsValid(SunActor) ? SunActor->GetHeatAlphaAtLocation(WorldPoint) : 0.f;
}

const FOrbitalBodyRuntime* AOrbitalStageActor::FindBodyByKind(EOrbitalBodyKind Kind) const
{
	if (Kind == EOrbitalBodyKind::Satellite && Satellite.Frame.BodyIndex != INDEX_NONE) return &Satellite.Frame;
	for (const FOrbitalBodyRuntime& Body : Bodies)
	{
		if (Body.BodyKind == Kind)
		{
			return &Body;
		}
	}
	return nullptr;
}

int32 AOrbitalStageActor::FindReferenceBody(const FVector& WorldPoint, int32 CurrentBodyIndex, bool& bOutCoRotate,
	FOrbitalGravitySample* OutGravity, const AOrbitalGravityZone* CurrentZone) const
{
	bOutCoRotate = false;

	FOrbitalGravitySample Sample;
	if (const UOrbitalGravitySubsystem* Gravity = UOrbitalGravitySubsystem::Get(this))
	{
		Gravity->SampleGravity(WorldPoint, Sample, CurrentZone);
	}
	if (OutGravity) *OutGravity = Sample;
	if (Sample.bHasGravity && !Sample.bKeepSixDof && Sample.SourceZone.IsValid() && Sample.SourceZone.Get() != SunGravityZone.Get())
	{
		if (const FOrbitalBodyRuntime* GravBody = FindBodyForActor(Sample.SourceZone.Get()))
		{
			bOutCoRotate = true;
			return GravBody->BodyIndex;
		}
	}

	// Prefer the local rendezvous frame near the hatch, even on approach from Oasis.
	if (Satellite.Frame.BodyIndex != INDEX_NONE && Satellite.Frame.ContainsReferencePoint(WorldPoint, 0.f))
	{
		return Satellite.Frame.BodyIndex;
	}
	if (const FOrbitalBodyRuntime* Current = GetBody(CurrentBodyIndex))
	{
		if (Current->ContainsReferencePoint(WorldPoint, 4500.f))
		{
			bOutCoRotate = false;
			return CurrentBodyIndex;
		}
	}

	int32 BestIdx = INDEX_NONE;
	double BestDistSq = TNumericLimits<double>::Max();
	for (const FOrbitalBodyRuntime& Body : Bodies)
	{
		if (!Body.ContainsReferencePoint(WorldPoint, 0.f))
		{
			continue;
		}
		const double DistSq = FVector::DistSquared(WorldPoint, Body.CurrTransform.GetLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			BestIdx = Body.BodyIndex;
		}
	}
	return BestIdx;
}

FVector AOrbitalStageActor::GetBodyVelocityAt(int32 BodyIndex, const FVector& WorldPoint, bool bIncludeSpin) const
{
	if (const FOrbitalBodyRuntime* Body = GetBody(BodyIndex))
	{
		return Body->GetVelocityAtPoint(WorldPoint, bIncludeSpin);
	}
	return FVector::ZeroVector;
}

const FOrbitalBodyRuntime* AOrbitalStageActor::FindBodyForActor(const AActor* QueryActor) const
{
	for (const AActor* Cur = QueryActor; Cur; Cur = Cur->GetAttachParentActor())
	{
		if (const auto* Pivot = Cast<AOrbitalOrbitPivot>(Cur))
		{
			return GetBody(Pivot->BodyIndex);
		}
	}
	if (QueryActor)
	{
		for (const FOrbitalBodyRuntime& Body : Bodies)
		{
			if (Body.PrimaryActor.Get() == QueryActor)
			{
				return &Body;
			}
		}
	}
	return nullptr;
}

FVector AOrbitalStageActor::GetBodyVelocityForActor(const AActor* QueryActor) const
{
	if (const FOrbitalBodyRuntime* Body = FindBodyForActor(QueryActor))
	{
		return Body->GetVelocityAtPoint(QueryActor->GetActorLocation(), true);
	}
	return FVector::ZeroVector;
}

AActor* AOrbitalStageActor::GetBodyHostActor(int32 BodyIndex) const
{
	const auto* Body = GetBody(BodyIndex);
	return Body ? Body->Pivot.Get() : nullptr;
}

bool AOrbitalStageActor::ResolveGravityCaptureInfo(const AOrbitalGravityZone* Zone, int32& OutKey, FString& OutLabel) const
{
	if (!Zone)
	{
		return false;
	}
	if (Zone == SunGravityZone.Get() || (SunActor.Get() && Zone->GetAttachParentActor() == SunActor.Get()))
	{
		OutKey = UOrbitalReferenceFrameComponent::SunCaptureKey;
		OutLabel = Zone->GetZoneLabel().IsEmpty() ? FString(TEXT("阑宿五")) : Zone->GetZoneLabel();
		return true;
	}
	return false;
}

bool AOrbitalStageActor::TryHitTargetCoreInRestFrame(
	const FVector& Start,
	const FVector& End,
	float Radius,
	float Damage,
	AActor* ShooterActor,
	AActor* ProjectileActor,
	float MaxFraction)
{
	UWorld* World = GetWorld();
	if (!World || SolarSimTime <= 0.0 || bOrbitsPaused)
	{
		return false;
	}

	const auto Hit = ProjectileTargets.FindHit(*this, Start, End, Radius, MaxFraction, ShooterActor, ProjectileActor);
	AActor* HitVictim = Hit.Actor;
	if (!HitVictim)
	{
		if (AOrbitalOasisBoss* OasisBoss = OasisTrial.GetBoss(); OasisBoss && OasisBoss->IsEnemyEngaged())
		{
			if (const FOrbitalBodyRuntime* Oasis = FindBodyByKind(EOrbitalBodyKind::BarrelStation))
			{
				if (OasisBoss->TryHitInRestFrame(Oasis->PrevTransform, Oasis->CurrTransform, Start, End, Radius, Damage, ShooterActor, ProjectileActor, MaxFraction))
				{
					return true;
				}
			}
		}
		if (AOrbitalSpiderBoss* Boss = Reliquary.GetSpiderBoss(); Boss && Boss->IsAwake() && !Boss->IsDefeated())
		{
			if (const FOrbitalBodyRuntime* Cube = FindBodyByKind(EOrbitalBodyKind::Reliquary))
			{
				if (Boss->TryHitInRestFrame(Cube->PrevTransform, Cube->CurrTransform, Start, End, Radius, Damage, ShooterActor, ProjectileActor, MaxFraction))
				{
					return true;
				}
			}
		}
		return false;
	}

	const FVector Incident = End - Hit.RelativeStart;
	FHitResult SynthHit(HitVictim, nullptr, Hit.Point, -Incident.GetSafeNormal());
	if (auto* VFX = World->GetSubsystem<UERCombatVFX>())
		VFX->Impact(Hit.Point, -Incident, Incident, HitVictim->GetAttachParentActor());
	FPointDamageEvent DamageEvent(Damage, SynthHit, Incident.GetSafeNormal(), nullptr);
	AController* InstigatorCtrl = ShooterActor ? ShooterActor->GetInstigatorController() : nullptr;
	HitVictim->TakeDamage(Damage, DamageEvent, InstigatorCtrl, ProjectileActor ? ProjectileActor : ShooterActor);
	return true;
}

int32 AOrbitalStageActor::GetShatteredCount() const
{
	int32 Count = 0;
	for (const TObjectPtr<AOrbitalTargetCore>& Target : Targets)
	{
		if (Target && Target->IsShattered())
		{
			++Count;
		}
	}
	return Count;
}
