#include "Orbital/Oasis/OrbitalOasisGameplay.h"
#include "Orbital/Structures/OrbitalPillarLinks.h"
#include "Campaign/Combat/ERCombatVFX.h"
#include "Audio/ERCombatAudio.h"
#include "Camera/CameraComponent.h"
#include "Campaign/Progression/ERInventorySubsystem.h"
#include "Campaign/Progression/ERRunSubsystem.h"
#include "Components/InstancedSkinnedMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERAssetCatalog.h"
#include "Core/ERCollisionChannels.h"
#include "Core/ERLog.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/CollisionProfile.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Orbital/Player/OrbitalCharacter.h"
#include "Orbital/Mode/OrbitalGameMode.h"
#include "Orbital/Oasis/OrbitalHabitat.h"
#include "Orbital/Framework/OrbitalLocalISM.h"
#include "Orbital/Oasis/OrbitalMeadowStreamer.h"
#include "Orbital/Oasis/OrbitalOasisHall.h"
#include "Orbital/World/OrbitalSceneBuilder.h"
#include "Orbital/Player/OrbitalSkiff.h"
#include "Orbital/World/OrbitalSolarSystem.h"
#include "Sanctum/Combat/SanctumEnemy.h"

namespace
{
	const FLinearColor GCoolWhiteA(0.92f, 0.97f, 1.00f);
	const FLinearColor GCoolWhiteB(0.66f, 0.84f, 1.00f);
	const FLinearColor GGoldA(1.00f, 0.80f, 0.24f);
	const FLinearColor GGoldB(0.96f, 0.50f, 0.06f);
	const FLinearColor GAlertCore(1.00f, 0.36f, 0.14f);

	constexpr int32 GAmbientMaxDrones = 8;
	constexpr int32 GTotalOasisMaxDrones = 24;
	constexpr int32 GFirstDefenseWaveCount = 6;
	constexpr int32 GSecondDefenseWaveCount = 4;

	FVector CylinderInward(const FVector& P)
	{
		return FVector(0.0, -P.Y, -P.Z).GetSafeNormal();
	}

	double SegmentPointDistSq(const FVector& A, const FVector& B, const FVector& P, float MaxFrac, float& OutFrac)
	{
		const FVector Seg = B - A;
		const double LenSq = Seg.SizeSquared();
		OutFrac = (LenSq > 1e-4) ? FMath::Clamp(float(FVector::DotProduct(P - A, Seg) / LenSq), 0.f, MaxFrac) : 0.f;
		return FVector::DistSquared(A + Seg * OutFrac, P);
	}

	void SetGlowParams(UMaterialInstanceDynamic* MID, const FLinearColor& A, const FLinearColor& B, float Strength, float FlowSpeed = 0.f)
	{
		if (!MID) return;
		MID->SetVectorParameterValue(TEXT("ColorA"), A);
		MID->SetVectorParameterValue(TEXT("ColorB"), B);
		MID->SetScalarParameterValue(TEXT("EmissiveStrength"), Strength);
		MID->SetScalarParameterValue(TEXT("FlowSpeed"), FlowSpeed);
	}

	bool TraceAndDamagePlayerAlongBeam(
		UWorld* World,
		AActor* IgnoreSelf,
		const FVector& WorldStart,
		const FVector& WorldEnd,
		float BeamRadiusCm,
		float Damage,
		FVector& OutHitEnd)
	{
		OutHitEnd = WorldEnd;
		if (!World) return false;
		APlayerController* PC = World->GetFirstPlayerController();
		APawn* Player = PC ? PC->GetPawn() : nullptr;

		FCollisionQueryParams Params(SCENE_QUERY_STAT(OasisLaserTrace), false, IgnoreSelf);
		if (Player)
		{
			Params.AddIgnoredActor(Player);
		}
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, WorldStart, WorldEnd, ECC_Visibility, Params))
		{
			OutHitEnd = Hit.ImpactPoint;
		}

		if (!Player || Damage <= 0.f) return false;
		const FVector PlayerPos = Player->GetActorLocation();
		const FVector UpAxis = Player->GetActorUpVector() * 64.f;
		FVector SegPt, CapPt;
		FMath::SegmentDistToSegment(WorldStart, OutHitEnd, PlayerPos - UpAxis, PlayerPos + UpAxis, SegPt, CapPt);
		if (FVector::DistSquared(SegPt, CapPt) <= FMath::Square(BeamRadiusCm + 42.f))
		{
			FHitResult SynthHit(Player, nullptr, CapPt, (WorldStart - OutHitEnd).GetSafeNormal());
			FPointDamageEvent Event(Damage, SynthHit, (OutHitEnd - WorldStart).GetSafeNormal(), nullptr);
			Player->TakeDamage(Damage, Event, nullptr, IgnoreSelf);
			return true;
		}
		return false;
	}

	void ApplyLaserBeamMeshTransform(
		UStaticMeshComponent* Beam,
		const FVector& WorldStart,
		const FVector& WorldEnd,
		float WidthCm)
	{
		if (!Beam) return;
		const FVector Delta = WorldEnd - WorldStart;
		const double Length = Delta.Size();
		if (Length <= 10.0)
		{
			Beam->SetVisibility(false);
			return;
		}
		const FVector Mid = (WorldStart + WorldEnd) * 0.5;
		const FQuat Rot = FRotationMatrix::MakeFromX(Delta / Length).ToQuat();
		Beam->SetWorldLocationAndRotation(Mid, Rot);
		Beam->SetWorldScale3D(FVector(Length * 0.01, WidthCm * 0.01, WidthCm * 0.01));
		Beam->SetVisibility(true);
	}
}

namespace OrbitalOasisLayout
{
	TArray<FOasisPillarSite> GeneratePillarSites(int32 Seed, const AOrbitalOasisHall* HallOverride)
	{
		static const FOasisPillarSite FallbackSites[NumStrips][PillarsPerStrip] = {
			{ { 0, -525.0, 105.0 }, { 0, -175.0, -90.0 }, { 0, 175.0,  90.0 }, { 0, 525.0, -105.0 } },
			{ { 1, -560.0,  85.0 }, { 1, -185.0, -80.0 }, { 1, 165.0,  75.0 }, { 1, 535.0,   80.0 } },
			{ { 2, -560.0, -75.0 }, { 2, -195.0, 105.0 }, { 2, 170.0, 105.0 }, { 2, 555.0,  -75.0 } },
		};

		constexpr double MinX = -670.0;
		constexpr double MaxX = 670.0;
		constexpr double MaxAbsY = 155.0;
		constexpr double MinSpan = 1040.0;
		constexpr double MaxSpan = 1240.0;
		constexpr double MaxCenterShift = 45.0;
		constexpr double SlotXJitter = 48.0;
		constexpr double TargetMaxRatio = 1.22;
		constexpr double MinConsecDist = 300.0;
		constexpr double MaxConsecDist = 480.0;

		FRandomStream Rng(Seed ^ 0x3C7E91B5);
		TArray<FOasisPillarSite> Result;
		Result.Reserve(PillarCount);

		for (int32 Strip = 0; Strip < NumStrips; ++Strip)
		{
			FOasisPillarSite Best[PillarsPerStrip];
			double BestRatio = TNumericLimits<double>::Max();
			bool bHasBest = false;

			for (int32 Attempt = 0; Attempt < 160; ++Attempt)
			{
				const double Span = Rng.FRandRange(float(MinSpan), float(MaxSpan));
				const double MaxShift = FMath::Min(MaxCenterShift, MaxX - Span * 0.5 - SlotXJitter);
				const double CenterX = (MaxShift > 0.0) ? Rng.FRandRange(float(-MaxShift), float(MaxShift)) : 0.0;
				const double Step = Span / double(PillarsPerStrip - 1);

				FOasisPillarSite Cand[PillarsPerStrip];
				bool bStripOk = true;
				for (int32 Slot = 0; Slot < PillarsPerStrip; ++Slot)
				{
					const double AnchorX = CenterX + (double(Slot) - 1.5) * Step;
					bool bSlotOk = false;
					for (int32 Draw = 0; Draw < 24; ++Draw)
					{
						const double CandX = FMath::Clamp(AnchorX + Rng.FRandRange(float(-SlotXJitter), float(SlotXJitter)), MinX, MaxX);
						const double CandY = Rng.FRandRange(float(-MaxAbsY), float(MaxAbsY));
						if (IsClearOfOasisBuildings(Strip, CandX, CandY, 0.0, HallOverride))
						{
							Cand[Slot] = { Strip, CandX, CandY };
							bSlotOk = true;
							break;
						}
					}
					if (!bSlotOk)
					{
						bStripOk = false;
						break;
					}
				}
				if (!bStripOk) continue;

				bool bAscendingX = true;
				for (int32 Slot = 0; Slot + 1 < PillarsPerStrip; ++Slot)
				{
					if (Cand[Slot].XMeters >= Cand[Slot + 1].XMeters)
					{
						bAscendingX = false;
						break;
					}
				}
				if (!bAscendingX) continue;

				auto Dist2D = [](const FOasisPillarSite& A, const FOasisPillarSite& B)
				{
					return FVector2D::Distance(FVector2D(A.XMeters, A.YMeters), FVector2D(B.XMeters, B.YMeters));
				};
				const double D01 = Dist2D(Cand[0], Cand[1]);
				const double D12 = Dist2D(Cand[1], Cand[2]);
				const double D23 = Dist2D(Cand[2], Cand[3]);
				const double D02 = Dist2D(Cand[0], Cand[2]);
				const double D13 = Dist2D(Cand[1], Cand[3]);
				const double D03 = Dist2D(Cand[0], Cand[3]);
				const double MinAdj = FMath::Min3(D01, D12, D23);
				const double MaxAdj = FMath::Max3(D01, D12, D23);
				const double MinNonAdj = FMath::Min3(D02, D13, D03);
				const double Ratio = MaxAdj / FMath::Max(1.0, MinAdj);

				if (MinAdj >= MinConsecDist && MaxAdj <= MaxConsecDist && MinNonAdj > MaxAdj * 1.25)
				{
					if (Ratio < BestRatio)
					{
						for (int32 Slot = 0; Slot < PillarsPerStrip; ++Slot) Best[Slot] = Cand[Slot];
						BestRatio = Ratio;
						bHasBest = true;
					}
					if (Ratio <= TargetMaxRatio)
					{
						break;
					}
				}
			}

			if (!bHasBest)
			{
				for (int32 Slot = 0; Slot < PillarsPerStrip; ++Slot)
				{
					FOasisPillarSite Site = FallbackSites[Strip][Slot];
					if (!IsClearOfOasisBuildings(Strip, Site.XMeters, Site.YMeters, 0.0, HallOverride))
					{
						bool bFound = false;
						for (int32 Ring = 1; Ring <= 10 && !bFound; ++Ring)
						{
							const double R = double(Ring) * 16.0;
							for (int32 AngleIdx = 0; AngleIdx < 16; ++AngleIdx)
							{
								const double Ang = double(AngleIdx) * UE_TWO_PI / 16.0;
								const double TX = FMath::Clamp(Site.XMeters + FMath::Cos(Ang) * R, MinX, MaxX);
								const double TY = FMath::Clamp(Site.YMeters + FMath::Sin(Ang) * R, -MaxAbsY, MaxAbsY);
								if (IsClearOfOasisBuildings(Strip, TX, TY, 0.0, HallOverride))
								{
									Site.XMeters = TX;
									Site.YMeters = TY;
									bFound = true;
									break;
								}
							}
						}
					}
					Best[Slot] = Site;
				}
			}

			for (int32 Slot = 0; Slot < PillarsPerStrip; ++Slot)
			{
				Result.Add(Best[Slot]);
			}
		}

		return Result;
	}

	const TArray<FOasisPillarSite>& GetPillarSites()
	{
		static const TArray<FOasisPillarSite> Sites = GeneratePillarSites(DefaultPillarLayoutSeed);
		return Sites;
	}

