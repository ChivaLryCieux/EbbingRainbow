#include "Campaign/Tests/ERSmokeDriverSubsystem.h"
#include "Sanctum/Mode/SanctumGameMode.h"
#include "Sanctum/Encounter/SanctumEncounter.h"
#include "Sanctum/Encounter/SanctumCatalog.h"
#include "Sanctum/Combat/SanctumCharacter.h"
#include "Campaign/Progression/ERRelicDrop.h"

#if !UE_BUILD_SHIPPING
#include "Animation/AnimInstance.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERLog.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "UI/Common/ERMuralPool.h"
#include "GameFramework/Character.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "NavigationData.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "InputKeyEventArgs.h"
#include "TimerManager.h"
#include "Camera/CameraComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkinnedAsset.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkinWeightVertexBuffer.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UObject/UnrealType.h"

namespace ER::Sanctum
{
static bool CheckPaneling(TArrayView<UInstancedStaticMeshComponent* const> Batches, const FFloor& Floor)
{
	struct FCoverage
	{
		uint32 Walls = 0;
		uint32 MassQuadrants = 0;
		uint32 StairFaces = 0;
		FQuat AbbeyBasis = FQuat::Identity;
		FVector2D WallDepth{100., 0.};
		FVector2D CeilingDepth{100., 0.};
	};
	TArray<FCoverage> Coverage;
	Coverage.SetNum(Floor.Rooms.Num());
	for (int32 I = 0; I < Floor.Rooms.Num(); ++I)
	{
		const FRoom& R = Floor.Rooms[I];
		if (R.Hall == EHall::Abbey)
			Coverage[I].AbbeyBasis = FRotator(0, (R.FocalWall() + PlanInterior(R.DetailSeed).GallerySide) * 90, 0).Quaternion();
	}
	// Compare material objects, not base shader names: two MIDs can have
	// identical shaders but different tint and roughness.
	TSet<UMaterialInterface*> Hosts, MassMaterials, ReliefMaterials, ChipMaterials;
	int32 ArchCount = 0;
	for (const auto* Batch : Batches)
	{
		const UStaticMesh* Mesh = Batch->GetStaticMesh();
		if (!Mesh || Mesh->GetFName() == TEXT("SM_TempleRib")) return false;
		if (Mesh->GetFName() == TEXT("SM_SanctumArch"))
		{
			const FBox Bounds = Mesh->GetBoundingBox();
			if (Mesh->GetMaterialIndex(TEXT("Ivory")) == INDEX_NONE ||
				!FMath::IsNearlyEqual(Bounds.Max.Z, 592., .1) || !FMath::IsNearlyEqual(Bounds.Min.Z, 0., .1)) return false;
			ArchCount += Batch->GetInstanceCount();
		}
		if (Batch->ComponentHasTag(TEXT("SanctumMass")) || Batch->ComponentHasTag(TEXT("SanctumChip")) ||
			Batch->ComponentHasTag(TEXT("SanctumRelief"))) continue;
		for (int32 Slot = 0; Slot < Batch->GetNumMaterials(); ++Slot)
			Hosts.Add(Batch->GetMaterial(Slot));
	}
	if (ArchCount < 4) return false;
	int32 Panels = 0, Masses = 0, Relief = 0, Chips = 0;
	for (const auto* Batch : Batches)
	{
		const bool bWall = Batch->ComponentHasTag(TEXT("SanctumWallPanel"));
		const bool bCeiling = Batch->ComponentHasTag(TEXT("SanctumCeilingPanel"));
		const bool bChip = Batch->ComponentHasTag(TEXT("SanctumChip"));
		const bool bMass = Batch->ComponentHasTag(TEXT("SanctumMass"));
		if (!bWall && !bCeiling && !bMass && !bChip && !Batch->ComponentHasTag(TEXT("SanctumRelief"))) continue;
		if (Batch->IsCollisionEnabled() || Batch->CanEverAffectNavigation()) return false;
		UMaterialInterface* Material = Batch->GetMaterial(0);
		if (!Material || !Hosts.Contains(Material)) return false;
		if (bMass) MassMaterials.Add(Material);
		else if (bChip) ChipMaterials.Add(Material);
		else if (!bWall && !bCeiling) ReliefMaterials.Add(Material);
		if (bMass)
		{
			Masses += Batch->GetInstanceCount();
			for (int32 I = 0; I < Batch->GetInstanceCount(); ++I)
			{
				FTransform T;
				if (!Batch->GetInstanceTransform(I, T, true) || !T.IsValid()) return false;
				const FVector Size = T.GetScale3D() * 100.;
				if (Size.GetMin() <= 0.) return false;
				const int32 Index = Floor.Locate(T.GetLocation());
				if (!Floor.Rooms.IsValidIndex(Index)) continue; // corridor or tilted spire
				const FRoom& R = Floor.Rooms[Index];
				const FVector P = T.GetLocation() - R.Center();
				FCoverage& Room = Coverage[Index];
				// Ignore tiny chips, ceilings and trim. Count only substantial
				// vertical pieces in the lower portion visible from the floor.
				if (P.Z > 0 && P.Z < 1500 && Size.X > 35 && Size.Y > 50 && Size.Z > 7 &&
					FMath::Abs(T.GetRotation().GetUpVector().Z) < .01)
				{
					Room.MassQuadrants |= 1u << ((P.X > 0 ? 1 : 0) + (P.Y > 0 ? 2 : 0));
				}
				if (R.Hall == EHall::Abbey)
				{
					const FVector Stair = Room.AbbeyBasis.UnrotateVector(P);
					const double Edge = FMath::Abs(Stair.Y) - 1550.;
					if (Stair.X > -150 && Stair.X < 1200 && P.Z > 10 && P.Z < (Stair.X + 420) * 20 / 45 &&
						FMath::Abs(Edge) > 300 && FMath::Abs(Edge) < 322)
						Room.StairFaces |= 1u << ((Stair.Y > 0 ? 1 : 0) + (Edge > 0 ? 2 : 0));
				}
			}
			continue;
		}
		if (!bWall && !bCeiling)
		{
			if (bChip) Chips += Batch->GetInstanceCount();
			else Relief += Batch->GetInstanceCount();
			continue;
		}
		Panels += Batch->GetInstanceCount();
		for (int32 I = 0; I < Batch->GetInstanceCount(); ++I)
		{
			FTransform T;
			if (!Batch->GetInstanceTransform(I, T, true) || !T.IsValid()) return false;
			const int32 Index = Floor.Locate(T.GetLocation());
			if (!Floor.Rooms.IsValidIndex(Index)) return false;
			const FRoom& R = Floor.Rooms[Index];
			const FVector P = T.GetLocation() - R.Center();
			const FVector N = T.GetRotation().GetUpVector();
			const FVector Extent = T.GetScale3D() * 50.;
			if (Extent.GetMin() <= 0.) return false;
			const double Plane = (bWall ? R.Half : R.Height) + FVector::DotProduct(P, N);
			if (!FMath::IsNearlyEqual(Plane - Extent.Z, -.6, .05)) return false;
			FCoverage& Room = Coverage[Index];
			FVector2D& Range = bWall ? Room.WallDepth : Room.CeilingDepth;
			Range.X = FMath::Min(Range.X, Plane + Extent.Z);
			Range.Y = FMath::Max(Range.Y, Plane + Extent.Z);
			if (bCeiling)
			{
				if (N.Z > -.999) return false;
				continue;
			}
			const int32 D = N.X < -.99 ? 0 : N.Y < -.99 ? 1 : N.X > .99 ? 2 : 3;
			Room.Walls |= 1u << D;
			const double Across = FMath::Abs(P[(D + 1) % 2]);
			if (R.Open(D) && Across - Extent.X < DoorHalf && P.Z - Extent.Y < DoorHeight) return false;
		}
	}
	for (int32 I = 0; I < Coverage.Num(); ++I)
	{
		const FCoverage& Room = Coverage[I];
		if (Room.MassQuadrants != 15 || (Floor.Rooms[I].Hall == EHall::Abbey && Room.StairFaces != 15))
		{
			UE_LOG(LogERWFC, Error, TEXT("[Sanctum] missing relief room=%d quadrants=%u stairs=%u"),
				I, Room.MassQuadrants, Room.StairFaces);
			return false;
		}
		if (Room.Walls != 15 || Room.WallDepth.Y - Room.WallDepth.X < 1. ||
			Room.CeilingDepth.Y - Room.CeilingDepth.X < 1.) return false;
	}
	for (const auto* Batch : Batches)
	{
		if (!Batch->ComponentHasTag(TEXT("SanctumWallPanel")) && !Batch->ComponentHasTag(TEXT("SanctumCeilingPanel"))) continue;
		auto* Material = Batch->GetMaterial(0);
		if (!MassMaterials.Contains(Material) || !ReliefMaterials.Contains(Material) || !ChipMaterials.Contains(Material)) return false;
	}
	UE_LOG(LogERWFC, Log, TEXT("[Sanctum] paneling seed=%d rooms=%d panels=%d masses=%d relief=%d chips=%d arches=%d"),
		Floor.Seed, Floor.Rooms.Num(), Panels, Masses, Relief, Chips, ArchCount);
	return Relief > 0 && Chips > 0;
}

static bool CheckArt(AActor* Stage,const FFloor& Floor)
{
	TInlineComponentArray<UInstancedStaticMeshComponent*> Batches(Stage);
	if (!CheckPaneling(Batches, Floor)) return false;
	int32 Discs=0, Sculptures=0, StoneBatches=0;
	int32 Calyces=0, Tetrahedra=0, Grips=0;
	TArray<uint32> Arcs;
	Arcs.Init(0,Floor.Rooms.Num());
	for (const auto* Batch : Batches)
	{
		const UStaticMesh* Mesh=Batch->GetStaticMesh();
		if (!Mesh) return false;
		const bool bSculpture=Mesh->GetFName()==TEXT("frac_03");
		const FName Name=Mesh->GetFName();
		const int32 Hand=Name==TEXT("SM_SanctumHelixL") ? -1 : Name==TEXT("SM_SanctumHelixR") ? 1 : 0;
		if (Name.ToString().StartsWith(TEXT("SM_Sanctum")))
		{
			if (Batch->IsCollisionEnabled() || Batch->CanEverAffectNavigation()) return false;
			if (Name==TEXT("SM_SanctumCalyx")) Calyces+=Batch->GetInstanceCount();
			if (Name==TEXT("SM_SanctumTetra")) Tetrahedra+=Batch->GetInstanceCount();
			if (Name==TEXT("SM_SanctumGrip")) Grips+=Batch->GetInstanceCount();
		}
		auto* Surface=Batch->GetMaterial(0);
		const auto* Base=Surface ? Surface->GetMaterial() : nullptr;
		const bool bDisc=Base && Base->GetFName()==TEXT("M_SanctumCorona");
		if (Base && Base->GetFName()==TEXT("M_SanctumAshlar") && Batch->IsCollisionEnabled())
			++StoneBatches;
		if (!bDisc && !bSculpture && !Hand) continue;
		if (Batch->IsCollisionEnabled() || Batch->CanEverAffectNavigation()) return false;
		for (int32 I=0;I<Batch->GetInstanceCount();++I)
		{
			FTransform T;
			if (!Batch->GetInstanceTransform(I,T,true) || !T.IsValid()) return false;
			const int32 Index=Floor.Locate(T.GetLocation());
			if (!Floor.Rooms.IsValidIndex(Index)) return false;
			const FRoom& R=Floor.Rooms[Index];
			if (Hand)
			{
				const FInterior Plan=PlanInterior(R.DetailSeed);
				const int32 J=FMath::RoundToInt(T.GetLocation().Z/216.);
				if (R.Hall!=EHall::Towers || Hand!=Plan.StairHand || J<0 || J>=Plan.StairSteps/12 ||
					(Arcs[Index] & (1u<<J))) return false;
				// Both ends of each sweep must meet the tread centreline at the
				// correct height and azimuth, even on a mirrored staircase.
				for (int32 Step : {0,11})
				{
					const double Angle=Hand*Step*UE_DOUBLE_PI/30.;
					const FVector Sample(560*FMath::Cos(Angle),560*FMath::Sin(Angle),18.*(Step+1));
					if (!T.TransformPosition(Sample).Equals(R.InteriorPoint(StairPoint(Plan,J*12+Step)),.1)) return false;
				}
				Arcs[Index]|=1u<<J;
			}
			else if (bSculpture)
			{
				if (Index!=Floor.Exit) return false;
				++Sculptures;
			}
			else
			{
				if (R.Hall!=EHall::Hollow && R.Hall!=EHall::Gate) return false;
				const FVector Center=R.InteriorPoint({R.Half-360.,0,R.Hall==EHall::Hollow ? 2214. : 1800.});
				if (!T.GetLocation().Equals(Center,1.) || !FMath::IsNearlyZero(T.GetRotation().GetUpVector().Z,.001))
					return false;
				const int32 Flag=R.Hall==EHall::Hollow ? 1 : 2;
				if (Discs & Flag) return false;
				Discs|=Flag;
			}
		}
	}
	for (int32 I=0;I<Floor.Rooms.Num();++I)
	{
		const FRoom& Room=Floor.Rooms[I];
		if (Room.Hall!=EHall::Towers) continue;
		const int32 Segments=PlanInterior(Room.DetailSeed).StairSteps/12;
		if (Arcs[I]!=(1u<<Segments)-1) return false;
	}
	TInlineComponentArray<UProceduralMeshComponent*> Posters(Stage);
	int32 PosterCount = 0;
	for (auto* Poster : Posters)
	{
		if (!Poster || !Poster->ComponentHasTag(TEXT("SanctumGiantPoster"))) continue;
		if (Poster->IsCollisionEnabled() || Poster->CanEverAffectNavigation()) return false;
		UMaterialInterface* PosterMat = Poster->GetMaterial(0);
		if (!PosterMat) return false;
		const FProcMeshSection* Sec = Poster->GetProcMeshSection(0);
		if (!Sec || !Sec->SectionLocalBox.IsValid) return false;
		const FVector Size = Sec->SectionLocalBox.GetSize();
		if (Size.Y <= 100.0 || Size.Z <= 100.0) return false;
		if (const UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(PosterMat))
		{
			UTexture* Tex = nullptr;
			MID->GetTextureParameterValue(TEXT("PosterTexture"), Tex);
			const FIntPoint Dim = Murals::GetMuralDimensions(Cast<UTexture2D>(Tex));
			const double ExpectedAspect = double(Dim.X) / double(Dim.Y);
			const double ActualAspect = Size.Y / Size.Z;
			if (FMath::Abs(ActualAspect - ExpectedAspect) > 0.02)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Sanctum] Poster aspect mismatch actual=%.4f expected=%.4f size=(%.1f, %.1f) dim=%dx%d"),
					ActualAspect, ExpectedAspect, Size.Y, Size.Z, Dim.X, Dim.Y);
				return false;
			}
		}
		const int32 RoomIdx = Floor.Locate(Poster->GetComponentLocation());
		if (!Floor.Rooms.IsValidIndex(RoomIdx)) return false;
		++PosterCount;
	}
	return Discs==3 && Sculptures==1 && StoneBatches>=2 && Calyces==3 && Tetrahedra>Calyces && Grips>0 && PosterCount==1;
}

