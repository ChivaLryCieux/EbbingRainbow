#include "Orbital/OrbitalSceneBuilder.h"
#include "Campaign/ERCombatVFX.h"
#include "Orbital/OrbitalBuilder.h"
#include "Orbital/OrbitalSpiderBoss.h"
#include "Orbital/OrbitalCalderaFracture.h"
#include "Orbital/OrbitalCalderaShifter.h"
#include "Orbital/OrbitalCharacter.h"
#include "Orbital/OrbitalDetailGrid.h"
#include "Orbital/OrbitalEditableActors.h"
#include "Orbital/OrbitalGameMode.h"
#include "Orbital/OrbitalGlacierAtmosphere.h"
#include "Orbital/OrbitalGravitySubsystem.h"
#include "Orbital/OrbitalHabitat.h"
#include "Orbital/OrbitalMonolithCube.h"
#include "Orbital/OrbitalPillarLinks.h"
#include "Orbital/OrbitalSolarSystem.h"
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

void AOrbitalStageActor::BuildStage(int32 Seed)
{
	const double Start = FPlatformTime::Seconds();
	SolarSimTime = 0.0;
	Satellite.Shutdown();
	Bodies.Reset();
	Zones.Reset();
	Targets.Reset();
	MonolithCubes.Reset();
	Reliquary.Shutdown();
	OasisTrial.Reset();
	CalderaFracture.Reset();
	CalderaShifter.Reset();
	GlacierAtmosphere.Reset();
	if (UOrbitalPillarLinks* Links = MeridianZiplines.Get())
	{
		Links->DestroyComponent();
	}
	MeridianZiplines.Reset();
	if (CanopySun)
	{
		CanopySun->DestroyComponent();
		CanopySun = nullptr;
	}
	if (LocalSolarSun)
	{
		LocalSolarSun->DestroyComponent();
		LocalSolarSun = nullptr;
	}
	if (SolarSyncComp)
	{
		SolarSyncComp->DestroyComponent();
		SolarSyncComp = nullptr;
	}

	FOrbitalBuilder Builder(*this);
	Builder.BuildSky();
	Builder.BuildSolarSystem(Seed);
	InitOasisSunlight();

	if (const FOrbitalBodyRuntime* OasisBody = FindBodyByKind(EOrbitalBodyKind::BarrelStation))
	{
		if (OasisBody->Pivot)
		{
			Satellite.Initialize(*this, *OasisBody, Bodies.Num());
			if (auto* Field = Satellite.Frame.PrimaryZone.Get()) Zones.Add(Field);
			OasisTrial.Initialize(*this, *OasisBody->Pivot, Cast<AOrbitalHabitat>(OasisBody->PrimaryActor.Get()), Seed);
		}
	}

	for (FOrbitalBodyRuntime& Body : Bodies)
	{
		Body.Pivot->BodyIndex = Body.BodyIndex;
		if (AActor* Source = Body.PrimaryActor.Get())
		{
			TInlineComponentArray<UOrbitalDetailSource*> Sources(Source);
			for (const UOrbitalDetailSource* Details : Sources)
			{
				for (const FOrbitalDetailPlacement& Placement : Details->Placements)
				{
					Body.Pivot->DetailGrid->RegisterDetail(Placement);
				}
			}
		}
	}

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
	if (SolarKey.IsValid() && OasisWindows && SolarKey->LightFunctionMaterial == OasisWindows)
	{
		SolarKey->SetLightFunctionMaterial(nullptr);
	}
	if (SolarSyncComp)
	{
		SolarSyncComp->DestroyComponent();
		SolarSyncComp = nullptr;
	}
	if (LocalSolarSun)
	{
		LocalSolarSun->DestroyComponent();
		LocalSolarSun = nullptr;
	}
	if (CanopySun)
	{
		CanopySun->DestroyComponent();
		CanopySun = nullptr;
	}
	Satellite.Shutdown();
	Reliquary.Shutdown();
	OasisTrial.Reset();
	Super::EndPlay(EndPlayReason);
}

