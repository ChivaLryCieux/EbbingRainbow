#include "Campaign/Tests/ERSmokeDriverSubsystem.h"

#if !UE_BUILD_SHIPPING
#include "Campaign/Combat/ERHealthComponent.h"
#include "Campaign/Combat/ERProjectilePoolSubsystem.h"
#include "Sanctum/Encounter/SanctumEncounter.h"
#include "Campaign/Progression/ERRunSubsystem.h"
#include "Camera/CameraComponent.h"
#include "Core/ERLog.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PostProcessVolume.h"
#include "EngineUtils.h"
#include "Components/PointLightComponent.h"
#include "Components/ArrowComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Orbital/Oasis/OrbitalOasisAtmosphere.h"
#include "Components/LocalFogVolumeComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/InstancedSkinnedMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/Material.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"
#include "ProceduralMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Orbital/Player/OrbitalCharacter.h"
#include "Orbital/Caldera/OrbitalCalderaRift.h"
#include "Orbital/Framework/OrbitalDetailGrid.h"
#include "Misc/CommandLine.h"
#include "Orbital/Mode/OrbitalGameMode.h"
#include "Orbital/Framework/OrbitalGravitySubsystem.h"
#include "Orbital/Framework/OrbitalGravityZone.h"
#include "Orbital/Oasis/OrbitalHabitat.h"
#include "Orbital/Oasis/OrbitalOasisHall.h"
#include "Kismet/GameplayStatics.h"
#include "Orbital/Oasis/OrbitalMeadowStreamer.h"
#include "Orbital/Framework/OrbitalMovementComponent.h"
#include "Orbital/Structures/OrbitalPillarLinks.h"
#include "Orbital/Player/OrbitalPlayerController.h"
#include "Orbital/World/OrbitalSceneBuilder.h"
#include "Orbital/Combat/OrbitalSpiderBoss.h"
#include "Orbital/Player/OrbitalSkiff.h"
#include "Orbital/World/OrbitalSolarSystem.h"
#include "Sanctum/Combat/SanctumEnemy.h"
#include "Campaign/Progression/ERRelicDrop.h"
#include "Sanctum/Combat/SanctumRifle.h"
#include "UI/FrontEnd/ERHallHUD.h"

#include "Orbital/Tests/OrbitalSmokeInternal.h"

