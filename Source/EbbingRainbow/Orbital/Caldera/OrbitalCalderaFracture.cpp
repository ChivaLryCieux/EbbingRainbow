#include "Orbital/Caldera/OrbitalCalderaFracture.h"
#include "Orbital/Caldera/OrbitalCalderaChapel.h"
#include "Orbital/Mode/OrbitalAudio.h"
#include "Orbital/Player/OrbitalCharacter.h"
#include "Orbital/World/OrbitalEditableActors.h"
#include "Orbital/Framework/OrbitalMovementComponent.h"
#include "Orbital/Player/OrbitalSeismicBomb.h"
#include "Orbital/World/OrbitalTerrain.h"
#include "Orbital/World/OrbitalTerrainMesh.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERLog.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	USceneComponent* MakeSubRoot(AActor* Owner, USceneComponent& Parent, const TCHAR* Name)
	{
		auto* Root = NewObject<USceneComponent>(Owner, Name, RF_Transient);
		Root->SetMobility(EComponentMobility::Movable);
		Root->SetupAttachment(&Parent);
		Root->RegisterComponent();
		return Root;
	}

	void CollectTaggedSolids(USceneComponent* Root, TArray<TObjectPtr<UPrimitiveComponent>>& Out)
	{
		if (!Root) return;
		TArray<USceneComponent*> All;
		Root->GetChildrenComponents(true, All);
		for (USceneComponent* Comp : All)
		{
			if (auto* Prim = Cast<UPrimitiveComponent>(Comp))
			{
				if (Prim->ComponentHasTag(OrbitalCalderaRift::SolidTag))
				{
					Out.Add(Prim);
				}
			}
		}
	}

	float EaseOutCubic(float T)
	{
		const float Inv = 1.0f - FMath::Clamp(T, 0.0f, 1.0f);
		return 1.0f - Inv * Inv * Inv;
	}
}

