#include "Campaign/Tests/ERSmokeDriverSubsystem.h"

#if !UE_BUILD_SHIPPING
#include "Campaign/ERHealthComponent.h"
#include "Campaign/ERRunSubsystem.h"
#include "Camera/CameraComponent.h"
#include "Core/ERLog.h"
#include "Engine/World.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/Material.h"
#include "ProceduralMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Orbital/OrbitalCharacter.h"
#include "Orbital/OrbitalGameMode.h"
#include "Orbital/OrbitalGravitySubsystem.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Orbital/OrbitalMovementComponent.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "Sanctum/SanctumEnemy.h"
#include "Sanctum/SanctumRelicDrop.h"
#include "Sanctum/SanctumRifle.h"

void UERSmokeDriverSubsystem::TickOrbitalSmoke(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	AOrbitalGameMode* GM = World ? World->GetAuthGameMode<AOrbitalGameMode>() : nullptr;
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	AOrbitalCharacter* Hero = PC ? Cast<AOrbitalCharacter>(PC->GetPawn()) : nullptr;
	UOrbitalMovementComponent* Move = Hero ? Hero->GetOrbitalMovement() : nullptr;
	AOrbitalStageActor* StageActor = GM ? GM->GetStageActor() : nullptr;
	if (!World || !GM || !PC || !Hero || !Move)
	{
		return;
	}

	++SmokeFrames;
	SmokePhaseTime += DeltaSeconds;

	auto Fail = [&](const FString& Reason)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Smoke FAIL phase=%d: %s"), SmokePhase, *Reason);
		bOrbitalSmokeActive = false;
		UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, true);
	};

	if (SmokeFrames > 2600)
	{
		Fail(TEXT("Timeout"));
		return;
	}

	auto FindPlanet = [&](bool bIce) -> const AOrbitalGravityZone*
	{
		if (!StageActor) return nullptr;
		for (const AOrbitalGravityZone* Z : StageActor->GetZones())
		{
			if (Z && Z->GetShape() == EOrbitalGravityShape::SphericalPoint
				&& ((bIce && Z->GetGravityScale() >= 1.f) || (!bIce && Z->GetGravityScale() < 1.f)))
			{
				return Z;
			}
		}
		return nullptr;
	};

	switch (SmokePhase)
	{
	case 0: // Verify intentional ring-gravity spawn, rifle exists, fire shots & check ammo decrement
	{
		if (SmokePhaseTime < 0.2f)
		{
			break;
		}
		const AOrbitalGravityZone* SpawnRing = nullptr;
		if (StageActor)
		{
			for (const AOrbitalGravityZone* Field : StageActor->GetZones())
			{
				if (Field && Field->GetShape() == EOrbitalGravityShape::CentrifugalRing)
				{
					SpawnRing = Field;
					break;
				}
			}
		}
		if (!SpawnRing)
		{
			Fail(TEXT("Missing centrifuge ring zone at spawn"));
			return;
		}
		const FVector RingLocal = SpawnRing->GetActorTransform().InverseTransformPositionNoScale(Hero->GetActorLocation());
		const float RingRadial = FVector2D(RingLocal.Y, RingLocal.Z).Size();
		const FVector ExpectedDir = SpawnRing->GetActorQuat().RotateVector(
			FVector(0.f, RingLocal.Y, RingLocal.Z) / FMath::Max(RingRadial, 1.f)).GetSafeNormal();
		if (Hero->IsInZeroG()
			|| Hero->GetActiveZone() != SpawnRing
			|| Hero->GetActiveGravityShape() != EOrbitalGravityShape::CentrifugalRing
			|| !Hero->GetActiveGravityDir().Equals(ExpectedDir, 0.02f)
			|| !FMath::IsNearlyEqual(Hero->GetActiveGravityScale(), SpawnRing->GetGravityScale(), 0.02f))
		{
			Fail(FString::Printf(TEXT("Expected ring-gravity spawn at %s: ZeroG=%d Shape=%d Scale=%.2f Dir=%s ExpectedDir=%s"),
				*Hero->GetActorLocation().ToCompactString(), Hero->IsInZeroG() ? 1 : 0,
				int32(Hero->GetActiveGravityShape()), Hero->GetActiveGravityScale(),
				*Hero->GetActiveGravityDir().ToCompactString(), *ExpectedDir.ToCompactString()));
			return;
		}
		ASanctumRifle* Rifle = Hero->GetSanctumRifle();
		if (!Rifle)
		{
			Fail(TEXT("Missing SanctumRifle"));
			return;
		}
		SmokeInitialAmmo = Rifle->GetBulletCount();
		Hero->DoStartFiring();
		SmokePhase = 1;
		SmokePhaseTime = 0.f;
		break;
	}
	case 1: // Wait a couple shots then stop firing & move out breach into Zero-G
	{
		if (SmokePhaseTime < 0.30f)
		{
			break;
		}
		Hero->DoStopFiring();
		if (Hero->GetSanctumRifle()->GetBulletCount() >= SmokeInitialAmmo)
		{
			Fail(TEXT("Rifle ammo did not decrement"));
			return;
		}
		Hero->SetActorLocation(FVector(1150.f, 0.f, 270.f), false, nullptr, ETeleportType::TeleportPhysics);
		SmokePhase = 2;
		SmokePhaseTime = 0.f;
		break;
	}
	case 2: // Verify Zero-G entry + 6DOF pitch past 105 deg & roll + thrust acceleration
	{
		if (!Hero->IsInZeroG())
		{
			if (SmokePhaseTime > 0.25f)
			{
				Fail(TEXT("Did not transition to Zero-G outside the station"));
			}
			break;
		}
		if (SmokePhaseTime < 0.65f)
		{
			Hero->ApplyLookDelta(0.f, 200.f * DeltaSeconds, 0.f);
			Hero->SetSmokeControlOverride(true, FVector(1.f, 0.f, 0.f), true, false, 0.f);
		}
		else
		{
			Hero->SetSmokeControlOverride(true, FVector(1.f, 0.f, 0.f), true, false, 1.f);
		}
		SmokePeakPitchCos = FMath::Min(SmokePeakPitchCos, FVector::DotProduct(Hero->GetViewQuat().GetForwardVector(), FVector::ForwardVector));
		if (!FMath::IsNearlyZero(Hero->GetViewQuat().Rotator().Roll, 5.f))
		{
			bSmokeSawRoll = true;
		}
		if (SmokePhaseTime >= 1.05f)
		{
			if (SmokePeakPitchCos > -0.25f || !bSmokeSawRoll)
			{
				Fail(FString::Printf(TEXT("6DOF rotation check failed: peakCos=%.2f sawRoll=%d"), SmokePeakPitchCos, bSmokeSawRoll ? 1 : 0));
				return;
			}
			if (Move->Velocity.Size() < 300.f)
			{
				Fail(FString::Printf(TEXT("Zero-G thrust velocity too low: %.1f"), Move->Velocity.Size()));
				return;
			}
			Hero->SetSmokeControlOverride(true, FVector::ZeroVector, false, true, 0.f);
			SmokePhase = 3;
			SmokePhaseTime = 0.f;
		}
		break;
	}
	case 3: // Verify retro-brake slows velocity near zero
	{
		if (Move->Velocity.Size() < 60.f)
		{
			bSmokeSawBrake = true;
		}
		if (SmokePhaseTime >= 1.4f)
		{
			Hero->SetSmokeControlOverride(false, FVector::ZeroVector, false, false, 0.f);
			if (!bSmokeSawBrake)
			{
				Fail(FString::Printf(TEXT("Retro-brake failed, residual speed=%.1f"), Move->Velocity.Size()));
				return;
			}
			Hero->SetActorLocation(FVector(3600.f, 1100.f, 520.f), false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			SmokePhase = 4;
			SmokePhaseTime = 0.f;
		}
		break;
	}
	case 4: // Verify Segment B (+Y gravity) & alignment
	{
		if (SmokePhaseTime < 0.7f)
		{
			break;
		}
		if (Hero->IsInZeroG() || !Hero->GetActiveGravityDir().Equals(FVector(0.f, 1.f, 0.f), 0.05f))
		{
			Fail(FString::Printf(TEXT("Segment B gravity mismatch: ZeroG=%d Dir=%s"),
				Hero->IsInZeroG() ? 1 : 0, *Hero->GetActiveGravityDir().ToCompactString()));
			return;
		}
		if (FVector::DotProduct(Hero->GetBodyQuat().GetUpVector(), FVector(0.f, -1.f, 0.f)) < 0.92f)
		{
			Fail(TEXT("Character Up did not align to Segment B (-Y)"));
			return;
		}
		Hero->SetActorLocation(FVector(2000.f, -1000.f, 1750.f), false, nullptr, ETeleportType::TeleportPhysics);
		Move->StopMovementImmediately();
		SmokePhase = 5;
		SmokePhaseTime = 0.f;
		break;
	}
	case 5: // Verify Segment C (+Z gravity) & upside-down alignment, then shoot a target core
	{
		if (SmokePhaseTime < 0.8f)
		{
			break;
		}
		if (Hero->IsInZeroG() || !Hero->GetActiveGravityDir().Equals(FVector(0.f, 0.f, 1.f), 0.05f))
		{
			Fail(FString::Printf(TEXT("Segment C gravity mismatch: ZeroG=%d Dir=%s"),
				Hero->IsInZeroG() ? 1 : 0, *Hero->GetActiveGravityDir().ToCompactString()));
			return;
		}
		if (FVector::DotProduct(Hero->GetBodyQuat().GetUpVector(), FVector(0.f, 0.f, -1.f)) < 0.92f)
		{
			Fail(TEXT("Character Up did not align to Segment C (-Z)"));
			return;
		}
		if (StageActor && StageActor->GetTargets().Num() > 0 && StageActor->GetTargets()[0])
		{
			AOrbitalTargetCore* Target = StageActor->GetTargets()[0];
			const FVector AimPos = Target->GetActorLocation() - FVector(240.f, 0.f, 60.f);
			Hero->SetActorLocation(AimPos, false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			const FVector Dir = (Target->GetActorLocation() - Hero->GetFirstPersonCameraComponent()->GetComponentLocation()).GetSafeNormal();
			Hero->SetSmokeViewDirection(Dir);
			Hero->DoStartFiring();
		}
		SmokePhase = 6;
		SmokePhaseTime = 0.f;
		break;
	}
	case 6: // Wait for target shatter
	{
		if (StageActor && StageActor->GetTargets().Num() > 0 && StageActor->GetTargets()[0] && !StageActor->GetTargets()[0]->IsShattered())
		{
			const FVector Dir = (StageActor->GetTargets()[0]->GetActorLocation() - Hero->GetFirstPersonCameraComponent()->GetComponentLocation()).GetSafeNormal();
			Hero->SetSmokeViewDirection(Dir);
		}
		if (StageActor && StageActor->GetShatteredCount() >= 1)
		{
			Hero->DoStopFiring();
			const AOrbitalGravityZone* Glacier = FindPlanet(true);
			if (!Glacier)
			{
				Fail(TEXT("Missing Glacier planet zone"));
				return;
			}
			Hero->SetActorLocation(Glacier->GetActorLocation() + FVector::UpVector * (Glacier->GetSurfaceRadiusAt(FVector::UpVector) + 230.f),
				false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			SmokePhase = 7;
			SmokePhaseTime = 0.f;
			return;
		}
		if (SmokePhaseTime > 1.5f)
		{
			Hero->DoStopFiring();
			Fail(TEXT("Target core did not shatter when shot"));
		}
		break;
	}
	case 7: // Verify Mini-Planet 1 North Pole landing & altitude falloff, then move to South Pole
	{
		if (SmokePhaseTime < 0.9f)
		{
			break;
		}
		if (Hero->IsInZeroG()
			|| Hero->GetActiveGravityShape() != EOrbitalGravityShape::SphericalPoint
			|| !Hero->GetActiveGravityDir().Equals(FVector(0.f, 0.f, -1.f), 0.12f))
		{
			Fail(FString::Printf(TEXT("Planet 1 North Pole gravity mismatch: ZeroG=%d Shape=%d Dir=%s"),
				Hero->IsInZeroG() ? 1 : 0, int32(Hero->GetActiveGravityShape()), *Hero->GetActiveGravityDir().ToCompactString()));
			return;
		}
		if (!Move->IsMovingOnGround())
		{
			Fail(FString::Printf(TEXT("Did not land on Mini-Planet 1 North Pole Cube-Sphere mesh (pos=%s)"),
				*Hero->GetActorLocation().ToCompactString()));
			return;
		}
		const AOrbitalGravityZone* Glacier = FindPlanet(true);
		if (!Glacier)
		{
			Fail(TEXT("Missing Glacier planet zone"));
			return;
		}
		if (const UOrbitalGravitySubsystem* GravSub = UOrbitalGravitySubsystem::Get(World))
		{
			FOrbitalGravitySample HighSample;
			const float HighAlt = Glacier->GetSurfaceRadius() + (Glacier->GetOuterRadius() - Glacier->GetSurfaceRadius()) * 0.72f;
			if (!GravSub->SampleGravity(Glacier->GetActorLocation() + FVector::UpVector * HighAlt, HighSample)
				|| HighSample.GravityScale >= 1.10f)
			{
				Fail(FString::Printf(TEXT("Spherical altitude falloff check failed: scale=%.2f"), HighSample.GravityScale));
				return;
			}
		}

		Hero->SetActorLocation(Glacier->GetActorLocation() - FVector::UpVector * (Glacier->GetSurfaceRadiusAt(-FVector::UpVector) + 230.f),
			false, nullptr, ETeleportType::TeleportPhysics);
		Move->StopMovementImmediately();
		SmokePhase = 8;
		SmokePhaseTime = 0.f;
		break;
	}
	case 8: // Verify Mini-Planet 1 South Pole + Mini-Planet 2 + CentrifugalRing + Drones + Health + Relics
	{
		if (SmokePhaseTime < 0.95f || (!Move->IsMovingOnGround() && SmokePhaseTime < 1.35f))
		{
			break;
		}
		if (Hero->IsInZeroG()
			|| Hero->GetActiveGravityShape() != EOrbitalGravityShape::SphericalPoint
			|| !Hero->GetActiveGravityDir().Equals(FVector(0.f, 0.f, 1.f), 0.12f))
		{
			Fail(FString::Printf(TEXT("Planet 1 South Pole gravity mismatch: ZeroG=%d Dir=%s"),
				Hero->IsInZeroG() ? 1 : 0, *Hero->GetActiveGravityDir().ToCompactString()));
			return;
		}
		if (FVector::DotProduct(Hero->GetBodyQuat().GetUpVector(), FVector(0.f, 0.f, -1.f)) < 0.90f)
		{
			Fail(TEXT("Character Up did not align to Planet 1 South Pole (-Z)"));
			return;
		}
		if (!Move->IsMovingOnGround())
		{
			Fail(FString::Printf(TEXT("Did not land on Mini-Planet 1 South Pole Cube-Sphere mesh (pos=%s vel=%s mode=%d)"),
				*Hero->GetActorLocation().ToCompactString(), *Move->Velocity.ToCompactString(), int32(Move->MovementMode)));
			return;
		}

		const UOrbitalGravitySubsystem* GravSub = UOrbitalGravitySubsystem::Get(World);
		const AOrbitalGravityZone* CalderaZone = FindPlanet(false);
		if (!GravSub || !CalderaZone)
		{
			Fail(TEXT("Missing UOrbitalGravitySubsystem or Caldera zone"));
			return;
		}
		FOrbitalGravitySample LowGSample;
		if (!GravSub->SampleGravity(CalderaZone->GetActorLocation() + FVector::UpVector * (CalderaZone->GetSurfaceRadiusAt(FVector::UpVector) + 180.f), LowGSample)
			|| LowGSample.Shape != EOrbitalGravityShape::SphericalPoint
			|| LowGSample.GravityScale > 0.55f)
		{
			Fail(FString::Printf(TEXT("Mini-Planet 2 low-G check failed: has=%d scale=%.2f"),
				LowGSample.bHasGravity ? 1 : 0, LowGSample.GravityScale));
			return;
		}

		if (!StageActor || StageActor->GetZones().Num() != 6 || StageActor->GetTotalTargetCount() != 9)
		{
			Fail(TEXT("Expected three bays, two planets, one centrifuge and nine cores"));
			return;
		}
		const AOrbitalGravityZone* Ring = nullptr;
		const AOrbitalGravityZone* Caldera = nullptr;
		for (const AOrbitalGravityZone* Field : StageActor->GetZones())
		{
			if (Field->GetShape() == EOrbitalGravityShape::CentrifugalRing) Ring = Field;
			if (Field->GetShape() == EOrbitalGravityShape::SphericalPoint && Field->GetGravityScale() < 1.f) Caldera = Field;
		}
		FOrbitalGravitySample Sample;
		if (!Ring || !Caldera || GravSub->SampleGravity(Ring->GetActorLocation(), Sample))
		{
			Fail(TEXT("Missing ring or caldera, or centrifuge hub is not free space"));
			return;
		}
		TInlineComponentArray<UInstancedStaticMeshComponent*> Batches(StageActor);
		int32 Windows = 0;
		for (auto* Batch : Batches)
		{
			auto* Mat = Batch->GetMaterial(0);
			if (Batch->IsCollisionEnabled() && Mat && Mat->GetBlendMode() == BLEND_Translucent)
				Windows += Batch->GetInstanceCount();
		}
		TInlineComponentArray<UProceduralMeshComponent*> Surfaces(StageActor);
		int32 Planets = 0;
		for (auto* Mesh : Surfaces)
		{
			if (!Mesh->IsCollisionEnabled()) continue;
			const auto* Section = Mesh->GetProcMeshSection(0);
			if (!Section || !Mesh->GetMaterial(0) || Mesh->GetMaterial(0)->GetMaterial()->GetFName() != TEXT("M_OrbitalStrata")
				|| Section->ProcIndexBuffer.Num() != (Section->ProcVertexBuffer.Num()-2)*6)
			{
				Fail(TEXT("Planet mesh topology or material invalid"));
				return;
			}
			double MinR = TNumericLimits<double>::Max(), MaxR = 0.;
			for (const auto& V : Section->ProcVertexBuffer)
			{
				const double R = V.Position.Size();
				MinR = FMath::Min(MinR,R);
				MaxR = FMath::Max(MaxR,R);
				if ((V.Normal | V.Position) <= 0.)
				{
					Fail(TEXT("Invalid planet surface normal"));
					return;
				}
			}
			if (MaxR - MinR < 180.)
			{
				Fail(TEXT("Missing relief"));
				return;
			}
			const FVector Center = Mesh->GetComponentLocation();
			const AOrbitalGravityZone* Planet = nullptr;
			for (const AOrbitalGravityZone* Field : StageActor->GetZones())
				if (Field->GetShape() == EOrbitalGravityShape::SphericalPoint && Field->GetActorLocation().Equals(Center))
					Planet = Field;
			for (const FVector& Axis : {FVector::UpVector, -FVector::UpVector, FVector::ForwardVector,
				-FVector::ForwardVector, FVector::RightVector, -FVector::RightVector})
			{
				FHitResult Ground;
				const bool bHit = Mesh->LineTraceComponent(Ground, Center + Axis*(MaxR+250.), Center, FCollisionQueryParams::DefaultQueryParam);
				if (!Planet || !bHit || FMath::Abs(FVector::Dist(Center, Ground.ImpactPoint) - Planet->GetSurfaceRadiusAt(Axis)) > 1.)
				{
					Fail(FString::Printf(TEXT("Planet collider differs from height field at %s along %s"),
						*Center.ToCompactString(), *Axis.ToCompactString()));
					return;
				}
			}
			++Planets;
		}
		if (Planets != 2 || Windows < 6 || Batches.Num() > 16)
		{
			Fail(FString::Printf(TEXT("Assembly planets=%d glass=%d batches=%d"), Planets, Windows, Batches.Num()));
			return;
		}
		const FTransform Hub = Ring->GetActorTransform();
		const double Deck = Ring->GetRingOuterRadius();
		for (int32 I = 0; I < 96; ++I)
		{
			const double A = UE_TWO_PI * I / 96.;
			const FVector Out = Hub.TransformVectorNoScale({0,FMath::Sin(A),-FMath::Cos(A)});
			const FVector Axis = Hub.TransformPosition({155,0,0});
			const FVector Probe = Axis + Out*(Deck-210);
			FHitResult Hit;
			if (!GravSub->SampleGravity(Probe, Sample) || Sample.SourceZone.Get() != Ring
				|| !Sample.GravityDir.Equals(Out,.001) || !FMath::IsNearlyEqual(Sample.GravityScale,.86f)
				|| !World->LineTraceSingleByChannel(Hit, Probe, Axis+Out*(Deck+30), ECC_Visibility)
				|| Hit.GetActor() != StageActor || FMath::Abs(Hit.Distance-210.f) > 11.f)
			{
				Fail(FString::Printf(TEXT("Centrifuge deck gap or obstruction at %d dist %.1f"), I, Hit.Distance));
				return;
			}
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Ring 96 probes PASS; planets=%d windows=%d"), Planets, Windows);
		Hero->SetActorLocation(Caldera->GetActorLocation() + FVector::UpVector *
			(Caldera->GetSurfaceRadiusAt(FVector::UpVector)+242), false, nullptr, ETeleportType::TeleportPhysics);
		Move->StopMovementImmediately();
		SmokePhase = 9;
		SmokePhaseTime = 0.f;
		break;
	}
	case 9:
	{
		if (SmokePhaseTime < 1.25f) break;
		if (!Move->IsMovingOnGround() || Hero->GetActiveGravityShape() != EOrbitalGravityShape::SphericalPoint
			|| Hero->GetActiveGravityScale() > .55f)
		{
			Fail(FString::Printf(TEXT("Caldera landing failed: mode=%d shape=%d pos=%s v=%s altitude=%.2f g=%.2f"),
				int32(Move->MovementMode), int32(Hero->GetActiveGravityShape()), *Hero->GetActorLocation().ToCompactString(),
				*Move->Velocity.ToCompactString(), Hero->GetActiveSurfaceAltitude(), Hero->GetActiveGravityScale()));
			return;
		}
		for (const AOrbitalGravityZone* Field : StageActor->GetZones())
		{
			if (Field->GetShape() != EOrbitalGravityShape::CentrifugalRing) continue;
			Hero->SetActorLocation(Field->GetActorTransform().TransformPosition({155,0,240-Field->GetRingOuterRadius()}),
				false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
		}
		SmokePhase = 10;
		SmokePhaseTime = 0.f;
		break;
	}
	case 10:
	{
		if (SmokePhaseTime < 1.f) break;
		if (!Move->IsMovingOnGround() || Hero->GetActiveGravityShape() != EOrbitalGravityShape::CentrifugalRing
			|| (Hero->GetBodyQuat().GetUpVector() | Hero->GetActiveGravityDir()) > -.98)
		{
			Fail(FString::Printf(TEXT("Centrifuge landing failed: mode=%d pos=%s v=%s g=%s"),
				int32(Move->MovementMode), *Hero->GetActorLocation().ToCompactString(), *Move->Velocity.ToCompactString(),
				*Hero->GetActiveGravityDir().ToCompactString()));
			return;
		}

		// Verify orbital patrol drones, player HealthComponent, and Zero-G relic drop + selection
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

		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Smoke PASS (Zones=%d Shattered=%d Drones=%d Power=%d)"),
			StageActor ? StageActor->GetZones().Num() : 0,
			StageActor ? StageActor->GetShatteredCount() : 0,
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