static int32 ExpectedFloatingMonoliths(const FFloor& Floor)
{
	int32 Count = 0;
	for (const FRoom& Room : Floor.Rooms)
	{
		if (Room.Hall == EHall::Hollow || Room.Hall == EHall::Crypt || Room.Hall == EHall::Archive ||
			Room.Hall == EHall::Theatre || Room.Hall == EHall::Gate)
		{
			++Count;
		}
	}
	return Count;
}

static int32 CountMonolithMeshes(const AActor* Stage)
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

static bool CheckState(const FFloor& F)
{
	if (!F.Check() || F!=Generate(F.Seed)) return false;
	for (const FRoom& Room : F.Rooms)
	{
		if (!Room.HasAisle()) continue;
		const uint32 Reserved=ReserveAisle(Room);
		const FAisle Bays=CollapseAisle(Room.DetailSeed,Reserved);
		if (!CheckAisle(Bays) || Bays!=CollapseAisle(Room.DetailSeed,Reserved)) return false;
		for (int32 I=0;I<BayCount;++I)
			if ((Reserved & (1u<<I)) && Bays[I]!=EBay::Open) return false;
	}
	for (int32 I=0;I<F.Rooms.Num();++I)
	{
		if (F.Rooms[I].Role!=ERole::Seal) continue;
		FRun State;
		if (State.Finish(F,F.Exit) || !State.Finish(F,I) || State.Seals!=1 || !State.bReward ||
			State.Finish(F,F.Exit) || !State.Choose(1) || State.Power!=1 || State.Choose(3) ||
			State.Finish(F,I) || !State.Finish(F,F.Exit) || !State.bWon) return false;
	}
	return true;
}
}

