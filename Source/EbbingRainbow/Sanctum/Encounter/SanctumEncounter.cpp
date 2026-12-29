#include "Sanctum/Encounter/SanctumEncounter.h"
#include "Campaign/Combat/ERCombatVFX.h"
#include "Environment/ERLightFilaments.h"
#include "Campaign/Host/ERLayerGameModeBase.h"
#include "Campaign/Combat/ERHealthComponent.h"
#include "Campaign/Combat/ERProjectilePoolSubsystem.h"
#include "Campaign/Progression/ERRunSubsystem.h"
#include "Audio/ERCombatAudio.h"
#include "Sanctum/Encounter/SanctumCatalog.h"
#include "Sanctum/Combat/SanctumCharacter.h"
#include "Sanctum/Combat/SanctumEnemy.h"
#include "Campaign/Progression/ERRelicDrop.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

ASanctumEncounter::ASanctumEncounter()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("FloorOrigin"));
}

void ASanctumEncounter::Initialize(AERLayerGameModeBase& Mode, const ER::Sanctum::FFloor& Plan,
	const ER::Sanctum::FRun& InitialRun, AActor* MotionSource,
	const TArray<ER::Sanctum::FMonolithSpawn>* EmbeddedMonolithSpawns)
{
	check(Plan.Check());
	Host = &Mode;
	Motion = MotionSource;
	Floor = Plan;
	Run = InitialRun;
	SyncRunFromSubsystem();
	Build(EmbeddedMonolithSpawns);
}

void ASanctumEncounter::SyncRunFromSubsystem()
{
	if (const UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		Run.Power = RunSub->GetPower();
		Run.Haste = RunSub->GetHaste();
		Run.Vitality = RunSub->GetVitality();
		Run.Capacity = RunSub->GetMaxHealth();
		Run.Vigor = RunSub->GetHealth();
		if (!Motion) Run.Pressure = RunSub->GetPressure();
	}
}

void ASanctumEncounter::ApplyPlayerDamage(int32 Amount)
{
	if (!Host->IsCombatActive() || Amount <= 0) return;

	if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		if (ASanctumCharacter* Hero = Cast<ASanctumCharacter>(PC->GetPawn()))
		{
			if (UERHealthComponent* HealthComp = Hero->GetHealthComponent())
			{
				HealthComp->ApplyDamage(Amount, this);
				SyncRunFromSubsystem();
				return;
			}
		}
	}

	if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		RunSub->ApplyDamage(Amount);
		SyncRunFromSubsystem();
		return;
	}
	Run.Vigor = FMath::Max(0, Run.Vigor - Amount);
	Host->NotifyPlayerHurt();
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::PlayerHurt, 0.85f);
	}
	if (Run.Vigor <= 0)
	{
		Host->PauseMovement(true);
	}
}

void ASanctumEncounter::CompleteTrial(APlayerController* PC, const FVector& LastCoreLoc)
{
	const int32 PrevSeals = Run.Seals;
	CorePendingShots.Reset();
	Run.Finish(Floor, Active);
	SetDoor();
	Active = INDEX_NONE;
	if (Run.bWon)
	{
		// Both hosts leave the finished floor playable; no follow-up event yet.
		for (auto& Key : TrialKeys) if (Key) Key->SetVisibility(false);
		for (auto& Light : TrialKeyLights) if (Light) Light->SetVisibility(false);
	}
	for (auto& Mark : Warning)
	{
		if (Mark) Mark->SetVisibility(false);
	}
	if (Run.bReward)
	{
		Run.bReward = false;
		ASanctumRelicDrop* Drop = Host->SpawnRelicDrop(LastCoreLoc);
		if (Drop && Motion)
		{
			// The drop moves in the room frame. A world-space capsule contact can kick it
			// at orbital speed when the player returns. Pickup uses distance and LOS.
			Drop->GetCubeMesh()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
			Drop->SetOwner(this);
			Drop->AttachToOrbitHost(this);
			Drop->AddTickPrerequisiteActor(Host);
		}
	}
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		if (Run.bWon)
		{
			Audio->PlaySFX2D(ESanctumSFX::Victory, 0.95f);
		}
		else if (PrevSeals == 0 && Run.Seals > 0)
		{
			Audio->PlaySFX2D(ESanctumSFX::DoorUnlock, 0.92f);
		}
		else
		{
			Audio->PlaySFX2D(ESanctumSFX::RelicPickup, 0.82f);
		}
	}
}