	FOasisMaterials LoadMaterials(UObject* Outer)
	{
		FOasisMaterials Mats;
		auto LoadMat = [Outer](const TCHAR* Path) -> UMaterialInterface*
		{
			return UERAssetCatalog::Load<UMaterialInterface>(Outer, Path);
		};
		UMaterialInterface* Precast = LoadMat(TEXT("/Game/Orbital/Materials/M_OrbitalPrecast.M_OrbitalPrecast"));
		UMaterialInterface* Ashlar = LoadMat(TEXT("/Game/Orbital/Materials/M_OrbitalAshlar.M_OrbitalAshlar"));
		UMaterialInterface* Inlay = LoadMat(TEXT("/Game/Orbital/Materials/M_OrbitalInlay.M_OrbitalInlay"));
		Mats.GlowBase = LoadMat(TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow"));

		UObject* OwnerObj = Outer ? Outer : GetTransientPackage();
		if (Precast)
		{
			if (auto* MID = UMaterialInstanceDynamic::Create(Precast, OwnerObj))
			{
				MID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.73f, 0.735f, 0.705f));
				Mats.Ivory = MID;
			}
		}
		if (Ashlar)
		{
			if (auto* MID = UMaterialInstanceDynamic::Create(Ashlar, OwnerObj))
			{
				MID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.039f, 0.047f, 0.067f));
				MID->SetScalarParameterValue(TEXT("Roughness"), 0.34f);
				Mats.Basalt = MID;
			}
		}
		if (Inlay)
		{
			if (auto* MID = UMaterialInstanceDynamic::Create(Inlay, OwnerObj))
			{
				MID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.56f, 0.37f, 0.16f));
				Mats.Gold = MID;
			}
		}
		return Mats;
	}

	FTransform ComputePillarFrame(int32 Strip, double XMeters, double YMeters, const FVector& HullScale)
	{
		FVector PosCm, InwardN;
		UOrbitalMeadowStreamer::SampleSurfaceStatic(Strip, XMeters, YMeters, PosCm, InwardN);
		const FVector Up = CylinderInward(PosCm);
		const FQuat Rot = FRotationMatrix::MakeFromZX(Up, FVector::ForwardVector).ToQuat();
		return FTransform(Rot, PosCm * HullScale, HullScale);
	}

	bool ProjectLocalPosToStripMeters(const FVector& LocalPosCm, int32& OutStrip, double& OutXMeters, double& OutYMeters)
	{
		OutXMeters = FMath::Clamp(LocalPosCm.X * 0.01, -860.0, 860.0);
		const double Angle = FMath::Atan2(LocalPosCm.Z, -LocalPosCm.Y);
		int32 BestStrip = 0;
		double BestAbsDelta = TNumericLimits<double>::Max();
		double BestDelta = 0.0;
		for (int32 S = 0; S < NumStrips; ++S)
		{
			const double BaseAngle = -UE_HALF_PI + double(S) * UE_TWO_PI / 3.0;
			const double Delta = FMath::Atan2(FMath::Sin(Angle - BaseAngle), FMath::Cos(Angle - BaseAngle));
			const double AbsDelta = FMath::Abs(Delta);
			if (AbsDelta < BestAbsDelta)
			{
				BestAbsDelta = AbsDelta;
				BestDelta = Delta;
				BestStrip = S;
			}
		}
		OutStrip = BestStrip;
		OutYMeters = FMath::Clamp(BestDelta * 450.0, -200.0, 200.0);
		return true;
	}

	void ComputeOrreryPose(const FVector& HullScale, FTransform& OutEyeTransform, FVector& OutInwardDir)
	{
		// Exact Y=0 central axis symmetrically opposite Hall (+600 m) at -600 m, ahead of the -X cylinder gate (-997 m).
		// Local +Y faces Habitat +X (straight toward the Landing Pad & Hall doorway); local +Z is Strip 0 inward normal.
		const FVector EyeCm(OrreryLocalX, 0.0, OrreryLocalZ);
		const FVector Inward = FVector::UpVector;
		const FQuat Rot = FRotationMatrix::MakeFromYZ(FVector::ForwardVector, Inward).ToQuat();
		OutEyeTransform = FTransform(Rot, EyeCm * HullScale, HullScale);
		OutInwardDir = Inward;
	}

	FQuat GetOrreryCoreSpin()
	{
		return FRotator(11.0, 27.0, 8.0).Quaternion();
	}

	void GetOrreryTetraCorners(TArray<FVector>& OutCorners)
	{
		OutCorners = {
			FVector(0.0, 0.0, -1.0),
			FVector(0.942809, 0.0, 1.0 / 3.0),
			FVector(-0.471405, 0.816497, 1.0 / 3.0),
			FVector(-0.471405, -0.816497, 1.0 / 3.0)
		};
	}

	UStaticMeshComponent* SpawnOasisMeshPart(
		AActor* Owner,
		USceneComponent* Parent,
		UStaticMesh* Mesh,
		UMaterialInterface* Material,
		const FVector& LocalPos,
		const FVector& Scale3D,
		const FQuat& LocalRot,
		bool bSolidCollision,
		bool bCastShadow,
		bool bEditorPreview,
		bool bBlockBattleLOS)
	{
		if (!Owner || !Parent || !Mesh) return nullptr;
		const EObjectFlags Flags = bEditorPreview
			? (RF_Transient | RF_DuplicateTransient | RF_TextExportTransient)
			: RF_NoFlags;
		auto* Comp = NewObject<UStaticMeshComponent>(Owner, NAME_None, Flags);
		Comp->SetupAttachment(Parent);
		Comp->SetMobility(EComponentMobility::Movable);
		Comp->SetStaticMesh(Mesh);
		if (Material)
		{
			Comp->SetMaterial(0, Material);
		}
		Comp->SetRelativeLocationAndRotation(LocalPos, LocalRot);
		Comp->SetRelativeScale3D(Scale3D);
		Comp->SetCanEverAffectNavigation(false);
		Comp->SetGenerateOverlapEvents(false);
		Comp->SetCastShadow(bCastShadow);
		if (!bCastShadow)
		{
			Comp->SetAffectDistanceFieldLighting(false);
			Comp->SetVisibleInRayTracing(false);
		}
		if (bEditorPreview)
		{
			Comp->bIsEditorOnly = true;
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		else if (bSolidCollision)
		{
			Comp->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			Comp->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
			Comp->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
			Comp->SetCollisionResponseToChannel(ER_TRACE_BATTLELOS, bBlockBattleLOS ? ECR_Block : ECR_Ignore);
		}
		else
		{
			Comp->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		}
		Comp->RegisterComponent();
		return Comp;
	}

	void BuildDoorPetals(
		AActor* Owner,
		USceneComponent* Parent,
		const FOasisMaterials& Mats,
		bool bEditorPreview,
		TArray<USceneComponent*>& OutPetalPivots,
		TArray<UStaticMeshComponent*>& OutGlowMeshes,
		UMaterialInstanceDynamic* GlowMID)
	{
		UStaticMesh* Cube = UERAssetCatalog::Load<UStaticMesh>(Owner, TEXT("/Engine/BasicShapes/Cube.Cube"));
		if (!Owner || !Parent || !Cube) return;
		UMaterialInterface* GlowMat = GlowMID ? static_cast<UMaterialInterface*>(GlowMID) : Mats.GlowBase;

		const EObjectFlags Flags = bEditorPreview
			? (RF_Transient | RF_DuplicateTransient | RF_TextExportTransient)
			: RF_NoFlags;

		OutPetalPivots.Reset();
		for (int32 I = 0; I < DoorPetalCount; ++I)
		{
			const double AngleRad = double(I) * UE_TWO_PI / double(DoorPetalCount);
			auto* LeafPivot = NewObject<USceneComponent>(Owner, NAME_None, Flags);
			LeafPivot->SetupAttachment(Parent);
			LeafPivot->SetMobility(EComponentMobility::Movable);
			LeafPivot->SetRelativeRotation(FQuat(FVector::ForwardVector, AngleRad));
			if (bEditorPreview)
			{
				LeafPivot->bIsEditorOnly = true;
			}
			LeafPivot->RegisterComponent();
			OutPetalPivots.Add(LeafPivot);

			// Solid brutalist iris wedge spanning center -> outer rim; slight X stagger prevents Z-fighting.
			const double XOff = (I % 2 == 0) ? -45.0 : 45.0;
			SpawnOasisMeshPart(Owner, LeafPivot, Cube, Mats.Basalt,
				FVector(XOff, 0.0, 4400.0),
				FVector(DoorThickness * 0.01, 108.0, 96.0),
				FQuat::Identity, !bEditorPreview, true, bEditorPreview);

			// Stepped ivory outer armor plate
			SpawnOasisMeshPart(Owner, LeafPivot, Cube, Mats.Ivory,
				FVector(XOff + 240.0, 0.0, 4700.0),
				FVector(1.2, 82.0, 72.0),
				FQuat::Identity, false, true, bEditorPreview);
			SpawnOasisMeshPart(Owner, LeafPivot, Cube, Mats.Ivory,
				FVector(XOff - 240.0, 0.0, 4700.0),
				FVector(1.2, 82.0, 72.0),
				FQuat::Identity, false, true, bEditorPreview);

			// Gold interlocking seam ribs
			SpawnOasisMeshPart(Owner, LeafPivot, Cube, Mats.Gold,
				FVector(XOff, 3200.0, 4400.0),
				FVector(5.4, 2.2, 92.0),
				FQuat::Identity, false, true, bEditorPreview);
			SpawnOasisMeshPart(Owner, LeafPivot, Cube, Mats.Gold,
				FVector(XOff, -3200.0, 4400.0),
				FVector(5.4, 2.2, 92.0),
				FQuat::Identity, false, true, bEditorPreview);

			// Inner & outer emissive lock chevron bars
			for (double FaceSign : { -1.0, 1.0 })
			{
				if (auto* Glow = SpawnOasisMeshPart(Owner, LeafPivot, Cube, GlowMat,
					FVector(XOff + FaceSign * 315.0, 0.0, 3900.0),
					FVector(0.28, 3.2, 68.0),
					FQuat::Identity, false, false, bEditorPreview))
				{
					OutGlowMeshes.Add(Glow);
				}
			}
		}

		// Central seal lock hub on the inner +X face (attached to petal 0 so it clears on open)
		if (!OutPetalPivots.IsEmpty())
		{
			SpawnOasisMeshPart(Owner, OutPetalPivots[0], Cube, Mats.Gold,
				FVector(360.0, 0.0, 0.0), FVector(1.8, 12.0, 12.0), FQuat(FVector::ForwardVector, UE_PI * 0.25),
				false, false, bEditorPreview);
			if (auto* HubGlow = SpawnOasisMeshPart(Owner, OutPetalPivots[0], Cube, GlowMat,
				FVector(460.0, 0.0, 0.0), FVector(0.5, 6.5, 6.5), FQuat(FVector::ForwardVector, UE_PI * 0.25),
				false, false, bEditorPreview))
			{
				OutGlowMeshes.Add(HubGlow);
			}
		}
	}

	void BuildPillarVisuals(
		AActor* Owner,
		USceneComponent* Parent,
		int32 PillarIndex,
		const FOasisMaterials& Mats,
		bool bEditorPreview,
		UStaticMeshComponent*& OutTetraMesh,
		UStaticMeshComponent*& OutChargeRing,
		TArray<UStaticMeshComponent*>& OutGlowMeshes,
		UMaterialInstanceDynamic* GlowMID,
		TArray<USceneComponent*>* OutAllComponents)
	{
		UStaticMesh* Cube = UERAssetCatalog::Load<UStaticMesh>(Owner, TEXT("/Engine/BasicShapes/Cube.Cube"));
		UStaticMesh* Tetra = UERAssetCatalog::Load<UStaticMesh>(Owner, TEXT("/Game/Sanctum/Art/SM_SanctumTetra/StaticMeshes/SM_SanctumTetra.SM_SanctumTetra"));
		UStaticMesh* Cylinder = UERAssetCatalog::Load<UStaticMesh>(Owner, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		if (!Owner || !Parent || !Cube) return;
		UMaterialInterface* GlowMat = GlowMID ? static_cast<UMaterialInterface*>(GlowMID) : Mats.GlowBase;

		// Batch the ~82 static non-animated Cube parts per pillar into 4 UOrbitalLocalISM batches
		// (cuts ~3,000 movable components across 36 Oasis+Reliquary pillars down to 144 ISM batches).
		enum EPillarBucket : uint8 { BucketIvory = 0, BucketBasalt, BucketGold, BucketGlow, BucketCount };
		TArray<FTransform> CubeBuckets[BucketCount];
		CubeBuckets[BucketIvory].Reserve(48);
		CubeBuckets[BucketBasalt].Reserve(24);
		CubeBuckets[BucketGold].Reserve(16);
		CubeBuckets[BucketGlow].Reserve(8);

		auto AddCube = [&](EPillarBucket Bucket, const FVector& Pos, const FVector& Scale, const FQuat& Rot)
		{
			CubeBuckets[Bucket].Emplace(Rot, Pos, Scale);
		};

		auto SpawnPart = [&](UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& Pos, const FVector& Scale, const FQuat& Rot, bool bShadow) -> UStaticMeshComponent*
		{
			UStaticMeshComponent* Comp = SpawnOasisMeshPart(Owner, Parent, Mesh, Mat, Pos, Scale, Rot, false, bShadow, bEditorPreview);
			if (Comp && OutAllComponents)
			{
				OutAllComponents->Add(Comp);
			}
			return Comp;
		};

		// Deterministic local decoration RNG (strictly isolated from gameplay/floor streams).
		FRandomStream LocalRng(0x91A0 + PillarIndex * 131);

		// Stepped Basalt plinth (buried 250 cm below nominal surface so slopes never leave a gap).
		AddCube(BucketBasalt, {0., 0., -20.}, {5.4, 5.4, 4.6}, FQuat::Identity);
		AddCube(BucketIvory,  {0., 0., 230.}, {4.1, 4.1, 1.0}, FQuat::Identity);
		AddCube(BucketGold,   {0., 0., 286.}, {4.28, 4.28, 0.14}, FQuat::Identity);

		// Core square column (17 m tall above plinth).
		AddCube(BucketIvory,  {0., 0., 990.}, {2.6, 2.6, 14.2}, FQuat::Identity);

		// Fractal recursive stepped relief buttresses & ribs on all 4 sides.
		for (int32 Side = 0; Side < 4; ++Side)
		{
			const FQuat SideRot(FVector::UpVector, double(Side) * UE_HALF_PI);
			const FVector Dir = SideRot.RotateVector(FVector::ForwardVector);
			const FVector Tan = SideRot.RotateVector(FVector::RightVector);

			// Vertical recessed emissive energy spine
			AddCube(BucketGlow, Dir * 134.0 + FVector(0., 0., 990.), FVector(0.12, 0.24, 13.6), SideRot);

			// Stepped fractal square blocks descending outward on each face
			double TierZ = 330.0;
			double TierW = 2.05;
			for (int32 Tier = 0; Tier < 5; ++Tier)
			{
				const double H = LocalRng.FRandRange(1.6f, 2.4f);
				const double D = LocalRng.FRandRange(0.24f, 0.56f);
				const double OffsetY = LocalRng.FRandRange(-0.22f, 0.22f) * 100.0;
				AddCube((Tier % 2 == 0) ? BucketBasalt : BucketIvory,
					Dir * (130.0 + D * 50.0) + Tan * OffsetY + FVector(0., 0., TierZ + H * 50.0),
					FVector(D, TierW, H), SideRot);

				// Secondary fine fractal sub-rib flanking the glowing spine
				for (double S : { -1.0, 1.0 })
				{
					const double SubH = H * LocalRng.FRandRange(0.55f, 0.90f);
					const double SubD = D * 0.55;
					AddCube(BucketIvory,
						Dir * (132.0 + SubD * 50.0) + Tan * (S * 92.0) + FVector(0., 0., TierZ + SubH * 50.0 + 40.0),
						FVector(SubD, 0.44, SubH), SideRot);
				}

				if (Tier == 1 || Tier == 3)
				{
					AddCube(BucketGold,
						Dir * 158.0 + FVector(0., 0., TierZ + H * 100.0),
						FVector(0.32, TierW * 1.06, 0.10), SideRot);
				}
				TierZ += H * 100.0 + 35.0;
				TierW *= 0.86;
			}

			// Upper cantilevered crown bracket framing the floating tetrahedron
			AddCube(BucketBasalt, Dir * 145.0 + FVector(0., 0., 1735.), FVector(0.85, 1.55, 0.80), SideRot);
			AddCube(BucketGold,   Dir * 172.0 + FVector(0., 0., 1805.), FVector(0.28, 1.10, 1.15), SideRot);
		}

		// Upper emitter collar ring
		AddCube(BucketBasalt, {0., 0., 1715.}, {3.15, 3.15, 0.55}, FQuat::Identity);
		AddCube(BucketGlow,   {0., 0., 1756.}, {2.75, 2.75, 0.14}, FQuat::Identity);

		UMaterialInterface* BucketMats[BucketCount] = { Mats.Ivory, Mats.Basalt, Mats.Gold, GlowMat };
		const EObjectFlags Flags = bEditorPreview
			? (RF_Transient | RF_DuplicateTransient | RF_TextExportTransient)
			: RF_NoFlags;
		for (int32 B = 0; B < BucketCount; ++B)
		{
			if (CubeBuckets[B].IsEmpty()) continue;
			auto* Batch = NewObject<UOrbitalLocalISM>(Owner, NAME_None, Flags);
			Batch->SetupAttachment(Parent);
			Batch->SetMobility(EComponentMobility::Movable);
			Batch->SetStaticMesh(Cube);
			if (BucketMats[B])
			{
				Batch->SetMaterial(0, BucketMats[B]);
			}
			Batch->SetCanEverAffectNavigation(false);
			Batch->SetGenerateOverlapEvents(false);
			Batch->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
			Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			const bool bShadow = (B != BucketGlow);
			Batch->SetCastShadow(bShadow);
			if (!bShadow)
			{
				Batch->SetAffectDistanceFieldLighting(false);
				Batch->SetVisibleInRayTracing(false);
			}
#if WITH_EDITORONLY_DATA
			if (bEditorPreview)
			{
				Batch->bIsEditorOnly = true;
			}
#endif
			Batch->AddInstances(CubeBuckets[B], false, false, false);
			Batch->RegisterComponent();
			if (OutAllComponents)
			{
				OutAllComponents->Add(Batch);
			}
			if (B == BucketGlow)
			{
				OutGlowMeshes.Add(Batch);
			}
		}

		// World-space defense progress ring at base (hidden unless activating)
		OutChargeRing = nullptr;
		if (Cylinder)
		{
			OutChargeRing = SpawnPart(Cylinder, GlowMat,
				{0., 0., 310.}, {7.0, 7.0, 0.12}, FQuat::Identity, false);
			if (OutChargeRing)
			{
				OutChargeRing->SetVisibility(false);
				OutGlowMeshes.Add(OutChargeRing);
			}
		}

		// Floating regular tetrahedron on top (gently spinning)
		OutTetraMesh = nullptr;
		if (Tetra)
		{
			OutTetraMesh = SpawnPart(Tetra, GlowMat,
				{0., 0., 2080.}, FVector(1.35), FQuat::Identity, false);
			if (OutTetraMesh)
			{
				if (GlowMat)
				{
					for (int32 Slot = 0; Slot < OutTetraMesh->GetNumMaterials(); ++Slot)
					{
						OutTetraMesh->SetMaterial(Slot, GlowMat);
					}
				}
				OutGlowMeshes.Add(OutTetraMesh);
			}
		}
		else
		{
			OutTetraMesh = SpawnPart(Cube, GlowMat,
				{0., 0., 2080.}, FVector(1.8), FRotator(35., 45., 0.).Quaternion(), false);
			if (OutTetraMesh) OutGlowMeshes.Add(OutTetraMesh);
		}
	}

	void BuildOrreryVisuals(
		AActor* Owner,
		USceneComponent* Parent,
		const FOasisMaterials& Mats,
		bool bEditorPreview,
		UStaticMeshComponent*& OutCoreMesh,
		TArray<UStaticMeshComponent*>& OutTetraMeshes,
		TArray<UStaticMeshComponent*>& OutGlowMeshes,
		UMaterialInstanceDynamic* GlowMID)
	{
		UStaticMesh* Tetra = UERAssetCatalog::Load<UStaticMesh>(Owner, TEXT("/Game/Sanctum/Art/SM_SanctumTetra/StaticMeshes/SM_SanctumTetra.SM_SanctumTetra"));
		UStaticMesh* Fractal = UERAssetCatalog::Load<UStaticMesh>(Owner, TEXT("/Game/Sanctum/Art/frac_03/StaticMeshes/frac_03.frac_03"));
		UStaticMesh* Sphere = UERAssetCatalog::Load<UStaticMesh>(Owner, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		UMaterialInterface* GlowMat = GlowMID ? static_cast<UMaterialInterface*>(GlowMID) : Mats.GlowBase;

		const FQuat Spin = GetOrreryCoreSpin();
		TArray<FVector> Corners;
		GetOrreryTetraCorners(Corners);

		OutTetraMeshes.Reset();
		if (Tetra)
		{
			for (const FVector& V : Corners)
			{
				if (UStaticMeshComponent* T = SpawnOasisMeshPart(Owner, Parent, Tetra, Mats.Gold,
					Spin.RotateVector(V * 3820.0), FVector(52.0), Spin, false, true, bEditorPreview))
				{
					if (Mats.Ivory && T->GetNumMaterials() > 1)
					{
						T->SetMaterial(1, Mats.Ivory);
					}
					OutTetraMeshes.Add(T);
				}
			}
		}

		OutCoreMesh = nullptr;
		if (Fractal)
		{
			const FBox Bounds = Fractal->GetBoundingBox();
			const double Inv = 100.0 / FMath::Max(1.0, Bounds.GetSize().GetMax());
			const FVector DesiredScale = FVector(12.0) * Inv;
			const FVector CenterOffset = Spin.RotateVector(Bounds.GetCenter() * DesiredScale);
			OutCoreMesh = SpawnOasisMeshPart(Owner, Parent, Fractal, Mats.Gold,
				-CenterOffset, DesiredScale, Spin, false, true, bEditorPreview);
		}
		if (Sphere)
		{
			if (auto* InnerGlow = SpawnOasisMeshPart(Owner, Parent, Sphere, GlowMat,
				FVector::ZeroVector, FVector(14.5), FQuat::Identity, false, false, bEditorPreview))
			{
				OutGlowMeshes.Add(InnerGlow);
			}
		}
	}

	void BuildOrreryRingPreview(
		AActor* Owner,
		USceneComponent* Parent,
		const FOasisMaterials& Mats,
		UMaterialInstanceDynamic* GlowMID,
		TArray<TObjectPtr<USceneComponent>>& OutComponents)
	{
		UStaticMesh* Cube = UERAssetCatalog::Load<UStaticMesh>(Owner, TEXT("/Engine/BasicShapes/Cube.Cube"));
		if (!Owner || !Parent || !Cube) return;

		enum EFinish { Basalt, Gold, Ivory, Amber, Count };
		TArray<FTransform> Parts[Count];
		auto AddBox = [&](EFinish Finish, const FVector& CenterM, const FVector& SizeM, const FQuat& Q)
		{
			Parts[Finish].Add(FTransform(Q, CenterM * 100.0, SizeM));
		};

		constexpr double Radius = OrreryRingRadiusM;
		constexpr int32 Sectors = 48;
		const double Arc = UE_TWO_PI / Sectors;
		for (int32 I = 0; I < Sectors; ++I)
		{
			if ((I >= 6 && I <= 10) || (I >= 26 && I <= 28) || I == 39) continue;
			const FQuat Q(FVector::RightVector, I * Arc);
			const FVector N = Q.RotateVector(FVector::UpVector);
			const double Span = 2.0 * Radius * FMath::Tan(Arc * 0.5);
			AddBox(Basalt, N * Radius, {Span, 8.0, 6.0}, Q);
			AddBox(Gold, N * (Radius - 3.7), {Span * 0.95, 5.0, 1.45}, Q);
			if (I % 3 == 0)
			{
				const double L = (I % 12 == 0) ? 18.0 : 7.0;
				AddBox(Ivory, N * (Radius + L * 0.5), {5.0, 10.0, L}, Q);
				AddBox(Amber, N * (Radius - 5.0), {1.4, 5.2, 1.4}, Q);
			}
		}

		UMaterialInterface* GlowMat = GlowMID ? static_cast<UMaterialInterface*>(GlowMID) : Mats.GlowBase;
		UMaterialInterface* Finishes[Count] = { Mats.Basalt, Mats.Gold, Mats.Ivory, GlowMat };
		const EObjectFlags PreviewFlags = RF_Transient | RF_DuplicateTransient | RF_TextExportTransient;
		for (int32 I = 0; I < Count; ++I)
		{
			if (Parts[I].IsEmpty() || !Finishes[I]) continue;
			auto* Batch = NewObject<UOrbitalLocalISM>(Owner, NAME_None, PreviewFlags);
			Batch->bIsEditorOnly = true;
			Batch->SetupAttachment(Parent);
			Batch->SetMobility(EComponentMobility::Movable);
			Batch->SetStaticMesh(Cube);
			Batch->SetMaterial(0, Finishes[I]);
			Batch->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
			Batch->SetGenerateOverlapEvents(false);
			Batch->SetCanEverAffectNavigation(false);
			Batch->SetHiddenInGame(true);
			Batch->SetCastShadow(I != Amber);
			if (I == Amber)
			{
				Batch->SetAffectDistanceFieldLighting(false);
				Batch->SetVisibleInRayTracing(false);
			}
			Batch->AddInstances(Parts[I], false, false, false);
			Batch->RegisterComponent();
			OutComponents.Add(Batch);
		}
	}
}

// =====================================================================
// AOrbitalOasisDoor
// =====================================================================
AOrbitalOasisDoor::AOrbitalOasisDoor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	DoorRoot = CreateDefaultSubobject<USceneComponent>(TEXT("DoorRoot"));
	DoorRoot->SetMobility(EComponentMobility::Movable);
	RootComponent = DoorRoot;
}

void AOrbitalOasisDoor::InitializeDoor(AOrbitalOrbitPivot& HostPivot, const FVector& HullScale, const FOasisMaterials& Mats)
{
	AttachToActor(&HostPivot, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	SetActorRelativeLocation(FVector(OrbitalOasisLayout::DoorLocalX, 0.0, 0.0) * HullScale);
	SetActorRelativeRotation(FQuat::Identity);
	SetActorRelativeScale3D(HullScale);

	if (Mats.GlowBase)
	{
		GlowMID = UMaterialInstanceDynamic::Create(Mats.GlowBase, this);
	}

	TArray<USceneComponent*> RawPivots;
	TArray<UStaticMeshComponent*> RawGlows;
	OrbitalOasisLayout::BuildDoorPetals(this, DoorRoot, Mats, false, RawPivots, RawGlows, GlowMID);
	for (USceneComponent* P : RawPivots) PetalPivots.Add(P);
	for (UStaticMeshComponent* G : RawGlows) GlowMeshes.Add(G);

	LeafColliders.Reset();
	TInlineComponentArray<UStaticMeshComponent*> AllMeshes(this);
	for (UStaticMeshComponent* M : AllMeshes)
	{
		if (M && M->GetCollisionEnabled() != ECollisionEnabled::NoCollision)
		{
			LeafColliders.Add(M);
		}
	}

	bOpen = false;
	OpenAlpha = 0.f;
	bCollisionDisabled = false;
	ApplyDoorPose();
	UpdateDoorEmissive();
}

void AOrbitalOasisDoor::SetDoorOpen(bool bShouldOpen, bool bImmediate)
{
	const bool bChanged = (bOpen != bShouldOpen);
	bOpen = bShouldOpen;
	if (bImmediate)
	{
		OpenAlpha = bOpen ? 1.f : 0.f;
		ApplyDoorPose();
		UpdateDoorEmissive();
		SetActorTickEnabled(false);
		return;
	}
	if (bChanged)
	{
		UpdateDoorEmissive();
		if (bOpen)
		{
			if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
			{
				Audio->PlaySFX2D(ESanctumSFX::DoorUnlock, 1.0f, 0.72f);
			}
		}
	}
	SetActorTickEnabled(true);
}

void AOrbitalOasisDoor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Target = bOpen ? 1.f : 0.f;
	OpenAlpha = FMath::FInterpConstantTo(OpenAlpha, Target, DeltaSeconds, 1.0f / 2.4f);
	ApplyDoorPose();
	if (FMath::IsNearlyEqual(OpenAlpha, Target, 1e-4f))
	{
		OpenAlpha = Target;
		ApplyDoorPose();
		SetActorTickEnabled(false);
	}
}

void AOrbitalOasisDoor::ApplyDoorPose()
{
	const float Eased = FMath::SmoothStep(0.f, 1.f, OpenAlpha);
	const double SlideOutCm = double(Eased) * 10200.0;
	const double TwistRad = FMath::DegreesToRadians(double(Eased) * 38.0);
	for (int32 I = 0; I < PetalPivots.Num(); ++I)
	{
		USceneComponent* P = PetalPivots[I];
		if (!P) continue;
		const double AngleRad = double(I) * UE_TWO_PI / double(OrbitalOasisLayout::DoorPetalCount) + TwistRad;
		const FQuat Rot(FVector::ForwardVector, AngleRad);
		const FVector OutDir = Rot.RotateVector(FVector::UpVector);
		P->SetRelativeLocationAndRotation(OutDir * SlideOutCm, Rot);
	}
	const bool bWantNoCol = (OpenAlpha >= 0.85f);
	if (bWantNoCol != bCollisionDisabled)
	{
		bCollisionDisabled = bWantNoCol;
		for (UStaticMeshComponent* Col : LeafColliders)
		{
			if (IsValid(Col))
			{
				Col->SetCollisionEnabled(bCollisionDisabled ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
			}
		}
	}
}

void AOrbitalOasisDoor::UpdateDoorEmissive()
{
	if (!GlowMID) return;
	if (bOpen)
	{
		SetGlowParams(GlowMID, GGoldA, GGoldB, 6.2f, 0.25f);
	}
	else
	{
		SetGlowParams(GlowMID, GCoolWhiteA, GCoolWhiteB, 4.0f, 0.0f);
	}
}

// =====================================================================
// AOrbitalEnergyPillar
// =====================================================================
AOrbitalEnergyPillar::AOrbitalEnergyPillar()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	PillarRoot = CreateDefaultSubobject<USceneComponent>(TEXT("PillarRoot"));
	PillarRoot->SetMobility(EComponentMobility::Movable);
	RootComponent = PillarRoot;

	HitColumn = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HitColumn"));
	HitColumn->SetupAttachment(PillarRoot);
	HitColumn->SetMobility(EComponentMobility::Movable);
	HitColumn->SetRelativeLocation(FVector(0.0, 0.0, 920.0));
	HitColumn->SetRelativeScale3D(FVector(3.4, 3.4, 18.4));
	HitColumn->SetHiddenInGame(true);
	HitColumn->SetVisibility(false);
	HitColumn->SetCastShadow(false);
	HitColumn->SetCanEverAffectNavigation(false);
	HitColumn->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	HitColumn->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitColumn->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	HitColumn->SetCollisionResponseToChannel(ER_TRACE_BATTLELOS, ECR_Block);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeFinder.Succeeded())
	{
		HitColumn->SetStaticMesh(CubeFinder.Object);
	}

	BeaconLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("BeaconLight"));
	BeaconLight->SetupAttachment(PillarRoot);
	BeaconLight->SetMobility(EComponentMobility::Movable);
	BeaconLight->SetRelativeLocation(FVector(0.0, 0.0, 2060.0));
	BeaconLight->SetCastShadows(false);
	BeaconLight->SetUseInverseSquaredFalloff(false);
	BeaconLight->SetLightFalloffExponent(2.0f);
	BeaconLight->SetIntensity(36.0f);
	BeaconLight->SetAttenuationRadius(2600.0f);
	BeaconLight->SetMaxDrawDistance(160000.0f);
}

