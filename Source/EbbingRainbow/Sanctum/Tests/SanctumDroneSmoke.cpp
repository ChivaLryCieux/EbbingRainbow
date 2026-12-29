#include "Campaign/Tests/ERSmokeDriverSubsystem.h"

#if !UE_BUILD_SHIPPING
#include "Campaign/Combat/ERProjectilePoolSubsystem.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERCollisionChannels.h"
#include "Core/ERLog.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Sanctum/Combat/SanctumCharacter.h"
#include "Sanctum/Combat/SanctumDroneExhaust.h"
#include "Sanctum/Combat/SanctumEnemy.h"
#include "Sanctum/Mode/SanctumGameMode.h"
#include "Sanctum/Encounter/SanctumEncounter.h"
#include "TimerManager.h"

void UERSmokeDriverSubsystem::TickDroneSmoke(int32 Frame)
{
	UWorld* World = GetWorld();
	auto* GM = World->GetAuthGameMode<ASanctumGameMode>();
	auto* PC = World->GetFirstPlayerController();
	auto* Hero = PC ? Cast<ASanctumCharacter>(PC->GetPawn()) : nullptr;
	auto Fail = [Frame](const TCHAR* Why)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Sanctum] Drone FAIL frame=%d %s"), Frame, Why);
		FPlatformMisc::RequestExit(false);
	};
	if (!Hero || !GM || !GM->IsCombatActive()) return Fail(TEXT("combat unavailable"));

	// Empty air above the generated floor isolates steering from random cover.
	const bool bHeavy = Frame >= 680;
	const int32 Step = Frame % 680;
	const FVector Center(0, 0, bHeavy ? 60000 : 30000);
	const FVector Start = Center + FVector(0, 0, 500);
	if (Frame == 0)
	{
		// Exercise real BattleLOS sweeps in a narrow lane, then recycle the same actor.
		const FVector Origin(0, 0, 90000);
		for (float X : {-300.f, 300.f})
		{
			auto* Wall = NewObject<UBoxComponent>(GM->Stage);
			Wall->InitBoxExtent(FVector(10, 200, 200));
			Wall->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Wall->SetCollisionResponseToAllChannels(ECR_Ignore);
			Wall->SetCollisionResponseToChannel(ER_TRACE_BATTLELOS, ECR_Block);
			Wall->SetWorldLocation(Origin + FVector(X, 0, 0));
			Wall->RegisterComponent();
		}
		auto* Pool = UERProjectilePoolSubsystem::Get(World);
		auto* Ball = Pool->AcquireProjectile(Origin, FRotator::ZeroRotator, GM);
		Ball->InitProjectile(nullptr, false, FVector(650, 0, 0), 11, 43, FLinearColor::White, 1, FVector(.86), 8, ESanctumRound::Pulse);
		UMaterialInterface* Ink = Ball->Visual->GetMaterial(0);
		if (!Ink || Ink->GetName() != TEXT("M_DronePulse")) return Fail(TEXT("pulse material"));
		int32 Bounces = 0;
		for (int32 I = 0; I < 480; ++I)
		{
			const double Before = Ball->Velocity.X;
			Ball->Tick(1.f / 60.f);
			if (!Ball->IsPoolActive() && I < 479) return Fail(TEXT("early pulse retirement"));
			if (Ball->IsPoolActive() && (FMath::Abs(Ball->GetActorLocation().X) > 248 ||
				!FMath::IsNearlyEqual(Ball->Velocity.Size(), 650., .01))) return Fail(TEXT("pulse tunneling / energy loss"));
			if (Before * Ball->Velocity.X < 0.) ++Bounces;
		}
		if (Ball->IsPoolActive()) Ball->Tick(.001f);
		if (Ball->IsPoolActive() || Bounces < 10) return Fail(TEXT("bounce count / expiry"));
		auto* Reused = Pool->AcquireProjectile(Origin, FRotator::ZeroRotator);
		Reused->InitProjectile(nullptr, false, FVector(3850, 0, 0), 4, 5, FLinearColor::Red, 9, FVector(.1), 1.8f, ESanctumRound::Tracer);
		if (Reused != Ball || Reused->Visual->GetMaterial(0) == Ink) return Fail(TEXT("pulse material leaked"));
		Reused->Tick(.1f);
		if (Reused->IsPoolActive()) return Fail(TEXT("tracer reflected"));
		UE_LOG(LogERWFC, Log, TEXT("[Sanctum] Pulse PASS bounces=%d lifetime=8s recycle=tracer"), Bounces);

		// An oversized last tick must cover exactly the remaining lifetime, even on a recycled actor.
		auto* FinalShot = Pool->AcquireProjectile(Origin, FRotator::ZeroRotator, Hero);
		if (FinalShot != Ball) return Fail(TEXT("unexpected pool reuse order"));
		const bool bNewOwner = FinalShot->GetOwner() == Hero;
		FinalShot->InitProjectile(Hero, true, FVector(0, 1000, 0), 4, 5, FLinearColor::Red, 9, FVector(.1), .25f);
		FinalShot->Tick(.2f);
		FinalShot->Tick(.1f);
		if (FinalShot->IsPoolActive() || !FinalShot->GetActorLocation().Equals(Origin + FVector(0, 250, 0), .01))
			return Fail(TEXT("lost or overshot final partial projectile step"));
		if (!bNewOwner || FinalShot->GetOwner()) return Fail(TEXT("projectile owner leaked across leases"));
		UE_LOG(LogERWFC, Log, TEXT("[Sanctum] Projectile lifetime PASS final partial step, owner reset"));

		// Fill every retained slot. An externally destroyed active shot must immediately free its slot.
		auto Launch = [&]()
		{
			auto* Shot = Pool->AcquireProjectile(Origin, FRotator::ZeroRotator, Hero);
			if (Shot) Shot->InitProjectile(Hero, true, FVector(0, 1000, 0), 4, 5, FLinearColor::Red, 9, FVector(.1), 1.f);
			return Shot;
		};
		TSet<ASanctumProjectile*> Live;
		for (int32 I = 0; I < UERProjectilePoolSubsystem::MaxPooledProjectiles; ++I)
		{
			auto* Shot = Launch();
			if (!Shot || Live.Contains(Shot)) return Fail(TEXT("pool returned a live projectile twice"));
			Live.Add(Shot);
		}
		auto* Overflow = Launch();
		if (!Overflow || Live.Contains(Overflow)) return Fail(TEXT("no overflow shot"));
		if (!Live.Remove(FinalShot)) return Fail(TEXT("released projectile missing from pool"));
		FinalShot->Destroy();
		auto* Replacement = Launch();
		if (!Replacement || Live.Contains(Replacement)) return Fail(TEXT("no replacement slot"));
		Live.Add(Replacement);
		Pool->DeactivateInFrame(nullptr);
		if (IsValid(Overflow)) return Fail(TEXT("overflow shot retained"));
		for (auto* Shot : Live)
		{
			if (!IsValid(Shot) || Shot->IsPoolActive() || Shot->GetOwner())
				return Fail(TEXT("pool slot lost or still active"));
		}
		UE_LOG(LogERWFC, Log, TEXT("[Sanctum] Projectile pool PASS slots=%d overflow, external destruction, frame cleanup"), Live.Num());
	}
	if (Step == 0)
	{
		Hero->GetCharacterMovement()->DisableMovement();
		Hero->SetActorLocation(Start + FVector(8000, 0, 0), false, nullptr, ETeleportType::TeleportPhysics);
		TestDrone = World->SpawnActor<ASanctumDrone>(Start, FRotator::ZeroRotator);
		if (!TestDrone.IsValid()) return Fail(TEXT("spawn"));
		TestDrone->InitDrone(bHeavy ? EDroneKind::SciFi : EDroneKind::Concept, Center, 3400, 3000, 0, 157, 0);
		PeakSpin = 0.f;
		PeakKick = 0.f;
	}
	ASanctumDrone* D = TestDrone.Get();
	if (!D || !D->bRoomFlight || D->GetActorLocation().ContainsNaN()) return Fail(TEXT("invalid flight"));
	USphereComponent* Body = D->BodySphere;
	const FVector Pos = D->GetActorLocation();
	if (Step == 55)
	{
		if (!Body->IsSimulatingPhysics() || D->IsEngaged() || FVector::Dist(Start, Pos) < 70.f ||
			FMath::Abs(Pos.Z - Start.Z) > 300.f) return Fail(TEXT("patrol / hover"));
		Hero->SetActorLocation(Pos + D->GetActorForwardVector() * 1750.f, false, nullptr, ETeleportType::TeleportPhysics);
	}
	if (Step == 56) D->AttackCooldown = .05f;
	int32 Beams = 0;
	for (auto& Beam : D->AimBeams) if (Beam->IsVisible()) ++Beams;
	if (Step >= 56 && Step < 225)
	{
		if (Beams == 5)
		{
			if (LockFrames || DarkFrames) return Fail(TEXT("scan restarted"));
			if (++ScanFrames == 1)
			{
				if (D->AimBeams[0]->GetUpVector().Dot(D->AimBeams.Last()->GetUpVector()) > .94)
					return Fail(TEXT("scan fan too narrow"));
				TestSighting = D->LockedAim;
				Hero->AddActorWorldOffset(D->GetActorRightVector() * 580.f);
			}
			if (ScanFrames == 40 && D->AimBeams[0]->GetUpVector().Dot(D->AimBeams.Last()->GetUpVector()) < .999)
				return Fail(TEXT("scan failed to converge"));
		}
		else if (Beams == 1)
		{
			if (DarkFrames || ScanFrames == 0) return Fail(TEXT("missing fan"));
			const FTransform Ray = D->AimBeams[2]->GetComponentTransform();
			if (++LockFrames == 1) FixedRay = Ray;
			if (!FixedRay.Equals(Ray, .01)) return Fail(TEXT("laser did not freeze"));
		}
		else if (Beams != 0) return Fail(TEXT("beam count"));
		else if (!bHeavy && D->bTelegraphing) ++DarkFrames;
		if (!bHeavy && (D->bTelegraphing || D->BurstElapsed >= 0.f) && !D->LockedAim.Equals(TestSighting, .1))
			return Fail(TEXT("aim tracked dodging player"));
		if (D->BurstElapsed >= 0.f)
		{
			if (DarkFrames == 0 || Beams != 0) return Fail(TEXT("no dark gap before burst"));
			++BurstFrames;
		}
		if (D->ChargingBall && D->ChargingBall->IsVisible())
		{
			if (bSawPulse || D->bBraking) return Fail(TEXT("charge overlapped launch or braking"));
			MaxChargeSpeed = FMath::Max(MaxChargeSpeed, float(Body->GetPhysicsLinearVelocity().Size()));
			if (D->ChargingBall->GetComponentScale().X < .859) ++FormFrames;
			else
			{
				if (++HoldFrames == 1) HeldBall = D->ChargingBall->GetComponentLocation();
				if (!D->ChargingBall->GetComponentLocation().Equals(HeldBall, .1)) return Fail(TEXT("pulse drift"));
			}
		}
		if (bHeavy && !bSawPulse && D->PatternToggle > 0)
		{
			for (TActorIterator<ASanctumProjectile> It(World); It; ++It)
			{
				if (!It->IsPoolActive() || It->Shooter.Get() != D) continue;
				if (It->Round != ESanctumRound::Pulse || It->Velocity.GetSafeNormal().Dot(D->GetActorForwardVector()) < .98 ||
					!FMath::IsNearlyEqual(It->Velocity.Size(), 650., .01)) return Fail(TEXT("pulse alignment / speed"));
				bSawPulse = true;
			}
		}
	}
	if (Step == 225)
	{
		if (!D->IsEngaged() || D->PatternToggle == 0) return Fail(TEXT("acquisition / barrage"));
		if (bHeavy)
		{
			UE_LOG(LogERWFC, Log, TEXT("[Sanctum] Pulse form=%d hold=%d peak drift=%.1f cm/s"), FormFrames, HoldFrames, MaxChargeSpeed);
			if (!bSawPulse || FormFrames < 38 || HoldFrames < 21 || MaxChargeSpeed > 12.f) return Fail(TEXT("brake / form / hold / launch"));
		}
		if (!bHeavy)
		{
			UE_LOG(LogERWFC, Log, TEXT("[Sanctum] Scan=%d lock=%d gap=%d burst=%d shots=%d"), ScanFrames, LockFrames, DarkFrames, BurstFrames, D->BurstShots);
			if (FMath::Abs(ScanFrames - 42) > 1 || FMath::Abs(LockFrames - 20) > 1 || FMath::Abs(DarkFrames - 10) > 1 ||
				FMath::Abs(BurstFrames - 60) > 1 || D->BurstShots != 12)
				return Fail(TEXT("laser / one-second burst"));
		}
		TestSighting = D->LastSighting;
		// A visibility-only screen cuts LOS without blocking flight.
		auto* Screen = NewObject<UBoxComponent>(GM->Stage);
		Screen->InitBoxExtent(FVector(220));
		Screen->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Screen->SetCollisionResponseToAllChannels(ECR_Ignore);
		Screen->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		Screen->SetWorldLocation(Hero->GetActorLocation());
		Screen->RegisterComponent();
		Hero->AddActorWorldOffset(FVector(0, 90, 0));
	}
	if (Step == 280)
	{
		if (!D->IsEngaged() || D->LostSightTimer < .7f || D->bTelegraphing || D->BurstElapsed >= 0.f ||
			Beams || (D->ChargingBall && D->ChargingBall->IsVisible()) || !D->PendingShots.IsEmpty() ||
			!D->LastSighting.Equals(TestSighting, 1.)) return Fail(TEXT("lost sight memory"));
		Hero->SetActorLocation(Start + FVector(8000, 0, 0), false, nullptr, ETeleportType::TeleportPhysics);
	}
	if (Step == 550)
	{
		if (D->IsEngaged()) return Fail(TEXT("return to patrol"));
		// Start the impulse measurement at rest. A patrol turn can already be near
		// the angular-speed cap, leaving no headroom for the measured increment.
		Body->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
		Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
		D->RoamTarget = Pos + D->GetActorForwardVector() * 1000.f;
		D->RoamTimer = 2.f;
		const FVector Forward = D->GetActorForwardVector();
		ShotAxis = Forward;
		const FVector Wing = Pos + D->GetActorRightVector() * (D->GetBodyRadius() * .74f);
		auto* Bolt = World->SpawnActor<ASanctumProjectile>(Wing - Forward * 235.f, Forward.Rotation());
		if (!Bolt) return Fail(TEXT("bolt spawn"));
		Bolt->InitProjectile(Hero, true, Forward * 6800.f, 24.f, 10.f, FLinearColor::White, 1.f, FVector(.1), 1.f);
	}
	// Subtract existing patrol motion. A hit on local +Y along +X must turn toward -Z.
	if (Step >= 550 && Step <= 555)
	{
		const FVector V = Body->GetPhysicsLinearVelocity();
		const FVector Spin = Body->GetPhysicsAngularVelocityInRadians();
		if (D->HP == D->MaxHP)
		{
			PreHitVelocity = V;
			PreHitSpin = Spin;
			PreHitPosition = Pos;
		}
		else
		{
			PeakKick = FMath::Max(PeakKick, float((V - PreHitVelocity).Dot(ShotAxis)));
			PeakSpin = FMath::Max(PeakSpin, float((PreHitSpin - Spin).Dot(D->GetActorUpVector())));
		}
	}
	if (Step == 557)
	{
		// At 60 Hz the projectile crosses the near edge of the wing on its second frame.
		const float Travel = (Pos - PreHitPosition - PreHitVelocity * .1f).Dot(ShotAxis);
		UE_LOG(LogERWFC, Log, TEXT("[Sanctum] impact heavy=%d kick=%.1f cm/s spin=%.2f rad/s travel=%.1f cm"),
			bHeavy, PeakKick, PeakSpin, Travel);
		if (PeakKick < (bHeavy ? 210.f : 430.f) || Travel < (bHeavy ? 18.f : 36.f) ||
			PeakSpin < (bHeavy ? 2.2f : 5.f)) return Fail(TEXT("weak or reversed physical impulse"));
	}
	if (Step == 572)
	{
		if (!FMath::IsNearlyEqual(D->MaxHP - D->HP, 24.f) || D->RightDamage <= .1f || D->LeftDamage > 0.f ||
			!D->Exhaust || !D->Exhaust->IsVisible() || D->Exhaust->GetNumSections() != 1)
			return Fail(TEXT("off-axis damage / spin / exhaust"));
		UE_LOG(LogERWFC, Log, TEXT("[Sanctum] Drone heavy=%d mass=%.1f kg peakSpin=%.2f rad/s motorDamage=%.2f"),
			bHeavy, Body->GetMass(), PeakSpin, D->RightDamage);
	}
	if (Step == 625)
	{
		if (D->ImpactRelease > 0.f || D->Shock > .1f || D->GetActorUpVector().Z < .7f || D->GetFlightDamage() <= 0.f)
			return Fail(TEXT("attitude recovery / persistent damage"));
		D->bTelegraphing = true;
		if (D->ChargingBall) D->ChargingBall->SetVisibility(true);
		for (auto& Beam : D->AimBeams) Beam->SetVisibility(true);
		D->PendingShots.AddDefaulted();
		FHitResult Hit;
		Hit.bBlockingHit = true;
		Hit.ImpactPoint = Pos + D->GetActorRightVector() * D->GetBodyRadius();
		D->ApplyDroneDamage(D->MaxHP * .32f, D->GetActorForwardVector(), &Hit);
		if (D->RecoveryTime <= 0.f || D->bTelegraphing || !D->PendingShots.IsEmpty())
			return Fail(TEXT("motor failure / volley interrupt"));
		if ((D->ChargingBall && D->ChargingBall->IsVisible()) ||
			D->AimBeams.ContainsByPredicate([](const auto& Beam){ return Beam->IsVisible(); }))
			return Fail(TEXT("weapon visuals left after stagger"));
	}
	if (Step == 650)
	{
		PreHitVelocity = Body->GetPhysicsLinearVelocity();
		ShotAxis = PreHitVelocity.X > 0.f ? -FVector::ForwardVector : FVector::ForwardVector;
		D->ApplyDroneDamage(D->MaxHP, ShotAxis);
		if (!D->IsDead() || D->IsEngaged() || !Body->IsSimulatingPhysics() || D->IsHealthBarVisible())
			return Fail(TEXT("wreck transition"));
	}
	if (Step == 652 && (Body->GetPhysicsLinearVelocity() - PreHitVelocity).Dot(ShotAxis) < 270.f)
		return Fail(TEXT("killing round lost its impulse"));
	if (Step == 678)
	{
		int32 Flying = 0;
		for (auto& Piece : D->WreckPieces)
		{
			if (Piece->IsSimulatingPhysics() && FVector::Dist(Piece->GetComponentLocation(), Pos) > 30.f) ++Flying;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Sanctum] Wreck heavy=%d pieces=%d separated=%d"), bHeavy, D->WreckPieces.Num(), Flying);
		if (D->WreckPieces.Num() != 6 || Flying < 4) return Fail(TEXT("physical separation"));
	}
	if (Frame == 1359)
	{
		for (const ASanctumDrone* Other : GM->GetDrones())
		{
			if (!Other || !Other->BodySphere->IsSimulatingPhysics() ||
				Other->GetActorLocation().Z < Other->RoomCenter.Z - 100.f)
				return Fail(TEXT("room drone fell through floor"));
		}
		UE_LOG(LogERWFC, Log, TEXT("[Sanctum] Drone PASS frames=%d roomDrones=%d"), Frame + 1, GM->GetDrones().Num());
		FPlatformMisc::RequestExit(false);
		return;
	}
	World->GetTimerManager().SetTimerForNextTick(
		FTimerDelegate::CreateUObject(this, &UERSmokeDriverSubsystem::TickDroneSmoke, Frame + 1));
}
#endif
