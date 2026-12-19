#include "Campaign/Tests/ERSmokeDriverSubsystem.h"

#if !UE_BUILD_SHIPPING
#include "Campaign/ERHealthComponent.h"
#include "Campaign/ERProjectilePoolSubsystem.h"
#include "Sanctum/SanctumEncounter.h"
#include "Campaign/ERRunSubsystem.h"
#include "Camera/CameraComponent.h"
#include "Core/ERLog.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PostProcessVolume.h"
#include "EngineUtils.h"
#include "Components/PointLightComponent.h"
#include "Components/ArrowComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Orbital/OrbitalOasisAtmosphere.h"
#include "Components/LocalFogVolumeComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/InstancedSkinnedMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/Material.h"
#include "ProceduralMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Orbital/OrbitalCharacter.h"
#include "Orbital/OrbitalDetailGrid.h"
#include "Misc/CommandLine.h"
#include "Orbital/OrbitalGameMode.h"
#include "Orbital/OrbitalGravitySubsystem.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Orbital/OrbitalHabitat.h"
#include "Orbital/OrbitalOasisHall.h"
#include "Kismet/GameplayStatics.h"
#include "Orbital/OrbitalMeadowStreamer.h"
#include "Orbital/OrbitalMovementComponent.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "Orbital/OrbitalSkiff.h"
#include "Orbital/OrbitalSolarSystem.h"
#include "Sanctum/SanctumEnemy.h"
#include "Sanctum/SanctumRelicDrop.h"
#include "Sanctum/SanctumRifle.h"