bool AOrbitalStageActor::FindAimedZipline(const AOrbitalCharacter& Hero, FOrbitalZiplineHit& OutHit) const
{
	if (OasisTrial.FindAimedZipline(Hero, OutHit))
	{
		return true;
	}
	if (const UOrbitalPillarLinks* Links = MeridianZiplines.Get())
	{
		if (!Hero.IsPiloting() && !Hero.IsRidingZipline() && Hero.GetZiplineReboardCooldown() <= 0.f)
		{
			const FVector LocalHero = Links->GetComponentTransform().InverseTransformPosition(Hero.GetActorLocation());
			const double Radial = FMath::Sqrt(LocalHero.Y * LocalHero.Y + LocalHero.Z * LocalHero.Z);
			if (FMath::Abs(LocalHero.X) <= 25000.0 && Radial <= 86000.0)
			{
				if (const UCameraComponent* Cam = Hero.GetFirstPersonCameraComponent())
				{
					return Links->FindAimedZipline(Cam->GetComponentLocation(), Hero.GetViewQuat().GetForwardVector(), &Hero, OutHit);
				}
			}
		}
	}
	if (const UOrbitalPillarLinks* Links = Reliquary.GetPillarLinks())
	{
		if (!Hero.IsPiloting() && !Hero.IsRidingZipline() && Hero.GetZiplineReboardCooldown() <= 0.f)
		{
			const FVector LocalHero = Links->GetComponentTransform().InverseTransformPosition(Hero.GetActorLocation());
			if (LocalHero.GetAbsMax() <= 96000.0 && !FOrbitalReliquary::IsInsideCore(LocalHero))
			{
				if (const UCameraComponent* Cam = Hero.GetFirstPersonCameraComponent())
				{
					return Links->FindAimedZipline(Cam->GetComponentLocation(), Hero.GetViewQuat().GetForwardVector(), &Hero, OutHit);
				}
			}
		}
	}
	return false;
}

bool AOrbitalStageActor::TryBoardZipline(AOrbitalCharacter& Hero) const
{
	FOrbitalZiplineHit Hit;
	return FindAimedZipline(Hero, Hit) && Hero.BoardZipline(Hit);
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
			const APlayerController* PC = GetWorld()->GetFirstPlayerController();
			const APawn* Viewer = PC ? PC->GetPawn() : nullptr;
			Atmo->Update(SolarSimTime, GetSunLocation(), Viewer ? Viewer->GetActorLocation() : FVector::ZeroVector);
		}
		UpdateOasisSunlight();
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
			Body.SyncCalderaSpin(FrameStartSeconds);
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
		if (!IsValid(Body.Pivot)) continue;
		TRACE_CPUPROFILER_EVENT_SCOPE(Orbital_MoveHierarchy);
		const FTransform& NextTransform = Body.CurrTransform;
		// Use ETeleportType::None during continuous orbital revolution so UE5 preserves PreviousLocalToWorld
		// for TSR and Motion Blur velocity buffers (making co-moving trees/structures stationary in the pilot's view).
		Body.Pivot->SetActorLocationAndRotation(
			NextTransform.GetLocation(),
			NextTransform.GetRotation(),
			false,
			nullptr,
			ETeleportType::None);
	}
	Satellite.Publish(EffectiveDt);
	UpdateOasisSunlight();
	if (UOrbitalCalderaFractureComponent* Fracture = CalderaFracture.Get())
	{
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		AOrbitalCharacter* Hero = PC ? Cast<AOrbitalCharacter>(PC->GetPawn()) : nullptr;
		Fracture->Update(EffectiveDt, Hero);
	}
	if (UOrbitalCalderaShiftComponent* Shifter = CalderaShifter.Get())
	{
		Shifter->Update(SolarSimTime);
	}
	if (AOrbitalGlacierAtmosphere* Atmo = GlacierAtmosphere.Get())
	{
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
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
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		const APawn* Viewer = PC ? PC->GetPawn() : nullptr;
		Atmo->Update(SolarSimTime, GetSunLocation(), Viewer ? Viewer->GetActorLocation() : FVector::ZeroVector);
	}
}
#endif

