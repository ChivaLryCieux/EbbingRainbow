#include "Campaign/Tests/ERSmokeDriverSubsystem.h"

#if !UE_BUILD_SHIPPING
#include "Orbital/Tests/OrbitalShadowBench.h"
#include "Campaign/Combat/ERCombatVFX.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"
#include "NiagaraDataSetAccessor.h"
#include "NiagaraEmitterInstance.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemInstanceController.h"
#include "Campaign/Combat/ERHealthComponent.h"
#include "Campaign/Progression/ERInventorySubsystem.h"
#include "Campaign/World/ERItemPickup.h"
#include "Campaign/Combat/ERProjectilePoolSubsystem.h"
#include "Sanctum/Encounter/SanctumEncounter.h"
#include "Campaign/Progression/ERRunSubsystem.h"
#include "Camera/CameraComponent.h"
#include "Core/ERLog.h"
#include "Engine/World.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PostProcessVolume.h"
#include "EngineUtils.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PostProcessComponent.h"
#include "Orbital/Oasis/OrbitalOasisAtmosphere.h"
#include "Components/LocalFogVolumeComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/InstancedSkinnedMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/Material.h"
#include "ProceduralMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Orbital/Player/OrbitalCharacter.h"
#include "Orbital/Caldera/OrbitalCalderaFracture.h"
#include "Orbital/Caldera/OrbitalCalderaRift.h"
#include "Orbital/Caldera/OrbitalCalderaShifter.h"
#include "Orbital/Player/OrbitalSeismicBomb.h"
#include "Orbital/Framework/OrbitalDetailGrid.h"
#include "Orbital/Glacier/OrbitalDustRing.h"
#include "Orbital/Glacier/OrbitalGlacierAtmosphere.h"
#include "Orbital/Glacier/OrbitalGlacierSite.h"
#include "Misc/CommandLine.h"
#include "Orbital/Mode/OrbitalGameMode.h"
#include "Orbital/Framework/OrbitalGravitySubsystem.h"
#include "Orbital/Framework/OrbitalGravityZone.h"
#include "Orbital/Oasis/OrbitalHabitat.h"
#include "Orbital/Player/OrbitalJetpackComponent.h"
#include "Orbital/Structures/OrbitalMonolithCube.h"
#include "Orbital/Oasis/OrbitalOasisHall.h"
#include "Orbital/Oasis/OrbitalOasisGameplay.h"
#include "Orbital/Structures/OrbitalPillarLinks.h"
#include "Kismet/GameplayStatics.h"
#include "Orbital/Oasis/OrbitalMeadowStreamer.h"
#include "Orbital/Player/OrbitalPlayerMovementComponent.h"
#include "Orbital/Player/OrbitalPlayerController.h"
#include "Orbital/Framework/OrbitalReferenceFrameComponent.h"
#include "Orbital/World/OrbitalSceneBuilder.h"
#include "Orbital/Player/OrbitalSkiff.h"
#include "Orbital/Player/OrbitalSkiffTrail.h"
#include "Orbital/World/OrbitalSolarSystem.h"
#include "Orbital/World/OrbitalTerrainMesh.h"
#include "Sanctum/Combat/SanctumEnemy.h"
#include "Campaign/Progression/ERRelicDrop.h"
#include "Sanctum/Combat/SanctumRifle.h"
#include "UI/FrontEnd/ERHallHUD.h"

#include "Orbital/Tests/OrbitalSmokeInternal.h"

using namespace ER::OrbitalSmoke;

namespace
{
	// Exercise a live shot at a pillar. Only the muzzle should retain the
	// shooter's relative velocity while both origins travel with the habitat.
	struct FOrbitSparkProbe
	{
		TWeakObjectPtr<UNiagaraComponent> Component;
		FVector LocalStart = FVector::ZeroVector;
		FVector WorldStart = FVector::ZeroVector;
		FVector LocalVelocity = FVector::ZeroVector;
		FVector PreviousLocal = FVector::ZeroVector;
		double Drift = 0., Travel = 0.;
		int32 Samples = 0, Spawned = 0;

		void Sample(USceneComponent* Host, FName System)
		{
			if (Samples >= 6 && Spawned > 0) return;
			if (!Samples)
			{
				for (USceneComponent* Child : Host->GetAttachChildren())
				{
					auto* FX = Cast<UNiagaraComponent>(Child);
					if (!FX || !FX->GetAsset() || FX->GetAsset()->GetFName() != System) continue;
					Component = FX;
					WorldStart = FX->GetComponentLocation();
					LocalStart = Host->GetComponentTransform().InverseTransformPosition(WorldStart);
					break;
				}
			}
			auto* FX = Component.Get();
			if (!FX || !FX->IsActive() || FX->GetAttachParent() != Host) return;
			auto Controller = FX->GetSystemInstanceController();
			if (!Controller || !Controller->IsValid()) return;
			Controller->WaitForConcurrentTickAndFinalize();
			if (!Controller->IsValid()) return;
			for (const auto& Emitter : Controller->GetSystemInstance_Unsafe()->GetEmitters())
			{
				if (Emitter->GetSimTarget() == ENiagaraSimTarget::GPUComputeSim && Emitter->IsLocalSpace())
					Spawned = FMath::Max(Spawned, Emitter->GetTotalSpawnedParticles());
			}
			const FVector Here = FX->GetComponentLocation();
			Travel = FMath::Max(Travel, FVector::Dist(Here, WorldStart));
			const FVector Local = Host->GetComponentTransform().InverseTransformPosition(Here);
			const FVector Step = LocalVelocity * Host->GetWorld()->GetDeltaSeconds();
			// The two world subsystems may tick in either order. The first interval
			// can straddle the launch-frame skip. All later intervals must advance.
			if (Samples == 1)
			{
				Drift = FMath::Min(FVector::Dist(Local, LocalStart), FVector::Dist(Local, LocalStart + Step));
			}
			else if (Samples >= 2)
			{
				Drift += FVector::Dist(Local, PreviousLocal + Step);
			}
			PreviousLocal = Local;
			++Samples;
		}
		bool Passed() const { return Samples >= 6 && Spawned > 0 && Travel > 10. && Drift < .1; }
	};

	FOrbitSparkProbe GMuzzleProbe, GImpactProbe;

	bool CheckCameraMode(APlayerController& PC, AOrbitalCharacter& Hero, bool bExpected)
	{
		const auto* Controller = Cast<AOrbitalPlayerController>(&PC);
		const auto* Arms = Hero.GetFirstPersonMesh();
		auto* Rifle = Hero.GetSanctumRifle();
		const auto* Gun = Rifle ? Cast<UStaticMeshComponent>(Rifle->GetDefaultSubobjectByName(TEXT("RifleFirstPersonMesh"))) : nullptr;
		if (!Controller || Controller->IsCameraModeActive() != bExpected || !Arms || !Gun) return false;

		TSet<FPrimitiveComponentId> Hidden;
		PC.BuildHiddenComponentList(Hero.GetPawnViewLocation(), Hidden);
		return Hidden.Contains(Arms->GetPrimitiveSceneId()) == bExpected
			&& Hidden.Contains(Gun->GetPrimitiveSceneId()) == bExpected
			&& !Hidden.Contains(Hero.GetMesh()->GetPrimitiveSceneId());
	}

	bool CheckGreenwayLinks(UOrbitalPillarLinks& Links, const FOrbitalOasisTrial& Trial)
	{
		using namespace OrbitalOasisLayout;
		if (!Links.IsRegistered() || Links.GetOverheadEdgeCount() != 15 || Links.GetTotalEdgeCount() != 27) return false;
		auto* FX = Cast<UNiagaraComponent>(Links.GetChildComponent(0));
		if (!FX || !FX->IsRegistered() || !FX->GetAsset() || FX->GetAsset()->GetFName() != TEXT("NS_Zipline")
			|| FX->GetCollisionEnabled() != ECollisionEnabled::NoCollision) return false;
		using FArrays = UNiagaraDataInterfaceArrayFunctionLibrary;
		const auto Centers = FArrays::GetNiagaraArrayPosition(FX, TEXT("User.Centers"));
		const auto Axes = FArrays::GetNiagaraArrayVector(FX, TEXT("User.Axes"));
		if (Centers.Num() != 27 || Axes.Num() != 27) return false;

		struct FTipEntry
		{
			const UStaticMeshComponent* Tip = nullptr;
			double LocalX = 0.0;
		};
		const FTransform& LinksT = Links.GetComponentTransform();
		TArray<FTipEntry> Buckets[NumStrips];
		for (const auto& WeakPillar : Trial.GetPillars())
		{
			const AOrbitalEnergyPillar* Pillar = WeakPillar.Get();
			if (!IsValid(Pillar)) return false;
			const int32 S = Pillar->GetStripIndex();
			const UStaticMeshComponent* Tip = Pillar->GetEmitterTetra();
			if (S < 0 || S >= NumStrips || !Tip) return false;
			Buckets[S].Add({ Tip, LinksT.InverseTransformPosition(Tip->GetComponentLocation()).X });
		}

		for (auto& Bucket : Buckets)
		{
			if (Bucket.Num() != PillarsPerStrip) return false;
			Bucket.Sort([](const FTipEntry& A, const FTipEntry& B) { return A.LocalX < B.LocalX; });
		}

		TSet<int32> Pairs;
		for (int32 I = 0; I < Links.GetTotalEdgeCount(); ++I)
		{
			FVector A, B;
			int32 From, To;
			bool bStem;
			if (!Links.GetEdgeEndpointsLocal(I, A, B, From, To, bStem)) return false;
			const FVector Half = Axes[I] * .5;
			if (!A.Equals(Centers[I] - Half, .1) || !B.Equals(Centers[I] + Half, .1) || Axes[I].IsNearlyZero()) return false;
			if (bStem)
			{
				const int32 Tip = I - Links.GetOverheadEdgeCount();
				if (Tip < 0 || To != Tip || From != Tip + PillarCount) return false;
				const auto* Tetra = Buckets[Tip / PillarsPerStrip][Tip % PillarsPerStrip].Tip;
				if (!LinksT.TransformPosition(A).Equals(Tetra->GetComponentLocation(), 2.0)) return false;
				continue;
			}
			if (From < 0 || To < 0 || From == To || From >= PillarCount || To >= PillarCount) return false;
			const int32 Key = FMath::Min(From, To) * PillarCount + FMath::Max(From, To);
			if (Pairs.Contains(Key)) return false;
			Pairs.Add(Key);
		}
		if (Pairs.Num() != 15) return false;

		auto HasEdge = [&Pairs](int32 A, int32 B)
		{
			const int32 Key = FMath::Min(A, B) * PillarCount + FMath::Max(A, B);
			return Pairs.Contains(Key);
		};
		// 9 intra-strip nearest-neighbor chain edges (3 per strip).
		for (int32 S = 0; S < NumStrips; ++S)
		{
			const int32 B = S * PillarsPerStrip;
			if (!HasEdge(B + 0, B + 1) || !HasEdge(B + 1, B + 2) || !HasEdge(B + 2, B + 3)) return false;
		}
		// 6 cross-strip endpoint triangle edges (-X and +X).
		if (!HasEdge(0, 4) || !HasEdge(4, 8) || !HasEdge(0, 8)) return false;
		if (!HasEdge(3, 7) || !HasEdge(7, 11) || !HasEdge(3, 11)) return false;
		return true;
	}

	// Inspect the actual simulation after multiple loop periods, catching repeated
	// bursts, dead particles and random array selection even if the inputs are valid.
	bool CheckZiplineParticles(UOrbitalPillarLinks& Links)
	{
		auto* FX = Cast<UNiagaraComponent>(Links.GetChildComponent(0));
		if (!FX || !FX->IsActive())
		{
			UE_LOG(LogERWFC, Warning, TEXT("[Orbital] Zipline FX inactive"));
			return false;
		}
		auto Controller = FX->GetSystemInstanceController();
		if (!Controller || !Controller->IsValid()) return false;
		Controller->WaitForConcurrentTickAndFinalize();
		if (!Controller->IsValid()) return false;
		const auto& Emitters = Controller->GetSystemInstance_Unsafe()->GetEmitters();
		if (Emitters.Num() != 1) return false;
		const auto& Emitter = Emitters[0];
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Zipline emitter local=%d live=%d spawned=%d"),
			Emitter->IsLocalSpace(), Emitter->GetNumParticles(), Emitter->GetTotalSpawnedParticles());
		if (!Emitter->IsLocalSpace() || Emitter->GetSimTarget() != ENiagaraSimTarget::CPUSim
			|| Emitter->GetNumParticles() != 27 || Emitter->GetTotalSpawnedParticles() != 27) return false;
		const auto& Data = Emitter->GetParticleData();
		const auto Centers = FNiagaraDataSetAccessor<FNiagaraPosition>::CreateReader(Data, TEXT("Position"));
		const auto Axes = FNiagaraDataSetAccessor<FVector3f>::CreateReader(Data, TEXT("SpriteAlignment"));
		const auto Sizes = FNiagaraDataSetAccessor<FVector2f>::CreateReader(Data, TEXT("SpriteSize"));
		if (!Centers.IsValid() || !Axes.IsValid() || !Sizes.IsValid())
		{
			UE_LOG(LogERWFC, Warning, TEXT("[Orbital] Zipline particle attributes position=%d alignment=%d size=%d"),
				Centers.IsValid(), Axes.IsValid(), Sizes.IsValid());
			return false;
		}
		for (int32 I = 0; I < Links.GetTotalEdgeCount(); ++I)
		{
			FVector A, B;
			int32 From, To;
			bool bStem;
			if (!Links.GetEdgeEndpointsLocal(I, A, B, From, To, bStem)) return false;
			const FVector Center(Centers.Get(I));
			if (Sizes.Get(I).X <= 0.f || Sizes.Get(I).Y <= 0.f) return false;
			const FVector Half = FVector(Axes.Get(I)).GetSafeNormal() * (.5 * Sizes.Get(I).Y);
			// The emitter can be one update behind the moving tip.
			if (!A.Equals(Center - Half, bStem ? 3. : .1) || !B.Equals(Center + Half, .1))
			{
				UE_LOG(LogERWFC, Warning, TEXT("[Orbital] Zipline edge %d expected %s to %s, particle %s to %s"),
					I, *A.ToString(), *B.ToString(), *(Center - Half).ToString(), *(Center + Half).ToString());
				return false;
			}
		}
		return true;
	}

	TArray<FVector> GSmokeInitBodyPos;
	FVector GSmokeInitHeroRelOasis = FVector::ZeroVector;
	bool GHallStart = false;
	FVector GFrontEndMoveStart = FVector::ZeroVector;
	FVector GSmokeInitCamRelOasis = FVector::ZeroVector;
	FVector GSmokeInitHeroRelCaldera = FVector::ZeroVector;
	TWeakObjectPtr<UInstancedSkinnedMeshComponent> GSmokeMeadowTreeComponent;
	FPrimitiveInstanceId GSmokeMeadowTreeId;
	FVector GSmokeInitMeadowTreeRelOasis = FVector::ZeroVector;
	FTransform GSkiffStart;
	FVector GFreeFlightForward;
	float GSkiffFuel = 0.f;
	FVector GJumpStartLocal = FVector::ZeroVector;
	FVector GJumpStartCamLocal = FVector::ZeroVector;
	double GJumpMaxAirDrift = 0.0;
	bool bJumpSawAirborne = false;

}