void UOrbitalCalderaFractureComponent::Initialize(USceneComponent& PlanetRoot, const FOrbitalTerrain& Terrain, float InRadiusCm,
	int32 InSteps, const AOrbitalPlanetActor& Settings)
{
	AActor* Owner = PlanetRoot.GetOwner();
	if (!Owner) return;

	RadiusCm = InRadiusCm;
	VentSurfaceRadiusCm = RadiusCm + Terrain.Offset(OrbitalCalderaRift::VentDir);

	IntactRoot = MakeSubRoot(Owner, PlanetRoot, TEXT("CalderaIntactRoot"));
	DetonationFXRoot = MakeSubRoot(Owner, PlanetRoot, TEXT("CalderaDetonationFXRoot"));
	ShatteredRoot = MakeSubRoot(Owner, PlanetRoot, TEXT("CalderaShatteredRoot"));
	Shell0Root = MakeSubRoot(Owner, *ShatteredRoot, TEXT("CalderaShell0Root"));
	Shell1Root = MakeSubRoot(Owner, *ShatteredRoot, TEXT("CalderaShell1Root"));
	Shell2Root = MakeSubRoot(Owner, *ShatteredRoot, TEXT("CalderaShell2Root"));
	CoreRoot = MakeSubRoot(Owner, *ShatteredRoot, TEXT("CalderaCoreRoot"));
	DebrisRoot = MakeSubRoot(Owner, *ShatteredRoot, TEXT("CalderaDebrisRoot"));

	// 1. Intact volcanic surface with borehole.
	IntactSurfaceMesh = NewObject<UOrbitalTerrainMesh>(Owner, TEXT("CalderaIntactSurface"), RF_Transient);
	IntactSurfaceMesh->ComponentTags.Add(TEXT("CalderaRift"));
	IntactSurfaceMesh->ComponentTags.Add(OrbitalCalderaRift::IntactTag);
	IntactSurfaceMesh->ComponentTags.Add(OrbitalCalderaRift::SolidTag);
	IntactSurfaceMesh->SetMobility(EComponentMobility::Movable);
	IntactSurfaceMesh->SetupAttachment(IntactRoot);
	IntactSurfaceMesh->SetRelativeLocation(FVector::ZeroVector);
	IntactSurfaceMesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	IntactSurfaceMesh->SetCanEverAffectNavigation(false);
	IntactSurfaceMesh->SetGenerateOverlapEvents(false);
	IntactSurfaceMesh->SetCastShadow(true);
	OrbitalCalderaRift::BuildIntactSurface(Terrain, *IntactSurfaceMesh, RadiusCm, InSteps);
	IntactSurfaceMesh->RegisterComponent();
	Settings.ApplyCalderaPalette(Cast<UMaterialInstanceDynamic>(IntactSurfaceMesh->GetMaterial(0)));

	UMaterialInstanceDynamic* GlowPtr = nullptr;
	OrbitalCalderaRift::BuildIntactVentDetails(*IntactRoot, Terrain, RadiusCm, false, &GlowPtr);
	VentGlowMID = GlowPtr;

	// 2. Detonation crack web + blast flash + shockwave ring.
	UMaterialInstanceDynamic* CrackPtr = nullptr;
	OrbitalCalderaRift::BuildCrackWeb(Terrain, *DetonationFXRoot, RadiusCm, false, CrackPtr);
	CrackWebMID = CrackPtr;

	UMaterialInterface* GlowBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow"));
	if (UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
	{
		BlastFlashMesh = NewObject<UStaticMeshComponent>(Owner, TEXT("CalderaBlastFlash"), RF_Transient);
		BlastFlashMesh->SetupAttachment(DetonationFXRoot);
		BlastFlashMesh->SetMobility(EComponentMobility::Movable);
		BlastFlashMesh->SetStaticMesh(Sphere);
		BlastFlashMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		BlastFlashMesh->SetCanEverAffectNavigation(false);
		BlastFlashMesh->SetGenerateOverlapEvents(false);
		BlastFlashMesh->SetCastShadow(false);
		BlastFlashMesh->SetRelativeLocation(OrbitalCalderaRift::VentDir * (VentSurfaceRadiusCm * 0.92f));
		if (GlowBase)
		{
			BlastFlashMID = UMaterialInstanceDynamic::Create(GlowBase, Owner);
			BlastFlashMID->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(1.0f, 0.72f, 0.25f));
			BlastFlashMID->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(1.0f, 0.28f, 0.04f));
			BlastFlashMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 0.0f);
			BlastFlashMID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.8f);
			BlastFlashMesh->SetMaterial(0, BlastFlashMID);
		}
		BlastFlashMesh->SetVisibility(false, true);
		BlastFlashMesh->RegisterComponent();
	}

	if (UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")))
	{
		ShockwaveRingMesh = NewObject<UStaticMeshComponent>(Owner, TEXT("CalderaShockwaveRing"), RF_Transient);
		ShockwaveRingMesh->SetupAttachment(DetonationFXRoot);
		ShockwaveRingMesh->SetMobility(EComponentMobility::Movable);
		ShockwaveRingMesh->SetStaticMesh(Cyl);
		ShockwaveRingMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		ShockwaveRingMesh->SetCanEverAffectNavigation(false);
		ShockwaveRingMesh->SetGenerateOverlapEvents(false);
		ShockwaveRingMesh->SetCastShadow(false);
		const FQuat VentRot = FRotationMatrix::MakeFromZX(OrbitalCalderaRift::VentDir, FVector::ForwardVector).ToQuat();
		ShockwaveRingMesh->SetRelativeLocationAndRotation(OrbitalCalderaRift::VentDir * VentSurfaceRadiusCm, VentRot);
		if (GlowBase)
		{
			ShockwaveRingMID = UMaterialInstanceDynamic::Create(GlowBase, Owner);
			ShockwaveRingMID->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(1.0f, 0.56f, 0.14f));
			ShockwaveRingMID->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(0.85f, 0.22f, 0.02f));
			ShockwaveRingMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 0.0f);
			ShockwaveRingMID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.6f);
			ShockwaveRingMesh->SetMaterial(0, ShockwaveRingMID);
		}
		ShockwaveRingMesh->SetVisibility(false, true);
		ShockwaveRingMesh->RegisterComponent();
	}

	// 3. Four-layer shattered geometry (pre-built, hidden & non-colliding while intact).
	TArray<UOrbitalTerrainMesh*> RawShell0;
	OrbitalCalderaRift::BuildShell0Plates(Terrain, *Shell0Root, RadiusCm, InSteps, false, false, RawShell0, Shell0AnimData);
	Shell0Plates.Reset();
	for (UOrbitalTerrainMesh* M : RawShell0) Shell0Plates.Add(M);
	if (!RawShell0.IsEmpty()) Settings.ApplyCalderaPalette(Cast<UMaterialInstanceDynamic>(RawShell0[0]->GetMaterial(0)));

	TArray<UOrbitalTerrainMesh*> RawShell1;
	TArray<UMaterialInstanceDynamic*> RawM1;
	OrbitalCalderaRift::BuildInnerShellClusters(1, *Shell1Root, RadiusCm, false, RawShell1, Shell1ClusterDirs, &RawM1);
	Shell1Clusters.Reset();
	for (UOrbitalTerrainMesh* M : RawShell1) Shell1Clusters.Add(M);
	Shell1MIDs.Reset();
	for (UMaterialInstanceDynamic* MID : RawM1) Shell1MIDs.Add(MID);

	TArray<UOrbitalTerrainMesh*> RawShell2;
	TArray<UMaterialInstanceDynamic*> RawM2;
	OrbitalCalderaRift::BuildInnerShellClusters(2, *Shell2Root, RadiusCm, false, RawShell2, Shell2ClusterDirs, &RawM2);
	Shell2Clusters.Reset();
	for (UOrbitalTerrainMesh* M : RawShell2) Shell2Clusters.Add(M);
	Shell2MIDs.Reset();
	for (UMaterialInstanceDynamic* MID : RawM2) Shell2MIDs.Add(MID);

	OrbitalCalderaRift::BuildShatteredCoreAndDebris(*CoreRoot, *DebrisRoot, RadiusCm, false);

	IntactColliders.Reset();
	CollectTaggedSolids(IntactRoot, IntactColliders);
	ShatteredColliders.Reset();
	CollectTaggedSolids(ShatteredRoot, ShatteredColliders);

	// Keep a single actor through detonation. Its collision follows the active
	// support and never belongs to either list of disposable shell colliders.
	if (!Settings.IsTemplate())
	{
		TArray<AActor*> Children;
		Settings.GetAttachedActors(Children);
		for (AActor* Child : Children)
		{
			if (auto* Chapel = Cast<AOrbitalCalderaChapel>(Child))
			{
				Chapel->BindToCrust(*IntactSurfaceMesh);
				Chapels.Add(Chapel);
			}
		}
	}
	ResetToIntact();
	UE_LOG(LogERWFC, Log, TEXT("[Orbital] Caldera fracture initialized: intact=%d shell0=%d shell1=%d shell2=%d solids=%d"),
		IntactColliders.Num(), Shell0Plates.Num(), Shell1Clusters.Num(), Shell2Clusters.Num(), ShatteredColliders.Num());
}