// This check runs separately from the geometry sweep. Only the long walks
// between rooms are skipped. Enhanced Input, aim and trial timers run normally.
void UERSmokeDriverSubsystem::TickSanctumInputSmoke(int32 Step,int32 Frames)
{
	using namespace ER::Sanctum;
	UWorld* World = GetWorld();
	ASanctumGameMode* GM = World ? World->GetAuthGameMode<ASanctumGameMode>() : nullptr;
	if (!World || !GM || GM->Stage->Floor.Rooms.IsEmpty()) return;
	auto* PC=World->GetFirstPlayerController();
	auto* Hero=PC ? Cast<ASanctumCharacter>(PC->GetPawn()) : nullptr;
	if (!Hero || Frames>1700 || GM->Stage->Run.Vigor<=0)
	{
		UE_LOG(LogERWFC,Error,TEXT("[Sanctum] Input FAIL step=%d room=%d active=%d hp=%d focus=%d frames=%d"),
			Step,GM->Stage->Current,GM->Stage->Active,GM->Stage->Run.Vigor,GM->Stage->Focus,Frames);
		FPlatformMisc::RequestExit(false);
		return;
	}
	auto Key=[&](const FKey& K,bool bDown)
	{
		PC->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),K,
			bDown ? IE_Pressed : IE_Released,bDown ? 1.f : 0.f,false,FPlatformTime::Cycles64()));
	};
	const int32 Seal=GM->Stage->Floor.Rooms.IndexOfByPredicate([](const FRoom& R)
		{ return R.Hall==EHall::Abbey && R.Role==ERole::Seal; });
	auto Enter=[&](int32 I)
	{
		Hero->GetCharacterMovement()->StopMovementImmediately();
		const auto& R=GM->Stage->Floor.Rooms[I];
		Hero->SetActorLocation(R.Center()+FRotator(0,R.FocalWall()*90,0).RotateVector({0,-850,106}),
			false,nullptr,ETeleportType::TeleportPhysics);
	};
	auto GoToKey=[&](int32 I)
	{
		Hero->GetCharacterMovement()->StopMovementImmediately();
		const FVector KeyLoc = GM->Stage->TrialKeyBaseLocs.IsValidIndex(I) ? GM->Stage->TrialKeyBaseLocs[I] : TrialKeyAnchor(GM->Stage->Floor.Rooms[I]);
		Hero->SetActorLocation(FVector(KeyLoc.X, KeyLoc.Y, KeyLoc.Z - 25.f),
			false,nullptr,ETeleportType::TeleportPhysics);
	};
	switch (Step)
	{
	case 0:
	{
		if (USkeletalMeshComponent* FPMesh = Hero->GetFirstPersonMesh())
		{
			UAnimInstance* FPAnim = FPMesh->GetAnimInstance();
			auto* CamProp = FPAnim ? FindFProperty<FObjectPropertyBase>(FPAnim->GetClass(), TEXT("First Person Camera")) : nullptr;
			auto* AimProp = FPAnim ? FindFProperty<FStructProperty>(FPAnim->GetClass(), TEXT("Aim Target")) : nullptr;
			UObject* BoundCam = CamProp ? CamProp->GetObjectPropertyValue_InContainer(FPAnim) : nullptr;
			if (!FPAnim || BoundCam != Hero->GetFirstPersonCameraComponent() || !AimProp)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Sanctum] Input FAIL FP anim camera binding invalid anim=%s cam=%s"),
					*GetNameSafe(FPAnim), *GetNameSafe(BoundCam));
				FPlatformMisc::RequestExit(false);
				return;
			}
			const EVisibilityBasedAnimTickOption PrevTickOpt = FPMesh->VisibilityBasedAnimTickOption;
			FPMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			USkeletalMeshComponent* TPMesh = Hero->GetMesh();
			const EVisibilityBasedAnimTickOption PrevTPOpt = TPMesh ? TPMesh->VisibilityBasedAnimTickOption : PrevTickOpt;
			if (TPMesh) TPMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			auto SamplePitch = [&](float PitchDeg, FVector& OutAim, FVector& OutGripFwd)
			{
				PC->SetControlRotation(FRotator(PitchDeg, 0.f, 0.f));
				FMinimalViewInfo ViewInfo;
				Hero->GetFirstPersonCameraComponent()->GetCameraView(0.016f, ViewInfo);
				for (int32 K = 0; K < 30; ++K)
				{
					if (TPMesh) { TPMesh->TickAnimation(0.016f, false); TPMesh->RefreshBoneTransforms(); }
					FPMesh->TickAnimation(0.016f, false);
					FPMesh->RefreshBoneTransforms();
				}
				AimProp->CopyCompleteValue(&OutAim, AimProp->ContainerPtrToValuePtr<void>(FPAnim));
				OutGripFwd = FPMesh->GetSocketTransform(FName("HandGrip_R")).GetUnitAxis(EAxis::Y);
			};
			const double TanHalfH = FMath::Tan(FMath::DegreesToRadians(Hero->GetFirstPersonCameraComponent()->FirstPersonFieldOfView * 0.5f));
			const double TanHalfV = TanHalfH / (16.0 / 9.0);
			FVector BaseGripCam = FVector::ZeroVector;
			for (float P : { 0.f, -30.f, 30.f, 55.f })
			{
				FVector DummyAim, DummyGrip;
				SamplePitch(P, DummyAim, DummyGrip);
				const FTransform CamW = Hero->GetFirstPersonCameraComponent()->GetComponentTransform();
				const FTransform FPW = FPMesh->GetComponentTransform();
				const FVector GripCam = CamW.InverseTransformPositionNoScale(FPMesh->GetSocketTransform(FName("HandGrip_R"), RTS_World).GetLocation());
				if (FMath::IsNearlyZero(P)) BaseGripCam = GripCam;
				if (FVector::Dist(GripCam, BaseGripCam) > 1.5)
				{
					UE_LOG(LogERWFC, Error, TEXT("[Sanctum] Input FAIL FP grip drifted across pitch=%.0f drift=%.2fcm"),
						P, FVector::Dist(GripCam, BaseGripCam));
					FPlatformMisc::RequestExit(false);
					return;
				}
				if (const FSkeletalMeshRenderData* RD = FPMesh->GetSkinnedAsset() ? FPMesh->GetSkinnedAsset()->GetResourceForRendering() : nullptr)
				{
					if (RD->LODRenderData.Num() > 0 && FPMesh->GetSkinWeightBuffer(0))
					{
						TArray<FMatrix44f> RefToLocals;
						FPMesh->GetCurrentRefToLocalMatrices(RefToLocals, 0);
						TArray<FVector3f> SkinnedPos;
						USkinnedMeshComponent::ComputeSkinnedPositions(FPMesh, SkinnedPos, RefToLocals, RD->LODRenderData[0], *FPMesh->GetSkinWeightBuffer(0));
						int32 CenterVerts = 0;
						double MaxArmY = -99.;
						for (int32 VIdx = 0; VIdx < SkinnedPos.Num(); ++VIdx)
						{
							const FVector C = CamW.InverseTransformPositionNoScale(FPW.TransformPosition(FVector(SkinnedPos[VIdx])));
							if (C.X > 1.5)
							{
								const double NX = C.Y / (C.X * TanHalfH);
								const double NY = C.Z / (C.X * TanHalfV);
								if (FMath::Abs(NX) <= 1.0 && NY >= -1.0 && NY <= 1.0)
								{
									MaxArmY = FMath::Max(MaxArmY, NY);
									if (FMath::Abs(NX) < 0.20 && FMath::Abs(NY) < 0.20) ++CenterVerts;
								}
							}
						}
						if (CenterVerts > 0 || MaxArmY > -0.15)
						{
							UE_LOG(LogERWFC, Error, TEXT("[Sanctum] Input FAIL FP viewmodel blocks crosshair pitch=%.0f center=%d maxY=%.2f"),
								P, CenterVerts, MaxArmY);
							FPlatformMisc::RequestExit(false);
							return;
						}
					}
				}
			}
			if (TPMesh) TPMesh->VisibilityBasedAnimTickOption = PrevTPOpt;
			FVector AimDown, AimUp, GripDown, GripUp;
			SamplePitch(-30.f, AimDown, GripDown);
			SamplePitch(30.f, AimUp, GripUp);
			PC->SetControlRotation(FRotator::ZeroRotator);
			if (TPMesh) TPMesh->VisibilityBasedAnimTickOption = PrevTPOpt;
			FPMesh->VisibilityBasedAnimTickOption = PrevTickOpt;
			UE_LOG(LogERWFC, Log, TEXT("[Sanctum] FP aim check AimDownZ=%.1f AimUpZ=%.1f GripDown=(%.2f,%.2f,%.2f) GripUp=(%.2f,%.2f,%.2f)"),
				AimDown.Z, AimUp.Z, GripDown.X, GripDown.Y, GripDown.Z, GripUp.X, GripUp.Y, GripUp.Z);
			if (AimUp.Z <= AimDown.Z + 500.f)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Sanctum] Input FAIL FP Aim Target did not track pitch"));
				FPlatformMisc::RequestExit(false);
				return;
			}
		}
		Key(EKeys::W,true); ++Step; break;
	}
	case 1:
		if (Hero->GetActorLocation().X>-1680 && GM->Stage->Current==0)
		{
			Key(EKeys::W,false);
			Enter(Seal);
			Key(EKeys::F,true);
			++Step;
		}
		break;
	case 2:
		if (GM->Stage->Active!=INDEX_NONE)
		{
			UE_LOG(LogERWFC,Error,TEXT("[Sanctum] Input FAIL distant F triggered trial"));
			FPlatformMisc::RequestExit(false);
			return;
		}
		Key(EKeys::F,false);
		GoToKey(Seal);
		Key(EKeys::F,true);
		++Step;
		break;
	case 3:
		if (GM->Stage->Active!=INDEX_NONE)
		{
			Key(EKeys::F,false);
			Enter(GM->Stage->Active);
			Key(EKeys::LeftMouseButton,true);
			++Step;
		}
		break;
	case 4: case 8:
		if (GM->Stage->Active!=INDEX_NONE)
		{
			const int32 J=GM->Stage->Integrity.IndexOfByPredicate([](int32 N){return N>0;});
			if (J>=0) PC->SetControlRotation((GM->Stage->Cores[J]->GetComponentLocation()-
				Hero->GetFirstPersonCameraComponent()->GetComponentLocation()).Rotation());
		}
		else if (GM->Stage->Run.bReward && Step==4)
		{
			if (PC->IsInputKeyDown(EKeys::F)) Key(EKeys::F,false);
			Key(EKeys::LeftMouseButton,false);
			Key(EKeys::One,true);
			++Step;
		}
		else if (Step==4)
		{
			if (PC->IsInputKeyDown(EKeys::LeftMouseButton)) Key(EKeys::LeftMouseButton,false);
			if (GM->GetRelicDrops().IsEmpty() || !IsValid(GM->GetRelicDrops()[0]))
			{
				UE_LOG(LogERWFC,Error,TEXT("[Sanctum] Input FAIL missing relic drop after seal trial"));
				FPlatformMisc::RequestExit(false);
				return;
			}
			ASanctumRelicDrop* Drop=GM->GetRelicDrops()[0].Get();
			if (!Drop->GetCubeMesh() || !Drop->GetCubeMesh()->IsSimulatingPhysics() || !Drop->GetCubeMesh()->IsGravityEnabled())
			{
				UE_LOG(LogERWFC,Error,TEXT("[Sanctum] Input FAIL relic drop physics/gravity disabled sim=%d grav=%d"),
					Drop->GetCubeMesh() ? Drop->GetCubeMesh()->IsSimulatingPhysics() : 0,
					Drop->GetCubeMesh() ? Drop->GetCubeMesh()->IsGravityEnabled() : 0);
				FPlatformMisc::RequestExit(false);
				return;
			}
			if (!GM->NearRelicDrop(Hero))
			{
				Hero->GetCharacterMovement()->StopMovementImmediately();
				Hero->SetActorLocation(Drop->GetActorLocation()+FVector(0.f,0.f,145.f),
					false,nullptr,ETeleportType::TeleportPhysics);
			}
			else
			{
				Key(EKeys::F,!PC->IsInputKeyDown(EKeys::F));
			}
		}
		else if (GM->Stage->Run.bWon && !GM->IsLayerWon() && Step==8 && GM->Stage->Run.Power==1 && GM->Stage->Run.Seals==1 && GM->Stage->Run.Pressure==2)
		{
			Key(EKeys::LeftMouseButton,false);
			UE_LOG(LogERWFC,Log,TEXT("[Sanctum] Input PASS movement, key, seal, reward, exit hp=%d frames=%d"),GM->Stage->Run.Vigor,Frames);
			FPlatformMisc::RequestExit(false);
			return;
		}
		break;
	case 5:
		if (!GM->Stage->Run.bReward && GM->Stage->Door->GetCollisionEnabled()==ECollisionEnabled::NoCollision)
		{
			Key(EKeys::One,false);
			GoToKey(GM->Stage->Floor.Exit);
			++Step;
		}
		break;
	case 6:
		if (GM->Stage->Current==GM->Stage->Floor.Exit) { Key(EKeys::F,true); ++Step; }
		break;
	case 7:
		if (GM->Stage->Active!=INDEX_NONE)
		{
			Key(EKeys::F,false);
			Enter(GM->Stage->Active);
			Key(EKeys::LeftMouseButton,true);
			++Step;
		}
		break;
	}
	World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this,&UERSmokeDriverSubsystem::TickSanctumInputSmoke,Step,Frames+1));
}