void AOrbitalEnergyPillar::ClearVisuals()
{
	for (USceneComponent* Comp : VisualComponents)
	{
		if (IsValid(Comp))
		{
			Comp->DestroyComponent();
		}
	}
	VisualComponents.Reset();
	GlowMeshes.Reset();
	TetraMesh = nullptr;
	ChargeRing = nullptr;
	LaserBeam = nullptr;
}

void AOrbitalEnergyPillar::RebuildEditorPreview()
{
#if WITH_EDITOR
	const UWorld* World = GetWorld();
	if (!World || World->IsGameWorld() || IsTemplate() || !PillarRoot)
	{
		return;
	}
	ClearVisuals();
	const FOasisMaterials Mats = OrbitalOasisLayout::LoadMaterials(GetTransientPackage());
	if (Mats.GlowBase)
	{
		GlowMID = UMaterialInstanceDynamic::Create(Mats.GlowBase, GetTransientPackage());
		SetGlowParams(GlowMID, GCoolWhiteA, GCoolWhiteB, 5.2f, 0.f);
	}
	UStaticMeshComponent* RawTetra = nullptr;
	UStaticMeshComponent* RawRing = nullptr;
	TArray<UStaticMeshComponent*> RawGlows;
	TArray<USceneComponent*> AllParts;
	OrbitalOasisLayout::BuildPillarVisuals(this, PillarRoot, PillarIndex, Mats, true, RawTetra, RawRing, RawGlows, GlowMID, &AllParts);
	TetraMesh = RawTetra;
	ChargeRing = RawRing;
	for (UStaticMeshComponent* G : RawGlows) GlowMeshes.Add(G);
	for (USceneComponent* Part : AllParts) VisualComponents.Add(Part);
	if (BeaconLight)
	{
		BeaconLight->SetLightColor(GCoolWhiteA);
	}
#endif
}