void UOrbitalCalderaFractureComponent::MountChapels(bool bShattered)
{
	for (const auto& Chapel : Chapels)
		if (Chapel.IsValid()) Chapel->SetShattered(bShattered);
}

void UOrbitalCalderaFractureComponent::SetSubtreeVisibility(USceneComponent* Root, bool bInVisible)
{
	if (!Root) return;
	Root->SetVisibility(bInVisible, true);
}

void UOrbitalCalderaFractureComponent::SetColliderListEnabled(const TArray<TObjectPtr<UPrimitiveComponent>>& List, bool bEnabled)
{
	const FName Profile = bEnabled ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName;
	for (UPrimitiveComponent* Prim : List)
	{
		if (Prim)
		{
			Prim->SetCollisionProfileName(Profile);
		}
	}
}

FTransform UOrbitalCalderaFractureComponent::GetVentLocalFrame() const
{
	const double Unit = double(RadiusCm) / OrbitalCalderaRift::ReferenceRadius;
	return FTransform(
		FRotationMatrix::MakeFromZX(OrbitalCalderaRift::VentDir, FVector::ForwardVector).ToQuat(),
		OrbitalCalderaRift::VentDir * double(VentSurfaceRadiusCm),
		FVector(Unit));
}

FVector UOrbitalCalderaFractureComponent::GetVentWorldDir() const
{
	const USceneComponent* Parent = GetAttachParent();
	const FTransform ParentT = Parent ? Parent->GetComponentTransform() : GetComponentTransform();
	return ParentT.TransformVectorNoScale(OrbitalCalderaRift::VentDir).GetSafeNormal();
}