void UERSmokeDriverSubsystem::TickOrbitalReliquarySmoke(
	UWorld* World,
	AOrbitalGameMode* GM,
	AOrbitalStageActor* StageActor,
	AOrbitalCharacter* Hero,
	UOrbitalMovementComponent* Move,
	APlayerController* PC,
	float DeltaSeconds)
{
	using namespace ER::OrbitalSmoke;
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
	switch (SmokePhase)
	{
	case 30:
	{
		if (!StageActor->GetReliquary().IsReady() || !Move->IsMovingOnGround()) break;
		const auto& Cube = *StageActor->GetBody(4);
		const auto& Interior = StageActor->GetReliquary();
		if (!Hero->GetActiveZone() || !Cube.Zones.Contains(Hero->GetActiveZone()) ||
			FVector::DotProduct(Hero->GetActiveGravityDir(), -Cube.CurrTransform.GetUnitAxis(EAxis::Z)) < .999f)
		{
			Fail(TEXT("Missing artificial gravity on the landing pad"));
			return;
		}
		// 1) Verify persistent editor Actor exists and was consumed cleanly for runtime.
		AOrbitalReliquaryActor* PlacedReliquary = Cast<AOrbitalReliquaryActor>(Cube.PrimaryActor.Get());
		if (!PlacedReliquary || PlacedReliquary->GetPreviewComponentCount() != 0)
		{
			Fail(TEXT("Expected persistent AOrbitalReliquaryActor with zero leftover editor preview components"));
			return;
		}

		// 2) Verify all six exterior cube faces have full inward gravity, edges wrap smoothly,
		//    the plateau holds full strength, gravity decays smoothly to zero before cutoff,
		//    and the open -X equatorial trench mouth stays weightless.
		const FTransform& T = Cube.CurrTransform;
		const struct { FVector Point; FVector ExpectedLocalDown; const TCHAR* Name; } FaceProbes[8] = {
			{ {-41500., 0.,  12000.}, { 1.,  0.,  0.}, TEXT("-X upper") },
			{ {-41500., 0., -12000.}, { 1.,  0.,  0.}, TEXT("-X lower") },
			{ { 41500., 0.,  12000.}, {-1.,  0.,  0.}, TEXT("+X upper") },
			{ {     0.,  41500.,  12000.}, { 0., -1.,  0.}, TEXT("+Y upper") },
			{ {     0., -41500., -12000.}, { 0.,  1.,  0.}, TEXT("-Y lower") },
			{ {     0.,      0.,  41500.}, { 0.,  0., -1.}, TEXT("+Z top") },
			{ {     0.,      0., -41500.}, { 0.,  0.,  1.}, TEXT("-Z bottom") },
			{ { 41500.,      0.,  41500.}, { 0.,  0., -1.}, TEXT("edge +X/+Z") }
		};
		for (const auto& Probe : FaceProbes)
		{
			bool bFaceRot = false;
			FOrbitalGravitySample FaceGrav;
			const int32 RefIdx = StageActor->FindReferenceBody(T.TransformPosition(Probe.Point), INDEX_NONE, bFaceRot, &FaceGrav);
			const FVector ExpectedWorldDown = T.TransformVectorNoScale(Probe.ExpectedLocalDown).GetSafeNormal();
			if (RefIdx != Cube.BodyIndex || !bFaceRot || !FaceGrav.bHasGravity ||
				!FMath::IsNearlyEqual(FaceGrav.GravityScale, FOrbitalReliquary::DefaultGravityScale, 1e-3f) ||
				FVector::DotProduct(FaceGrav.GravityDir, ExpectedWorldDown) < .999f)
			{
				Fail(FString::Printf(TEXT("Cube face gravity failed at %s (g=%.3f)"), Probe.Name, FaceGrav.GravityScale));
				return;
			}
		}
		auto SampleScaleAt = [&](const FVector& LocalPt, bool& bOutHasG)
		{
			bool bRot = false;
			FOrbitalGravitySample S;
			StageActor->FindReferenceBody(T.TransformPosition(LocalPt), INDEX_NONE, bRot, &S);
			bOutHasG = S.bHasGravity;
			return S.GravityScale;
		};
		bool bHasPlateau = false, bHasF1 = false, bHasF2 = false, bHasF3 = false, bHasEdge = false;
		const float GPlateau = SampleScaleAt({0., 0., 52000.}, bHasPlateau);
		const float GF1 = SampleScaleAt({0., 0., 66000.}, bHasF1);
		const float GF2 = SampleScaleAt({0., 0., 76000.}, bHasF2);
		const float GF3 = SampleScaleAt({0., 0., 86000.}, bHasF3);
		const float GEdge = SampleScaleAt({0., 0., 95800.}, bHasEdge);
		if (!bHasPlateau || !FMath::IsNearlyEqual(GPlateau, FOrbitalReliquary::DefaultGravityScale, 1e-3f) ||
			!bHasF1 || !bHasF2 || !bHasF3 || !bHasEdge ||
			!(GPlateau > GF1 && GF1 > GF2 && GF2 > GF3 && GF3 > GEdge && GEdge > 0.f && GEdge < 0.02f))
		{
			Fail(FString::Printf(TEXT("Cube gravity smooth falloff failed (plateau=%.3f f1=%.3f f2=%.3f f3=%.3f edge=%.5f)"),
				GPlateau, GF1, GF2, GF3, GEdge));
			return;
		}
		bool bZeroGRot = false;
		FOrbitalGravitySample ZeroG;
		StageActor->FindReferenceBody(T.TransformPosition({0., 0., 100000.}), INDEX_NONE, bZeroGRot, &ZeroG);
		if (ZeroG.bHasGravity)
		{
			Fail(TEXT("Deep space outside cube still has gravity"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary 6-face gravity PASS (+X/-X/+Y/-Y/+Z/-Z, edge wrap, smooth falloff %.2f->%.2f->%.2f->%.2f->%.4f, space 0G)"),
			GPlateau, GF1, GF2, GF3, GEdge);

		// 3) Verify Reliquary 24 editable orthogonal energy pillars & 46-edge Niagara zipline network.
		{
			if (!Interior.IsUsingPlacedPillars() || Interior.GetPillars().Num() != OrbitalReliquaryLayout::PillarCount)
			{
				Fail(FString::Printf(TEXT("Expected 24 placed AOrbitalReliquaryPillar actors (placed=%d count=%d)"),
					Interior.IsUsingPlacedPillars() ? 1 : 0, Interior.GetPillars().Num()));
				return;
			}
			int32 PerFace[OrbitalReliquaryLayout::NumFaces] = {};
			for (const auto& PillarWeak : Interior.GetPillars())
			{
				const AOrbitalReliquaryPillar* P = PillarWeak.Get();
				if (!P)
				{
					Fail(TEXT("Null Reliquary pillar reference"));
					return;
				}
				const FTransform LocalT = P->GetActorTransform().GetRelativeTransform(T);
				const int32 Face = OrbitalReliquaryLayout::DetectNearestFace(LocalT.GetLocation());
				++PerFace[Face];
				const FVector ExpectedUp = OrbitalReliquaryLayout::GetFaceOutwardNormal(Face);
				if (FVector::DotProduct(LocalT.GetUnitAxis(EAxis::Z), ExpectedUp) < 0.9999)
				{
					Fail(FString::Printf(TEXT("Reliquary pillar %d not orthogonal to face %d normal"), P->GetPillarIndex(), Face));
					return;
				}
				const FVector LocalFwd = LocalT.GetUnitAxis(EAxis::X);
				if (FMath::Max3(FMath::Abs(LocalFwd.X), FMath::Abs(LocalFwd.Y), FMath::Abs(LocalFwd.Z)) < 0.9999)
				{
					Fail(FString::Printf(TEXT("Reliquary pillar %d tangent not orthogonal to cube axes"), P->GetPillarIndex()));
					return;
				}
			}
			for (int32 F = 0; F < OrbitalReliquaryLayout::NumFaces; ++F)
			{
				if (PerFace[F] != OrbitalReliquaryLayout::PillarsPerFace)
				{
					Fail(FString::Printf(TEXT("Reliquary face %d pillar count=%d expected=4"), F, PerFace[F]));
					return;
				}
			}

			UOrbitalPillarLinks* Links = Interior.GetPillarLinks();
			if (!Links || Links->GetMode() != EOrbitalZiplineMode::ReliquaryCube
				|| Links->GetOverheadEdgeCount() != 22 || Links->GetTotalEdgeCount() != 46)
			{
				Fail(FString::Printf(TEXT("Reliquary zipline graph mismatch (valid=%d overhead=%d total=%d)"),
					Links ? 1 : 0,
					Links ? Links->GetOverheadEdgeCount() : -1,
					Links ? Links->GetTotalEdgeCount() : -1));
				return;
			}

			int32 CrossFaceCount = 0;
			int32 TestEdgeIdx = INDEX_NONE;
			FVector TestA = FVector::ZeroVector, TestB = FVector::ZeroVector;
			for (int32 EIdx = 0; EIdx < Links->GetOverheadEdgeCount(); ++EIdx)
			{
				FVector A, B;
				int32 NodeA = INDEX_NONE, NodeB = INDEX_NONE;
				bool bIsStem = false;
				if (!Links->GetEdgeEndpointsLocal(EIdx, A, B, NodeA, NodeB, bIsStem) || bIsStem)
				{
					Fail(FString::Printf(TEXT("Reliquary overhead edge %d invalid"), EIdx));
					return;
				}
				const int32 FA = OrbitalReliquaryLayout::DetectNearestFace(A);
				const int32 FB = OrbitalReliquaryLayout::DetectNearestFace(B);
				if (FA != FB)
				{
					if (FA == 0 || FA == 1 || FB == 0 || FB == 1)
					{
						Fail(FString::Printf(TEXT("Front/Back face (%d<->%d) must not have cross-face zipline links"), FA, FB));
						return;
					}
					const FVector Mid = (A + B) * 0.5;
					if (Mid.GetAbsMax() < 41500.0)
					{
						Fail(FString::Printf(TEXT("Cross-face edge %d (%d<->%d) midpoint %.0f clips cube edge"), EIdx, FA, FB, Mid.GetAbsMax()));
						return;
					}
					++CrossFaceCount;
					if ((FA == 4 && FB == 2) || (FA == 2 && FB == 4))
					{
						TestEdgeIdx = EIdx;
						if (FA == 4) { TestA = A; TestB = B; }
						else { TestA = B; TestB = A; }
					}
				}
			}
			if (CrossFaceCount != 4 || TestEdgeIdx == INDEX_NONE)
			{
				Fail(FString::Printf(TEXT("Expected 4 cross-face edges including +Z<->+Y (got %d)"), CrossFaceCount));
				return;
			}

			if (UNiagaraComponent* FX = Links->GetBeamComponent())
			{
				using FArrays = UNiagaraDataInterfaceArrayFunctionLibrary;
				const TArray<FVector> Centers = FArrays::GetNiagaraArrayPosition(FX, TEXT("User.Centers"));
				const TArray<FVector> Axes = FArrays::GetNiagaraArrayVector(FX, TEXT("User.Axes"));
				if (Centers.Num() != 46 || Axes.Num() != 46)
				{
					Fail(FString::Printf(TEXT("Reliquary NS_Zipline arrays expected 46/46 got %d/%d"), Centers.Num(), Axes.Num()));
					return;
				}
				for (int32 I = 0; I < Axes.Num(); ++I)
				{
					if (Axes[I].SizeSquared() < 100.0)
					{
						Fail(FString::Printf(TEXT("Reliquary NS_Zipline edge %d has degenerate axis"), I));
						return;
					}
				}
			}

			// Board the +Z -> +Y cross-face zipline and verify riding smoothly across the 90-degree cube edge.
			const FVector DirToY = (TestB - TestA).GetSafeNormal();
			const FVector TargetLocal = FMath::Lerp(TestA, TestB, 0.20);
			const FVector HeroLocal = TargetLocal - DirToY * 1400.0 - FVector(0., 0., 250.);
			Hero->SetActorLocation(T.TransformPosition(HeroLocal), false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			Hero->RefreshOrbitalFrameAfterTeleport();
			const FVector WorldTarget = T.TransformPosition(TargetLocal);
			const FVector CamWorld = Hero->GetFirstPersonCameraComponent()
				? Hero->GetFirstPersonCameraComponent()->GetComponentLocation()
				: Hero->GetActorLocation();
			Hero->SetSmokeViewDirection((WorldTarget - CamWorld).GetSafeNormal());

			FOrbitalZiplineHit Hit;
			if (!StageActor->FindAimedZipline(*Hero, Hit) || Hit.Network.Get() != Links || !StageActor->TryBoardZipline(*Hero) || !Hero->IsRidingZipline())
			{
				Fail(TEXT("Failed to aim and board Reliquary +Z->+Y cross-face zipline"));
				return;
			}
		}
		SmokePhase = 48;
		SmokePhaseTime = 0.f;
		return;
	}
	case 48:
	{
		const auto& Cube = *StageActor->GetBody(4);
		const auto& Interior = StageActor->GetReliquary();
		const FTransform& T = Cube.CurrTransform;
		if (!Hero->IsRidingZipline())
		{
			Fail(TEXT("Hero unexpectedly dismounted while riding Reliquary +Z->+Y cross-face zipline"));
			return;
		}
		const FVector Local = T.InverseTransformPosition(Hero->GetActorLocation());
		if (Local.GetAbsMax() < 40000.0)
		{
			Fail(FString::Printf(TEXT("Reliquary zipline rider penetrated cube shell: local=%s"), *Local.ToCompactString()));
			return;
		}
		if (Local.Y <= Local.Z)
		{
			if (SmokePhaseTime > 6.0f)
			{
				Fail(FString::Printf(TEXT("Timed out crossing Reliquary +Z->+Y corner: local=%s"), *Local.ToCompactString()));
				return;
			}
			break;
		}
		Hero->DismountZipline(false);
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary ziplines PASS (24 placed orthogonal pillars, 46 edges: 24 stems + 18 intra-face + 4 cross-face, 0 front/back cross-links, +Z->+Y ride OK)"));

		// 4) Verify the Spider Boss starts dormant, has 6 legs, and locks the entrance shutter.
		AOrbitalSpiderBoss* Boss = Interior.GetSpiderBoss();
		if (!Boss || !Boss->IsDormant() || Boss->IsDefeated() || Boss->GetLegCount() != 6 || Interior.IsEntranceOpen())
		{
			Fail(TEXT("Spider Boss should start dormant with 6 legs and keep entrance locked"));
			return;
		}
		if (!CheckReliquaryMaterials(*StageActor))
		{
			Fail(TEXT("Reliquary Boss/wake cube introduced world-projected materials"));
			return;
		}
		const double DoorTraceZ = FOrbitalReliquary::RingDeckZ + 200.;
		FHitResult PreDoorHit;
		if (!World->LineTraceSingleByChannel(PreDoorHit, T.TransformPosition({-30000., 0., DoorTraceZ}),
			T.TransformPosition({-28000., 0., DoorTraceZ}), ECC_Pawn))
		{
			Fail(TEXT("Entrance door opened before defeating Spider Boss"));
			return;
		}
		const FVector DormantPos = Boss->GetLocalBodyLocation();
		// Attempting to shoot the dormant Boss must deal zero damage.
		const FVector OpticW = Boss->GetOpticWorldLocation();
		if (Boss->TryHitInRestFrame(Cube.PrevTransform, Cube.CurrTransform, OpticW - FVector(100, 0, 0), OpticW + FVector(100, 0, 0), 20.f, 500.f, Hero, nullptr, 1.f) ||
			Boss->GetHP() != Boss->GetMaxHP() || Boss->GetLocalBodyLocation() != DormantPos)
		{
			Fail(TEXT("Dormant Spider Boss reacted to damage before awakening"));
			return;
		}
		// Move beside the entrance wake cube and press F.
		const FVector WakeStand = FOrbitalReliquary::WakeCubePos() + FVector(160., 0., 50.);
		Hero->SetActorLocation(T.TransformPosition(WakeStand), false, nullptr, ETeleportType::TeleportPhysics);
		Move->StopMovementImmediately();
		Hero->RefreshOrbitalFrameAfterTeleport();
		if (!StageActor->CanWakeReliquaryBoss() || !GM->HandleLayerInteract(PC) || !Boss->IsAwake() || Interior.IsEntranceOpen())
		{
			Fail(TEXT("Pressing F at entrance wake cube failed to awaken Spider Boss"));
			return;
		}
		SmokePhase = 47;
		SmokePhaseTime = 0.f;
		return;
	}
	case 47:
	{
		if (SmokePhaseTime < 0.8f) break;
		const auto& Cube = *StageActor->GetBody(4);
		const auto& Interior = StageActor->GetReliquary();
		AOrbitalSpiderBoss* Boss = Interior.GetSpiderBoss();
		if (!Boss || !Boss->IsAwake() || Boss->GetLocalBodyLocation().Z >= 12000. || Interior.IsEntranceOpen())
		{
			Fail(TEXT("Awakened Spider Boss failed to descend toward entrance mouth while keeping door locked"));
			return;
		}
		// Test normal torso hit (1x) and weak-point optic hit (2x crit) in rest frame, then defeat.
		const float StartHP = Boss->GetHP();
		const FVector BodyW = Boss->GetBodyWorldLocation();
		const FVector OpticW = Boss->GetOpticWorldLocation();
		if (!Boss->TryHitInRestFrame(Cube.PrevTransform, Cube.CurrTransform, BodyW - FVector(200, 0, 0), BodyW + FVector(200, 0, 0), 20.f, 100.f, Hero, nullptr, 1.f) ||
			!FMath::IsNearlyEqual(Boss->GetHP(), StartHP - 100.f, 1.f))
		{
			Fail(FString::Printf(TEXT("Spider Boss torso hit mismatch hp=%.1f expected=%.1f"), Boss->GetHP(), StartHP - 100.f));
			return;
		}
		if (!Boss->TryHitInRestFrame(Cube.PrevTransform, Cube.CurrTransform, OpticW - FVector(200, 0, 0), OpticW + FVector(200, 0, 0), 20.f, 100.f, Hero, nullptr, 1.f) ||
			!FMath::IsNearlyEqual(Boss->GetHP(), StartHP - 300.f, 1.f))
		{
			Fail(FString::Printf(TEXT("Spider Boss optic 2x crit mismatch hp=%.1f expected=%.1f"), Boss->GetHP(), StartHP - 300.f));
			return;
		}
		if (!Boss->TryHitInRestFrame(Cube.PrevTransform, Cube.CurrTransform, OpticW - FVector(200, 0, 0), OpticW + FVector(200, 0, 0), 20.f, 5000.f, Hero, nullptr, 1.f) ||
			!Boss->IsDefeated() || !Interior.IsBossDefeated() || !Interior.IsEntranceOpen())
		{
			Fail(TEXT("Defeating Spider Boss failed to unlock Reliquary entrance"));
			return;
		}
		const double DoorTraceZ = FOrbitalReliquary::RingDeckZ + 200.;
		FHitResult OpenDoorHit;
		if (World->LineTraceSingleByChannel(OpenDoorHit, Cube.CurrTransform.TransformPosition({-30000., 0., DoorTraceZ}),
			Cube.CurrTransform.TransformPosition({-28000., 0., DoorTraceZ}), ECC_Pawn))
		{
			Fail(TEXT("Entrance door stayed blocking after defeating Spider Boss"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary Spider Boss PASS (6 legs, dormant, F-wake, descend, 1x/2x crit, defeat unlocks door)"));

		// Verify Brutalist fractal facade collision blocks strictly outside the max backing slab (39600 cm).
		if (Interior.GetShellReliefSectorCount() <= 0 || Interior.GetActiveShellReliefSectorCount() <= 0)
		{
			Fail(FString::Printf(TEXT("Expected active fractal shell relief collision sectors (total=%d active=%d)"),
				Interior.GetShellReliefSectorCount(), Interior.GetActiveShellReliefSectorCount()));
			return;
		}
		{
			const FTransform& CT = Cube.CurrTransform;
			const FCollisionQueryParams FacadeQ(SCENE_QUERY_STAT(ReliquaryFractalFacade), false, Hero);
			bool bHitReliefBlock = false;
			double BestOuterX = 0.;
			for (double DY : {-2875., 0., 2875.})
			for (double DZ : {-2875., 0., 2875.})
			{
				if (DY == 0. && DZ == 0.) continue;
				FHitResult FHit;
				if (World->LineTraceSingleByChannel(FHit,
					CT.TransformPosition({-41200., 8800. + DY, 8800. + DZ}),
					CT.TransformPosition({-38000., 8800. + DY, 8800. + DZ}),
					ECC_Pawn, FacadeQ))
				{
					const double LocalAbsX = FMath::Abs(CT.InverseTransformPosition(FHit.ImpactPoint).X);
					BestOuterX = FMath::Max(BestOuterX, LocalAbsX);
					if (const UPrimitiveComponent* Comp = FHit.GetComponent();
						Comp && Comp->Bounds.BoxExtent.GetMax() < 25000.f)
					{
						bHitReliefBlock = true;
					}
				}
			}
			if (!bHitReliefBlock)
			{
				Fail(FString::Printf(TEXT("Fractal facade relief lacked collision (outermost hit |X|=%.1f)"), BestOuterX));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary fractal facade collision PASS (sectors=%d active=%d outerHit=%.1f)"),
				Interior.GetShellReliefSectorCount(), Interior.GetActiveShellReliefSectorCount(), BestOuterX);
		}

		// Restore standing pad spot and continue reseed test.
		Hero->SetActorLocation(Cube.CurrTransform.TransformPosition({-34500., 0., FOrbitalReliquary::RingDeckZ + 180.}),
			false, nullptr, ETeleportType::TeleportPhysics);
		Move->StopMovementImmediately();
		Hero->RefreshOrbitalFrameAfterTeleport();
		const int32 Seed = Interior.GetLayout().Seed == 10 ? 3 : 10;
		if (!StageActor->RequestReliquaryLayout(Seed) || StageActor->GetReliquary().IsReady() ||
			StageActor->RequestReliquaryLayout(Seed + 1))
		{
			Fail(TEXT("Reliquary dock reset failed to lock the interior"));
			return;
		}
		FHitResult DoorHit;
		if (!World->LineTraceSingleByChannel(DoorHit, Cube.CurrTransform.TransformPosition({-30000., 0., DoorTraceZ}),
			Cube.CurrTransform.TransformPosition({-28000., 0., DoorTraceZ}), ECC_Pawn))
		{
			Fail(TEXT("Reliquary reset left the threshold open"));
			return;
		}
		SmokePhase = Seed == 10 ? 35 : 36;
		SmokePhaseTime = 0.f;
		return;
	}
	case 35:
	case 36:
	{
		const auto& Cube = *StageActor->GetBody(4);
		const auto& Interior = StageActor->GetReliquary();
		const int32 Expected = SmokePhase == 35 ? 10 : 3;
		if (!Interior.IsReady() || (!Move->IsMovingOnGround() && SmokePhaseTime < 0.8f)) break;
		if (!(Interior.GetLayout() == ER::Sanctum::Generate(Expected)) ||
			Interior.ResidentSections() != Interior.GetLayout().Rooms.Num() + 1 ||
			!Hero->GetActiveZone() || !Cube.Zones.Contains(Hero->GetActiveZone()) ||
			FVector::DotProduct(Hero->GetActiveGravityDir(), -Cube.CurrTransform.GetUnitAxis(EAxis::Z)) < .999f ||
			!Move->IsMovingOnGround() ||
			StageActor->GetShatteredCount() != 1 || StageActor->GetTotalTargetCount() != 9)
		{
			Fail(TEXT("Reliquary reset lost layout, deck or campaign progress"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary reseed PASS seed=%d, dock and beacons preserved"), Expected);
		// Start outside the arrival room's collision range. Then approach the
		// threshold and exercise both directions with normal character movement.
		Hero->SetActorLocation(Cube.CurrTransform.TransformPosition({-26800., 0., FOrbitalReliquary::RingDeckZ + 180.}),
			false, nullptr, ETeleportType::TeleportPhysics);
		Move->StopMovementImmediately();
		Hero->RefreshOrbitalFrameAfterTeleport();
		SmokePhase = 34;
		SmokePhaseTime = 0.f;
		return;
	}
	case 34:
	{
		const FOrbitalBodyRuntime& Cube = *StageActor->GetBody(4);
		const FOrbitalReliquary& Interior = StageActor->GetReliquary();
		if (SmokePhaseTime < .6f || !Interior.IsReady()) break;
		if (!CheckReliquaryMaterials(*StageActor))
		{
			Fail(TEXT("Reliquary interior still uses world-projected materials"));
			return;
		}
		const auto& Plan = Interior.GetLayout();
		const FTransform& T = Cube.CurrTransform;
		const FVector Origin = FOrbitalReliquary::Arrival();
		const FVector P = T.InverseTransformPosition(Hero->GetActorLocation());
		auto CheckRingSample = [&](const FVector& LocalPt, const FVector& ExpectedLocalDown, float MinScale, float MaxScale, bool bExpectGrav)
		{
			bool bRingR = false;
			FOrbitalGravitySample S;
			const int32 Ref = StageActor->FindReferenceBody(T.TransformPosition(LocalPt), INDEX_NONE, bRingR, &S);
			if (bExpectGrav)
			{
				const FVector ExpectedWorldDown = T.TransformVectorNoScale(ExpectedLocalDown).GetSafeNormal();
				return Ref == Cube.BodyIndex && bRingR && S.bHasGravity &&
					FVector::DotProduct(S.GravityDir, ExpectedWorldDown) >= .999f &&
					S.GravityScale >= MinScale && S.GravityScale <= MaxScale;
			}
			return !S.bHasGravity;
		};
		// Every walkable floor & sill point up to +-40000 must carry full 1.25G -Z gravity,
		// while outside the outer facade (+-40000) the trench mouth stays 0G and facade lips
		// strictly pull perpendicular to the outer face (never downward toward the trench floor).
		if (!Plan.Check() || !Move->IsMovingOnGround() || Hero->GetActiveZone() != Cube.PrimaryZone.Get() ||
			Hero->GetReferenceBodyIndex() != Cube.BodyIndex || FMath::Abs(P.X+26800.) > 25. ||
			!CheckRingSample({-37500., 0., FOrbitalReliquary::RingDeckZ + 125.}, -FVector::UpVector, 1.249f, 1.251f, true) ||
			!CheckRingSample({-39500., 0., FOrbitalReliquary::RingDeckZ + 125.}, -FVector::UpVector, 1.249f, 1.251f, true) ||
			!CheckRingSample({ 37500., 0., FOrbitalReliquary::RingDeckZ + 125.}, -FVector::UpVector, 1.249f, 1.251f, true) ||
			!CheckRingSample({ 39500., 0., FOrbitalReliquary::RingDeckZ + 125.}, -FVector::UpVector, 1.249f, 1.251f, true) ||
			!CheckRingSample({ 0.,  39500., FOrbitalReliquary::RingDeckZ + 125.}, -FVector::UpVector, 1.249f, 1.251f, true) ||
			!CheckRingSample({ 0., -39500., FOrbitalReliquary::RingDeckZ + 125.}, -FVector::UpVector, 1.249f, 1.251f, true) ||
			!CheckRingSample({-40500., 0., 0.}, FVector::ZeroVector, 0.f, 0.f, false) ||
			!CheckRingSample({ 40500., 0., 0.}, FVector::ZeroVector, 0.f, 0.f, false) ||
			!CheckRingSample({-40100., 0., 0.}, FVector::ZeroVector, 0.f, 0.f, false) ||
			!CheckRingSample({-40500., 0., FOrbitalReliquary::RingCeilZ + 10.},  FVector::ForwardVector, 1.249f, 1.251f, true) ||
			!CheckRingSample({-40500., 0., FOrbitalReliquary::RingDeckZ - 10.},  FVector::ForwardVector, 1.249f, 1.251f, true) ||
			!CheckRingSample({ 40500., 0., FOrbitalReliquary::RingCeilZ + 10.}, -FVector::ForwardVector, 1.249f, 1.251f, true) ||
			// Recessed -X outer facade relief points (must never be hijacked by inner core PrimaryZone).
			!CheckRingSample({-38900., 0., -5000.}, FVector::ForwardVector, 1.249f, 1.251f, true) ||
			!CheckRingSample({-39500., 0., -1500.}, FVector::ForwardVector, 1.249f, 1.251f, true) ||
			!CheckRingSample({-39500., 0.,  1500.}, FVector::ForwardVector, 1.249f, 1.251f, true) ||
			!CheckRingSample({-38900., 0.,  5000.}, FVector::ForwardVector, 1.249f, 1.251f, true) ||
			// Lower outer facade & gold lip just below floor across all 4 vertical faces.
			!CheckRingSample({-39950., 0., -850.},  FVector::ForwardVector, 1.249f, 1.251f, true) ||
			!CheckRingSample({-40096., 0., -850.},  FVector::ForwardVector, 1.249f, 1.251f, true) ||
			!CheckRingSample({ 39950., 0., -850.}, -FVector::ForwardVector, 1.249f, 1.251f, true) ||
			!CheckRingSample({ 40096., 0., -850.}, -FVector::ForwardVector, 1.249f, 1.251f, true) ||
			!CheckRingSample({ 0.,  39950., -850.}, -FVector::RightVector,  1.249f, 1.251f, true) ||
			!CheckRingSample({ 0., -39950., -850.},  FVector::RightVector,  1.249f, 1.251f, true) ||
			// Lower lip 90-degree convex corner wrap (Voronoi diagonal between outward face and floor deck).
			!CheckRingSample({-40096., 0., -750.},  FVector::ForwardVector, 1.249f, 1.251f, true) ||
			!CheckRingSample({-40096., 0., -700.},  FVector::ForwardVector, 1.249f, 1.251f, true) ||
			!CheckRingSample({ 40096., 0., -700.}, -FVector::ForwardVector, 1.249f, 1.251f, true) ||
			!CheckRingSample({-40050., 0., -654.}, -FVector::UpVector,      1.249f, 1.251f, true))
		{
			Fail(FString::Printf(TEXT("Reliquary frame, plan or ring/facade gravity boundary mismatch %s"), *P.ToCompactString()));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary ring floor & facade gravity isolation PASS (full 1.25G to +-40000, outer mouth 0G, outer lips strictly normal)"));
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(ReliquaryRoute), false, Hero);
		auto Blocked = [&](FVector A, FVector B, FCollisionShape Shape)
		{
			FHitResult Hit;
			return World->SweepSingleByChannel(Hit, T.TransformPosition(A), T.TransformPosition(B),
				T.GetRotation(), ECC_Pawn, Shape, Query);
		};
		const FCollisionShape Capsule = FCollisionShape::MakeCapsule(Hero->GetSimpleCollisionRadius(), Hero->GetSimpleCollisionHalfHeight());
		const FVector Waist(0, 0, 125);
		const bool bInletBlocked = Blocked({-43000,0,0}, {-31000,0,0}, FCollisionShape::MakeBox(FVector(500,720,250)));
		const bool bHullBlocked = Blocked({-43000,6500,6500}, {-36000,6500,6500}, Capsule);
		// Test solid bulkhead wall beside the open 4.4 m doorway (|Y| > DoorHalf=320, < BayHalf=4400).
		const bool bBulkheadBlocked = Blocked({-31000,1200,0}, {-27000,1200,0}, Capsule);
		const bool bPassageBlocked = Blocked({-34600, 0, FOrbitalReliquary::RingDeckZ + 125.}, Origin + Waist, Capsule);
		if (bInletBlocked || !bHullBlocked || !bBulkheadBlocked || bPassageBlocked)
		{
			Fail(FString::Printf(TEXT("Reliquary inlet=%d hull=%d bulkhead=%d passage=%d invalid"),
				bInletBlocked ? 1 : 0, bHullBlocked ? 1 : 0, bBulkheadBlocked ? 1 : 0, bPassageBlocked ? 1 : 0));
			return;
		}
		// Verify continuous square ring trench clearance, floor/ceiling closure, and artificial gravity on all 4 sides & 4 corners.
		constexpr double RingR = FOrbitalReliquary::RingCenterLine;
		const double RingWaistZ = FOrbitalReliquary::RingDeckZ + 125.;
		const FVector RingCorners[4] = {
			{-RingR, -RingR, RingWaistZ},
			{ RingR, -RingR, RingWaistZ},
			{ RingR,  RingR, RingWaistZ},
			{-RingR,  RingR, RingWaistZ}
		};
		for (int32 Side = 0; Side < 4; ++Side)
		{
			const FVector A = RingCorners[Side];
			const FVector B = RingCorners[(Side + 1) % 4];
			const FVector Mid = (A + B) * .5;
			const bool bSideBlocked = Blocked(A, B, Capsule);
			const bool bHasFloor = Blocked(Mid, Mid - FVector(0, 0, 220), Capsule);
			FHitResult CeilHit;
			const bool bHasCeil = World->SweepSingleByChannel(CeilHit, T.TransformPosition(Mid),
				T.TransformPosition(Mid + FVector(0, 0, 1550)), T.GetRotation(), ECC_Pawn, Capsule, Query);
			const double CeilLocalZ = bHasCeil
				? (T.InverseTransformPosition(CeilHit.Location).Z + Hero->GetSimpleCollisionHalfHeight())
				: 0.;
			if (bSideBlocked || !bHasFloor || !bHasCeil || FMath::Abs(CeilLocalZ - FOrbitalReliquary::RingCeilZ) > 15.)
			{
				Fail(FString::Printf(TEXT("Reliquary 15m ring trench side %d invalid (blocked=%d floor=%d ceil=%d ceilZ=%.1f)"),
					Side, bSideBlocked ? 1 : 0, bHasFloor ? 1 : 0, bHasCeil ? 1 : 0, CeilLocalZ));
				return;
			}
			for (const FVector& SamplePt : {A, Mid})
			{
				bool bRingRot = false;
				FOrbitalGravitySample RingGrav;
				const int32 RefIdx = StageActor->FindReferenceBody(T.TransformPosition(SamplePt), INDEX_NONE, bRingRot, &RingGrav);
				if (RefIdx != Cube.BodyIndex || !bRingRot || !RingGrav.bHasGravity ||
					FVector::DotProduct(RingGrav.GravityDir, -T.GetUnitAxis(EAxis::Z)) < .999f ||
					FOrbitalReliquary::IsInsideCore(SamplePt))
				{
					Fail(FString::Printf(TEXT("Reliquary ring gravity/frame invalid on side %d at %s"), Side, *SamplePt.ToCompactString()));
					return;
				}
			}
		}
		// Verify pre-clear exit is completely sealed and all 15 ring wall bays are solid.
		const auto& ExitPlan = Interior.GetExitPlan();
		if (!ExitPlan.IsValid() || Interior.IsExitOpen() || Interior.IsExitTunnelSpawned())
		{
			Fail(TEXT("Reliquary exit should be planned but closed before clearing"));
			return;
		}
		const FVector GateOut = ExitPlan.GateOutward();
		const FVector TrenchOut = ExitPlan.TrenchOutward();
		if (!Blocked(ExitPlan.GateDoorPoint() - GateOut * 160. + Waist, ExitPlan.GateDoorPoint() + GateOut * 280. + Waist, Capsule) ||
			!Blocked(ExitPlan.TrenchMouth() + TrenchOut * 280. + Waist, ExitPlan.TrenchMouth() - TrenchOut * 280. + Waist, Capsule))
		{
			Fail(TEXT("Reliquary pre-clear exit shutter left a gap"));
			return;
		}
		for (int32 WallFace : {1, 2, 3})
		{
			const FVector OutDir = WallFace == 1 ? FVector::ForwardVector : (WallFace == 2 ? FVector::RightVector : -FVector::RightVector);
			const FVector AlongDir = WallFace == 1 ? FVector::RightVector : FVector::ForwardVector;
			for (double Bay : {-17600., -8800., 0., 8800., 17600.})
			{
				const FVector Center = OutDir * FOrbitalReliquary::CoreHalf + AlongDir * Bay + FVector(0, 0, RingWaistZ);
				if (!Blocked(Center + OutDir * 300., Center - OutDir * 300., Capsule))
				{
					Fail(FString::Printf(TEXT("Reliquary ring wall bay face=%d coord=%.0f not sealed"), WallFace, Bay));
					return;
				}
			}
		}
		// Deterministically validate exit tunnel clearance across seeds 1..200.
		uint32 SeenFaces = 0, SeenBays = 0;
		for (int32 TestSeed = 1; TestSeed <= 200; ++TestSeed)
		{
			const auto TestPlan = ER::Sanctum::Generate(TestSeed);
			if (!TestPlan.Check()) { Fail(TEXT("Invalid floor during exit sweep")); return; }
			auto TestGate = TestPlan.Rooms[TestPlan.Exit];
			const auto TestExit = FOrbitalReliquary::PlanExit(TestPlan);
			TestGate.Doors |= 1 << TestExit.GateWallDir;
			if (!TestExit.IsValid() || TestExit.Face < 1 || TestExit.Face > 3 || TestGate.FocalWall() != 0 ||
				(TestExit.GateWallDir != 1 && TestExit.GateWallDir != 3))
			{
				Fail(FString::Printf(TEXT("Exit plan invalid for seed %d"), TestSeed));
				return;
			}
			SeenFaces |= 1u << TestExit.Face;
			const int32 BayIdx = FMath::RoundToInt((TestExit.TrenchCoord + 17600.) / 8800.);
			if (BayIdx < 0 || BayIdx > 4) { Fail(TEXT("Exit bay out of range")); return; }
			SeenBays |= 1u << BayIdx;
			const double InnerLimit = FOrbitalReliquary::CoreHalf;
			constexpr double TunnelOuter = ER::Sanctum::DoorHalf + 100.;
			for (int32 Leg = 0; Leg < TestExit.Waypoints.Num() - 1; ++Leg)
			{
				const FVector A = TestExit.Waypoints[Leg];
				const FVector B = TestExit.Waypoints[Leg + 1];
				const FVector SegMin(FMath::Min(A.X, B.X) - TunnelOuter, FMath::Min(A.Y, B.Y) - TunnelOuter, 0.);
				const FVector SegMax(FMath::Max(A.X, B.X) + TunnelOuter, FMath::Max(A.Y, B.Y) + TunnelOuter, 0.);
				if (FMath::Abs(A.X) > InnerLimit + 1. || FMath::Abs(B.X) > InnerLimit + 1. ||
					FMath::Abs(A.Y) > InnerLimit + 1. || FMath::Abs(B.Y) > InnerLimit + 1.)
				{
					Fail(FString::Printf(TEXT("Exit leg %d escaped core for seed %d"), Leg, TestSeed));
					return;
				}
				for (int32 RoomIdx = 0; RoomIdx < TestPlan.Rooms.Num(); ++RoomIdx)
				{
					if (Leg == 0 && RoomIdx == TestPlan.Exit) continue;
					const FVector RC = Origin + TestPlan.Rooms[RoomIdx].Center();
					const double RH = TestPlan.Rooms[RoomIdx].Half + 120.;
					const bool bOverlapX = SegMax.X > RC.X - RH && SegMin.X < RC.X + RH;
					const bool bOverlapY = SegMax.Y > RC.Y - RH && SegMin.Y < RC.Y + RH;
					if (bOverlapX && bOverlapY)
					{
						Fail(FString::Printf(TEXT("Exit leg %d overlapped room %d for seed %d"), Leg, RoomIdx, TestSeed));
						return;
					}
				}
			}
		}
		if (SeenFaces != ((1u << 1) | (1u << 2) | (1u << 3)) || SeenBays != ((1u << 5) - 1u))
		{
			Fail(FString::Printf(TEXT("Exit randomization coverage incomplete faces=0x%x bays=0x%x"), SeenFaces, SeenBays));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary ring trench & sealed exit PASS (200 seeds, 3 faces, 5 bays)"));
		for (const FIntPoint& E : Plan.Links)
		{
			const auto& A = Plan.Rooms[E.X];
			const auto& B = Plan.Rooms[E.Y];
			const FVector Dir = (B.Center()-A.Center()).GetSafeNormal();
			const FVector Start = Origin + A.Center() + Dir*(A.Half-100) + Waist;
			const FVector End = Origin + B.Center() - Dir*(B.Half-100) + Waist;
			const FVector Center = (Start+End)*.5;
			const bool bLocked = E.X == Plan.Exit || E.Y == Plan.Exit;
			const bool bBlocked = Blocked(Start, End, Capsule);
			if (bBlocked != bLocked || !Blocked(Center, Center-FVector(0,0,190), Capsule) ||
				!Blocked(Center, Center+FVector(0,0,510), Capsule))
			{
				Fail(FString::Printf(TEXT("Reliquary corridor %d -> %d locked=%d blocked=%d"), E.X, E.Y, bLocked, bBlocked));
				return;
			}
		}
		SmokePhase = 31;
		SmokePhaseTime = 0.f;
		return;
	}
	case 31:
	case 32:
	{
		const auto& Cube = *StageActor->GetBody(4);
		const FVector Local = Cube.CurrTransform.InverseTransformPosition(Hero->GetActorLocation());
		const bool bEnter = SmokePhase == 31;
		if (bEnter ? Local.X < -25400 : Local.X > -26700)
		{
			Hero->AddMovementInput(Cube.CurrTransform.GetUnitAxis(EAxis::X), bEnter ? 1.f : -1.f, true);
			break;
		}
		if (!Move->IsMovingOnGround() || Hero->GetActiveZone() != Cube.PrimaryZone.Get())
		{
			Fail(TEXT("Lost Reliquary deck while walking through threshold"));
			return;
		}
		Move->StopMovementImmediately();
		if (bEnter && (StageActor->RequestReliquaryLayout(17) || !StageActor->GetReliquary().IsReady()))
		{
			Fail(TEXT("Reliquary accepted a reset inside Arrival"));
			return;
		}
		auto* Room = GM->GetSanctum();
		if (!Room || Room->Run.Seals || Room->Run.Pressure || Room->Door->GetCollisionEnabled() == ECollisionEnabled::NoCollision)
		{
			Fail(TEXT("Missing fresh embedded floor or locked gate"));
			return;
		}
		const int32 ExpectedMonoliths = ExpectedFloatingMonoliths(Room->Floor);
		if (!ExpectedMonoliths || Room->GetMonoliths().Num() != ExpectedMonoliths ||
			CountMonolithMeshes(Room) != ExpectedMonoliths * 7)
		{
			Fail(FString::Printf(TEXT("Embedded floor monoliths expected=%d mains=%d meshes=%d"),
				ExpectedMonoliths, Room->GetMonoliths().Num(), CountMonolithMeshes(Room)));
			return;
		}
		for (const TObjectPtr<UStaticMeshComponent>& MonoPtr : Room->GetMonoliths())
		{
			const UStaticMeshComponent* Mono = MonoPtr.Get();
			const int32 RoomIndex = Mono ? Room->Floor.Locate(Room->ToLocal(Mono->GetComponentLocation())) : INDEX_NONE;
			if (!Room->Floor.Rooms.IsValidIndex(RoomIndex))
			{
				Fail(TEXT("Embedded floor monolith is outside the generated rooms"));
				return;
			}
		}
		if (!bEnter)
		{
			const int32 Id = Room->Floor.Rooms.IndexOfByPredicate([](const ER::Sanctum::FRoom& R)
			{
				return R.Role == ER::Sanctum::ERole::Seal;
			});
			Hero->SetActorLocation(Room->TrialKeys[Id]->GetComponentLocation(), false, nullptr, ETeleportType::TeleportPhysics);
			Hero->RefreshOrbitalFrameAfterTeleport();
		}
		SmokePhase = bEnter ? 32 : 37;
		SmokePhaseTime = 0.f;
		return;
	}
	case 37:
	case 39:
	{
		if (SmokePhaseTime < .15f) break;
		auto* Room = GM->GetSanctum();
		if (!Room || Room->Current < 0 || !GM->HandleLayerInteract(PC) || Room->Active != Room->Current)
		{
			Fail(TEXT("Cannot take trial key inside moving room"));
			return;
		}
		ASanctumDrone* Guard = nullptr;
		for (auto& D : Room->Drones)
			if (IsValid(D) && !D->IsHidden() && D->GetRoomIndex() == Room->Current) Guard = D;
		if (!Guard || Guard->IsZeroGMode() || GM->GetDrones().Contains(Guard))
		{
			Fail(TEXT("Room guards missing or mixed into space roster"));
			return;
		}
		Guard->ApplyDroneDamage(10000.f, FVector::UpVector);
		if (!Guard->IsDead()) { Fail(TEXT("Room guard damage")); return; }
		++SmokePhase;
		SmokePhaseTime = 0.f;
		return;
	}
	case 38:
	case 40:
	{
		if (SmokePhaseTime < .2f) break;
		auto* Room = GM->GetSanctum();
		auto* Pool = UERProjectilePoolSubsystem::Get(World);
		const auto* Stats = UERRunSubsystem::Get(World);
		if (!Room || !Pool || !Stats || !Room->IsTrialActive()) { Fail(TEXT("Trial unavailable")); return; }
		for (int32 J = 0; J < Room->Integrity.Num(); ++J)
		{
			const FVector C = Room->Cores[J]->GetComponentLocation();
			auto* Shot = Pool->AcquireProjectile(C, FRotator::ZeroRotator, Hero);
			Shot->InitProjectile(Hero, true, FVector(6800,0,0), 1200.f, 8.f, FLinearColor::White, 1.f, FVector(.1), 1.f);
			if (Shot->GetAttachParentActor() != Room) { Fail(TEXT("Shot not in room frame")); return; }
			Shot->Tick(.01f);
			if (Room->Integrity[J] > 0 || Shot->IsPoolActive() || Shot->GetAttachParentActor())
			{
				Fail(TEXT("Core hit or recycled projectile frame invalid"));
				return;
			}
		}
		if (Room->IsTrialActive() || Room->Run.Seals != 1 || Room->Door->GetCollisionEnabled() != ECollisionEnabled::NoCollision ||
			Stats->GetPressure() != 0 || GM->IsLayerWon() || GM->GetOrbitalDroneKills() != 0 ||
			StageActor->GetShatteredCount() != 1 || StageActor->GetTotalTargetCount() != 9)
		{
			Fail(TEXT("Trial completion leaked into orbital campaign"));
			return;
		}
		if (SmokePhase == 38)
		{
			Hero->SetActorLocation(Room->ToWorld({-11000,0,170}), false, nullptr, ETeleportType::TeleportPhysics);
			SmokePhase = 41;
		}
		else
		{
			if (!Room->Run.bWon || Room->Run.Pressure != 2) { Fail(TEXT("Local victory missing")); return; }
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary combat PASS guards, keys, core shots, seal, gate, loot, local victory"));
			SmokePhase = 45;
		}
		Move->StopMovementImmediately();
		Hero->RefreshOrbitalFrameAfterTeleport();
		SmokePhaseTime = 0.f;
		return;
	}
	case 45:
	{
		if (SmokePhaseTime < .2f) break;
		const auto& Cube = *StageActor->GetBody(4);
		const auto& Interior = StageActor->GetReliquary();
		const auto& ExitPlan = Interior.GetExitPlan();
		auto* Room = GM->Interior.Get();
		if (!Room || !Room->IsWon() || !Interior.IsExitOpen() || !Interior.IsExitTunnelSpawned())
		{
			Fail(TEXT("Post-clear exit tunnel failed to open"));
			return;
		}
		if (!CheckReliquaryMaterials(*StageActor))
		{
			Fail(TEXT("Reliquary exit tunnel introduced world-projected materials"));
			return;
		}
		const auto* InnerShut = Interior.GetExitInnerShutter();
		const auto* OuterShut = Interior.GetExitOuterShutter();
		if ((InnerShut && InnerShut->GetCollisionEnabled() != ECollisionEnabled::NoCollision) ||
			(OuterShut && OuterShut->GetCollisionEnabled() != ECollisionEnabled::NoCollision))
		{
			Fail(TEXT("Post-clear exit shutters remained blocking"));
			return;
		}
		const FTransform& T = Cube.CurrTransform;
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(ReliquaryExit), false, Hero);
		const FCollisionShape Capsule = FCollisionShape::MakeCapsule(Hero->GetSimpleCollisionRadius(), Hero->GetSimpleCollisionHalfHeight());
		auto Blocked = [&](FVector A, FVector B)
		{
			FHitResult Hit;
			return World->SweepSingleByChannel(Hit, T.TransformPosition(A), T.TransformPosition(B),
				T.GetRotation(), ECC_Pawn, Capsule, Query);
		};
		const FVector Waist(0, 0, 125);
		const FVector GateOut = ExitPlan.GateOutward();
		const FVector TrenchOut = ExitPlan.TrenchOutward();
		// Check from inside Gate through every leg of the exit tunnel onto the ring centerline.
		if (Blocked(ExitPlan.GateDoorPoint() - GateOut * 200. + Waist, ExitPlan.GateDoorPoint() + GateOut * 240. + Waist))
		{
			Fail(TEXT("Gate interior exit doorway is blocked after clearing"));
			return;
		}
		for (int32 I = 0; I < ExitPlan.Waypoints.Num() - 1; ++I)
		{
			const FVector A = ExitPlan.Waypoints[I] + Waist;
			const FVector B = ExitPlan.Waypoints[I + 1] + Waist;
			const FVector Mid = (A + B) * .5;
			if (Blocked(A, B) || !Blocked(Mid, Mid - FVector(0, 0, 190)) || !Blocked(Mid, Mid + FVector(0, 0, 420)))
			{
				Fail(FString::Printf(TEXT("Exit tunnel leg %d blocked or missing floor/ceiling"), I));
				return;
			}
			bool bLegRot = false;
			FOrbitalGravitySample LegGrav;
			if (StageActor->FindReferenceBody(T.TransformPosition(Mid), INDEX_NONE, bLegRot, &LegGrav) != Cube.BodyIndex ||
				!bLegRot || !LegGrav.bHasGravity)
			{
				Fail(FString::Printf(TEXT("Exit tunnel leg %d missing gravity"), I));
				return;
			}
		}
		if (Blocked(ExitPlan.TrenchMouth() - TrenchOut * 240. + Waist, ExitPlan.TrenchMouth() + TrenchOut * 4400. + Waist))
		{
			Fail(TEXT("Exit mouth to ring trench centerline is blocked"));
			return;
		}
		// Step into the tunnel midpoint (still inside Sanctum), then out into the ring trench (back in Orbital mode).
		const FVector MidTunnel = (ExitPlan.Waypoints[0] + ExitPlan.Waypoints[1]) * .5 + Waist;
		Hero->SetActorLocation(T.TransformPosition(MidTunnel), false, nullptr, ETeleportType::TeleportPhysics);
		Move->StopMovementImmediately();
		Hero->RefreshOrbitalFrameAfterTeleport();
		GM->TickAmbient(0.f);
		if (GM->GetSanctum() != Room)
		{
			Fail(TEXT("Exit tunnel lost Sanctum interior state before leaving core"));
			return;
		}
		const FVector OutsideMouth = ExitPlan.TrenchMouth() + TrenchOut * 600. + FVector(0, 0, 140);
		Hero->SetActorLocation(T.TransformPosition(OutsideMouth), false, nullptr, ETeleportType::TeleportPhysics);
		Move->StopMovementImmediately();
		Hero->RefreshOrbitalFrameAfterTeleport();
		GM->TickAmbient(0.f);
		if (GM->GetSanctum() != nullptr)
		{
			Fail(TEXT("Walking out of exit into ring trench did not switch back to Orbital mode"));
			return;
		}
		SmokePhase = 46;
		SmokePhaseTime = 0.f;
		return;
	}
	case 46:
	{
		if (SmokePhaseTime < .35f || !Move->IsMovingOnGround()) break;
		const auto& Cube = *StageActor->GetBody(4);
		const auto& ExitPlan = StageActor->GetReliquary().GetExitPlan();
		if (Hero->GetReferenceBodyIndex() != Cube.BodyIndex || !Hero->GetActiveZone() || GM->GetSanctum() != nullptr)
		{
			Fail(TEXT("Lost Reliquary ring deck gravity after emerging from exit"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary exit PASS face=%d coord=%.0f gateWall=%d legs=%d, tunnel->ring->orbital switch OK"),
			ExitPlan.Face, ExitPlan.TrenchCoord, ExitPlan.GateWallDir, ExitPlan.Waypoints.Num() - 1);
		Hero->RecallToStartBay();
		Move->StopMovementImmediately();
		Hero->RefreshOrbitalFrameAfterTeleport();
		SmokePhase = 33;
		SmokePhaseTime = 0.f;
		return;
	}
	case 41:
	case 42:
	case 44:
	{
		if (SmokePhaseTime < .2f) break;
		auto* Room = GM->Interior.Get();
		auto* Drop = GM->GetRelicDrops().IsEmpty() ? nullptr : GM->GetRelicDrops().Last().Get();
		if (!Room || !Drop || Drop->GetOwner() != Room || Room->Run.Seals != 1)
		{
			Fail(TEXT("Lost trial loot or seal when leaving the floor"));
			return;
		}
		if (SmokePhase == 41)
		{
			if (GM->GetSanctum() || Room->AwakeRooms || Drop->GetAttachParentActor() != Room || !Drop->IsHidden())
			{
				Fail(TEXT("Guards or drop still active on dock"));
				return;
			}
			Hero->SetActorLocation(Drop->GetActorLocation() + FVector(0,0,145), false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			Hero->RefreshOrbitalFrameAfterTeleport();
			SmokePhase = 42;
			SmokePhaseTime = 0.f;
			return;
		}
		if (GM->GetSanctum() != Room || Drop->IsHidden() || Drop->GetAttachParentActor() || !Room->AwakeRooms)
		{
			Fail(TEXT("Room did not resume on return"));
			return;
		}
		if (SmokePhase == 42)
		{
			if (FVector::Dist2D(Drop->GetActorLocation(), Hero->GetActorLocation()) > 180.)
			{
				Fail(TEXT("Resumed drop inherited deck velocity"));
				return;
			}
			SmokePhase = 44;
			SmokePhaseTime = 0.f;
			return;
		}
		if (SmokePhaseTime < 2.f) break;
		// The random impulse and bounce can legitimately put the cube beyond
		// the 290 cm pickup radius. Check for drift before approaching it.
		const double Drift = FVector::Dist2D(Drop->GetActorLocation(), Hero->GetActorLocation());
		if (Drift > 650. ||
			Room->ToLocal(Drop->GetActorLocation()).Z < -700.)
		{
			Fail(FString::Printf(TEXT("Loot escaped the room after landing: hero=%s drop=%s velocity=%s distance=%.1f"),
				*Room->ToLocal(Hero->GetActorLocation()).ToCompactString(),
				*Room->ToLocal(Drop->GetActorLocation()).ToCompactString(),
				*Drop->GetVelocity().ToCompactString(), Drift));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary loot landing PASS drift=%.1fcm"), Drift);
		Hero->SetActorLocation(Drop->GetActorLocation() + FVector(0,0,125), false, nullptr, ETeleportType::TeleportPhysics);
		auto* Pool = UERProjectilePoolSubsystem::Get(World);
		const auto* Stats = UERRunSubsystem::Get(World);
		auto* External = Pool->AcquireProjectile(Hero->GetActorLocation(), FRotator::ZeroRotator, GM->GetDrones()[0]);
		External->InitProjectile(GM->GetDrones()[0], false, FVector(0,0,1), 1.f, 5.f, FLinearColor::White, 1.f, FVector(.1), 1.f);
		Room->SpawnCoreOrb(Hero->GetActorLocation(), FVector::UpVector, 1200, 20, 9);
		const int32 Before = Stats->GetHaste();
		if (GM->FindNearestRelicDrop(Hero) != Drop)
		{
			Fail(FString::Printf(TEXT("Pickup after resume player=%s drop=%s velocity=%s local=%d"),
				*Room->ToLocal(Hero->GetActorLocation()).ToCompactString(),
				*Room->ToLocal(Drop->GetActorLocation()).ToCompactString(),
				*Drop->GetVelocity().ToCompactString(), GM->IsLocalDrop(Drop)));
			return;
		}
		if (!GM->TryOpenRelicDrop(PC) || !Room->Run.bReward || !External->IsPoolActive())
		{
			Fail(TEXT("Trial reward menu or projectile isolation"));
			return;
		}
		External->Deactivate();
		Hero->SetActorLocation(Room->ToWorld({-11000,0,170}), false, nullptr, ETeleportType::TeleportPhysics);
		GM->TickAmbient(0.f);
		if (GM->GetSanctum() || !GM->ApplyRewardSelection(PC, 2) || Room->Run.bReward || Stats->GetHaste() != Before + 1)
		{
			Fail(TEXT("Reward source lost on leaving the room"));
			return;
		}
		Hero->SetActorLocation(Room->TrialKeys[Room->Floor.Exit]->GetComponentLocation(), false, nullptr, ETeleportType::TeleportPhysics);
		Move->StopMovementImmediately();
		Hero->RefreshOrbitalFrameAfterTeleport();
		SmokePhase = 39;
		SmokePhaseTime = 0.f;
		return;
	}
	case 33:
	{
		const auto& Interior = StageActor->GetReliquary();
		if (Interior.IsReady() || Interior.ResidentSections() || !Move->IsMovingOnGround()) break;
		if (GM->GetSanctum() || !GM->Interior || !GM->Interior->Run.bWon || GM->Interior->AwakeRooms ||
			GM->IsLayerWon() || GM->GetOrbitalDroneKills()) { Fail(TEXT("Interior unload isolation")); return; }
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary PASS shell, dock, gravity, %d corridors, two-way walk and unload"),
			Interior.GetLayout().Links.Num());

		if (!StageActor->RequestReliquaryLayout(18)) { Fail(TEXT("Cannot reset cleared floor")); return; }
		SmokePhase = 43;
		SmokePhaseTime = 0.f;
		return;
	}
	case 43:
	{
		if (SmokePhaseTime < .1f) break;
		if (GM->Interior || StageActor->GetReliquary().GetLayout().Seed != 18 ||
			StageActor->GetReliquary().IsExitOpen() || StageActor->GetReliquary().IsExitTunnelSpawned() ||
			StageActor->GetShatteredCount() != 1 || UERRunSubsystem::Get(World)->GetHaste() != 1)
		{
			Fail(TEXT("Reset leaked room state, exit state or removed player build"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary revisit PASS dormant drop, pickup, reset, build and beacons preserved"));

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

		// Cosmos 核心关卡：Esc 复用 Hall 的标题/暂停前端；继续游戏与开始新游戏等价，都恢复玩家 HUD 输入。
		if (AOrbitalPlayerController* OrbPC = Cast<AOrbitalPlayerController>(PC))
		{
			if (GM->IsFrontEndOpen() || GM->GetFrontEndScreen() || GM->IsFrontEndPaused() || UGameplayStatics::IsGamePaused(World))
			{
				Fail(TEXT("Cosmos front-end unexpectedly open before the Esc pause check"));
				return;
			}
			GM->HandleEscapeRequest(OrbPC);
			UERHallHUD* Front = GM->GetFrontEndScreen();
			if (!GM->IsFrontEndOpen() || !GM->IsFrontEndPaused() || GM->IsEntered() || !Front || !Front->IsInViewport()
				|| !Front->IsLayerFrontEndMode() || Front->GetVisibility() != ESlateVisibility::Visible
				|| !UGameplayStatics::IsGamePaused(World) || !OrbPC->bShowMouseCursor)
			{
				Fail(TEXT("Esc did not open the Cosmos pause front-end"));
				return;
			}
			Front->ClickContinueEntry();
			if (GM->IsFrontEndOpen() || GM->IsFrontEndPaused() || !GM->IsEntered() || UGameplayStatics::IsGamePaused(World)
				|| Front->GetVisibility() != ESlateVisibility::Collapsed || OrbPC->bShowMouseCursor
				|| OrbPC->IsMoveInputIgnored() || OrbPC->IsLookInputIgnored())
			{
				Fail(TEXT("Continue entry did not resume Cosmos gameplay and HUD input"));
				return;
			}
			GM->HandleEscapeRequest(OrbPC);
			if (!GM->IsFrontEndOpen() || !GM->IsFrontEndPaused() || !UGameplayStatics::IsGamePaused(World))
			{
				Fail(TEXT("Second Esc did not reopen the Cosmos pause front-end"));
				return;
			}
			GM->GetFrontEndScreen()->ClickNewGameEntry();
			if (GM->IsFrontEndOpen() || !GM->IsEntered() || UGameplayStatics::IsGamePaused(World) || OrbPC->bShowMouseCursor
				|| OrbPC->IsMoveInputIgnored() || OrbPC->IsLookInputIgnored())
			{
				Fail(TEXT("New Game entry did not resume Cosmos gameplay and HUD input"));
				return;
			}
			GM->HandleEscapeRequest(OrbPC);
			GM->HandleEscapeRequest(OrbPC);
			if (GM->IsFrontEndOpen() || !GM->IsEntered() || UGameplayStatics::IsGamePaused(World))
			{
				Fail(TEXT("Esc inside the pause front-end did not resume Cosmos gameplay"));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Cosmos Hall front-end pause/resume PASS (Continue == New Game == enter HUD)"));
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