void AOrbitalEnergyPillar::NotifyHabitatPreviewChanged() const
{
#if WITH_EDITOR
	if (AOrbitalHabitat* Hab = Cast<AOrbitalHabitat>(GetAttachParentActor()))
	{
		Hab->RefreshPillarLinksPreview();
	}
#endif
}

void AOrbitalEnergyPillar::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	RebuildEditorPreview();
}

void AOrbitalEnergyPillar::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
#if WITH_EDITOR
	if (GetWorld() && !GetWorld()->IsGameWorld())
	{
		AlignToCylinderTangent(false);
	}
#endif
	RebuildEditorPreview();
	NotifyHabitatPreviewChanged();
}

void AOrbitalEnergyPillar::BeginPlay()
{
	Super::BeginPlay();
	if (!bRuntimeInitialized)
	{
		ClearVisuals();
	}
}

#if WITH_EDITOR
void AOrbitalEnergyPillar::AlignToCylinderTangent(bool bUpdateStrip)
{
	if (!bAutoAlignToCylinder || !RootComponent)
	{
		return;
	}
	const AOrbitalHabitat* Hab = Cast<AOrbitalHabitat>(GetAttachParentActor());
	if (!Hab)
	{
		return;
	}
	const FVector RelLoc = RootComponent->GetRelativeLocation();
	const FVector Up = FVector(0.0, -RelLoc.Y, -RelLoc.Z).GetSafeNormal();
	if (Up.IsNearlyZero())
	{
		return;
	}
	const FQuat CurrRot = RootComponent->GetRelativeRotation().Quaternion();
	FVector RefFwd = CurrRot.GetAxisX();
	if (FMath::Abs(FVector::DotProduct(RefFwd, Up)) > 0.99)
	{
		RefFwd = FVector::ForwardVector;
	}
	const FQuat TargetRot = FRotationMatrix::MakeFromZX(Up, RefFwd).ToQuat();
	if (!CurrRot.Equals(TargetRot, 1e-4f))
	{
		RootComponent->SetRelativeRotation(TargetRot);
	}
	if (bUpdateStrip)
	{
		int32 NewStrip = StripIndex;
		double XM = 0.0, YM = 0.0;
		OrbitalOasisLayout::ProjectLocalPosToStripMeters(RelLoc, NewStrip, XM, YM);
		StripIndex = NewStrip;
	}
}

void AOrbitalEnergyPillar::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	AlignToCylinderTangent(false);
	RebuildEditorPreview();
	NotifyHabitatPreviewChanged();
}

void AOrbitalEnergyPillar::PostEditMove(bool bFinished)
{
	Super::PostEditMove(bFinished);
	AlignToCylinderTangent(bFinished);
	if (bFinished)
	{
		NotifyHabitatPreviewChanged();
	}
}

void AOrbitalEnergyPillar::EnsureEditorPreview()
{
	if (!TetraMesh)
	{
		RebuildEditorPreview();
	}
}

void AOrbitalEnergyPillar::SnapToOasisSurface()
{
	if (!RootComponent) return;
	const FVector PosCm = RootComponent->GetRelativeLocation();
	int32 NewStrip = StripIndex;
	double XM = 0.0, YM = 0.0;
	OrbitalOasisLayout::ProjectLocalPosToStripMeters(PosCm, NewStrip, XM, YM);
	Modify();
	StripIndex = NewStrip;
	SetActorRelativeTransform(OrbitalOasisLayout::ComputePillarFrame(StripIndex, XM, YM, FVector::OneVector));
	NotifyHabitatPreviewChanged();
}
#endif

FTransform AOrbitalEnergyPillar::GetDefaultPillarLocalTransform(int32 InPillarIndex, int32& OutStripIndex, int32& OutSlotIndex)
{
	const TArray<FOasisPillarSite>& Sites = OrbitalOasisLayout::GetPillarSites();
	const int32 ClampedIdx = FMath::Clamp(InPillarIndex, 0, Sites.Num() - 1);
	const FOasisPillarSite& S = Sites[ClampedIdx];
	OutStripIndex = S.Strip;
	OutSlotIndex = ClampedIdx % OrbitalOasisLayout::PillarsPerStrip;
	return OrbitalOasisLayout::ComputePillarFrame(S.Strip, S.XMeters, S.YMeters, FVector::OneVector);
}

void AOrbitalEnergyPillar::InitializePillar(
	AOrbitalOrbitPivot& HostPivot,
	int32 InPillarIndex,
	int32 InStripIndex,
	int32 InSlotIndex,
	const FTransform& LocalPose,
	const FOasisMaterials& Mats)
{
	ClearVisuals();
	Pivot = &HostPivot;
	PillarIndex = InPillarIndex;
	StripIndex = InStripIndex;
	SlotIndex = InSlotIndex;
	BobPhase = float(InPillarIndex) * 0.73f;
	LaserRng.Initialize(0x551200 + InPillarIndex * 97);
	bRuntimeInitialized = true;

	AttachToActor(&HostPivot, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	SetActorRelativeTransform(LocalPose);

	if (Mats.GlowBase)
	{
		GlowMID = UMaterialInstanceDynamic::Create(Mats.GlowBase, this);
		BeamMID = UMaterialInstanceDynamic::Create(Mats.GlowBase, this);
	}

	UStaticMeshComponent* RawTetra = nullptr;
	UStaticMeshComponent* RawRing = nullptr;
	TArray<UStaticMeshComponent*> RawGlows;
	TArray<USceneComponent*> AllParts;
	OrbitalOasisLayout::BuildPillarVisuals(this, PillarRoot, PillarIndex, Mats, false, RawTetra, RawRing, RawGlows, GlowMID, &AllParts);
	TetraMesh = RawTetra;
	ChargeRing = RawRing;
	for (UStaticMeshComponent* G : RawGlows) GlowMeshes.Add(G);
	for (USceneComponent* Part : AllParts) VisualComponents.Add(Part);

	if (UStaticMesh* Cube = UERAssetCatalog::Load<UStaticMesh>(this, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		LaserBeam = OrbitalOasisLayout::SpawnOasisMeshPart(
			this, PillarRoot, Cube, BeamMID ? static_cast<UMaterialInterface*>(BeamMID) : Mats.GlowBase,
			FVector::ZeroVector, FVector(1.f), FQuat::Identity, false, false, false);
		if (LaserBeam)
		{
			LaserBeam->SetVisibility(false);
			VisualComponents.Add(LaserBeam);
		}
	}

	State = EOasisPillarState::Inactive;
	Integrity = OrbitalOasisLayout::PillarMaxIntegrity;
	HoldElapsed = 0.f;
	UpdateVisuals(0.f, true);
}

void AOrbitalEnergyPillar::InitializePlacedPillar(
	AOrbitalOrbitPivot& HostPivot,
	int32 InPillarIndex,
	const FOasisMaterials& Mats)
{
	ClearVisuals();
	Pivot = &HostPivot;
	PillarIndex = InPillarIndex;
	BobPhase = float(InPillarIndex) * 0.73f;
	LaserRng.Initialize(0x551200 + InPillarIndex * 97);
	bRuntimeInitialized = true;

	// Preserve the level-authored position and orientation relative to the habitat.
	AttachToActor(&HostPivot, FAttachmentTransformRules::KeepWorldTransform);

	if (Mats.GlowBase)
	{
		GlowMID = UMaterialInstanceDynamic::Create(Mats.GlowBase, this);
		BeamMID = UMaterialInstanceDynamic::Create(Mats.GlowBase, this);
	}

	UStaticMeshComponent* RawTetra = nullptr;
	UStaticMeshComponent* RawRing = nullptr;
	TArray<UStaticMeshComponent*> RawGlows;
	TArray<USceneComponent*> AllParts;
	OrbitalOasisLayout::BuildPillarVisuals(this, PillarRoot, PillarIndex, Mats, false, RawTetra, RawRing, RawGlows, GlowMID, &AllParts);
	TetraMesh = RawTetra;
	ChargeRing = RawRing;
	for (UStaticMeshComponent* G : RawGlows) GlowMeshes.Add(G);
	for (USceneComponent* Part : AllParts) VisualComponents.Add(Part);

	if (UStaticMesh* Cube = UERAssetCatalog::Load<UStaticMesh>(this, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		LaserBeam = OrbitalOasisLayout::SpawnOasisMeshPart(
			this, PillarRoot, Cube, BeamMID ? static_cast<UMaterialInterface*>(BeamMID) : Mats.GlowBase,
			FVector::ZeroVector, FVector(1.f), FQuat::Identity, false, false, false);
		if (LaserBeam)
		{
			LaserBeam->SetVisibility(false);
			VisualComponents.Add(LaserBeam);
		}
	}

	State = EOasisPillarState::Inactive;
	Integrity = OrbitalOasisLayout::PillarMaxIntegrity;
	HoldElapsed = 0.f;
	UpdateVisuals(0.f, true);
}

FVector AOrbitalEnergyPillar::GetApexWorldLocation() const
{
	return GetActorTransform().TransformPosition(FVector(0.0, 0.0, 2080.0));
}

bool AOrbitalEnergyPillar::CanInteract(const AOrbitalCharacter& Hero) const
{
	if (Hero.IsPiloting()) return false;
	if (State != EOasisPillarState::Inactive && State != EOasisPillarState::BossDeactivated) return false;
	const FVector Local = GetActorTransform().InverseTransformPosition(Hero.GetActorLocation());
	const double DistXY = FVector2D(Local.X, Local.Y).Size();
	return DistXY <= OrbitalOasisLayout::PillarInteractRadius && Local.Z >= -200.0 && Local.Z <= 2100.0;
}

bool AOrbitalEnergyPillar::BeginActivation()
{
	if (State == EOasisPillarState::BossDeactivated)
	{
		// Boss phase reactivation requires ZERO waiting.
		HideLaserBeam();
		bLaserTelegraph = false;
		bLaserFiring = false;
		State = EOasisPillarState::Active;
		HoldElapsed = OrbitalOasisLayout::PillarHoldDuration;
		Integrity = OrbitalOasisLayout::PillarMaxIntegrity;
		UpdateVisuals(0.f, true);
		if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
		{
			Audio->PlaySFXAtLocation(ESanctumSFX::DoorUnlock, GetApexWorldLocation(), 0.9f, 1.18f);
		}
		OnActivated.ExecuteIfBound(this);
		return true;
	}
	if (State != EOasisPillarState::Inactive) return false;

	State = EOasisPillarState::Activating;
	HoldElapsed = 0.f;
	Integrity = OrbitalOasisLayout::PillarMaxIntegrity;
	UpdateVisuals(0.f, true);
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFXAtLocation(ESanctumSFX::CubeCharge, GetApexWorldLocation(), 0.85f, 0.92f);
	}
	return true;
}

void AOrbitalEnergyPillar::ForceCompleteActivation()
{
	if (State == EOasisPillarState::Active) return;
	HideLaserBeam();
	bLaserTelegraph = false;
	bLaserFiring = false;
	State = EOasisPillarState::Active;
	HoldElapsed = OrbitalOasisLayout::PillarHoldDuration;
	Integrity = OrbitalOasisLayout::PillarMaxIntegrity;
	UpdateVisuals(0.f, true);
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFXAtLocation(ESanctumSFX::Victory, GetApexWorldLocation(), 0.72f, 1.15f);
	}
	OnActivated.ExecuteIfBound(this);
}

void AOrbitalEnergyPillar::ForceActiveImmediate()
{
	HideLaserBeam();
	bLaserTelegraph = false;
	bLaserFiring = false;
	bLaserAppliedHit = false;
	State = EOasisPillarState::Active;
	HoldElapsed = OrbitalOasisLayout::PillarHoldDuration;
	Integrity = OrbitalOasisLayout::PillarMaxIntegrity;
	UpdateVisuals(0.f, true);
}

void AOrbitalEnergyPillar::DeactivateForBoss(float InitialLaserDelay)
{
	State = EOasisPillarState::BossDeactivated;
	HoldElapsed = 0.f;
	Integrity = OrbitalOasisLayout::PillarMaxIntegrity;
	bLaserTelegraph = false;
	bLaserFiring = false;
	bLaserAppliedHit = false;
	LaserCooldown = FMath::Max(1.5f, InitialLaserDelay);
	HideLaserBeam();
	UpdateVisuals(0.f, true);
}

void AOrbitalEnergyPillar::ClearBossStateToActive()
{
	HideLaserBeam();
	bLaserTelegraph = false;
	bLaserFiring = false;
	if (State == EOasisPillarState::BossDeactivated)
	{
		State = EOasisPillarState::Active;
		HoldElapsed = OrbitalOasisLayout::PillarHoldDuration;
		UpdateVisuals(0.f, true);
	}
}

void AOrbitalEnergyPillar::ApplyEnemyProjectileDamage(float Damage)
{
	if (State != EOasisPillarState::Activating || Damage <= 0.f) return;
	Integrity = FMath::Max(0.f, Integrity - Damage);
	HitFlashTimer = 0.14f;
	if (Integrity <= 0.f)
	{
		State = EOasisPillarState::Inactive;
		HoldElapsed = 0.f;
		Integrity = OrbitalOasisLayout::PillarMaxIntegrity;
		UpdateVisuals(0.f, true);
		if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
		{
			Audio->PlaySFXAtLocation(ESanctumSFX::CubeShatter, GetApexWorldLocation(), 0.8f, 0.75f);
		}
		OnDefenseFailed.ExecuteIfBound(this);
	}
}

float AOrbitalEnergyPillar::TakeDamage(
	float DamageAmount,
	const FDamageEvent& DamageEvent,
	AController* EventInstigator,
	AActor* DamageCauser)
{
	// Player weapons must not destroy the energy pillar.
	return 0.f;
}

void AOrbitalEnergyPillar::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bRuntimeInitialized) return;
	if (HitFlashTimer > 0.f)
	{
		HitFlashTimer = FMath::Max(0.f, HitFlashTimer - DeltaSeconds);
	}

	if (State == EOasisPillarState::Activating)
	{
		HoldElapsed += DeltaSeconds;
		if (HoldElapsed >= OrbitalOasisLayout::PillarHoldDuration)
		{
			ForceCompleteActivation();
		}
	}
	else if (State == EOasisPillarState::BossDeactivated)
	{
		TickBossLaser(DeltaSeconds);
	}

	UpdateVisuals(DeltaSeconds, false);
}