FVector UOrbitalCalderaFractureComponent::GetVentMouthWorldLocation() const
{
	const USceneComponent* Parent = GetAttachParent();
	const FTransform ParentT = Parent ? Parent->GetComponentTransform() : GetComponentTransform();
	return ParentT.TransformPosition(OrbitalCalderaRift::VentDir * double(VentSurfaceRadiusCm));
}

FVector UOrbitalCalderaFractureComponent::GetVentPocketWorldLocation() const
{
	const USceneComponent* Parent = GetAttachParent();
	const FTransform ParentT = Parent ? Parent->GetComponentTransform() : GetComponentTransform();
	const double Unit = double(RadiusCm) / OrbitalCalderaRift::ReferenceRadius;
	const double PocketR = double(VentSurfaceRadiusCm) - (OrbitalCalderaRift::VentDepthM - 2.0) * Unit;
	return ParentT.TransformPosition(OrbitalCalderaRift::VentDir * PocketR);
}

bool UOrbitalCalderaFractureComponent::TryLatchBomb(const FVector& BombWorldLoc, FVector& OutPocketWorldLoc) const
{
	if (State != ECalderaFractureState::Intact) return false;
	const USceneComponent* Parent = GetAttachParent();
	const FTransform ParentT = Parent ? Parent->GetComponentTransform() : GetComponentTransform();
	const FTransform VentToWorld = GetVentLocalFrame() * ParentT;
	const FVector P = VentToWorld.InverseTransformPosition(BombWorldLoc);
	const double DepthM = -P.Z;
	if (P.Size2D() <= OrbitalCalderaRift::VentLatchRadiusM
		&& DepthM >= OrbitalCalderaRift::VentLatchDepthM
		&& DepthM <= OrbitalCalderaRift::VentDepthM + 8.0)
	{
		OutPocketWorldLoc = GetVentPocketWorldLocation();
		return true;
	}
	return false;
}

bool UOrbitalCalderaFractureComponent::IsNearVentForPrompt(const FVector& WorldLoc) const
{
	if (State != ECalderaFractureState::Intact) return false;
	const double Unit = double(RadiusCm) / OrbitalCalderaRift::ReferenceRadius;
	const double PromptRadiusCm = 48.0 * Unit;
	return FVector::DistSquared(WorldLoc, GetVentMouthWorldLocation()) <= PromptRadiusCm * PromptRadiusCm;
}

float UOrbitalCalderaFractureComponent::GetStateProgress() const
{
	switch (State)
	{
	case ECalderaFractureState::Detonating:
		return FMath::Clamp(StateTime / DetonatingDuration, 0.0f, 1.0f);
	case ECalderaFractureState::Shattering:
		return FMath::Clamp(StateTime / ShatteringDuration, 0.0f, 1.0f);
	case ECalderaFractureState::Shattered:
		return 1.0f;
	default:
		return 0.0f;
	}
}

void UOrbitalCalderaFractureComponent::TriggerDetonation(AOrbitalSeismicBomb* SourceBomb, bool bInstant)
{
	if (bInstant)
	{
		if (LatchedBomb.IsValid())
		{
			LatchedBomb->Destroy();
			LatchedBomb.Reset();
		}
		if (SourceBomb) SourceBomb->Destroy();
		FinalizeShattered();
		return;
	}

	if (State != ECalderaFractureState::Intact) return;
	LatchedBomb = SourceBomb;
	State = ECalderaFractureState::Detonating;
	StateTime = 0.0f;
	RumbleCooldown = 0.0f;
	SetSubtreeVisibility(DetonationFXRoot, true);
	if (BlastFlashMesh) BlastFlashMesh->SetVisibility(false, true);
	if (ShockwaveRingMesh) ShockwaveRingMesh->SetVisibility(false, true);
	if (UOrbitalAudioSubsystem* Audio = UOrbitalAudioSubsystem::Get(this))
	{
		Audio->PlaySeismicRumble();
	}
	UE_LOG(LogERWFC, Log, TEXT("[Orbital] Caldera borehole bomb latched -> Detonating"));
}

