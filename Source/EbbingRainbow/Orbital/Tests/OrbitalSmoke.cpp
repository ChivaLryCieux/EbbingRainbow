#include "Campaign/Tests/ERSmokeDriverSubsystem.h"

#if !UE_BUILD_SHIPPING
#include "Campaign/ERHealthComponent.h"
#include "Campaign/ERRunSubsystem.h"
#include "Camera/CameraComponent.h"
#include "Core/ERLog.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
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
#include "Orbital/OrbitalHabitat.h"
#include "Orbital/OrbitalMovementComponent.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "Orbital/OrbitalSkiff.h"
#include "Orbital/OrbitalSolarSystem.h"
#include "Sanctum/SanctumEnemy.h"
#include "Sanctum/SanctumRelicDrop.h"
#include "Sanctum/SanctumRifle.h"

namespace
{
	FVector GSmokeInitBodyPos[4] = {};
	FVector GSmokeInitHeroRelOasis = FVector::ZeroVector;
	FVector GSmokeInitCamRelOasis = FVector::ZeroVector;
	FVector GSmokeInitHeroRelCaldera = FVector::ZeroVector;
	FTransform GSkiffStart;
	float GSkiffFuel = 0.f;

	bool CheckOasis(UWorld* World, const UOrbitalGravitySubsystem* Gravity, const AOrbitalGravityZone& Field)
	{
		TActorIterator<AOrbitalHabitat> It(World);
		if (!It) return false;
		const AOrbitalHabitat* Habitat = *It;
		const FTransform Frame = Habitat->GetActorTransform();
		const auto Local = [&](FVector P) { return Frame.TransformPosition(P); };
		FOrbitalGravitySample Sample;
		const FVector Mouth = Local({-109000, 0, 0});
		const FVector Inside = Local({-76500, 0, 0});
		if (Gravity->SampleGravity(Inside, Sample) || World->SweepTestByChannel(Mouth, Inside,
			FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(200.f)))
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis entrance blocked or under gravity"));
			return false;
		}
		FCollisionQueryParams Query;
		Query.bReturnFaceIndex = true;
		for (int32 I = 0; I < 6; ++I)
		{
			const double A = I * UE_PI / 3 + .047;
			const FVector Out(0, -FMath::Sin(A), -FMath::Cos(A));
			const FVector Center(12345, 0, 0);
			const FVector Probe = Local(Center + Out * 42500.);
			FHitResult Hit;
			if (!Gravity->SampleGravity(Probe, Sample) || Sample.SourceZone.Get() != &Field ||
				!Sample.GravityDir.Equals(Frame.TransformVectorNoScale(Out), .001) ||
				!World->LineTraceSingleByChannel(Hit, Probe, Local(Center + Out * 45500.), ECC_Visibility, Query) ||
				Hit.GetActor() != Habitat || Hit.Distance < 1350 || Hit.Distance > 2505)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis sector %d hit=%s distance=%.1f"), I, *GetNameSafe(Hit.GetActor()), Hit.Distance);
				return false;
			}
			int32 Section;
			const auto* Mat = Hit.GetComponent()->GetMaterialFromCollisionFaceIndex(Hit.FaceIndex, Section);
			if (!Mat || (I % 2 ? Mat->GetBlendMode() != BLEND_Translucent : Mat->GetFName() != TEXT("M_OasisMeadow")))
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis sector %d material %s"), I, *GetNameSafe(Mat));
				return false;
			}
		}
		int32 Trees = 0, Grass = 0;
		TInlineComponentArray<UInstancedStaticMeshComponent*> Groups(Habitat);
		for (const auto* Group : Groups)
		{
			const int32 Count = Group->GetInstanceCount();
			const FString Name = GetNameSafe(Group->GetStaticMesh());
			if (Name.StartsWith(TEXT("SM_Fir_Tree"))) Trees += Count;
			else if (Name.Contains(TEXT("Grass"))) Grass += Count;
			else continue;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				FTransform Plant;
				if (!Group->GetInstanceTransform(Index, Plant, true)) return false;
				const FVector P = Frame.InverseTransformPosition(Plant.GetLocation());
				const FVector Radial(0, P.Y, P.Z);
				const FVector Up = Frame.InverseTransformVectorNoScale(Plant.GetUnitAxis(EAxis::Z));
				const double Angle = FMath::Atan2(-P.Y, -P.Z);
				if (FMath::Cos(3 * Angle) <= 0 || Radial.Size() < 43900 || Radial.Size() > 45030
					|| (Radial.GetSafeNormal() | Up) > -.999)
				{
					UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis %s misplaced %s up=%s"), *Name, *P.ToCompactString(), *Up.ToCompactString());
					return false;
				}
			}
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis sectors=6 trees=%d grass=%d"), Trees, Grass);
		return Trees > 5000 && Grass > 50000;
	}

	bool CheckMeridianDeck(UWorld* World, const UOrbitalGravitySubsystem* Gravity,
		const AOrbitalGravityZone& Field, int32 Count, double HalfWidth)
	{
		const FTransform Hub = Field.GetActorTransform();
		const double Deck = Field.GetRingOuterRadius();
		const double Roof = Field.GetRingInnerRadius();
		const FVector Axis = Hub.GetUnitAxis(EAxis::X);
		FCollisionQueryParams Params;
		Params.bReturnFaceIndex = true;
		const FCollisionShape Capsule = FCollisionShape::MakeCapsule(48, 100);
		FVector Last = Hub.TransformPosition({0., 0., Deck - 125.});
		for (int32 I = 1; I <= Count * 8; ++I)
		{
			const double A = UE_TWO_PI * I / (Count * 8);
			const FVector Out = Hub.TransformVectorNoScale({0, FMath::Sin(A), FMath::Cos(A)});
			const FVector Here = Hub.GetLocation() + Out * (Deck - 125);
			const FQuat Rotation = FQuat::FindBetweenNormals(FVector::UpVector, -Out);
			FHitResult Support;
			if (World->SweepTestByChannel(Last, Here, Rotation, ECC_Pawn, Capsule)
				|| !World->SweepSingleByChannel(Support, Here, Here + Out * 50, Rotation, ECC_Pawn, Capsule)
				|| (Support.ImpactNormal | Out) > -.98 || FMath::Abs(Support.Distance - 25) > 3)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Meridian seam %d/%d support=%.2f"), I, Count * 8, Support.Distance);
				return false;
			}
			Last = Here;
		}
		for (int32 I = 0; I < Count; ++I)
		{
			const double A = UE_TWO_PI * (I + .53) / Count;
			const FVector Out = Hub.TransformVectorNoScale({0, FMath::Sin(A), FMath::Cos(A)});
			const FVector Probe = Hub.GetLocation() + Out * (Deck - 220) + Axis * 33.;
			FOrbitalGravitySample Sample;
			FHitResult Hit;
			if (!Gravity->SampleGravity(Probe, Sample) || Sample.SourceZone.Get() != &Field
				|| !Sample.GravityDir.Equals(Out, .001) || Gravity->SampleGravity(Probe + Axis * (HalfWidth + 500), Sample))
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Meridian gravity mismatch %d/%d"), I, Count);
				return false;
			}
			if (!World->LineTraceSingleByChannel(Hit, Probe, Probe + Out * 350, ECC_Visibility)
				|| !Hit.GetActor() || !Hit.GetActor()->ActorHasTag(TEXT("Orbital_Meridian"))
				|| FMath::Abs(Hit.Distance - 220) > 4)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Meridian floor %d/%d hit=%s d=%.1f"), I, Count, *GetNameSafe(Hit.GetActor()), Hit.Distance);
				return false;
			}
			if (I % 8 == 4 && World->SweepTestByChannel(Probe - Axis * (HalfWidth + 850), Probe + Axis * (HalfWidth + 850),
				FQuat::FindBetweenNormals(FVector::UpVector, -Out), ECC_Pawn, Capsule))
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Meridian hatch %d/%d blocked"), I, Count);
				return false;
			}
			const FVector End = I % 2 == 0 ? Probe - Out * (Deck - Roof + 100) :
				Probe + Axis * ((I % 4 == 1 ? -1. : 1.) * (HalfWidth + 500));
			if (!World->LineTraceSingleByChannel(Hit, Probe, End, ECC_Visibility, Params) || !Hit.GetComponent())
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Meridian glazing missing %d/%d"), I, Count);
				return false;
			}
			int32 Section = INDEX_NONE;
			const auto* Pane = Hit.GetComponent()->GetMaterialFromCollisionFaceIndex(Hit.FaceIndex, Section);
			if (!Pane || Pane->GetBlendMode() != BLEND_Translucent)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Meridian window %d/%d face=%d"), I, Count, Hit.FaceIndex);
				return false;
			}
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Meridian PASS deck=%.0f windows=%d entrances=%d seams=%d"), Deck, Count, Count / 4, Count * 8);
		return true;
	}
}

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
	AOrbitalSkiff* Ship = GM->GetSkiff();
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

	if (SmokeFrames > 3200)
	{
		Fail(TEXT("Timeout"));
		return;
	}

	switch (SmokePhase)
	{
	case 0: // Verify Sun + 4 concentric ordered orbits + spawn inside Orbit 2 Oasis
	{
		if (SmokePhaseTime < 0.35f || (!Move->IsMovingOnGround() && SmokePhaseTime < 0.95f))
		{
			break;
		}
		const auto* Gravity = UOrbitalGravitySubsystem::Get(World);
		if (!Gravity || !StageActor || !StageActor->GetSunActor())
		{
			Fail(TEXT("Missing stage, sun actor, or gravity subsystem"));
			return;
		}
		const TArray<FOrbitalBodyRuntime>& Bodies = StageActor->GetBodies();
		if (Bodies.Num() != 4 || StageActor->GetTotalTargetCount() != 9)
		{
			Fail(FString::Printf(TEXT("Expected 4 orbital bodies and 9 cores, got bodies=%d cores=%d"),
				Bodies.Num(), StageActor->GetTotalTargetCount()));
			return;
		}
		if (Bodies[0].BodyKind != EOrbitalBodyKind::Planet ||
			Bodies[1].BodyKind != EOrbitalBodyKind::BarrelStation ||
			Bodies[2].BodyKind != EOrbitalBodyKind::Planet ||
			Bodies[3].BodyKind != EOrbitalBodyKind::WheelStation)
		{
			Fail(TEXT("Orbit order mismatch: expected Planet -> Oasis -> Planet -> Meridian"));
			return;
		}
		for (int32 I = 0; I < 3; ++I)
		{
			if (Bodies[I].Orbit.SemiMajorAxis >= Bodies[I + 1].Orbit.SemiMajorAxis ||
				Bodies[I].Orbit.OrbitalPeriodSeconds >= Bodies[I + 1].Orbit.OrbitalPeriodSeconds)
			{
				Fail(TEXT("Orbital radii or periods are not strictly increasing outward"));
				return;
			}
		}

		for (int32 I = 0; I < 4; ++I)
		{
			GSmokeInitBodyPos[I] = Bodies[I].CurrTransform.GetLocation();
		}
		GSmokeInitHeroRelOasis = Bodies[1].CurrTransform.InverseTransformPosition(Hero->GetActorLocation());
		if (const UCameraComponent* Cam = Hero->GetFirstPersonCameraComponent())
		{
			GSmokeInitCamRelOasis = Bodies[1].CurrTransform.InverseTransformPosition(Cam->GetComponentLocation());
		}
		for (TActorIterator<AOrbitalHabitat> HabIt(World); HabIt; ++HabIt)
		{
			TInlineComponentArray<UPrimitiveComponent*> Prims(*HabIt);
			for (UPrimitiveComponent* Prim : Prims)
			{
				if (Prim) Prim->GetSceneData().bRenderTransformTeleported = false;
			}
		}
		{
			TInlineComponentArray<UPrimitiveComponent*> HeroPrims(Hero);
			for (UPrimitiveComponent* Prim : HeroPrims)
			{
				if (Prim) Prim->GetSceneData().bRenderTransformTeleported = false;
			}
		}

		FOrbitalGravitySample Spawn;
		const bool bOnRing = Gravity->SampleGravity(Hero->GetActorLocation(), Spawn);
		if (!bOnRing || Hero->IsInZeroG() || Move->IsInZeroG() || Hero->GetReferenceBodyIndex() != 1 ||
			Spawn.Shape != EOrbitalGravityShape::CentrifugalRing || !Move->IsMovingOnGround())
		{
			Fail(FString::Printf(TEXT("Expected spawn grounded inside Oasis ring: ZeroG=%d RefBody=%d OnGround=%d"),
				Hero->IsInZeroG() ? 1 : 0, Hero->GetReferenceBodyIndex(), Move->IsMovingOnGround() ? 1 : 0));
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
	case 1: // Wait ~0.95s so all 4 orbits travel around the Sun, verify Hero carried cleanly on Oasis, then exit to Deep Space
	{
		if (SmokePhaseTime < 0.95f)
		{
			break;
		}
		Hero->DoStopFiring();
		if (Hero->GetSanctumRifle()->GetBulletCount() >= SmokeInitialAmmo)
		{
			Fail(TEXT("Rifle ammo did not decrement"));
			return;
		}

		const TArray<FOrbitalBodyRuntime>& Bodies = StageActor->GetBodies();
		for (int32 I = 0; I < 4; ++I)
		{
			const double Travel = FVector::Dist(Bodies[I].CurrTransform.GetLocation(), GSmokeInitBodyPos[I]);
			if (Travel < 2000.0)
			{
				Fail(FString::Printf(TEXT("Orbit %d did not revolve around Sun (travel=%.1f cm)"), I + 1, Travel));
				return;
			}
		}
		const FVector RelOasisNow = Bodies[1].CurrTransform.InverseTransformPosition(Hero->GetActorLocation());
		if (FVector::Dist(RelOasisNow, GSmokeInitHeroRelOasis) > 120.f)
		{
			Fail(FString::Printf(TEXT("Player drifted relative to orbiting Oasis: delta=%.1f cm"),
				FVector::Dist(RelOasisNow, GSmokeInitHeroRelOasis)));
			return;
		}
		if (const UCameraComponent* Cam = Hero->GetFirstPersonCameraComponent())
		{
			const FVector RelCamNow = Bodies[1].CurrTransform.InverseTransformPosition(Cam->GetComponentLocation());
			const double CamDrift = FVector::Dist(RelCamNow, GSmokeInitCamRelOasis);
			if (CamDrift > 2.0)
			{
				Fail(FString::Printf(TEXT("Camera drifted relative to orbiting Oasis: delta=%.2f cm"), CamDrift));
				return;
			}
		}
		for (TActorIterator<AOrbitalHabitat> HabIt(World); HabIt; ++HabIt)
		{
			TInlineComponentArray<UPrimitiveComponent*> Prims(*HabIt);
			for (UPrimitiveComponent* Prim : Prims)
			{
				if (Prim && Prim->GetSceneData().bRenderTransformTeleported)
				{
					Fail(FString::Printf(TEXT("Oasis primitive %s set bRenderTransformTeleported during continuous orbit"), *Prim->GetName()));
					return;
				}
			}
		}
		{
			TInlineComponentArray<UPrimitiveComponent*> HeroPrims(Hero);
			for (UPrimitiveComponent* Prim : HeroPrims)
			{
				if (Prim && Prim->GetSceneData().bRenderTransformTeleported)
				{
					Fail(FString::Printf(TEXT("Hero primitive %s set bRenderTransformTeleported during co-orbit"), *Prim->GetName()));
					return;
				}
			}
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] 4-Orbit motion + Oasis reference carry PASS (Oasis moved %.0f cm, rel drift %.1f cm)"),
			FVector::Dist(Bodies[1].CurrTransform.GetLocation(), GSmokeInitBodyPos[1]),
			FVector::Dist(RelOasisNow, GSmokeInitHeroRelOasis));

		if (!Ship || !Ship->HasHull() || Ship->GetAttachParentActor() != Bodies[1].Pivot.Get() || Ship->CanBoard(*Hero))
		{
			Fail(TEXT("Skiff missing, unmoored or reachable from outside the cockpit"));
			return;
		}
		GSkiffStart = Ship->GetActorTransform().GetRelativeTransform(Bodies[1].CurrTransform);
		SmokePhase = 20;
		SmokePhaseTime = 0.f;
		break;
	}
	case 20: // Walk from spawn up the aft stair. Do not teleport into the seat.
	{
		if (Ship->CanBoard(*Hero))
		{
			Key(EKeys::F,true);
			SmokePhase = 21;
			SmokePhaseTime = 0.f;
			break;
		}
		if (SmokePhaseTime > 7.f)
		{
			Fail(FString::Printf(TEXT("Boarding stair blocked at %s"),
				*Ship->GetActorTransform().InverseTransformPosition(Hero->GetActorLocation()).ToString()));
			return;
		}
		Hero->AddMovementInput((Ship->GetActorLocation()-Hero->GetActorLocation()).GetSafeNormal());
		break;
	}
	case 21:
	{
		if (SmokePhaseTime < .10f) break;
		Key(EKeys::F,false);
		if (!Hero->IsPiloting() || !Move->IsInZeroG() || Ship->GetAttachParentActor() != Hero ||
			!Hero->GetSanctumRifle()->IsHidden() || Ship->IsHidden())
		{
			Fail(TEXT("F did not transfer control to skiff"));
			return;
		}
		GSkiffFuel = Hero->GetJetpackFuel();
		SmokeInitialAmmo = Hero->GetSanctumRifle()->GetBulletCount();
		Hero->DoStartFiring();
		FVector Down = -Ship->GetActorUpVector()*600.;
		FVector Descent = Down;
		Ship->LimitTravel(Down, Descent);
		if (Down.Size() > 35 || Descent.Size() > 100)
		{
			Fail(TEXT("Skiff swept through ground on pad"));
			return;
		}
		Key(EKeys::SpaceBar,true);
		SmokePhase = 22;
		SmokePhaseTime = 0.f;
		break;
	}
	case 22:
	{
		if (SmokePhaseTime < .74f) break;
		Key(EKeys::SpaceBar,false);
		const FVector Pos = StageActor->GetBody(1)->CurrTransform.InverseTransformPosition(Ship->GetActorLocation());
		if (Pos.Z - GSkiffStart.GetLocation().Z < 400 || Hero->GetSanctumRifle()->GetBulletCount() != SmokeInitialAmmo)
		{
			Fail(FString::Printf(TEXT("Skiff lift / weapon safety failed: climb=%.1f speed=%.1f"),
				Pos.Z-GSkiffStart.GetLocation().Z, Move->Velocity.Size()));
			return;
		}
		Hero->ApplyLookDelta(18.f, 10.f, 0.f);
		Key(EKeys::W,true);
		Key(EKeys::LeftShift,true);
		Key(EKeys::E,true);
		SmokePhase = 23;
		SmokePhaseTime = 0.f;
		break;
	}
	case 23:
	{
		if (SmokePhaseTime < .54f) break;
		const auto* Eye = Hero->GetFirstPersonCameraComponent();
		const FQuat LocalQ = StageActor->GetBody(1)->CurrTransform.GetRotation().Inverse() * Ship->GetActorQuat();
		if (!Eye || !Eye->GetComponentQuat().Equals(Ship->GetActorQuat(),.0001) ||
			!Ship->GetActorTransform().InverseTransformPosition(Eye->GetComponentLocation()).Equals(Eye->GetRelativeLocation(),.1) ||
			FMath::Abs(LocalQ.Rotator().Roll) < 12 || !Hero->IsBoostActive() ||
			(Move->Velocity | Ship->GetActorForwardVector()) < 2100 || Hero->GetJetpackFuel() != GSkiffFuel)
		{
			Fail(FString::Printf(TEXT("Skiff boost, camera or roll: speed=%.1f roll=%.1f"),Move->Velocity.Size(),LocalQ.Rotator().Roll));
			return;
		}
		Key(EKeys::W,false);
		Key(EKeys::LeftShift,false);
		Key(EKeys::E,false);
		Key(EKeys::X,true);
		SmokePhase = 24;
		SmokePhaseTime = 0.f;
		break;
	}
	case 24:
	{
		if (SmokePhaseTime < .49f) break;
		Key(EKeys::X,false);
		if (Move->Velocity.Size() > 30.)
		{
			Fail(TEXT("Skiff braking failed"));
			return;
		}
		Key(EKeys::F,true);
		SmokePhase = 25;
		SmokePhaseTime = 0.f;
		break;
	}
	case 25:
	{
		if (SmokePhaseTime < .12f) break;
		Key(EKeys::F,false);
		if (Hero->IsPiloting() || Hero->GetSanctumRifle()->IsHidden() || Hero->IsHidden() ||
			Ship->GetAttachParentActor() != StageActor->GetBodyHostActor(1) || Hero->IsInZeroG())
		{
			Fail(TEXT("Skiff exit did not restore pilot and mooring"));
			return;
		}
		Key(EKeys::B,true);
		SmokePhase = 26;
		SmokePhaseTime = 0.f;
		break;
	}
	case 26:
	{
		if (SmokePhaseTime < .15f) break;
		Key(EKeys::B,false);
		const FTransform Docked = Ship->GetActorTransform().GetRelativeTransform(StageActor->GetBody(1)->CurrTransform);
		if (!Docked.Equals(GSkiffStart,.01) || FVector::Dist(Hero->GetActorLocation(),Ship->GetActorLocation()) > 1700.)
		{
			Fail(TEXT("B recall missed moving dock"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Skiff walk-on + F + ground sweep + lift + fixed cockpit + boost/roll + brake + exit + B recall PASS"));
		// Teleport to clear Deep Space outside all orbits
		Hero->SetActorLocation(FVector(0.f, -230000.f, 55000.f), false, nullptr, ETeleportType::TeleportPhysics);
		Move->StopMovementImmediately();
		Hero->RefreshOrbitalFrameAfterTeleport();
		SmokePhase = 2;
		SmokePhaseTime = 0.f;
		break;
	}
	case 2: // Deep space 0G, 6DOF pitch/roll, boost, lock onto Glacier, then Match Velocity
	{
		if (!Hero->IsInZeroG() || Hero->GetReferenceBodyIndex() != INDEX_NONE)
		{
			if (SmokePhaseTime > 0.25f)
			{
				Fail(TEXT("Did not transition to Deep Space Zero-G"));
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
			if (Move->Velocity.Size() < 1200.f)
			{
				Fail(FString::Printf(TEXT("Deep-space boost velocity too low: %.1f"), Move->Velocity.Size()));
				return;
			}
			// Lock onto Orbit 3 Glacier & engage Match Velocity brake
			Hero->SetLockedTargetIndex(2);
			Hero->SetSmokeControlOverride(true, FVector::ZeroVector, false, true, 0.f);
			SmokePhase = 3;
			SmokePhaseTime = 0.f;
		}
		break;
	}
	case 3: // Verify Match Velocity converges to Glacier's orbital velocity, then land on Orbit 1 Caldera
	{
		const FVector TargetVel = StageActor->GetBodyVelocityAt(2, Hero->GetActorLocation(), false);
		if (FVector::Dist(Move->Velocity, TargetVel) < 120.f)
		{
			bSmokeSawBrake = true;
		}
		if (SmokePhaseTime >= 2.25f)
		{
			Hero->SetSmokeControlOverride(false, FVector::ZeroVector, false, false, 0.f);
			if (!bSmokeSawBrake)
			{
				Fail(FString::Printf(TEXT("Match-Velocity brake failed, diff=%.1f"), FVector::Dist(Move->Velocity, TargetVel)));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] 6DOF + Target-Lock Match-Velocity PASS"));

			Hero->SetLockedTargetIndex(INDEX_NONE);
			const FOrbitalBodyRuntime* Caldera = StageActor->GetBody(0);
			const AOrbitalGravityZone* CalderaZone = Caldera ? Caldera->PrimaryZone.Get() : nullptr;
			if (!Caldera || !CalderaZone)
			{
				Fail(TEXT("Missing Orbit 1 Caldera"));
				return;
			}
			const FVector LocalDir = -FVector::ForwardVector;
			const FVector LocalLanding = LocalDir * (CalderaZone->GetSurfaceRadiusAt(LocalDir) + 235.f);
			Hero->SetActorLocation(Caldera->CurrTransform.TransformPosition(LocalLanding), false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			Hero->RefreshOrbitalFrameAfterTeleport();
			GSmokeInitHeroRelCaldera = LocalLanding;
			SmokePhase = 4;
			SmokePhaseTime = 0.f;
		}
		break;
	}
	case 4: // Verify Caldera landing, orbital carry, and shoot Caldera Core #0
	{
		if (SmokePhaseTime < 1.15f)
		{
			break;
		}
		const FOrbitalBodyRuntime* Caldera = StageActor->GetBody(0);
		if (!Move->IsMovingOnGround() || Hero->GetActiveGravityShape() != EOrbitalGravityShape::SphericalPoint
			|| Hero->GetActiveGravityScale() > 0.55f || Hero->GetReferenceBodyIndex() != 0)
		{
			Fail(FString::Printf(TEXT("Caldera landing failed: mode=%d ref=%d scale=%.2f"),
				int32(Move->MovementMode), Hero->GetReferenceBodyIndex(), Hero->GetActiveGravityScale()));
			return;
		}
		const FVector RelCaldera = Caldera->CurrTransform.InverseTransformPosition(Hero->GetActorLocation());
		if (FVector2D::Distance(FVector2D(RelCaldera.Y, RelCaldera.Z), FVector2D(GSmokeInitHeroRelCaldera.Y, GSmokeInitHeroRelCaldera.Z)) > 260.f)
		{
			Fail(TEXT("Player did not orbit with Caldera"));
			return;
		}

		AOrbitalTargetCore* Core0 = StageActor->GetTargets()[0];
		const FVector CoreLocal = Caldera->CurrTransform.InverseTransformPosition(Core0->GetActorLocation());
		const FVector AimPos = Caldera->CurrTransform.TransformPosition(CoreLocal + FVector(0.f, 0.f, 240.f));
		Hero->SetActorLocation(AimPos, false, nullptr, ETeleportType::TeleportPhysics);
		Move->StopMovementImmediately();
		Hero->RefreshOrbitalFrameAfterTeleport();
		Hero->SetSmokeViewDirection((Core0->GetActorLocation() - Hero->GetFirstPersonCameraComponent()->GetComponentLocation()).GetSafeNormal());
		Hero->DoStartFiring();
		SmokePhase = 5;
		SmokePhaseTime = 0.f;
		break;
	}
	case 5: // Wait for Core 0 shatter while orbiting Caldera, then teleport to Glacier North Pole
	{
		AOrbitalTargetCore* Core0 = StageActor->GetTargets()[0];
		if (Core0 && !Core0->IsShattered())
		{
			Hero->SetSmokeViewDirection((Core0->GetActorLocation() - Hero->GetFirstPersonCameraComponent()->GetComponentLocation()).GetSafeNormal());
		}
		if (StageActor->GetShatteredCount() >= 1)
		{
			Hero->DoStopFiring();
			const FOrbitalBodyRuntime* Glacier = StageActor->GetBody(2);
			const AOrbitalGravityZone* GlacierZone = Glacier ? Glacier->PrimaryZone.Get() : nullptr;
			if (!Glacier || !GlacierZone)
			{
				Fail(TEXT("Missing Orbit 3 Glacier"));
				return;
			}
			const FVector LocalNorth = FVector::UpVector * (GlacierZone->GetSurfaceRadiusAt(FVector::UpVector) + 230.f);
			Hero->SetActorLocation(Glacier->CurrTransform.TransformPosition(LocalNorth), false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			Hero->RefreshOrbitalFrameAfterTeleport();
			SmokePhase = 6;
			SmokePhaseTime = 0.f;
			return;
		}
		if (SmokePhaseTime > 1.8f)
		{
			Hero->DoStopFiring();
			Fail(TEXT("Target core 0 did not shatter when shot on orbiting Caldera"));
		}
		break;
	}
	case 6: // Verify Glacier North Pole landing & altitude falloff, then teleport to South Pole
	{
		if (SmokePhaseTime < 0.95f)
		{
			break;
		}
		const FOrbitalBodyRuntime* Glacier = StageActor->GetBody(2);
		const AOrbitalGravityZone* GlacierZone = Glacier ? Glacier->PrimaryZone.Get() : nullptr;
		const FVector ExpectedNorthG = -Glacier->CurrTransform.GetUnitAxis(EAxis::Z);
		if (Hero->IsInZeroG() || Hero->GetReferenceBodyIndex() != 2 ||
			Hero->GetActiveGravityShape() != EOrbitalGravityShape::SphericalPoint ||
			!Hero->GetActiveGravityDir().Equals(ExpectedNorthG, 0.12f) ||
			!Move->IsMovingOnGround())
		{
			Fail(FString::Printf(TEXT("Glacier North Pole check failed: zeroG=%d ref=%d ground=%d dir=%s"),
				Hero->IsInZeroG() ? 1 : 0, Hero->GetReferenceBodyIndex(), Move->IsMovingOnGround() ? 1 : 0,
				*Hero->GetActiveGravityDir().ToCompactString()));
			return;
		}
		if (const UOrbitalGravitySubsystem* GravSub = UOrbitalGravitySubsystem::Get(World))
		{
			FOrbitalGravitySample HighSample;
			const float HighAlt = GlacierZone->GetSurfaceRadius() + (GlacierZone->GetOuterRadius() - GlacierZone->GetSurfaceRadius()) * 0.72f;
			const FVector HighPt = Glacier->CurrTransform.TransformPosition(FVector::UpVector * HighAlt);
			if (!GravSub->SampleGravity(HighPt, HighSample) || HighSample.GravityScale >= 1.10f)
			{
				Fail(FString::Printf(TEXT("Glacier altitude falloff failed: scale=%.2f"), HighSample.GravityScale));
				return;
			}
		}

		const FVector LocalSouth = -FVector::UpVector * (GlacierZone->GetSurfaceRadiusAt(-FVector::UpVector) + 230.f);
		Hero->SetActorLocation(Glacier->CurrTransform.TransformPosition(LocalSouth), false, nullptr, ETeleportType::TeleportPhysics);
		Move->StopMovementImmediately();
		Hero->RefreshOrbitalFrameAfterTeleport();
		SmokePhase = 7;
		SmokePhaseTime = 0.f;
		break;
	}
	case 7: // Verify Glacier South Pole + full Oasis / Meridian / Planet surface topology checks
	{
		if (SmokePhaseTime < 1.0f || (!Move->IsMovingOnGround() && SmokePhaseTime < 1.4f))
		{
			break;
		}
		const FOrbitalBodyRuntime* Glacier = StageActor->GetBody(2);
		const FVector ExpectedSouthG = Glacier->CurrTransform.GetUnitAxis(EAxis::Z);
		if (Hero->IsInZeroG() || !Hero->GetActiveGravityDir().Equals(ExpectedSouthG, 0.12f) || !Move->IsMovingOnGround())
		{
			Fail(TEXT("Glacier South Pole landing or gravity alignment failed"));
			return;
		}

		const UOrbitalGravitySubsystem* GravSub = UOrbitalGravitySubsystem::Get(World);
		if (!GravSub)
		{
			Fail(TEXT("Missing UOrbitalGravitySubsystem"));
			return;
		}

		const FOrbitalBodyRuntime* OasisBody = StageActor->GetBody(1);
		const FOrbitalBodyRuntime* MeridianBody = StageActor->GetBody(3);
		if (!OasisBody || !OasisBody->PrimaryZone.IsValid() || !MeridianBody || MeridianBody->Zones.Num() != 2)
		{
			Fail(TEXT("Missing Oasis or Meridian gravity zones"));
			return;
		}
		if (!CheckOasis(World, GravSub, *OasisBody->PrimaryZone.Get()))
		{
			Fail(TEXT("Oasis entrance, PCG or surface validation failed"));
			return;
		}
		for (const auto& WeakZone : MeridianBody->Zones)
		{
			const AOrbitalGravityZone* Field = WeakZone.Get();
			if (!Field)
			{
				Fail(TEXT("Null Meridian zone"));
				return;
			}
			const bool bOuter = Field->GetRingOuterRadius() > 50000.;
			if (!CheckMeridianDeck(World, GravSub, *Field, bOuter ? 120 : 72, bOuter ? 2000. : 1200.))
			{
				Fail(TEXT("Meridian deck, window cadence, hatch clearance or gravity failed"));
				return;
			}
		}

		// Verify both planet Cube-Sphere meshes in their current orbiting transforms
		int32 ValidPlanets = 0;
		for (int32 BIdx : {0, 2})
		{
			const FOrbitalBodyRuntime* Body = StageActor->GetBody(BIdx);
			if (!Body || !Body->Pivot || !Body->PrimaryZone.IsValid()) continue;
			TInlineComponentArray<UProceduralMeshComponent*> Meshes(Body->Pivot);
			for (UProceduralMeshComponent* Mesh : Meshes)
			{
				if (!Mesh || !Mesh->IsCollisionEnabled()) continue;
				const auto* Section = Mesh->GetProcMeshSection(0);
				if (!Section || !Mesh->GetMaterial(0) || Mesh->GetMaterial(0)->GetMaterial()->GetFName() != TEXT("M_OrbitalStrata")
					|| Section->ProcIndexBuffer.Num() != (Section->ProcVertexBuffer.Num() - 2) * 6)
				{
					Fail(TEXT("Planet mesh topology or material invalid"));
					return;
				}
				double MaxR = 0.;
				for (const auto& V : Section->ProcVertexBuffer)
				{
					MaxR = FMath::Max(MaxR, double(V.Position.Size()));
				}
				const FTransform PivotT = Body->Pivot->GetActorTransform();
				for (const FVector& LocalAxis : {FVector::UpVector, -FVector::UpVector, FVector::ForwardVector,
					-FVector::ForwardVector, FVector::RightVector, -FVector::RightVector})
				{
					const FVector Start = PivotT.TransformPosition(LocalAxis * (MaxR + 300.));
					const FVector End = PivotT.GetLocation();
					FHitResult Ground;
					if (!Mesh->LineTraceComponent(Ground, Start, End, FCollisionQueryParams::DefaultQueryParam) ||
						FMath::Abs(FVector::Dist(End, Ground.ImpactPoint) - Body->PrimaryZone->GetSurfaceRadiusAt(LocalAxis)) > 2.)
					{
						Fail(TEXT("Orbiting planet collider differs from height field"));
						return;
					}
				}
				++ValidPlanets;
			}
		}
		if (ValidPlanets != 2)
		{
			Fail(FString::Printf(TEXT("Expected 2 validated planet colliders, got %d"), ValidPlanets));
			return;
		}

		// Land on Meridian outer ring
		const AOrbitalGravityZone* OuterMeridian = MeridianBody->Zones[0].Get();
		Hero->SetActorLocation(OuterMeridian->GetActorTransform().TransformPosition({0, OuterMeridian->GetRingOuterRadius() - 230, 0}),
			false, nullptr, ETeleportType::TeleportPhysics);
		Move->StopMovementImmediately();
		Hero->RefreshOrbitalFrameAfterTeleport();
		SmokePhase = 8;
		SmokePhaseTime = 0.f;
		break;
	}
	case 8:
	case 9:
	case 10:
	case 11:
	{
		if (SmokePhaseTime < 1.0f) break;
		if (!Move->IsMovingOnGround() || Hero->GetActiveGravityShape() != EOrbitalGravityShape::CentrifugalRing
			|| (Hero->GetBodyQuat().GetUpVector() | Hero->GetActiveGravityDir()) > -.98)
		{
			Fail(FString::Printf(TEXT("Ring landing failed at phase %d: mode=%d pos=%s"),
				SmokePhase, int32(Move->MovementMode), *Hero->GetActorLocation().ToCompactString()));
			return;
		}

		const FOrbitalBodyRuntime* MeridianBody = StageActor->GetBody(3);
		const FOrbitalBodyRuntime* OasisBody = StageActor->GetBody(1);
		if (SmokePhase == 8)
		{
			const AOrbitalGravityZone* InnerMeridian = MeridianBody->Zones[1].Get();
			Hero->SetActorLocation(InnerMeridian->GetActorTransform().TransformPosition({0, InnerMeridian->GetRingOuterRadius() - 230, 0}),
				false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			Hero->RefreshOrbitalFrameAfterTeleport();
			++SmokePhase;
			SmokePhaseTime = 0.f;
			return;
		}
		if (SmokePhase < 11)
		{
			const AOrbitalGravityZone* OasisZone = OasisBody->PrimaryZone.Get();
			const double A = (SmokePhase == 9 ? 2. : 5.) * UE_PI / 3 + .047;
			const FVector Out = OasisZone->GetActorQuat().RotateVector({0, -FMath::Sin(A), -FMath::Cos(A)});
			const FVector Center = OasisZone->GetActorTransform().TransformPosition({12345, 0, 0});
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(Hit, Center + Out * 42500., Center + Out * 45500., ECC_Visibility))
			{
				Fail(TEXT("Oasis landing surface missing"));
				return;
			}
			Hero->SetActorLocation(Hit.ImpactPoint - Out * 240., false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			Hero->RefreshOrbitalFrameAfterTeleport();
			++SmokePhase;
			SmokePhaseTime = 0.f;
			return;
		}

		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Meridian + Oasis meadow and glass landings PASS"));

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