void AOrbitalEnergyPillar::TickBossLaser(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	AOrbitalOrbitPivot* Host = Pivot.Get();
	if (!World || !Host)
	{
		HideLaserBeam();
		return;
	}
	const AERLayerGameModeBase* GM = World->GetAuthGameMode<AERLayerGameModeBase>();
	if (GM && !GM->IsCombatActive())
	{
		HideLaserBeam();
		return;
	}
	APlayerController* PC = World->GetFirstPlayerController();
	APawn* Player = PC ? PC->GetPawn() : nullptr;
	if (!Player)
	{
		HideLaserBeam();
		return;
	}

	const FVector StartWorld = GetApexWorldLocation();
	const FTransform PivotT = Host->GetActorTransform();

	if (bLaserFiring)
	{
		LaserPhaseTimer -= DeltaSeconds;
		const FVector EndWorld = PivotT.TransformPosition(LaserAimLocal);
		FVector HitEnd = EndWorld;
		const bool bHit = TraceAndDamagePlayerAlongBeam(World, this, StartWorld, EndWorld, 26.f, bLaserAppliedHit ? 0.f : 10.f, HitEnd);
		if (bHit && !bLaserAppliedHit)
		{
			bLaserAppliedHit = true;
		}
		SetLaserBeamVisual(StartWorld, HitEnd, 28.f, 13.f, FLinearColor(0.86f, 0.94f, 1.0f));
		if (LaserPhaseTimer <= 0.f)
		{
			bLaserFiring = false;
			bLaserAppliedHit = false;
			LaserCooldown = LaserRng.FRandRange(5.5f, 8.5f);
			HideLaserBeam();
		}
		return;
	}

	if (bLaserTelegraph)
	{
		LaserPhaseTimer -= DeltaSeconds;
		// Track player during early telegraph, lock aim for the final 0.30 s so player can dodge.
		if (LaserPhaseTimer > 0.30f)
		{
			LaserAimLocal = PivotT.InverseTransformPosition(Player->GetActorLocation() + Player->GetActorUpVector() * 40.f);
		}
		const FVector EndWorld = PivotT.TransformPosition(LaserAimLocal);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PillarLaserTele), false, this);
		Params.AddIgnoredActor(Player);
		FHitResult Hit;
		const FVector HitEnd = World->LineTraceSingleByChannel(Hit, StartWorld, EndWorld, ECC_Visibility, Params)
			? FVector(Hit.ImpactPoint) : EndWorld;
		const float Pulse = 0.65f + 0.35f * FMath::Sin(World->GetTimeSeconds() * 28.f);
		SetLaserBeamVisual(StartWorld, HitEnd, 5.5f + 4.f * Pulse, 4.5f, FLinearColor(0.82f, 0.93f, 1.0f));
		if (LaserPhaseTimer <= 0.f)
		{
			bLaserTelegraph = false;
			bLaserFiring = true;
			bLaserAppliedHit = false;
			LaserPhaseTimer = 0.42f;
			++FiredLaserCount;
			if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
			{
				Audio->PlaySFXAtLocation(ESanctumSFX::CubeFire, StartWorld, 0.62f, 1.28f);
			}
		}
		return;
	}

	LaserCooldown -= DeltaSeconds;
	if (LaserCooldown <= 0.f)
	{
		const float Dist = FVector::Dist(StartWorld, Player->GetActorLocation());
		if (Dist <= 95000.f)
		{
			FCollisionQueryParams Params(SCENE_QUERY_STAT(PillarLaserLOS), false, this);
			Params.AddIgnoredActor(Player);
			const FVector AimPt = Player->GetActorLocation() + Player->GetActorUpVector() * 40.f;
			if (!World->LineTraceTestByChannel(StartWorld, AimPt, ECC_Visibility, Params))
			{
				LaserAimLocal = PivotT.InverseTransformPosition(AimPt);
				bLaserTelegraph = true;
				LaserPhaseTimer = 1.15f;
				return;
			}
		}
		LaserCooldown = LaserRng.FRandRange(2.0f, 3.5f);
	}
}

void AOrbitalEnergyPillar::SetLaserBeamVisual(const FVector& WorldStart, const FVector& WorldEnd, float WidthCm, float Emissive, const FLinearColor& Color)
{
	if (BeamMID)
	{
		SetGlowParams(BeamMID, Color, Color * 0.85f, Emissive, 1.5f);
	}
	ApplyLaserBeamMeshTransform(LaserBeam, WorldStart, WorldEnd, WidthCm);
}

void AOrbitalEnergyPillar::HideLaserBeam()
{
	if (LaserBeam)
	{
		LaserBeam->SetVisibility(false);
	}
}

void AOrbitalEnergyPillar::UpdateVisuals(float DeltaSeconds, bool bForce)
{
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Viewer = PC ? PC->GetPawn() : nullptr;
	const bool bNear = !Viewer || FVector::DistSquared(Viewer->GetActorLocation(), GetActorLocation()) <= FMath::Square(260000.0);

	if (bNear && TetraMesh)
	{
		float SpinRate = 22.f;
		if (State == EOasisPillarState::Activating)
		{
			SpinRate = FMath::Lerp(48.f, 165.f, GetHoldProgress());
		}
		else if (State == EOasisPillarState::Active)
		{
			SpinRate = 30.f;
		}
		else if (State == EOasisPillarState::BossDeactivated)
		{
			SpinRate = bLaserTelegraph ? 120.f : 42.f;
		}
		SpinAngle = FMath::Fmod(SpinAngle + SpinRate * DeltaSeconds, 360.f);
		BobPhase += DeltaSeconds * (State == EOasisPillarState::Activating ? 3.2f : 1.35f);
		const float BobCm = FMath::Sin(BobPhase) * 24.f;
		TetraMesh->SetRelativeLocationAndRotation(FVector(0.0, 0.0, 2080.0 + BobCm), FRotator(0.f, SpinAngle, 0.f));
	}

	if (ChargeRing)
	{
		const bool bShowRing = (State == EOasisPillarState::Activating);
		ChargeRing->SetVisibility(bShowRing);
		if (bShowRing)
		{
			const float RingScale = FMath::Lerp(4.2f, 8.2f, GetHoldProgress());
			ChargeRing->SetRelativeScale3D(FVector(RingScale, RingScale, 0.14f));
		}
	}

	const bool bDynamicColor = (State == EOasisPillarState::Activating) || (HitFlashTimer > 0.f) || bLaserTelegraph;
	if (!bForce && State == CachedVisualState && !bDynamicColor)
	{
		return;
	}
	CachedVisualState = State;

	FLinearColor ColA = GCoolWhiteA;
	FLinearColor ColB = GCoolWhiteB;
	float Strength = 5.4f;
	float LightCd = 36.f;

	if (State == EOasisPillarState::Active)
	{
		ColA = GGoldA;
		ColB = GGoldB;
		Strength = 6.2f;
		LightCd = 44.f;
	}
	else if (State == EOasisPillarState::Activating)
	{
		const float P = GetHoldProgress();
		const float Pulse = 0.5f + 0.5f * FMath::Sin((World ? World->GetTimeSeconds() : 0.f) * 7.5f);
		ColA = FMath::Lerp(GCoolWhiteA, GGoldA, P);
		ColB = FMath::Lerp(GCoolWhiteB, GGoldB, P);
		Strength = 5.8f + 3.2f * Pulse;
		LightCd = 48.f + 22.f * Pulse;
	}
	else if (State == EOasisPillarState::BossDeactivated)
	{
		ColA = GCoolWhiteA;
		ColB = FLinearColor(0.75f, 0.90f, 1.0f);
		Strength = bLaserTelegraph ? 8.8f : 5.6f;
		LightCd = bLaserTelegraph ? 64.f : 38.f;
	}

	if (HitFlashTimer > 0.f)
	{
		ColA = GAlertCore;
		ColB = FLinearColor(1.f, 0.18f, 0.12f);
		Strength = 9.5f;
	}

	SetGlowParams(GlowMID, ColA, ColB, Strength, State == EOasisPillarState::Active ? 0.18f : 0.35f);
	if (BeaconLight)
	{
		BeaconLight->SetLightColor(ColA);
		BeaconLight->SetIntensity(LightCd);
	}
}

// =====================================================================
// AOrbitalOasisBoss
// =====================================================================
AOrbitalOasisBoss::AOrbitalOasisBoss()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	AssemblyRoot = CreateDefaultSubobject<USceneComponent>(TEXT("AssemblyRoot"));
	AssemblyRoot->SetMobility(EComponentMobility::Movable);
	RootComponent = AssemblyRoot;

	SpinRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SpinRoot"));
	SpinRoot->SetupAttachment(AssemblyRoot);
	SpinRoot->SetMobility(EComponentMobility::Movable);

	CoreHitSphere = CreateDefaultSubobject<USphereComponent>(TEXT("CoreHitSphere"));
	CoreHitSphere->SetupAttachment(SpinRoot);
	CoreHitSphere->SetMobility(EComponentMobility::Movable);
	CoreHitSphere->InitSphereRadius(2200.f);
	CoreHitSphere->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	CoreHitSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	CoreHitSphere->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	CoreHitSphere->SetCanEverAffectNavigation(false);
	CoreHitSphere->SetGenerateOverlapEvents(false);

	CoreLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("CoreLight"));
	CoreLight->SetupAttachment(AssemblyRoot);
	CoreLight->SetMobility(EComponentMobility::Movable);
	CoreLight->SetCastShadows(false);
	CoreLight->SetUseInverseSquaredFalloff(false);
	CoreLight->SetIntensity(0.f);
	CoreLight->SetAttenuationRadius(24000.f);
	CoreLight->SetMaxDrawDistance(260000.f);
}