bool ASanctumEncounter::TryHitTrialCore(const FVector& SegmentStart, const FVector& SegmentEnd, int32 Damage)
{
	if (Active == INDEX_NONE || Current != Active) return false;
	for (int32 J = 0; J < Integrity.Num(); ++J)
	{
		if (Integrity[J] <= 0 || !Cores.IsValidIndex(J) || !Cores[J]) continue;
		const float DistSq = FMath::PointDistToSegmentSquared(Cores[J]->GetComponentLocation(), SegmentStart, SegmentEnd);
		if (DistSq > FMath::Square(115.f)) continue;

		Integrity[J] -= FMath::Max(1, Damage);
		if (CoreStates.IsValidIndex(J))
		{
			CoreStates[J].HitFlashTimer = 0.14f;
		}
		Host->NotifyHitFeedback();
		const FVector Incident = (SegmentEnd - SegmentStart).GetSafeNormal();
		if (auto* VFX = GetWorld()->GetSubsystem<UERCombatVFX>())
			VFX->Impact(Cores[J]->GetComponentLocation() - Incident * 90., -Incident, Incident, this);
		if (Integrity[J] <= 0)
		{
			const FVector CoreLoc = Cores[J]->GetComponentLocation();
			UERLightFilaments::Shatter(GetRootComponent(), CoreLoc);
			Cores[J]->SetVisibility(false);
			CorePendingShots.RemoveAll([J](const FCorePendingShot& Shot) { return Shot.CoreIndex == J; });
			if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
			{
				Audio->PlaySFXAtLocation(ESanctumSFX::CubeShatter, CoreLoc, 0.88f, FMath::FRandRange(0.95f, 1.07f));
			}
			if (Focus == J) Focus = INDEX_NONE;
			if (!Integrity.ContainsByPredicate([](int32 N) { return N > 0; }))
			{
				CompleteTrial(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, CoreLoc);
			}
		}
		return true;
	}
	return false;
}

void ASanctumEncounter::SetDoor()
{
	const bool bLocked = Run.Seals == 0;
	Door->SetVisibility(bLocked);
	Door->SetCollisionEnabled(bLocked ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
}

void ASanctumEncounter::Encounter(int32 Id)
{
	if (Active != INDEX_NONE || Run.Done(Id) || !Floor.Rooms[Id].Encounter() ||
		(Id == Floor.Exit && !Run.Seals) || Host->IsRewardOpen() || Run.bReward || Run.bWon || Host->IsPlayerDead()) return;
	Active = Id;
	++Run.Pressure;
	if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		if (!Motion) RunSub->SetPressure(Run.Pressure);
	}
	if (TrialKeys.IsValidIndex(Id) && TrialKeys[Id])
	{
		TrialKeys[Id]->SetVisibility(false);
	}
	if (TrialKeyLights.IsValidIndex(Id) && TrialKeyLights[Id])
	{
		TrialKeyLights[Id]->SetIntensity(0.f);
		TrialKeyLights[Id]->SetVisibility(false);
	}
	const auto& Cat = ER::Sanctum::FSanctumCatalog::Get();
	const FSanctumEnemyRow* SealSpec = Cat.FindEnemy(TEXT("FloatingSeal"));
	const FSanctumEnemyRow* RingSpec = Cat.FindEnemy(TEXT("ResonanceRing"));
	const int32 BaseCoreHP = SealSpec ? FMath::Max(1, SealSpec->BaseIntegrity) : 3;
	const int32 BaseBudget = FMath::Max(1, Cat.GetRoom(Floor.Rooms[Id].Hall).EncounterBudgetBase);
	const bool bFinal = Id == Floor.Exit;
	const int32 CoreCount = bFinal ? 6 : FMath::Clamp(BaseBudget + 1 + Run.Pressure / 2, 4, 6);
	const int32 CoreHP = (bFinal ? BaseCoreHP + 5 : BaseCoreHP + 3) + Run.Pressure;
	Integrity.Init(CoreHP, CoreCount);
	CoreStates.SetNum(CoreCount);
	for (int32 J = 0; J < CoreCount; ++J)
	{
		CoreStates[J].AttackCooldown = 1.1f + float(J) * 0.52f;
		CoreStates[J].TelegraphTimer = 0.f;
		CoreStates[J].bTelegraphing = false;
		CoreStates[J].PatternToggle = J % 3;
		CoreStates[J].HitFlashTimer = 0.f;
	}
	CorePendingShots.Reset();
	Clock = 0.f;
	RingTime = RingSpec ? FMath::Max(.4f, RingSpec->CadenceSeconds) : 1.3f;
	Focus = INDEX_NONE;
	for (int32 J = 0; J < Cores.Num(); ++J)
	{
		if (Cores[J]) Cores[J]->SetVisibility(J < Integrity.Num());
	}
}

