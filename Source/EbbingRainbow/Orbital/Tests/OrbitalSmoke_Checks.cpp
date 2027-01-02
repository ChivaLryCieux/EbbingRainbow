#include "Campaign/Tests/ERSmokeDriverSubsystem.h"

#if !UE_BUILD_SHIPPING
#include "Campaign/Combat/ERHealthComponent.h"
#include "Campaign/Combat/ERProjectilePoolSubsystem.h"
#include "Sanctum/Encounter/SanctumEncounter.h"
#include "Campaign/Progression/ERRunSubsystem.h"
#include "Camera/CameraComponent.h"
#include "Core/ERLog.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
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
#include "ProceduralMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Orbital/Player/OrbitalCharacter.h"
#include "Orbital/Caldera/OrbitalCalderaFracture.h"
#include "Orbital/Caldera/OrbitalCalderaChapel.h"
#include "Orbital/Caldera/OrbitalCalderaRift.h"
#include "Orbital/Caldera/OrbitalCalderaShifter.h"
#include "Orbital/Framework/OrbitalDetailGrid.h"
#include "Orbital/Glacier/OrbitalDustRing.h"
#include "Orbital/World/OrbitalEditableActors.h"
#include "Orbital/Glacier/OrbitalGlacierAtmosphere.h"
#include "Orbital/Glacier/OrbitalGlacierSite.h"
#include "Orbital/Glacier/OrbitalGlacierOcean.h"
#include "Misc/CommandLine.h"
#include "Orbital/Mode/OrbitalGameMode.h"
#include "Orbital/Framework/OrbitalGravitySubsystem.h"
#include "Orbital/Framework/OrbitalGravityZone.h"
#include "Orbital/Oasis/OrbitalHabitat.h"
#include "Orbital/Oasis/OrbitalOasisHall.h"
#include "Orbital/Oasis/OrbitalOasisGameplay.h"
#include "Kismet/GameplayStatics.h"
#include "Orbital/Oasis/OrbitalMeadowStreamer.h"
#include "Orbital/Framework/OrbitalMovementComponent.h"
#include "Orbital/World/OrbitalSceneBuilder.h"
#include "Orbital/Player/OrbitalSkiff.h"
#include "Orbital/World/OrbitalSolarSystem.h"
#include "Orbital/World/OrbitalTerrainMesh.h"
#include "Sanctum/Combat/SanctumEnemy.h"
#include "Campaign/Progression/ERRelicDrop.h"
#include "Sanctum/Combat/SanctumRifle.h"

#include "Orbital/Tests/OrbitalSmokeInternal.h"

namespace ER::OrbitalSmoke
{
	bool CheckCanopy(const AOrbitalSkiff& Ship, ECanopyPose Expected)
	{
		if (Ship.IsActorTickEnabled() != (Expected == ECanopyPose::Sliding)) return false;
		TInlineComponentArray<UStaticMeshComponent*> Parts(&Ship);
		bool bLeft = false, bRight = false;
		for (const auto* Part : Parts)
		{
			const int32 Slot = Part->GetMaterialIndex(TEXT("Glazing"));
			if (Slot == INDEX_NONE) continue;
			const auto* Glass = Part->GetMaterial(Slot);
			if (!Glass || Glass->IsTwoSided() || Glass->GetBlendMode() != BLEND_Translucent ||
				Part->GetCollisionEnabled() != ECollisionEnabled::NoCollision || !Part->IsVisible()) return false;
			const double Side = Part->GetRelativeScale3D().Y;
			const FQuat Pose = Part->GetRelativeRotation().Quaternion();
			const FVector Pivot(-19.2,0.,12.);
			if (!(Part->GetRelativeLocation() + Pose.RotateVector(Pivot)).Equals(Pivot,.01)) return false;
			if (Expected == ECanopyPose::Closed && !Pose.IsIdentity(.001)) return false;
			if (Expected == ECanopyPose::Sliding && !(Pose.GetAngle() > 0 && Pose.GetAngle() < FMath::DegreesToRadians(64.))) return false;
			if (Expected == ECanopyPose::Stowed && !Pose.Equals(FRotator(64,0,0).Quaternion(),.001)) return false;
			if (Side < 0) bRight = true;
			else bLeft = true;
		}
		return bLeft && bRight;
	}

	int32 ExpectedFloatingMonoliths(const ER::Sanctum::FFloor& Plan)
	{
		int32 Count = 0;
		for (const ER::Sanctum::FRoom& Room : Plan.Rooms)
		{
			if (Room.Hall == ER::Sanctum::EHall::Hollow || Room.Hall == ER::Sanctum::EHall::Crypt ||
				Room.Hall == ER::Sanctum::EHall::Archive || Room.Hall == ER::Sanctum::EHall::Theatre ||
				Room.Hall == ER::Sanctum::EHall::Gate)
			{
				++Count;
			}
		}
		return Count;
	}

	int32 CountMonolithMeshes(const AActor* Stage)
	{
		TInlineComponentArray<UStaticMeshComponent*> Components(Stage);
		int32 Count = 0;
		for (const UStaticMeshComponent* Component : Components)
		{
			if (Cast<UInstancedStaticMeshComponent>(Component)) continue;
			const UStaticMesh* Mesh = Component ? Component->GetStaticMesh() : nullptr;
			if (Mesh && Mesh->GetFName() == TEXT("SM_SanctumTetra"))
			{
				++Count;
			}
		}
		return Count;
	}

	bool CheckEphemerides(const TArray<FOrbitalBodyRuntime>& Bodies)
	{
		const FVector Center(3.e8, -4.e8, 1.e8);
		const FVector Local(42000., -19000., 45000.);
		for (const FOrbitalBodyRuntime& Source : Bodies)
		{
			FOrbitalBodyRuntime Probe;
			Probe.Orbit = Source.Orbit;
			for (double Scale : {1., 100.})
			{
				Probe.Orbit.SemiMajorAxis = Source.Orbit.SemiMajorAxis * Scale;
				for (double Rate : {0., 0.5, 1., 2.})
				for (double T : {0., 0.25, 0.75, 274.93, double(Probe.Orbit.OrbitalPeriodSeconds)})
				{
					Probe.AdvanceKinematics(T, Center, Rate);
					const FVector P = Probe.CurrTransform.TransformPosition(Local);
					// At 100x spacing the probe applies a second 100x to position.
					// A binary-exact step avoids subtracting nearly equal 10^10 cm
					// values over a 1 ms interval at the orbital period boundary.
					constexpr double H = 1. / 128.;
					const FVector A = Probe.Orbit.EvaluateTransform(T - Rate*H, Center).TransformPosition(Local);
					const FVector B = Probe.Orbit.EvaluateTransform(T + Rate*H, Center).TransformPosition(Local);
					const double Error = FVector::Dist((B-A)/(2.*H), Probe.GetVelocityAtPoint(P, true));
					if (!FMath::IsFinite(Error) || Error > 0.05 || !Probe.CurrTransform.InverseTransformPosition(P).Equals(Local, 0.001))
					{
						UE_LOG(LogERWFC, Error, TEXT("[Orbital] ephemeris idx=%d scale=%.0f t=%.3f rate=%.1f err=%.5f"),
							Source.BodyIndex, Scale, T, Rate, Error);
						return false;
					}
				}
			}
		}
		return true;
	}

	bool CheckDetailGrid(UWorld* World)
	{
		AOrbitalOrbitPivot* Pivot = World->SpawnActor<AOrbitalOrbitPivot>();
		if (!Pivot) return false;
		UOrbitalDetailGrid* Grid = Pivot->DetailGrid;
		FOrbitalDetailPlacement Entry;
		Entry.ActorClass = AOrbitalLocalLamp::StaticClass();
		for (int32 I = 0; I < 10000; ++I)
		{
			Entry.LocalTransform.SetLocation(FVector(200000. + I*200., 500., 100.));
			if (!Grid->RegisterDetail(Entry)) return false;
		}
		for (int32 I = 0; I < 12; ++I)
		{
			Entry.LocalTransform.SetLocation(FVector(100. + I*200., 500., 100.));
			if (!Grid->RegisterDetail(Entry)) return false;
		}
		auto Check = [Grid](double X, int32 Expected)
		{
			int32 Budget = 5;
			Grid->UpdateViewer(FVector(X, 0., 0.), Budget);
			return Grid->GetResidentCount() == Expected && Budget >= 0;
		};
		bool bOk = Check(-1.e12, 0) && Check(0., 5) && Check(0., 10) && Check(0., 12)
			&& Check(41000., 12) && Check(-1.e12, 7) && Check(0., 12);
		TArray<AActor*> Children;
		Pivot->GetAttachedActors(Children);
		bOk &= Children.Num() == 12;
		Pivot->SetActorLocationAndRotation(FVector(5.e7, -2.e7, 3.e7), FRotator(7., 56., 40.));
		for (AActor* Child : Children)
		{
			const FVector Local = Pivot->GetActorTransform().InverseTransformPosition(Child->GetActorLocation());
			bOk &= FMath::Abs(Local.Y - 500.) < 0.01 && FMath::Abs(Local.Z - 100.) < 0.01;
		}
		bOk &= Check(-1.e12, 7) && Check(-1.e12, 2) && Check(-1.e12, 0);
		Pivot->Destroy();
		if (bOk) UE_LOG(LogERWFC, Log, TEXT("[Orbital] DetailGrid PASS placements=10012 resident=12 ops=5 evacuated=0"));
		return bOk;
	}

	bool CheckOasisRuins(const AOrbitalHabitat& Habitat)
	{
		const AActor* Pivot = Habitat.GetAttachParentActor();
		if (!Pivot) return false;
		const FTransform Hull = Habitat.GetActorTransform();
		int32 Tall[3] = {};
		int32 Parts = 0, Tetras = 0;
		TSet<FName> Finishes;
		TInlineComponentArray<UInstancedStaticMeshComponent*> Groups(Pivot);
		for (const auto* Group : Groups)
		{
			const UStaticMesh* Mesh = Group->GetStaticMesh();
			if (!Mesh) return false;
			for (int32 Slot = 0; Slot < Group->GetNumMaterials(); ++Slot)
			{
				UMaterialInterface* Mat = Group->GetMaterial(Slot);
				if (!Mat || !Mat->GetMaterial()) return false;
				const FName Name = Mat->GetMaterial()->GetFName();
				if (Name == TEXT("M_TemplePrecast") || Name == TEXT("M_SanctumAshlar")
					|| Name == TEXT("M_TempleInlay") || Name == TEXT("M_Voxel_Glow"))
				{
					UE_LOG(LogERWFC, Error, TEXT("[Orbital] World projection on %s slot %d: %s"),
						*Mesh->GetName(), Slot, *Name.ToString());
					return false;
				}
				Finishes.Add(Name);
			}
			const FBox Bounds = Mesh->GetBoundingBox();
			for (int32 I = 0; I < Group->GetInstanceCount(); ++I)
			{
				FTransform World;
				if (!Group->GetInstanceTransform(I, World, true) || World.ContainsNaN()) return false;
				const FTransform Local = World.GetRelativeTransform(Hull);
				const FVector P = Local.GetLocation();
				if (FMath::Abs(P.X) > 100000.) continue; // External satellite on the same pivot.
				++Parts;
				if (Mesh->GetFName() == TEXT("SM_SanctumTetra")) ++Tetras;
				const double R = FMath::Sqrt(P.Y * P.Y + P.Z * P.Z);
				if (R < 38000.) ++Tall[P.Z < 0. ? 0 : (P.Y < 0. ? 1 : 2)];
				for (int32 K = 0; K < 8; ++K)
				{
					const FVector Corner = Local.TransformPosition({Bounds[K & 1].X, Bounds[(K >> 1) & 1].Y, Bounds[K >> 2].Z});
					const double Radius = FMath::Sqrt(Corner.Y * Corner.Y + Corner.Z * Corner.Z);
					if (Radius < 16000. || Radius > 45500. || FMath::Abs(Corner.X) > 88000.)
					{
						UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis ruin %s outside interior at %s"), *Mesh->GetName(), *Corner.ToString());
						return false;
					}
				}
			}
		}
		TArray<AActor*> ChildActors;
		Pivot->GetAttachedActors(ChildActors);
		int32 BossTetras = 0;
		for (const AActor* Child : ChildActors)
		{
			if (const AOrbitalOasisBoss* Boss = Cast<AOrbitalOasisBoss>(Child))
			{
				BossTetras += Boss->GetTetraCount();
			}
			if (Cast<AOrbitalOasisBoss>(Child) || Cast<AOrbitalOasisDoor>(Child) || Cast<AOrbitalEnergyPillar>(Child))
			{
				TInlineComponentArray<UStaticMeshComponent*> Comps(Child);
				for (const UStaticMeshComponent* Comp : Comps)
				{
					for (int32 Slot = 0; Slot < Comp->GetNumMaterials(); ++Slot)
					{
						UMaterialInterface* Mat = Comp->GetMaterial(Slot);
						if (!Mat || !Mat->GetMaterial()) continue;
						const FName Name = Mat->GetMaterial()->GetFName();
						if (Name == TEXT("M_TemplePrecast") || Name == TEXT("M_SanctumAshlar")
							|| Name == TEXT("M_TempleInlay") || Name == TEXT("M_Voxel_Glow"))
						{
							UE_LOG(LogERWFC, Error, TEXT("[Orbital] World projection on Oasis gameplay actor %s slot %d: %s"),
								*GetNameSafe(Child), Slot, *Name.ToString());
							return false;
						}
					}
				}
			}
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis ruins parts=%d tetras=%d+%d high=%d/%d/%d batches=%d"),
			Parts, Tetras, BossTetras, Tall[0], Tall[1], Tall[2], Groups.Num());
		return Tetras >= 1 && BossTetras == 4 && (Tetras + BossTetras) >= 5 && Tall[0] && Tall[1] && Tall[2] && Groups.Num() <= 16
			&& Finishes.Contains(TEXT("M_OrbitalPrecast")) && Finishes.Contains(TEXT("M_OrbitalAshlar"))
			&& Finishes.Contains(TEXT("M_OrbitalInlay")) && Finishes.Contains(TEXT("M_OrbitalGlow"));
	}