void UERSmokeDriverSubsystem::RunSanctumSmoke()
{
	using namespace ER::Sanctum;
	UWorld* World=GetWorld();
	ASanctumGameMode* GM=World ? World->GetAuthGameMode<ASanctumGameMode>() : nullptr;
	if (!World || !GM || GM->Stage->Floor.Rooms.IsEmpty()) return;
	auto* PC=World->GetFirstPlayerController();
	auto* Hero=PC ? Cast<ASanctumCharacter>(PC->GetPawn()) : nullptr;
	auto* Nav=FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	auto Fail=[](const FString& Reason)
	{
		UE_LOG(LogERWFC,Error,TEXT("[Sanctum] FAIL %s"),*Reason);
		FPlatformMisc::RequestExit(false);
	};
	if (!Hero || !Nav || !GM->Stage->Door || GM->Stage->Door->GetCollisionEnabled()==ECollisionEnabled::NoCollision ||
		GM->Stage->Floor.Locate(Hero->GetActorLocation())!=0)
		return Fail(TEXT("player, entry or nav system"));
	FString CatalogErr;
	if (!FSanctumCatalog::Get().Validate(CatalogErr))
		return Fail(FString::Printf(TEXT("catalog %s"),*CatalogErr));
	UE_LOG(LogERWFC,Log,TEXT("[Sanctum] catalog PASS source=%s"),*FSanctumCatalog::Get().GetSourceSummary());
	int32 Counts[3]={};
	TSet<int32> BridgeLayouts, CryptLayouts, GalleryLayouts, Spirals;
	TSet<int32> Assemblies[int32(EHall::Count)];
	int32 UpperRooms[3]={};
	for (int32 N=1;N<=10000;++N)
	{
		const auto F=Generate(N);
		if (!CheckState(F)) return Fail(FString::Printf(TEXT("plan %d"),N));
		++Counts[(F.Rooms.Num()-7)/2];
		for (const FRoom& Room : F.Rooms)
		{
			const FInterior Interior=PlanInterior(Room.DetailSeed);
			const FRoomAssembly Assembly=PlanAssembly(Room);
			Assemblies[int32(Room.Hall)].Add(Assembly.Turn*4+2*int32(Assembly.Side>0)+int32(Assembly.bSecondCrossing));
			if (Interior!=PlanInterior(Room.DetailSeed)) return Fail(TEXT("interior replay"));
			const int32 Lower=3*Interior.LowerAxis+Interior.LowerLane+1;
			const int32 Upper=3*Interior.UpperAxis+Interior.UpperLane+1;
			switch (Room.Hall)
			{
			case EHall::Hollow:
				BridgeLayouts.Add(Lower*6+Upper+36*int32(Interior.bTwinBridges));
				if (Lower==Upper) return Fail(TEXT("parallel crossings share a lane"));
				break;
			case EHall::Crypt: CryptLayouts.Add(Lower); break;
			case EHall::Abbey: GalleryLayouts.Add(2*Interior.GallerySide+int32(Interior.bCrossGallery)); break;
			case EHall::Towers:
			{
				const FTowerGallery Gallery=PlanTowerGallery(Room);
				++UpperRooms[int32(Gallery.Layout)];
				Spirals.Add(8*Interior.StairSteps+2*Interior.StairTurn+(Interior.StairHand>0));
				break;
			}
			default: break;
			}
		}
	}
	if (BridgeLayouts.Num()<35 || CryptLayouts.Num()!=6 || GalleryLayouts.Num()!=8 || Spirals.Num()!=24)
		return Fail(FString::Printf(TEXT("interior diversity %d/%d/%d/%d"),
			BridgeLayouts.Num(),CryptLayouts.Num(),GalleryLayouts.Num(),Spirals.Num()));
	UE_LOG(LogERWFC,Log,TEXT("[Sanctum] route configurations hollow=%d crypt=%d abbey=%d spiral=%d"),
		BridgeLayouts.Num(),CryptLayouts.Num(),GalleryLayouts.Num(),Spirals.Num());
	for (int32 Count : UpperRooms)
		if (!Count) return Fail(TEXT("missing tower gallery layout"));
	UE_LOG(LogERWFC,Log,TEXT("[Sanctum] tower layouts stair=%d reliquary=%d combined=%d"),UpperRooms[0],UpperRooms[1],UpperRooms[2]);
	for (int32 Hall=0;Hall<int32(EHall::Count);++Hall)
		if (Assemblies[Hall].Num()!=16) return Fail(FString::Printf(TEXT("room family %d missing assembly variants"),Hall));
	UE_LOG(LogERWFC,Log,TEXT("[Sanctum] ten room families, all sixteen transform and layout combinations represented"));
	UE_LOG(LogERWFC,Log,TEXT("[Sanctum] plans 10000 PASS sizes=%d/%d/%d"),Counts[0],Counts[1],Counts[2]);

	int32 Samples=1;
	FParse::Value(FCommandLine::Get(),TEXT("SanctumSamples="),Samples);
	Samples=FMath::Clamp(Samples,1,100);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SanctumSmoke),false,Hero);
	auto Blocked=[&](FVector A,FVector B)
	{
		return World->LineTraceTestByChannel(A,B,ECC_Visibility,Params);
	};
	const int32 Initial=GM->Stage->Floor.Seed;
	for (int32 N=0;N<Samples;++N)
	{
		if (N)
		{
			GM->BuildFloor(int32(uint32(Initial)+N));
		}
		if (!CheckArt(GM->Stage,GM->Stage->Floor)) return Fail(FString::Printf(TEXT("seed %d art batches"),GM->Stage->Floor.Seed));
		const int32 ExpectedMonoliths = ExpectedFloatingMonoliths(GM->Stage->Floor);
		if (!ExpectedMonoliths || GM->Stage->GetMonoliths().Num() != ExpectedMonoliths ||
			CountMonolithMeshes(GM->Stage) != ExpectedMonoliths * 7)
		{
			return Fail(FString::Printf(TEXT("seed %d monoliths expected=%d mains=%d meshes=%d"),
				GM->Stage->Floor.Seed, ExpectedMonoliths, GM->Stage->GetMonoliths().Num(), CountMonolithMeshes(GM->Stage)));
		}
		if (GM->GetDrones().Num()<20) return Fail(FString::Printf(TEXT("seed %d drones=%d"),GM->Stage->Floor.Seed,GM->GetDrones().Num()));
		for (int32 K=0;K<GM->Stage->Floor.Rooms.Num();++K)
		{
			if (GM->Stage->Floor.Rooms[K].Encounter() && (!GM->Stage->TrialKeys.IsValidIndex(K) || !GM->Stage->TrialKeys[K] || !GM->Stage->TrialKeys[K]->IsVisible()))
				return Fail(FString::Printf(TEXT("seed %d room %d missing trial key"),GM->Stage->Floor.Seed,K));
		}
		const auto& Gate=GM->Stage->Floor.Rooms[GM->Stage->Floor.Exit];
		const FVector P=Gate.Center()+FVector(-Gate.Half,0,106);
		const FVector D(250,0,0);
		if (!Blocked(P-D,P+D)) return Fail(TEXT("unlocked too early"));
		for (int32 J=0;J<GM->Stage->Floor.Rooms.Num();++J)
		{
			if (GM->Stage->Floor.Rooms[J].Role!=ERole::Seal) continue;
			GM->Stage->Encounter(J);
			if (GM->Stage->Active!=J || GM->Stage->Integrity.IsEmpty()) return Fail(TEXT("no encounter"));
			GM->Stage->Active=INDEX_NONE;
			if (!GM->Stage->Run.Finish(GM->Stage->Floor,J) || !GM->Stage->Run.Choose(2)) return Fail(TEXT("reward"));
			GM->Stage->SetDoor();
			break;
		}
		if (Blocked(P-D,P+D)) return Fail(TEXT("still locked"));
		Nav->Build();
		ANavigationData* Data=Nav->GetDefaultNavDataInstance(FNavigationSystem::DontCreate);
		if (!Data) return Fail(TEXT("missing nav data"));
		Data->EnsureBuildCompletion();
		auto Reachable=[&](FVector Target)
		{
			FNavLocation Goal;
			if (!Nav->ProjectPointToNavigation(Target,Goal,FVector(70,70,90)) ||
				FMath::Abs(Goal.Location.Z-Target.Z)>75) return false;
			const auto* Path=Nav->FindPathToLocationSynchronously(World,{-1800,0,20},Goal.Location);
			return Path && Path->IsValid() && !Path->IsPartial();
		};
		for (const FIntPoint& E : GM->Stage->Floor.Links)
		{
			const FRoom& A=GM->Stage->Floor.Rooms[E.X];
			const FRoom& B=GM->Stage->Floor.Rooms[E.Y];
			const FVector Axis=(B.Center()-A.Center()).GetSafeNormal();
			const FVector From=A.Center()+Axis*(A.Half-260)+FVector(0,0,100);
			const FVector To=B.Center()-Axis*(B.Half-260)+FVector(0,0,100);
			const FVector Mid=(From+To)*.5;
			if (World->SweepTestByChannel(From,To,FQuat::Identity,ECC_Visibility,FCollisionShape::MakeCapsule(36,96),Params) ||
				!Blocked(Mid,Mid+FVector(0,0,600)) || !Blocked(Mid,Mid-FVector(0,0,200)) ||
				!Reachable(From-FVector(0,0,80)) || !Reachable(To-FVector(0,0,80)))
				return Fail(FString::Printf(TEXT("seed %d door %d-%d"),GM->Stage->Floor.Seed,E.X,E.Y));
		}
		for (int32 RoomIndex=0;RoomIndex<GM->Stage->Floor.Rooms.Num();++RoomIndex)
		{
			const FRoom& R=GM->Stage->Floor.Rooms[RoomIndex];
			const FVector C=R.Center();
			const FInterior Interior=PlanInterior(R.DetailSeed);
			const FRoomAssembly Assembly=PlanAssembly(R);
			auto LocalReach=[&](FVector Point){return Reachable(R.InteriorPoint(Point,Assembly.Turn));};
			if (!Reachable(R.InteriorPoint(SideChapel(R,Assembly.Side)+FVector(80,0,20))))
				return Fail(FString::Printf(TEXT("seed %d room %d side chapel"),GM->Stage->Floor.Seed,RoomIndex));
			if (R.Encounter() && !Reachable(TrialKeyAnchor(R)))
				return Fail(FString::Printf(TEXT("seed %d room %d trial key"),GM->Stage->Floor.Seed,RoomIndex));
			if (R.Hall==EHall::Reservoir)
			{
				const double Offset=Assembly.Side*720.;
				if (!LocalReach({0,Offset,-460}) ||
					!LocalReach({-1060,Offset,-460}) || !LocalReach({1060,Offset,-460}))
					return Fail(FString::Printf(TEXT("seed %d reservoir underpass"),GM->Stage->Floor.Seed));
				for (int32 Side : {-1,1})
				{
					const double Cross=-Side*Assembly.Side*620.;
					if (!LocalReach({Side*1050.,Cross,20}) ||
						(Assembly.bSecondCrossing && !LocalReach({Side*1050.,-Cross,20})))
						return Fail(FString::Printf(TEXT("seed %d reservoir crossing"),GM->Stage->Floor.Seed));
				}
			}
			if (R.Hall==EHall::Archive)
			{
				const double Height=Assembly.StoreySteps*20.;
				if (!LocalReach({0,-1500,Height+20}) || !LocalReach({0,1500,Height+20}) ||
					!LocalReach({Assembly.Side*710.,0,Height+20}) ||
					(Assembly.bSecondCrossing && !LocalReach({-Assembly.Side*710.,0,Height+20})))
					return Fail(FString::Printf(TEXT("seed %d archive galleries"),GM->Stage->Floor.Seed));
			}
			if (R.Hall==EHall::Theatre)
			{
				const bool bSeatsA=LocalReach({700,2435,500});
				const bool bSeatsB=LocalReach({700,-2435,500});
				const bool bRearA=LocalReach({Assembly.Side*2490.,0,500});
				const bool bRearB=!Assembly.bSecondCrossing || LocalReach({-Assembly.Side*2490.,0,500});
				if (!(bSeatsA && bSeatsB && bRearA && bRearB))
					return Fail(FString::Printf(TEXT("seed %d theatre aisles %d/%d backstage %d/%d"),GM->Stage->Floor.Seed,bSeatsA,bSeatsB,bRearA,bRearB));
			}
			if (R.Hall==EHall::Garden && !Reachable(R.InteriorPoint({0,Assembly.Side*2050.,380})))
				return Fail(FString::Printf(TEXT("seed %d garden terrace"),GM->Stage->Floor.Seed));
			for (int32 X : {-1,1}) for (int32 Y : {-1,1})
			{
				const FVector At=C+FVector(X*950.,Y*950.,175);
				if (!Blocked(At,At+FVector(0,0,9000)) || !Blocked(At,At-FVector(0,0,1000)))
					return Fail(TEXT("missing shell"));
			}
			if (R.Hall==EHall::Hollow || R.Hall==EHall::Crypt)
			{
				for (int32 End : {-1,1})
				{
					if (!Reachable(R.InteriorPoint({End*250.,Interior.LowerLane*650.,-460},Interior.LowerAxis)) ||
						!Reachable(R.InteriorPoint({End*690.,Interior.LowerLane*650.,-270},Interior.LowerAxis)))
						return Fail(FString::Printf(TEXT("seed %d sunken floor and stairs"),GM->Stage->Floor.Seed));
				}
			}
			if (R.Hall==EHall::Hollow &&
				(!Reachable(R.InteriorPoint({0,Interior.UpperLane*650.,620},Interior.UpperAxis)) ||
				(Interior.bTwinBridges && !Reachable(R.InteriorPoint({0,-Interior.UpperLane*650.,620},Interior.UpperAxis)))))
				return Fail(FString::Printf(TEXT("seed %d upper bridges"),GM->Stage->Floor.Seed));
			if (R.Hall==EHall::Abbey)
			{
				if (!Reachable(R.InteriorPoint({2200,0,740},Interior.GallerySide)) ||
					(Interior.bCrossGallery && !Reachable(R.InteriorPoint({1430,0,740},Interior.GallerySide))))
					return Fail(FString::Printf(TEXT("seed %d abbey gallery"),GM->Stage->Floor.Seed));
			}
			if (R.Hall==EHall::Towers)
			{
				for (int32 J=5;J<Interior.StairSteps;J+=6)
				{
					const FVector Step=R.InteriorPoint(StairPoint(Interior,J)+FVector(0,0,20));
					if (!Reachable(Step))
						return Fail(FString::Printf(TEXT("seed %d spiral step %d of %d"),GM->Stage->Floor.Seed,J,Interior.StairSteps));
				}
				const FVector End=StairPoint(Interior,Interior.StairSteps-1);
				const FVector Axis=End.GetSafeNormal2D();
				const FVector Forward=FVector::CrossProduct(FVector::UpVector,Axis)*Interior.StairHand;
				if (!Reachable(R.InteriorPoint(Axis*840+Forward*145+FVector(0,0,End.Z+20))))
					return Fail(FString::Printf(TEXT("seed %d lighthouse landing"),GM->Stage->Floor.Seed));
				const FTowerGallery Gallery=PlanTowerGallery(R);
				const double Z=Gallery.Height;
				auto GalleryReach=[&](FVector Local){return Reachable(Gallery.Point(R,Local));};
				if (!GalleryReach({1080,145,Z+20}) ||
					!GalleryReach(Gallery.HasBend() ? FVector(1880,-608,Z+20) : FVector(1500,145,Z+20)) ||
					!GalleryReach({2370,0,Z+20}))
					return Fail(FString::Printf(TEXT("seed %d tower gallery %d"),GM->Stage->Floor.Seed,int32(Gallery.Layout)));
				if (Gallery.HasStair() && (!GalleryReach({2210,850,Z*.77}) ||
					!GalleryReach({2410,1520,Z*.5+20}) || !GalleryReach({2610,850,Z*.23+20})))
					return Fail(FString::Printf(TEXT("seed %d tower return stair"),GM->Stage->Floor.Seed));
				if (Gallery.HasStair())
				{
					const FVector Bottom=Gallery.Point(R,{2610,300,20});
					const FVector Balcony=Gallery.Point(R,{2370,0,Z+20});
					FNavLocation Start,EndPoint;
					if (!Nav->ProjectPointToNavigation(Bottom,Start,{80,80,95}) ||
						!Nav->ProjectPointToNavigation(Balcony,EndPoint,{80,80,95}))
						return Fail(FString::Printf(TEXT("seed %d return stair thresholds room %d"),GM->Stage->Floor.Seed,RoomIndex));
					const auto* Path=Nav->FindPathToLocationSynchronously(World,Start.Location,EndPoint.Location);
					if (!Path || !Path->IsValid() || Path->IsPartial() || Path->GetPathLength()>4900)
						return Fail(FString::Printf(TEXT("seed %d room %d return stair length %.0f partial=%d"),
							GM->Stage->Floor.Seed,RoomIndex,Path ? Path->GetPathLength() : -1.,Path ? Path->IsPartial() : 1));
				}
				if (Gallery.HasReliquary())
				{
					const FVector Collect=Gallery.Point(R,{2290,Gallery.ChamberEntry()-595,Z+103});
					if (!Reachable(Collect-FVector(0,0,83)) || !GM->Stage->Relics[RoomIndex] ||
						!Blocked(Collect,Collect+FVector(0,0,610)))
						return Fail(FString::Printf(TEXT("seed %d tower reliquary"),GM->Stage->Floor.Seed));
					GM->Stage->Current=RoomIndex;
					const FVector Before=Hero->GetActorLocation();
					Hero->SetActorLocation(Collect,false,nullptr,ETeleportType::TeleportPhysics);
					if (!GM->Stage->TakeRelic(Hero) || GM->Stage->TakeRelic(Hero) || GM->Stage->Relics[RoomIndex]->IsVisible())
						return Fail(FString::Printf(TEXT("seed %d relic collection"),GM->Stage->Floor.Seed));
					Hero->SetActorLocation(Before,false,nullptr,ETeleportType::TeleportPhysics);
					GM->Stage->Current=INDEX_NONE;
				}
			}
		}
		if (!GM->Stage->Run.Finish(GM->Stage->Floor,GM->Stage->Floor.Exit) || !GM->Stage->Run.bWon) return Fail(TEXT("exit"));
	}
	UE_LOG(LogERWFC,Log,TEXT("[Sanctum] PASS rooms=%d real floors=%d seals, door, capsule, Recast, lower and upper landings"),GM->Stage->Floor.Rooms.Num(),Samples);
	FPlatformMisc::RequestExit(false);
}
#endif