void AOrbitalOasisBoss::InitializeBoss(AOrbitalOrbitPivot& HostPivot, const FVector& HullScale, const FOasisMaterials& Mats)
{
	Pivot = &HostPivot;
	AttachToActor(&HostPivot, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	OrbitalOasisLayout::ComputeOrreryPose(HullScale, BaseEyeTransform, LiftDirLocal);
	SetActorRelativeTransform(BaseEyeTransform);
	LaserRng.Initialize(0xB0550A51);

	if (Mats.GlowBase)
	{
		GlowMID = UMaterialInstanceDynamic::Create(Mats.GlowBase, this);
		BeamMID = UMaterialInstanceDynamic::Create(Mats.GlowBase, this);
	}

	UStaticMeshComponent* RawCore = nullptr;
	TArray<UStaticMeshComponent*> RawTetras;
	TArray<UStaticMeshComponent*> RawGlows;
	OrbitalOasisLayout::BuildOrreryVisuals(this, SpinRoot, Mats, false, RawCore, RawTetras, RawGlows, GlowMID);
	CoreMesh = RawCore;
	TetraMeshes.Reset();
	TetraHitSpheres.Reset();
	for (UStaticMeshComponent* T : RawTetras)
	{
		TetraMeshes.Add(T);
		auto* HitS = NewObject<USphereComponent>(this);
		HitS->SetupAttachment(T);
		HitS->SetMobility(EComponentMobility::Movable);
		HitS->InitSphereRadius(30.f); // Parent SM_SanctumTetra scale is 52 -> ~1560 cm effective radius.
		HitS->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
		HitS->SetCollisionResponseToAllChannels(ECR_Ignore);
		HitS->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		HitS->SetCanEverAffectNavigation(false);
		HitS->SetGenerateOverlapEvents(false);
		HitS->RegisterComponent();
		TetraHitSpheres.Add(HitS);
	}
	for (UStaticMeshComponent* G : RawGlows) GlowMeshes.Add(G);

	if (UStaticMesh* Cube = UERAssetCatalog::Load<UStaticMesh>(this, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		LaserBeam = OrbitalOasisLayout::SpawnOasisMeshPart(
			this, AssemblyRoot, Cube, BeamMID ? static_cast<UMaterialInterface*>(BeamMID) : Mats.GlowBase,
			FVector::ZeroVector, FVector(1.f), FQuat::Identity, false, false, false);
		if (LaserBeam)
		{
			LaserBeam->SetVisibility(false);
		}
	}

	State = EOasisBossState::Dormant;
	HP = MaxHP = OrbitalOasisLayout::BossDefaultMaxHP;
	ShieldedPillarCount = 0;
	CurrentLiftCm = 0.f;
	CurrentSpinSpeed = 4.f;
	FiredLaserCount = 0;
	UpdateEmissives(0.f);
}

void AOrbitalOasisBoss::ActivateBoss()
{
	if (State != EOasisBossState::Dormant) return;
	State = EOasisBossState::Awakening;
	StateTimer = 2.2f;
	LaserCooldown = 3.2f;
	HP = MaxHP;
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFXAtLocation(ESanctumSFX::CubeCharge, GetCoreWorldLocation(), 1.0f, 0.58f);
		Audio->PlaySFX2D(ESanctumSFX::DoorUnlock, 0.9f, 0.65f);
	}
	UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis Orrery Boss awakening (HP=%.0f)"), HP);
}

void AOrbitalOasisBoss::ForceResetToDormant()
{
	State = EOasisBossState::Dormant;
	HP = MaxHP;
	ShieldedPillarCount = 0;
	StateTimer = 0.f;
	bLaserTelegraph = false;
	bLaserFiring = false;
	bLaserAppliedHit = false;
	HideLaserBeam();
	if (CoreHitSphere) CoreHitSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	for (USphereComponent* S : TetraHitSpheres)
	{
		if (IsValid(S)) S->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
	UpdateEmissives(0.f);
}

void AOrbitalOasisBoss::ForceDefeat()
{
	if (State == EOasisBossState::Defeated) return;
	HP = 0.f;
	ShieldedPillarCount = 0;
	State = EOasisBossState::Defeated;
	bLaserTelegraph = false;
	bLaserFiring = false;
	bLaserAppliedHit = false;
	HideLaserBeam();
	if (CoreHitSphere) CoreHitSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	for (USphereComponent* S : TetraHitSpheres)
	{
		if (IsValid(S)) S->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFXAtLocation(ESanctumSFX::Victory, GetCoreWorldLocation(), 1.0f, 0.88f);
	}
	UpdateEmissives(0.f);
	UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis Orrery Boss defeated (forced)!"));
	OnDefeated.ExecuteIfBound();
}

void AOrbitalOasisBoss::SetShieldPillarCount(int32 RemainingCount)
{
	const int32 Prev = ShieldedPillarCount;
	ShieldedPillarCount = FMath::Max(0, RemainingCount);
	if (Prev > 0 && ShieldedPillarCount == 0 && State == EOasisBossState::Active)
	{
		ShieldFlashTimer = 0.45f;
		if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
		{
			Audio->PlaySFX2D(ESanctumSFX::DoorUnlock, 1.0f, 1.25f);
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis Boss shield broken — all pillars reactivated"));
	}
}

FVector AOrbitalOasisBoss::GetCoreWorldLocation() const
{
	return AssemblyRoot ? AssemblyRoot->GetComponentLocation() : GetActorLocation();
}

FVector AOrbitalOasisBoss::GetCurrentLocalLocation() const
{
	return BaseEyeTransform.GetLocation() + LiftDirLocal * CurrentLiftCm;
}

float AOrbitalOasisBoss::TakeDamage(
	float DamageAmount,
	const FDamageEvent& DamageEvent,
	AController* EventInstigator,
	AActor* DamageCauser)
{
	if (DamageAmount <= 0.f || (State != EOasisBossState::Awakening && State != EOasisBossState::Active))
	{
		return 0.f;
	}
	FVector HitLoc = GetCoreWorldLocation();
	bool bCrit = false;
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const auto& Pt = static_cast<const FPointDamageEvent&>(DamageEvent);
		HitLoc = Pt.HitInfo.ImpactPoint;
		bCrit = (Pt.HitInfo.GetComponent() == CoreHitSphere);
	}
	ApplyDamageInternal(DamageAmount, bCrit, HitLoc);
	return DamageAmount;
}

bool AOrbitalOasisBoss::TryHitInRestFrame(
	const FTransform& PrevPivotT,
	const FTransform& CurrPivotT,
	const FVector& Start,
	const FVector& End,
	float Radius,
	float Damage,
	AActor* ShooterActor,
	AActor* ProjectileActor,
	float MaxFraction)
{
	if (State != EOasisBossState::Awakening && State != EOasisBossState::Active) return false;
	UWorld* World = GetWorld();
	if (!World) return false;

	const FVector RelStart = CurrPivotT.Equals(PrevPivotT, 1e-4f)
		? Start
		: CurrPivotT.TransformPosition(PrevPivotT.InverseTransformPosition(Start));
	float BestFrac = MaxFraction + 1e-4f;
	bool bHitCore = false;
	FVector HitPoint = End;

	auto TestSphere = [&](const FVector& Center, float Rad, bool bIsCore)
	{
		float Frac = 0.f;
		const double DSq = SegmentPointDistSq(RelStart, End, Center, MaxFraction, Frac);
		if (DSq <= FMath::Square(Rad + Radius) && Frac < BestFrac)
		{
			FCollisionQueryParams Params(SCENE_QUERY_STAT(OasisBossRestTrace), false, this);
			if (ShooterActor) Params.AddIgnoredActor(ShooterActor);
			if (ProjectileActor) Params.AddIgnoredActor(ProjectileActor);
			FHitResult Hit;
			const FVector TraceEnd = FMath::Lerp(RelStart, End, Frac);
			if (World->LineTraceSingleByChannel(Hit, RelStart, TraceEnd, ER_TRACE_BATTLELOS, Params) && Hit.GetActor() != this)
			{
				return;
			}
			BestFrac = Frac;
			bHitCore = bIsCore;
			HitPoint = FMath::Lerp(RelStart, End, Frac);
		}
	};

	TestSphere(GetCoreWorldLocation(), 2200.f, true);
	for (UStaticMeshComponent* T : TetraMeshes)
	{
		if (IsValid(T))
		{
			TestSphere(T->GetComponentLocation(), 1650.f, false);
		}
	}

	if (BestFrac <= MaxFraction)
	{
		if (auto* VFX = World->GetSubsystem<UERCombatVFX>())
			VFX->Impact(HitPoint, RelStart - End, End - RelStart, GetAttachParentActor());
		ApplyDamageInternal(Damage, bHitCore, HitPoint);
		return true;
	}
	return false;
}

void AOrbitalOasisBoss::ApplyDamageInternal(float Amount, bool bCrit, const FVector& HitWorldLoc)
{
	if (Amount <= 0.f || State == EOasisBossState::Defeated || State == EOasisBossState::Dormant) return;
	const float Mult = bCrit ? 1.35f : 1.0f;
	const float NextHP = HP - Amount * Mult;
	const float FloorHP = (ShieldedPillarCount > 0) ? (MaxHP * 0.5f) : 0.f;

	if (ShieldedPillarCount > 0 && NextHP <= FloorHP && HP <= FloorHP + KINDA_SMALL_NUMBER)
	{
		ShieldFlashTimer = 0.16f;
		if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
		{
			Audio->PlaySFX2D(ESanctumSFX::DroneImpact, 0.55f, 1.55f);
		}
		return;
	}

	HP = FMath::Max(FloorHP, NextHP);
	HitFlashTimer = 0.12f;
	if (AOrbitalGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AOrbitalGameMode>() : nullptr)
	{
		GM->NotifyHitFeedback();
	}
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::HitMarker, bCrit ? 0.85f : 0.65f, bCrit ? 1.25f : 1.0f);
	}

	if (HP <= 0.f)
	{
		HP = 0.f;
		State = EOasisBossState::Defeated;
		bLaserTelegraph = false;
		bLaserFiring = false;
		bLaserAppliedHit = false;
		HideLaserBeam();
		if (CoreHitSphere) CoreHitSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		for (USphereComponent* S : TetraHitSpheres)
		{
			if (IsValid(S)) S->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
		{
			Audio->PlaySFXAtLocation(ESanctumSFX::Victory, GetCoreWorldLocation(), 1.0f, 0.88f);
		}
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis Orrery Boss defeated!"));
		OnDefeated.ExecuteIfBound();
	}
}

void AOrbitalOasisBoss::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	HitFlashTimer = FMath::Max(0.f, HitFlashTimer - DeltaSeconds);
	ShieldFlashTimer = FMath::Max(0.f, ShieldFlashTimer - DeltaSeconds);

	float TargetLift = 0.f;
	float TargetSpin = 4.f;
	switch (State)
	{
	case EOasisBossState::Dormant:
		TargetLift = 0.f;
		TargetSpin = 4.f;
		break;
	case EOasisBossState::Awakening:
		StateTimer -= DeltaSeconds;
		TargetLift = float(OrbitalOasisLayout::BossLiftCm);
		TargetSpin = 62.f;
		if (StateTimer <= 0.f)
		{
			State = EOasisBossState::Active;
		}
		break;
	case EOasisBossState::Active:
		TargetLift = float(OrbitalOasisLayout::BossLiftCm);
		TargetSpin = (HP <= MaxHP * 0.55f) ? 92.f : 62.f;
		UpdateLaser(DeltaSeconds);
		break;
	case EOasisBossState::Defeated:
		TargetLift = 0.f;
		TargetSpin = 5.f;
		break;
	}

	const bool bIdleState = (State == EOasisBossState::Dormant || State == EOasisBossState::Defeated);
	if (bIdleState && FMath::IsNearlyEqual(CurrentLiftCm, TargetLift, 0.1f) && HitFlashTimer <= 0.f && ShieldFlashTimer <= 0.f)
	{
		const UWorld* World = GetWorld();
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		const APawn* Viewer = PC ? PC->GetPawn() : nullptr;
		if (Viewer && FVector::DistSquared(Viewer->GetActorLocation(), GetActorLocation()) > FMath::Square(350000.0))
		{
			return;
		}
	}

	const float NextLift = FMath::FInterpConstantTo(CurrentLiftCm, TargetLift, DeltaSeconds, float(OrbitalOasisLayout::BossLiftCm) / 2.2f);
	if (!FMath::IsNearlyEqual(NextLift, CurrentLiftCm, 1e-3f))
	{
		CurrentLiftCm = NextLift;
		// Strict vertical lift inward along cylinder normal — ZERO lateral displacement!
		SetActorRelativeLocation(GetCurrentLocalLocation());
	}
	CurrentSpinSpeed = FMath::FInterpTo(CurrentSpinSpeed, TargetSpin, DeltaSeconds, 2.2f);
	SpinAngleDeg = FMath::Fmod(SpinAngleDeg + CurrentSpinSpeed * DeltaSeconds, 360.f);
	if (SpinRoot)
	{
		SpinRoot->SetRelativeRotation(FRotator(SpinAngleDeg * 0.42f, SpinAngleDeg, SpinAngleDeg * 0.19f));
	}

	UpdateEmissives(DeltaSeconds);
}

void AOrbitalOasisBoss::UpdateLaser(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	AOrbitalOrbitPivot* Host = Pivot.Get();
	if (!World || !Host)
	{
		HideLaserBeam();
		return;
	}
	const AERLayerGameModeBase* GM = World->GetAuthGameMode<AERLayerGameModeBase>();
	if (GM && !GM->IsCombatActive())
	{
		HideLaserBeam();
		return;
	}
	APlayerController* PC = World->GetFirstPlayerController();
	APawn* Player = PC ? PC->GetPawn() : nullptr;
	if (!Player)
	{
		HideLaserBeam();
		return;
	}

	const FVector StartWorld = GetCoreWorldLocation();
	const FTransform PivotT = Host->GetActorTransform();

	if (bLaserFiring)
	{
		LaserPhaseTimer -= DeltaSeconds;
		const FVector EndWorld = PivotT.TransformPosition(LaserAimLocal);
		FVector HitEnd = EndWorld;
		const bool bHit = TraceAndDamagePlayerAlongBeam(World, this, StartWorld, EndWorld, 56.f, bLaserAppliedHit ? 0.f : 18.f, HitEnd);
		if (bHit && !bLaserAppliedHit)
		{
			bLaserAppliedHit = true;
		}
		SetLaserBeamVisual(StartWorld, HitEnd, 64.f, 16.f, FLinearColor(1.0f, 0.56f, 0.16f));
		if (LaserPhaseTimer <= 0.f)
		{
			bLaserFiring = false;
			bLaserAppliedHit = false;
			LaserCooldown = LaserRng.FRandRange(3.6f, 5.2f);
			HideLaserBeam();
		}
		return;
	}

	if (bLaserTelegraph)
	{
		LaserPhaseTimer -= DeltaSeconds;
		if (LaserPhaseTimer > 0.32f)
		{
			LaserAimLocal = PivotT.InverseTransformPosition(Player->GetActorLocation() + Player->GetActorUpVector() * 40.f);
		}
		const FVector EndWorld = PivotT.TransformPosition(LaserAimLocal);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BossLaserTele), false, this);
		Params.AddIgnoredActor(Player);
		FHitResult Hit;
		const FVector HitEnd = World->LineTraceSingleByChannel(Hit, StartWorld, EndWorld, ECC_Visibility, Params)
			? FVector(Hit.ImpactPoint) : EndWorld;
		const float Pulse = 0.5f + 0.5f * FMath::Sin(World->GetTimeSeconds() * 24.f);
		SetLaserBeamVisual(StartWorld, HitEnd, 11.f + 9.f * Pulse, 5.8f, FLinearColor(1.0f, 0.88f, 0.65f));
		if (LaserPhaseTimer <= 0.f)
		{
			bLaserTelegraph = false;
			bLaserFiring = true;
			bLaserAppliedHit = false;
			LaserPhaseTimer = 0.55f;
			++FiredLaserCount;
			if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
			{
				Audio->PlaySFXAtLocation(ESanctumSFX::CubeFire, StartWorld, 1.0f, 0.72f);
			}
		}
		return;
	}

	LaserCooldown -= DeltaSeconds;
	if (LaserCooldown <= 0.f)
	{
		const float Dist = FVector::Dist(StartWorld, Player->GetActorLocation());
		if (Dist <= 140000.f)
		{
			const FVector AimPt = Player->GetActorLocation() + Player->GetActorUpVector() * 40.f;
			LaserAimLocal = PivotT.InverseTransformPosition(AimPt);
			bLaserTelegraph = true;
			LaserPhaseTimer = 1.25f;
			if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
			{
				Audio->PlaySFXAtLocation(ESanctumSFX::CubeCharge, StartWorld, 0.85f, 1.05f);
			}
		}
		else
		{
			LaserCooldown = 1.5f;
		}
	}
}

void AOrbitalOasisBoss::SetLaserBeamVisual(const FVector& WorldStart, const FVector& WorldEnd, float WidthCm, float Emissive, const FLinearColor& Color)
{
	if (BeamMID)
	{
		SetGlowParams(BeamMID, Color, Color * 0.7f, Emissive, 2.0f);
	}
	ApplyLaserBeamMeshTransform(LaserBeam, WorldStart, WorldEnd, WidthCm);
}

void AOrbitalOasisBoss::HideLaserBeam()
{
	if (LaserBeam)
	{
		LaserBeam->SetVisibility(false);
	}
}