namespace
{
	TArray<FVector> GSmokeInitBodyPos;
	FVector GSmokeInitHeroRelOasis = FVector::ZeroVector;
	bool GHallStart = false;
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
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis ruins parts=%d tetras=%d high=%d/%d/%d batches=%d"),
			Parts, Tetras, Tall[0], Tall[1], Tall[2], Groups.Num());
		return Tetras >= 5 && Tall[0] && Tall[1] && Tall[2] && Groups.Num() <= 16
			&& Finishes.Contains(TEXT("M_OrbitalPrecast")) && Finishes.Contains(TEXT("M_OrbitalAshlar"))
			&& Finishes.Contains(TEXT("M_OrbitalInlay")) && Finishes.Contains(TEXT("M_OrbitalGlow"));
	}

	bool CheckOasis(UWorld* World, const UOrbitalGravitySubsystem* Gravity, const AOrbitalGravityZone& Field)
	{
		TActorIterator<AOrbitalHabitat> It(World);
		if (!It) return false;
		const AOrbitalHabitat* Habitat = *It;
		if (!CheckOasisRuins(*Habitat) || !Habitat->HallBase.IsValid()) return false;
		const FTransform Deck = Habitat->HallBase->GetActorTransform();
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
		const auto ValidPlant = [&](const TCHAR* Name, const FTransform& Plant, double UpDotLimit = -.999)
		{
			const FVector P = Frame.InverseTransformPosition(Plant.GetLocation());
			const FVector Radial(0, P.Y, P.Z);
			const FVector Up = Frame.InverseTransformVectorNoScale(Plant.GetUnitAxis(EAxis::Z));
			const double Angle = FMath::Atan2(-P.Y, -P.Z);
			if (FMath::Cos(3 * Angle) <= 0 || Radial.Size() < 43900 || Radial.Size() > 45030
				|| (Radial.GetSafeNormal() | Up) > UpDotLimit ||
				OrbitalHall::InClearing(Deck.InverseTransformPosition(Plant.GetLocation()), 0.))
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
		for (int32 I = 0; I < 5; ++I)
		{
			if (Species[I] < 180)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Orbital] Oasis species %s has only %d instances"), SpeciesKeys[I], Species[I]);
				return false;
			}
		}
		if (Species[5] < 150)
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
		return Firs > 7500 && FirVariants.Num() == 8 && Bushes > 1800 && BushVariants.Num() == 4 && MeadowTrees > 1500;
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

	if (SmokePhaseTime > 12.f || SmokeFrames > 6000 + FMath::CeilToInt(50.f / FMath::Max(DeltaSeconds, .001f)))
	{
		Fail(TEXT("Timeout"));
		return;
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
			FMath::Abs(SolarKey->SourceRadius - SunActor->SunRadius) > 1.f ||
			SolarKey->CastShadows)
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
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Editor lighting rig PASS: SolarPointLight cd=%.0f temp=%.0fK source=%.0fcm, directional=0, habitatFill=%d"),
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
		const FVector Expected = bStartInside ? Hall->HomeMarker->GetRelativeLocation() : FVector(0., 1468., 0.);
		if (FVector::Dist2D(SpawnPoint, Expected) > 75. || (bStartInside &&
			Move->CurrentFloor.HitResult.GetActor() != Hall))
		{
			Fail(FString::Printf(TEXT("Wrong Hall/trail spawn %s"), *SpawnPoint.ToString()));
			return;
		}
		for (FVector Normal : {FVector::ForwardVector, -FVector::ForwardVector, FVector::RightVector, -FVector::RightVector, FVector::UpVector})
		{
			const FVector Center(0., 0., 3650.);
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(Hit, Deck.TransformPosition(Center + Normal*5100.),
				Deck.TransformPosition(Center + Normal*3800.), ECC_Pawn) || Hit.GetActor() != Hall)
			{
				Fail(TEXT("Missing Hall wall or roof collision"));
				return;
			}
		}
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
				UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis meadow radii fine=%.1f near=%.1f mid=%.1f..%.1f far=%.1f..%.1f m"),
					Streamer->FineGrassRadiusMeters, Streamer->NearRadiusMeters, Streamer->MidInnerRadiusMeters,
					Streamer->MidOuterRadiusMeters, Streamer->FarInnerRadiusMeters, Streamer->FarOuterRadiusMeters);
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
					const float Radius = CName.StartsWith(TEXT("OasisFar_")) ? Streamer->FarOuterRadiusMeters :
						CName.StartsWith(TEXT("OasisMid_")) ? Streamer->MidOuterRadiusMeters :
						CName.StartsWith(TEXT("OasisFine_")) ? Streamer->FineGrassRadiusMeters : Streamer->NearRadiusMeters;
					int32 StartCm, EndCm;
					Comp->GetCullDistances(StartCm, EndCm);
					if (Fade.Num() < 8 || Fade[7] != Radius || Fade[6] * 100.f > StartCm + 1 ||
						EndCm <= Radius * 100.f || Fade[4] > Fade[5] || Fade[5] > Fade[6] || Fade[6] > Fade[7])
					{
						Fail(FString::Printf(TEXT("Oasis fade/cull mismatch %s radius=%.1f end=%d"), *CName, Radius, EndCm));
						return;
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
							(Rad.GetSafeNormal() | Up) > -.86 || OrbitalHall::InClearing(Deck.InverseTransformPosition(P.GetLocation()), 0.))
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

		if (!Ship || !Ship->HasHull() || Ship->GetAttachParentActor() != Bodies[1].Pivot.Get() || Ship->CanBoard(*Hero))
		{
			Fail(TEXT("Skiff missing, unmoored or reachable from outside the cockpit"));
			return;
		}
		GSkiffStart = Ship->GetActorTransform().GetRelativeTransform(Bodies[1].CurrTransform);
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
		constexpr double Goals[] = {4500., 8200., 4300., OrbitalHall::SpawnX, 4500., 8200.};
		const FVector Goal = SmokePhase == 56 ?
			Deck.InverseTransformPosition(Body->CurrTransform.TransformPosition({0., 1468., -44760.})) :
			FVector(Goals[SmokePhase - 50], 0., 0.);
		const FVector Delta(Goal.X-P.X, Goal.Y-P.Y, 0.);
		if (Move->IsInZeroG() || SmokePhaseTime > 11.5f)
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
		const FVector Recalled = StageActor->GetBody(1)->CurrTransform.InverseTransformPosition(Hero->GetActorLocation());
		if (!Docked.Equals(GSkiffStart,.01) || FVector::Dist(Recalled, GSmokeInitHeroRelOasis) > 50.)
		{
			Fail(TEXT("B recall missed the chosen home or moving dock"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Skiff walk-on + F + ground sweep + lift + fixed cockpit + boost/roll + brake + exit + B recall PASS"));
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
		Hero->SetActorLocation(Cube->CurrTransform.TransformPosition({-34500.,0.,-4220.}),
			false, nullptr, ETeleportType::TeleportPhysics);
		Move->StopMovementImmediately();
		Hero->RefreshOrbitalFrameAfterTeleport();
		SmokePhase = 30;
		SmokePhaseTime = 0.f;
		return;
	}
	case 30:
	{
		if (!StageActor->GetReliquary().IsReady() || !Move->IsMovingOnGround()) break;
		const auto& Cube = *StageActor->GetBody(4);
		if (Hero->GetActiveZone() != Cube.PrimaryZone.Get())
		{
			Fail(TEXT("Missing artificial gravity on the landing pad"));
			return;
		}
		const int32 Seed = StageActor->GetReliquary().GetLayout().Seed == 10 ? 3 : 10;
		if (!StageActor->RequestReliquaryLayout(Seed) || StageActor->GetReliquary().IsReady() ||
			StageActor->RequestReliquaryLayout(Seed+1))
		{
			Fail(TEXT("Reliquary dock reset failed to lock the interior"));
			return;
		}
		FHitResult DoorHit;
		if (!World->LineTraceSingleByChannel(DoorHit, Cube.CurrTransform.TransformPosition({-30000.,0.,-4200.}),
			Cube.CurrTransform.TransformPosition({-28000.,0.,-4200.}), ECC_Pawn))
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
		if (!Interior.IsReady()) break;
		if (!(Interior.GetLayout() == ER::Sanctum::Generate(Expected)) ||
			Interior.ResidentSections() != Interior.GetLayout().Rooms.Num() + 1 ||
			Hero->GetActiveZone() != Cube.PrimaryZone.Get() || !Move->IsMovingOnGround() ||
			StageActor->GetShatteredCount() != 1 || StageActor->GetTotalTargetCount() != 9)
		{
			Fail(TEXT("Reliquary reset lost layout, deck or campaign progress"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary reseed PASS seed=%d, dock and beacons preserved"), Expected);
		// Start outside the arrival room's collision range. Then approach the
		// threshold and exercise both directions with normal character movement.
		Hero->SetActorLocation(Cube.CurrTransform.TransformPosition({-26800.,0.,-4220.}),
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
		const auto& Plan = Interior.GetLayout();
		const FTransform& T = Cube.CurrTransform;
		const FVector Origin = FOrbitalReliquary::Arrival();
		const FVector P = T.InverseTransformPosition(Hero->GetActorLocation());
		bool bRotate = false;
		FOrbitalGravitySample Field;
		if (!Plan.Check() || !Move->IsMovingOnGround() || Hero->GetActiveZone() != Cube.PrimaryZone.Get() ||
			Hero->GetReferenceBodyIndex() != Cube.BodyIndex || FMath::Abs(P.X+26800.) > 25. ||
			StageActor->FindReferenceBody(T.TransformPosition({-41000,0,0}), INDEX_NONE, bRotate, &Field) != Cube.BodyIndex ||
			bRotate || Field.bHasGravity)
		{
			Fail(FString::Printf(TEXT("Reliquary frame, plan or gravity mismatch %s"), *P.ToCompactString()));
			return;
		}
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(ReliquaryRoute), false, Hero);
		auto Blocked = [&](FVector A, FVector B, FCollisionShape Shape)
		{
			FHitResult Hit;
			return World->SweepSingleByChannel(Hit, T.TransformPosition(A), T.TransformPosition(B),
				T.GetRotation(), ECC_Pawn, Shape, Query);
		};
		const FCollisionShape Capsule = FCollisionShape::MakeCapsule(Hero->GetSimpleCollisionRadius(), Hero->GetSimpleCollisionHalfHeight());
		const FVector Waist(0, 0, 125);
		if (Blocked({-43000,0,0}, {-31000,0,0}, FCollisionShape::MakeBox(FVector(500,720,250))) ||
			!Blocked({-43000,6500,0}, {-36000,6500,0}, Capsule) ||
			!Blocked({-31000,0,0}, {-27000,0,0}, Capsule) ||
			Blocked({-34600,0,-4275}, Origin + Waist, Capsule))
		{
			Fail(TEXT("Reliquary inlet, hull, bulkhead or Arrival passage invalid"));
			return;
		}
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
			Hero->RecallToStartBay();
			SmokePhase = 33;
		}
		Move->StopMovementImmediately();
		Hero->RefreshOrbitalFrameAfterTeleport();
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
		if (FVector::Dist2D(Drop->GetActorLocation(), Hero->GetActorLocation()) > 650. ||
			Room->ToLocal(Drop->GetActorLocation()).Z < -700.)
		{
			Fail(TEXT("Loot escaped the room after landing"));
			return;
		}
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
			StageActor->GetShatteredCount() != 1 || UERRunSubsystem::Get(World)->GetHaste() != 1)
		{
			Fail(TEXT("Reset leaked room state or removed player build"));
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