void ASanctumEncounter::SpawnCoreOrb(const FVector& Origin, const FVector& Dir, float Speed, float Radius, float Damage)
{
	const FVector SpawnPos = Origin + Dir * 145.f;
	UERProjectilePoolSubsystem* Pool = UERProjectilePoolSubsystem::Get(this);
	if (ASanctumProjectile* Orb = Pool ? Pool->AcquireProjectile(SpawnPos, Dir.Rotation(), this) : nullptr)
	{
		const float Vis = (Radius / 50.f) * 1.05f;
		Orb->InitProjectile(
			this,
			false,
			Dir * Speed,
			Damage,
			Radius,
			FLinearColor(1.f, 0.70f, 0.08f),
			8.5f,
			FVector(Vis),
			4.2f);
	}
}

void ASanctumEncounter::FireCoreBarrage(int32 CoreIdx, const FVector& AimDir)
{
	if (!Cores.IsValidIndex(CoreIdx) || !Cores[CoreIdx] || !CoreStates.IsValidIndex(CoreIdx)) return;
	const FVector Origin = Cores[CoreIdx]->GetComponentLocation();
	const FRotator BaseRot = AimDir.Rotation();
	const int32 Pattern = CoreStates[CoreIdx].PatternToggle++ % 3;

	if (Pattern == 0)
	{
		for (float YawOff : {-11.f, 0.f, 11.f})
		{
			const FVector Dir = (BaseRot + FRotator(0.f, YawOff, 0.f)).Vector();
			SpawnCoreOrb(Origin, Dir, 1320.f, 22.f, 9.f);
		}
	}
	else if (Pattern == 1)
	{
		const float Sweeps[5] = {-16.f, -8.f, 0.f, 8.f, 16.f};
		const float Sign = (CoreIdx % 2 == 0) ? 1.f : -1.f;
		for (int32 K = 0; K < 5; ++K)
		{
			if (K == 0)
			{
				const FVector Dir = (BaseRot + FRotator(0.f, Sweeps[K] * Sign, 0.f)).Vector();
				SpawnCoreOrb(Origin, Dir, 1380.f, 20.f, 8.f);
			}
			else
			{
				FCorePendingShot Shot;
				Shot.Delay = float(K) * 0.085f;
				Shot.CoreIndex = CoreIdx;
				Shot.Dir = (BaseRot + FRotator(0.f, Sweeps[K] * Sign, 0.f)).Vector();
				Shot.Speed = 1380.f;
				Shot.Radius = 20.f;
				Shot.Damage = 8.f;
				CorePendingShots.Add(Shot);
			}
		}
	}
	else
	{
		const FVector2D Offsets[4] = {{-9.f, 0.f}, {9.f, 0.f}, {0.f, 6.f}, {0.f, -6.f}};
		for (const FVector2D& Off : Offsets)
		{
			const FVector Dir = (BaseRot + FRotator(Off.Y, Off.X, 0.f)).Vector();
			SpawnCoreOrb(Origin, Dir, 1260.f, 24.f, 9.f);
		}
	}

	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFXAtLocation(ESanctumSFX::CubeFire, Origin, 0.80f, FMath::FRandRange(0.95f, 1.05f));
	}
}