void UERSmokeDriverSubsystem::TickOrbitalSmoke(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	AOrbitalGameMode* GM = World ? World->GetAuthGameMode<AOrbitalGameMode>() : nullptr;
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	AOrbitalCharacter* Hero = PC ? Cast<AOrbitalCharacter>(PC->GetPawn()) : nullptr;
	UOrbitalPlayerMovementComponent* Move = Hero ? Hero->GetPlayerMovement() : nullptr;
	AOrbitalStageActor* StageActor = GM ? GM->GetStageActor() : nullptr;
	if (FParse::Param(FCommandLine::Get(), TEXT("SolarShadowBench")))
	{
		if (PC && StageActor && OrbitalShadowBench::Step(*PC, *StageActor))
		{
			bOrbitalSmokeActive = false;
			UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, true);
		}
		return;
	}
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

	if (FParse::Param(FCommandLine::Get(), TEXT("SatelliteTest")))
	{
		if (SmokePhaseTime < .5f) return;
		const auto* Sat = StageActor ? StageActor->FindBodyByKind(EOrbitalBodyKind::Satellite) : nullptr;
		const auto* Oasis = StageActor ? StageActor->FindBodyByKind(EOrbitalBodyKind::BarrelStation) : nullptr;
		if (!Sat || !Oasis || !Sat->Pivot.IsValid() || !Sat->PrimaryZone.IsValid()) return Fail(TEXT("Satellite missing"));
		const FTransform T = Sat->CurrTransform;
		const FVector G = (T.GetLocation()-Oasis->CurrTransform.GetLocation()).GetSafeNormal();
		auto* Field = Sat->PrimaryZone.Get();
		if ((G | Field->GetWorldGravityDirection()) < .999999 || !T.Equals(Sat->Pivot->GetActorTransform(),.001)
			|| Field->ContainsWorldPoint(T.TransformPosition({-1300.,0.,0.}))
			|| Field->ContainsWorldPoint(T.TransformPosition({0.,530.,530.})))
			return Fail(TEXT("Satellite gravity or frame mismatch"));

		if (SmokePhase == 0)
		{
			auto* FX = Sat->Pivot->FindComponentByClass<UNiagaraComponent>();
			using FArrays = UNiagaraDataInterfaceArrayFunctionLibrary;
			if (!FX || !FX->GetAsset() || FX->GetAsset()->GetFName()!=TEXT("NS_Zipline")
				|| FArrays::GetNiagaraArrayPosition(FX,TEXT("User.Centers")).Num()!=2
				|| FArrays::GetNiagaraArrayVector(FX,TEXT("User.Axes")).Num()!=2)
				return Fail(TEXT("Missing solar charging beams"));
			FCollisionQueryParams Params(SCENE_QUERY_STAT(SatelliteGlass),false,Hero);
			for (int32 I=0; I<10; ++I)
			{
				const double A = I*UE_DOUBLE_PI/4.;
				const double C = (I%2 ? 420. : 230.) + (I%4<2 ? -55. : 55.);
				// Offset from shared triangle edges so the line trace samples the pane interior.
				const FVector P = I<8 ? FVector(C+7.,0.,0.) : FVector(0.,11.,460.);
				const FVector D = I<8 ? FVector(0.,FMath::Cos(A),FMath::Sin(A)) : FVector(I==8 ? -1. : 1.,0.,0.);
				FHitResult Hit;
				if (!World->LineTraceSingleByChannel(Hit,T.TransformPosition(P),T.TransformPosition(P+D*1400.),ECC_Pawn,Params)
					|| !Hit.GetComponent() || !Hit.GetComponent()->ComponentHasTag(TEXT("SatelliteGlass")))
					return Fail(FString::Printf(TEXT("Satellite porthole %d hit %s at %.1f cm"),I,*GetNameSafe(Hit.GetComponent()),Hit.Distance));
				// Trace back from space as well. A new overhang or a panel in the
				// line of sight would pass the interior-only collision check.
				FHitResult Exterior;
				if (!World->LineTraceSingleByChannel(Exterior,T.TransformPosition(P+D*2200.),T.TransformPosition(P),ECC_Pawn,Params)
					|| Exterior.GetComponent()!=Hit.GetComponent())
					return Fail(FString::Printf(TEXT("Satellite exterior obstructs porthole %d: %s"),I,*GetNameSafe(Exterior.GetComponent())));
			}
			// Check clearance with a full standing capsule along the central
			// route and behind the screens, including all eight corner bisectors.
			for (int32 I=0; I<16; ++I)
			{
				const double A = I*UE_DOUBLE_PI/8.;
				const FVector Down(0.,FMath::Cos(A),FMath::Sin(A));
				const FQuat Rotation = FRotationMatrix::MakeFromXZ(T.GetUnitAxis(EAxis::X),-T.TransformVector(Down)).ToQuat();
				for (double R : {0.,493.})
				{
					const FVector From = T.TransformPosition(Down*R-FVector(670.,0.,0.));
					const FVector To = T.TransformPosition(Down*R+FVector(733.,0.,0.));
					FHitResult Hit;
					if (World->SweepSingleByChannel(Hit,From,To,Rotation,ECC_Pawn,FCollisionShape::MakeCapsule(37.f,100.f),Params))
						return Fail(FString::Printf(TEXT("Satellite passage %d radius %.0f blocked by %s"),I,R,*GetNameSafe(Hit.GetComponent())));
				}
			}
			// Verify the complete indicator is readable straight through the entrance.
			for (int32 I=0; I<24; ++I)
			{
				const double A = I*UE_DOUBLE_TWO_PI/24.;
				if (World->LineTraceTestByChannel(T.TransformPosition({-960.,0.,0.}),
					T.TransformPosition({1077.,230.*FMath::Cos(A),230.*FMath::Sin(A)}),ECC_Pawn,Params))
					return Fail(TEXT("Satellite indicator hidden at entrance"));
			}
			int32 Shafts = 0, LightMeshes = 0;
			TInlineComponentArray<USpotLightComponent*> Lamps(Sat->Pivot.Get());
			for (const auto* Lamp : Lamps)
			{
				if (!Lamp->ComponentHasTag(TEXT("SatelliteShaft")) || !Lamp->CastShadows) continue;
				FHitResult Lit;
				const FVector Start = Lamp->GetComponentLocation();
				if (!World->LineTraceSingleByChannel(Lit,Start,Start+Lamp->GetForwardVector()*1800.,ECC_Pawn,Params)
					|| !Lit.GetComponent() || Lit.Distance<250.f || !(Lit.GetComponent()->ComponentHasTag(TEXT("SatelliteScreens"))
					|| Lit.GetComponent()->ComponentHasTag(TEXT("SatelliteCabin"))))
					return Fail(TEXT("Satellite daylight misses concrete"));
				++Shafts;
			}
			TInlineComponentArray<UProceduralMeshComponent*> LightSurfaces(Sat->Pivot.Get());
			for (auto* Part : LightSurfaces)
			{
				if (!Part->ComponentHasTag(TEXT("SatelliteRays")) && !Part->ComponentHasTag(TEXT("SatelliteSunPatches"))) continue;
				if (Part->IsCollisionEnabled() || !Part->GetMaterial(0) || !Part->GetProcMeshSection(0)
					|| Part->GetProcMeshSection(0)->ProcIndexBuffer.IsEmpty()) return Fail(TEXT("Satellite shaft geometry invalid"));
				++LightMeshes;
			}
			if (Shafts!=3 || LightMeshes!=2) return Fail(TEXT("Satellite light assembly incomplete"));
			UE_LOG(LogERWFC,Log,TEXT("[Orbital] Satellite interior PASS (32 capsule sweeps, ring sight, 3 shafts)"));
			Hero->GetReferenceFrameComponent()->ResetPose(T.GetRotation());
			Hero->SetActorLocationAndRotation(T.TransformPosition({-1790.,0.,0.}),T.GetRotation(),false,nullptr,ETeleportType::TeleportPhysics);
			Hero->RefreshOrbitalFrameAfterTeleport();
			if (!Hero->IsInZeroG() || Hero->GetReferenceBodyIndex()!=Sat->BodyIndex) return Fail(TEXT("Hatch approach frame"));
			Move->Velocity = T.GetUnitAxis(EAxis::X)*900.;
			SmokePhase = 1;
			SmokePhaseTime = 0.f;
			return;
		}
		if (SmokePhase == 1 && Hero->IsInZeroG())
		{
			if (SmokePhaseTime > 3.f) return Fail(TEXT("Pawn blocked in hatch"));
			Move->Velocity = T.GetUnitAxis(EAxis::X)*900.;
			return;
		}
		if (SmokePhaseTime < 3.5f) return;
		const FVector Local = T.InverseTransformPosition(Hero->GetActorLocation());
		UE_LOG(LogERWFC,Log,TEXT("[Orbital] Satellite orientation %d at %s velocity=%s down=%s altitude=%.1f"),
			SmokePhase,*Local.ToString(),*T.InverseTransformVector(Move->Velocity).ToString(),
			*T.InverseTransformVector(G).ToString(),Hero->GetActiveSurfaceAltitude());
		if (Hero->GetActiveZone()!=Field || Hero->GetReferenceBodyIndex()!=Sat->BodyIndex
			|| !Hero->IsReferenceCoRotating() || !Move->IsMovingOnGround() || (Hero->GetActiveGravityDir()|G)<.999
			|| FMath::Abs(Local.X)>1050.)
			return Fail(FString::Printf(TEXT("Satellite landing %s ground=%d"),*Local.ToString(),Move->IsMovingOnGround()));
		auto* Bead = Sat->Pivot->FindComponentByClass<UStaticMeshComponent>();
		if (!Bead || !Bead->ComponentHasTag(TEXT("SatelliteBall"))) return Fail(TEXT("Missing satellite ball"));
		const FVector B = Bead->GetRelativeLocation()*FVector(0.,1.,1.);
		if (FMath::Abs(B.Size()-230.)>.1 || (T.TransformVector(B.GetSafeNormal())|G)<.99)
			return Fail(FString::Printf(TEXT("Gravity bead mismatch %s"),*B.ToString()));
		if (SmokePhase==2 && Local.Y > -360.) return Fail(FString::Printf(TEXT("New wall did not become the floor: %s down=%s time=%.2f"),
			*Local.ToString(), *T.InverseTransformVector(G).ToString(), StageActor->GetSolarSimTime()));
		if (SmokePhase<9)
		{
			// First repeat the abrupt quarter turn, then visit every other facet.
			// Keep the same pawn and its velocity through the changes of frame.
			StageActor->SetSmokeSolarSimTime(StageActor->GetSolarSimTime()+(SmokePhase==1 ? 90. : 45.));
			++SmokePhase;
			SmokePhaseTime = 0.f;
			return;
		}
		if (SmokePhase==9)
		{
			// Settle against the entry screen with gravity aimed along its normal.
			StageActor->SetSmokeSolarSimTime(108.);
			SmokePhase = 10;
			SmokePhaseTime = 0.f;
			Hero->SetActorLocation(T.TransformPosition({-620.,0.,0.}),false,nullptr,ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			Hero->RefreshOrbitalFrameAfterTeleport();
			return;
		}
		const auto* Floor = Move->CurrentFloor.HitResult.GetComponent();
		if (!Floor || !Floor->ComponentHasTag(TEXT("SatelliteScreens")) || Hero->GetActiveSurfaceAltitude()>125.f)
			return Fail(FString::Printf(TEXT("Satellite screen landing invalid: %s height %.1f"),*Local.ToString(),Hero->GetActiveSurfaceAltitude()));
		UE_LOG(LogERWFC,Log,TEXT("[Orbital] Satellite floors PASS (8 orientations, sloped wall landing)"));
		if (FParse::Param(FCommandLine::Get(),TEXT("RenderVFX")))
		{
			auto* FX = Sat->Pivot->FindComponentByClass<UNiagaraComponent>();
			auto Controller = FX->GetSystemInstanceController();
			if (!Controller || !Controller->IsValid()) return Fail(TEXT("Satellite FX inactive"));
			Controller->WaitForConcurrentTickAndFinalize();
			const auto& Emitters = Controller->GetSystemInstance_Unsafe()->GetEmitters();
			if (Emitters.Num()!=1 || !Emitters[0]->IsLocalSpace() || Emitters[0]->GetNumParticles()!=2)
				return Fail(TEXT("Satellite Niagara burst count"));
			UE_LOG(LogERWFC,Log,TEXT("[Orbital] Satellite Niagara PASS (2 live local sprites)"));
		}
		UE_LOG(LogERWFC,Log,TEXT("[Orbital] Satellite PASS (hatch, 10 panes from both sides, co-moving floor, quarter orbit, bead)"));
		bOrbitalSmokeActive = false;
		UKismetSystemLibrary::QuitGame(World,PC,EQuitPreference::Quit,true);
		return;
	}

	// Dedicated Oasis gameplay loop: sealed door, Skiff repair gate, 12 energy pillars + 15s defense,
	// stick drone 20% MechanicalPart drops, Orrery Boss phase (lift/spin/laser/6 deactivated pillars/half-HP lock),
	// instant Boss-phase reactivation, Boss defeat -> return to rest + gold + slow spin + door open + spawn stop.
	if (FParse::Param(FCommandLine::Get(), TEXT("OasisGameplayTest")))
	{
		if (SmokePhase == 0 && SmokePhaseTime < .4f) return;
		if (SmokePhaseTime > 20.f)
		{
			Fail(FString::Printf(TEXT("OasisGameplayTest timeout phase=%d"), SmokePhase));
			return;
		}
		const auto* OasisBody = StageActor ? StageActor->FindBodyByKind(EOrbitalBodyKind::BarrelStation) : nullptr;
		FOrbitalOasisTrial& Trial = StageActor->GetOasisTrialMutable();
		AOrbitalOasisDoor* Door = Trial.GetDoor();
		AOrbitalOasisBoss* Boss = Trial.GetBoss();
		UERInventorySubsystem* Inv = UERInventorySubsystem::Get(World);
		if (!OasisBody || !Door || !Boss || !Ship || !Inv)
		{
			Fail(TEXT("Missing Oasis gameplay actors or Inventory subsystem"));
			return;
		}
		const FTransform HullT = OasisBody->CurrTransform;
		const FVector Mouth = HullT.TransformPosition({-109000., 0., 0.});
		const FVector Inside = HullT.TransformPosition({-76500., 0., 0.});

		if (SmokePhase == 0)
		{
			// 1. Verify initial sealed door, 12 pillars (4 per strip), dormant Boss, unrepaired Skiff
			if (Trial.GetTotalPillarCount() != 12 || Trial.GetActivatedPillarCount() != 0 || Door->IsDoorOpen() || Boss->GetBossState() != EOasisBossState::Dormant)
			{
				Fail(FString::Printf(TEXT("Bad initial Oasis state pillars=%d active=%d doorOpen=%d bossState=%d"),
					Trial.GetTotalPillarCount(), Trial.GetActivatedPillarCount(), Door->IsDoorOpen() ? 1 : 0, int32(Boss->GetBossState())));
				return;
			}
			int32 PerStrip[3] = {0, 0, 0};
			for (const auto& WeakP : Trial.GetPillars())
			{
				const AOrbitalEnergyPillar* P = WeakP.Get();
				if (!IsValid(P) || P->GetPillarState() != EOasisPillarState::Inactive)
				{
					Fail(TEXT("Expected all 12 pillars Inactive initially"));
					return;
				}
				PerStrip[FMath::Clamp(P->GetStripIndex(), 0, 2)]++;
			}
			if (PerStrip[0] != 4 || PerStrip[1] != 4 || PerStrip[2] != 4)
			{
				Fail(FString::Printf(TEXT("Expected 4 pillars per strip, got %d/%d/%d"), PerStrip[0], PerStrip[1], PerStrip[2]));
				return;
			}
			TInlineComponentArray<UOrbitalPillarLinks*> Networks(OasisBody->Pivot.Get());
			if (Networks.Num() != 1 || !CheckGreenwayLinks(*Networks[0], Trial))
			{
				Fail(FString::Printf(TEXT("Invalid unified greenway pillar links networks=%d"), Networks.Num()));
				return;
			}
			const AOrbitalHabitat* Hab = Cast<AOrbitalHabitat>(OasisBody->PrimaryActor.Get());
			const AOrbitalOasisHall* Hall = Hab ? Hab->HallBase.Get() : nullptr;
			auto CheckSitesUniformAndClear = [&](const TArray<FOasisPillarSite>& Sites, FString& OutErr) -> bool
			{
				if (Sites.Num() != OrbitalOasisLayout::PillarCount)
				{
					OutErr = FString::Printf(TEXT("Expected 12 sites, got %d"), Sites.Num());
					return false;
				}
				TArray<FOasisPillarSite> ByStrip[OrbitalOasisLayout::NumStrips];
				for (const FOasisPillarSite& S : Sites)
				{
					if (!OrbitalOasisLayout::IsClearOfOasisBuildings(S.Strip, S.XMeters, S.YMeters, 0.0, Hall))
					{
						OutErr = FString::Printf(TEXT("Site strip=%d (%.1f, %.1f) overlaps building"), S.Strip, S.XMeters, S.YMeters);
						return false;
					}
					ByStrip[S.Strip].Add(S);
				}
				for (int32 S = 0; S < OrbitalOasisLayout::NumStrips; ++S)
				{
					if (ByStrip[S].Num() != OrbitalOasisLayout::PillarsPerStrip)
					{
						OutErr = FString::Printf(TEXT("Strip %d has %d sites"), S, ByStrip[S].Num());
						return false;
					}
					ByStrip[S].Sort([](const FOasisPillarSite& A, const FOasisPillarSite& B) { return A.XMeters < B.XMeters; });
					const double D01 = FVector2D::Distance(FVector2D(ByStrip[S][1].XMeters, ByStrip[S][1].YMeters), FVector2D(ByStrip[S][0].XMeters, ByStrip[S][0].YMeters));
					const double D12 = FVector2D::Distance(FVector2D(ByStrip[S][2].XMeters, ByStrip[S][2].YMeters), FVector2D(ByStrip[S][1].XMeters, ByStrip[S][1].YMeters));
					const double D23 = FVector2D::Distance(FVector2D(ByStrip[S][3].XMeters, ByStrip[S][3].YMeters), FVector2D(ByStrip[S][2].XMeters, ByStrip[S][2].YMeters));
					const double MinAdj = FMath::Min3(D01, D12, D23);
					const double MaxAdj = FMath::Max3(D01, D12, D23);
					if (MinAdj < 295.0 || MaxAdj > 485.0 || (MaxAdj / FMath::Max(1.0, MinAdj)) > 1.25)
					{
						OutErr = FString::Printf(TEXT("Strip %d non-uniform spacing min=%.1f max=%.1f ratio=%.3f"),
							S, MinAdj, MaxAdj, MaxAdj / FMath::Max(1.0, MinAdj));
						return false;
					}
				}
				return true;
			};
			auto CheckBakedSitesValid = [&](const TArray<FOasisPillarSite>& Sites, FString& OutErr) -> bool
			{
				if (Sites.Num() != OrbitalOasisLayout::PillarCount)
				{
					OutErr = FString::Printf(TEXT("Expected 12 sites, got %d"), Sites.Num());
					return false;
				}
				TArray<FOasisPillarSite> ByStrip[OrbitalOasisLayout::NumStrips];
				for (const FOasisPillarSite& S : Sites)
				{
					if (S.Strip < 0 || S.Strip >= OrbitalOasisLayout::NumStrips
						|| FMath::Abs(S.XMeters) > 860.0 || FMath::Abs(S.YMeters) > 200.0)
					{
						OutErr = FString::Printf(TEXT("Baked site strip=%d (%.1f, %.1f) out of cylinder bounds"), S.Strip, S.XMeters, S.YMeters);
						return false;
					}
					ByStrip[S.Strip].Add(S);
				}
				for (int32 S = 0; S < OrbitalOasisLayout::NumStrips; ++S)
				{
					if (ByStrip[S].Num() != OrbitalOasisLayout::PillarsPerStrip)
					{
						OutErr = FString::Printf(TEXT("Strip %d has %d sites"), S, ByStrip[S].Num());
						return false;
					}
					for (int32 I = 0; I < ByStrip[S].Num(); ++I)
					{
						for (int32 J = I + 1; J < ByStrip[S].Num(); ++J)
						{
							const double D = FVector2D::Distance(
								FVector2D(ByStrip[S][I].XMeters, ByStrip[S][I].YMeters),
								FVector2D(ByStrip[S][J].XMeters, ByStrip[S][J].YMeters));
							if (D < 50.0)
							{
								OutErr = FString::Printf(TEXT("Strip %d pillars %d & %d too close (%.1fm)"), S, I, J, D);
								return false;
							}
						}
					}
				}
				return true;
			};
			if (!Trial.IsUsingPlacedPillars())
			{
				Fail(TEXT("Expected Oasis trial to bind 12 baked AOrbitalEnergyPillar actors from Lvl_Cosmos"));
				return;
			}
			FString LayoutErr;
			if (!CheckBakedSitesValid(Trial.GetActivePillarSites(), LayoutErr))
			{
				Fail(FString::Printf(TEXT("Baked pillar layout invalid: %s"), *LayoutErr));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Greenway links PASS: 12 baked actors, 15 spans (9 nearest-neighbor + 6 cross-strip ends), no collision"));
			FHitResult DoorHit;
			if (!World->SweepSingleByChannel(DoorHit, Mouth, Inside, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(200.f))
				|| DoorHit.GetActor() != Door)
			{
				Fail(FString::Printf(TEXT("Initial Oasis mouth not blocked by door (hit=%s)"), *GetNameSafe(DoorHit.GetActor())));
				return;
			}
			if (Ship->IsRepaired() || Ship->CanBoard(*Hero))
			{
				Fail(TEXT("Skiff should start unrepaired and unboardable"));
				return;
			}

			// 2. Test Skiff repair gate: 0 parts -> fail, 9 parts -> fail, 10 parts -> repair & boardable
			Hero->SetActorLocation(Ship->GetActorLocation() + Ship->GetActorUpVector() * 40.f, false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			Hero->RefreshOrbitalFrameAfterTeleport();
			if (Trial.TryRepairSkiff(*Hero, *Ship) || Ship->IsRepaired())
			{
				Fail(TEXT("Skiff repaired with 0 parts"));
				return;
			}
			int32 Rem = 0;
			Inv->AddItem(OrbitalOasisLayout::MechanicalPartItemId, 9, Rem);
			if (Trial.TryRepairSkiff(*Hero, *Ship) || Ship->IsRepaired())
			{
				Fail(TEXT("Skiff repaired with only 9 parts"));
				return;
			}
			Inv->AddItem(OrbitalOasisLayout::MechanicalPartItemId, 1, Rem);
			if (!Trial.TryRepairSkiff(*Hero, *Ship) || !Ship->IsRepaired() || Inv->GetItemCount(OrbitalOasisLayout::MechanicalPartItemId) != 0)
			{
				Fail(TEXT("Skiff repair failed with 10 parts"));
				return;
			}
			if (!Ship->CanBoard(*Hero))
			{
				Fail(TEXT("Skiff still unboardable after repair"));
				return;
			}

			// 3. Test 20% MechanicalPart drop rate sanity (500 rolls)
			int32 Drops = 0;
			for (int32 I = 0; I < 500; ++I) if (Trial.RollMechanicalPartDrop()) ++Drops;
			if (Drops < 60 || Drops > 145)
			{
				Fail(FString::Printf(TEXT("MechanicalPart drop rate out of expected 20%% band: %d/500"), Drops));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis drop rate sanity PASS (%d/500 = %.1f%%)"), Drops, float(Drops) / 5.f);

			// 4. Test Pillar 0 activation defense fail -> retry -> 15s wave spawn & complete
			AOrbitalEnergyPillar* P0 = Trial.GetPillars()[0].Get();
			Hero->SetActorLocation(P0->GetActorLocation() + P0->GetActorForwardVector() * 320.f + P0->GetActorUpVector() * 140.f,
				false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			Hero->RefreshOrbitalFrameAfterTeleport();
			if (!Trial.TryInteractPillar(*Hero, *GM) || P0->GetPillarState() != EOasisPillarState::Activating)
			{
				Fail(TEXT("Could not start Pillar 0 activation"));
				return;
			}
			int32 DefDrones = 0;
			for (const auto& D : GM->GetDrones())
			{
				if (IsValid(D) && D->GetObjectiveTarget() == P0 && D->GetKind() == EDroneKind::Concept) ++DefDrones;
			}
			if (DefDrones < 4)
			{
				Fail(FString::Printf(TEXT("Expected >=4 stick defense drones targeting Pillar 0, got %d"), DefDrones));
				return;
			}
			// Enemy projectile damages pillar integrity; dropping to 0 resets it cleanly.
			P0->ApplyEnemyProjectileDamage(OrbitalOasisLayout::PillarMaxIntegrity + 50.f);
			if (P0->GetPillarState() != EOasisPillarState::Inactive || Trial.GetActiveDefensePillar() != nullptr)
			{
				Fail(TEXT("Pillar 0 did not reset on defense failure"));
				return;
			}
			// Retry & verify Boss phase trigger after all 12 complete
			if (!Trial.TryInteractPillar(*Hero, *GM) || P0->GetPillarState() != EOasisPillarState::Activating)
			{
				Fail(TEXT("Could not retry Pillar 0 activation"));
				return;
			}
			if (FParse::Param(FCommandLine::Get(), TEXT("RenderVFX")))
			{
				GMuzzleProbe = {};
				GImpactProbe = {};
			}
			SmokePhase = 1;
			SmokePhaseTime = 0.f;
			return;
		}
		if (SmokePhase == 1)
		{
			// Let Pillar 0 hold progress advance briefly, then test full completion -> Boss awakening
			AOrbitalEnergyPillar* P0 = Trial.GetPillars()[0].Get();
			if (FParse::Param(FCommandLine::Get(), TEXT("RenderVFX")))
			{
				// Let the capsule settle after the teleport before sampling a stationary burst.
				if (SmokePhaseTime >= .4f && SmokePhaseTime - DeltaSeconds < .4f)
				{
					Hero->SetSmokeViewDirection(-P0->GetActorForwardVector());
					Hero->GetSanctumRifle()->StartFiring();
					Hero->GetSanctumRifle()->StopFiring();
				}
				auto* Host = OasisBody->Pivot->GetRootComponent();
				// A GPU system can become active after the shot. Read the launch
				// sample, not a later frame of the capsule's vertical acceleration.
				if (GMuzzleProbe.Samples == 0)
				{
					for (const auto& Pair : World->GetSubsystem<UERCombatVFX>()->Plumes)
					{
						if (!Pair.Key.IsValid() || Pair.Key->GetAttachParent() != Host) continue;
						GMuzzleProbe.LocalVelocity = Pair.Value.Velocity;
						const FVector WorldVelocity = Host->GetComponentTransform().TransformVector(Pair.Value.Velocity);
						if (WorldVelocity.Size() > 100. || (Pair.Value.LaunchFrame == GFrameCounter &&
							!WorldVelocity.Equals(Hero->GetVelocity(), .1)))
						{
							Fail(FString::Printf(TEXT("Unexpected inherited velocity plume=%s hero=%s"),
								*WorldVelocity.ToString(), *Hero->GetVelocity().ToString()));
							return;
						}
					}
				}
				GMuzzleProbe.Sample(Host, TEXT("NS_MuzzleEjecta"));
				GImpactProbe.Sample(Host, TEXT("NS_ImactSparksCharacter"));
				if (SmokePhaseTime >= 1.f)
				{
					const FString Stats = FString::Printf(TEXT("muzzle/impact frames=%d/%d sparks=%d/%d travelCm=%.2f/%.2f driftCm=%.3f/%.3f relativeSpeedCmS=%.3f"),
						GMuzzleProbe.Samples, GImpactProbe.Samples, GMuzzleProbe.Spawned, GImpactProbe.Spawned,
						GMuzzleProbe.Travel, GImpactProbe.Travel, GMuzzleProbe.Drift, GImpactProbe.Drift, GMuzzleProbe.LocalVelocity.Size());
					if (!GMuzzleProbe.Passed() || !GImpactProbe.Passed())
					{
						Fail(TEXT("Orbit sparks ") + Stats);
						return;
					}
					UE_LOG(LogERWFC, Log, TEXT("[Orbital] Orbit sparks PASS %s"), *Stats);
				}
			}
			if (SmokePhaseTime < 1.0f) return;
			if (P0->GetHoldElapsed() < 0.7f)
			{
				Fail(FString::Printf(TEXT("Pillar 0 hold timer did not advance: %.2f"), P0->GetHoldElapsed()));
				return;
			}
			// Complete pillars 0..11; the 12th automatically triggers Boss phase!
			for (int32 I = 0; I < 12; ++I)
			{
				Trial.GetPillars()[I]->ForceCompleteActivation();
			}
			if (Trial.GetPhase() != EOasisTrialPhase::Boss || Boss->GetBossState() == EOasisBossState::Dormant)
			{
				Fail(TEXT("Activating 12th pillar did not awaken Oasis Boss"));
				return;
			}
			int32 DeactPerStrip[3] = {0, 0, 0};
			int32 TotalDeact = 0;
			for (const auto& WeakP : Trial.GetPillars())
			{
				const AOrbitalEnergyPillar* P = WeakP.Get();
				if (IsValid(P) && P->GetPillarState() == EOasisPillarState::BossDeactivated)
				{
					DeactPerStrip[FMath::Clamp(P->GetStripIndex(), 0, 2)]++;
					++TotalDeact;
				}
			}
			if (TotalDeact != 6 || DeactPerStrip[0] != 2 || DeactPerStrip[1] != 2 || DeactPerStrip[2] != 2)
			{
				Fail(FString::Printf(TEXT("Expected 2 deactivated pillars per strip (6 total), got %d/%d/%d"),
					DeactPerStrip[0], DeactPerStrip[1], DeactPerStrip[2]));
				return;
			}
			// Position player in front of Boss so Boss can lift, spin up, and begin laser attack
			const FVector BossBase = Boss->GetBaseLocalLocation();
			const FVector BossView = HullT.TransformPosition(BossBase + FVector(0., 0., -8000.));
			Hero->SetActorLocation(BossView, false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			Hero->RefreshOrbitalFrameAfterTeleport();
			SmokePhase = 2;
			SmokePhaseTime = 0.f;
			return;
		}
		if (SmokePhase == 2)
		{
			if (SmokePhaseTime < 2.6f) return;
			const FVector Delta = Boss->GetCurrentLocalLocation() - Boss->GetBaseLocalLocation();
			if (Boss->GetLiftAmountCm() < 4400.f || Boss->GetSpinSpeedDegPerSec() < 45.f)
			{
				Fail(FString::Printf(TEXT("Boss did not lift/accelerate properly: lift=%.1f spin=%.1f"),
					Boss->GetLiftAmountCm(), Boss->GetSpinSpeedDegPerSec()));
				return;
			}
			if (FMath::Abs(Delta.Size() - Boss->GetLiftAmountCm()) > 2.f)
			{
				Fail(TEXT("Boss drifted laterally instead of lifting strictly along normal"));
				return;
			}
			// Half-HP shield lock test: deal 1500 dmg while 6 pillars still deactivated -> clamps to 50% (900 HP)!
			FDamageEvent DmgEv;
			Boss->TakeDamage(1500.f, DmgEv, PC, Hero);
			if (!Boss->IsShieldLocked() || FMath::Abs(Boss->GetBossHP() - Boss->GetBossMaxHP() * 0.5f) > 1.f)
			{
				Fail(FString::Printf(TEXT("Boss half-HP shield lock failed: locked=%d hp=%.1f/%.1f"),
					Boss->IsShieldLocked() ? 1 : 0, Boss->GetBossHP(), Boss->GetBossMaxHP()));
				return;
			}
			// Reactivate all 6 Boss-deactivated pillars instantaneously (ZERO wait!)
			for (const auto& WeakP : Trial.GetPillars())
			{
				const AOrbitalEnergyPillar* P = WeakP.Get();
				if (IsValid(P) && P->GetPillarState() == EOasisPillarState::BossDeactivated)
				{
					Hero->SetActorLocation(P->GetActorLocation() + P->GetActorForwardVector() * 250.f + P->GetActorUpVector() * 120.f,
						false, nullptr, ETeleportType::TeleportPhysics);
					if (!Trial.TryInteractPillar(*Hero, *GM) || P->GetPillarState() != EOasisPillarState::Active)
					{
						Fail(TEXT("Boss-deactivated pillar did not reactivate instantaneously"));
						return;
					}
				}
			}
			if (Trial.GetBossDeactivatedPillarCount() != 0)
			{
				Fail(TEXT("Boss-deactivated pillars remain after reactivation"));
				return;
			}
			// Tick once to push shield count = 0 to Boss, then finish off Boss
			SmokePhase = 3;
			SmokePhaseTime = 0.f;
			return;
		}
		if (SmokePhase == 3)
		{
			if (Boss->IsShieldLocked())
			{
				Fail(TEXT("Boss shield did not unlock after reactivating all 6 pillars"));
				return;
			}
			FDamageEvent DmgEv;
			Boss->TakeDamage(1200.f, DmgEv, PC, Hero);
			if (Boss->GetBossState() != EOasisBossState::Defeated || Trial.GetPhase() != EOasisTrialPhase::Complete
				|| !Trial.HasStoppedSpawning() || !Door->IsDoorOpen())
			{
				Fail(TEXT("Boss defeat did not complete trial, stop spawning, and open door"));
				return;
			}
			SmokePhase = 4;
			SmokePhaseTime = 0.f;
			return;
		}
		if (SmokePhase == 4)
		{
			if (SmokePhaseTime < 2.8f) return;
			if (!Door->IsFullyOpen())
			{
				Fail(FString::Printf(TEXT("Door did not finish opening: alpha=%.2f"), Door->GetOpenAlpha()));
				return;
			}
			if (World->SweepTestByChannel(Mouth, Inside, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(200.f)))
			{
				Fail(TEXT("Oasis mouth still blocked after door fully opened"));
				return;
			}
			if (Boss->GetLiftAmountCm() > 5.f || Boss->GetSpinSpeedDegPerSec() > 10.f)
			{
				Fail(FString::Printf(TEXT("Defeated Boss did not return to rest/slow spin: lift=%.1f spin=%.1f"),
					Boss->GetLiftAmountCm(), Boss->GetSpinSpeedDegPerSec()));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis gameplay PASS (door seal/open, Skiff 10-part repair, 12 pillars, 15s defense, 20%% drop, Orrery Boss lift/shield/defeat)"));
			SmokePhase = 10;
			SmokePhaseTime = 0.f;
			return;
		}
		static TWeakObjectPtr<UOrbitalPillarLinks> GZipNet;
		static int32 GZipEdge = INDEX_NONE;
		static FVector GZipStartLocal = FVector::ZeroVector;
		static FVector GZipEdgeDirLocal = FVector::ForwardVector;
		static FVector GZipDropStartLocal = FVector::ZeroVector;
		static FVector GZipDropGravDir = FVector(0.f, 0.f, -1.f);
		static float GZipDismountInitLatSpeed = 0.f;
		static bool bGZipDidDismount = false;
		static bool bGZipTestedReverse = false;
		if (SmokePhase == 10)
		{
			TInlineComponentArray<UOrbitalPillarLinks*> Nets(OasisBody->Pivot.Get());
			if (Nets.Num() != 1 || !Nets[0])
			{
				Fail(TEXT("Missing UOrbitalPillarLinks for zipline test"));
				return;
			}
			GZipNet = Nets[0];
			GZipEdge = 0;
			FVector A, B;
			int32 NodeA = INDEX_NONE, NodeB = INDEX_NONE;
			bool bIsStem = false;
			if (!GZipNet->GetEdgeEndpointsLocal(GZipEdge, A, B, NodeA, NodeB, bIsStem) || bIsStem)
			{
				Fail(TEXT("Zipline edge 0 invalid"));
				return;
			}
			const FTransform& NetT = GZipNet->GetComponentTransform();
			const FVector MidLocal = (A + B) * 0.5;
			GZipEdgeDirLocal = (B - A).GetSafeNormal();
			const FVector OutwardLocal = FVector(0.0, MidLocal.Y, MidLocal.Z).GetSafeNormal();
			const FVector StandLocal = MidLocal + OutwardLocal * 5500.0;
			const FVector StandWorld = NetT.TransformPosition(StandLocal);
			Hero->DismountZipline(false);
			Hero->SetActorLocation(StandWorld, false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			Hero->RefreshOrbitalFrameAfterTeleport();
			const FVector TargetPtWorld = NetT.TransformPosition(MidLocal + GZipEdgeDirLocal * 1200.0);
			const FVector AimDirWorld = (TargetPtWorld - Hero->GetFirstPersonCameraComponent()->GetComponentLocation()).GetSafeNormal();
			Hero->SetSmokeViewDirection(AimDirWorld);

			FOrbitalZiplineHit Hit;
			if (!Trial.FindAimedZipline(*Hero, Hit) || Hit.EdgeIndex != GZipEdge || Hit.TravelSign != 1)
			{
				Fail(FString::Printf(TEXT("FindAimedZipline +1 failed: edge=%d sign=%d dist=%.1f ang=%.2f"),
					Hit.EdgeIndex, Hit.TravelSign, Hit.DistanceCm, Hit.AimAngleDeg));
				return;
			}
			if (!GM->HandleLayerInteract(PC) || !Hero->IsRidingZipline() || Hero->GetZiplineTravelSign() != 1)
			{
				Fail(TEXT("Failed to board zipline in +1 direction via HandleLayerInteract"));
				return;
			}
			GZipStartLocal = NetT.InverseTransformPosition(Hero->GetActorLocation());
			bGZipDidDismount = false;
			bGZipTestedReverse = false;
			SmokePhase = 11;
			SmokePhaseTime = 0.f;
			return;
		}
		if (SmokePhase == 11)
		{
			UOrbitalPillarLinks* Net = GZipNet.Get();
			if (!Net)
			{
				Fail(TEXT("Zipline network lost during ride"));
				return;
			}
			if (!bGZipDidDismount)
			{
				if (SmokePhaseTime < 1.2f) return;
				if (!Hero->IsRidingZipline())
				{
					Fail(TEXT("Hero dropped off zipline unexpectedly during +1 ride"));
					return;
				}
				const FVector CurrLocal = Net->GetComponentTransform().InverseTransformPosition(Hero->GetActorLocation());
				const double AlongDelta = FVector::DotProduct(CurrLocal - GZipStartLocal, GZipEdgeDirLocal);
				const float Speed = Move->Velocity.Size();
				if (AlongDelta < 2000.0 || Speed < 4500.f)
				{
					Fail(FString::Printf(TEXT("Zipline +1 ride too slow: delta=%.1f speed=%.1f"), AlongDelta, Speed));
					return;
				}
				const FTransform& NetT = Net->GetComponentTransform();
				const FVector RailUpWorld = NetT.TransformVectorNoScale(FVector(0.0, -CurrLocal.Y, -CurrLocal.Z).GetSafeNormal()).GetSafeNormal();
				const FVector TravelDirWorld = NetT.TransformVectorNoScale(GZipEdgeDirLocal).GetSafeNormal();
				const FVector ViewUp = Hero->GetViewQuat().GetUpVector();
				const FVector ViewFwd = Hero->GetViewQuat().GetForwardVector();
				const FVector CamLoc = Hero->GetFirstPersonCameraComponent()->GetComponentLocation();
				const FVector RailAheadWorld = NetT.TransformPosition(CurrLocal + FVector(0.0, -CurrLocal.Y, -CurrLocal.Z).GetSafeNormal() * 145.0 + GZipEdgeDirLocal * 1500.0);
				const float UpDot = float(FVector::DotProduct(ViewUp, RailUpWorld));
				const float FwdDot = float(FVector::DotProduct(ViewFwd, TravelDirWorld));
				const float AboveDot = float(FVector::DotProduct((RailAheadWorld - CamLoc).GetSafeNormal(), ViewUp));
				if (UpDot < 0.90f || FwdDot < 0.85f || AboveDot <= 0.01f)
				{
					Fail(FString::Printf(TEXT("Zipline camera did not auto-align below beam: upDot=%.3f fwdDot=%.3f aboveDot=%.3f"),
						UpDot, FwdDot, AboveDot));
					return;
				}
				GZipDropStartLocal = CurrLocal;
				GZipDropGravDir = Hero->GetActiveGravityDir();
				if (!GM->HandleLayerInteract(PC) || Hero->IsRidingZipline() || (!Hero->IsInZeroG() && !Move->IsFalling()))
				{
					Fail(TEXT("Pressing F on zipline did not dismount into falling/0G"));
					return;
				}
				const FVector GravDirN = GZipDropGravDir.GetSafeNormal();
				const FVector InitLat = GravDirN.IsNearlyZero() ? Move->Velocity : (Move->Velocity - GravDirN * FVector::DotProduct(Move->Velocity, GravDirN));
				GZipDismountInitLatSpeed = float(InitLat.Size());
				if (GZipDismountInitLatSpeed < 1200.f)
				{
					Fail(FString::Printf(TEXT("Expected continuing forward inertia on dismount, got %.1f"), GZipDismountInitLatSpeed));
					return;
				}
				bGZipDidDismount = true;
				SmokePhaseTime = 0.f;
				return;
			}
			if (SmokePhaseTime < 0.55f) return;
			const FVector DroppedLocal = Net->GetComponentTransform().InverseTransformPosition(Hero->GetActorLocation());
			const FVector GravLocal = Net->GetComponentTransform().InverseTransformVectorNoScale(GZipDropGravDir).GetSafeNormal();
			const double DropCm = FVector::DotProduct(DroppedLocal - GZipDropStartLocal, GravLocal);
			if (!Hero->IsInZeroG() && DropCm < 180.0)
			{
				Fail(FString::Printf(TEXT("Hero did not drop under gravity after dismount: drop=%.1fcm"), DropCm));
				return;
			}
			const FVector GravDirN = GZipDropGravDir.GetSafeNormal();
			const FVector DecayedLat = GravDirN.IsNearlyZero() ? Move->Velocity : (Move->Velocity - GravDirN * FVector::DotProduct(Move->Velocity, GravDirN));
			const float DecayedLatSpeed = float(DecayedLat.Size());
			if (!Hero->IsInZeroG() && (DecayedLatSpeed >= GZipDismountInitLatSpeed * 0.78f || DecayedLatSpeed <= 600.f))
			{
				Fail(FString::Printf(TEXT("Zipline dismount inertia decay out of expected band: init=%.1f decayed=%.1f"),
					GZipDismountInitLatSpeed, DecayedLatSpeed));
				return;
			}
			SmokePhase = 12;
			SmokePhaseTime = 0.f;
			return;
		}
		if (SmokePhase == 12)
		{
			UOrbitalPillarLinks* Net = GZipNet.Get();
			if (!Net)
			{
				Fail(TEXT("Zipline network lost before reverse/junction check"));
				return;
			}
			FVector A, B;
			int32 NodeA = INDEX_NONE, NodeB = INDEX_NONE;
			bool bIsStem = false;
			Net->GetEdgeEndpointsLocal(GZipEdge, A, B, NodeA, NodeB, bIsStem);
			const FTransform& NetT = Net->GetComponentTransform();
			if (!bGZipTestedReverse)
			{
				const FVector MidLocal = (A + B) * 0.5;
				const FVector OutwardLocal = FVector(0.0, MidLocal.Y, MidLocal.Z).GetSafeNormal();
				const FVector StandLocal = MidLocal + OutwardLocal * 5500.0;
				Hero->SetActorLocation(NetT.TransformPosition(StandLocal), false, nullptr, ETeleportType::TeleportPhysics);
				Move->StopMovementImmediately();
				Hero->RefreshOrbitalFrameAfterTeleport();
				const FVector AimTargetWorld = NetT.TransformPosition(MidLocal - GZipEdgeDirLocal * 1200.0);
				Hero->SetSmokeViewDirection((AimTargetWorld - Hero->GetFirstPersonCameraComponent()->GetComponentLocation()).GetSafeNormal());

				FOrbitalZiplineHit Hit;
				if (!Trial.FindAimedZipline(*Hero, Hit) || Hit.EdgeIndex != GZipEdge || Hit.TravelSign != -1)
				{
					Fail(FString::Printf(TEXT("FindAimedZipline -1 failed: edge=%d sign=%d"), Hit.EdgeIndex, Hit.TravelSign));
					return;
				}
				if (!GM->HandleLayerInteract(PC) || !Hero->IsRidingZipline() || Hero->GetZiplineTravelSign() != -1)
				{
					Fail(TEXT("Failed to board zipline in -1 direction"));
					return;
				}
				// Re-stage directly at T=0.94 on Edge 0 moving +1 toward NodeB to verify seamless junction transition.
				Hero->DismountZipline(false);
				const FVector NearEndLocal = FMath::Lerp(A, B, 0.94);
				const FVector OutwardEnd = FVector(0.0, NearEndLocal.Y, NearEndLocal.Z).GetSafeNormal();
				FOrbitalZiplineHit JHit;
				JHit.Network = Net;
				JHit.EdgeIndex = GZipEdge;
				JHit.SegmentT = 0.94f;
				JHit.LocalPoint = NearEndLocal;
				JHit.WorldPoint = NetT.TransformPosition(NearEndLocal);
				JHit.TravelSign = 1;
				JHit.ChosenTravelDirLocal = GZipEdgeDirLocal;
				JHit.bIsStem = false;
				// Temporarily wait? Bypass cooldown by testing BoardZipline directly after advancing 0.3s in phase 13?
				// Easier: do junction test after 0.32s wait in SmokePhase 13!
				Hero->SetActorLocation(NetT.TransformPosition(NearEndLocal + OutwardEnd * 145.0), false, nullptr, ETeleportType::TeleportPhysics);
				Move->StopMovementImmediately();
				Hero->RefreshOrbitalFrameAfterTeleport();
				Hero->SetSmokeViewDirection(NetT.TransformVectorNoScale(GZipEdgeDirLocal).GetSafeNormal());
				bGZipTestedReverse = true;
				SmokePhase = 13;
				SmokePhaseTime = 0.f;
				return;
			}
			return;
		}
		if (SmokePhase == 13)
		{
			UOrbitalPillarLinks* Net = GZipNet.Get();
			if (!Net)
			{
				Fail(TEXT("Zipline network lost during junction test"));
				return;
			}
			if (!Hero->IsRidingZipline())
			{
				if (SmokePhaseTime < 0.35f) return;
				FVector A, B;
				int32 NodeA = INDEX_NONE, NodeB = INDEX_NONE;
				bool bIsStem = false;
				Net->GetEdgeEndpointsLocal(GZipEdge, A, B, NodeA, NodeB, bIsStem);
				const FTransform& NetT = Net->GetComponentTransform();
				FOrbitalZiplineHit JHit;
				JHit.Network = Net;
				JHit.EdgeIndex = GZipEdge;
				JHit.SegmentT = 0.94f;
				JHit.LocalPoint = FMath::Lerp(A, B, 0.94);
				JHit.WorldPoint = NetT.TransformPosition(JHit.LocalPoint);
				JHit.TravelSign = 1;
				JHit.ChosenTravelDirLocal = (B - A).GetSafeNormal();
				JHit.bIsStem = false;
				if (!Hero->BoardZipline(JHit))
				{
					Fail(TEXT("Failed to board near junction for traversal check"));
					return;
				}
				SmokePhaseTime = 0.f;
				return;
			}
			if (SmokePhaseTime < 0.8f) return;
			if (Hero->GetZiplineEdgeIndex() == GZipEdge)
			{
				Fail(FString::Printf(TEXT("Zipline did not transition past bend junction (still on edge %d)"), GZipEdge));
				return;
			}
			if (FParse::Param(FCommandLine::Get(), TEXT("RenderVFX")))
			{
				if (!CheckZiplineParticles(*Net))
				{
					Fail(TEXT("Zipline Niagara particle count or endpoints invalid"));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Zipline Niagara PASS (27 persistent local sprites, endpoints match)"));
			}
			Hero->DismountZipline(false);
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis zipline PASS (aim/board/dir+/dir-/junction/F-drop-decay)"));
			bOrbitalSmokeActive = false;
			UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, false);
			return;
		}
		return;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("GravityTest")))
	{
		if (SmokePhase == 0 && SmokePhaseTime < .4f) return;
		auto* Gravity = UOrbitalGravitySubsystem::Get(World);
		const auto* Caldera = StageActor ? StageActor->GetBody(0) : nullptr;
		AOrbitalGravityZone* CalderaZone = Caldera ? Caldera->PrimaryZone.Get() : nullptr;
		const AOrbitalSunActor* Sun = StageActor ? StageActor->GetSunActor() : nullptr;
		if (!Gravity || !Caldera || !CalderaZone || !Ship || !Sun)
		{
			Fail(TEXT("Missing Gravity, Caldera, Skiff, or Sun for GravityTest"));
			return;
		}
		if (SmokePhaseTime > 12.f)
		{
			Fail(FString::Printf(TEXT("GravityTest timeout in phase=%d"), SmokePhase));
			return;
		}

		static FQuat GIncomingView = FQuat::Identity;
		static FQuat GExpectedLocalView = FQuat::Identity;
		static FVector GSkiffLocalNormal = -FVector::ForwardVector;
		static bool bGCapEntered = false;
		static uint32 GCapSerialBefore = 0;
		static float GSkiffStartDist = 0.f;
		static float GSkiffStartTangential = 0.f;
		static float GSkiffMinAlt = 0.f;
		static float GSkiffPeakRebound = 0.f;
		static double GSeatStroke = 0.;
		static FVector GUnpilotedStartLocal = FVector::ZeroVector;
		static float GUnpilotedStartDist = 0.f;
		static FVector GSunStartVelDir = FVector::ZeroVector;

		const FTransform CalderaT = Caldera->CurrTransform;
		const FVector PadLocalDir = -FVector::ForwardVector;
		// The observatory core blocks the centre of the terrain landing axis.
		// For ship tests use a level deck on the same moving gravity body.
		constexpr float DeckHeight = 1200.f;
		const float PadSurfaceR = CalderaZone->GetSurfaceRadiusAt(PadLocalDir) + (SmokePhase >= 3 ? DeckHeight : 0.f);
		const FVector PadWorldUp = CalderaT.TransformVectorNoScale(PadLocalDir).GetSafeNormal();
		const FVector PadWorldBase = CalderaT.TransformPosition(PadLocalDir * PadSurfaceR);

		if (SmokePhase == 0) // Setup: verify outer-edge falloff + hysteresis + launch inward into Caldera
		{
			const float OuterR = CalderaZone->GetOuterRadius();
			FOrbitalGravitySample EdgeSample;
			const FVector InsideEdge = CalderaT.TransformPosition(PadLocalDir * (OuterR - 50.f));
			if (!Gravity->SampleGravity(InsideEdge, EdgeSample)
				|| EdgeSample.GravityScale >= 0.10f * CalderaZone->GetGravityScale())
			{
				Fail(FString::Printf(TEXT("Smooth outer-edge falloff failed: scale=%.4f (max %.4f)"),
					EdgeSample.GravityScale, 0.10f * CalderaZone->GetGravityScale()));
				return;
			}
			FOrbitalGravitySample HystIn, HystOut;
			const FVector JustOutside = CalderaT.TransformPosition(PadLocalDir * (OuterR + 150.f));
			const FVector FarOutside = CalderaT.TransformPosition(PadLocalDir * (OuterR + 600.f));
			if (!Gravity->SampleGravity(JustOutside, HystIn, CalderaZone)
				|| Gravity->SampleGravity(FarOutside, HystOut, CalderaZone))
			{
				Fail(TEXT("Gravity hysteresis band check failed"));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Gravity falloff (%.3fG at -50cm) & hysteresis PASS"), EdgeSample.GravityScale);

			// EndPlay can unregister a streaming zone before its UObject becomes invalid.
			const FVector ProbeCenter = StageActor->GetSunLocation() + FVector(0, 0, 6000000.);
			auto* ProbeZone = World->SpawnActor<AOrbitalGravityZone>(ProbeCenter, FRotator::ZeroRotator);
			if (!ProbeZone) { Fail(TEXT("Gravity probe spawn")); return; }
			ProbeZone->ConfigureZone(FVector(100.), FVector::DownVector, 1.f, 1, TEXT("Probe"), FLinearColor::White);
			const FVector Fringe = ProbeCenter + FVector(150., 0, 0);
			FOrbitalGravitySample Probe;
			const bool bHeld = Gravity->SampleGravity(Fringe, Probe, ProbeZone) && Probe.SourceZone.Get() == ProbeZone;
			Gravity->UnregisterZone(ProbeZone);
			const bool bStale = Gravity->SampleGravity(Fringe, Probe, ProbeZone);
			ProbeZone->Destroy();
			if (!bHeld || bStale) { Fail(TEXT("Unregistered gravity zone hysteresis")); return; }
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Gravity unregister PASS preferred zone released immediately"));

			// Position just outside Caldera's outer boundary, pitched -55° and rolled +35°
			const FVector StartPos = CalderaT.TransformPosition(PadLocalDir * (OuterR + 600.f));
			Hero->SetActorLocation(StartPos, false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			Hero->RefreshOrbitalFrameAfterTeleport();
			if (!Hero->IsInZeroG())
			{
				Fail(TEXT("Expected Hero in 0G outside Caldera outer radius"));
				return;
			}
			const FVector HorizFwd = FVector::VectorPlaneProject(FVector::RightVector, PadWorldUp).GetSafeNormal();
			const FVector HorizRight = FVector::CrossProduct(PadWorldUp, HorizFwd).GetSafeNormal();
			const FQuat BaseQ = FMatrix(HorizFwd, HorizRight, PadWorldUp, FVector::ZeroVector).ToQuat().GetNormalized();
			const FQuat TiltedQ = (BaseQ * FRotator(-55.f, 0.f, 35.f).Quaternion()).GetNormalized();
			Hero->GetReferenceFrameComponent()->ResetPose(TiltedQ);
			GIncomingView = TiltedQ;
			bGCapEntered = false;
			GCapSerialBefore = Hero->GetGravityCaptureSerial();
			Move->Velocity = -PadWorldUp * 1400.f;
			SmokePhase = 1;
			SmokePhaseTime = 0.f;
			return;
		}
		if (SmokePhase == 1) // Airborne gravity capture: verify ZERO horizon/roll snap while falling
		{
			if (!bGCapEntered && !Hero->IsInZeroG())
			{
				bGCapEntered = true;
				if (Hero->GetGravityCaptureSerial() != GCapSerialBefore + 1
					|| Hero->GetLastCapturedBodyKey() != Caldera->BodyIndex
					|| Hero->GetLastCapturedBodyLabel().IsEmpty())
				{
					Fail(FString::Printf(TEXT("Gravity capture title failed on Caldera: serial=%u->%u key=%d expected=%d label='%s'"),
						GCapSerialBefore, Hero->GetGravityCaptureSerial(),
						Hero->GetLastCapturedBodyKey(), Caldera->BodyIndex,
						*Hero->GetLastCapturedBodyLabel()));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Gravity capture title trigger PASS (body=%s)"),
					*Hero->GetLastCapturedBodyLabel());
				SmokePhaseTime = 0.f;
				// Preserve the pre-capture gaze so a snap on the very first frame also fails.
				GExpectedLocalView = CalderaT.GetRotation().Inverse() * GIncomingView;
			}
			if (!bGCapEntered)
			{
				return;
			}
			if (!Hero->IsReferenceCoRotating() || Hero->GetReferenceBodyIndex() != Caldera->BodyIndex)
			{
				Fail(TEXT("Airborne gravity capture lost the Caldera frame"));
				return;
			}
			// Caldera's authored spin is adjustable. Only drift relative to the planet is a view error.
			const FQuat Expected = CalderaT.GetRotation() * GExpectedLocalView;
			const float FwdDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Hero->GetViewQuat().GetForwardVector().Dot(Expected.GetForwardVector()), -1., 1.)));
			const float UpDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Hero->GetViewQuat().GetUpVector().Dot(Expected.GetUpVector()), -1., 1.)));
			if (FwdDeg > 3.0f || UpDeg > 3.0f)
			{
				Fail(FString::Printf(TEXT("Airborne gravity capture snapped view: fwd=%.2f deg up=%.2f deg"), FwdDeg, UpDeg));
				return;
			}
			if (SmokePhaseTime >= 1.50f)
			{
				const float InwardSpeed = FVector::DotProduct(Move->Velocity, -PadWorldUp);
				if (InwardSpeed <= 1410.f)
				{
					Fail(FString::Printf(TEXT("Hero did not accelerate inward under Caldera gravity: %.1f"), InwardSpeed));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Airborne gravity capture view continuity PASS (local fwd=%.2fdeg up=%.2fdeg v=%.0f spin=%.2fdeg/s)"),
					FwdDeg, UpDeg, InwardSpeed, Caldera->Orbit.AxialSpinDegPerSec);

				// Now place 1.5m above Caldera surface with -55° pitch and +35° roll and let land.
				const FVector LandStart = PadWorldBase + PadWorldUp * 235.f;
				Hero->SetActorLocation(LandStart, false, nullptr, ETeleportType::TeleportPhysics);
				Move->StopMovementImmediately();
				Hero->RefreshOrbitalFrameAfterTeleport();
				const FVector HorizFwd = FVector::VectorPlaneProject(FVector::RightVector, PadWorldUp).GetSafeNormal();
				const FVector HorizRight = FVector::CrossProduct(PadWorldUp, HorizFwd).GetSafeNormal();
				const FQuat BaseQ = FMatrix(HorizFwd, HorizRight, PadWorldUp, FVector::ZeroVector).ToQuat().GetNormalized();
				const FQuat TiltedQ = (BaseQ * FRotator(-55.f, 0.f, 35.f).Quaternion()).GetNormalized();
				Hero->GetReferenceFrameComponent()->RestoreViewAfterDisembark(TiltedQ);
				SmokePhase = 2;
				SmokePhaseTime = 0.f;
			}
			return;
		}
		if (SmokePhase == 2) // Grounded roll-only level: roll levels out, pitch stays ~-55° downward!
		{
			if (!Move->IsMovingOnGround())
			{
				return;
			}
			if (SmokePhaseTime >= 1.2f)
			{
				const FVector FwdNow = Hero->GetViewQuat().GetForwardVector();
				const FVector UpNow = Hero->GetViewQuat().GetUpVector();
				const float PitchDeg = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(FwdNow, PadWorldUp), -1.f, 1.f)));
				const float RollAlignDot = FVector::DotProduct(UpNow, PadWorldUp);
				const float ExpectedUpDot = FMath::Cos(FMath::DegreesToRadians(55.f));
				if (FMath::Abs(PitchDeg + 55.f) > 5.0f || FMath::Abs(RollAlignDot - ExpectedUpDot) > 0.08f)
				{
					Fail(FString::Printf(TEXT("Grounded roll-only level failed: pitch=%.1f (exp -55) upDot=%.3f (exp %.3f)"),
						PitchDeg, RollAlignDot, ExpectedUpDot));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Grounded roll-only unwind PASS (pitch=%.1fdeg upDot=%.3f)"),
					PitchDeg, RollAlignDot);

				// Board Skiff for piloted gravity & physics checks
				auto* Deck = NewObject<UBoxComponent>(Caldera->Pivot.Get(), NAME_None, RF_Transient);
				Deck->SetupAttachment(Caldera->Pivot->GetRootComponent());
				Deck->InitBoxExtent(FVector(40.,3500.,3500.));
				Deck->SetRelativeLocation(PadLocalDir * (PadSurfaceR + DeckHeight - 40.));
				Deck->SetCollisionProfileName(TEXT("BlockAllDynamic"));
				Deck->RegisterComponent();
				Ship->SetRepaired(true);
				Hero->SetActorLocation(Ship->GetActorLocation() + FVector(0, 0, 50), false, nullptr, ETeleportType::TeleportPhysics);
				if (!Hero->TogglePilot(*Ship)) { Fail(TEXT("Could not board Skiff for GravityTest")); return; }
				// Ensure dampeners OFF
				if (Hero->AreDampenersEnabled()) Hero->ToggleInertialDampeners();
				const FVector HoverPos = PadWorldBase + PadWorldUp * (DeckHeight + 800.f);
				Hero->SetActorLocation(HoverPos, false, nullptr, ETeleportType::TeleportPhysics);
				Move->StopMovementImmediately();
				Hero->RefreshOrbitalFrameAfterTeleport();
				const FVector HorizFwd = FVector::VectorPlaneProject(FVector::RightVector, PadWorldUp).GetSafeNormal();
				const FVector HorizRight = FVector::CrossProduct(PadWorldUp, HorizFwd).GetSafeNormal();
				const FQuat BaseQ = FMatrix(HorizFwd, HorizRight, PadWorldUp, FVector::ZeroVector).ToQuat().GetNormalized();
				const FQuat SkiffTilt = (BaseQ * FRotator(-20.f, 0.f, 15.f).Quaternion()).GetNormalized();
				Hero->GetReferenceFrameComponent()->RestoreViewAfterDisembark(SkiffTilt);
				GExpectedLocalView = CalderaT.GetRotation().Inverse() * SkiffTilt;
				GSkiffStartDist = FVector::Dist(Hero->GetActorLocation(), CalderaT.GetLocation());
				SmokePhase = 3;
				SmokePhaseTime = 0.f;
			}
			return;
		}
		if (SmokePhase == 3) // Piloted Skiff gravity acceleration (dampeners OFF) + no horizon snap
		{
			if (!Hero->IsPiloting() || !Move->IsInZeroG() || Hero->GetActiveGravityScale() <= 0.25f)
			{
				Fail(FString::Printf(TEXT("Skiff gravity capture inactive: pilot=%d zeroG=%d scale=%.2f"),
					Hero->IsPiloting() ? 1 : 0, Move->IsInZeroG() ? 1 : 0, Hero->GetActiveGravityScale()));
				return;
			}
			const FVector ExpectedFwd = (CalderaT.GetRotation() * GExpectedLocalView).GetForwardVector();
			const float FwdDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Hero->GetViewQuat().GetForwardVector().Dot(ExpectedFwd), -1., 1.)));
			if (FwdDeg > 3.0f)
			{
				Fail(FString::Printf(TEXT("Skiff view snapped under gravity: %.2f deg"), FwdDeg));
				return;
			}
			if (SmokePhaseTime >= 0.45f)
			{
				const float DownSpeed = FVector::DotProduct(Move->Velocity, -PadWorldUp);
				if (DownSpeed <= 120.f)
				{
					Fail(FString::Printf(TEXT("Piloted Skiff did not accelerate under gravity: %.1f cm/s"), DownSpeed));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Piloted Skiff gravity fall PASS (v=%.0f cm/s, scale=%.2fG, fwd=%.2fdeg)"),
					DownSpeed, Hero->GetActiveGravityScale(), FwdDeg);

				// Hard landing: no rebound or tunnelling even on the impact frame.
				const FVector HorizFwd = FVector::VectorPlaneProject(FVector::RightVector, PadWorldUp).GetSafeNormal();
				const FVector HorizRight = FVector::CrossProduct(PadWorldUp, HorizFwd).GetSafeNormal();
				const FQuat FlatQ = FMatrix(HorizFwd, HorizRight, PadWorldUp, FVector::ZeroVector).ToQuat().GetNormalized();
				Hero->GetReferenceFrameComponent()->RestoreViewAfterDisembark(FlatQ);
				Hero->SetActorLocation(PadWorldBase + PadWorldUp * 250.f, false, nullptr, ETeleportType::TeleportPhysics);
				Hero->RefreshOrbitalFrameAfterTeleport();
				Move->Velocity = -PadWorldUp * 850.f;
				GSkiffMinAlt = 10000.f;
				GSkiffPeakRebound = 0.f;
				GSeatStroke = 0.;
				SmokePhase = 4;
				SmokePhaseTime = 0.f;
			}
			return;
		}
		if (SmokePhase == 4)
		{
			const float Alt = FVector::Dist(Hero->GetActorLocation(), CalderaT.GetLocation()) - PadSurfaceR;
			GSkiffMinAlt = FMath::Min(GSkiffMinAlt, Alt);
			GSkiffPeakRebound = FMath::Max(GSkiffPeakRebound, float(Move->Velocity | PadWorldUp));
			GSeatStroke = FMath::Max(GSeatStroke, Move->GetSkiffSeatOffset().Size());
			if (Alt < -40.f)
			{
				Fail(FString::Printf(TEXT("Skiff tunneled below Caldera pad surface: alt=%.1fcm"), Alt));
				return;
			}
			if (SmokePhaseTime >= 0.6f)
			{
				if (Move->Velocity.Size() > 25. || GSkiffPeakRebound > 10.f || GSeatStroke < .2 || GSeatStroke > 2.81)
				{
					Fail(FString::Printf(TEXT("Skiff landing speed=%.1f rebound=%.1f seat=%.2f"), Move->Velocity.Size(), GSkiffPeakRebound, GSeatStroke));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Skiff inelastic landing PASS (minAlt=%.1fcm peakRebound=%.1fcm/s seat=%.2fcm)"),
					GSkiffMinAlt, GSkiffPeakRebound, GSeatStroke);

				// Tangential skid friction check while touching pad
				const FVector HorizFwd = FVector::VectorPlaneProject(FVector::RightVector, PadWorldUp).GetSafeNormal();
				Move->Velocity = HorizFwd * 400.f;
				GSkiffStartTangential = 400.f;
				SmokePhase = 5;
				SmokePhaseTime = 0.f;
			}
			return;
		}
		if (SmokePhase == 5) // Verify landing skid friction slows tangential slide
		{
			if (SmokePhaseTime > .15f && SmokePhaseTime < .25f)
			{
				const auto* Trail = Ship->FindComponentByClass<UOrbitalSkiffTrail>();
				if (!Trail || !Trail->IsVisible() || !Trail->IsComponentTickEnabled() || Trail->GetNumSections() != 1
					|| !Trail->GetMaterial(0) || Trail->GetMaterial(0)->GetName() != TEXT("M_SkiffContact"))
				{
					Fail(TEXT("Skiff contact trail not active during slide"));
					return;
				}
			}
			if (SmokePhaseTime >= 1.2f)
			{
				const FVector Tangential = FVector::VectorPlaneProject(Move->Velocity, PadWorldUp);
				if (Tangential.Size() >= 120.f)
				{
					Fail(FString::Printf(TEXT("Skiff skid friction too weak: %.1f -> %.1f cm/s"), GSkiffStartTangential, Tangential.Size()));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Skiff skid friction PASS (%.0f -> %.0f cm/s)"),
					GSkiffStartTangential, Tangential.Size());

				// Hover dampeners check at 15m altitude
				Hero->SetActorLocation(PadWorldBase + PadWorldUp * 1500.f, false, nullptr, ETeleportType::TeleportPhysics);
				Move->StopMovementImmediately();
				Hero->RefreshOrbitalFrameAfterTeleport();
				if (!Hero->AreDampenersEnabled()) Hero->ToggleInertialDampeners();
				SmokePhase = 6;
				SmokePhaseTime = 0.f;
			}
			return;
		}
		if (SmokePhase == 6) // Verify dampeners ON hovers Skiff against gravity
		{
			if (SmokePhaseTime >= 0.6f)
			{
				if (Move->Velocity.Size() >= 40.f)
				{
					Fail(FString::Printf(TEXT("Skiff dampeners failed to hover against gravity: %.1f cm/s"), Move->Velocity.Size()));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Skiff hover dampeners PASS (speed=%.1f cm/s)"), Move->Velocity.Size());

				// Deep-space 1 km/s (100000 cm/s) speed cap check while piloted.
				const FVector DeepTestPos = Sun->GetActorLocation() + FVector::UpVector * 6000000.f;
				Hero->SetActorLocation(DeepTestPos, false, nullptr, ETeleportType::TeleportPhysics);
				Hero->RefreshOrbitalFrameAfterTeleport();
				Move->Velocity = Hero->GetViewQuat().GetForwardVector() * 94000.f;
				if (UOrbitalJetpackComponent* Jet = Hero->GetJetpackComponent())
				{
					Jet->SetSmokeControlOverride(true, FVector(1.f, 0.f, 0.f), true, false, 0.f);
				}
				SmokePhase = 9;
				SmokePhaseTime = 0.f;
			}
			return;
		}
		if (SmokePhase == 9) // Verify piloted Skiff reaches and clamps strictly at 100000 cm/s (1 km/s)
		{
			if (SmokePhaseTime >= 0.5f)
			{
				const float Speed = Move->Velocity.Size();
				if (UOrbitalJetpackComponent* Jet = Hero->GetJetpackComponent())
				{
					Jet->SetSmokeControlOverride(false, FVector::ZeroVector, false, false, 0.f);
				}
				if (Hero->GetReferenceBodyIndex() != INDEX_NONE || Speed < 99500.f || Speed > 100050.f)
				{
					Fail(FString::Printf(TEXT("Skiff deep-space 1 km/s cap failed: ref=%d speed=%.1f cm/s"),
						Hero->GetReferenceBodyIndex(), Speed));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Skiff deep-space 1 km/s speed cap PASS (speed=%.0f cm/s)"), Speed);

				// Strike a thin wall at an angle in empty space. Its normal must
				// absorb the hit without reversing motion or blocking the slide.
				auto* Wall = NewObject<UBoxComponent>(StageActor, NAME_None, RF_Transient);
				Wall->InitBoxExtent(FVector(10., 3000., 3000.));
				Wall->SetWorldLocation(Ship->GetActorLocation() + FVector(1250., 0., 0.));
				Wall->SetCollisionProfileName(TEXT("BlockAllDynamic"));
				Wall->RegisterComponent();
				FVector V(20000., 8000., -1200.);
				FVector Step = V * .1;
				FSkiffContactResult Hit;
				Ship->ResolveFlightTravel(Step, V, FVector::DownVector, 980.f, .1f, false, Hit);
				if (!Hit.bHit || Hit.bGrounded || FMath::Abs(V.X) > 1. || V.Y < 500. || V.Y >= 8000.
					|| V.Z >= 0. || Step.X >= 1250. || Step.Y >= 795.)
				{
					Fail(FString::Printf(TEXT("Skiff wall response V=%s step=%s"), *V.ToString(), *Step.ToString()));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Skiff wall scrape PASS (V=%s)"), *V.ToString());

				// A narrow pillar catches only one outer wing. Mirror it, then
				// span both wings: the latter must not favour the first sweep.
				auto Strike = [&](double Side)
				{
					Wall->SetBoxExtent(FVector(10., Side == 0. ? 1000. : 36., 1200.));
					Wall->SetWorldLocationAndRotation(Ship->GetActorTransform().TransformPosition({800., Side * 405., 0.}), Ship->GetActorQuat());
					FVector SpeedIn = Ship->GetActorQuat().RotateVector({2400.,0.,-1200.});
					FVector Travel = SpeedIn * .55;
					FSkiffContactResult Result;
					Ship->ResolveFlightTravel(Travel, SpeedIn, FVector::ZeroVector, 0.f, .55f, false, Result);
					return Result;
				};
				const auto Left = Strike(-1.);
				const auto Right = Strike(1.);
				const auto Center = Strike(0.);
				Wall->DestroyComponent();
				if (Left.AngularImpulse.Z > -.4 || Right.AngularImpulse.Z < .4
					|| Left.AngularImpulse.X > -.1 || Right.AngularImpulse.X < .1
					|| !Center.bHit || !Center.AngularImpulse.IsNearlyZero(.01))
				{
					Fail(FString::Printf(TEXT("Wing torque left=%s right=%s centre=%s"),
						*Left.AngularImpulse.ToString(), *Right.AngularImpulse.ToString(), *Center.AngularImpulse.ToString()));
					return;
				}
				const auto* Trail = Ship->FindComponentByClass<UOrbitalSkiffTrail>();
				if (!Trail || Trail->IsComponentTickEnabled() || Trail->IsVisible())
				{
					Fail(TEXT("Skiff trail still running in deep space"));
					return;
				}
				Ship->ApplyContact(Right, FVector::ZeroVector, nullptr);
				const FQuat Initial = Ship->GetActorQuat();
				FQuat Pose = Initial;
				for (int32 I = 0; I < 120 && Ship->IsSpinning(); ++I)
					Pose = Ship->AdvanceImpactSpin(Pose, 1.f/60.f, false, true);
				if (Ship->IsSpinning() || Pose.AngularDistance(Initial) < .1)
				{
					Fail(TEXT("Wing impulse did not rotate and stabilize"));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Skiff wing roll/yaw + trail lifetime PASS (left=%s right=%s angle=%.1fdeg)"),
					*Left.AngularImpulse.ToString(), *Right.AngularImpulse.ToString(), FMath::RadiansToDegrees(Pose.AngularDistance(Initial)));

				GUnpilotedStartLocal = Ship->GetActorLocation();
				Move->Velocity = FVector(30., 0., 0.);
				if (!Hero->TogglePilot(*Ship)) { Fail(TEXT("Deep space disembark failed")); return; }
				SmokePhase = 10;
				SmokePhaseTime = 0.f;
			}
			return;
		}
		if (SmokePhase == 10)
		{
			if (SmokePhaseTime >= .5f)
			{
				const FVector Drift = Ship->GetActorLocation() - GUnpilotedStartLocal;
				if (!Ship->IsSimulatingUnpiloted() || !Ship->GetUnpilotedVelocity().Equals(FVector(30.,0.,0.), .1)
					|| FMath::Abs(Drift.X - 30. * SmokePhaseTime) > 3.)
				{
					Fail(FString::Printf(TEXT("Slow space drift lost: %s"), *Drift.ToString()));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Skiff slow inertial drift PASS (%.1fcm)"), Drift.X);
				Hero->SetActorLocation(Ship->GetActorTransform().TransformPosition(FVector(0.,0.,50.)), false, nullptr, ETeleportType::TeleportPhysics);
				if (!Hero->TogglePilot(*Ship) || FMath::Abs(Move->Velocity.X - 30.) > .1) { Fail(TEXT("Drifting reboard lost velocity")); return; }

				// Disembark mid-air at 12m above pad.
				Hero->SetActorLocation(PadWorldBase + PadWorldUp * 1200.f, false, nullptr, ETeleportType::TeleportPhysics);
				Move->StopMovementImmediately();
				Hero->RefreshOrbitalFrameAfterTeleport();
				GUnpilotedStartDist = FVector::Dist(Ship->GetActorLocation(), CalderaT.GetLocation());
				if (!Hero->TogglePilot(*Ship)) { Fail(TEXT("Could not disembark Skiff mid-air")); return; }
				SmokePhase = 7;
				SmokePhaseTime = 0.f;
			}
			return;
		}
		if (SmokePhase == 7) // Verify unpiloted Skiff fell toward Caldera and stayed attached to pivot
		{
			if (SmokePhaseTime >= 1.2f)
			{
				const float EndDist = FVector::Dist(Ship->GetActorLocation(), CalderaT.GetLocation());
				if (EndDist >= GUnpilotedStartDist - 200.f || Ship->GetAttachParentActor() != Caldera->Pivot.Get())
				{
					Fail(FString::Printf(TEXT("Unpiloted Skiff did not drop under gravity: start=%.0f end=%.0f parent=%s"),
						GUnpilotedStartDist, EndDist, *GetNameSafe(Ship->GetAttachParentActor())));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Unpiloted Skiff gravity drop PASS (drop=%.0fcm)"),
					GUnpilotedStartDist - EndDist);

				// Within the old automatic parking range, exit with slight drift.
				Hero->SetActorLocation(Ship->GetActorTransform().TransformPosition(FVector(0.,0.,50.)), false, nullptr, ETeleportType::TeleportPhysics);
				if (!Hero->TogglePilot(*Ship)) { Fail(TEXT("Airborne reboard failed")); return; }
				const FQuat Flat = FRotationMatrix::MakeFromZX(PadWorldUp, CalderaT.GetUnitAxis(EAxis::Y)).ToQuat();
				Hero->GetReferenceFrameComponent()->EnterSkiffAttitude(Flat);
				Hero->SetActorLocationAndRotation(PadWorldBase + PadWorldUp * 385., Flat, false, nullptr, ETeleportType::TeleportPhysics);
				Hero->RefreshOrbitalFrameAfterTeleport();
				Move->StopMovementImmediately();
				SmokePhase = 12;
				SmokePhaseTime = 0.f;
			}
			return;
		}
		if (SmokePhase == 12)
		{
			if (SmokePhaseTime >= .15f)
			{
				Move->Velocity = CalderaT.TransformVectorNoScale(FVector(0.,160.,0.));
				GUnpilotedStartLocal = CalderaT.InverseTransformPosition(Ship->GetActorLocation());
				if (!Hero->TogglePilot(*Ship))
				{
					FHitResult Block;
					FCollisionQueryParams Params(SCENE_QUERY_STAT(LowExit), false, Hero);
					Params.AddIgnoredActor(Ship);
					World->SweepSingleByChannel(Block, Ship->GetActorLocation(), Ship->GetActorTransform().TransformPosition({192.,0.,-34.}),
						Ship->GetActorQuat(), ECC_Pawn, FCollisionShape::MakeCapsule(Hero->GetSimpleCollisionRadius()+2.f, Hero->GetSimpleCollisionHalfHeight()+2.f), Params);
					Fail(FString::Printf(TEXT("Low disembark failed at %.1f cm: %s"), -GUnpilotedStartLocal.X - PadSurfaceR, *GetNameSafe(Block.GetComponent())));
					return;
				}
				SmokePhase = 11;
				SmokePhaseTime = 0.f;
			}
			return;
		}
		if (SmokePhase == 11)
		{
			const FVector Travel = CalderaT.InverseTransformPosition(Ship->GetActorLocation()) - GUnpilotedStartLocal;
			if (SmokePhaseTime >= .4f && SmokePhaseTime < .5f && (Travel.X < 18. || Travel.Y < 35.))
			{
				Fail(FString::Printf(TEXT("Low disembark froze in midair: %s"), *Travel.ToString()));
				return;
			}
			if (SmokePhaseTime >= 2.f)
			{
				if (Travel.X < 75. || Travel.Y < 50. || Travel.Y > 225. || Ship->GetUnpilotedVelocity().Size() > 10.)
				{
					Fail(FString::Printf(TEXT("Low disembark did not settle: %s v=%.1f"), *Travel.ToString(), Ship->GetUnpilotedVelocity().Size()));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Skiff low exit + coast + ground stop PASS (%s)"), *Travel.ToString());

				// Start outside capture in the translating frame and cross into
				// the rotating frame while the player is elsewhere.
				Ship->StopUnpilotedFlight();
				Ship->Park(nullptr);
				const FVector Inbound = CalderaT.TransformPosition(PadLocalDir * (CalderaZone->GetOuterRadius() + 600.));
				Ship->SetActorLocation(Inbound, false, nullptr, ETeleportType::TeleportPhysics);
				Ship->BeginUnpilotedFlight(StageActor, Caldera->BodyIndex, false, -PadWorldUp * 2800., nullptr);

				// Sun 6DOF gravity capture check (on foot)
				const FVector SunPos = Sun->GetActorLocation() + FVector::UpVector * 380000.f;
				Hero->SetActorLocation(SunPos, false, nullptr, ETeleportType::TeleportPhysics);
				Move->StopMovementImmediately();
				Hero->RefreshOrbitalFrameAfterTeleport();
				GSunStartVelDir = (Sun->GetActorLocation() - SunPos).GetSafeNormal();
				SmokePhase = 8;
				SmokePhaseTime = 0.f;
			}
			return;
		}
		if (SmokePhase == 8) // Verify Hero stays 6DOF while pulled by Sun gravity
		{
			if (SmokePhaseTime >= 0.5f)
			{
				const float TowardSun = FVector::DotProduct(Move->Velocity, GSunStartVelDir);
				if (!Hero->IsInZeroG() || Hero->GetActiveGravityScale() <= 0.05f || TowardSun <= 50.f)
				{
					Fail(FString::Printf(TEXT("Sun 6DOF gravity failed: zeroG=%d scale=%.3f toward=%.1f"),
						Hero->IsInZeroG() ? 1 : 0, Hero->GetActiveGravityScale(), TowardSun));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Sun 6DOF gravity capture PASS (scale=%.3fG v=%.0f cm/s)"),
					Hero->GetActiveGravityScale(), TowardSun);
				if (!Ship->IsSimulatingUnpiloted() || Ship->GetAttachParentActor() != Caldera->Pivot.Get()
					|| (Ship->GetUnpilotedVelocity() | -PadWorldUp) < 2600.)
				{
					Fail(TEXT("Unpiloted Skiff failed independent capture into Caldera frame"));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Unpiloted Skiff independent gravity capture PASS"));

				// 引力捕获标题必须为纯中文，禁止中英文混用。
				for (const FOrbitalBodyRuntime& Body : StageActor->GetBodies())
				{
					for (const TCHAR Ch : Body.Label)
					{
						if ((Ch >= TEXT('A') && Ch <= TEXT('Z')) || (Ch >= TEXT('a') && Ch <= TEXT('z')))
						{
							Fail(FString::Printf(TEXT("Gravity capture label contains Latin letters: '%s'"), *Body.Label));
							return;
						}
					}
				}

				// Verify multi-zone deduplication (Meridian/Reliquary) and Sun/re-entry title triggers.
				UOrbitalReferenceFrameComponent* RefFrame = Hero->GetReferenceFrameComponent();
				auto MakeSample = [](AOrbitalGravityZone* Zone, bool bKeepSixDof)
				{
					FOrbitalGravitySample S;
					S.bHasGravity = (Zone != nullptr);
					S.bKeepSixDof = bKeepSixDof;
					S.GravityDir = FVector(0.f, 0.f, -1.f);
					S.GravityScale = Zone ? Zone->GetGravityScale() : 0.f;
					S.SourceZone = Zone;
					return S;
				};
				if (AOrbitalGravityZone* SunZone = StageActor->GetSunGravityZone())
				{
					// RefreshOrbitalFrameAfterTeleport() in phase 7 used bInitialSnap=true inside the Sun:
					// it must silently record the Sun key/label without incrementing the capture serial.
					if (RefFrame->GetLastCapturedBodyKey() != UOrbitalReferenceFrameComponent::SunCaptureKey
						|| RefFrame->GetLastCapturedBodyLabel() != TEXT("阑宿五"))
					{
						Fail(FString::Printf(TEXT("Sun initial snap state mismatch: key=%d label='%s'"),
							RefFrame->GetLastCapturedBodyKey(), *RefFrame->GetLastCapturedBodyLabel()));
						return;
					}
					const uint32 BeforeSun = RefFrame->GetGravityCaptureSerial();
					// Same Sun zone again without leaving must not trigger.
					RefFrame->UpdateGravityZone(*Hero, StageActor, *Move, MakeSample(SunZone, true), false);
					if (RefFrame->GetGravityCaptureSerial() != BeforeSun)
					{
						Fail(TEXT("Sun zone re-triggered capture title without exiting"));
						return;
					}
					// Reset to deep space (bInitialSnap=true), then fly into Sun (bInitialSnap=false).
					RefFrame->UpdateGravityZone(*Hero, StageActor, *Move, MakeSample(nullptr, true), true);
					RefFrame->UpdateGravityZone(*Hero, StageActor, *Move, MakeSample(SunZone, true), false);
					if (RefFrame->GetGravityCaptureSerial() != BeforeSun + 1
						|| RefFrame->GetLastCapturedBodyKey() != UOrbitalReferenceFrameComponent::SunCaptureKey
						|| RefFrame->GetLastCapturedBodyLabel() != TEXT("阑宿五"))
					{
						Fail(FString::Printf(TEXT("Sun title capture mismatch: serial=%u->%u key=%d label='%s'"),
							BeforeSun, RefFrame->GetGravityCaptureSerial(),
							RefFrame->GetLastCapturedBodyKey(), *RefFrame->GetLastCapturedBodyLabel()));
						return;
					}
				}
				if (const FOrbitalBodyRuntime* Reliq = StageActor->FindBodyByKind(EOrbitalBodyKind::Reliquary); Reliq && Reliq->Zones.Num() >= 2)
				{
					const uint32 BeforeReliq = RefFrame->GetGravityCaptureSerial();
					AOrbitalGravityZone* FirstZone = Reliq->Zones[0].Get();
					AOrbitalGravityZone* SecondZone = Reliq->Zones[Reliq->Zones.Num() - 1].Get();
					RefFrame->UpdateGravityZone(*Hero, StageActor, *Move, MakeSample(FirstZone, false), false);
					const uint32 AfterFirst = RefFrame->GetGravityCaptureSerial();
					RefFrame->UpdateGravityZone(*Hero, StageActor, *Move, MakeSample(SecondZone, false), false);
					if (AfterFirst != BeforeReliq + 1 || RefFrame->GetGravityCaptureSerial() != AfterFirst
						|| RefFrame->GetLastCapturedBodyLabel() != TEXT("圣匣"))
					{
						Fail(FString::Printf(TEXT("Reliquary multi-zone dedup failed: before=%u first=%u second=%u label='%s'"),
							BeforeReliq, AfterFirst, RefFrame->GetGravityCaptureSerial(), *RefFrame->GetLastCapturedBodyLabel()));
						return;
					}
				}
				if (const FOrbitalBodyRuntime* Meridian = StageActor->FindBodyByKind(EOrbitalBodyKind::WheelStation); Meridian && Meridian->Zones.Num() >= 2)
				{
					const uint32 BeforeMer = RefFrame->GetGravityCaptureSerial();
					RefFrame->UpdateGravityZone(*Hero, StageActor, *Move, MakeSample(Meridian->Zones[0].Get(), false), false);
					const uint32 AfterOuter = RefFrame->GetGravityCaptureSerial();
					RefFrame->UpdateGravityZone(*Hero, StageActor, *Move, MakeSample(Meridian->Zones[1].Get(), false), false);
					if (AfterOuter != BeforeMer + 1 || RefFrame->GetGravityCaptureSerial() != AfterOuter
						|| RefFrame->GetLastCapturedBodyLabel() != TEXT("子午环站"))
					{
						Fail(FString::Printf(TEXT("Meridian multi-zone dedup failed: before=%u outer=%u inner=%u label='%s'"),
							BeforeMer, AfterOuter, RefFrame->GetGravityCaptureSerial(), *RefFrame->GetLastCapturedBodyLabel()));
						return;
					}
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Gravity capture title dedup & Sun/Meridian/Reliquary PASS"));

				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Gravity capture & Skiff physics PASS"));
				bOrbitalSmokeActive = false;
				UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, true);
			}
			return;
		}
		return;
	}

	// Dedicated Caldera borehole bomb-throw & 4-layer shatter round-trip test.
	if (FParse::Param(FCommandLine::Get(), TEXT("CalderaFractureTest")))
	{
		if (SmokePhase == 0 && SmokePhaseTime < 0.4f) return;
		const FOrbitalBodyRuntime* CalderaBody = StageActor ? StageActor->GetBody(0) : nullptr;
		UOrbitalCalderaFractureComponent* Fracture = StageActor ? StageActor->GetCalderaFracture() : nullptr;
		if (!CalderaBody || !CalderaBody->PrimaryZone.IsValid() || !Fracture)
		{
			Fail(TEXT("Missing Caldera body or fracture component for CalderaFractureTest"));
			return;
		}
		static bool bSawShattering = false;
		static bool bSawPlateMotion = false;
		if (SmokePhase == 0)
		{
			if (!CheckCalderaIntact(World, *CalderaBody, Fracture))
			{
				Fail(TEXT("Caldera intact check failed in CalderaFractureTest"));
				return;
			}
			const float VentSurfR = CalderaBody->PrimaryZone->GetSurfaceRadiusAt(OrbitalCalderaRift::VentDir);
			const double Unit = double(CalderaBody->PrimaryZone->GetSurfaceRadius()) / OrbitalCalderaRift::ReferenceRadius;
			FVector VX, VY;
			OrbitalCalderaRift::VentDir.FindBestAxisVectors(VX, VY);
			const FVector StandLocal = OrbitalCalderaRift::VentDir * (VentSurfR + 440.0 * Unit / 100.0) + VX * (7.5 * Unit);
			const FVector StandWorld = CalderaBody->CurrTransform.TransformPosition(StandLocal);
			Hero->SetActorLocation(StandWorld, false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			Hero->RefreshOrbitalFrameAfterTeleport();
			if (!Fracture->IsNearVentForPrompt(Hero->GetActorLocation()))
			{
				Fail(TEXT("Hero on borehole rim is not inside IsNearVentForPrompt range"));
				return;
			}
			const FVector AimTarget = Fracture->GetVentPocketWorldLocation();
			Hero->SetSmokeViewDirection((AimTarget - Hero->GetFirstPersonCameraComponent()->GetComponentLocation()).GetSafeNormal());
			if (!Hero->ThrowSeismicBomb(true))
			{
				Fail(TEXT("Hero failed to throw seismic bomb in CalderaFractureTest"));
				return;
			}
			bSawShattering = false;
			bSawPlateMotion = false;
			SmokePhase = 1;
			SmokePhaseTime = 0.f;
			return;
		}
		if (SmokePhase == 1)
		{
			const ECalderaFractureState St = Fracture->GetState();
			if (St == ECalderaFractureState::Detonating || St == ECalderaFractureState::Shattering || St == ECalderaFractureState::Shattered)
			{
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Caldera intact & bomb PASS (latched in %.2fs)"), SmokePhaseTime);
				SmokePhase = 2;
				SmokePhaseTime = 0.f;
				return;
			}
			if (SmokePhaseTime > 4.5f)
			{
				Fail(TEXT("Thrown seismic bomb did not latch in Caldera borehole"));
			}
			return;
		}
		if (SmokePhase == 2)
		{
			const ECalderaFractureState St = Fracture->GetState();
			if (St == ECalderaFractureState::Shattering)
			{
				bSawShattering = true;
				for (UOrbitalTerrainMesh* Plate : Fracture->GetShell0Plates())
				{
					if (Plate && !Plate->GetRelativeTransform().Equals(FTransform::Identity, 1e-2f))
					{
						bSawPlateMotion = true;
						break;
					}
				}
			}
			if (St == ECalderaFractureState::Shattered)
			{
				if (!bSawShattering || !bSawPlateMotion)
				{
					Fail(FString::Printf(TEXT("Caldera shatter motion not observed (sawShattering=%d sawMotion=%d)"),
						bSawShattering ? 1 : 0, bSawPlateMotion ? 1 : 0));
					return;
				}
				if (!CheckCalderaFourLayerShattered(World, *CalderaBody, Fracture))
				{
					Fail(TEXT("Caldera 4-layer shatter check failed in CalderaFractureTest"));
					return;
				}
				// Round-trip Reset -> Intact -> Instant Shatter verification.
				Fracture->ResetToIntact();
				if (!CheckCalderaIntact(World, *CalderaBody, Fracture))
				{
					Fail(TEXT("Caldera reset-to-intact round-trip failed"));
					return;
				}
				Fracture->TriggerDetonation(nullptr, true);
				if (!CheckCalderaFourLayerShattered(World, *CalderaBody, Fracture))
				{
					Fail(TEXT("Caldera instant-shatter round-trip failed"));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Caldera fracture test PASS"));
				bOrbitalSmokeActive = false;
				UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, true);
				return;
			}
			if (SmokePhaseTime > 7.5f)
			{
				Fail(FString::Printf(TEXT("Caldera did not reach Shattered state (state=%d)"), int32(St)));
			}
			return;
		}
		return;
	}

	// Dedicated Caldera traversal run: spiral + 3 shelves + core + light well (with mid-release/re-enter)
	// + A3 2-cycle moving slab carry, jump velocity, docking bridge & fixed detour route.
	if (FParse::Param(FCommandLine::Get(), TEXT("CalderaWalk")))
	{
		using namespace OrbitalCalderaRift;
		if (SmokePhase == 0 && SmokePhaseTime < .4f) return;
		const auto* Body = StageActor ? StageActor->GetBody(0) : nullptr;
		if (!Body || !Body->PrimaryZone.IsValid()) { Fail(TEXT("No Caldera")); return; }
		UOrbitalCalderaShiftComponent* Shifter = StageActor->GetCalderaShifter();
		const FTransform Site = Frame(Body->PrimaryZone->GetSurfaceRadius()) * Body->CurrTransform;
		static const FDescent Route = Descent();
		static FVector Landings[3];
		static float WellFuel = 0.f;
		static int32 Node = 0;
		static int32 Spur = 0;
		static bool bDidWellMidRelease = false;
		static bool bWellReleasing = false;
		static float WellReleaseTimer = 0.f;
		static double WellReleaseZ = 0.0;
		static FVector SlabHoldLocal = FVector::ZeroVector;
		static FVector SlabStartSitePos = FVector::ZeroVector;
		static double ShiftClock = 0.0;
		static int32 ShiftCycleCount = 0;
		static int32 DetourIdx = 0;
		if (SmokePhase == 0)
		{
			if (!CheckCalderaRift(World, *Body)) { Fail(TEXT("Descent geometry")); return; }
			if (!CheckCalderaShift(World, *Body, Shifter)) { Fail(TEXT("A3 shift geometry")); return; }
			const auto* Platforms = Cast<UInstancedStaticMeshComponent>(Body->Pivot->FindComponentByTag(
				UInstancedStaticMeshComponent::StaticClass(), TEXT("CalderaLandings")));
			if (!Platforms || Platforms->GetInstanceCount() != 3) { Fail(TEXT("Missing Caldera landings")); return; }
			for (int32 K = 0; K < 3; ++K)
			{
				FTransform Platform;
				if (!Platforms->GetInstanceTransform(K, Platform, true)) { Fail(TEXT("Missing landing transform")); return; }
				const FVector Top = Platform.TransformPosition({0, 0, 50});
				Landings[K] = Site.InverseTransformPosition(Top);
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Caldera landing %d %s"), K + 1, *Landings[K].ToString());
				FHitResult Hit;
				const FVector Offset = Platform.GetUnitAxis(EAxis::Z) * 250.;
				if (!World->LineTraceSingleByChannel(Hit, Top + Offset, Top - Offset, ECC_Pawn)
					|| Hit.GetComponent() != Platforms || FVector::Distance(Hit.ImpactPoint, Top) > 20.)
				{
					Fail(FString::Printf(TEXT("Caldera landing %d obstructed by %s at %.1fcm"), K + 1,
						*GetNameSafe(Hit.GetComponent()), Hit.Distance));
					return;
				}
			}
			Hero->SetActorLocation(Site.TransformPosition(Vault + FVector(0,0,1.5)), false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			Hero->RefreshOrbitalFrameAfterTeleport();
			Node = 0;
			Spur = 0;
			bDidWellMidRelease = false;
			bWellReleasing = false;
			WellReleaseTimer = 0.f;
			ShiftCycleCount = 0;
			SmokePhase = 1;
			SmokePhaseTime = 0.f;
			return;
		}
		const FVector P = Site.InverseTransformPosition(Hero->GetActorLocation());
		if (SmokePhaseTime > (SmokePhase == 5 ? 24.f : 14.f))
		{
			Fail(FString::Printf(TEXT("Caldera walk phase=%d node=%d at %s velocity=%s grounded=%d"),
				SmokePhase, Node, *P.ToString(), *Site.InverseTransformVector(Move->Velocity).ToString(), Move->IsMovingOnGround()));
			return;
		}
		if (SmokePhase == 5)
		{
			if (Hero->GetJetpackFuel() < WellFuel - KINDA_SMALL_NUMBER)
			{
				Fail(FString::Printf(TEXT("Caldera well used jetpack fuel at %s"), *P.ToString()));
				return;
			}
			// Mid-shaft release & re-enter verification.
			if (!bDidWellMidRelease && P.Z > Core.Z + 95. && P.Z < Vault.Z - 45.)
			{
				bWellReleasing = true;
				bDidWellMidRelease = true;
				WellReleaseTimer = 0.f;
				WellReleaseZ = P.Z;
				Hero->SetSmokeJumpHeld(false);
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Light well mid-release at Z=%.1f"), P.Z);
				return;
			}
			if (bWellReleasing)
			{
				WellReleaseTimer += DeltaSeconds;
				if (WellReleaseTimer >= 0.35f)
				{
					bWellReleasing = false;
					WellFuel = Hero->GetJetpackFuel();
					Hero->SetSmokeJumpHeld(true);
					UE_LOG(LogERWFC, Log, TEXT("[Orbital] Light well re-enter at Z=%.1f (was %.1f)"), P.Z, WellReleaseZ);
				}
				return;
			}
			if (Move->IsMovingOnGround() && (P - WellLanding).Size() < 2.4)
			{
				Hero->SetSmokeJumpHeld(false);
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Caldera light well mid-release, re-enter & landing PASS (%.2fs, no fuel spent)"), SmokePhaseTime);
				// Begin A3 moving-slab Cycle 1 at t=60.0 (mid-descent, letting StageActor tick naturally).
				if (!Shifter) { Fail(TEXT("Missing Caldera shifter for A3 walk")); return; }
				ShiftCycleCount = 1;
				ShiftClock = 60.0;
				StageActor->SetSmokeSolarSimTime(ShiftClock);
				const FTransform SlabWorld = Shifter->GetCurrLocalTransform() * Body->CurrTransform;
				Hero->SetActorLocation(SlabWorld.TransformPosition({0., 0., 110.}), false, nullptr, ETeleportType::TeleportPhysics);
				Move->StopMovementImmediately();
				Hero->RefreshOrbitalFrameAfterTeleport();
				SmokePhase = 7; // Wait to settle onto moving slab
				SmokePhaseTime = 0.f;
			}
			return;
		}
		if (SmokePhase == 7) // Settle onto moving slab then begin riding
		{
			if (!Move->IsMovingOnGround()) return;
			const FTransform SlabWorld = Shifter->GetCurrLocalTransform() * Body->CurrTransform;
			SlabHoldLocal = SlabWorld.InverseTransformPosition(Hero->GetActorLocation());
			SlabStartSitePos = P;
			SmokePhase = 8;
			SmokePhaseTime = 0.f;
			return;
		}
		if (SmokePhase == 8) // Ride moving slab naturally at 1x StageActor tick (real Prev->Curr carry delta)
		{
			const float RideDuration = ShiftCycleCount == 1 ? 2.2f : 2.0f;
			if (SmokePhaseTime >= RideDuration)
			{
				const FTransform SlabWorld = Shifter->GetCurrLocalTransform() * Body->CurrTransform;
				const FVector NowSlabLocal = SlabWorld.InverseTransformPosition(Hero->GetActorLocation());
				const double Drift2D = FVector2D::Distance(FVector2D(NowSlabLocal.X, NowSlabLocal.Y), FVector2D(SlabHoldLocal.X, SlabHoldLocal.Y));
				const double DropM = SlabStartSitePos.Z - P.Z;
				if (Drift2D > 18.0 || DropM < 0.8)
				{
					Fail(FString::Printf(TEXT("A3 slab cycle %d carry drift=%.1fcm drop=%.2fm"), ShiftCycleCount, Drift2D, DropM));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] A3 slab cycle %d ride PASS (drop=%.2fm drift=%.1fcm)"), ShiftCycleCount, DropM, Drift2D);
				if (ShiftCycleCount == 1)
				{
					// Test jump while slab is descending.
					Hero->SetSmokeJumpHeld(true);
					SmokePhase = 9;
					SmokePhaseTime = 0.f;
				}
				else
				{
					UE_LOG(LogERWFC, Log, TEXT("[Orbital] Caldera A3 shift 2-cycle carry, jump, bridge & detour PASS"));
					UE_LOG(LogERWFC, Log, TEXT("[Orbital] Caldera walk PASS descent, return, core and well landing"));
					bOrbitalSmokeActive = false;
					UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, true);
				}
			}
			return;
		}
		if (SmokePhase == 9) // Brief jump off moving slab and verify clean velocity + landing
		{
			if (SmokePhaseTime > 0.10f) Hero->SetSmokeJumpHeld(false);
			if (SmokePhaseTime > 0.25f && Move->IsMovingOnGround())
			{
				// Advance to docked window (t=76s) and walk across docking bridge to Lower Combat Balcony.
				ShiftClock = 76.0;
				StageActor->SetSmokeSolarSimTime(ShiftClock);
				const FTransform SlabWorld = Shifter->GetCurrLocalTransform() * Body->CurrTransform;
				Hero->SetActorLocation(SlabWorld.TransformPosition({0., 0., 110.}), false, nullptr, ETeleportType::TeleportPhysics);
				Move->StopMovementImmediately();
				Hero->RefreshOrbitalFrameAfterTeleport();
				DetourIdx = 0;
				SmokePhase = 10;
				SmokePhaseTime = 0.f;
			}
			return;
		}
		if (SmokePhase == 10) // Walk docked bridge -> Lower Combat Balcony -> fixed detour -> Lookout
		{
			static const TArray<FVector> DetourPts = ShiftDetourPath();
			const FVector Goal = DetourPts[DetourIdx];
			const FVector Feet = P - (P - Core).GetSafeNormal() * (Hero->GetSimpleCollisionHalfHeight() / Site.GetScale3D().X);
			const FVector D = Goal - Feet;
			if (D.Size2D() < 1.3 && FMath::Abs(D.Z) < 1.8 && Move->IsMovingOnGround())
			{
				++DetourIdx;
				SmokePhaseTime = 0.f;
				if (DetourIdx >= DetourPts.Num())
				{
					UE_LOG(LogERWFC, Log, TEXT("[Orbital] A3 bridge + fixed detour walk PASS"));
					// Cycle 2 at t = 120 + 60 = 180.0s (mid-descent, real 1x tick)
					ShiftCycleCount = 2;
					ShiftClock = 180.0;
					StageActor->SetSmokeSolarSimTime(ShiftClock);
					const FTransform SlabWorld = Shifter->GetCurrLocalTransform() * Body->CurrTransform;
					Hero->SetActorLocation(SlabWorld.TransformPosition({0., 0., 110.}), false, nullptr, ETeleportType::TeleportPhysics);
					Move->StopMovementImmediately();
					Hero->RefreshOrbitalFrameAfterTeleport();
					SmokePhase = 7;
					SmokePhaseTime = 0.f;
				}
				return;
			}
			const FVector Input = FVector::VectorPlaneProject(D, (P - Core).GetSafeNormal());
			Hero->AddMovementInput(Site.TransformVectorNoScale(Input.GetSafeNormal()), 1.f);
			return;
		}
		FVector Goal = SmokePhase == 4 ? Core + FVector::UpVector * (HeartHalfSize / Heart.GetAxisZ().Z) : Route.Path[Node];
		if (SmokePhase == 6) Goal = Landings[Spur];
		const FVector Feet = P - (P - Core).GetSafeNormal() * (Hero->GetSimpleCollisionHalfHeight() / Site.GetScale3D().X);
		const FVector D = Goal - Feet;
		if (D.Size2D() < .65 && FMath::Abs(D.Z) < 1.2 && Move->IsMovingOnGround())
		{
			SmokePhaseTime = 0.f;
			if (SmokePhase == 6)
			{
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reached Caldera shelf %d on foot"), Spur + 1);
				++Spur;
				SmokePhase = 1;
				return;
			}
			if (SmokePhase == 1 && Spur < 3 && Node == Route.Junctions[Spur])
			{
				SmokePhase = 6;
				return;
			}
			if (SmokePhase == 4)
			{
				Move->StopMovementImmediately();
				WellFuel = Hero->GetJetpackFuel();
				Hero->SetSmokeJumpHeld(true);
				SmokePhase = 5;
				return;
			}
			if (Node == Route.Path.Num() - 1)
			{
				if (SmokePhase == 3) { SmokePhase = 4; return; }
				SmokePhase = 2;
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reached Caldera core rim on foot"));
			}
			else if (Node == 0 && SmokePhase == 2)
			{
				SmokePhase = 3;
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Returned to Caldera gallery on foot"));
			}
			Node += SmokePhase == 2 ? -1 : 1;
			return;
		}
		const FVector Input = FVector::VectorPlaneProject(D, (P - Core).GetSafeNormal());
		Hero->AddMovementInput(Site.TransformVectorNoScale(Input.GetSafeNormal()), FMath::Clamp(Input.Size() * .7, .3, 1.));
		return;
	}

	// Glacier flight entry, drag, fog and ocean clocks, parking stability & recall.
	if (FParse::Param(FCommandLine::Get(), TEXT("GlacierTest")))
	{
		using namespace OrbitalGlacierSite;
		if (SmokePhase == 0 && SmokePhaseTime < .4f) return;
		const auto* Glacier = StageActor ? StageActor->GetBody(2) : nullptr;
		AOrbitalGlacierAtmosphere* Atmo = StageActor ? StageActor->GetGlacierAtmosphere() : nullptr;
		if (!Glacier || !Glacier->PrimaryZone.IsValid() || !Atmo || !Ship)
		{
			Fail(TEXT("Missing Glacier, atmosphere, or Skiff"));
			return;
		}
		const float SurfaceR = Glacier->PrimaryZone->GetSurfaceRadius();
		const float GroundR = Glacier->PrimaryZone->GetSurfaceRadiusAt(SiteNormal);
		const FTransform Site = Frame(GroundR, SurfaceR) * Glacier->CurrTransform;
		static float EntrySpeed = 0.f;
		static FVector ParkedRelPos = FVector::ZeroVector;
		static double LowTideR = 0., HighTideR = 0.;
		auto CheckInteriorMist = [&]()
		{
			TInlineComponentArray<UStaticMeshComponent*> Components(Atmo);
			int32 ShellCount = 0;
			for (const auto* Mesh : Components)
			{
				if (Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetFName() == TEXT("Sphere")) ++ShellCount;
			}
			if (ShellCount != 1)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Glacier expected one cloud shell, found %d"), ShellCount);
				return false;
			}
			auto* Volume = Atmo->FindComponentByClass<UPostProcessComponent>();
			if (!Volume || Volume->bUnbound || !Volume->bEnabled || Volume->Settings.WeightedBlendables.Array.Num() != 1) return false;
			float InsideDistance = -1.f, OutsideDistance = -1.f;
			const bool bInside = Volume->EncompassesPoint(Site.TransformPosition(CityPlaza), 0.f, &InsideDistance);
			const bool bOutside = Volume->EncompassesPoint(Site.TransformPosition(FVector(0., 0., 1800.)), 0.f, &OutsideDistance);
			if (!bInside || bOutside || InsideDistance > Volume->BlendRadius || OutsideDistance <= Volume->BlendRadius)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Glacier mist missing at plaza or leaking into space (inside=%g outside=%g)"),
					InsideDistance, OutsideDistance);
				return false;
			}
			auto* Fog = Cast<UMaterialInstanceDynamic>(Volume->Settings.WeightedBlendables.Array[0].Object);
			if (!Fog || FMath::Abs(Fog->K2_GetScalarParameterValue(TEXT("ShellRadiusM")) * 100. - Atmo->GetCloudShellRadiusCm()) > .1
				|| FMath::Abs(Fog->K2_GetVectorParameterValue(TEXT("Radii")).G * 100. - Atmo->GetTideRadiusCm()) > .1) return false;
			const auto Tide = Atmo->GetLastTide();
			const auto Motion = Fog->K2_GetVectorParameterValue(TEXT("MistMotion"));
			if (FMath::Abs(Motion.R - UE_TWO_PI * Tide.CycleTime / TidePeriodSeconds) > .001 || Motion.B <= 0.) return false;
			bool bWaveClock = false;
			TInlineComponentArray<UProceduralMeshComponent*> Meshes(Glacier->Pivot.Get());
			for (const auto* Part : Meshes)
			{
				if (!Part->ComponentHasTag(TEXT("GlacierOcean"))) continue;
				const auto& Data = Part->GetCustomPrimitiveData().Data;
				if (Data.Num() < 31) return false;
				const bool bPeak = Tide.Phase == 2;
				bWaveClock = bPeak ? Data[30] > 17.9f && FMath::Abs(Data[28]) < .1f : Data[30] == 0.f;
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Glacier ocean clock t=%.2fs packet amplitude=%.2fm"), Tide.CycleTime, Data[30]);
			}
			if (!bWaveClock) return false;
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Glacier interior mist PASS (single shell=%.2fm, fog tide=%.2fm)"),
				Atmo->GetCloudShellRadiusCm() * .01, Atmo->GetTideRadiusCm() * .01);
			return true;
		};
		auto CheckRingEclipse = [&]()
		{
			const auto* Shell = FindObjectFast<UStaticMeshComponent>(Atmo, TEXT("GlacierCloudShell"));
			if (!Shell || !Shell->IsVisible() || FMath::Abs(Shell->GetComponentScale().X * 50. - Atmo->GetCloudShellRadiusCm()) > .1) return false;
			const auto* Material = Shell->GetMaterial(0);
			if (!Material || !Material->IsTwoSided() || Material->GetBlendMode() != BLEND_Opaque)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Glacier needs an opaque two-sided cloud shell"));
				return false;
			}
			TInlineComponentArray<UProceduralMeshComponent*> Meshes(Glacier->Pivot.Get());
			for (const auto* Ring : Meshes)
			{
				if (!Ring->ComponentHasTag(TEXT("OrbitalDustRing"))) continue;
				const auto& Data = Ring->GetCustomPrimitiveData().Data;
				if (Data.Num() < 5 || !Ring->GetMaterial(0) || Ring->GetMaterial(0)->GetFName() != TEXT("M_GlacierRing")) return false;
				const FVector Expected = (StageActor->GetSunLocation() - Ring->GetComponentLocation()).GetSafeNormal();
				const FVector Actual = Ring->GetComponentQuat().RotateVector(FVector(Data[0], Data[1], Data[2]));
				if (!Actual.Equals(Expected, .0001) || FMath::Abs(Data[3] - Atmo->GetCloudShellRadiusCm()) > .1f
					|| FMath::Abs(Data[4] * SurfaceR - ReferenceRadius) > .01) return false;
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Glacier ring eclipse PASS (cloud %.2fm, local sun %.3f %.3f %.3f)"),
					Data[3] * .01, Data[0], Data[1], Data[2]);
				return true;
			}
			return false;
		};

		if (SmokePhase == 0)
		{
			StageActor->SetSmokeSolarSimTime(20.0); // Low tide
			const double GapM = (Atmo->GetCloudShellRadiusCm() - SurfaceR) * .01;
			if (FMath::Abs(SurfaceR * .01 - ReferenceRadius) > .01 || FMath::Abs(GapM - 231.75) > .01
				|| FMath::Abs(Glacier->PrimaryZone->GetOuterRadius() * .01 - OuterRadiusM) > .01)
			{
				Fail(TEXT("Glacier radius, low-tide clearance or entry radius mismatch"));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Glacier scale PASS (rock=%.2fm, low gap=%.2fm, entry=%.2fm)"),
				SurfaceR * .01, GapM, Glacier->PrimaryZone->GetOuterRadius() * .01);
			if (!CheckGlacierSite(World, *Glacier, Atmo)) { Fail(TEXT("Glacier site geometry")); return; }
			// Board Skiff directly for flight corridor test.
			Ship->SetRepaired(true);
			Hero->SetActorLocation(Ship->GetActorLocation() + FVector(0, 0, 50), false, nullptr, ETeleportType::TeleportPhysics);
			if (!Hero->TogglePilot(*Ship)) { Fail(TEXT("Could not board Skiff for GlacierTest")); return; }
			LowTideR = Atmo->GetTideRadiusCm();
			if (!CheckRingEclipse()) { Fail(TEXT("Glacier ring low tide eclipse")); return; }
			const FVector Start = Glacier->CurrTransform.TransformPosition(SiteNormal * (Glacier->PrimaryZone->GetOuterRadius() + 5800.f));
			const FVector Inward = -Glacier->CurrTransform.TransformVectorNoScale(SiteNormal);
			Hero->SetActorLocation(Start, false, nullptr, ETeleportType::TeleportPhysics);
			Hero->SetSmokeViewDirection(Inward);
			Hero->RefreshOrbitalFrameAfterTeleport();
			Move->Velocity = Inward * 10500.f;
			EntrySpeed = 10500.f;
			SmokePhase = 1;
			SmokePhaseTime = 0.f;
			return;
		}
		if (SmokePhase == 1) // Coast inward through outer atmosphere and confirm smooth drag deceleration.
		{
			const float DistCm = FVector::Dist(Hero->GetActorLocation(), Glacier->CurrTransform.GetLocation());
			if (Move->Velocity.Size() > EntrySpeed + 250.f)
			{
				Fail(FString::Printf(TEXT("Glacier entry velocity spike: %.1f > %.1f"), Move->Velocity.Size(), EntrySpeed));
				return;
			}
			if (DistCm < Glacier->PrimaryZone->GetOuterRadius() - 8200.f || SmokePhaseTime > 2.2f)
			{
				if (!CheckInteriorMist()) { Fail(TEXT("Glacier low tide mist")); return; }
				const float SpeedNow = Move->Velocity.Size();
				if (SpeedNow >= EntrySpeed * 0.90f)
				{
					Fail(FString::Printf(TEXT("Glacier atmosphere drag too weak: %.1f -> %.1f cm/s"), EntrySpeed, SpeedNow));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Glacier entry drag PASS (%.0f -> %.0f cm/s at dist=%.0fm)"),
					EntrySpeed, SpeedNow, DistCm * 0.01f);
				Hero->SetSmokeControlOverride(true, FVector::ZeroVector, false, true, 0.f);
				SmokePhase = 2;
				SmokePhaseTime = 0.f;
			}
			return;
		}
		if (SmokePhase == 2) // Engage retro-brake, then park on CloudPad and verify storm stability.
		{
			if (Move->Velocity.Size() < 200.f || SmokePhaseTime > 2.0f)
			{
				Hero->SetSmokeControlOverride(false, FVector::ZeroVector, false, false, 0.f);
				// Leaving the seat no longer freezes an airborne hull. Start the drift check on the deck.
				const FVector PadUp = Site.GetUnitAxis(EAxis::Z);
				const FVector AbovePad = Site.TransformPosition(CloudPad) + PadUp * 500.;
				Hero->GetReferenceFrameComponent()->EnterSkiffAttitude(Site.GetRotation());
				Hero->SetActorLocationAndRotation(AbovePad, Site.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
				FVector Descent = -PadUp * 500.;
				FVector LandingVelocity = -PadUp * 50.;
				FSkiffContactResult Landing;
				Ship->ResolveFlightTravel(Descent, LandingVelocity, -PadUp, 980.f, 0.f, false, Landing);
				if (!Landing.bGrounded || (Landing.GroundNormal | PadUp) < .99) { Fail(TEXT("Glacier CloudPad landing failed")); return; }
				Hero->SetActorLocation(AbovePad + Descent, false, nullptr, ETeleportType::TeleportPhysics);
				Hero->RefreshOrbitalFrameAfterTeleport();
				Move->StopMovementImmediately();
				if (!Hero->TogglePilot(*Ship)) { Fail(TEXT("Could not exit Skiff on CloudPad")); return; }
				ParkedRelPos = Glacier->CurrTransform.InverseTransformPosition(Ship->GetActorLocation());
				StageActor->SetSmokeSolarSimTime(115.0); // Peak high tide storm
				HighTideR = Atmo->GetTideRadiusCm();
				if (!CheckInteriorMist()) { Fail(TEXT("Glacier high tide mist")); return; }
				if (!CheckRingEclipse()) { Fail(TEXT("Glacier ring high tide eclipse")); return; }
				if (HighTideR <= LowTideR + 3000.f)
				{
					Fail(FString::Printf(TEXT("Glacier fog tide did not rise: low=%.0f high=%.0f"), LowTideR, HighTideR));
					return;
				}
				SmokePhase = 3;
				SmokePhaseTime = 0.f;
			}
			return;
		}
		if (SmokePhase == 3) // Confirm parked Skiff stays stable during High Tide storm.
		{
			if (SmokePhaseTime >= 1.2f)
			{
				const FVector NowRel = Glacier->CurrTransform.InverseTransformPosition(Ship->GetActorLocation());
				if (FVector::Dist(NowRel, ParkedRelPos) > 5.f)
				{
					Fail(FString::Printf(TEXT("Parked Skiff drifted under storm wind: %.2fcm"), FVector::Dist(NowRel, ParkedRelPos)));
					return;
				}
				// Verify updraft during rising tide (t=77.5) and downdraft during receding (t=157.5).
				const auto Up = Atmo->SampleAtWorld(Site.TransformPosition(CloudPad + FVector(10, 0, 15)), 77.5);
				const auto Down = Atmo->SampleAtWorld(Site.TransformPosition(CloudPad + FVector(10, 0, 15)), 157.5);
				const FVector WorldUp = Glacier->CurrTransform.TransformVectorNoScale(SiteNormal);
				if ((Glacier->CurrTransform.TransformVectorNoScale(Up.WindVelocityLocalCm) | WorldUp) <= 100.f
					|| (Glacier->CurrTransform.TransformVectorNoScale(Down.WindVelocityLocalCm) | WorldUp) >= -100.f)
				{
					Fail(TEXT("Glacier rising/receding vertical airflow sign mismatch"));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Glacier tide & parked stability PASS (low=%.0fm high=%.0fm)"),
					LowTideR * 0.01f, HighTideR * 0.01f);
				SmokePhase = 5;
				SmokePhaseTime = 0.f;
			}
			return;
		}
		if (SmokePhase == 5 || SmokePhase == 6)
		{
			static TWeakObjectPtr<UProceduralMeshComponent> Deck;
			const double Side = SmokePhase == 5 ? 1. : -1.;
			const double Half = OrbitalDustRing::HalfThickness(SurfaceR);
			if (SmokePhaseTime <= DeltaSeconds + .0001f)
			{
				Deck = nullptr;
				TInlineComponentArray<UProceduralMeshComponent*> Meshes(Glacier->Pivot.Get());
				for (auto* Mesh : Meshes)
				{
					if (Mesh->ComponentHasTag(TEXT("OrbitalDustRing"))) Deck = Mesh;
				}
				if (!Deck.IsValid()) { Fail(TEXT("Glacier ring mesh missing")); return; }
				const auto* Section = Deck->GetProcMeshSection(0);
				if (!Section || Section->ProcVertexBuffer.Num() < 2) { Fail(TEXT("Glacier ring section missing")); return; }
				const double Radius = FMath::Lerp(Section->ProcVertexBuffer[0].Position.Size2D(),
					Section->ProcVertexBuffer[1].Position.Size2D(), Side > 0. ? .25 : .75);
				Hero->SetActorLocation(Deck->GetComponentTransform().TransformPosition({Radius, 0., Side * (Half + 250.)}),
					false, nullptr, ETeleportType::TeleportPhysics);
				Move->StopMovementImmediately();
				Hero->RefreshOrbitalFrameAfterTeleport();
				Move->Velocity = Deck->GetUpVector() * (-Side * 400.);
				return;
			}
			if (!Deck.IsValid()) { Fail(TEXT("Glacier ring lost")); return; }
			if (SmokePhaseTime < .75f) return;
			const FVector Local = Deck->GetComponentTransform().InverseTransformPosition(Hero->GetActorLocation());
			if (Hero->IsInZeroG() || !Hero->IsReferenceCoRotating() || Hero->GetReferenceBodyIndex() != 2
				|| !Move->IsMovingOnGround() || Move->CurrentFloor.HitResult.GetComponent() != Deck.Get()
				|| (Hero->GetBodyQuat().GetUpVector() | Deck->GetUpVector()) * Side < .98
				|| Local.Z * Side <= Half)
			{
				Fail(FString::Printf(TEXT("Glacier ring landing failed side=%.0f pos=%s"), Side, *Local.ToString()));
				return;
			}
			if (SmokePhaseTime < 1.5f)
			{
				Hero->AddMovementInput(Deck->GetRightVector(), 1.f, true);
				return;
			}
			if (Local.Y < 100.) { Fail(TEXT("Glacier ring walk did not advance")); return; }
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Glacier ring walk PASS side=%.0f travel=%.1fcm"), Side, Local.Y);
			if (SmokePhase == 6) Hero->RecallToStartBay();
			SmokePhase = SmokePhase == 5 ? 6 : 4;
			SmokePhaseTime = 0.f;
			return;
		}
		if (SmokePhase == 4)
		{
			if (SmokePhaseTime >= 0.5f)
			{
				if (Hero->GetReferenceBodyIndex() != 1 || FVector::Dist(Hero->GetActorLocation(), Glacier->CurrTransform.GetLocation()) < Atmo->GetOuterRadiusCm() * 2.f)
				{
					Fail(TEXT("B recall from Glacier did not return cleanly to Oasis"));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Glacier flight & tide PASS"));
				bOrbitalSmokeActive = false;
				UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, true);
			}
			return;
		}
		return;
	}

	const float MaxPhaseTime = ((SmokePhase >= 50 && SmokePhase <= 56) || SmokePhase == 80 || SmokePhase == 81) ? 18.f : 12.f;
	if (SmokePhaseTime > MaxPhaseTime || SmokeFrames > 6000 + FMath::CeilToInt(50.f / FMath::Max(DeltaSeconds, .001f)))
	{
		Fail(TEXT("Timeout"));
		return;
	}

	if (SmokePhase >= 30 && SmokePhase < 50)
	{
		TickOrbitalReliquarySmoke(World, GM, StageActor, Hero, Move, PC, DeltaSeconds);
		return;
	}

	if (FParse::Param(FCommandLine::Get(), TEXT("ReliquaryOnly")))
	{
		if (SmokePhase == 0)
		{
			if (SmokePhaseTime < 0.35f) return;
			const FOrbitalBodyRuntime* Cube = StageActor ? StageActor->GetBody(4) : nullptr;
			if (!Cube || StageActor->GetTargets().IsEmpty() || !StageActor->GetTargets()[0])
			{
				Fail(TEXT("Missing Reliquary or target core 0 for ReliquaryOnly"));
				return;
			}
			FDamageEvent DmgEvent;
			StageActor->GetTargets()[0]->TakeDamage(1000.f, DmgEvent, PC, Hero);
			Hero->SetActorLocation(Cube->CurrTransform.TransformPosition({-34500., 0., FOrbitalReliquary::RingDeckZ + 180.}),
				false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			Hero->RefreshOrbitalFrameAfterTeleport();
			SmokePhase = 30;
			SmokePhaseTime = 0.f;
			return;
		}
	}

	switch (SmokePhase)
	{
	case 0: // Verify Sun + ordered orbits + spawn inside Orbit 2 Oasis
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
		if (!CheckEphemerides(Bodies) ||
			(FParse::Param(FCommandLine::Get(), TEXT("OrbitalScaleTest")) && !CheckDetailGrid(World)))
		{
			Fail(TEXT("Orbital velocity or detail residency regression"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Ephemeris PASS 1x/100x radii, off-axis point velocities, pause/half/double rate"));
		if (Bodies.Num() != 5 || StageActor->GetTotalTargetCount() != 9)
		{
			Fail(FString::Printf(TEXT("Expected 5 orbital bodies and 9 cores, got bodies=%d cores=%d"),
				Bodies.Num(), StageActor->GetTotalTargetCount()));
			return;
		}
		if (StageActor->GetMonolithCubes().Num() != 8)
		{
			Fail(FString::Printf(TEXT("Expected 8 shootable monolith cubes, got %d"), StageActor->GetMonolithCubes().Num()));
			return;
		}
		{
			AOrbitalMonolithCube* TestCube = StageActor->GetMonolithCubes()[0];
			FDamageEvent MonoDmg;
			if (!TestCube || TestCube->TakeDamage(10.f, MonoDmg, PC, Hero) <= 0.f || !TestCube->IsBroken() ||
				(TestCube->GetGlowLight() && TestCube->GetGlowLight()->IsVisible()) ||
				TestCube->TakeDamage(10.f, MonoDmg, PC, Hero) != 0.f)
			{
				Fail(TEXT("Monolith cube shatter or single-drop guard failed"));
				return;
			}
			int32 DroppedUranium = 0;
			for (TActorIterator<AERItemPickup> It(World); It; ++It)
			{
				if (IsValid(*It) && It->GetItemId() == TEXT("UraniumCell") && It->GetCount() == 1)
				{
					++DroppedUranium;
					It->Destroy();
				}
			}
			if (DroppedUranium != 1)
			{
				Fail(FString::Printf(TEXT("Expected 1 UraniumCell drop from monolith cube, got %d"), DroppedUranium));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Monolith top cube shoot -> UraniumCell drop PASS (count=8)"));
		}
		if (Bodies[0].BodyKind != EOrbitalBodyKind::Planet ||
			Bodies[1].BodyKind != EOrbitalBodyKind::BarrelStation ||
			Bodies[2].BodyKind != EOrbitalBodyKind::Planet ||
			Bodies[3].BodyKind != EOrbitalBodyKind::WheelStation ||
			Bodies[4].BodyKind != EOrbitalBodyKind::Reliquary || !Bodies[4].PrimaryZone.IsValid() ||
			StageActor->GetReliquary().ResidentSections() != 0)
		{
			Fail(TEXT("Expected Caldera, Oasis, Glacier, Meridian and an unloaded Reliquary"));
			return;
		}
		// Lighting must be authored as Editor Actors in Lvl_Cosmos. PIE only binds them, so the
		// world loaded from the map must already contain the physical solar PointLight Actor.
		int32 DirectionalLightCount = 0;
		for (TActorIterator<ADirectionalLight> It(World); It; ++It)
		{
			if (IsValid(*It))
			{
				++DirectionalLightCount;
			}
		}
		if (DirectionalLightCount != 0)
		{
			Fail(FString::Printf(TEXT("Lvl_Cosmos contains %d directional light(s); the central star must be the only key source"), DirectionalLightCount));
			return;
		}
		AOrbitalSolarPointLight* SolarLight = nullptr;
		int32 SolarLightCount = 0;
		for (TActorIterator<AOrbitalSolarPointLight> It(World); It; ++It)
		{
			if (IsValid(*It))
			{
				if (!SolarLight) SolarLight = *It;
				++SolarLightCount;
			}
		}
		const UPointLightComponent* SolarKey = SolarLight ? SolarLight->PointLightComponent.Get() : nullptr;
		const AOrbitalSunActor* SunActor = StageActor->GetSunActor();
		if (!SolarLight || SolarLightCount != 1 || !SolarKey || !SunActor ||
			SolarLight->GetAttachParentActor() != SunActor ||
			!SolarLight->GetActorLocation().Equals(SunActor->GetActorLocation(), 1.0))
		{
			Fail(FString::Printf(TEXT("Missing editor-authored solar PointLight Actor (%d found, attached=%s)"), SolarLightCount,
				SolarLight && SolarLight->GetAttachParentActor() ? *SolarLight->GetAttachParentActor()->GetName() : TEXT("none")));
			return;
		}
		if (!SolarKey->bUseInverseSquaredFalloff || SolarKey->IntensityUnits != ELightUnits::Candelas ||
			SolarKey->Intensity < OrbitalLighting::SolarKeyCandelas * 0.99f ||
			SolarKey->Intensity > OrbitalLighting::SolarKeyCandelas * 1.01f ||
			!SolarKey->bUseTemperature ||
			FMath::Abs(SolarKey->Temperature - OrbitalLighting::SolarKeyTemperatureKelvin) > 1.f ||
			SolarKey->AttenuationRadius < OrbitalLighting::SolarKeyAttenuationRadius * 0.99f ||
			FMath::Abs(SolarKey->SourceRadius - OrbitalLighting::SolarKeySourceRadius) > 1.f ||
			FMath::Abs(SunActor->SunRadius - OrbitalLighting::PhotosphereRadius) > 1.f ||
			!SolarKey->CastShadows || !SolarKey->CastDynamicShadows || SolarKey->Mobility != EComponentMobility::Movable)
		{
			Fail(FString::Printf(TEXT("Solar key light is not the calibrated inverse-square point light: inverseSq=%d units=%d intensity=%.0f temp=%.0f radius=%.0f sourceRadius=%.0f shadows=%d"),
				SolarKey->bUseInverseSquaredFalloff ? 1 : 0, int32(SolarKey->IntensityUnits), SolarKey->Intensity,
				SolarKey->Temperature, SolarKey->AttenuationRadius, SolarKey->SourceRadius, SolarKey->CastShadows ? 1 : 0));
			return;
		}
		if (SunActor->FindComponentByClass<ULightComponent>() != nullptr)
		{
			Fail(TEXT("AOrbitalSunActor still owns a light component; the key light must be the separate Editor PointLight Actor"));
			return;
		}
		APostProcessVolume* OrbitalPP = nullptr;
		for (TActorIterator<APostProcessVolume> It(World); It; ++It)
		{
			if (IsValid(*It) && It->bUnbound)
			{
				OrbitalPP = *It;
				break;
			}
		}
		if (!OrbitalPP || !OrbitalPP->Settings.bOverride_AutoExposureMinBrightness ||
			!OrbitalPP->Settings.bOverride_AutoExposureMaxBrightness ||
			FMath::Abs(OrbitalPP->Settings.AutoExposureMinBrightness - OrbitalLighting::OrbitalExposureMinEV100) > 0.05f ||
			FMath::Abs(OrbitalPP->Settings.AutoExposureMaxBrightness - OrbitalLighting::OrbitalExposureMaxEV100) > 0.05f)
		{
			Fail(FString::Printf(TEXT("Orbital post-process EV range mismatch: %.2f..%.2f (expected %.2f..%.2f)"),
				OrbitalPP ? OrbitalPP->Settings.AutoExposureMinBrightness : 0.f,
				OrbitalPP ? OrbitalPP->Settings.AutoExposureMaxBrightness : 0.f,
				OrbitalLighting::OrbitalExposureMinEV100, OrbitalLighting::OrbitalExposureMaxEV100));
			return;
		}
		int32 PhysicalHabitatLights = 0;
		for (TActorIterator<AOrbitalHabitat> HabIt(World); HabIt; ++HabIt)
		{
			auto* Windows = Cast<UMaterialInstanceDynamic>(SolarKey->LightFunctionMaterial.Get());
			const UStaticMeshComponent* Hull = HabIt->GetStaticMeshComponent();
			const auto& Data = Hull->GetCustomPrimitiveData().Data;
			if (!Windows || Windows->GetMaterial()->GetFName() != TEXT("M_OasisSunWindows") ||
				!FMath::IsNearlyEqual(Windows->K2_GetScalarParameterValue(TEXT("Transmission")), HabIt->WindowTransmission) ||
				!FMath::IsNearlyEqual(Windows->K2_GetScalarParameterValue(TEXT("SunlitGain")), HabIt->SunlitGain) ||
				Data.IsEmpty() || !FMath::IsNearlyEqual(Data[0], HabIt->AxialStripBrightness))
			{
				Fail(TEXT("Oasis window projection or truss power missing"));
				return;
			}
			TInlineComponentArray<ULocalFogVolumeComponent*> Haze(*HabIt);
			const USpotLightComponent* Beam = StageActor->GetCanopySun();
			auto* BeamMask = Beam ? Cast<UMaterialInstanceDynamic>(Beam->LightFunctionMaterial.Get()) : nullptr;
			if (!BeamMask || !Beam->CastShadows || !Beam->IsVisible() || Hull->CastShadow ||
				!Beam->GetComponentLocation().Equals(SolarKey->GetComponentLocation(), 1.) ||
				(Beam->GetForwardVector() | (HabIt->GetActorLocation() - Beam->GetComponentLocation()).GetSafeNormal()) < .9999 ||
				BeamMask->K2_GetScalarParameterValue(TEXT("SunPass")) != 1.f ||
				Windows->K2_GetScalarParameterValue(TEXT("SunPass")) != -1.f)
			{
				Fail(TEXT("Oasis solar shadow projection is missing or duplicated"));
				return;
			}
			int32 Atmospheres = 0;
			for (TActorIterator<AOrbitalOasisAtmosphere> It(World); It; ++It)
			{
				if (It->GetAttachParentActor() == *HabIt && It->HasLocalEffect() &&
					It->GetActorTransform().Equals(HabIt->GetActorTransform(), .01)) ++Atmospheres;
			}
			if (Atmospheres != 1)
			{
				Fail(TEXT("Expected one bounded Oasis atmosphere attached to the habitat"));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis solar shadow split and local atmosphere PASS"));
			{
				const UDirectionalLightComponent* LocalSun = StageActor->GetLocalSolarSun();
				auto* LocalMask = LocalSun ? Cast<UMaterialInstanceDynamic>(LocalSun->LightFunctionMaterial.Get()) : nullptr;
				const APlayerController* CheckPC = World->GetFirstPlayerController();
				const AActor* CheckTarget = CheckPC ? CheckPC->GetViewTarget() : nullptr;
				const FVector AnchorPos = CheckTarget ? CheckTarget->GetActorLocation() : (CheckPC && CheckPC->GetPawn() ? CheckPC->GetPawn()->GetActorLocation() : HabIt->GetActorLocation());
				const FVector SunToAnchor = (AnchorPos - SolarKey->GetComponentLocation()).GetSafeNormal();
				const double DistMeters = FMath::Max(1.0, (AnchorPos - SolarKey->GetComponentLocation()).Size() * 0.01);
				const double ExpectedLux = double(OrbitalLighting::SolarKeyCandelas) / (DistMeters * DistMeters);
				if (!LocalSun || !LocalSun->IsVisible() || !LocalSun->CastShadows || !LocalSun->CastDynamicShadows ||
					!LocalSun->LightingChannels.bChannel0 || LocalSun->LightingChannels.bChannel1 || LocalSun->LightingChannels.bChannel2 ||
					LocalSun->IndirectLightingIntensity != 0.f || !LocalMask ||
					LocalMask->GetMaterial()->GetFName() != TEXT("M_OasisSunWindows") ||
					LocalMask->K2_GetScalarParameterValue(TEXT("LocalMode")) != 1.f ||
					LocalMask->K2_GetScalarParameterValue(TEXT("LocalRadius")) <= 100000.f ||
					Windows->K2_GetScalarParameterValue(TEXT("LocalMode")) != -1.f ||
					!FMath::IsNearlyEqual(Windows->K2_GetScalarParameterValue(TEXT("LocalRadius")), LocalMask->K2_GetScalarParameterValue(TEXT("LocalRadius")), 1.f) ||
					(LocalSun->GetForwardVector() | SunToAnchor) < 0.999 ||
					FMath::Abs(double(LocalSun->Intensity) - ExpectedLux) > ExpectedLux * 0.05)
				{
					Fail(FString::Printf(TEXT("LocalSolarSun partition check failed: valid=%d vis=%d shadow=%d ch=(%d,%d,%d) gi=%.2f dot=%.5f lux=%.7f exp=%.7f localMode=%.1f keyMode=%.1f localRad=%.0f"),
						LocalSun ? 1 : 0,
						LocalSun && LocalSun->IsVisible() ? 1 : 0,
						LocalSun && LocalSun->CastShadows ? 1 : 0,
						LocalSun && LocalSun->LightingChannels.bChannel0 ? 1 : 0,
						LocalSun && LocalSun->LightingChannels.bChannel1 ? 1 : 0,
						LocalSun && LocalSun->LightingChannels.bChannel2 ? 1 : 0,
						LocalSun ? LocalSun->IndirectLightingIntensity : -1.f,
						LocalSun ? (LocalSun->GetForwardVector() | SunToAnchor) : 0.0,
						LocalSun ? LocalSun->Intensity : -1.f,
						ExpectedLux,
						LocalMask ? LocalMask->K2_GetScalarParameterValue(TEXT("LocalMode")) : 99.f,
						Windows ? Windows->K2_GetScalarParameterValue(TEXT("LocalMode")) : 99.f,
						LocalMask ? LocalMask->K2_GetScalarParameterValue(TEXT("LocalRadius")) : -1.f));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Local solar VSM clipmap partition PASS lux=%.7f angle=%.3f rad=%.0f"),
					LocalSun->Intensity, LocalSun->LightSourceAngle, LocalMask->K2_GetScalarParameterValue(TEXT("LocalRadius")));
			}
			if (Haze.Num() != 18)
			{
				Fail(TEXT("Missing Oasis local haze volumes"));
				return;
			}
			for (const ULocalFogVolumeComponent* Fog : Haze)
			{
				const FVector P = Fog->GetRelativeLocation();
				const double R = Fog->GetRelativeScale3D().GetAbsMax() * ULocalFogVolumeComponent::GetBaseVolumeSize();
				if (Fog->GetAttachParent() != Hull || R <= 0. || FMath::Abs(P.X) + R > 88000. ||
					FMath::Sqrt(P.Y*P.Y + P.Z*P.Z) + R > 45000. || Fog->IsVisible() != (HabIt->InteriorHaze > 0.f))
				{
					Fail(TEXT("Oasis local haze escaped the hull or has incorrect visibility"));
					return;
				}
			}
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis local haze PASS volumes=%d haze=%.2f sunlitGain=%.2f"),
				Haze.Num(), HabIt->InteriorHaze, HabIt->SunlitGain);
			for (FName Slot : {FName(TEXT("IceLight")), FName(TEXT("Beacon"))})
			{
				if (GetFNameSafe(Hull->GetMaterial(Hull->GetMaterialIndex(Slot))) != TEXT("M_OasisStrip"))
				{
					Fail(TEXT("Oasis missing dimmable truss surface"));
					return;
				}
			}
			TInlineComponentArray<UPointLightComponent*> HabitatLights(*HabIt);
			for (UPointLightComponent* Light : HabitatLights)
			{
				if (!Light || !Light->GetName().StartsWith(TEXT("AxialLight"))) continue;
				++PhysicalHabitatLights;
				if (!Light->CastShadows || !Light->bUseInverseSquaredFalloff || Light->IntensityUnits != ELightUnits::Candelas ||
					!FMath::IsNearlyEqual(Light->Intensity, OrbitalLighting::HabitatAxialCandelas * HabIt->AxialStripBrightness, .1f) ||
					Light->SourceLength != OrbitalLighting::HabitatAxialLength ||
					FMath::Abs(Light->GetRelativeRotation().Quaternion().GetAxisZ().X) < .999)
				{
					Fail(FString::Printf(TEXT("Habitat %s is not a secondary physical point light (inverseSq=%d units=%d intensity=%.0f)"),
						*Light->GetName(), Light->bUseInverseSquaredFalloff ? 1 : 0, int32(Light->IntensityUnits), Light->Intensity));
					return;
				}
			}
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis lighting PASS transmission=%.2f strip=%.2f length=%.0fcm"),
				HabIt->WindowTransmission, HabIt->AxialStripBrightness, OrbitalLighting::HabitatAxialLength);
		}
		if (PhysicalHabitatLights < 5)
		{
			Fail(FString::Printf(TEXT("Expected 5 editor-authored physical habitat fill lights, got %d"), PhysicalHabitatLights));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Editor lighting rig PASS: SolarPointLight cd=%.0f temp=%.0fK source=%.0fcm, dynamicShadows=1 directional=0, habitatFill=%d"),
			SolarKey->Intensity, SolarKey->Temperature, SolarKey->SourceRadius, PhysicalHabitatLights);
		for (int32 I = 0; I + 1 < Bodies.Num(); ++I)
		{
			if (Bodies[I].Orbit.SemiMajorAxis >= Bodies[I + 1].Orbit.SemiMajorAxis ||
				Bodies[I].Orbit.OrbitalPeriodSeconds >= Bodies[I + 1].Orbit.OrbitalPeriodSeconds)
			{
				Fail(TEXT("Orbital radii or periods are not strictly increasing outward"));
				return;
			}
		}

		GSmokeInitBodyPos.SetNum(Bodies.Num());
		for (int32 I = 0; I < Bodies.Num(); ++I)
		{
			GSmokeInitBodyPos[I] = Bodies[I].CurrTransform.GetLocation();
		}
		GSmokeInitHeroRelOasis = Bodies[1].CurrTransform.InverseTransformPosition(Hero->GetActorLocation());
		const auto* Home = Cast<AOrbitalHabitat>(Bodies[1].PrimaryActor.Get());
		const auto* Hall = Home ? Home->HallBase.Get() : nullptr;
		if (!Hall || Hall->GetAttachParentActor() != Home) { Fail(TEXT("Missing attached Oasis Hall")); return; }
		TInlineComponentArray<UPointLightComponent*> HallLights(Hall);
		if (HallLights.Num() < 7) { Fail(TEXT("Missing editable Hall lights")); return; }
		for (const auto* Light : HallLights)
			if (!Light->IsRegistered() || Light->Mobility != EComponentMobility::Movable)
			{ Fail(TEXT("Hall light cannot ride the habitat")); return; }
		const bool bStartInside = UGameplayStatics::GetIntOption(GM->OptionsString, TEXT("HallBase"), Home->bStartInHall ? 1 : 0) != 0;
		GHallStart = bStartInside;
		const FTransform Deck = Hall->GetActorTransform();
		const FVector SpawnPoint = bStartInside ? Deck.InverseTransformPosition(Hero->GetActorLocation()) : GSmokeInitHeroRelOasis;
		const FVector Expected = bStartInside ? Hall->HomeMarker->GetRelativeLocation() : FVector(OrbitalOasisLayout::PadSpawnLocalX, 0., 0.);
		if (FVector::Dist2D(SpawnPoint, Expected) > 75. || (bStartInside &&
			Move->CurrentFloor.HitResult.GetActor() != Hall))
		{
			Fail(FString::Printf(TEXT("Wrong Hall/trail spawn %s"), *SpawnPoint.ToString()));
			return;
		}
		// Probe the glass separately from the projecting piers and the high rear corners.
		auto CheckShell = [&](FVector Start, FVector End, FName Tag)
		{
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(Hit, Deck.TransformPosition(Start),
				Deck.TransformPosition(End), ECC_Pawn) || Hit.GetActor() != Hall ||
				!Hit.GetComponent() || !Hit.GetComponent()->ComponentHasTag(Tag))
			{
				Fail(FString::Printf(TEXT("Hall %s collision %s to %s hit %s"), *Tag.ToString(),
					*Start.ToCompactString(), *End.ToCompactString(), *GetNameSafe(Hit.GetComponent())));
				return false;
			}
			return true;
		};
		const double Peak = Hall->Shape.SpireHeight*100.;
		const double CrownX = -OrbitalHall::Half + Hall->Shape.CrownDepth*100.;
		const double MouthY = Hall->Shape.SkylightWidth*30.;
		const double FootY = OrbitalHall::Half + Hall->Shape.FootFlare*23.;
		const double PierZ = FMath::Lerp(OrbitalHall::Threshold+1200., Peak, .69);
		for (double S : {-1., 1.})
		{
			if (!CheckShell({S*5100., 0., 3650.}, {S*3800., 0., 3650.}, TEXT("HallGlass")) ||
				!CheckShell({0., S*5400., 1700.}, {0., S*3800., 1700.}, TEXT("HallVault")) ||
				!CheckShell({0., S*2000., Peak+300.}, {0., S*2000., 2600.}, TEXT("HallVault")) ||
				!CheckShell({4900., S*325., PierZ}, {4400., S*325., PierZ}, TEXT("HallVault")) ||
				!CheckShell({-4800., S*4150., Peak-50.}, {-4350., S*4150., Peak-50.}, TEXT("HallVault"))) return;
			// All four feet extend outside the former vertical wall planes.
			if (!CheckShell({5600., S*FootY, 200.}, {4000., S*FootY, 200.}, TEXT("HallVault")) ||
				!CheckShell({-6300., S*FootY, 200.}, {-4450., S*FootY, 200.}, TEXT("HallVault"))) return;
			// Follow the aperture and the concrete return when the profile changes.
			if (!CheckShell({3200., S*900., Peak+300.}, {3200., S*900., 2600.}, TEXT("HallVault")) ||
				!CheckShell({CrownX+300., S*MouthY, Peak+300.}, {CrownX+300., S*MouthY, Peak-150.}, TEXT("HallGlass")) ||
				!CheckShell({CrownX-100., S*3000., Peak+300.}, {CrownX-100., S*3000., Peak-50.}, TEXT("HallVault"))) return;
		}
		if (!CheckShell({-4200., 0., Peak+300.}, {-4200., 0., Peak-50.}, TEXT("HallVault")) ||
			!CheckShell({4900., 0., PierZ}, {4100., 0., PierZ}, TEXT("HallGlass")) ||
			!CheckShell({0., 0., Peak+300.}, {0., 0., Peak-150.}, TEXT("HallGlass")) ||
			!CheckShell({3800., 0., Peak+300.}, {3800., 0., Peak-150.}, TEXT("HallGlass"))) return;
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis Hall shell and %s spawn PASS"), bStartInside ? TEXT("interior") : TEXT("trail"));
		if (const UCameraComponent* Cam = Hero->GetFirstPersonCameraComponent())
		{
			GSmokeInitCamRelOasis = Bodies[1].CurrTransform.InverseTransformPosition(Cam->GetComponentLocation());
		}
		// Sample one level-2 Megaplant instance AND verify the streamed meadow carpet right around spawn.
		for (TActorIterator<AOrbitalHabitat> FollowIt(World); FollowIt; ++FollowIt)
		{
			const AOrbitalHabitat* Hab = *FollowIt;
			if (const UOrbitalMeadowStreamer* Streamer = Hab->MeadowStreamer)
			{
				const int32 NearGrass = Streamer->GetActiveNearGrassCount();
				const int32 NearFlowers = Streamer->GetActiveNearFlowerCount();
				const int32 FineGrass = Streamer->GetActiveFineGrassCount();
				const int32 MidGrass = Streamer->GetActiveMidGrassCount();
				const int32 MidFlowers = Streamer->GetActiveMidFlowerCount();
				const int32 FarGrass = Streamer->GetActiveFarGrassCount();
				const int32 FarFlowers = Streamer->GetActiveFarFlowerCount();
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis streamed meadow at spawn: nearGrass=%d nearFlowers=%d fineGrass=%d midGrass=%d midFlowers=%d farGrass=%d farFlowers=%d cells=%d localWind=%d"),
					NearGrass, NearFlowers, FineGrass, MidGrass, MidFlowers, FarGrass, FarFlowers, Streamer->GetActiveCellCount(), Streamer->HasLocalWindMaterials() ? 1 : 0);
				if (!Streamer->IsStreamingActive() || NearGrass < 14000 || NearFlowers < 6000 || MidGrass < 4000 || FarGrass < 3000 || !Streamer->HasLocalWindMaterials())
				{
					Fail(FString::Printf(TEXT("Streamed Oasis meadow too sparse at spawn: active=%d nearGrass=%d nearFlowers=%d fineGrass=%d midGrass=%d farGrass=%d localWind=%d"),
						Streamer->IsStreamingActive() ? 1 : 0, NearGrass, NearFlowers, FineGrass, MidGrass, FarGrass, Streamer->HasLocalWindMaterials() ? 1 : 0));
					return;
				}
				const FTransform HabT = Hab->GetActorTransform();
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis meadow radii fine=%.1f near=%.1f mid=%.1f..%.1f farInner=%.1f wholeCells=%d desiredFar=%d"),
					Streamer->FineGrassRadiusMeters, Streamer->NearRadiusMeters, Streamer->MidInnerRadiusMeters,
					Streamer->MidOuterRadiusMeters, Streamer->FarInnerRadiusMeters,
					Streamer->GetWholeHabitatCellCount(), Streamer->GetFarDesiredCellCount());
				if (!Streamer->IsViewerInsideHabitat() || Streamer->GetFarDesiredCellCount() != Streamer->GetWholeHabitatCellCount())
				{
					Fail(FString::Printf(TEXT("Oasis meadow is not whole-habitat from an inside viewpoint (inside=%d desiredFar=%d whole=%d)"),
						Streamer->IsViewerInsideHabitat() ? 1 : 0, Streamer->GetFarDesiredCellCount(), Streamer->GetWholeHabitatCellCount()));
					return;
				}
				TInlineComponentArray<UInstancedStaticMeshComponent*> StreamedComps(Hab);
				for (const UInstancedStaticMeshComponent* Comp : StreamedComps)
				{
					if (!Comp) continue;
					const FString CName = Comp->GetName();
					if (!CName.StartsWith(TEXT("OasisNear_")) && !CName.StartsWith(TEXT("OasisFine_"))
						&& !CName.StartsWith(TEXT("OasisMid_")) && !CName.StartsWith(TEXT("OasisFar_")))
					{
						continue;
					}
					const auto& Fade = Comp->GetCustomPrimitiveData().Data;
					const bool bFar = CName.StartsWith(TEXT("OasisFar_"));
					int32 StartCm, EndCm;
					Comp->GetCullDistances(StartCm, EndCm);
					if (bFar)
					{
						// Far grass/flowers cover the whole habitat: they fade in from Mid but never
						// fade out at a radius, and their instance cull range exceeds the ~1.98 km interior.
						if (Fade.Num() < 8 || Fade[4] <= 0.f || Fade[5] <= Fade[4] || Fade[6] != 0.f || Fade[7] != 0.f
							|| StartCm < 200000 || EndCm <= StartCm)
						{
							Fail(FString::Printf(TEXT("Oasis whole-habitat far fade/cull mismatch %s start=%d end=%d"),
								*CName, StartCm, EndCm));
							return;
						}
					}
					else
					{
						const float Radius = CName.StartsWith(TEXT("OasisMid_")) ? Streamer->MidOuterRadiusMeters :
							CName.StartsWith(TEXT("OasisFine_")) ? Streamer->FineGrassRadiusMeters : Streamer->NearRadiusMeters;
						if (Fade.Num() < 8 || Fade[7] != Radius || Fade[6] * 100.f > StartCm + 1 ||
							EndCm <= Radius * 100.f || Fade[4] > Fade[5] || Fade[5] > Fade[6] || Fade[6] > Fade[7])
						{
							Fail(FString::Printf(TEXT("Oasis fade/cull mismatch %s radius=%.1f end=%d"), *CName, Radius, EndCm));
							return;
						}
					}
					if (Comp->CastShadow || Comp->CanEverAffectNavigation() || Comp->bAffectDistanceFieldLighting || Comp->bVisibleInRayTracing)
					{
						Fail(FString::Printf(TEXT("Streamed meadow %s has expensive flags shadow=%d nav=%d df=%d rt=%d"),
							*CName, Comp->CastShadow ? 1 : 0, Comp->CanEverAffectNavigation() ? 1 : 0,
							Comp->bAffectDistanceFieldLighting ? 1 : 0, Comp->bVisibleInRayTracing ? 1 : 0));
						return;
					}
					const int32 NCheck = FMath::Min(Comp->GetInstanceCount(), 64);
					for (int32 K = 0; K < NCheck; ++K)
					{
						FTransform P;
						if (!Comp->GetInstanceTransform(K, P, true)) continue;
						const FBox InstanceBox = Comp->GetStaticMesh()->GetBounds().GetBox().TransformBy(P);
						const FBox BatchBox = Comp->CalcBounds(Comp->GetComponentTransform()).GetBox().ExpandBy(0.1);
						if (!BatchBox.IsInsideOrOn(InstanceBox.Min) || !BatchBox.IsInsideOrOn(InstanceBox.Max))
						{
							Fail(FString::Printf(TEXT("Streamed instance outside batch bounds: %s[%d]"), *CName, K));
							return;
						}
						const FVector L = HabT.InverseTransformPosition(P.GetLocation());
						const FVector Rad(0, L.Y, L.Z);
						const FVector Up = HabT.InverseTransformVectorNoScale(P.GetUnitAxis(EAxis::Z));
						const double Ang = FMath::Atan2(-L.Y, -L.Z);
						if (FMath::Cos(3 * Ang) <= 0 || Rad.Size() < 43900 || Rad.Size() > 45030 ||
							(Rad.GetSafeNormal() | Up) > -.86 || Hall->Shape.InClearing(Deck.InverseTransformPosition(P.GetLocation()), 0.))
						{
							Fail(FString::Printf(TEXT("Streamed meadow %s[%d] misplaced %s"), *CName, K, *L.ToCompactString()));
							return;
						}
					}
				}
			}
			else
			{
				Fail(TEXT("Oasis missing UOrbitalMeadowStreamer"));
				return;
			}
			TInlineComponentArray<UInstancedSkinnedMeshComponent*> Skinned(Hab);
			for (UInstancedSkinnedMeshComponent* Group : Skinned)
			{
				FTransform Plant;
				if (!Group || Group->GetInstanceCount() <= 0) continue;
				GSmokeMeadowTreeComponent = Group;
				GSmokeMeadowTreeId = Group->GetInstanceId(0);
				if (Group->GetInstanceTransform(GSmokeMeadowTreeId, Plant, true))
				{
					GSmokeInitMeadowTreeRelOasis = Bodies[1].CurrTransform.InverseTransformPosition(Plant.GetLocation());
				}
				break;
			}
			break;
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
	case 1: // Verify orbital travel and Oasis carry before departure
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
		for (int32 I = 0; I < Bodies.Num(); ++I)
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
		if (UInstancedSkinnedMeshComponent* Mega = GSmokeMeadowTreeComponent.Get())
		{
			FTransform Plant;
			if (!Mega->GetInstanceTransform(GSmokeMeadowTreeId, Plant, true))
			{
				Fail(TEXT("Megaplant instance lost its transform during orbit"));
				return;
			}
			const double Drift = FVector::Dist(Bodies[1].CurrTransform.InverseTransformPosition(Plant.GetLocation()), GSmokeInitMeadowTreeRelOasis);
			if (Drift > 50.0)
			{
				Fail(FString::Printf(TEXT("Megaplant instance drifted relative to orbiting Oasis: delta=%.2f cm"), Drift));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis Megaplant instance rides orbit drift=%.2f cm"), Drift);
		}
		else
		{
			Fail(TEXT("No level-2 Megaplant skinned batch found in Oasis"));
			return;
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
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] 5-Orbit motion + Oasis reference carry PASS (Oasis moved %.0f cm, rel drift %.1f cm)"),
			FVector::Dist(Bodies[1].CurrTransform.GetLocation(), GSmokeInitBodyPos[1]),
			FVector::Dist(RelOasisNow, GSmokeInitHeroRelOasis));

		if (!Ship || !Ship->HasHull() || Ship->GetAttachParentActor() != Bodies[1].Pivot.Get() || Ship->CanBoard(*Hero)
			|| !CheckCanopy(*Ship, ECanopyPose::Stowed))
		{
			Fail(TEXT("Skiff missing, unmoored, canopy not stowed or reachable from outside the cockpit"));
			return;
		}
		TInlineComponentArray<USpotLightComponent*> WingLights(Ship);
		int32 WingMask = 0;
		for (const USpotLightComponent* Light : WingLights)
		{
			const FVector P = Light->GetRelativeLocation();
			if (Light->GetAttachParent() != Ship->GetRootComponent() || !Light->IsVisible() ||
				!Light->IsRegistered() || !Light->HasAnyFlags(RF_Transient) || !Light->CastShadows ||
				Light->AttenuationRadius != 1000.f || Light->IndirectLightingIntensity != 0.f ||
				Light->VolumetricScatteringIntensity != 0.f || Light->OuterConeAngle != 18.f ||
				Light->Intensity != (P.Z > 0 ? Ship->UpperSearchlightIntensity : Ship->LowerSearchlightIntensity) ||
				Light->GetRelativeRotation().Vector().X < .95 ||
				!P.GetAbs().Equals(FVector(177,240,78), .1))
			{
				Fail(TEXT("Skiff strip light has an invalid attachment, range or cone"));
				return;
			}
			WingMask |= 1 << ((P.Y > 0 ? 1 : 0) + (P.Z > 0 ? 2 : 0));
		}
		if (WingLights.Num() != 4 || WingMask != 15)
		{
			Fail(TEXT("Expected one spotlight per Skiff wing"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Skiff four 10m strip spotlights PASS"));
		GSkiffStart = Ship->GetActorTransform().GetRelativeTransform(Bodies[1].CurrTransform);
		int32 SkiffCount = 0;
		for (TActorIterator<AOrbitalSkiff> It(GetWorld()); It; ++It) ++SkiffCount;
		if (SkiffCount != 1 || !Ship->HasAnyFlags(RF_WasLoaded))
		{
			Fail(TEXT("Expected one level-placed Skiff"));
			return;
		}
		if (!GHallStart)
		{
			if (const AOrbitalHabitat* Hab = Cast<AOrbitalHabitat>(Bodies[1].PrimaryActor.Get()); Hab && Hab->HallBase.IsValid())
			{
				const FTransform Deck = Hab->HallBase->GetActorTransform();
				const FVector Up = Deck.GetUnitAxis(EAxis::Z);
				FVector OutsideHall = Deck.TransformPosition({8600., 0., -400.});
				FHitResult GroundHit;
				if (World->LineTraceSingleByChannel(GroundHit,
					Deck.TransformPosition({8600., 0., 600.}),
					Deck.TransformPosition({8600., 0., -1400.}), ECC_Visibility))
				{
					OutsideHall = GroundHit.ImpactPoint + Up * (Hero->GetSimpleCollisionHalfHeight() + 8.f);
				}
				Hero->SetActorLocation(OutsideHall, false, nullptr, ETeleportType::TeleportPhysics);
				Move->StopMovementImmediately();
				Hero->RefreshOrbitalFrameAfterTeleport();
			}
		}
		SmokePhase = GHallStart ? 50 : 51;
		SmokePhaseTime = 0.f;
		break;
	}
	case 50: case 51: case 52: case 53: case 54: case 55: case 56:
	{
		// Walk to the meadow, turn back through the portal, then leave for the Skiff.
		const auto* Body = StageActor->GetBody(1);
		const auto* Habitat = CastChecked<AOrbitalHabitat>(Body->PrimaryActor.Get());
		const FTransform Deck = Habitat->HallBase->GetActorTransform();
		const FVector P = Deck.InverseTransformPosition(Hero->GetActorLocation());
		constexpr double Goals[] = {4500., 8200., 4300., OrbitalHall::SpawnX, 4500., 8200., 8600.};
		const FVector Goal(Goals[SmokePhase - 50], 0., 0.);
		const FVector Delta(Goal.X-P.X, Goal.Y-P.Y, 0.);
		if (Move->IsInZeroG() || SmokePhaseTime > 18.0f)
		{
			Fail(FString::Printf(TEXT("Hall walk blocked at %s"), *P.ToString()));
			return;
		}
		if (Delta.SizeSquared() < 25.*25.)
		{
			if (SmokePhase == 56)
			{
				Move->StopMovementImmediately();
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis Hall two-way walk PASS corridor, portal, ramp, meadow"));
				SmokePhase = 15;
			}
			else ++SmokePhase;
			SmokePhaseTime = 0.f;
			break;
		}
		Hero->AddMovementInput(Deck.TransformVectorNoScale(Delta.GetSafeNormal()));
		break;
	}
	case 15: // In-place jump on the Oasis meadow must keep station-relative position.
	{
		if (SmokePhaseTime < 0.12f) break;
		if (const AOrbitalHabitat* Habitat = Cast<AOrbitalHabitat>(StageActor->GetBody(1)->PrimaryActor.Get()))
		{
			if (const UOrbitalMeadowStreamer* Streamer = Habitat->MeadowStreamer)
			{
				const int32 Built = Streamer->GetFarBuiltCellCount();
				const int32 Whole = Streamer->GetWholeHabitatCellCount();
				if (!Streamer->IsViewerInsideHabitat() || Built != Whole || Built <= 0)
				{
					Fail(FString::Printf(TEXT("Oasis far meadow did not cover the whole habitat (built=%d whole=%d inside=%d)"),
						Built, Whole, Streamer->IsViewerInsideHabitat() ? 1 : 0));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis whole-habitat far meadow coverage PASS (cells=%d farGrass=%d farFlowers=%d)"),
					Built, Streamer->GetActiveFarGrassCount(), Streamer->GetActiveFarFlowerCount());
			}
		}
		const FOrbitalBodyRuntime* Oasis = StageActor->GetBody(1);
		GJumpStartLocal = Oasis->CurrTransform.InverseTransformPosition(Hero->GetActorLocation());
		GJumpStartCamLocal = Oasis->CurrTransform.InverseTransformPosition(Hero->GetFirstPersonCameraComponent()->GetComponentLocation());
		GJumpMaxAirDrift = 0.0;
		bJumpSawAirborne = false;
		Hero->SetSmokeJumpHeld(true);
		SmokePhase = 16;
		SmokePhaseTime = 0.f;
		break;
	}
	case 16:
	{
		const FOrbitalBodyRuntime* Oasis = StageActor->GetBody(1);
		const FVector Local = Oasis->CurrTransform.InverseTransformPosition(Hero->GetActorLocation());
		if (SmokePhaseTime > 0.10f)
		{
			Hero->SetSmokeJumpHeld(false);
		}
		if (!Move->IsMovingOnGround())
		{
			bJumpSawAirborne = true;
			GJumpMaxAirDrift = FMath::Max(GJumpMaxAirDrift, FVector::Dist(Local, GJumpStartLocal));
		}
		if (bJumpSawAirborne && Move->IsMovingOnGround() && SmokePhaseTime > 0.15f)
		{
			const double Drift = FVector::Dist(Local, GJumpStartLocal);
			const FVector CamLocal = Oasis->CurrTransform.InverseTransformPosition(Hero->GetFirstPersonCameraComponent()->GetComponentLocation());
			const double CamDrift = FVector::Dist(CamLocal, GJumpStartCamLocal);
			if (Drift > 20.0 || CamDrift > 30.0)
			{
				Fail(FString::Printf(TEXT("Oasis in-place jump drifted %.1f cm (cam %.1f cm), peak air %.1f cm, local %s -> %s"),
					Drift, CamDrift, GJumpMaxAirDrift, *GJumpStartLocal.ToCompactString(), *Local.ToCompactString()));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis in-place jump landing drift %.2f cm (cam %.2f cm, peak air %.1f cm) PASS"),
				Drift, CamDrift, GJumpMaxAirDrift);
			if (Ship && FVector::Dist2D(Hero->GetActorLocation(), Ship->GetActorLocation()) > 3500.0)
			{
				const FTransform OasisT = Oasis->CurrTransform;
				FVector TrailSpawn = OasisT.TransformPosition({OrbitalOasisLayout::PadSpawnLocalX, 0., OrbitalOasisLayout::LandingPadDeckLocalZ + 100.});
				FHitResult TrailHit;
				if (World->LineTraceSingleByChannel(TrailHit,
					OasisT.TransformPosition({OrbitalOasisLayout::PadSpawnLocalX, 0., -42200.}),
					OasisT.TransformPosition({OrbitalOasisLayout::PadSpawnLocalX, 0., -45500.}), ECC_Visibility))
				{
					TrailSpawn = TrailHit.ImpactPoint + TrailHit.ImpactNormal * (Hero->GetSimpleCollisionHalfHeight() + 8.f);
				}
				Hero->SetActorLocation(TrailSpawn, false, nullptr, ETeleportType::TeleportPhysics);
				Move->StopMovementImmediately();
				Hero->RefreshOrbitalFrameAfterTeleport();
			}
			Key(EKeys::C, true);
			SmokePhase = 20;
			SmokePhaseTime = 0.f;
			break;
		}
		if (SmokePhaseTime > 3.0f)
		{
			Fail(FString::Printf(TEXT("Oasis in-place jump did not land (airborne=%d mode=%d)"),
				bJumpSawAirborne ? 1 : 0, int32(Move->MovementMode)));
			return;
		}
		break;
	}
	case 20: // Repair from the original trail approach.
	case 28: // Walk in from the tips of the forward horns to board.
	{
		if (Ship->CanRepair(*Hero))
		{
			if (!Ship->IsRepaired())
			{
				if (Ship->CanBoard(*Hero))
				{
					Fail(TEXT("Unrepaired Skiff allowed boarding"));
					return;
				}
				if (UERInventorySubsystem* Inv = UERInventorySubsystem::Get(World))
				{
					int32 Rem = 0;
					Inv->AddItem(OrbitalOasisLayout::MechanicalPartItemId, OrbitalOasisLayout::RepairPartsRequired, Rem);
				}
				if (!StageActor->GetOasisTrial().TryRepairSkiff(*Hero, *Ship) || !Ship->IsRepaired())
				{
					Fail(TEXT("Skiff failed to repair with 10 mechanical parts"));
					return;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Skiff locked -> 10-part repair -> unlocked PASS"));
			}
		}
		if (Ship->CanBoard(*Hero))
		{
			if (SmokePhase == 20)
			{
				Hero->SetActorLocation(Ship->GetActorTransform().TransformPosition(FVector(395,0,-40)),
					false, nullptr, ETeleportType::TeleportPhysics);
				Move->StopMovementImmediately();
				Hero->RefreshOrbitalFrameAfterTeleport();
				SmokePhase = 28;
				SmokePhaseTime = 0.f;
				break;
			}
			const FVector BoardingPoint = Ship->GetActorTransform().InverseTransformPosition(Hero->GetActorLocation());
			if (BoardingPoint.X < 120 || BoardingPoint.X > 250 || BoardingPoint.Z >= 0)
			{
				Fail(TEXT("Expected boarding on foot in front of the visor"));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Skiff nose boarding lane PASS %s"), *BoardingPoint.ToString());
			Key(EKeys::C, false);
			if (!CheckCameraMode(*PC, *Hero, true)) return Fail(TEXT("C did not hide arms and rifle before boarding"));
			Key(EKeys::F,true);
			SmokePhase = 21;
			SmokePhaseTime = 0.f;
			break;
		}
		if (SmokePhaseTime > 7.f)
		{
			Fail(FString::Printf(TEXT("Boarding lane blocked at %s"),
				*Ship->GetActorTransform().InverseTransformPosition(Hero->GetActorLocation()).ToString()));
			return;
		}
		Hero->AddMovementInput((Ship->GetActorLocation()-Hero->GetActorLocation()).GetSafeNormal());
		break;
	}
	case 21:
	{
		if (SmokePhaseTime < .18f) break;
		Key(EKeys::F,false);
		if (!Hero->IsPiloting() || !Move->IsInZeroG() || Ship->GetAttachParentActor() != Hero ||
			!Hero->GetSanctumRifle()->IsHidden() || Ship->IsHidden() || !CheckCanopy(*Ship, ECanopyPose::Sliding))
		{
			Fail(TEXT("F did not transfer control to skiff and start canopy closure"));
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
		if (!CheckCanopy(*Ship, ECanopyPose::Closed))
		{
			Fail(TEXT("Skiff canopy did not seal during lift"));
			return;
		}
		auto* Pilot = Ship->FindComponentByClass<UPoseableMeshComponent>();
		if (!Pilot || !Pilot->GetSkinnedAsset() || !Pilot->GetComponentScale().Equals(FVector::OneVector,.001))
		{
			Fail(TEXT("Skiff pilot missing or scaled with airframe"));
			return;
		}
		auto At = [&](FName Bone, FVector Local)
		{
			const FVector P = Ship->GetActorTransform().InverseTransformPosition(Pilot->GetSocketLocation(Bone));
			return FVector::Dist(P, Local) < 3.;
		};
		if (!At(TEXT("pelvis"), {-20,0,4}) || !At(TEXT("hand_l"), {5,-35,10}) || !At(TEXT("hand_r"), {5,35,10}) ||
			!At(TEXT("foot_l"), {32,-15,-35}) || !At(TEXT("foot_r"), {32,15,-35}))
		{
			Fail(TEXT("Pilot missed seat, controls or pedals"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Skiff seated pilot + hands + feet PASS"));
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
		TInlineComponentArray<UStaticMeshComponent*> SkiffParts(Ship);
		int32 PortMask = 0;
		for (const UStaticMeshComponent* Part : SkiffParts)
		{
			if (!Part->GetName().StartsWith(TEXT("Exhaust")) || !Part->IsVisible()) continue;
			const FVector P = Part->GetRelativeLocation();
			if (FMath::IsNearlyEqual(P.X, -331., .1) && FMath::IsNearlyEqual(FMath::Abs(P.Y), 210., .1)
				&& FMath::IsNearlyEqual(FMath::Abs(P.Z), 66., .1))
			{
				PortMask |= 1 << ((P.Y > 0 ? 1 : 0) + (P.Z > 0 ? 2 : 0));
			}
		}
		if (PortMask != 15)
		{
			for (const UStaticMeshComponent* Part : SkiffParts)
			{
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] %s visible=%d local=%s"), *Part->GetName(),
					Part->IsVisible() ? 1 : 0, *Part->GetRelativeLocation().ToString());
			}
			Fail(FString::Printf(TEXT("Skiff boost missing a wing plume (mask=%d)"), PortMask));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Skiff four wing jets PASS"));
		const auto* Seat = Ship->FindComponentByClass<UArrowComponent>();
		const FQuat LocalQ = StageActor->GetBody(1)->CurrTransform.GetRotation().Inverse() * Ship->GetActorQuat();
		if (!Eye || !Seat || !Eye->GetComponentQuat().Equals(Ship->GetActorQuat(),.0001) ||
			!Eye->GetComponentLocation().Equals(Seat->GetComponentLocation(),.1) ||
			!Ship->GetActorScale3D().Equals(GSkiffStart.GetScale3D(),.001) ||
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
			Ship->GetAttachParentActor() != StageActor->GetBodyHostActor(1) || Hero->IsInZeroG() ||
			!CheckCanopy(*Ship, ECanopyPose::Sliding))
		{
			Fail(TEXT("Skiff exit did not restore pilot, mooring and canopy movement"));
			return;
		}
		if (!CheckCameraMode(*PC, *Hero, true)) return Fail(TEXT("Camera mode lost on Skiff exit"));
		Key(EKeys::C, true);
		SmokePhase = 27;
		SmokePhaseTime = 0.f;
		break;
	}
	case 27:
	{
		if (SmokePhaseTime < .74f) break;
		Key(EKeys::C, false);
		if (!CheckCameraMode(*PC, *Hero, false)) return Fail(TEXT("Second C did not restore arms and rifle"));
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Camera mode C + Skiff boarding/exit + C restore PASS"));
		if (!CheckCanopy(*Ship, ECanopyPose::Stowed) || Ship->FindComponentByClass<UPoseableMeshComponent>())
		{
			Fail(TEXT("Skiff canopy did not retract above the seat"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Skiff rotating canopy close + retract PASS"));
		Key(EKeys::K,true);
		SmokePhase = 26;
		SmokePhaseTime = 0.f;
		break;
	}
	case 26:
	{
		if (SmokePhaseTime < .15f) break;
		Key(EKeys::K,false);
		const FTransform Docked = Ship->GetActorTransform().GetRelativeTransform(StageActor->GetBody(1)->CurrTransform);
		const FVector Recalled = StageActor->GetBody(1)->CurrTransform.InverseTransformPosition(Hero->GetActorLocation());
		if (!Docked.Equals(GSkiffStart,.01) || FVector::Dist(Recalled, GSmokeInitHeroRelOasis) > 50.
			|| !CheckCanopy(*Ship, ECanopyPose::Stowed))
		{
			Fail(TEXT("K recall missed the chosen home or moving dock"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Skiff walk-on + F + ground sweep + lift + fixed cockpit + boost/roll + brake + exit + K recall PASS"));
		// Keep the free-flight probe outside the solar gravity zone and every orbit's capture envelope.
		double SystemExtent = StageActor->GetSunActor()->GravityOuterRadius;
		for (const FOrbitalBodyRuntime& Body : StageActor->GetBodies())
		{
			const double Apoapsis = Body.Orbit.SemiMajorAxis * (1.0 + Body.Orbit.Eccentricity);
			SystemExtent = FMath::Max(SystemExtent, Apoapsis + Body.CylinderHalfLength + Body.FrameCaptureRadius);
		}
		const FVector DeepSpace = StageActor->GetSunLocation() + FVector::UpVector * (SystemExtent + 100000.0);
		Hero->SetActorLocation(DeepSpace, false, nullptr, ETeleportType::TeleportPhysics);
		Move->StopMovementImmediately();
		Hero->RefreshOrbitalFrameAfterTeleport();
		// The departure station attitude depends on its orbital period. Measure the actual pitch sweep.
		GFreeFlightForward = Hero->GetViewQuat().GetForwardVector();
		SmokePeakPitchCos = 1.f;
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
		SmokePeakPitchCos = FMath::Min(SmokePeakPitchCos, FVector::DotProduct(Hero->GetViewQuat().GetForwardVector(), GFreeFlightForward));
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
		// Probe without dispatching damage. The projectile starts in the previous frame, not the current one.
		auto CheckTarget = [&](const AActor* Target, const FVector& Offset, bool bBroken)
		{
			const auto* Body = StageActor->FindBodyForActor(Target);
			if (!Body) return false;
			const FVector End = Target->GetActorLocation();
			const FVector Start = Body->PrevTransform.TransformPosition(Body->CurrTransform.InverseTransformPosition(End + Offset));
			const auto& Index = StageActor->GetProjectileTargets();
			if (Index.FindHit(*StageActor, Start, End, 5.f, .1f, Hero, nullptr).Actor) return false;
			const auto Hit = Index.FindHit(*StageActor, Start, End, 5.f, 1.f, Hero, nullptr);
			return bBroken ? !Hit.Actor : Hit.Actor == Target && Hit.RelativeStart.Equals(End + Offset, .01);
		};
		const auto& Cubes = StageActor->GetMonolithCubes();
		if (!CheckTarget(Core0, Caldera->CurrTransform.GetUnitAxis(EAxis::Z) * 240., false)
			|| !CheckTarget(Cubes[0], Cubes[0]->GetActorUpVector() * 120., true)
			|| !CheckTarget(Cubes.Last(), Cubes.Last()->GetActorUpVector() * 120., false))
		{
			Fail(TEXT("Rest-frame target query, fraction clipping or broken cube exclusion"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Projectile targets PASS moving core, live/broken cubes, clipped sweep"));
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

		{
			// 子午环站长桁架(局部 -X)始终对准恒星：当前姿态与多个轨道时刻都应满足。
			const FVector SunLoc = StageActor->GetSunLocation();
			const auto FacesStar = [&SunLoc](const FTransform& T)
			{
				const FVector TrussOut = T.GetUnitAxis(EAxis::X);
				const FVector ToSun = (SunLoc - T.GetLocation()).GetSafeNormal();
				return FVector::DotProduct(TrussOut, ToSun) <= -0.9999;
			};
			if (!FacesStar(MeridianBody->CurrTransform)
				|| (MeridianBody->Pivot.IsValid() && !FacesStar(MeridianBody->Pivot->GetActorTransform()))
				|| !FacesStar(MeridianBody->Orbit.EvaluateTransform(137.0, SunLoc))
				|| !FacesStar(MeridianBody->Orbit.EvaluateTransform(2222.0, SunLoc)))
			{
				Fail(TEXT("Meridian truss long end is not aimed at the star"));
				return;
			}
		}

		// Verify Meridian's 3 symmetric radial shuttle ziplines (60/180/300 deg, staggered 60 deg from 0/120/240 trusses).
		{
			const UOrbitalPillarLinks* MerZip = StageActor->GetMeridianZiplines();
			if (!MerZip || !MerZip->IsRegistered() || !MerZip->IsRadialShuttle()
				|| MerZip->GetOverheadEdgeCount() != 3 || MerZip->GetTotalEdgeCount() != 3)
			{
				Fail(TEXT("Meridian radial ziplines missing or invalid edge count"));
				return;
			}
			auto* FX = Cast<UNiagaraComponent>(MerZip->GetChildComponent(0));
			using FArrays = UNiagaraDataInterfaceArrayFunctionLibrary;
			if (!FX || !FX->IsRegistered() || !FX->GetAsset() || FX->GetAsset()->GetFName() != TEXT("NS_Zipline")
				|| FArrays::GetNiagaraArrayPosition(FX, TEXT("User.Centers")).Num() != 3
				|| FArrays::GetNiagaraArrayVector(FX, TEXT("User.Axes")).Num() != 3)
			{
				Fail(TEXT("Meridian zipline Niagara FX missing or wrong edge count"));
				return;
			}
			FVector ZipDirs[3];
			const FTransform& ZipT = MerZip->GetComponentTransform();
			const FCollisionShape SweepCap = FCollisionShape::MakeCapsule(48.f, 100.f);
			FCollisionQueryParams SweepParams(SCENE_QUERY_STAT(MeridianZiplineClear), false, Hero);
			for (int32 Z = 0; Z < 3; ++Z)
			{
				FVector A, B;
				int32 NA = INDEX_NONE, NB = INDEX_NONE;
				bool bStem = false;
				if (!MerZip->GetEdgeEndpointsLocal(Z, A, B, NA, NB, bStem) || bStem
					|| FMath::Abs(A.X) > 1.0 || FMath::Abs(B.X) > 1.0
					|| FMath::Abs(A.Size() - 34450.0) > 5.0 || FMath::Abs(B.Size() - 68350.0) > 5.0)
				{
					Fail(FString::Printf(TEXT("Meridian zipline %d endpoints invalid: A=%s B=%s"), Z, *A.ToString(), *B.ToString()));
					return;
				}
				ZipDirs[Z] = B.GetSafeNormal();
				const FVector StartW = ZipT.TransformPosition(ZipDirs[Z] * 35000.0);
				const FVector EndW = ZipT.TransformPosition(ZipDirs[Z] * 68000.0);
				const FVector TangentLocal = FVector::CrossProduct(FVector::ForwardVector, ZipDirs[Z]).GetSafeNormal();
				const FQuat RotW = FQuat::FindBetweenNormals(FVector::UpVector, ZipT.TransformVectorNoScale(TangentLocal).GetSafeNormal());
				FHitResult BlockHit;
				if (World->SweepSingleByChannel(BlockHit, StartW, EndW, RotW, ECC_Pawn, SweepCap, SweepParams))
				{
					Fail(FString::Printf(TEXT("Meridian zipline %d span blocked by %s at %.1f cm"), Z, *GetNameSafe(BlockHit.GetActor()), BlockHit.Distance));
					return;
				}
			}
			for (int32 I = 0; I < 3; ++I)
			{
				for (int32 J = I + 1; J < 3; ++J)
				{
					if (FMath::Abs(FVector::DotProduct(ZipDirs[I], ZipDirs[J]) + 0.5) > 0.005)
					{
						Fail(TEXT("Meridian ziplines are not 120-degree symmetric"));
						return;
					}
				}
				int32 Adjacent60 = 0;
				int32 Opposite180 = 0;
				for (int32 T = 0; T < 3; ++T)
				{
					const double Ang = FMath::DegreesToRadians(120.0 * double(T));
					const FVector TrussDir(0.0, FMath::Sin(Ang), FMath::Cos(Ang));
					const double Dot = FVector::DotProduct(ZipDirs[I], TrussDir);
					if (FMath::Abs(Dot - 0.5) <= 0.005) ++Adjacent60;
					else if (FMath::Abs(Dot + 1.0) <= 0.005) ++Opposite180;
				}
				if (Adjacent60 != 2 || Opposite180 != 1)
				{
					Fail(TEXT("Meridian ziplines do not make a uniform 60-degree angle with adjacent truss arms"));
					return;
				}
			}
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Meridian ziplines PASS (3 symmetric radial links, 60 deg from trusses, clear spans)"));
		}

		// Caldera starts intact with borehole -> verify intact -> throw real seismic bomb -> shatter -> verify 4 layers.
		// Glacier retains its welded cube-sphere validation here.
		if (const FOrbitalBodyRuntime* CalderaBody = StageActor->GetBody(0))
		{
			if (!CheckCalderaIntact(World, *CalderaBody, StageActor->GetCalderaFracture()))
			{
				Fail(TEXT("Caldera intact state, anchors, borehole depth or watertightness failed"));
				return;
			}
		}
		if (const FOrbitalBodyRuntime* GlacierBody = StageActor->GetBody(2))
		{
			if (!GlacierBody->Pivot.IsValid() || !GlacierBody->PrimaryZone.IsValid())
			{
				Fail(TEXT("Missing Glacier pivot or gravity zone"));
				return;
			}
			if (!CheckGlacierSite(World, *GlacierBody, StageActor->GetGlacierAtmosphere()))
			{
				Fail(TEXT("Glacier site, atmosphere, tide or drones failed"));
				return;
			}
			int32 ValidGlacierMeshes = 0;
			TInlineComponentArray<UProceduralMeshComponent*> Meshes(GlacierBody->Pivot.Get());
			for (UProceduralMeshComponent* Mesh : Meshes)
			{
				// CheckGlacierSite already checks the collidable annulus separately from the spherical terrain.
				if (!Mesh || !Mesh->IsCollisionEnabled() || Mesh->ComponentHasTag(TEXT("OrbitalDustRing"))) continue;
				const auto* Section = Mesh->GetProcMeshSection(0);
				if (!Section || !Mesh->GetMaterial(0) || Mesh->GetMaterial(0)->GetMaterial()->GetFName() != TEXT("M_OrbitalStrata")
					|| Section->ProcIndexBuffer.Num() != (Section->ProcVertexBuffer.Num() - 2) * 6)
				{
					Fail(TEXT("Glacier mesh topology or material invalid"));
					return;
				}
				double MaxR = 0.;
				for (const auto& V : Section->ProcVertexBuffer)
				{
					MaxR = FMath::Max(MaxR, double(V.Position.Size()));
				}
				const FTransform PivotT = GlacierBody->Pivot->GetActorTransform();
				for (const FVector& LocalAxis : {FVector::UpVector, -FVector::UpVector, FVector::ForwardVector,
					-FVector::ForwardVector, FVector::RightVector, -FVector::RightVector})
				{
					const FVector Start = PivotT.TransformPosition(LocalAxis * (MaxR + 300.));
					const FVector End = PivotT.GetLocation();
					FHitResult Ground;
					if (!Mesh->LineTraceComponent(Ground, Start, End, FCollisionQueryParams::DefaultQueryParam) ||
						FMath::Abs(FVector::Dist(End, Ground.ImpactPoint) - GlacierBody->PrimaryZone->GetSurfaceRadiusAt(LocalAxis)) > 2.)
					{
						Fail(TEXT("Orbiting planet collider differs from height field"));
						return;
					}
				}
				++ValidGlacierMeshes;
			}
			if (ValidGlacierMeshes != 1)
			{
				Fail(FString::Printf(TEXT("Expected 1 validated Glacier collider, got %d"), ValidGlacierMeshes));
				return;
			}
		}

		// Position Hero on Caldera's borehole rim and throw a real seismic bomb into the hole.
		const FOrbitalBodyRuntime* CalderaBody = StageActor->GetBody(0);
		const UOrbitalCalderaFractureComponent* Fracture = StageActor->GetCalderaFracture();
		if (!CalderaBody || !CalderaBody->PrimaryZone.IsValid() || !Fracture)
		{
			Fail(TEXT("Missing Caldera body or fracture component for bomb test"));
			return;
		}
		{
			const float VentSurfR = CalderaBody->PrimaryZone->GetSurfaceRadiusAt(OrbitalCalderaRift::VentDir);
			const double Unit = double(CalderaBody->PrimaryZone->GetSurfaceRadius()) / OrbitalCalderaRift::ReferenceRadius;
			FVector VX, VY;
			OrbitalCalderaRift::VentDir.FindBestAxisVectors(VX, VY);
			const FVector StandLocal = OrbitalCalderaRift::VentDir * (VentSurfR + 440.0 * Unit / 100.0) + VX * (7.5 * Unit);
			const FVector StandWorld = CalderaBody->CurrTransform.TransformPosition(StandLocal);
			Hero->SetActorLocation(StandWorld, false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			Hero->RefreshOrbitalFrameAfterTeleport();
			const FVector AimTarget = Fracture->GetVentPocketWorldLocation();
			Hero->SetSmokeViewDirection((AimTarget - Hero->GetFirstPersonCameraComponent()->GetComponentLocation()).GetSafeNormal());
			if (!Hero->ThrowSeismicBomb(true))
			{
				Fail(TEXT("Hero failed to throw seismic bomb into Caldera borehole"));
				return;
			}
		}
		SmokePhase = 70;
		SmokePhaseTime = 0.f;
		break;
	}
	case 70: // Wait for thrown seismic bomb to fall into borehole and trigger Detonating
	{
		UOrbitalCalderaFractureComponent* Fracture = StageActor->GetCalderaFracture();
		if (!Fracture) { Fail(TEXT("Missing fracture component")); return; }
		if (Fracture->GetState() == ECalderaFractureState::Detonating
			|| Fracture->GetState() == ECalderaFractureState::Shattering
			|| Fracture->GetState() == ECalderaFractureState::Shattered)
		{
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Caldera intact & bomb PASS (latched in %.2fs)"), SmokePhaseTime);
			SmokePhase = 71;
			SmokePhaseTime = 0.f;
			return;
		}
		if (SmokePhaseTime > 4.5f)
		{
			Fail(TEXT("Thrown seismic bomb did not latch in Caldera borehole"));
		}
		break;
	}
	case 71: // Wait through Detonating (1.8s) -> Shattering (3.4s) -> Shattered
	{
		static bool bSawShattering = false;
		UOrbitalCalderaFractureComponent* Fracture = StageActor->GetCalderaFracture();
		if (!Fracture) { Fail(TEXT("Missing fracture component")); return; }
		if (Fracture->GetState() == ECalderaFractureState::Shattering)
		{
			bSawShattering = true;
		}
		if (Fracture->GetState() == ECalderaFractureState::Shattered)
		{
			const FOrbitalBodyRuntime* CalderaBody = StageActor->GetBody(0);
			if (!bSawShattering)
			{
				UE_LOG(LogERWFC, Warning, TEXT("[Orbital] Caldera jumped past Shattering observation frame"));
			}
			bSawShattering = false;
			if (!CheckCalderaFourLayerShattered(World, *CalderaBody, Fracture))
			{
				Fail(TEXT("Caldera 4-layer shattered topology, sightlines, or breach passages failed"));
				return;
			}
			const FOrbitalBodyRuntime* MeridianBody = StageActor->GetBody(3);
			if (!MeridianBody || MeridianBody->Zones.IsEmpty())
			{
				Fail(TEXT("Missing Meridian body after Caldera shatter test"));
				return;
			}
			const AOrbitalGravityZone* OuterMeridian = MeridianBody->Zones[0].Get();
			Hero->SetActorLocation(OuterMeridian->GetActorTransform().TransformPosition({0, OuterMeridian->GetRingOuterRadius() - 230, 0}),
				false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			Hero->RefreshOrbitalFrameAfterTeleport();
			SmokePhase = 8;
			SmokePhaseTime = 0.f;
			return;
		}
		if (SmokePhaseTime > 7.5f)
		{
			Fail(FString::Printf(TEXT("Caldera did not reach Shattered state (state=%d)"), int32(Fracture->GetState())));
		}
		break;
	}
	case 80: // Ride Meridian radial zipline Outer (Big Wheel) -> Inner (Small Wheel) and verify landing
	{
		const FOrbitalBodyRuntime* MeridianBody = StageActor->GetBody(3);
		const AOrbitalGravityZone* InnerMeridian = (MeridianBody && MeridianBody->Zones.Num() >= 2) ? MeridianBody->Zones[1].Get() : nullptr;
		const AOrbitalGravityZone* OuterMeridian = (MeridianBody && MeridianBody->Zones.Num() >= 1) ? MeridianBody->Zones[0].Get() : nullptr;
		const UOrbitalPillarLinks* MerZip = StageActor->GetMeridianZiplines();
		if (!InnerMeridian || !OuterMeridian || !MerZip)
		{
			Fail(TEXT("Missing Meridian zones or ziplines during Outer->Inner ride"));
			return;
		}
		if (Hero->IsRidingZipline())
		{
			if (SmokePhaseTime > 12.f) Fail(TEXT("Meridian Outer->Inner zipline ride timed out"));
			return;
		}
		if (!Move->IsMovingOnGround())
		{
			if (SmokePhaseTime > 16.f)
			{
				const FVector L = MerZip->GetComponentTransform().InverseTransformPosition(Hero->GetActorLocation());
				const double Rad = FMath::Sqrt(L.Y * L.Y + L.Z * L.Z);
				Fail(FString::Printf(TEXT("Meridian Outer->Inner landing failed: mode=%d zone=%s local=%s r=%.1f"),
					int32(Move->MovementMode), *GetNameSafe(Hero->GetActiveZone()), *L.ToCompactString(), Rad));
			}
			return;
		}
		if (Hero->GetActiveZone() != InnerMeridian)
		{
			Fail(FString::Printf(TEXT("Meridian Outer->Inner landed in wrong zone: %s"), *GetNameSafe(Hero->GetActiveZone())));
			return;
		}
		// Now stage the reverse ride Inner (Small Wheel) -> Outer (Big Wheel).
		const FTransform& ZipT = MerZip->GetComponentTransform();
		const double Ang = FMath::DegreesToRadians(60.0);
		const FVector Dir0(0.0, FMath::Sin(Ang), FMath::Cos(Ang));
		const FVector StandLocal = Dir0 * (35300.0 - 230.0) + FVector(700.0, 0.0, 0.0);
		Hero->SetActorLocation(ZipT.TransformPosition(StandLocal), false, nullptr, ETeleportType::TeleportPhysics);
		Move->StopMovementImmediately();
		Hero->RefreshOrbitalFrameAfterTeleport();
		const FVector TargetWorld = ZipT.TransformPosition(Dir0 * 34450.0);
		Hero->SetSmokeViewDirection((TargetWorld - Hero->GetFirstPersonCameraComponent()->GetComponentLocation()).GetSafeNormal());
		FOrbitalZiplineHit Hit;
		if (!StageActor->FindAimedZipline(*Hero, Hit) || Hit.Network.Get() != MerZip || Hit.EdgeIndex != 0 || Hit.TravelSign != 1)
		{
			Fail(FString::Printf(TEXT("Meridian Inner->Outer aim failed: edge=%d sign=%d dist=%.1f ang=%.2f"),
				Hit.EdgeIndex, Hit.TravelSign, Hit.DistanceCm, Hit.AimAngleDeg));
			return;
		}
		if (!GM->HandleLayerInteract(PC) || !Hero->IsRidingZipline())
		{
			Fail(TEXT("Meridian Inner->Outer zipline board failed"));
			return;
		}
		SmokePhase = 81;
		SmokePhaseTime = 0.f;
		return;
	}
	case 81: // Ride Meridian radial zipline Inner (Small Wheel) -> Outer (Big Wheel) and verify landing
	{
		const FOrbitalBodyRuntime* MeridianBody = StageActor->GetBody(3);
		const AOrbitalGravityZone* InnerMeridian = (MeridianBody && MeridianBody->Zones.Num() >= 2) ? MeridianBody->Zones[1].Get() : nullptr;
		const AOrbitalGravityZone* OuterMeridian = (MeridianBody && MeridianBody->Zones.Num() >= 1) ? MeridianBody->Zones[0].Get() : nullptr;
		const UOrbitalPillarLinks* MerZip = StageActor->GetMeridianZiplines();
		if (!InnerMeridian || !OuterMeridian)
		{
			Fail(TEXT("Missing Meridian zones during Inner->Outer ride"));
			return;
		}
		if (Hero->IsRidingZipline())
		{
			if (SmokePhaseTime > 12.f) Fail(TEXT("Meridian Inner->Outer zipline ride timed out"));
			return;
		}
		if (!Move->IsMovingOnGround())
		{
			if (SmokePhaseTime > 16.f)
			{
				const FVector L = MerZip ? MerZip->GetComponentTransform().InverseTransformPosition(Hero->GetActorLocation()) : FVector::ZeroVector;
				const double Rad = FMath::Sqrt(L.Y * L.Y + L.Z * L.Z);
				Fail(FString::Printf(TEXT("Meridian Inner->Outer landing failed: mode=%d zone=%s local=%s r=%.1f"),
					int32(Move->MovementMode), *GetNameSafe(Hero->GetActiveZone()), *L.ToCompactString(), Rad));
			}
			return;
		}
		if (Hero->GetActiveZone() != OuterMeridian)
		{
			Fail(FString::Printf(TEXT("Meridian Inner->Outer landed in wrong zone: %s"), *GetNameSafe(Hero->GetActiveZone())));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Meridian ziplines two-way ride PASS (Outer->Inner->Outer)"));
		Hero->SetActorLocation(InnerMeridian->GetActorTransform().TransformPosition({0, InnerMeridian->GetRingOuterRadius() - 230, 0}),
			false, nullptr, ETeleportType::TeleportPhysics);
		Move->StopMovementImmediately();
		Hero->RefreshOrbitalFrameAfterTeleport();
		SmokePhase = 9;
		SmokePhaseTime = 0.f;
		return;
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
			const UOrbitalPillarLinks* MerZip = StageActor->GetMeridianZiplines();
			if (!MerZip)
			{
				Fail(TEXT("Missing Meridian ziplines before Outer->Inner ride"));
				return;
			}
			const FTransform& ZipT = MerZip->GetComponentTransform();
			const double Ang = FMath::DegreesToRadians(60.0);
			const FVector Dir0(0.0, FMath::Sin(Ang), FMath::Cos(Ang));
			const FVector StandLocal = Dir0 * (68600.0 - 230.0) + FVector(1200.0, 0.0, 0.0);
			Hero->SetActorLocation(ZipT.TransformPosition(StandLocal), false, nullptr, ETeleportType::TeleportPhysics);
			Move->StopMovementImmediately();
			Hero->RefreshOrbitalFrameAfterTeleport();
			const FVector TargetWorld = ZipT.TransformPosition(Dir0 * 68350.0);
			Hero->SetSmokeViewDirection((TargetWorld - Hero->GetFirstPersonCameraComponent()->GetComponentLocation()).GetSafeNormal());
			FOrbitalZiplineHit Hit;
			if (!StageActor->FindAimedZipline(*Hero, Hit) || Hit.Network.Get() != MerZip || Hit.EdgeIndex != 0 || Hit.TravelSign != -1)
			{
				Fail(FString::Printf(TEXT("Meridian Outer->Inner aim failed: edge=%d sign=%d dist=%.1f ang=%.2f"),
					Hit.EdgeIndex, Hit.TravelSign, Hit.DistanceCm, Hit.AimAngleDeg));
				return;
			}
			if (!GM->HandleLayerInteract(PC) || !Hero->IsRidingZipline())
			{
				Fail(TEXT("Meridian Outer->Inner zipline board failed"));
				return;
			}
			SmokePhase = 80;
			SmokePhaseTime = 0.f;
			return;
		}
		if (SmokePhase < 11)
		{
			if (SmokePhase == 10)
			{
				if (TActorIterator<AOrbitalHabitat> HabLandIt(World); HabLandIt)
				{
					if (const UOrbitalMeadowStreamer* Streamer = HabLandIt->MeadowStreamer)
					{
						const int32 NearGrassNow = Streamer->GetActiveNearGrassCount();
						const int32 NearFlowersNow = Streamer->GetActiveNearFlowerCount();
						const int32 MidGrassNow = Streamer->GetActiveMidGrassCount();
						if (!Streamer->IsStreamingActive() || NearGrassNow < 14000 || NearFlowersNow < 5000 || MidGrassNow < 4000)
						{
							Fail(FString::Printf(TEXT("Oasis meadow failed to re-stream on strip 1 landing (active=%d nearGrass=%d nearFlowers=%d midGrass=%d)"),
								Streamer->IsStreamingActive() ? 1 : 0, NearGrassNow, NearFlowersNow, MidGrassNow));
							return;
						}
						UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis MeadowStreamer re-stream on strip 1 landing PASS (nearGrass=%d nearFlowers=%d midGrass=%d)"),
							NearGrassNow, NearFlowersNow, MidGrassNow);
					}
				}
			}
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
		const FOrbitalBodyRuntime* Cube = StageActor->GetBody(4);
		Hero->SetActorLocation(Cube->CurrTransform.TransformPosition({-34500., 0., FOrbitalReliquary::RingDeckZ + 180.}),
			false, nullptr, ETeleportType::TeleportPhysics);
		Move->StopMovementImmediately();
		Hero->RefreshOrbitalFrameAfterTeleport();
		SmokePhase = 30;
		SmokePhaseTime = 0.f;
		return;
	}
	default:
		break;
	}
}

void UERSmokeDriverSubsystem::TickOrbitalFrontEndSmoke(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	AOrbitalGameMode* GM = World ? World->GetAuthGameMode<AOrbitalGameMode>() : nullptr;
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!World || !GM || !PC)
	{
		return;
	}
	OrbFrontEndTime += DeltaSeconds;
	const auto FailFrontEnd = [&](const TCHAR* Reason)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Front-end smoke FAIL: %s"), Reason);
		bOrbitalFrontEndSmokeActive = false;
		UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, true);
	};
	if (OrbFrontEndTime > 15.f)
	{
		FailFrontEnd(TEXT("timed out waiting for the Cosmos start front-end"));
		return;
	}

	UERHallHUD* Front = GM->GetFrontEndScreen();
	if (OrbFrontEndStep == 0)
	{
		if (!GM->IsFrontEndOpen() || !Front)
		{
			if (OrbFrontEndTime > 1.f)
			{
				FailFrontEnd(TEXT("Cosmos did not show the Hall title front-end at startup"));
			}
			return;
		}
		if (GM->IsEntered() || GM->IsFrontEndPaused() || UGameplayStatics::IsGamePaused(World)
			|| !Front->IsInViewport() || !Front->IsLayerFrontEndMode()
			|| Front->GetVisibility() != ESlateVisibility::Visible || !PC->bShowMouseCursor
			|| Front->IsDebugPanelVisible())
		{
			FailFrontEnd(TEXT("Cosmos start front-end state is wrong"));
			return;
		}
		Front->ClickContinueEntry();
		if (!GM->IsEntered() || GM->IsFrontEndOpen() || UGameplayStatics::IsGamePaused(World)
			|| Front->GetVisibility() != ESlateVisibility::Collapsed || PC->bShowMouseCursor)
		{
			FailFrontEnd(TEXT("Continue entry did not take over the player controller and enter the HUD"));
			return;
		}
		APawn* Pawn = PC->GetPawn();
		if (!Pawn)
		{
			FailFrontEnd(TEXT("No pawn after entering from the start front-end"));
			return;
		}
		GFrontEndMoveStart = Pawn->GetActorLocation();
		OrbFrontEndTime = 0.f;
		OrbFrontEndStep = 1;
		return;
	}

	if (OrbFrontEndStep == 1)
	{
		AOrbitalPlayerController* OrbPC = Cast<AOrbitalPlayerController>(PC);
		if (!OrbPC)
		{
			FailFrontEnd(TEXT("Cosmos is not using AOrbitalPlayerController"));
			return;
		}
		if (OrbPC->IsMoveInputIgnored() || OrbPC->IsLookInputIgnored() || !OrbPC->HasRegisteredCombatInputs())
		{
			FailFrontEnd(TEXT("Front-end exit left movement/look ignored or combat input mappings missing"));
			return;
		}
		// 真正按 W：验证退出前端后玩家控制器已接管 WASD，而不是只看状态位。
		PC->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), EKeys::W, IE_Pressed, 1.f, false, FPlatformTime::Cycles64()));
		OrbFrontEndTime = 0.f;
		OrbFrontEndStep = 2;
		return;
	}

	if (OrbFrontEndStep == 2)
	{
		if (OrbFrontEndTime < .45f) return;
		PC->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), EKeys::W, IE_Released, 0.f, false, FPlatformTime::Cycles64()));
		APawn* Pawn = PC->GetPawn();
		const double Moved = Pawn ? FVector::Dist(Pawn->GetActorLocation(), GFrontEndMoveStart) : 0.0;
		if (Moved < 20.0)
		{
			FailFrontEnd(TEXT("WASD did not move the player after entering from the front-end"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Cosmos front-end gameplay input handover PASS (WASD moved %.1f cm)"), Moved);

		AOrbitalPlayerController* OrbPC = Cast<AOrbitalPlayerController>(PC);
		if (!OrbPC)
		{
			FailFrontEnd(TEXT("Cosmos is not using AOrbitalPlayerController"));
			return;
		}
		if (Front->IsSettingsPanelOpen())
		{
			FailFrontEnd(TEXT("Settings panel unexpectedly open before clicking Settings"));
			return;
		}
		GM->HandleEscapeRequest(OrbPC);
		if (!GM->IsFrontEndOpen() || !GM->IsFrontEndPaused() || GM->IsEntered()
			|| !UGameplayStatics::IsGamePaused(World) || Front->GetVisibility() != ESlateVisibility::Visible
			|| !Front->IsDebugPanelVisible())
		{
			FailFrontEnd(TEXT("Esc did not open the Hall pause front-end with debug panel"));
			return;
		}
		// Verify all 4 Esc pause debug actions
		{
			UERRunSubsystem* RunSub = UERRunSubsystem::Get(World);
			AOrbitalStageActor* Stage = GM->GetStageActor();
			AOrbitalSkiff* Skiff = GM->GetSkiff();
			if (!RunSub || !Stage || !Skiff)
			{
				FailFrontEnd(TEXT("Missing RunSub, Stage, or Skiff for pause debug verification"));
				return;
			}
			// 1. Exercise suit thrust while paused without actually moving the player.
			auto* Hero = Cast<AOrbitalCharacter>(Pawn);
			auto* Jet = Hero ? Hero->GetJetpackComponent() : nullptr;
			auto* Move = Hero ? Hero->GetOrbitalMovement() : nullptr;
			if (!Jet || !Move || Hero->IsInZeroG())
			{
				FailFrontEnd(TEXT("Expected a jetpack in Oasis gravity"));
				return;
			}
			auto BurnFuel = [&]()
			{
				TGuardValue<TEnumAsByte<EMovementMode>> Mode(Move->MovementMode, MOVE_Falling);
				TGuardValue<FVector> Velocity(Move->Velocity, FVector::ZeroVector);
				Jet->MarkCapturedAirborne();
				Jet->UpdateThrustersAndFuel(*Hero, *Move, nullptr, 0.f, 0.f, true, .25f);
				Jet->ClearAirborneHold();
				return Jet->IsThrusterActive() && !Move->Velocity.IsNearlyZero();
			};
			if (!BurnFuel() || Jet->GetJetpackFuel() >= 1.f)
			{
				FailFrontEnd(TEXT("Expected normal jetpack consumption before GodMode"));
				return;
			}
			const int32 StartHP = RunSub->GetHealth();
			if (!Front->ClickDebugAction(TEXT("ToggleGodMode")) || !RunSub->IsGodMode()
				|| RunSub->ApplyDamage(50) != 0 || RunSub->GetHealth() != StartHP)
			{
				FailFrontEnd(TEXT("Debug GodMode ON failed to block damage"));
				return;
			}
			if (Jet->GetJetpackFuel() != 1.f || !BurnFuel() || Jet->GetJetpackFuel() != 1.f)
			{
				FailFrontEnd(TEXT("Debug GodMode did not refill and sustain jetpack thrust"));
				return;
			}
			if (!Front->ClickDebugAction(TEXT("ToggleGodMode")) || RunSub->IsGodMode()
				|| RunSub->ApplyDamage(10) != 10 || !BurnFuel() || Jet->GetJetpackFuel() >= 1.f)
			{
				FailFrontEnd(TEXT("Debug GodMode OFF failed to restore damage and fuel drain"));
				return;
			}
			Jet->ResetFuel();
			RunSub->HealToFull();
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] GodMode unlimited jetpack PASS (refill, thrust, normal drain restored)"));

			// 2. Repair Skiff (auto-resumes)
			if (!Front->ClickDebugAction(TEXT("RepairSkiff")) || !Skiff->IsRepaired() || !GM->IsEntered() || UGameplayStatics::IsGamePaused(World))
			{
				FailFrontEnd(TEXT("Debug RepairSkiff failed"));
				return;
			}

			// 3. Summon Oasis Boss (pause again, click, verify boss + 6 deactivated pillars + auto-resume)
			GM->HandleEscapeRequest(OrbPC);
			if (!Front->ClickDebugAction(TEXT("SummonOasisBoss"))
				|| Stage->GetOasisTrial().GetPhase() != EOasisTrialPhase::Boss
				|| Stage->GetOasisTrial().GetBossDeactivatedPillarCount() != 6
				|| !Stage->GetOasisTrial().GetBoss() || !Stage->GetOasisTrial().GetBoss()->IsEnemyEngaged()
				|| !GM->IsEntered())
			{
				FailFrontEnd(TEXT("Debug SummonOasisBoss failed"));
				return;
			}

			// 4. Complete Oasis Trial (pause again, click, verify 12 active pillars + defeated boss + open door + stop spawn)
			GM->HandleEscapeRequest(OrbPC);
			if (!Front->ClickDebugAction(TEXT("CompleteOasisTrial"))
				|| !Stage->GetOasisTrial().IsComplete()
				|| Stage->GetOasisTrial().GetActivatedPillarCount() != 12
				|| !Stage->GetOasisTrial().GetBoss() || Stage->GetOasisTrial().GetBoss()->GetBossState() != EOasisBossState::Defeated
				|| !Stage->GetOasisTrial().IsDoorOpen()
				|| !Stage->GetOasisTrial().HasStoppedSpawning()
				|| !GM->IsEntered())
			{
				FailFrontEnd(TEXT("Debug CompleteOasisTrial failed"));
				return;
			}

			// Re-open pause menu so remaining Settings/Esc checks proceed normally
			GM->HandleEscapeRequest(OrbPC);
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Esc pause debug panel PASS (GodMode, RepairSkiff, SummonOasisBoss, CompleteOasisTrial)"));
		}
		Front->ClickSettingsEntry();
		if (!Front->IsSettingsPanelOpen())
		{
			FailFrontEnd(TEXT("Settings button did not open the empty settings panel"));
			return;
		}
		GM->HandleEscapeRequest(OrbPC);
		if (!GM->IsFrontEndOpen() || !GM->IsFrontEndPaused() || Front->IsSettingsPanelOpen()
			|| !UGameplayStatics::IsGamePaused(World))
		{
			FailFrontEnd(TEXT("Esc did not close the settings panel first while the pause front-end stayed open"));
			return;
		}
		Front->ClickSettingsEntry();
		if (!Front->IsSettingsPanelOpen())
		{
			FailFrontEnd(TEXT("Settings button did not reopen the settings panel"));
			return;
		}
		Front->CloseSettingsPanel();
		if (Front->IsSettingsPanelOpen() || !GM->IsFrontEndOpen() || !GM->IsFrontEndPaused())
		{
			FailFrontEnd(TEXT("Return did not close the settings panel back to the title menu"));
			return;
		}
		Front->ClickNewGameEntry();
		if (!GM->IsEntered() || GM->IsFrontEndOpen() || UGameplayStatics::IsGamePaused(World)
			|| Front->GetVisibility() != ESlateVisibility::Collapsed)
		{
			FailFrontEnd(TEXT("New Game entry did not resume from the pause front-end"));
			return;
		}
		GM->HandleEscapeRequest(OrbPC);
		GM->HandleEscapeRequest(OrbPC);
		if (!GM->IsEntered() || GM->IsFrontEndOpen() || UGameplayStatics::IsGamePaused(World))
		{
			FailFrontEnd(TEXT("Esc did not resume from the pause front-end"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Cosmos start + Esc pause Hall front-end PASS (no loading screen; Continue == New Game == enter HUD; Settings panel PASS)"));
		bOrbitalFrontEndSmokeActive = false;
		UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, false);
		return;
	}
}
#endif