void AOrbitalOasisBoss::UpdateEmissives(float DeltaSeconds)
{
	FLinearColor ColA = GGoldA;
	FLinearColor ColB = GGoldB;
	float Strength = 1.6f;
	float LightCd = 0.f;

	if (State == EOasisBossState::Dormant)
	{
		ColA = FLinearColor(0.85f, 0.62f, 0.24f);
		ColB = FLinearColor(0.56f, 0.37f, 0.16f);
		Strength = 1.8f;
		LightCd = 0.f;
	}
	else if (State == EOasisBossState::Awakening || State == EOasisBossState::Active)
	{
		const bool bShieldAtHalf = (ShieldedPillarCount > 0 && HP <= MaxHP * 0.5f + 1.f);
		ColA = bShieldAtHalf ? GCoolWhiteA : FLinearColor(1.0f, 0.72f, 0.28f);
		ColB = bShieldAtHalf ? GCoolWhiteB : GAlertCore;
		Strength = bLaserTelegraph ? 12.0f : 8.8f;
		LightCd = bLaserTelegraph ? 120.f : 82.f;
	}
	else if (State == EOasisBossState::Defeated)
	{
		ColA = GGoldA;
		ColB = GGoldB;
		Strength = 4.6f;
		LightCd = 42.f;
	}

	if (ShieldFlashTimer > 0.f)
	{
		ColA = GCoolWhiteA;
		ColB = GCoolWhiteB;
		Strength = 14.0f;
	}
	else if (HitFlashTimer > 0.f)
	{
		ColA = FLinearColor::White;
		Strength = 13.5f;
	}

	if (State == CachedEmissiveState
		&& ColA.Equals(CachedEmissiveColA, 1e-3f)
		&& FMath::IsNearlyEqual(Strength, CachedEmissiveStrength, 1e-3f)
		&& FMath::IsNearlyEqual(LightCd, CachedLightCd, 1e-3f))
	{
		return;
	}
	CachedEmissiveState = State;
	CachedEmissiveColA = ColA;
	CachedEmissiveStrength = Strength;
	CachedLightCd = LightCd;

	SetGlowParams(GlowMID, ColA, ColB, Strength, State == EOasisBossState::Active ? 0.65f : 0.12f);
	if (CoreLight)
	{
		CoreLight->SetLightColor(ColA);
		CoreLight->SetIntensity(LightCd);
	}
}

// =====================================================================
// FOrbitalOasisTrial
// =====================================================================
void FOrbitalOasisTrial::Reset()
{
	for (auto& Links : PillarLinks)
	{
		if (Links.IsValid()) Links->DestroyComponent();
	}
	PillarLinks.Reset();
	if (AOrbitalOasisDoor* OldDoor = Door.Get())
	{
		OldDoor->Destroy();
	}
	Door.Reset();
	if (AOrbitalOasisBoss* OldBoss = Boss.Get())
	{
		OldBoss->OnDefeated.Unbind();
		OldBoss->Destroy();
	}
	Boss.Reset();
	for (const TWeakObjectPtr<AOrbitalEnergyPillar>& WeakP : Pillars)
	{
		if (AOrbitalEnergyPillar* P = WeakP.Get())
		{
			P->OnActivated.Unbind();
			P->OnDefenseFailed.Unbind();
			if (!bUsingPlacedPillars)
			{
				P->Destroy();
			}
		}
	}
	Pillars.Reset();
	ActivePillarSites.Reset();
	ActiveDefensePillar.Reset();
	StageActor.Reset();
	Pivot.Reset();
	CachedGM.Reset();
	Phase = EOasisTrialPhase::Pillars;
	SpawnCounter = 0;
	bSpawnedSecondWave = false;
	bSpawnedInitialAmbient = false;
	bUsingPlacedPillars = false;
	AmbientSpawnTimer = 4.0f;
}

void FOrbitalOasisTrial::Initialize(AOrbitalStageActor& Stage, AOrbitalOrbitPivot& Host, AOrbitalHabitat* Habitat, int32 Seed)
{
	Reset();
	UWorld* World = Stage.GetWorld();
	if (!World) return;

	StageActor = &Stage;
	Pivot = &Host;
	BaseSeed = Seed;
	GameplayRng.Initialize(Seed ^ 0x0A515EED);
	const FVector HullScale = Habitat ? Habitat->GetActorScale3D().GetAbs().ComponentMax(FVector(0.001)) : FVector::OneVector;
	const FOasisMaterials Mats = OrbitalOasisLayout::LoadMaterials(&Stage);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	if (AOrbitalOasisDoor* SpawnedDoor = World->SpawnActor<AOrbitalOasisDoor>(FVector::ZeroVector, FRotator::ZeroRotator, Params))
	{
		SpawnedDoor->InitializeDoor(Host, HullScale, Mats);
		Door = SpawnedDoor;
	}

	if (AOrbitalOasisBoss* SpawnedBoss = World->SpawnActor<AOrbitalOasisBoss>(FVector::ZeroVector, FRotator::ZeroRotator, Params))
	{
		SpawnedBoss->InitializeBoss(Host, HullScale, Mats);
		SpawnedBoss->AddTickPrerequisiteActor(&Stage);
		SpawnedBoss->OnDefeated.BindLambda([this]() { NotifyBossDefeated(); });
		Boss = SpawnedBoss;
	}

	TArray<AOrbitalEnergyPillar*> PlacedPillars;
	for (TActorIterator<AOrbitalEnergyPillar> It(World); It; ++It)
	{
		AOrbitalEnergyPillar* P = *It;
		if (!IsValid(P)) continue;
		if (P->GetAttachParentActor() == Habitat || P->GetAttachParentActor() == &Host)
		{
			PlacedPillars.Add(P);
		}
	}

	TArray<UStaticMeshComponent*> Tips;
	if (PlacedPillars.Num() == OrbitalOasisLayout::PillarCount)
	{
		bUsingPlacedPillars = true;
		const FTransform HostT = Host.GetActorTransform();
		PlacedPillars.Sort([&](const AOrbitalEnergyPillar& A, const AOrbitalEnergyPillar& B)
		{
			if (A.GetStripIndex() != B.GetStripIndex()) return A.GetStripIndex() < B.GetStripIndex();
			const double AX = HostT.InverseTransformPosition(A.GetActorLocation()).X;
			const double BX = HostT.InverseTransformPosition(B.GetActorLocation()).X;
			return AX < BX;
		});

		Pillars.Reserve(PlacedPillars.Num());
		ActivePillarSites.Reserve(PlacedPillars.Num());
		Tips.SetNumZeroed(PlacedPillars.Num());
		for (int32 I = 0; I < PlacedPillars.Num(); ++I)
		{
			AOrbitalEnergyPillar* Pillar = PlacedPillars[I];
			const FVector LocalPosCm = HostT.InverseTransformPosition(Pillar->GetActorLocation()) / HullScale;
			int32 ProjStrip = 0;
			double XM = 0.0, YM = 0.0;
			OrbitalOasisLayout::ProjectLocalPosToStripMeters(LocalPosCm, ProjStrip, XM, YM);
			ActivePillarSites.Add({ Pillar->GetStripIndex(), XM, YM });
			Pillar->InitializePlacedPillar(Host, I, Mats);
			Pillar->AddTickPrerequisiteActor(&Stage);
			Pillar->OnActivated.BindLambda([this](AOrbitalEnergyPillar* P) { NotifyPillarActivated(P); });
			Pillar->OnDefenseFailed.BindLambda([this](AOrbitalEnergyPillar* P) { NotifyPillarDefenseFailed(P); });
			Pillars.Add(Pillar);
			Tips[I] = Pillar->GetEmitterTetra();
		}
	}
	else
	{
		bUsingPlacedPillars = false;
		const TArray<FOasisPillarSite>& DefaultSites = OrbitalOasisLayout::GetPillarSites();
		ActivePillarSites = DefaultSites;
		Pillars.Reserve(ActivePillarSites.Num());
		Tips.SetNumZeroed(ActivePillarSites.Num());
		for (int32 I = 0; I < ActivePillarSites.Num(); ++I)
		{
			const FOasisPillarSite& S = ActivePillarSites[I];
			const FTransform LocalPose = OrbitalOasisLayout::ComputePillarFrame(S.Strip, S.XMeters, S.YMeters, HullScale);
			AOrbitalEnergyPillar* Pillar = World->SpawnActor<AOrbitalEnergyPillar>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
			if (Pillar)
			{
				Pillar->InitializePillar(Host, I, S.Strip, I % OrbitalOasisLayout::PillarsPerStrip, LocalPose, Mats);
				Pillar->AddTickPrerequisiteActor(&Stage);
				Pillar->OnActivated.BindLambda([this](AOrbitalEnergyPillar* P) { NotifyPillarActivated(P); });
				Pillar->OnDefenseFailed.BindLambda([this](AOrbitalEnergyPillar* P) { NotifyPillarDefenseFailed(P); });
				Pillars.Add(Pillar);
				Tips[I] = Pillar->GetEmitterTetra();
			}
		}
	}
	for (auto* Links : UOrbitalPillarLinks::CreateForHabitat(Host.GetRootComponent(), Habitat, ActivePillarSites, Tips, false))
	{
		PillarLinks.Add(Links);
	}

	if (Habitat)
	{
		ClearTreesAroundPillars(*Habitat);
	}
	UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis trial ready: door=closed pillars=%d placed=%d boss=dormant"),
		Pillars.Num(), bUsingPlacedPillars ? 1 : 0);
}

void FOrbitalOasisTrial::ClearTreesAroundPillars(AOrbitalHabitat& Habitat) const
{
	const double ClearRadSq = FMath::Square(1000.0); // 10 m around each pillar foot
	TArray<FVector> PillarWorldLocs;
	for (const TWeakObjectPtr<AOrbitalEnergyPillar>& WeakP : Pillars)
	{
		if (const AOrbitalEnergyPillar* P = WeakP.Get(); IsValid(P)) PillarWorldLocs.Add(P->GetActorLocation());
	}
	if (PillarWorldLocs.IsEmpty()) return;

	auto IsNearAny = [&PillarWorldLocs, ClearRadSq](const FVector& Loc) -> bool
	{
		for (const FVector& PLoc : PillarWorldLocs)
		{
			if (FVector::DistSquared(Loc, PLoc) <= ClearRadSq) return true;
		}
		return false;
	};

	TInlineComponentArray<UInstancedStaticMeshComponent*> Trees(&Habitat);
	for (auto* Group : Trees)
	{
		if (!Group || Group->GetName().StartsWith(TEXT("Oasis"))) continue;
		TArray<int32> Remove;
		for (int32 I = Group->GetInstanceCount() - 1; I >= 0; --I)
		{
			FTransform T;
			if (Group->GetInstanceTransform(I, T, true) && IsNearAny(T.GetLocation()))
			{
				Remove.Add(I);
			}
		}
		if (!Remove.IsEmpty()) Group->RemoveInstances(Remove, true);
	}
	TInlineComponentArray<UInstancedSkinnedMeshComponent*> Canopy(&Habitat);
	for (auto* Group : Canopy)
	{
		if (!Group) continue;
		TArray<FPrimitiveInstanceId> Remove;
		for (int32 I = 0; I < Group->GetInstanceCount(); ++I)
		{
			const auto Id = Group->GetInstanceId(I);
			FTransform T;
			if (Group->GetInstanceTransform(Id, T, true) && IsNearAny(T.GetLocation()))
			{
				Remove.Add(Id);
			}
		}
		if (!Remove.IsEmpty()) Group->RemoveInstances(Remove);
	}
}

AOrbitalEnergyPillar* FOrbitalOasisTrial::FindInteractablePillar(const AOrbitalCharacter& Hero) const
{
	if (ActiveDefensePillar.IsValid() && Phase == EOasisTrialPhase::Pillars)
	{
		// Only one 15s defense wave at a time so pacing and performance remain crisp.
		return nullptr;
	}
	AOrbitalEnergyPillar* Best = nullptr;
	double BestDistSq = TNumericLimits<double>::Max();
	const FVector HeroLoc = Hero.GetActorLocation();
	for (const TWeakObjectPtr<AOrbitalEnergyPillar>& WeakP : Pillars)
	{
		AOrbitalEnergyPillar* P = WeakP.Get();
		if (!IsValid(P) || !P->CanInteract(Hero)) continue;
		const double DSq = FVector::DistSquared(HeroLoc, P->GetActorLocation());
		if (DSq < BestDistSq)
		{
			BestDistSq = DSq;
			Best = P;
		}
	}
	return Best;
}

bool FOrbitalOasisTrial::TryInteractPillar(AOrbitalCharacter& Hero, AOrbitalGameMode& GM)
{
	CachedGM = &GM;
	AOrbitalEnergyPillar* Pillar = FindInteractablePillar(Hero);
	if (!Pillar) return false;
	const bool bInstantBossReactivation = (Pillar->GetPillarState() == EOasisPillarState::BossDeactivated);
	if (!Pillar->BeginActivation()) return false;
	if (!bInstantBossReactivation)
	{
		ActiveDefensePillar = Pillar;
		bSpawnedSecondWave = false;
		SpawnDefenseWave(*Pillar, GFirstDefenseWaveCount, ++SpawnCounter * 17);
	}
	return true;
}

bool FOrbitalOasisTrial::FindAimedZipline(const AOrbitalCharacter& Hero, FOrbitalZiplineHit& OutHit) const
{
	if (Hero.IsPiloting() || Hero.IsRidingZipline() || Hero.GetZiplineReboardCooldown() > 0.f || !Pivot.IsValid())
	{
		return false;
	}
	const FVector LocalHero = Pivot->GetActorTransform().InverseTransformPosition(Hero.GetActorLocation());
	const double RadialM = FMath::Sqrt(LocalHero.Y * LocalHero.Y + LocalHero.Z * LocalHero.Z) * 0.01;
	if (FMath::Abs(LocalHero.X) * 0.01 > UOrbitalMeadowStreamer::ViewerInsideHalfLengthMeters
		|| RadialM > UOrbitalMeadowStreamer::ViewerInsideRadiusMeters)
	{
		return false;
	}
	const UCameraComponent* Cam = Hero.GetFirstPersonCameraComponent();
	if (!Cam)
	{
		return false;
	}
	const FVector CamLoc = Cam->GetComponentLocation();
	const FVector CamFwd = Hero.GetViewQuat().GetForwardVector();
	for (const TWeakObjectPtr<UOrbitalPillarLinks>& WeakLinks : PillarLinks)
	{
		if (const UOrbitalPillarLinks* Links = WeakLinks.Get())
		{
			if (Links->FindAimedZipline(CamLoc, CamFwd, &Hero, OutHit))
			{
				return true;
			}
		}
	}
	return false;
}

bool FOrbitalOasisTrial::TryBoardZipline(AOrbitalCharacter& Hero) const
{
	FOrbitalZiplineHit Hit;
	return FindAimedZipline(Hero, Hit) && Hero.BoardZipline(Hit);
}

bool FOrbitalOasisTrial::TryRepairSkiff(AOrbitalCharacter& Hero, AOrbitalSkiff& Skiff) const
{
	if (Skiff.IsRepaired() || !Skiff.CanRepair(Hero)) return false;
	UERInventorySubsystem* Inv = UERInventorySubsystem::Get(&Hero);
	if (!Inv || Inv->GetItemCount(OrbitalOasisLayout::MechanicalPartItemId) < OrbitalOasisLayout::RepairPartsRequired)
	{
		if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(&Hero))
		{
			Audio->PlaySFX2D(ESanctumSFX::DroneStall, 0.5f, 0.85f);
		}
		return false;
	}
	Inv->RemoveItem(OrbitalOasisLayout::MechanicalPartItemId, OrbitalOasisLayout::RepairPartsRequired);
	Skiff.SetRepaired(true);
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(&Hero))
	{
		Audio->PlaySFX2D(ESanctumSFX::DoorUnlock, 0.95f, 1.08f);
		Audio->PlaySFX2D(ESanctumSFX::Victory, 0.65f, 1.25f);
	}
	UE_LOG(LogERWFC, Log, TEXT("[Orbital] Skiff repaired with %d mechanical parts"), OrbitalOasisLayout::RepairPartsRequired);
	return true;
}