void UOrbitalCalderaFractureComponent::BeginShattering(AOrbitalCharacter* Hero)
{
	if (LatchedBomb.IsValid())
	{
		LatchedBomb->Destroy();
		LatchedBomb.Reset();
	}

	State = ECalderaFractureState::Shattering;
	StateTime = 0.0f;
	MountChapels(true);

	SetSubtreeVisibility(IntactRoot, false);
	SetColliderListEnabled(IntactColliders, false);

	SetSubtreeVisibility(ShatteredRoot, true);
	SetColliderListEnabled(ShatteredColliders, false);
	for (int32 I = 0; I < Shell0Plates.Num(); ++I)
	{
		if (Shell0Plates[I])
		{
			Shell0Plates[I]->SetVisibility(true, false);
			Shell0Plates[I]->SetRelativeTransform(FTransform::Identity);
		}
	}

	SetSubtreeVisibility(DetonationFXRoot, true);
	if (BlastFlashMesh) BlastFlashMesh->SetVisibility(true, true);
	if (ShockwaveRingMesh) ShockwaveRingMesh->SetVisibility(true, true);

	if (UOrbitalAudioSubsystem* Audio = UOrbitalAudioSubsystem::Get(this))
	{
		Audio->PlayPlanetaryDetonation();
	}

	// Safe radial blast pushback so a player near the borehole lifts off with a front-row view.
	if (Hero)
	{
		const double Unit = double(RadiusCm) / OrbitalCalderaRift::ReferenceRadius;
		const FVector VentWorld = GetVentMouthWorldLocation();
		const FVector VentUp = GetVentWorldDir();
		if (FVector::Dist(Hero->GetActorLocation(), VentWorld) <= 120.0 * Unit)
		{
			if (UOrbitalMovementComponent* Move = Hero->GetOrbitalMovement())
			{
				const FVector PushDir = ((Hero->GetActorLocation() - VentWorld).GetSafeNormal(1e-4, VentUp) + VentUp * 1.4).GetSafeNormal();
				if (Move->IsMovingOnGround())
				{
					Move->SetMovementMode(MOVE_Falling);
				}
				Move->Velocity += PushDir * 1500.f;
			}
		}
	}

	UE_LOG(LogERWFC, Log, TEXT("[Orbital] Caldera detonation -> Shattering"));
}

void UOrbitalCalderaFractureComponent::FinalizeShattered()
{
	State = ECalderaFractureState::Shattered;
	StateTime = ShatteringDuration;
	MountChapels(true);

	SetSubtreeVisibility(IntactRoot, false);
	SetColliderListEnabled(IntactColliders, false);

	SetSubtreeVisibility(DetonationFXRoot, false);
	if (CrackWebMID) CrackWebMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 0.0f);
	if (BlastFlashMID) BlastFlashMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 0.0f);
	if (ShockwaveRingMID) ShockwaveRingMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 0.0f);

	SetSubtreeVisibility(ShatteredRoot, true);
	for (int32 I = 0; I < Shell0Plates.Num() && I < Shell0AnimData.Num(); ++I)
	{
		UOrbitalTerrainMesh* Plate = Shell0Plates[I];
		if (!Plate) continue;
		if (Shell0AnimData[I].bIsBreachPlug)
		{
			Plate->SetVisibility(false, false);
			Plate->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		}
		else
		{
			Plate->SetVisibility(true, false);
			Plate->SetRelativeTransform(
				OrbitalCalderaRift::ComputeShell0PlateTransform(Shell0AnimData[I], RadiusCm, 1.0f),
				false, nullptr, ETeleportType::TeleportPhysics);
		}
	}
	for (UOrbitalTerrainMesh* C : Shell1Clusters)
	{
		if (C) C->SetRelativeTransform(FTransform::Identity, false, nullptr, ETeleportType::TeleportPhysics);
	}
	for (UOrbitalTerrainMesh* C : Shell2Clusters)
	{
		if (C) C->SetRelativeTransform(FTransform::Identity, false, nullptr, ETeleportType::TeleportPhysics);
	}
	if (DebrisRoot) DebrisRoot->SetRelativeTransform(FTransform::Identity, false, nullptr, ETeleportType::TeleportPhysics);
	for (UMaterialInstanceDynamic* M : Shell1MIDs) if (M) M->SetScalarParameterValue(TEXT("VeinStrength"), 0.72f);
	for (UMaterialInstanceDynamic* M : Shell2MIDs) if (M) M->SetScalarParameterValue(TEXT("VeinStrength"), 0.95f);

	SetColliderListEnabled(ShatteredColliders, true);
	UE_LOG(LogERWFC, Log, TEXT("[Orbital] Caldera -> Shattered (4 layers active, %d solid colliders)"), ShatteredColliders.Num());
}