void ASanctumEncounter::UpdateTrial(APlayerController* PC, float Dt)
{
	const auto& Cat = ER::Sanctum::FSanctumCatalog::Get();
	const FSanctumEnemyRow* RingSpec = Cat.FindEnemy(TEXT("ResonanceRing"));
	const float BaseCadence = RingSpec ? FMath::Max(.4f, RingSpec->CadenceSeconds) : 1.3f;
	if (Current != Active)
	{
		for (auto& Mark : Warning) Mark->SetVisibility(false);
		CorePendingShots.Reset();
		for (FCoreCombatState& CoreState : CoreStates)
		{
			CoreState.bTelegraphing = false;
			CoreState.TelegraphTimer = 0.f;
		}
		RingTime = BaseCadence;
		Focus = INDEX_NONE;
		return;
	}
	if (!PC || !PC->GetPawn())
	{
		return;
	}
	Clock += Dt;
	const FVector Here = PC->GetPawn()->GetActorLocation();
	const FVector PlayerAim = Here + FVector(0.f, 0.f, 48.f);
	const FVector C = Floor.Rooms[Active].Center();
	FVector Eye;
	FRotator Aim;
	PC->GetPlayerViewPoint(Eye, Aim);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SanctumFocus), false, PC->GetPawn());
	double Best = 0;
	Focus = INDEX_NONE;

	for (int32 I = CorePendingShots.Num() - 1; I >= 0; --I)
	{
		CorePendingShots[I].Delay -= Dt;
		if (CorePendingShots[I].Delay <= 0.f)
		{
			const int32 CIdx = CorePendingShots[I].CoreIndex;
			if (Integrity.IsValidIndex(CIdx) && Integrity[CIdx] > 0 && Cores.IsValidIndex(CIdx) && Cores[CIdx] &&
				Host->IsCombatActive() && !Host->IsAutomatedSmoke())
			{
				SpawnCoreOrb(
					Cores[CIdx]->GetComponentLocation(),
					CorePendingShots[I].Dir,
					CorePendingShots[I].Speed,
					CorePendingShots[I].Radius,
					CorePendingShots[I].Damage);
			}
			CorePendingShots.RemoveAtSwap(I);
		}
	}

	const bool bCanFire = Host->IsCombatActive() && !Host->IsAutomatedSmoke();
	for (int32 J = 0; J < Integrity.Num(); ++J)
	{
		if (Integrity[J] <= 0 || !Cores.IsValidIndex(J) || !Cores[J]) continue;
		const double Angle = J * 2 * PI / Integrity.Num() + Clock * (0.19 + (J % 2) * 0.05);
		const double OrbitR = 1120. + (J % 2) * 260.;
		const double BaseZ = 440. + (J % 3) * 145. + 95. * FMath::Sin(Clock * 1.3f + J);
		const FVector P = ToWorld(C + FVector(OrbitR * FMath::Cos(Angle), OrbitR * FMath::Sin(Angle), BaseZ));

		float ScaleMul = 1.f;
		float SpinRate = 36.f;
		if (CoreStates.IsValidIndex(J))
		{
			FCoreCombatState& State = CoreStates[J];
			if (State.HitFlashTimer > 0.f)
			{
				State.HitFlashTimer = FMath::Max(0.f, State.HitFlashTimer - Dt);
				ScaleMul = 1.22f;
			}
			if (State.bTelegraphing)
			{
				const float Pulse = 0.5f + 0.5f * FMath::Sin(Clock * 24.f + J);
				ScaleMul = FMath::Max(ScaleMul, 1.18f + 0.16f * Pulse);
				SpinRate = 170.f;
			}

			if (bCanFire)
			{
				const FVector ToPlayer = PlayerAim - P;
				const float Dist = ToPlayer.Size();
				const bool bHasLOS = (Dist <= 4600.f) && !GetWorld()->LineTraceTestByChannel(P, PlayerAim, ECC_Visibility, Params);
				if (State.bTelegraphing)
				{
					State.TelegraphTimer -= Dt;
					if (State.TelegraphTimer <= 0.f)
					{
						State.bTelegraphing = false;
						if (bHasLOS)
						{
							FireCoreBarrage(J, ToPlayer.GetSafeNormal());
						}
						State.AttackCooldown = FMath::Max(1.65f, 3.1f - 0.14f * float(Run.Pressure)) + FMath::FRandRange(0.f, 0.75f);
					}
				}
				else
				{
					State.AttackCooldown -= Dt;
					if (State.AttackCooldown <= 0.f && bHasLOS)
					{
						State.bTelegraphing = true;
						State.TelegraphTimer = 0.55f;
						if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
						{
							Audio->PlaySFXAtLocation(ESanctumSFX::CubeCharge, P, 0.72f, FMath::FRandRange(0.94f, 1.06f));
						}
					}
				}
			}
		}

		Cores[J]->SetWorldTransform(FTransform(FRotator(28, Clock * SpinRate + J * 60, 42), P, FVector(1.28, 1.28, 2.18) * ScaleMul));
		const FVector Ray = P - Eye;
		const double Dot = FVector::DotProduct(Aim.Vector(), Ray.GetSafeNormal());
		const double Len = Ray.Size();
		if (Dot <= Best || Dot < .985 || Len * Len * (1 - Dot * Dot) > FMath::Square(146. + Len * .024)) continue;
		if (GetWorld()->LineTraceTestByChannel(Eye, P, ECC_Visibility, Params)) continue;
		Best = Dot;
		Focus = J;
	}
	// A pulse fixes its centre before the tell. Leaving the circle always evades it.
	const float Previous = RingTime;
	RingTime -= Dt;
	const float Tell = FMath::Max(1.12f, 1.75f - .075f * Run.Pressure);
	const double Radius = 375 + Run.Pressure * 17;
	if (Previous > 0 && RingTime <= 0)
	{
		Impact = ToLocal(Here);
		if (!Host->IsAutomatedSmoke())
		{
			if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
			{
				Audio->PlaySFXAtLocation(ESanctumSFX::RingWarn, ToWorld(Impact), 0.82f);
			}
		}
		// Impact 锁定时一次性完成 32 点贴地射线采样并缓存在本地坐标系，消除预告期内每帧 32 次冗余地面射线。
		const int32 MarkCount = Warning.Num();
		CachedWarningLocalLocs.SetNum(MarkCount);
		CachedWarningVisible.SetNumZeroed(MarkCount);
		const FVector ImpactWorld = ToWorld(Impact);
		for (int32 J = 0; J < MarkCount; ++J)
		{
			const double Angle = J * 2 * PI / MarkCount;
			const FVector P = ImpactWorld + FVector(Radius * FMath::Cos(Angle), Radius * FMath::Sin(Angle), 0);
			FHitResult Hit;
			if (GetWorld()->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 140), P - FVector(0, 0, 900), ECC_Visibility, Params))
			{
				CachedWarningLocalLocs[J] = ToLocal(Hit.ImpactPoint + FVector(0, 0, 6));
				CachedWarningVisible[J] = 1;
			}
		}
	}
	if (RingTime <= -Tell)
	{
		if (!Host->IsAutomatedSmoke())
		{
			if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
			{
				Audio->PlaySFXAtLocation(ESanctumSFX::RingDetonate, ToWorld(Impact), 0.90f);
			}
		}
		if (FVector::Dist2D(ToLocal(Here), Impact) < Radius)
		{
			const int32 BaseDmg = RingSpec ? FMath::Max(1, RingSpec->BaseDamage) : 12;
			ApplyPlayerDamage(BaseDmg + Run.Pressure * 2);
		}
		RingTime = FMath::Max(.45f, 1.13f - .09f * Run.Pressure);
	}
	const bool bShowRing = (RingTime <= 0);
	const double ScaleX = bShowRing ? (.1 - .2 * RingTime / Tell) : .1;
	for (int32 J = 0; J < Warning.Num(); ++J)
	{
		auto* Mark = Warning[J].Get();
		const bool bMarkVis = bShowRing && CachedWarningVisible.IsValidIndex(J) && CachedWarningVisible[J] != 0;
		if (Mark->IsVisible() != bMarkVis)
		{
			Mark->SetVisibility(bMarkVis);
		}
		if (!bMarkVis) continue;
		const double AngleDeg = FMath::RadiansToDegrees(J * 2 * PI / Warning.Num());
		Mark->SetRelativeTransform(FTransform(FRotator(0, AngleDeg, 0), CachedWarningLocalLocs[J], FVector(ScaleX, .73, .1)));
	}
}