void FOrbitalOasisTrial::Tick(float DeltaSeconds, AOrbitalGameMode& GM, AOrbitalCharacter* Hero)
{
	CachedGM = &GM;
	if (Phase == EOasisTrialPhase::Complete || !Hero || !Pivot.IsValid())
	{
		return;
	}

	const FVector LocalHero = Pivot->GetActorTransform().InverseTransformPosition(Hero->GetActorLocation());
	const double RadialM = FMath::Sqrt(LocalHero.Y * LocalHero.Y + LocalHero.Z * LocalHero.Z) * 0.01;
	const bool bInOasis = FMath::Abs(LocalHero.X) * 0.01 <= UOrbitalMeadowStreamer::ViewerInsideHalfLengthMeters
		&& RadialM <= UOrbitalMeadowStreamer::ViewerInsideRadiusMeters;

	if (Phase == EOasisTrialPhase::Pillars)
	{
		if (AOrbitalEnergyPillar* Def = ActiveDefensePillar.Get())
		{
			if (!bSpawnedSecondWave && Def->GetHoldElapsed() >= 6.0f && Def->GetPillarState() == EOasisPillarState::Activating)
			{
				bSpawnedSecondWave = true;
				SpawnDefenseWave(*Def, GSecondDefenseWaveCount, ++SpawnCounter * 23);
			}
		}

		if (bInOasis && !GM.IsAutomatedSmoke())
		{
			if (!bSpawnedInitialAmbient)
			{
				bSpawnedInitialAmbient = true;
				for (int32 I = 0; I < 4; ++I)
				{
					SpawnAmbientStickDrone(*Hero, ++SpawnCounter * 31);
				}
			}
			AmbientSpawnTimer -= DeltaSeconds;
			if (AmbientSpawnTimer <= 0.f)
			{
				AmbientSpawnTimer = GameplayRng.FRandRange(6.5f, 10.5f);
				SpawnAmbientStickDrone(*Hero, ++SpawnCounter * 31);
			}
		}
	}
	else if (Phase == EOasisTrialPhase::Boss && Boss.IsValid())
	{
		Boss->SetShieldPillarCount(GetBossDeactivatedPillarCount());
	}
}

void FOrbitalOasisTrial::NotifyPillarActivated(AOrbitalEnergyPillar* Pillar)
{
	if (ActiveDefensePillar.Get() == Pillar)
	{
		ReleaseDefenseDroneTargets(Pillar);
		ActiveDefensePillar.Reset();
	}

	if (Phase == EOasisTrialPhase::Pillars)
	{
		if (GetActivatedPillarCount() >= Pillars.Num() && Pillars.Num() == OrbitalOasisLayout::PillarCount)
		{
			TriggerBossPhase(CachedGM.Get());
		}
	}
	else if (Phase == EOasisTrialPhase::Boss && Boss.IsValid())
	{
		Boss->SetShieldPillarCount(GetBossDeactivatedPillarCount());
	}
}

void FOrbitalOasisTrial::NotifyPillarDefenseFailed(AOrbitalEnergyPillar* Pillar)
{
	if (ActiveDefensePillar.Get() == Pillar)
	{
		ReleaseDefenseDroneTargets(Pillar);
		ActiveDefensePillar.Reset();
	}
}

void FOrbitalOasisTrial::TriggerBossPhase(AOrbitalGameMode* GM)
{
	if (Phase != EOasisTrialPhase::Pillars) return;
	if (GM) CachedGM = GM;
	Phase = EOasisTrialPhase::Boss;
	ActiveDefensePillar.Reset();

	// Pick exactly 2 out of 4 pillars on each of the 3 natural strips to deactivate & fire lasers.
	for (int32 Strip = 0; Strip < OrbitalOasisLayout::NumStrips; ++Strip)
	{
		TArray<AOrbitalEnergyPillar*> StripPillars;
		for (const TWeakObjectPtr<AOrbitalEnergyPillar>& WeakP : Pillars)
		{
			if (AOrbitalEnergyPillar* P = WeakP.Get(); IsValid(P) && P->GetStripIndex() == Strip)
			{
				StripPillars.Add(P);
			}
		}
		for (int32 I = StripPillars.Num() - 1; I > 0; --I)
		{
			const int32 J = GameplayRng.RandRange(0, I);
			StripPillars.Swap(I, J);
		}
		for (int32 K = 0; K < FMath::Min(OrbitalOasisLayout::BossDeactivatedPerStrip, StripPillars.Num()); ++K)
		{
			StripPillars[K]->DeactivateForBoss(GameplayRng.FRandRange(2.5f, 6.5f));
		}
	}

	if (AOrbitalOasisBoss* ActiveBoss = Boss.Get())
	{
		ActiveBoss->SetShieldPillarCount(GetBossDeactivatedPillarCount());
		ActiveBoss->ActivateBoss();
	}
	UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis Boss phase started (shield pillars=%d)"), GetBossDeactivatedPillarCount());
}

void FOrbitalOasisTrial::ForceSummonBoss(AOrbitalGameMode* GM)
{
	if (GM) CachedGM = GM;
	if (AOrbitalEnergyPillar* Def = ActiveDefensePillar.Get())
	{
		ReleaseDefenseDroneTargets(Def);
		ActiveDefensePillar.Reset();
	}
	if (Phase == EOasisTrialPhase::Boss && Boss.IsValid() && Boss->IsEnemyEngaged())
	{
		return;
	}
	if (AOrbitalOasisDoor* ActiveDoor = Door.Get())
	{
		ActiveDoor->SetDoorOpen(false, true);
	}
	if (AOrbitalOasisBoss* ActiveBoss = Boss.Get())
	{
		ActiveBoss->ForceResetToDormant();
	}
	for (const TWeakObjectPtr<AOrbitalEnergyPillar>& WeakP : Pillars)
	{
		if (AOrbitalEnergyPillar* P = WeakP.Get(); IsValid(P))
		{
			P->ForceActiveImmediate();
		}
	}
	Phase = EOasisTrialPhase::Pillars;
	TriggerBossPhase(CachedGM.Get());
}

void FOrbitalOasisTrial::ForceCompleteTrial(AOrbitalGameMode* GM)
{
	if (GM) CachedGM = GM;
	Phase = EOasisTrialPhase::Complete;
	if (AOrbitalEnergyPillar* Def = ActiveDefensePillar.Get())
	{
		ReleaseDefenseDroneTargets(Def);
		ActiveDefensePillar.Reset();
	}
	for (const TWeakObjectPtr<AOrbitalEnergyPillar>& WeakP : Pillars)
	{
		if (AOrbitalEnergyPillar* P = WeakP.Get(); IsValid(P))
		{
			ReleaseDefenseDroneTargets(P);
			P->ForceActiveImmediate();
		}
	}
	if (AOrbitalOasisBoss* ActiveBoss = Boss.Get())
	{
		ActiveBoss->ForceDefeat();
	}
	if (AOrbitalOasisDoor* ActiveDoor = Door.Get())
	{
		ActiveDoor->SetDoorOpen(true, false);
	}
	UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis trial cleared (debug): all 12 pillars active, boss defeated, door opening, spawning stopped"));
}

void FOrbitalOasisTrial::NotifyBossDefeated()
{
	if (Phase == EOasisTrialPhase::Complete) return;
	Phase = EOasisTrialPhase::Complete;
	ActiveDefensePillar.Reset();

	for (const TWeakObjectPtr<AOrbitalEnergyPillar>& WeakP : Pillars)
	{
		if (AOrbitalEnergyPillar* P = WeakP.Get(); IsValid(P))
		{
			P->ClearBossStateToActive();
			ReleaseDefenseDroneTargets(P);
		}
	}
	if (AOrbitalOasisDoor* ActiveDoor = Door.Get())
	{
		ActiveDoor->SetDoorOpen(true, false);
	}
	UE_LOG(LogERWFC, Log, TEXT("[Orbital] Oasis complete: door opening, drone spawning halted"));
}

bool FOrbitalOasisTrial::RollMechanicalPartDrop()
{
	return GameplayRng.FRand() < OrbitalOasisLayout::PartDropChance;
}

void FOrbitalOasisTrial::HandleOasisDroneKilled(const FVector& WorldLocation, AOrbitalGameMode& GM)
{
	if (!Pivot.IsValid()) return;
	if (!RollMechanicalPartDrop()) return;
	const FVector LaunchVel = GameplayRng.VRand() * 140.f;
	UERInventorySubsystem::SpawnItemPickup(&GM, OrbitalOasisLayout::MechanicalPartItemId, 1, WorldLocation, LaunchVel, 0.15f);
}

int32 FOrbitalOasisTrial::GetActivatedPillarCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AOrbitalEnergyPillar>& WeakP : Pillars)
	{
		if (const AOrbitalEnergyPillar* P = WeakP.Get(); IsValid(P) && P->GetPillarState() == EOasisPillarState::Active)
		{
			++Count;
		}
	}
	return Count;
}

int32 FOrbitalOasisTrial::GetBossDeactivatedPillarCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AOrbitalEnergyPillar>& WeakP : Pillars)
	{
		if (const AOrbitalEnergyPillar* P = WeakP.Get(); IsValid(P) && P->GetPillarState() == EOasisPillarState::BossDeactivated)
		{
			++Count;
		}
	}
	return Count;
}

bool FOrbitalOasisTrial::IsDoorOpen() const
{
	return Door.IsValid() && Door->IsDoorOpen();
}

void FOrbitalOasisTrial::ReleaseDefenseDroneTargets(AOrbitalEnergyPillar* Pillar)
{
	AOrbitalGameMode* GM = CachedGM.Get();
	if (!GM || !Pillar) return;
	for (const TObjectPtr<ASanctumDrone>& Drone : GM->GetDrones())
	{
		if (IsValid(Drone) && Drone->GetObjectiveTarget() == Pillar)
		{
			Drone->SetObjectiveTarget(nullptr);
		}
	}
}

void FOrbitalOasisTrial::SpawnDefenseWave(AOrbitalEnergyPillar& Pillar, int32 Count, int32 Salt)
{
	AOrbitalGameMode* GM = CachedGM.Get();
	AOrbitalOrbitPivot* Host = Pivot.Get();
	UWorld* World = StageActor.IsValid() ? StageActor->GetWorld() : nullptr;
	if (!GM || !Host || !World) return;

	int32 AliveInOasis = 0;
	const FVector HostLoc = Host->GetActorLocation();
	for (const TObjectPtr<ASanctumDrone>& D : GM->GetDrones())
	{
		if (IsValid(D) && !D->IsDead() && FVector::DistSquared(D->GetActorLocation(), HostLoc) <= FMath::Square(140000.0))
		{
			++AliveInOasis;
		}
	}
	const int32 Allowed = FMath::Clamp(GTotalOasisMaxDrones - AliveInOasis, 0, Count);
	const int32 Pressure = UERRunSubsystem::Get(World) ? UERRunSubsystem::Get(World)->GetPressure() : 0;
	const FVector Up = Pillar.GetActorUpVector().GetSafeNormal();
	const FVector Right = Pillar.GetActorRightVector().GetSafeNormal();
	const FVector Forward = Pillar.GetActorForwardVector().GetSafeNormal();
	const FVector Center = Pillar.GetActorLocation() + Up * 1200.0;

	for (int32 I = 0; I < Allowed; ++I)
	{
		const double Angle = (double(I) / double(FMath::Max(1, Allowed))) * UE_TWO_PI + GameplayRng.FRandRange(-0.35f, 0.35f);
		const double Rad = GameplayRng.FRandRange(1800.f, 2900.f);
		const double Height = GameplayRng.FRandRange(200.f, 950.f);
		const FVector SpawnPos = Center + (Forward * FMath::Cos(Angle) + Right * FMath::Sin(Angle)) * Rad + Up * Height;
		if (ASanctumDrone* Drone = GM->SpawnOasisStickDrone(SpawnPos, Center, 3600.f, BaseSeed ^ Salt ^ (I * 73), Pressure))
		{
			Drone->SetObjectiveTarget(&Pillar, 2.0f);
		}
	}
}

void FOrbitalOasisTrial::SpawnAmbientStickDrone(AOrbitalCharacter& Hero, int32 Salt)
{
	AOrbitalGameMode* GM = CachedGM.Get();
	AOrbitalOrbitPivot* Host = Pivot.Get();
	UWorld* World = StageActor.IsValid() ? StageActor->GetWorld() : nullptr;
	if (!GM || !Host || !World) return;

	int32 AmbientAlive = 0;
	const FVector HostLoc = Host->GetActorLocation();
	for (const TObjectPtr<ASanctumDrone>& D : GM->GetDrones())
	{
		if (IsValid(D) && !D->IsDead() && !D->GetObjectiveTarget()
			&& FVector::DistSquared(D->GetActorLocation(), HostLoc) <= FMath::Square(140000.0))
		{
			++AmbientAlive;
		}
	}
	if (AmbientAlive >= GAmbientMaxDrones) return;

	const FTransform HostT = Host->GetActorTransform();
	const FVector HeroLocal = HostT.InverseTransformPosition(Hero.GetActorLocation());
	const int32 Pressure = UERRunSubsystem::Get(World) ? UERRunSubsystem::Get(World)->GetPressure() : 0;

	for (int32 Attempt = 0; Attempt < 6; ++Attempt)
	{
		const int32 Strip = GameplayRng.RandRange(0, OrbitalOasisLayout::NumStrips - 1);
		const double X = FMath::Clamp(HeroLocal.X * 0.01 + GameplayRng.FRandRange(-160.f, 160.f), -720.0, 720.0);
		const double Y = GameplayRng.FRandRange(-145.f, 145.f);
		FVector SurfCm, InwardN;
		UOrbitalMeadowStreamer::SampleSurfaceStatic(Strip, X, Y, SurfCm, InwardN);
		const FVector SpawnLocal = SurfCm + CylinderInward(SurfCm) * GameplayRng.FRandRange(600.f, 2200.f);
		if (FVector::DistSquared(SpawnLocal, HeroLocal) < FMath::Square(1800.0)) continue;
		const FVector SpawnWorld = HostT.TransformPosition(SpawnLocal);
		if (World->OverlapBlockingTestByChannel(SpawnWorld, FQuat::Identity, ECC_WorldStatic, FCollisionShape::MakeSphere(160.f)))
		{
			continue;
		}
		GM->SpawnOasisStickDrone(SpawnWorld, SpawnWorld, 4200.f, BaseSeed ^ Salt ^ (Attempt * 41), Pressure);
		return;
	}
}