void UOrbitalCalderaFractureComponent::ResetToIntact()
{
	if (LatchedBomb.IsValid())
	{
		LatchedBomb->Destroy();
		LatchedBomb.Reset();
	}

	State = ECalderaFractureState::Intact;
	StateTime = 0.0f;
	MountChapels(false);

	SetSubtreeVisibility(ShatteredRoot, false);
	SetColliderListEnabled(ShatteredColliders, false);

	SetSubtreeVisibility(DetonationFXRoot, false);
	if (CrackWebMID) CrackWebMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 0.0f);
	if (BlastFlashMesh) BlastFlashMesh->SetVisibility(false, true);
	if (ShockwaveRingMesh) ShockwaveRingMesh->SetVisibility(false, true);
	if (VentGlowMID) VentGlowMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 5.5f);

	SetSubtreeVisibility(IntactRoot, true);
	SetColliderListEnabled(IntactColliders, true);
}

void UOrbitalCalderaFractureComponent::ApplyDetonatingVisuals(float Alpha, AOrbitalCharacter* Hero, float DeltaSeconds)
{
	const float Pulse = 0.5f + 0.5f * FMath::Sin(StateTime * (12.0f + 28.0f * Alpha));
	if (CrackWebMID)
	{
		CrackWebMID->SetScalarParameterValue(TEXT("EmissiveStrength"), FMath::Lerp(0.4f, 14.0f, Alpha * Alpha) * (0.75f + 0.25f * Pulse));
	}
	if (VentGlowMID)
	{
		VentGlowMID->SetScalarParameterValue(TEXT("EmissiveStrength"), FMath::Lerp(5.5f, 22.0f, Alpha) * (0.8f + 0.2f * Pulse));
	}
	RumbleCooldown -= DeltaSeconds;
	if (RumbleCooldown <= 0.0f)
	{
		RumbleCooldown = 0.55f;
		if (UOrbitalAudioSubsystem* Audio = UOrbitalAudioSubsystem::Get(this))
		{
			Audio->PlaySeismicRumble();
		}
	}
	if (Hero)
	{
		const double Unit = double(RadiusCm) / OrbitalCalderaRift::ReferenceRadius;
		if (FVector::Dist(Hero->GetActorLocation(), GetVentMouthWorldLocation()) <= 350.0 * Unit)
		{
			const float Jitter = 0.14f * Alpha * FMath::Sin(StateTime * 47.0f);
			Hero->ApplyLookDelta(Jitter * 0.4f, Jitter, 0.0f);
		}
	}
}