bool ASanctumEncounter::NearTrialKey(const APawn* Pawn) const
{
	if (Run.bWon || Active != INDEX_NONE || !Pawn || !Floor.Rooms.IsValidIndex(Current) || Run.Done(Current) ||
		!Floor.Rooms[Current].Encounter() || (Current == Floor.Exit && Run.Seals <= 0) ||
		!TrialKeys.IsValidIndex(Current) || !TrialKeys[Current] || !TrialKeys[Current]->IsVisible())
	{
		return false;
	}
	const FVector Eye = Pawn->GetPawnViewLocation();
	const FVector Target = TrialKeys[Current]->GetComponentLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SanctumTrialKey), false, Pawn);
	return FVector::DistSquared(Pawn->GetActorLocation(), Target) <= FMath::Square(320.) &&
		!GetWorld()->LineTraceTestByChannel(Eye, Target, ECC_Visibility, Params);
}

bool ASanctumEncounter::TryTakeTrialKey(const APawn* Pawn)
{
	if (!NearTrialKey(Pawn)) return false;
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::KeyPickup, 0.92f);
	}
	Encounter(Current);
	return Active == Current;
}

bool ASanctumEncounter::NearRelic(const APawn* Pawn) const
{
	if (!Pawn || !Relics.IsValidIndex(Current) || !Relics[Current] || (Run.Recovered & (1u << Current))) return false;
	const FVector Eye = Pawn->GetPawnViewLocation();
	const FVector Target = Relics[Current]->GetComponentLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SanctumReliquary), false, Pawn);
	return FVector::DistSquared(Pawn->GetActorLocation(), Target) <= FMath::Square(225.) &&
		!GetWorld()->LineTraceTestByChannel(Eye, Target, ECC_Visibility, Params);
}