	bool CheckReliquaryMaterials(const AOrbitalStageActor& Stage)
	{
		const FOrbitalBodyRuntime* Body = Stage.FindBodyByKind(EOrbitalBodyKind::Reliquary);
		if (!Body || !Body->Pivot.IsValid()) return false;
		// These originals sample absolute world position (or a world-space wind
		// function). Any of them left on the reliquary would slide during orbit.
		static const TSet<FName> WorldProjected = {
			TEXT("M_TemplePrecast"), TEXT("M_SanctumAshlar"), TEXT("M_TempleInlay"), TEXT("M_Voxel_Glow"),
			TEXT("M_TempleBark"),
			TEXT("M_TempleOrbit"), TEXT("M_TempleSpectrum"),
			TEXT("M_Foliage"), TEXT("MTL_MWAM_CoverFoliage_MASTER")
		};
		TArray<AActor*> Actors;
		Body->Pivot->GetAttachedActors(Actors, true, false);
		Actors.Add(Body->Pivot.Get());
		TSet<FName> Finishes;
		int32 ComponentsChecked = 0;
		for (const AActor* Actor : Actors)
		{
			TInlineComponentArray<UStaticMeshComponent*> Components(Actor);
			for (const UStaticMeshComponent* Component : Components)
			{
				if (!Component) continue;
				for (int32 Slot = 0; Slot < Component->GetNumMaterials(); ++Slot)
				{
					const UMaterialInterface* Mat = Component->GetMaterial(Slot);
					const UMaterial* Base = Mat ? Mat->GetMaterial() : nullptr;
					if (!Base) return false;
					const FName Name = Base->GetFName();
					if (WorldProjected.Contains(Name))
					{
						UE_LOG(LogERWFC, Error, TEXT("[Orbital] Reliquary world projection on %s slot %d: %s"),
							*GetNameSafe(Component->GetStaticMesh()), Slot, *Name.ToString());
						return false;
					}
					Finishes.Add(Name);
				}
				++ComponentsChecked;
			}
		}
		const bool bOk = ComponentsChecked > 0
			&& Finishes.Contains(TEXT("M_OrbitalPrecast")) && Finishes.Contains(TEXT("M_OrbitalAshlar"))
			&& Finishes.Contains(TEXT("M_OrbitalInlay")) && Finishes.Contains(TEXT("M_OrbitalGlow"));
		if (bOk)
		{
			TArray<FString> Names;
			for (const FName& Finish : Finishes) Names.Add(Finish.ToString());
			Names.Sort();
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary materials PASS components=%d finishes=%d [%s]"),
				ComponentsChecked, Finishes.Num(), *FString::Join(Names, TEXT(", ")));
		}
		return bOk;
	}

	bool CheckOasis(UWorld* World, const UOrbitalGravitySubsystem* Gravity, const AOrbitalGravityZone& Field)
	{
		TActorIterator<AOrbitalHabitat> It(World);
		if (!It) return false;
		const AOrbitalHabitat* Habitat = *It;
		if (!CheckOasisRuins(*Habitat) || !Habitat->HallBase.IsValid()) return false;
		const FTransform Deck = Habitat->HallBase->GetActorTransform();
		const FTransform Frame = Habitat->GetActorTransform();
		const FTransform HallRel = Deck.GetRelativeTransform(Frame);
		const FVector HallLocal = HallRel.GetLocation();
		const FVector HallFwd = HallRel.GetUnitAxis(EAxis::X);
		if (FMath::Abs(HallLocal.X - OrbitalOasisLayout::HallDefaultLocalX) > 6000.0
			|| FMath::Abs(HallLocal.Y) > 500.0 || HallFwd.X >= -0.99)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis Hall not aligned near +600m facing -X: local=%s fwd=%s"),
				*HallLocal.ToCompactString(), *HallFwd.ToCompactString());
			return false;
		}
		const AOrbitalOasisBoss* AxialBoss = nullptr;
		if (const AActor* OasisPivot = Habitat->GetAttachParentActor())
		{
			TArray<AActor*> PivotChildren;
			OasisPivot->GetAttachedActors(PivotChildren);
			for (const AActor* Child : PivotChildren)
			{
				if (const auto* B = Cast<AOrbitalOasisBoss>(Child))
				{
					AxialBoss = B;
					break;
				}
			}
		}
		if (!AxialBoss)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Missing Oasis Orrery Boss for central axis check"));
			return false;
		}
		const FTransform BossRel = AxialBoss->GetActorTransform().GetRelativeTransform(Frame);
		if (FMath::Abs(BossRel.GetLocation().Y) > 5.0
			|| FMath::Abs(BossRel.GetLocation().X - OrbitalOasisLayout::OrreryLocalX) > 500.0
			|| BossRel.GetLocation().X <= OrbitalOasisLayout::DoorLocalX
			|| BossRel.GetLocation().X >= HallLocal.X
			|| BossRel.GetUnitAxis(EAxis::Y).X <= 0.99)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis Boss not aligned symmetrically on central axis facing Hall: local=%s face=%s"),
				*BossRel.GetLocation().ToCompactString(), *BossRel.GetUnitAxis(EAxis::Y).ToCompactString());
			return false;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis central axis alignment PASS hall=%s boss=%s doorX=%.0f"),
			*HallLocal.ToCompactString(), *BossRel.GetLocation().ToCompactString(), OrbitalOasisLayout::DoorLocalX);
		const auto Local = [&](FVector P) { return Frame.TransformPosition(P); };
		FOrbitalGravitySample Sample;
		const FVector Mouth = Local({-109000, 0, 0});
		const FVector Inside = Local({-76500, 0, 0});
		FHitResult DoorHit;
		if (Gravity->SampleGravity(Inside, Sample)
			|| !World->SweepSingleByChannel(DoorHit, Mouth, Inside, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(200.f))
			|| !Cast<AOrbitalOasisDoor>(DoorHit.GetActor()))
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis entrance should be 0G and sealed by AOrbitalOasisDoor initially (hit=%s)"),
				*GetNameSafe(DoorHit.GetActor()));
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
		{
			const FVector Out(0., 0., -1.);
			const FVector Center(12345., 0., 0.);
			for (const double HighR : {40000., 35000., 30000.})
			{
				if (!Gravity->SampleGravity(Local(Center + Out * HighR), Sample)
					|| Sample.SourceZone.Get() != &Field
					|| !Sample.GravityDir.Equals(Frame.TransformVectorNoScale(Out), .001)
					|| Sample.GravityScale < 0.75f)
				{
					UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis high-altitude gravity check failed at R=%.0f (has=%d scale=%.3f)"),
						HighR, Sample.bHasGravity ? 1 : 0, Sample.GravityScale);
					return false;
				}
			}
			if (Gravity->SampleGravity(Local(Center + Out * 12000.), Sample))
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis central 0G corridor lost at R=12000 (scale=%.3f)"), Sample.GravityScale);
				return false;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis expanded ring gravity PASS innerR=%.0f outerR=%.0f (400m/350m/300m gravity, 120m/axis 0G)"),
				Field.GetRingInnerRadius(), Field.GetRingOuterRadius());
		}
		const auto ValidPlant = [&](const TCHAR* Name, const FTransform& Plant, double UpDotLimit = -.999)
		{
			const FVector P = Frame.InverseTransformPosition(Plant.GetLocation());
			const FVector Radial(0, P.Y, P.Z);
			const FVector Up = Frame.InverseTransformVectorNoScale(Plant.GetUnitAxis(EAxis::Z));
			const double Angle = FMath::Atan2(-P.Y, -P.Z);
			if (FMath::Cos(3 * Angle) <= 0 || Radial.Size() < 43900 || Radial.Size() > 45030
				|| (Radial.GetSafeNormal() | Up) > UpDotLimit ||
				Habitat->HallBase->Shape.InClearing(Deck.InverseTransformPosition(Plant.GetLocation()), 0.))
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis %s misplaced %s up=%s"), Name, *P.ToCompactString(), *Up.ToCompactString());
				return false;
			}
			return true;
		};
		if (Habitat->GetStaticMeshComponent()->CanEverAffectNavigation())
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis 700k-tri hull must not affect dynamic NavMesh"));
			return false;
		}
		int32 Firs = 0, Bushes = 0;
		TSet<FString> FirVariants, BushVariants;
		TInlineComponentArray<UInstancedStaticMeshComponent*> Groups(Habitat);
		for (const auto* Group : Groups)
		{
			const int32 Count = Group->GetInstanceCount();
			const FString Name = GetNameSafe(Group->GetStaticMesh());
			const bool bIsFir = Name.StartsWith(TEXT("SM_Fir_Tree"));
			const bool bIsBush = Name.StartsWith(TEXT("SM_Bush_"));
			if (!bIsFir && !bIsBush) continue;
			if (bIsFir) { Firs += Count; if (Count) FirVariants.Add(Name); }
			if (bIsBush) { Bushes += Count; if (Count) BushVariants.Add(Name); }
			if (!Count) continue;
			if (Group->GetAttachParent() != Habitat->GetStaticMeshComponent())
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis %s is not attached to the hull root"), *Name);
				return false;
			}
			if (Group->CanEverAffectNavigation() || Group->bAffectDistanceFieldLighting || Group->bVisibleInRayTracing)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis %s has expensive dynamic flags nav=%d df=%d rt=%d"),
					*Name, Group->CanEverAffectNavigation() ? 1 : 0,
					Group->bAffectDistanceFieldLighting ? 1 : 0,
					Group->bVisibleInRayTracing ? 1 : 0);
				return false;
			}
			if (bIsBush && Group->CastShadow)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis bush %s should not cast dynamic VSM shadows"), *Name);
				return false;
			}
			if ((bIsFir && !Group->CastShadow) || Group->GetWorldPositionOffsetDisableDistance() != 2600)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis invalid canopy shadow/wind settings %s"), *Name);
				return false;
			}
			for (int32 Slot = 0; Slot < Group->GetNumMaterials(); ++Slot)
			{
				const UMaterialInterface* SlotMat = Group->GetMaterial(Slot);
				const UMaterial* BaseMat = SlotMat ? SlotMat->GetMaterial() : nullptr;
				const FName BaseName = BaseMat ? BaseMat->GetFName() : NAME_None;
				if (BaseName == TEXT("M_Foliage") || BaseName == TEXT("MTL_MWAM_CoverFoliage_MASTER"))
				{
					UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis %s slot %d still uses world-space wind material %s"),
						*Name, Slot, *BaseName.ToString());
					return false;
				}
			}
			const double UpLimit = bIsBush ? -.86 : -.999;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				FTransform Plant;
				if (!Group->GetInstanceTransform(Index, Plant, true) || !ValidPlant(*Name, Plant, UpLimit))
				{
					return false;
				}
			}
		}

		// Level 2's Megaplant species + flowering Knotweed shrub live in InstancedSkinnedMeshComponents.
		static const TCHAR* SpeciesKeys[] = { TEXT("Tree_Himalayan_Cedar"), TEXT("Tree_Japanese_Cypress"),
			TEXT("Tree_Black_Alder"), TEXT("Tree_Ginkgo"), TEXT("Tree_Yoshino_Cherry"),
			TEXT("Shrub_Japanese_Knotweed") };
		int32 Species[UE_ARRAY_COUNT(SpeciesKeys)] = {};
		int32 MeadowTrees = 0;
		TInlineComponentArray<UInstancedSkinnedMeshComponent*> SkinnedGroups(Habitat);
		for (const UInstancedSkinnedMeshComponent* Group : SkinnedGroups)
		{
			if (!Group) continue;
			const FString Name = Group->GetSkinnedAsset() ? Group->GetSkinnedAsset()->GetName() : FString();
			int32 Which = INDEX_NONE;
			for (int32 I = 0; I < static_cast<int32>(UE_ARRAY_COUNT(SpeciesKeys)); ++I)
			{
				if (Name.Contains(SpeciesKeys[I])) Which = I;
			}
			if (Which == INDEX_NONE)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis unexpected skinned foliage %s"), *Name);
				return false;
			}
			const int32 Count = Group->GetInstanceCount();
			Species[Which] += Count;
			if (Which < 5) MeadowTrees += Count;
			if (Which < 5 && Count && !Group->CastShadow)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis missing tree shadows %s"), *Name);
				return false;
			}
			if (Count && Group->GetAttachParent() != Habitat->GetStaticMeshComponent())
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis Megaplant %s is not attached to the hull root"), *Name);
				return false;
			}
			if (Group->CanEverAffectNavigation() || Group->bAffectDistanceFieldLighting || Group->bVisibleInRayTracing)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis Megaplant %s has expensive dynamic flags nav=%d df=%d rt=%d"),
					*Name, Group->CanEverAffectNavigation() ? 1 : 0,
					Group->bAffectDistanceFieldLighting ? 1 : 0,
					Group->bVisibleInRayTracing ? 1 : 0);
				return false;
			}
			const int32 ExpectedMegaWpoDist = (Which == 5) ? 2600 : 3000;
			if (Count && Group->GetWorldPositionOffsetDisableDistance() != ExpectedMegaWpoDist)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis Megaplant %s unexpected WPO disable distance %d (expected %d)"),
					*Name, Group->GetWorldPositionOffsetDisableDistance(), ExpectedMegaWpoDist);
				return false;
			}
			for (int32 Slot = 0; Slot < Group->GetNumMaterials(); ++Slot)
			{
				const UMaterialInterface* SlotMat = Group->GetMaterial(Slot);
				const UMaterial* BaseMat = SlotMat ? SlotMat->GetMaterial() : nullptr;
				const FName BaseName = BaseMat ? BaseMat->GetFName() : NAME_None;
				if (BaseName == TEXT("MA_Foliage_Trees"))
				{
					UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis Megaplant %s slot %d still uses stock world-space material %s"),
						*Name, Slot, *BaseName.ToString());
					return false;
				}
			}
			const double UpLimit = (Which == 5) ? -.86 : -.999;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				FTransform Plant;
				if (!Group->GetInstanceTransform(Group->GetInstanceId(Index), Plant, true) || !ValidPlant(*Name, Plant, UpLimit))
				{
					UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis Megaplant %s[%d] has no valid world transform"), *Name, Index);
					return false;
				}
			}
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis sectors=6 firs=%d (%d vars) bushes=%d (%d vars) mega=%d [cedar=%d cypress=%d alder=%d ginkgo=%d cherry=%d knotweed=%d]"),
			Firs, FirVariants.Num(), Bushes, BushVariants.Num(), MeadowTrees,
			Species[0], Species[1], Species[2], Species[3], Species[4], Species[5]);
		int32 MinSpecies = Firs;
		int32 MaxSpecies = Firs;
		for (int32 I = 0; I < 5; ++I)
		{
			if (Species[I] < 700)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis species %s has only %d instances"), SpeciesKeys[I], Species[I]);
				return false;
			}
			MinSpecies = FMath::Min(MinSpecies, Species[I]);
			MaxSpecies = FMath::Max(MaxSpecies, Species[I]);
		}
		if (MaxSpecies > MinSpecies * 2)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis tree species imbalanced: min=%d max=%d"), MinSpecies, MaxSpecies);
			return false;
		}
		if (Species[5] < 200)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis Knotweed shrub has only %d instances"), Species[5]);
			return false;
		}
		// While player stands on Glacier in phase 7, the streamed meadow MUST be culled to 0.
		if (const UOrbitalMeadowStreamer* Streamer = Habitat->MeadowStreamer)
		{
			const int32 ActiveOut = Streamer->GetActiveNearGrassCount() + Streamer->GetActiveNearFlowerCount()
				+ Streamer->GetActiveFineGrassCount() + Streamer->GetActiveMidGrassCount() + Streamer->GetActiveMidFlowerCount()
				+ Streamer->GetActiveFarGrassCount() + Streamer->GetActiveFarFlowerCount();
			if (Streamer->IsStreamingActive() || ActiveOut != 0)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis MeadowStreamer should cull outside Oasis (active=%d count=%d)"),
					Streamer->IsStreamingActive() ? 1 : 0, ActiveOut);
				return false;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis MeadowStreamer distant-planet cull PASS (0 active instances)"));
		}
		else
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis missing UOrbitalMeadowStreamer"));
			return false;
		}
		return Firs >= 750 && Firs <= 1800 && FirVariants.Num() == 8 && Bushes >= 1100 && BushVariants.Num() == 4
			&& MeadowTrees >= 3800 && (Firs + MeadowTrees) <= 7800;
	}

	static bool CheckCalderaSpin(const FOrbitalBodyRuntime& Body)
	{
		auto* Planet = Cast<AOrbitalPlanetActor>(Body.PrimaryActor.Get());
		if (!Planet || !Planet->bUseOrbit) return true; // Fallback orbit has no editable source.
		FOrbitalBodyRuntime Probe = Body;
		const FVector Sun(100., -250., 310.);
		double Time = 731.25;
		Probe.InitializeKinematicsAt(Time, Sun);
		for (const float Rate : {2.f, 0.f, -1.25f, .85f})
		{
			TGuardValue<float> Edit(Planet->Orbit.AxialSpinDegPerSec, Rate);
			const FQuat Start = Probe.CurrTransform.GetRotation();
			Probe.RebaseAxialSpinRate(Planet->Orbit.AxialSpinDegPerSec, Time);
			constexpr double Step = .25;
			Time += Step;
			Probe.AdvanceKinematics(Time, Sun, 1.);
			const double Speed = FMath::DegreesToRadians(double(Rate));
			const FQuat Expected = Start * FQuat(FVector::UpVector, Speed * Step);
			const FVector Center = Body.Orbit.EvaluateTransform(Time, Sun).GetLocation();
			const FVector Arm = Expected.GetAxisX() * 26460.;
			const FVector SurfaceVelocity = Probe.LinearVelocity + Expected.GetAxisY() * (Speed * Arm.Size());
			if (!Probe.CurrTransform.GetRotation().Equals(Expected, 1.e-7) ||
				!Probe.CurrTransform.GetLocation().Equals(Center, .001) ||
				!Probe.GetVelocityAtPoint(Center + Arm, true).Equals(SurfaceVelocity, .001))
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Caldera spin discontinuity at %.2f deg/s"), Rate);
				return false;
			}
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Caldera spin PASS live edit, stop, reverse, orbit and surface velocity"));
		return true;
	}

	static bool CheckCalderaChapel(const FOrbitalBodyRuntime& Body, bool bShattered)
	{
		using namespace OrbitalCalderaRift;
		if (!Body.Pivot.IsValid()) return false;
		TActorIterator<AOrbitalCalderaChapel> It(Body.Pivot->GetWorld());
		if (!It) return false;
		auto* Building = *It;
		auto* Support = Cast<UOrbitalTerrainMesh>(Building->GetRootComponent()->GetAttachParent());
		if (!Support || Support->GetOwner() != Body.Pivot.Get()
			|| !Support->ComponentHasTag(bShattered ? Shell0Tag : IntactTag)
			|| !Building->GetActorTransform().Equals(Building->GetRestPose() * Support->GetComponentTransform(),.01)) return false;
		TInlineComponentArray<UOrbitalTerrainMesh*> Meshes(Building);
		UOrbitalTerrainMesh* Stone = nullptr;
		UOrbitalTerrainMesh* Glass = nullptr;
		for (UOrbitalTerrainMesh* M : Meshes)
		{
			const bool bStone = M->ComponentHasTag(ChapelTag);
			if (!bStone && !M->ComponentHasTag(ChapelGlassTag)) continue;
			if (M->IsVisible() != M->IsCollisionEnabled()) return false;
			if (!M->IsVisible()) continue;
			auto*& Slot = bStone ? Stone : Glass;
			if (Slot) return false;
			Slot = M;
			const auto* Section = M->GetProcMeshSection(0);
			if (!Section || !M->GetMaterial(0)) return false;
			for (const FProcMeshVertex& Vertex : Section->ProcVertexBuffer)
				if (Vertex.Position.ContainsNaN() || !Vertex.Normal.IsNormalized()) return false;
		}
		if (!Stone || !Glass || Stone->GetMaterial(0)->GetMaterial()->GetFName() != TEXT("M_OrbitalPrecast")
			|| Glass->GetMaterial(0)->GetMaterial()->GetFName() != TEXT("M_HallClearGlass")) return false;
		const auto* Night = Building->FindComponentByClass<USpotLightComponent>();
		if (!Stone->CastShadow || !Stone->bCastDynamicShadow || !Stone->bCastShadowAsTwoSided || Glass->CastShadow
			|| !Night || !Night->CastShadows || !Night->CastDynamicShadows || !Night->IsRegistered())
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Invalid chapel shadow caster or night lighting"));
			return false;
		}
		const auto* Planet = Cast<AOrbitalPlanetActor>(Body.PrimaryActor.Get());
		auto* Skin = Cast<UMaterialInstanceDynamic>(Support->GetMaterial(0));
		if (!Skin || (Planet && (!FMath::IsNearlyEqual(Skin->K2_GetScalarParameterValue(TEXT("SurfaceBrightness")), Planet->SurfaceBrightness)
			|| !FMath::IsNearlyEqual(Skin->K2_GetScalarParameterValue(TEXT("SurfaceSaturation")), Planet->SurfaceSaturation)
			|| !Skin->K2_GetVectorParameterValue(TEXT("SurfaceTint")).Equals(Planet->SurfaceTint)))) return false;

		const FTransform Frame = Stone->GetComponentTransform();
		auto Point = [&](double X, double Y, double Z){ return Frame.TransformPosition(FVector(X,Y,Z)*100.); };
		FCollisionQueryParams Params;
		FHitResult Hit;
		for (int32 I = 0; I < 52; ++I)
		{
			const double X = -36. + (I+.5)*.41;
			const double Z = (I-51)*.155;
			if (!Stone->LineTraceComponent(Hit, Point(X,0,Z+1.), Point(X,0,Z-1.), Params)
				|| FVector::Dist(Hit.ImpactPoint, Point(X,0,Z)) > .5) return false;
		}
		for (double Y : {-1.,0.,1.})
		{
			if (Stone->LineTraceComponent(Hit, Point(-14.,Y,1.85), Point(11.,Y,1.85), Params)) return false;
			if (!Stone->LineTraceComponent(Hit, Point(3.,Y,1.), Point(3.,Y,-1.), Params)) return false;
		}
		if (!Stone->LineTraceComponent(Hit, Point(-13.,0,8.), Point(-7.,0,8.), Params)
			|| !Glass->LineTraceComponent(Hit, Point(4.,0,60.), Point(4.,0,10.), Params)) return false;
		for (double S : {-1.,1.})
			if (!Stone->LineTraceComponent(Hit, Point(-25.,0,-2.9), Point(-25.,S*14.,-2.9), Params)) return false;
		for (double S : {-1.,1.})
		{
			if (!Glass->LineTraceComponent(Hit, Point(5.5,S*19.,8.), Point(5.5,0,8.), Params)
				|| Stone->LineTraceComponent(Hit, Point(5.5,S*19.,8.), Point(5.5,0,8.), Params)) return false;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Caldera chapel PASS shattered=%d actor pose, dynamic shadows, steps=52 walls, portal, floor, roof/side glass and palette"), bShattered);
		return true;
	}

	bool CheckCalderaIntact(UWorld* World, const FOrbitalBodyRuntime& Body, const UOrbitalCalderaFractureComponent* Fracture)
	{
		using namespace OrbitalCalderaRift;
		if (!CheckCalderaSpin(Body) || !CheckCalderaChapel(Body, false)) return false;
		if (!Fracture || !Body.Pivot.IsValid() || !Body.PrimaryZone.IsValid())
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Missing Caldera fracture component"));
			return false;
		}
		if (Fracture->GetState() != ECalderaFractureState::Intact)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Caldera expected Intact state at start, got %d"), int32(Fracture->GetState()));
			return false;
		}
		UOrbitalTerrainMesh* IntactMesh = Fracture->GetIntactSurfaceMesh();
		if (!IntactMesh || !IntactMesh->IsCollisionEnabled() || !IntactMesh->IsVisible())
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Caldera intact mesh missing, hidden, or non-colliding"));
			return false;
		}
		if (!IntactMesh->GetMaterial(0) || !IntactMesh->GetMaterial(0)->GetMaterial()
			|| IntactMesh->GetMaterial(0)->GetMaterial()->GetFName() != TEXT("M_CalderaRegolith"))
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Caldera intact mesh wrong material"));
			return false;
		}

		// Ensure all shattered layers & core colliders are disabled while Intact.
		for (UOrbitalTerrainMesh* P : Fracture->GetShell0Plates())
			if (P && P->IsCollisionEnabled()) { UE_LOG(LogERWFC, Error, TEXT("[Orbital] Shell0 plate colliding while Intact")); return false; }
		for (UOrbitalTerrainMesh* C : Fracture->GetShell1Clusters())
			if (C && C->IsCollisionEnabled()) { UE_LOG(LogERWFC, Error, TEXT("[Orbital] Shell1 cluster colliding while Intact")); return false; }
		for (UOrbitalTerrainMesh* C : Fracture->GetShell2Clusters())
			if (C && C->IsCollisionEnabled()) { UE_LOG(LogERWFC, Error, TEXT("[Orbital] Shell2 cluster colliding while Intact")); return false; }
		if (USceneComponent* CoreRoot = Fracture->GetCoreRoot())
		{
			TArray<USceneComponent*> CoreComps;
			CoreRoot->GetChildrenComponents(true, CoreComps);
			for (USceneComponent* Comp : CoreComps)
			{
				if (auto* Prim = Cast<UPrimitiveComponent>(Comp); Prim && Prim->IsCollisionEnabled())
				{
					UE_LOG(LogERWFC, Error, TEXT("[Orbital] Caldera core colliding while Intact"));
					return false;
				}
			}
		}

		const FTransform T = Body.Pivot->GetActorTransform();
		const double R = Body.PrimaryZone->GetSurfaceRadius();
		const FVector O = T.GetLocation();
		const double Unit = R / ReferenceRadius;
		FCollisionQueryParams Params;
		FHitResult Hit;

		auto CheckAnchor = [&](const FVector& Dir, double MaxErrCm)
		{
			const bool bHit = IntactMesh->LineTraceComponent(Hit, T.TransformPosition(Dir * R * 1.6), O, Params);
			const double Err = FMath::Abs(FVector::Distance(Hit.ImpactPoint, O) - Body.PrimaryZone->GetSurfaceRadiusAt(Dir));
			if (!bHit || Err > MaxErrCm)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Caldera intact anchor %s hit=%d err=%.2fcm (max=%.1f)"), *Dir.ToString(), bHit ? 1 : 0, Err, MaxErrCm);
				return false;
			}
			return true;
		};
		if (!CheckAnchor(-FVector::ForwardVector, 5.0) || !CheckAnchor(FVector::UpVector, 5.0)) return false;
		// Diagonal monolith sites fall inside heightmap cube-sphere quads rather than exact grid vertices.
		for (const FVector& M : MonolithDirs) if (!CheckAnchor(M, 60.0)) return false;

		// Borehole depth check: center ray along VentDir must drop >= 32m below surface lip.
		const double VentSurfR = Body.PrimaryZone->GetSurfaceRadiusAt(VentDir);
		const bool bVentHit = IntactMesh->LineTraceComponent(Hit, T.TransformPosition(VentDir * (VentSurfR + 50.0 * Unit)), O, Params);
		const double HitR = FVector::Distance(Hit.ImpactPoint, O);
		const double DropM = (VentSurfR - HitR) / Unit;
		if (!bVentHit || DropM < 32.0)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Caldera borehole too shallow hit=%d drop=%.2fm"), bVentHit ? 1 : 0, DropM);
			return false;
		}

		// Watertight check: 128 Fibonacci rays outside 12 deg of VentDir must all hit intact surface.
		const double OuterCos = FMath::Cos(FMath::DegreesToRadians(12.0));
		int32 Checked = 0, Misses = 0;
		for (int32 I = 0; I < 128; ++I)
		{
			const double Z = 1.0 - (2.0 * I + 1.0) / 128.0;
			const double XY = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z));
			const FVector Dir(XY * FMath::Cos(2.3999632 * I), XY * FMath::Sin(2.3999632 * I), Z);
			if ((Dir | VentDir) >= OuterCos) continue;
			++Checked;
			if (!IntactMesh->LineTraceComponent(Hit, T.TransformPosition(Dir * R * 1.7), O, Params))
			{
				++Misses;
			}
		}
		if (Misses > 0)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Caldera intact globe has %d/%d leaks outside vent"), Misses, Checked);
			return false;
		}

		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Caldera intact PASS anchors=6 ventDrop=%.1fm watertight=%d/%d"), DropM, Checked, Checked);
		return true;
	}

	bool CheckCalderaFourLayerShattered(UWorld* World, const FOrbitalBodyRuntime& Body, const UOrbitalCalderaFractureComponent* Fracture)
	{
		using namespace OrbitalCalderaRift;
		if (!Fracture || !Body.Pivot.IsValid() || !Body.PrimaryZone.IsValid())
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Missing Caldera fracture component"));
			return false;
		}
		if (Fracture->GetState() != ECalderaFractureState::Shattered)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Caldera expected Shattered state, got %d"), int32(Fracture->GetState()));
			return false;
		}
		if (!CheckCalderaChapel(Body, true)) return false;
		if (UOrbitalTerrainMesh* Intact = Fracture->GetIntactSurfaceMesh())
		{
			if (Intact->IsCollisionEnabled() || Intact->IsVisible())
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Caldera intact mesh still active after shatter"));
				return false;
			}
		}

		TArray<UPrimitiveComponent*> Shell0Solids, Shell1Solids, Shell2Solids, CoreSolids;
		int32 ActivePlugs = 0;
		for (UOrbitalTerrainMesh* P : Fracture->GetShell0Plates())
		{
			if (!P) continue;
			if (P->ComponentHasTag(BreachPlugTag))
			{
				if (P->IsCollisionEnabled() || P->IsVisible()) ++ActivePlugs;
			}
			else if (P->IsCollisionEnabled())
			{
				Shell0Solids.Add(P);
			}
		}
		for (UOrbitalTerrainMesh* C : Fracture->GetShell1Clusters()) if (C && C->IsCollisionEnabled()) Shell1Solids.Add(C);
		for (UOrbitalTerrainMesh* C : Fracture->GetShell2Clusters()) if (C && C->IsCollisionEnabled()) Shell2Solids.Add(C);
		if (USceneComponent* CoreRoot = Fracture->GetCoreRoot())
		{
			TArray<USceneComponent*> CoreComps;
			CoreRoot->GetChildrenComponents(true, CoreComps);
			for (USceneComponent* Comp : CoreComps)
			{
				if (auto* Prim = Cast<UPrimitiveComponent>(Comp); Prim && Prim->ComponentHasTag(SolidTag) && Prim->IsCollisionEnabled())
				{
					CoreSolids.Add(Prim);
				}
			}
		}
		if (ActivePlugs != 0 || Shell0Solids.Num() != 25 || Shell1Solids.Num() != 4 || Shell2Solids.Num() != 3 || CoreSolids.IsEmpty())
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Caldera shattered counts invalid plugs=%d s0=%d s1=%d s2=%d core=%d"),
				ActivePlugs, Shell0Solids.Num(), Shell1Solids.Num(), Shell2Solids.Num(), CoreSolids.Num());
			return false;
		}

		const FTransform T = Body.Pivot->GetActorTransform();
		const double R = Body.PrimaryZone->GetSurfaceRadius();
		const double Unit = R / ReferenceRadius;
		const FVector O = T.GetLocation();
		FCollisionQueryParams Params;
		FHitResult Hit;

		// Verify local-space materials on all shell layers (zero WorldPosition).
		auto CheckLocalMat = [](const UPrimitiveComponent* Comp, FName ExpectedBase)
		{
			const UMaterialInterface* Mat = Comp ? Comp->GetMaterial(0) : nullptr;
			const UMaterial* Base = Mat ? Mat->GetMaterial() : nullptr;
			return Base && Base->GetFName() == ExpectedBase;
		};
		for (const auto* P : Shell0Solids) if (!CheckLocalMat(P, TEXT("M_CalderaRegolith"))) return false;
		for (const auto* C : Shell1Solids) if (!CheckLocalMat(C, TEXT("M_OrbitalStrata"))) return false;
		for (const auto* C : Shell2Solids) if (!CheckLocalMat(C, TEXT("M_OrbitalStrata"))) return false;
		for (const auto* K : CoreSolids) if (!CheckLocalMat(K, TEXT("M_OrbitalAshlar"))) return false;

		// Verify all 6 anchors still hit Shell 0 within < 5cm.
		auto CheckAnchorS0 = [&](const FVector& Dir)
		{
			double BestDist = TNumericLimits<double>::Max();
			bool bAny = false;
			const FVector Start = T.TransformPosition(Dir * R * 1.6);
			for (UPrimitiveComponent* P : Shell0Solids)
			{
				if (P->LineTraceComponent(Hit, Start, O, Params))
				{
					BestDist = FMath::Min(BestDist, double(Hit.Distance));
					bAny = true;
				}
			}
			const double HitRad = FVector::Distance(Start, O) - BestDist;
			const double Err = FMath::Abs(HitRad - Body.PrimaryZone->GetSurfaceRadiusAt(Dir));
			if (!bAny || Err > 5.0)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Shattered Shell0 anchor %s hit=%d err=%.2fcm"), *Dir.ToString(), bAny ? 1 : 0, Err);
				return false;
			}
			return true;
		};
		if (!CheckAnchorS0(-FVector::ForwardVector) || !CheckAnchorS0(FVector::UpVector)) return false;
		for (const FVector& M : MonolithDirs) if (!CheckAnchorS0(M)) return false;

		// Raycast first-hit classification across all 4 layers.
		auto TraceFirstLayer = [&](const FVector& Start, const FVector& End) -> int32
		{
			double BestDist = TNumericLimits<double>::Max();
			int32 BestLayer = -1;
			auto TestGroup = [&](const TArray<UPrimitiveComponent*>& Group, int32 LayerIdx)
			{
				for (UPrimitiveComponent* Prim : Group)
				{
					if (Prim->LineTraceComponent(Hit, Start, End, Params) && Hit.Distance < BestDist)
					{
						BestDist = Hit.Distance;
						BestLayer = LayerIdx;
					}
				}
			};
			TestGroup(Shell0Solids, 0);
			TestGroup(Shell1Solids, 1);
			TestGroup(Shell2Solids, 2);
			TestGroup(CoreSolids, 3);
			return BestLayer;
		};

		int32 LayerHits[4] = {};
		for (int32 I = 0; I < 512; ++I)
		{
			const double Z = 1.0 - (2.0 * I + 1.0) / 512.0;
			const double XY = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z));
			const FVector Dir(XY * FMath::Cos(2.3999632 * I), XY * FMath::Sin(2.3999632 * I), Z);
			const int32 L = TraceFirstLayer(T.TransformPosition(Dir * 450.0 * Unit), O);
			if (L >= 0 && L < 4) ++LayerHits[L];
			if (L == 3)
			{
				auto MinAngDeg = [&](const auto& Arr)
				{
					double Best = 180.0;
					for (const FVector& B : Arr) Best = FMath::Min(Best, FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Dir | B, -1.0, 1.0))));
					return Best;
				};
				UE_LOG(LogERWFC, Warning, TEXT("[Orbital] Core leak ray #%d Dir=%s angL0=%.1f angL1=%.1f angL2=%.1f"),
					I, *Dir.ToString(), MinAngDeg(Layer0Breaches), MinAngDeg(Layer1Breaches), MinAngDeg(Layer2Breaches));
			}
		}

		// Additional 64 rays aimed directly at the 8 corners of the tilted Cube Core from outside.
		int32 CornerCoreHits = 0;
		for (int32 C = 0; C < 8; ++C)
		{
			const FVector CornerLocal(
				(C & 1) ? HeartHalfSize : -HeartHalfSize,
				(C & 2) ? HeartHalfSize : -HeartHalfSize,
				(C & 4) ? HeartHalfSize : -HeartHalfSize);
			const FVector CornerRot = Heart.RotateVector(CornerLocal * 0.92);
			const FVector TargetWorld = T.TransformPosition(CornerRot * Unit);
			for (int32 RIdx = 0; RIdx < 8; ++RIdx)
			{
				const double Z = 1.0 - (2.0 * RIdx + 1.0) / 8.0;
				const double XY = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z));
				const double Ang = 2.3999632 * (RIdx + C * 3);
				const FVector Dir(XY * FMath::Cos(Ang), XY * FMath::Sin(Ang), Z);
				const FVector StartWorld = T.TransformPosition(Dir * 450.0 * Unit);
				if (TraceFirstLayer(StartWorld, TargetWorld) == 3)
				{
					++CornerCoreHits;
				}
			}
		}

		const int32 DirectCoreHits = LayerHits[3] + CornerCoreHits;
		// Check navigable multi-layer breach passages via sphere sweeps.
		int32 PassagesOk = 0;
		auto CheckSweep = [&](const FVector& Dir, double FromM, double ToM, float SphereRadiusCm, const TCHAR* Name)
		{
			const FVector A = T.TransformPosition(Dir * FromM * Unit);
			const FVector B = T.TransformPosition(Dir * ToM * Unit);
			if (World->SweepTestByChannel(A, B, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(SphereRadiusCm)))
			{
				FHitResult BlockHit;
				World->SweepSingleByChannel(BlockHit, A, B, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(SphereRadiusCm));
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Caldera passage %s blocked by %s.%s at dist=%.1f"),
					Name, *GetNameSafe(BlockHit.GetActor()), *GetNameSafe(BlockHit.GetComponent()), BlockHit.Distance);
				return false;
			}
			++PassagesOk;
			return true;
		};
		for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Layer0Breaches)); ++I)
			if (!CheckSweep(Layer0Breaches[I], 360.0, 212.0, 300.0f, TEXT("L0"))) return false;
		for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Layer1Breaches)); ++I)
			if (!CheckSweep(Layer1Breaches[I], 212.0, 148.0, 280.0f, TEXT("L1"))) return false;
		for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Layer2Breaches)); ++I)
			if (!CheckSweep(Layer2Breaches[I], 148.0, 88.0, 260.0f, TEXT("L2"))) return false;

		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Caldera 4-layer ray hits L0=%d L1=%d L2=%d L3=%d cornerL3=%d passages=%d/11"),
			LayerHits[0], LayerHits[1], LayerHits[2], LayerHits[3], CornerCoreHits, PassagesOk);

		if (DirectCoreHits != 0 || LayerHits[1] < 40 || LayerHits[0] < 200 || PassagesOk != 11)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Caldera 4-layer check FAILED (directCoreLOS=%d L0=%d L1=%d passages=%d)"),
				DirectCoreHits, LayerHits[0], LayerHits[1], PassagesOk);
			return false;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Caldera 4-layer shatter PASS (directCoreLOS=0 L0=%d L1=%d L2=%d passages=11/11)"),
			LayerHits[0], LayerHits[1], LayerHits[2]);
		return true;
	}

	bool CheckCalderaShelves(const FOrbitalBodyRuntime& Body, UProceduralMeshComponent& Crust)
	{
		using namespace OrbitalCalderaRift;
		const FTransform T = Body.Pivot->GetActorTransform();
		const double Unit = Body.PrimaryZone->GetSurfaceRadius() / ReferenceRadius;
		TInlineComponentArray<UProceduralMeshComponent*> Meshes(Body.Pivot.Get());
		UProceduralMeshComponent* Layers[UE_ARRAY_COUNT(ShelfRadii)] = {};
		for (auto* Mesh : Meshes)
		{
			if (!Mesh->ComponentHasTag(ShelfTag)) continue;
			const auto* Section = Mesh->GetProcMeshSection(0);
			if (!Section || !Mesh->IsCollisionEnabled() || !Mesh->GetMaterial(0)
				|| Section->ProcIndexBuffer.Num() != (Section->ProcVertexBuffer.Num() - 2 * 18) * 6) return false;
			const double Radius = Section->ProcVertexBuffer[0].Position.Size() / Unit;
			for (int32 L = 0; L < int32(UE_ARRAY_COUNT(Layers)); ++L)
				if (FMath::Abs(Radius - ShelfRadii[L]) < 10.) Layers[L] = Mesh;
		}
		for (auto* Layer : Layers) if (!Layer) return false;

		// Cast into the shell from each entrance. Count only the first solid rock
		// hit, so one fully occluded shelf cannot pass behind another one.
		FCollisionQueryParams Params;
		int32 Entrances = 0;
		for (const FVector& D : Breaches)
		{
			FVector X, Y;
			D.FindBestAxisVectors(X, Y);
			const FVector Start = T.TransformPosition(D * Unit * 410.);
			int32 Hits[UE_ARRAY_COUNT(Layers)] = {};
			for (int32 I = 0; I < 192; ++I)
			{
				const double A = 2.399963 * I;
				const FVector Offset = (X * FMath::Cos(A) + Y * FMath::Sin(A)) * (94. * FMath::Sqrt((I + .5) / 192.));
				const FVector End = T.TransformPosition((D * 60. + Offset) * Unit);
				FHitResult Hit;
				if (Crust.LineTraceComponent(Hit, Start, End, Params)) continue;
				for (int32 L = 0; L < int32(UE_ARRAY_COUNT(Layers)); ++L)
				{
					if (!Layers[L]->LineTraceComponent(Hit, Start, End, Params)) continue;
					++Hits[L];
					break;
				}
			}
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Shelf first hits %d / %d / %d"), Hits[0], Hits[1], Hits[2]);
			for (int32 Count : Hits) if (Count < 3) return false;
			++Entrances;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Caldera shelves PASS entrances=%d layers=3"), Entrances);
		return true;
	}

	bool CheckBrokenCrust(UWorld* World, const FOrbitalBodyRuntime& Body, UProceduralMeshComponent& Mesh)
	{
		const auto* Section = Mesh.GetProcMeshSection(0);
		const FTransform T = Body.Pivot->GetActorTransform();
		const double R = Body.PrimaryZone->GetSurfaceRadius();
		const FVector O = T.GetLocation();
		// Every independent, closed genus-zero piece contributes two to V - F/2.
		const int32 Euler = Section->ProcVertexBuffer.Num() - Section->ProcIndexBuffer.Num() / 6;
		FHitResult Hit;
		FCollisionQueryParams Params;
		auto Cast = [&](FVector A, FVector B)
		{
			return Mesh.LineTraceComponent(Hit, T.TransformPosition(A * R), T.TransformPosition(B * R), Params);
		};
		auto Anchored = [&](FVector D)
		{
			const bool bHit = Cast(D * 1.6, FVector::ZeroVector);
			const double Error = FMath::Abs(FVector::Distance(Hit.ImpactPoint, O) - Body.PrimaryZone->GetSurfaceRadiusAt(D));
			if (bHit && Error < 3.) return true;
			UE_LOG(LogERWFC, Warning, TEXT("[Orbital] Crust anchor %s hit=%d error=%.2fcm"), *D.ToString(), bHit, Error);
			return false;
		};
		int32 Anchors = Anchored(-FVector::ForwardVector) ? 1 : 0;
		if (Anchored(FVector::UpVector)) ++Anchors;
		for (FVector D : OrbitalCalderaRift::MonolithDirs) if (Anchored(D)) ++Anchors;
		int32 Gaps = 0;
		for (int32 I = 0; I < 512; ++I)
		{
			const double Z = 1. - (2. * I + 1.) / 512.;
			const double XY = FMath::Sqrt(1. - Z * Z);
			const FVector D(XY * FMath::Cos(2.399963 * I), XY * FMath::Sin(2.399963 * I), Z);
			if (!Cast(D * 1.7, FVector::ZeroVector)) ++Gaps;
		}
		// A broken outline must be visible from multiple directions, not just over the dock.
		double MinSpan = 2.;
		for (FVector View : {FVector::ForwardVector, FVector::RightVector, FVector::UpVector, OrbitalCalderaRift::Normal})
		{
			FVector X, Y;
			View.FindBestAxisVectors(X, Y);
			double Lo = 2., Hi = 0.;
			for (int32 I = 0; I < 48; ++I)
			{
				const double A = UE_TWO_PI * I / 48.;
				const FVector Dir = X * FMath::Cos(A) + Y * FMath::Sin(A);
				double Edge = 1.65;
				for (; Edge > .5; Edge -= .05)
					if (Cast(Dir * Edge + View * 1.7, Dir * Edge - View * 1.7)) break;
				Lo = FMath::Min(Lo, Edge);
				Hi = FMath::Max(Hi, Edge);
			}
			MinSpan = FMath::Min(MinSpan, Hi - Lo);
		}
		int32 Lanes = 0;
		for (int32 I = 1; I < int32(UE_ARRAY_COUNT(OrbitalCalderaRift::Breaches)); ++I)
		{
			const FVector Out = T.TransformVectorNoScale(OrbitalCalderaRift::Breaches[I]);
			if (!World->SweepTestByChannel(O + Out * R * 1.7, O + Out * R * .68, FQuat::Identity,
				ECC_Pawn, FCollisionShape::MakeSphere(600.f))) ++Lanes;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Crust Euler=%d anchors=%d gaps=%d minSpan=%.2f lanes=%d"), Euler, Anchors, Gaps, MinSpan, Lanes);
		if (Euler != 50 || Anchors != 6 || Gaps < 130 || Gaps > 320 || MinSpan < .32 || Lanes != 3) return false;
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Broken crust PASS gaps=%d/512 minOutlineSpan=%.2fR lanes=%d"), Gaps, MinSpan, Lanes);
		return true;
	}

	bool CheckCalderaRift(UWorld* World, const FOrbitalBodyRuntime& Body)
	{
		using namespace OrbitalCalderaRift;
		const FTransform Site = Frame(Body.PrimaryZone->GetSurfaceRadius()) * Body.Pivot->GetActorTransform();
		auto At = [&Site](FVector P) { return Site.TransformPosition(P); };
		FHitResult Floor;
		if (!World->LineTraceSingleByChannel(Floor, At({9, 0, 45}), Body.Pivot->GetActorLocation(), ECC_Pawn)
			|| Site.InverseTransformPosition(Floor.ImpactPoint).Z > -90.) return false;
		if (World->LineTraceTestByChannel(At(Lookout + FVector(0, 0, 1.8)), At(Dock + FVector(0, 0, 4)), ECC_Pawn))
			return false;
		if (World->SweepTestByChannel(At(Dock + FVector(0, 0, 40)), At(Dock + FVector(0, 0, 3)),
			Site.GetRotation(), ECC_Pawn, FCollisionShape::MakeBox(FVector(500, 350, 180)))) return false;

		const FVector Path[] = {Dock, {-38, -10, 6}, {22, -10, -13}, {26, -10, -13},
			Lookout, {22, 10, -13}, {-22, 10, -29}, Vault};
		const FCollisionShape Capsule = FCollisionShape::MakeCapsule(48, 100);
		int32 Samples = 0;
		for (int32 Leg = 1; Leg < int32(UE_ARRAY_COUNT(Path)); ++Leg)
		{
			const int32 Steps = FMath::CeilToInt(FVector::Distance(Path[Leg-1], Path[Leg]));
			for (int32 I = 0; I <= Steps; ++I)
			{
				const FVector P = FMath::Lerp(Path[Leg-1], Path[Leg], double(I) / Steps);
				const FVector Up = (At(P) - Body.Pivot->GetActorLocation()).GetSafeNormal();
				if (!World->LineTraceSingleByChannel(Floor, At(P) + Up * 250., At(P) - Up * 30., ECC_Pawn)
					|| FVector::Distance(Floor.ImpactPoint, At(P)) > 10. || (Floor.ImpactNormal | Up) < .75
					|| World->OverlapBlockingTestByChannel(At(P) + Up * 125.,
						FQuat::FindBetweenNormals(FVector::UpVector, Up), ECC_Pawn, Capsule))
				{
					UE_LOG(LogERWFC, Error, TEXT("[Orbital] Caldera route blocked at %s"), *P.ToString());
					return false;
				}
				++Samples;
			}
		}
		const FDescent Route = Descent();
		int32 SpiralSamples = 0;
		int32 Blocked = 0;
		for (int32 I = 1; I < Route.Path.Num(); ++I)
		{
			const FVector A = Route.Path[I-1], B = Route.Path[I];
			const int32 Steps = FMath::CeilToInt((B-A).Size() / .7);
			for (int32 J = 0; J < Steps; ++J)
			{
				const FVector P = At(FMath::Lerp(A, B, (J + .5) / Steps));
				const FVector Up = (P - Body.Pivot->GetActorLocation()).GetSafeNormal();
				if (!World->LineTraceSingleByChannel(Floor, P + Up * 250., P - Up * 65., ECC_Pawn)
					|| FVector::Distance(Floor.ImpactPoint, P) > 42. || (Floor.ImpactNormal | Up) < .61
					|| World->OverlapBlockingTestByChannel(P + Up * 150.,
						FQuat::FindBetweenNormals(FVector::UpVector, Up), ECC_Pawn, Capsule))
				{
					++Blocked;
					UE_LOG(LogERWFC, Error, TEXT("[Orbital] Spiral blocked leg=%d at %s hit=%s dist=%.1f slope=%.3f"),
						I, *Site.InverseTransformPosition(P).ToString(), *GetNameSafe(Floor.GetComponent()),
						Floor.Distance, Floor.ImpactNormal | Up);
				}
				++SpiralSamples;
			}
		}
		if (Blocked > 0) return false;
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Caldera rift PASS (approach, depth, sightline, %d deck, %d spiral samples)"), Samples, SpiralSamples);
		return true;
	}

	bool CheckCalderaShift(UWorld* World, const FOrbitalBodyRuntime& Body, const UOrbitalCalderaShiftComponent* Shifter)
	{
		using namespace OrbitalCalderaRift;
		if (!Shifter || !Body.Pivot.IsValid() || !Body.PrimaryZone.IsValid())
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Missing Caldera shifter component"));
			return false;
		}
		const auto* Slab = Cast<UInstancedStaticMeshComponent>(
			Body.Pivot->FindComponentByTag(UInstancedStaticMeshComponent::StaticClass(), TEXT("CalderaMovingSlab")));
		if (!Slab || !Slab->IsCollisionEnabled() || Slab->GetInstanceCount() != 2)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Caldera moving slab missing or wrong collider count"));
			return false;
		}

		// Periodicity and C1 velocity continuity across all 5 phase boundaries.
		const float RadiusCm = Body.PrimaryZone->GetSurfaceRadius();
		const FTransform Site = Frame(RadiusCm) * Body.Pivot->GetActorTransform();
		const FTransform T0 = UOrbitalCalderaShiftComponent::EvaluateSlabLocal(0.0, RadiusCm);
		const FTransform T120 = UOrbitalCalderaShiftComponent::EvaluateSlabLocal(ShiftCycleSeconds, RadiusCm);
		if (!T0.Equals(T120, 0.05f))
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Caldera shift not periodic at 120s"));
			return false;
		}
		for (double Boundary : {0.0, 45.0, 55.0, 75.0, 105.0, 120.0})
		{
			const FTransform A = UOrbitalCalderaShiftComponent::EvaluateSlabLocal(Boundary - 0.01, RadiusCm);
			const FTransform B = UOrbitalCalderaShiftComponent::EvaluateSlabLocal(Boundary + 0.01, RadiusCm);
			const double SpeedCmS = FVector::Dist(A.GetLocation(), B.GetLocation()) / 0.02;
			if (SpeedCmS > 1.0)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Caldera shift velocity discontinuity at t=%.1f speed=%.2f cm/s"), Boundary, SpeedCmS);
				return false;
			}
		}
		const auto TopState = UOrbitalCalderaShiftComponent::EvaluateState(10.0);
		const auto BotState = UOrbitalCalderaShiftComponent::EvaluateState(85.0);
		if (TopState.Phase != 0 || TopState.TravelAlpha != 0.0 || BotState.Phase != 3 || BotState.TravelAlpha != 1.0)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Caldera shift phase check failed"));
			return false;
		}

		// Verify fixed detour route has walkable floor & capsule clearance.
		const TArray<FVector> Detour = ShiftDetourPath();
		const FCollisionShape Capsule = FCollisionShape::MakeCapsule(48, 100);
		int32 DetourSamples = 0;
		for (int32 Leg = 1; Leg < Detour.Num(); ++Leg)
		{
			const int32 Steps = FMath::CeilToInt(FVector::Distance(Detour[Leg - 1], Detour[Leg]));
			for (int32 I = 0; I <= Steps; ++I)
			{
				const FVector P = FMath::Lerp(Detour[Leg - 1], Detour[Leg], double(I) / Steps);
				const FVector W = Site.TransformPosition(P);
				const FVector Up = (W - Body.Pivot->GetActorLocation()).GetSafeNormal();
				FHitResult Floor;
				const FQuat CapQ = FQuat::FindBetweenNormals(FVector::UpVector, Up);
				const bool bFloorOk = World->LineTraceSingleByChannel(Floor, W + Up * 250., W - Up * 60., ECC_Pawn)
					&& FVector::Distance(Floor.ImpactPoint, W) <= 45. && (Floor.ImpactNormal | Up) >= .60;
				const bool bBlocked = World->OverlapBlockingTestByChannel(W + Up * 145., CapQ, ECC_Pawn, Capsule);
				if (!bFloorOk || bBlocked)
				{
					FString BlockerName = TEXT("none");
					if (bBlocked)
					{
						TArray<FOverlapResult> Overlaps;
						World->OverlapMultiByChannel(Overlaps, W + Up * 145., CapQ, ECC_Pawn, Capsule);
						if (!Overlaps.IsEmpty())
						{
							BlockerName = FString::Printf(TEXT("%s.%s(item=%d)"),
								*GetNameSafe(Overlaps[0].GetActor()),
								*GetNameSafe(Overlaps[0].GetComponent()),
								Overlaps[0].ItemIndex);
						}
					}
					UE_LOG(LogERWFC, Error, TEXT("[Orbital] Caldera detour blocked leg=%d at %s hit=%s dist=%.1f slope=%.3f overlap=%s"),
						Leg, *P.ToString(), *GetNameSafe(Floor.GetComponent()), Floor.Distance, Floor.ImpactNormal | Up, *BlockerName);
					return false;
				}
				++DetourSamples;
			}
		}

		// Check cross-layer drones exist on Caldera.
		int32 CalderaDrones = 0;
		if (const AOrbitalGameMode* GM = World->GetAuthGameMode<AOrbitalGameMode>())
		{
			for (const auto& Drone : GM->GetDrones())
			{
				if (IsValid(Drone) && FVector::Dist(Drone->GetActorLocation(), Body.Pivot->GetActorLocation()) < RadiusCm * 2.5)
				{
					++CalderaDrones;
				}
			}
		}
		if (CalderaDrones < 2)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Expected >=2 Caldera drones, got %d"), CalderaDrones);
			return false;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Caldera shift PASS (periodic=120s, C1 boundaries, %d detour samples, drones=%d)"),
			DetourSamples, CalderaDrones);
		return true;
	}

	static bool CheckGlacierRing(const FOrbitalBodyRuntime& Body, double HighSeaCm)
	{
		// Probe from the actual mesh, including the authored tilt and the moving planet transform.
		TInlineComponentArray<UProceduralMeshComponent*> Meshes(Body.Pivot.Get());
		for (auto* Ring : Meshes)
		{
			if (!Ring->ComponentHasTag(TEXT("OrbitalDustRing"))) continue;
			const auto* Section = Ring->GetProcMeshSection(0);
			if (!Section || Section->ProcVertexBuffer.Num() < 4 || !Ring->GetMaterial(0)
				|| !Ring->IsQueryCollisionEnabled() || Ring->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block) return false;
			const double Inner = Section->ProcVertexBuffer[0].Position.Size2D();
			const double Outer = Section->ProcVertexBuffer[1].Position.Size2D();
			const double Width = Outer - Inner;
			const double Mid = (Outer + Inner) * 0.5;
			const double Surface = Body.PrimaryZone->GetSurfaceRadius();
			const double Unit = OrbitalDustRing::UnitsPerMetre(Surface);
			const auto* Planet = Cast<AOrbitalPlanetActor>(Body.PrimaryActor.Get());
			if (!Planet) Planet = GetDefault<AOrbitalPlanetActor>();
			if (Inner + 1. < OrbitalGlacierSite::MinRingInnerM * Unit
				|| Inner < HighSeaCm * 1.1 || Width + 1. < OrbitalGlacierSite::MinRingWidthM * Unit
				|| FMath::Abs(Inner - Planet->GlacierRingInnerRadius * Unit) > 1.
				|| FMath::Abs(Outer - Planet->GlacierRingOuterRadius * Unit) > 1.
				|| Body.FrameCaptureRadius < Outer + 6400.) return false;
			const FTransform& Belt = Ring->GetComponentTransform();
			const double Half = OrbitalDustRing::HalfThickness(Surface);
			if (FMath::Abs(Section->ProcVertexBuffer[0].Position.Z - Half) > 1.) return false;
			const FVector Axis = Ring->GetUpVector();
			// Probe both faces across the authored width, even if the whole ring lies beyond the atmosphere.
			for (double R : {Inner + .20 * Width, Mid, Outer - .20 * Width})
			{
				for (double Side : {-1., 1.})
				{
					const FVector Up = Axis * Side;
					const FVector Centre = Belt.TransformPosition({R, 0., 0.});
					FOrbitalGravitySample S;
					if (!Body.PrimaryZone->SampleGravityAtPoint(Centre + Up * (Half + 100.), S)
						|| S.bKeepSixDof || !S.GravityDir.Equals(-Up, .001) || !FMath::IsNearlyEqual(S.GravityScale, .065f)
						|| FMath::Abs(S.SurfaceAltitude - 100.f) > 1.f) return false;
					// Sweep a hull section through the full thickness in one move, including the UV seam.
					FHitResult Hit;
					if (!Ring->GetWorld()->SweepSingleByChannel(Hit, Centre + Up * 2000., Centre - Up * 2000.,
						Belt.GetRotation(), ECC_Pawn, FCollisionShape::MakeBox(FVector(100., 80., 60.)))
						|| Hit.GetComponent() != Ring || (Hit.ImpactNormal | Up) < .99
						|| FMath::Abs(((Hit.ImpactPoint - Centre) | Up) - Half) > 2.) return false;
				}
			}
			for (const FVector& P : {FVector(Mid, 0., Half + 36. * Unit), FVector(Outer + 5. * Unit, 0., 900.)})
			{
				// Beyond ring gravity, a smaller ring can still be inside the planet's own field.
				if (Body.PrimaryZone->ContainsWorldPoint(Belt.TransformPosition(P)) != (P.Size() <= Body.PrimaryZone->GetOuterRadius())) return false;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Glacier ring PASS (%.2f..%.2fm, shell clearance %.2fm, two faces, 6 hull sweeps)"),
				Inner * .01, Outer * .01, (Inner - OrbitalGlacierSite::HighShellRadiusM * Unit) * .01);
			return true;
		}
		return false;
	}

	static bool CheckGlacierOcean(const FOrbitalBodyRuntime& Body, double Unit)
	{
		using namespace OrbitalGlacierOcean;
		TInlineComponentArray<UProceduralMeshComponent*> Meshes(Body.Pivot.Get());
		UProceduralMeshComponent* Ocean = nullptr;
		for (auto* Mesh : Meshes)
		{
			if (!Mesh->ComponentHasTag(TEXT("GlacierOcean"))) continue;
			if (Ocean) return false;
			Ocean = Mesh;
		}
		if (!Ocean || Ocean->IsCollisionEnabled() || !Ocean->HasAnyFlags(RF_Transient)
			|| !Ocean->GetMaterial(0) || Ocean->GetMaterial(0)->GetFName() != TEXT("M_GlacierOcean")) return false;
		auto* Terrain = Cast<UOrbitalTerrainMesh>(Ocean->GetAttachParent());
		const auto* Bed = Terrain ? Terrain->GetProcMeshSection(0) : nullptr;
		const auto* Sea = Ocean->GetProcMeshSection(0);
		if (!Sea || !Bed || Sea->bEnableCollision || Sea->ProcIndexBuffer != Bed->ProcIndexBuffer
			|| Sea->ProcVertexBuffer.Num() != Bed->ProcVertexBuffer.Num()) return false;
		const auto& Data = Ocean->GetCustomPrimitiveData().Data;
		if (Data.Num() < 31 || FMath::Abs(Data[20] - Unit) > .01) return false;
		double Deepest = 0., Area = 0., Wet = 0.;
		const auto& V = Sea->ProcVertexBuffer;
		for (int32 I = 0; I < V.Num(); ++I)
		{
			const double Depth = SeaRadiusM - Bed->ProcVertexBuffer[I].Position.Size() / Unit;
			if (!V[I].Position.Equals(V[I].Normal * (Unit * SeaRadiusM), .01)
				|| !V[I].Normal.IsNormalized() || FMath::Abs(V[I].UV0.X - Depth) > .001) return false;
			Deepest = FMath::Max(Deepest, Depth);
		}
		// Weight triangles by water-sphere area, independent of cube-face distortion and seabed slope.
		const auto& IDs = Sea->ProcIndexBuffer;
		for (int32 I = 0; I < IDs.Num(); I += 3)
		{
			const auto& A = V[IDs[I]];
			const auto& B = V[IDs[I+1]];
			const auto& C = V[IDs[I+2]];
			const double Weight = ((B.Position - A.Position) ^ (C.Position - A.Position)).Size();
			Area += Weight;
			if (A.UV0.X + B.UV0.X + C.UV0.X > 0.) Wet += Weight;
		}
		auto DepthAt = [&](const FVector& Dir) { return SeaRadiusM - Body.PrimaryZone->GetSurfaceRadiusAt(Dir) / Unit; };
		const double Cover = Wet / FMath::Max(1., Area);
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Glacier bathymetry (coverage=%.2f%% max=%.1fm basin=%.1fm city=%.1fm above water)"),
			100. * Cover, Deepest, DepthAt(Basin), -DepthAt(OrbitalGlacierSite::SiteNormal));
		if (Cover < .65 || Cover > .72 || Deepest < 60. || Deepest > 120. || DepthAt(Basin) < 60.
			|| DepthAt(OrbitalGlacierSite::SiteNormal) > -8. || DepthAt(FVector::UpVector) >= 0.
			|| DepthAt(-FVector::UpVector) >= 0.) return false;
		for (const FVector& Dir : Monoliths) if (DepthAt(Dir) >= 0.) return false;
		double Min = 0., Max = 0., CalmMin = 0., CalmMax = 0.;
		for (int32 I = 0; I <= 720; ++I)
		{
			const double T = I * .25;
			const double Storm = OrbitalGlacierSite::EvaluateTide(T).StormAlpha;
			const double H = SampleHeightM(Basin, DepthAt(Basin), T, Storm);
			if (!FMath::IsFinite(H) || FMath::Abs(H) >= 25. || SampleHeightM(Basin, 0., T, Storm) != 0.
				|| FMath::Abs(SampleHeightM(Basin, 10., T, Storm)) > 4.1
				|| FMath::Abs(SampleHeightM(-Basin, 80., T, Storm)) > 7.) return false;
			if (T < 60.)
			{
				CalmMin = FMath::Min(CalmMin, H);
				CalmMax = FMath::Max(CalmMax, H);
			}
			Min = FMath::Min(Min, H);
			Max = FMath::Max(Max, H);
		}
		if (Max - Min < 30. || CalmMax - CalmMin < 2. || CalmMax - CalmMin > 6.) return false;
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Glacier ocean PASS (vertices=%d, calm=%.2fm, basin range=%.2f..%.2fm)"),
			V.Num(), CalmMax - CalmMin, Min, Max);
		return true;
	}

	bool CheckGlacierSite(UWorld* World, const FOrbitalBodyRuntime& Body, const AOrbitalGlacierAtmosphere* Atmo)
	{
		using namespace OrbitalGlacierSite;
		if (!Atmo || !Atmo->HasLocalEffect() || !Body.Pivot.IsValid() || !Body.PrimaryZone.IsValid())
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Glacier atmosphere missing or unbound"));
			return false;
		}

		const float SurfaceR = Body.PrimaryZone->GetSurfaceRadius();
		const float OuterR = Body.PrimaryZone->GetOuterRadius();
		const float GroundR = Body.PrimaryZone->GetSurfaceRadiusAt(SiteNormal);
		const FTransform Site = Frame(GroundR, SurfaceR) * Body.Pivot->GetActorTransform();

		if (!CheckGlacierRing(Body, GroundR + HighTideHeightM * SurfaceR / ReferenceRadius))
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Glacier ring clearance, collision or two-sided gravity invalid"));
			return false;
		}

		// Check all eight corners, including off-axis trim and the full vertical travel of the crystals.
		const double Unit = SurfaceR / ReferenceRadius;
		if (!CheckGlacierOcean(Body, Unit))
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Glacier ocean validation failed"));
			return false;
		}
		double Tallest = 0.;
		double MaxRadius = 0.;
		int32 Parts = 0;
		int32 GroveBatches = 0, Trees = 0, Giants = 0, Understory = 0;
		TSet<FName> Variants;
		auto CheckBounds = [&](const FBox& Box, const FTransform& Part, bool bCrystal)
		{
			for (int32 J = 0; J < 8; ++J)
			{
				const FVector P = Part.TransformPosition({J & 1 ? Box.Max.X : Box.Min.X,
					J & 2 ? Box.Max.Y : Box.Min.Y, J & 4 ? Box.Max.Z : Box.Min.Z});
				// The streamer root only rotates about the radial axis, so its yaw cannot affect distance.
				const FVector Radius = bCrystal ? P + FVector(0., 0., GroundR + (StreamerRiseM + StreamerBobM) * Unit)
					: P - Body.Pivot->GetActorLocation();
				MaxRadius = FMath::Max(MaxRadius, Radius.Size());
			}
			++Parts;
		};
		TInlineComponentArray<UInstancedSkinnedMeshComponent*> Crowns(Body.Pivot.Get());
		for (const auto* Batch : Crowns)
		{
			if (!Batch->ComponentHasTag(TEXT("GlacierGrove"))) continue;
			const auto* Mesh = Batch->GetSkinnedAsset();
			if (!Mesh || !Mesh->GetPathName().StartsWith(TEXT("/Game/Megaplant_Library/Tree_")) ||
				Batch->IsCollisionEnabled() || !Batch->HasAnyFlags(RF_Transient) || !Batch->GetInstanceCount() ||
				Batch->GetNumMaterials() < 2 || Batch->CanEverAffectNavigation() || Batch->bVisibleInRayTracing) return false;
			Variants.Add(Mesh->GetFName());
			for (int32 Slot = 0; Slot < Batch->GetNumMaterials(); ++Slot)
			{
				auto* Mat = Cast<UMaterialInstanceDynamic>(Batch->GetMaterial(Slot));
				if (!Mat || Mat->GetMaterial()->GetFName() != TEXT("MA_OrbitalMegaTrees")) return false;
				if (Slot == 1)
				{
					const FLinearColor Tint = Mat->K2_GetVectorParameterValue(TEXT("BaseColor Tint"));
					if (Tint.B <= Tint.G || Tint.G <= Tint.R) return false;
				}
			}
			const FBox Box = Mesh->GetBounds().GetBox();
			for (int32 I = 0; I < Batch->GetInstanceCount(); ++I)
			{
				FTransform Part;
				if (!Batch->GetInstanceTransform(Batch->GetInstanceId(I), Part, true) || Part.ContainsNaN()) return false;
				const FVector Root = Site.InverseTransformPosition(Part.GetLocation());
				if (Root.Size() < 105. && Part.GetScale3D().Z * Box.Max.Z > 50. * Unit)
				{
					++Giants;
					Tallest = FMath::Max(Tallest, Part.GetScale3D().Z * Box.Max.Z / Unit);
				}
				if (FVector::Distance(Part.GetLocation(), Body.Pivot->GetActorLocation()) < OrbitalGlacierOcean::SeaRadiusM * Unit) return false;
				if (Root.X < -20. && Root.X > -95. && FMath::Abs(Root.Y) < 15. && Root.Z > -45.) return false;
				CheckBounds(Box, Part, false);
				++Trees;
			}
		}
		TInlineComponentArray<UInstancedStaticMeshComponent*> Batches(Body.Pivot.Get());
		Batches.Append(TInlineComponentArray<UInstancedStaticMeshComponent*>(Atmo));
		for (const auto* Batch : Batches)
		{
			const bool bCrystal = Batch->GetFName() == TEXT("GlacierIceStreamers");
			if (!bCrystal && Batch->GetFName() != TEXT("GlacierStormArcs") && !Batch->ComponentHasTag(TEXT("GlacierSite"))) continue;
			if (!Batch->GetStaticMesh()) return false;
			const FBox Box = Batch->GetStaticMesh()->GetBoundingBox();
			const bool bGrove = Batch->ComponentHasTag(TEXT("GlacierGrove"));
			if (bGrove)
			{
				++GroveBatches;
				if (Batch->IsCollisionEnabled() || !Batch->HasAnyFlags(RF_Transient) || Batch->GetInstanceCount() == 0) return false;
				for (int32 Slot = 0; Slot < Batch->GetNumMaterials(); ++Slot)
				{
					const auto* Mat = Batch->GetMaterial(Slot);
					if (!Mat || !Mat->GetMaterial()->GetName().StartsWith(TEXT("M_Glacier"))) return false;
				}
				Understory += Batch->GetInstanceCount();
			}
			for (int32 I = 0; I < Batch->GetInstanceCount(); ++I)
			{
				FTransform Part;
				if (!Batch->GetInstanceTransform(I, Part, !bCrystal)) return false;
				CheckBounds(Box, Part, bCrystal);
			}
		}
		const double Clearance = LowShellRadiusM - MaxRadius / Unit;
		if (!Parts || Clearance < 4.)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Glacier shell clearance failed (parts=%d, margin=%.2fm)"), Parts, Clearance);
			return false;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Glacier shell PASS (parts=%d, low tide margin=%.2fm)"), Parts, Clearance);
		if (GroveBatches != 3 || Variants.Num() < 7 || Giants < 3 || Understory < 100 || Tallest < 120.)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Glacier grove incomplete (batches=%d, giants=%d, understory=%d)"),
				GroveBatches, Giants, Understory);
			return false;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Glacier grove PASS (trees=%d, Megaplant variants=%d, city giants=%d, understory=%d, tallest=%.1fm)"),
			Trees, Variants.Num(), Giants, Understory, Tallest);

		// Tide periodicity, C1 boundaries, height ordering, and airflow signs.
		const auto T0 = EvaluateTide(0.0);
		const auto T180 = EvaluateTide(TidePeriodSeconds);
		if (FMath::Abs(T0.TideHeightM - T180.TideHeightM) > 1e-4 || T0.TideHeightM >= CrossBridgeMid.Z
			|| HighTideHeightM <= CrossBridgeMid.Z || HighTideHeightM >= CloudPad.Z)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Glacier tide height ordering invalid"));
			return false;
		}
		for (double B : {0.0, 60.0, 95.0, 135.0, 180.0})
		{
			const auto A = EvaluateTide(B - 0.01);
			const auto C = EvaluateTide(B + 0.01);
			if (FMath::Abs(C.TideHeightM - A.TideHeightM) / 0.02 > 0.05)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Glacier tide discontinuity at t=%.1f"), B);
				return false;
			}
		}
		const auto Rising = EvaluateTide(77.5);
		const auto Receding = EvaluateTide(157.5);
		if (Rising.VerticalFlow <= 0.5f || Receding.VerticalFlow >= -0.5f)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Glacier airflow sign invalid rising=%.2f receding=%.2f"),
				Rising.VerticalFlow, Receding.VerticalFlow);
			return false;
		}

		// Atmosphere outer boundary must be zero (no jump on entry/exit), sheltered spots must calm wind.
		const auto EdgeSample = SampleAtmosphere(SiteNormal * (OuterR + 10.f), SurfaceR, GroundR, OuterR, 115.0);
		const auto InsideSample = SampleAtmosphere(SiteNormal * (GroundR + 8000.f), SurfaceR, GroundR, OuterR, 115.0);
		const FTransform LocalSite = Frame(GroundR, SurfaceR);
		const auto LeewardSample = SampleAtmosphere(LocalSite.TransformPosition(LeewardPad + FVector(0, 0, 2)), SurfaceR, GroundR, OuterR, 115.0);
		const auto RuinSample = SampleAtmosphere(LocalSite.TransformPosition(IceRuin + FVector(0, 0, 2)), SurfaceR, GroundR, OuterR, 115.0);
		if (EdgeSample.bInAtmosphere || EdgeSample.DragRate != 0.f || !EdgeSample.WindVelocityLocalCm.IsNearlyZero()
			|| !InsideSample.bInAtmosphere || InsideSample.DragRate <= 0.2f
			|| LeewardSample.ShelterAlpha < 0.95f || RuinSample.ShelterAlpha < 0.95f)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Glacier atmosphere continuity/shelter failed edge=%d inDrag=%.2f lee=%.2f ruin=%.2f"),
				EdgeSample.bInAtmosphere ? 1 : 0, InsideSample.DragRate, LeewardSample.ShelterAlpha, RuinSample.ShelterAlpha);
			return false;
		}

		// CloudPad approach corridor must be unobstructed.
		const FVector ApproachStart = Site.TransformPosition(CloudPad + FVector(-48., 0., 12.));
		const FVector ApproachEnd = Site.TransformPosition(CloudPad + FVector(0., 0., 8.));
		if (World->SweepTestByChannel(ApproachStart, ApproachEnd, Site.GetRotation(),
			ECC_Pawn, FCollisionShape::MakeBox(FVector(450., 350., 180.))))
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Glacier CloudPad approach corridor obstructed"));
			return false;
		}

		// Solid deck checks on all key B1/B2/B3 platforms.
		const FVector Decks[] = {CloudPad, CrossBridgeMid, SecondTower + FVector(0, 0, 38),
			CityPlaza, LeewardPad, AerialIslandA, AerialIslandB, IceRuin};
		for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Decks)); ++I)
		{
			const FVector W = Site.TransformPosition(Decks[I]);
			const FVector Up = (W - Body.Pivot->GetActorLocation()).GetSafeNormal();
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(Hit, W + Up * 320., W - Up * 80., ECC_Pawn)
				|| FVector::Distance(Hit.ImpactPoint, W) > 60. || (Hit.ImpactNormal | Up) < 0.70)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Glacier deck %d missing at %s hit=%s dist=%.1f"),
					I, *Decks[I].ToString(), *GetNameSafe(Hit.GetComponent()), Hit.Distance);
				return false;
			}
		}

		// Check the terrain under both foundations, including the uphill edges and ruin portal.
		auto* Terrain = Body.Pivot->FindComponentByClass<UOrbitalTerrainMesh>();
		if (!Terrain) return false;
		for (const FVector& Deck : {LeewardPad, IceRuin})
		{
			const double Half = Deck == IceRuin ? 8. : 10.;
			for (double X : {-Half, 0., Half})
			for (double Y : {-Half, 0., Half})
			{
				const FVector W = Site.TransformPosition(Deck + FVector(X, Y, 0.));
				const FVector Up = Site.GetUnitAxis(EAxis::Z);
				FHitResult Hit;
				if (Terrain->LineTraceComponent(Hit, W + Up * 1500., W - Up * 30., FCollisionQueryParams::DefaultQueryParam))
				{
					UE_LOG(LogERWFC, Error, TEXT("[Orbital] Glacier terrain intrudes on deck %s at %.1f %.1f"), *Deck.ToString(), X, Y);
					return false;
				}
			}
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Glacier foundation clearance PASS (18 terrain traces)"));

		// Check Glacier retreat stair samples.
		const TArray<FVector> Stair = RetreatStairPath();
		int32 StairSamples = 0;
		for (int32 Leg = 1; Leg < Stair.Num(); ++Leg)
		{
			const int32 Steps = FMath::CeilToInt(FVector::Distance(Stair[Leg - 1], Stair[Leg]) / 2.0);
			for (int32 I = 0; I <= Steps; ++I)
			{
				const FVector P = FMath::Lerp(Stair[Leg - 1], Stair[Leg], double(I) / Steps);
				const FVector W = Site.TransformPosition(P);
				const FVector Up = (W - Body.Pivot->GetActorLocation()).GetSafeNormal();
				FHitResult Hit;
				if (!World->LineTraceSingleByChannel(Hit, W + Up * 300., W - Up * 120., ECC_Pawn)
					|| FVector::Distance(Hit.ImpactPoint, W) > 80.)
				{
					UE_LOG(LogERWFC, Error, TEXT("[Orbital] Glacier retreat stair gap leg=%d at %s"), Leg, *P.ToString());
					return false;
				}
				++StairSamples;
			}
		}

		// Verify Glacier patrol drones exist.
		int32 GlacierDrones = 0;
		if (const AOrbitalGameMode* GM = World->GetAuthGameMode<AOrbitalGameMode>())
		{
			for (const auto& Drone : GM->GetDrones())
			{
				if (IsValid(Drone) && FVector::Dist(Drone->GetActorLocation(), Body.Pivot->GetActorLocation()) < OuterR * 1.6)
				{
					++GlacierDrones;
				}
			}
		}
		if (GlacierDrones < 2)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Expected >=2 Glacier drones, got %d"), GlacierDrones);
			return false;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Glacier site PASS (tide=180s, shelter, 8 decks, %d stair samples, drones=%d)"),
			StairSamples, GlacierDrones);
		return true;
	}

	bool CheckMeridianDeck(UWorld* World, const UOrbitalGravitySubsystem* Gravity,
		const AOrbitalGravityZone& Field, int32 Count, double HalfWidth)
	{
		const FTransform Hub = Field.GetActorTransform();
		const double Deck = Field.GetRingOuterRadius();
		const double Roof = Field.GetRingInnerRadius();
		const FVector Axis = Hub.GetUnitAxis(EAxis::X);
		const bool bOuter = (Count >= 100);
		const double WalkX = HalfWidth * 0.65;
		const double ProbeX = HalfWidth * 0.60;
		const int32 SectorBays = Count / 3;

		FCollisionQueryParams Params(SCENE_QUERY_STAT(MeridianDeckCheck), false);
		Params.bReturnFaceIndex = true;
		const FCollisionShape Capsule = FCollisionShape::MakeCapsule(48, 100);

		// 1. Continuous 360-degree walkable corridor sweep along the intact side deck.
		FVector Last = Hub.TransformPosition({WalkX, 0., Deck - 125.});
		for (int32 I = 1; I <= Count * 8; ++I)
		{
			const double A = UE_TWO_PI * I / (Count * 8);
			const FVector Out = Hub.TransformVectorNoScale({0, FMath::Sin(A), FMath::Cos(A)});
			const FVector Here = Hub.GetLocation() + Out * (Deck - 125) + Axis * WalkX;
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

		auto CheckFace = [&](const FVector& Start, const FVector& End, bool bExpectGlass, int32 Bay, const TCHAR* FaceName, FHitResult* OutHit = nullptr) -> bool
		{
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params) || !Hit.GetComponent())
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Meridian %s missing at bay %d/%d"), FaceName, Bay, Count);
				return false;
			}
			int32 Section = INDEX_NONE;
			const UMaterialInterface* Pane = Hit.GetComponent()->GetMaterialFromCollisionFaceIndex(Hit.FaceIndex, Section);
			const bool bIsGlass = (Pane && Pane->GetBlendMode() == BLEND_Translucent);
			if (bIsGlass != bExpectGlass)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Meridian %s bay %d/%d expected glass=%d got=%d (mat=%s face=%d d=%.2f)"),
					FaceName, Bay, Count, bExpectGlass ? 1 : 0, bIsGlass ? 1 : 0, *GetNameSafe(Pane), Hit.FaceIndex, Hit.Distance);
				return false;
			}
			if (OutHit) *OutHit = Hit;
			return true;
		};

		// 2. Gravity envelope + exact 4-phase glass/opaque cadence on Top, Bottom, Left, and Right.
		for (int32 I = 0; I < Count; ++I)
		{
			const double A = UE_TWO_PI * (I + 0.53) / Count;
			const FVector Out = Hub.TransformVectorNoScale({0, FMath::Sin(A), FMath::Cos(A)});
			const FVector Probe = Hub.GetLocation() + Out * (Deck - 220) + Axis * ProbeX;
			const FVector MidProbe = Hub.GetLocation() + Out * ((Deck + Roof) * 0.5);
			FOrbitalGravitySample Sample;
			if (!Gravity->SampleGravity(Probe, Sample) || Sample.SourceZone.Get() != &Field
				|| !Sample.GravityDir.Equals(Out, .001) || Gravity->SampleGravity(Probe + Axis * (HalfWidth + 500), Sample))
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Meridian gravity mismatch %d/%d"), I, Count);
				return false;
			}

			const int32 Block = ((I + 1) % Count) / 2;
			const int32 Phase = (Block + 2) % 4;
			const bool bTopGlass = (Phase == 0 || Phase == 3);
			const bool bBotGlass = (Phase == 0 || Phase == 3);
			const bool bSideGlass = (Phase == 0 || Phase == 1);

			FHitResult FloorHit;
			if (!CheckFace(Probe, Probe + Out * 350, bBotGlass, I, TEXT("bottom"), &FloorHit)
				|| !FloorHit.GetActor() || !FloorHit.GetActor()->ActorHasTag(TEXT("Orbital_Meridian"))
				|| FMath::Abs(FloorHit.Distance - 220) > 4)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Meridian floor %d/%d hit=%s d=%.1f"), I, Count, *GetNameSafe(FloorHit.GetActor()), FloorHit.Distance);
				return false;
			}
			if (!CheckFace(Probe, Probe - Out * (Deck - Roof + 150), bTopGlass, I, TEXT("top"))) return false;
			if (!CheckFace(MidProbe, MidProbe - Axis * (HalfWidth + 300), bSideGlass, I, TEXT("left"))) return false;
			if (!CheckFace(MidProbe, MidProbe + Axis * (HalfWidth + 300), bSideGlass, I, TEXT("right"))) return false;
		}

		// 3. Regular openings: 12 per wheel (3 Top, 3 Bottom, 3 Left, 3 Right).
		int32 OpeningsChecked = 0;
		auto CheckOpening = [&](int32 SeamBay, const FVector& LocalOffset, const FVector& LocalEnd, const FVector& Out, const TCHAR* Name) -> bool
		{
			const FVector Start = Hub.TransformPosition(LocalOffset);
			const FVector End = Hub.TransformPosition(LocalEnd);
			const FQuat Rot = FQuat::FindBetweenNormals(FVector::UpVector, -Out);
			FHitResult Hit;
			if (World->SweepSingleByChannel(Hit, Start, End, Rot, ECC_Pawn, Capsule))
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Meridian %s opening at bay %d/%d blocked by %s at %.1f cm"),
					Name, SeamBay, Count, *GetNameSafe(Hit.GetActor()), Hit.Distance);
				return false;
			}
			++OpeningsChecked;
			return true;
		};

		for (int32 S = 0; S < 3; ++S)
		{
			const int32 Base = S * SectorBays;
			auto DirOf = [&](int32 SeamBay) -> FVector
			{
				const double Ang = UE_TWO_PI * SeamBay / Count;
				return FVector(0., FMath::Sin(Ang), FMath::Cos(Ang));
			};
			if (bOuter)
			{
				const FVector DBot = DirOf(Base);
				const FVector DLeft = DirOf(Base + 10);
				const FVector DTop = DirOf(Base + 20);
				const FVector DRight = DirOf(Base + 30);
				if (!CheckOpening(Base, DBot * (Deck - 400.), DBot * (Deck + 500.), Hub.TransformVectorNoScale(DBot), TEXT("bottom"))) return false;
				if (!CheckOpening(Base + 10, DLeft * (Deck - 400.) - FVector(HalfWidth - 400., 0., 0.), DLeft * (Deck - 400.) - FVector(HalfWidth + 500., 0., 0.), Hub.TransformVectorNoScale(DLeft), TEXT("left"))) return false;
				if (!CheckOpening(Base + 20, DTop * (Roof + 400.), DTop * (Roof - 500.), Hub.TransformVectorNoScale(DTop), TEXT("top"))) return false;
				if (!CheckOpening(Base + 30, DRight * (Deck - 400.) + FVector(HalfWidth - 400., 0., 0.), DRight * (Deck - 400.) + FVector(HalfWidth + 500., 0., 0.), Hub.TransformVectorNoScale(DRight), TEXT("right"))) return false;
			}
			else
			{
				const FVector DLeft = DirOf(Base + 6);
				const FVector DZip = DirOf(Base + 12);
				const FVector TZip = FVector::CrossProduct(FVector::ForwardVector, DZip).GetSafeNormal();
				const FVector DRight = DirOf(Base + 18);
				if (!CheckOpening(Base + 6, DLeft * (Deck - 300.) - FVector(HalfWidth - 300., 0., 0.), DLeft * (Deck - 300.) - FVector(HalfWidth + 400., 0., 0.), Hub.TransformVectorNoScale(DLeft), TEXT("left"))) return false;
				if (!CheckOpening(Base + 12, DZip * (Deck - 300.), DZip * (Deck + 400.), Hub.TransformVectorNoScale(DZip), TEXT("bottom"))) return false;
				if (!CheckOpening(Base + 12, DZip * (Roof + 300.) + TZip * 200., DZip * (Roof - 400.) + TZip * 200., Hub.TransformVectorNoScale(DZip), TEXT("top"))) return false;
				if (!CheckOpening(Base + 18, DRight * (Deck - 300.) + FVector(HalfWidth - 300., 0., 0.), DRight * (Deck - 300.) + FVector(HalfWidth + 400., 0., 0.), Hub.TransformVectorNoScale(DRight), TEXT("right"))) return false;
			}
		}

		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Meridian PASS deck=%.0f bays=%d openings=%d seams=%d"), Deck, Count, OpeningsChecked, Count * 8);
		return true;
	}
}
#endif