bool AOrbitalStageActor::RequestReliquaryLayout(int32 Seed)
{
	const auto* Cube = FindBodyByKind(EOrbitalBodyKind::Reliquary);
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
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
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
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
		if (!IsValid(Body.Pivot)) continue;
		Body.Pivot->DetailGrid->UpdateViewer(Body.CurrTransform.InverseTransformPositionNoScale(Location), RemainingOps);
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

bool AOrbitalStageActor::TryGetBodyTransformsForActor(const AActor* QueryActor, FTransform& OutPrev, FTransform& OutCurr) const
{
	if (const FOrbitalBodyRuntime* Body = FindBodyForActor(QueryActor))
	{
		OutPrev = Body->PrevTransform;
		OutCurr = Body->CurrTransform;
		return true;
	}
	return false;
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

	float BestFrac = MaxFraction + 1e-4f;
	AOrbitalTargetCore* BestTarget = nullptr;
	AOrbitalMonolithCube* BestMonolith = nullptr;
	FVector BestRelStart = Start;
	FVector BestHitPt = End;

	auto TestRestFrameActor = [&](AActor* Candidate, float CandidateHitRadius, bool bIsMonolith)
	{
		FTransform PrevT, CurrT;
		if (!TryGetBodyTransformsForActor(Candidate, PrevT, CurrT) || CurrT.Equals(PrevT, 1e-4f))
		{
			return;
		}
		const FVector RelStart = CurrT.TransformPosition(PrevT.InverseTransformPosition(Start));
		const FVector Seg = End - RelStart;
		const FVector CoreCenter = Candidate->GetActorLocation();
		const float HitRad = CandidateHitRadius + Radius;

		const float SegLenSq = Seg.SizeSquared();
		const float S = (SegLenSq > 1e-4f)
			? FMath::Clamp(FVector::DotProduct(CoreCenter - RelStart, Seg) / SegLenSq, 0.f, MaxFraction)
			: 0.f;
		const FVector ClosestPt = RelStart + Seg * S;
		if (FVector::DistSquared(ClosestPt, CoreCenter) > FMath::Square(HitRad))
		{
			return;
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
		if (bHitRest && RestHit.GetActor() != Candidate)
		{
			return;
		}

		if (S < BestFrac)
		{
			BestFrac = S;
			BestTarget = bIsMonolith ? nullptr : Cast<AOrbitalTargetCore>(Candidate);
			BestMonolith = bIsMonolith ? Cast<AOrbitalMonolithCube>(Candidate) : nullptr;
			BestRelStart = RelStart;
			BestHitPt = bHitRest ? FVector(RestHit.ImpactPoint) : ClosestPt;
		}
	};

	for (AOrbitalTargetCore* Target : Targets)
	{
		if (IsValid(Target) && !Target->IsShattered())
		{
			TestRestFrameActor(Target, Target->GetHitRadius(), false);
		}
	}
	for (AOrbitalMonolithCube* Cube : MonolithCubes)
	{
		if (IsValid(Cube) && !Cube->IsBroken())
		{
			TestRestFrameActor(Cube, Cube->GetHitRadius(), true);
		}
	}

	AActor* HitVictim = BestTarget ? static_cast<AActor*>(BestTarget) : static_cast<AActor*>(BestMonolith);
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

	FHitResult SynthHit(HitVictim, nullptr, BestHitPt, (BestRelStart - End).GetSafeNormal());
	if (auto* VFX = World->GetSubsystem<UERCombatVFX>())
		VFX->Impact(BestHitPt, BestRelStart - End, End - BestRelStart, HitVictim->GetAttachParentActor());
	FPointDamageEvent DamageEvent(Damage, SynthHit, (End - BestRelStart).GetSafeNormal(), nullptr);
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