bool ASanctumEncounter::TakeRelic(const APawn* Pawn)
{
	if (!NearRelic(Pawn)) return false;
	const int32 Option = ER::Sanctum::PlanTowerGallery(Floor.Rooms[Current]).Relic;
	if (!Run.Recover(Current, Option)) return false;
	if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		RunSub->ApplyRelicByOption(Option);
		SyncRunFromSubsystem();
	}
	Relics[Current]->SetVisibility(false);
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::RelicPickup, 0.88f);
	}
	return true;
}

void ASanctumEncounter::TickAmbient(float DeltaSeconds)
{
	AmbientClock += DeltaSeconds;
	for (int32 I = 0; I < Monoliths.Num(); ++I)
	{
		if (UStaticMeshComponent* Comp = Monoliths[I].Get())
		{
			const FMonolithAnim& A = MonolithAnims[I];
			const float T = AmbientClock * A.BobSpeed + A.Phase;
			const float BobZ = FMath::Sin(T) * A.BobAmp + FMath::Sin(T * 0.5f + 1.1f) * (A.BobAmp * 0.25f);
			const float MonolithPitch = FMath::Sin(T * 0.63f + 0.7f) * A.TiltAmp;
			const float MonolithRoll = FMath::Cos(T * 0.51f + 2.0f) * A.TiltAmp;
			const float MonolithYaw = A.BaseYaw + AmbientClock * A.YawSpeed;
			Comp->SetRelativeLocationAndRotation(A.BaseLoc + FVector(0, 0, BobZ), FRotator(MonolithPitch, MonolithYaw, MonolithRoll));
		}
	}
	for (int32 I = 0; I < TrialKeys.Num(); ++I)
	{
		if (UStaticMeshComponent* KeyComp = TrialKeys[I].Get())
		{
			if (!KeyComp->IsVisible()) continue;
			const float T = AmbientClock * 2.2f + float(I) * 1.37f;
			const FVector BaseLoc = TrialKeyBaseLocs.IsValidIndex(I) ? TrialKeyBaseLocs[I] : KeyComp->GetRelativeLocation();
			const float BobZ = FMath::Sin(T) * 16.f;
			KeyComp->SetRelativeLocationAndRotation(
				BaseLoc + FVector(0.f, 0.f, BobZ),
				FRotator(28.f + FMath::Sin(T * 0.7f) * 8.f, AmbientClock * 52.f + float(I) * 47.f, 35.f));
		}
	}
}