void UOrbitalCalderaFractureComponent::ApplyShatteringVisuals(float Alpha)
{
	const double Unit = double(RadiusCm) / OrbitalCalderaRift::ReferenceRadius;
	const float Ease = EaseOutCubic(Alpha);

	for (int32 I = 0; I < Shell0Plates.Num() && I < Shell0AnimData.Num(); ++I)
	{
		if (UOrbitalTerrainMesh* Plate = Shell0Plates[I])
		{
			Plate->SetRelativeTransform(
				OrbitalCalderaRift::ComputeShell0PlateTransform(Shell0AnimData[I], RadiusCm, Alpha),
				false, nullptr, ETeleportType::None);
		}
	}

	const float S1 = FMath::Lerp(0.90f, 1.0f, Ease);
	for (int32 I = 0; I < Shell1Clusters.Num(); ++I)
	{
		if (UOrbitalTerrainMesh* Cluster = Shell1Clusters[I])
		{
			const FVector Dir = Shell1ClusterDirs.IsValidIndex(I) ? Shell1ClusterDirs[I] : FVector::UpVector;
			const FVector Offset = Dir * (-8.0 * Unit * (1.0 - double(Ease)));
			Cluster->SetRelativeTransform(FTransform(FQuat::Identity, Offset, FVector(S1)), false, nullptr, ETeleportType::None);
		}
	}
	const float S2 = FMath::Lerp(0.92f, 1.0f, Ease);
	for (int32 I = 0; I < Shell2Clusters.Num(); ++I)
	{
		if (UOrbitalTerrainMesh* Cluster = Shell2Clusters[I])
		{
			Cluster->SetRelativeTransform(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(S2)), false, nullptr, ETeleportType::None);
		}
	}
	if (DebrisRoot)
	{
		const float SD = FMath::Lerp(0.78f, 1.0f, Ease);
		DebrisRoot->SetRelativeScale3D(FVector(SD));
	}

	for (UMaterialInstanceDynamic* M : Shell1MIDs)
	{
		if (M) M->SetScalarParameterValue(TEXT("VeinStrength"), FMath::Lerp(1.8f, 0.72f, Alpha));
	}
	for (UMaterialInstanceDynamic* M : Shell2MIDs)
	{
		if (M) M->SetScalarParameterValue(TEXT("VeinStrength"), FMath::Lerp(2.0f, 0.95f, Alpha));
	}

	if (CrackWebMID)
	{
		const float CrackT = FMath::Clamp(StateTime / 0.9f, 0.0f, 1.0f);
		CrackWebMID->SetScalarParameterValue(TEXT("EmissiveStrength"), FMath::Lerp(14.0f, 0.0f, CrackT));
	}

	if (BlastFlashMesh && BlastFlashMID)
	{
		if (StateTime <= 1.35f)
		{
			const float FT = FMath::Clamp(StateTime / 1.35f, 0.0f, 1.0f);
			const float FlashRadiusCm = float(FMath::Lerp(16.0, 340.0, double(EaseOutCubic(FT))) * Unit);
			BlastFlashMesh->SetRelativeScale3D(FVector(FlashRadiusCm / 50.0f));
			BlastFlashMID->SetScalarParameterValue(TEXT("EmissiveStrength"), FMath::Lerp(18.0f, 0.0f, FT));
		}
		else
		{
			BlastFlashMesh->SetVisibility(false, true);
		}
	}

	if (ShockwaveRingMesh && ShockwaveRingMID)
	{
		if (StateTime <= 1.6f)
		{
			const float RT = FMath::Clamp(StateTime / 1.6f, 0.0f, 1.0f);
			const float RingRadiusCm = float(FMath::Lerp(12.0, 420.0, double(EaseOutCubic(RT))) * Unit);
			const float HeightCm = float(FMath::Lerp(18.0, 2.5, double(RT)) * Unit);
			ShockwaveRingMesh->SetRelativeScale3D(FVector(RingRadiusCm / 50.0f, RingRadiusCm / 50.0f, HeightCm / 100.0f));
			ShockwaveRingMID->SetScalarParameterValue(TEXT("EmissiveStrength"), FMath::Lerp(12.0f, 0.0f, RT));
		}
		else
		{
			ShockwaveRingMesh->SetVisibility(false, true);
		}
	}
}

void UOrbitalCalderaFractureComponent::Update(double DeltaSeconds, AOrbitalCharacter* Hero)
{
	if (DeltaSeconds <= 1e-6)
	{
		if (State == ECalderaFractureState::Intact && VentGlowMID)
		{
			// Subtle idle pulse is driven only when advancing time.
		}
		return;
	}

	const float Dt = float(DeltaSeconds);
	if (State == ECalderaFractureState::Detonating)
	{
		StateTime += Dt;
		if (StateTime >= DetonatingDuration)
		{
			BeginShattering(Hero);
		}
		else
		{
			ApplyDetonatingVisuals(StateTime / DetonatingDuration, Hero, Dt);
		}
	}
	else if (State == ECalderaFractureState::Shattering)
	{
		StateTime += Dt;
		if (StateTime >= ShatteringDuration)
		{
			FinalizeShattered();
		}
		else
		{
			ApplyShatteringVisuals(StateTime / ShatteringDuration);
		}
	}
}