void ASanctumEncounter::OnRelicChosen(int32 OptionIndex)
{
	if (!Run.bReward) return;
	Run.Choose(OptionIndex);
	SyncRunFromSubsystem();
}

bool ASanctumEncounter::HandleLayerInteract(APlayerController* PC)
{
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn) return false;

	if (TakeRelic(Pawn) || TryTakeTrialKey(Pawn))
	{
		return true;
	}

	if (Active < 0 && Current >= 0 && !Run.Done(Current) && Floor.Rooms[Current].Role == ER::Sanctum::ERole::Rest)
	{
		if (Run.Finish(Floor, Current))
		{
			if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
			{
				RunSub->HealToFull();
				SyncRunFromSubsystem();
			}
			if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
			{
				Audio->PlaySFX2D(ESanctumSFX::SilverTreeHeal, 0.90f);
			}
			return true;
		}
	}
	return false;
}

void ASanctumEncounter::TickLayer(APlayerController* PC, float Dt)
{
	if (!PC || !PC->GetPawn())
	{
		return;
	}
	Current = Floor.Locate(ToLocal(PC->GetPawn()->GetActorLocation()));
	if (Current >= 0)
	{
		Run.Visited |= 1u << Current;
	}
	if (Active >= 0)
	{
		UpdateTrial(PC, Dt);
	}
}

void ASanctumEncounter::UpdateResidence(bool bResident, const APawn* Viewer)
{
	if (IsHidden() == bResident)
	{
		SetActorHiddenInGame(!bResident);
		SetActorEnableCollision(bResident);
	}
	const FVector Local = Viewer ? ToLocal(Viewer->GetActorLocation()) : FVector::ZeroVector;
	if (bInside && !Viewer)
	{
		if (auto* Pool = UERProjectilePoolSubsystem::Get(this)) Pool->DeactivateInFrame(this);
		Current = Focus = INDEX_NONE;
		CorePendingShots.Reset();
		for (auto& Mark : Warning) Mark->SetVisibility(false);
	}
	bInside = Viewer != nullptr;
	if (!bInside && !AwakeRooms && Host->GetRelicDrops().IsEmpty()) return;

	// Wake inside the geometry's collision radius. Hysteresis keeps doorway
	// strafing from repeatedly recreating physics bodies or rerolling enemies.
	uint32 Next = 0;
	for (int32 I = 0; I < Floor.Rooms.Num() && Viewer; ++I)
	{
		const uint32 Bit = 1u << I;
		const double Range = (AwakeRooms & Bit) ? 9000. : 7400.;
		if ((Local - Floor.Rooms[I].Center()).GetAbsMax() > Range) continue;
		Next |= Bit;
		if (!(SpawnedRooms & Bit))
		{
			WakeRoom(I);
			SpawnedRooms |= Bit;
		}
	}
	if (Next != AwakeRooms)
	{
		for (auto& Drone : Drones)
		{
			if (!IsValid(Drone)) continue;
			const uint32 Bit = 1u << Drone->GetRoomIndex();
			if ((Next ^ AwakeRooms) & Bit) Drone->SetRoomAwake((Next & Bit) != 0);
		}
		AwakeRooms = Next;
	}
	for (auto& Drop : Host->GetRelicDrops())
	{
		if (!IsValid(Drop) || Drop->GetOwner() != this) continue;
		Drop->SetRoomAwake(Viewer && (ToLocal(Drop->GetActorLocation()) - Local).GetAbsMax() < 7500.);
	}
}

void ASanctumEncounter::ReleaseInterior()
{
	if (auto* Pool = UERProjectilePoolSubsystem::Get(this)) Pool->DeactivateInFrame(this);
	Host->DestroyRelicDropsFor(this);
	for (auto& Drone : Drones)
	{
		if (IsValid(Drone)) Drone->Destroy();
	}
	Destroy();
}
