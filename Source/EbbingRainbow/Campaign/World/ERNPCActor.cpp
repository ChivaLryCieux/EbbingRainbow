#include "Campaign/World/ERNPCActor.h"
#include "Campaign/World/ERDialogueSubsystem.h"
#include "Campaign/World/ERWorldRegistrySubsystem.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERAssetCatalog.h"
#include "Core/ERLog.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

AERNPCActor::AERNPCActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	SetCanBeDamaged(false);

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	RootComponent = RootScene;
	RootScene->SetMobility(EComponentMobility::Movable);

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
	BodyMesh->SetupAttachment(RootScene);
	BodyMesh->SetMobility(EComponentMobility::Movable);
	BodyMesh->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	BodyMesh->SetCanEverAffectNavigation(false);
	BodyMesh->SetCastShadow(true);
}

void AERNPCActor::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	if (!IsTemplate())
	{
		ApplyVisuals();
	}
}

void AERNPCActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyVisuals();
}

void AERNPCActor::BeginPlay()
{
	Super::BeginPlay();
	if (UERWorldRegistrySubsystem* Registry = UERWorldRegistrySubsystem::Get(this))
	{
		Registry->RegisterNPC(this);
	}
	InitializeNPC();
}

void AERNPCActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UERWorldRegistrySubsystem* Registry = UERWorldRegistrySubsystem::Get(this))
	{
		Registry->UnregisterNPC(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AERNPCActor::InitializeNPC()
{
	ApplyVisuals();
	CaptureHomePose();

	const int32 Seed = (WanderSeed != 0)
		? WanderSeed
		: int32(GetTypeHash(GetEffectiveNpcId()) ^ 0x4E504331u);
	WanderRng.Initialize(Seed);

	WanderWaitTimer = WanderRng.FRandRange(FMath::Min(WanderPauseMin, WanderPauseMax), FMath::Max(WanderPauseMin, WanderPauseMax));
	bIsWaitingAtTarget = true;
	WanderTargetLocal = HomeLocalLocation;
	bInitialized = true;
}

void AERNPCActor::ApplyVisuals()
{
	if (!BodyMesh)
	{
		return;
	}
	BodyMesh->SetRelativeScale3D(FVector(FMath::Max(0.1f, MeshScale)));
	BodyMesh->SetRelativeRotation(FRotator(0.f, MeshYawOffset, 0.f));

	const FString PathToLoad = BodyMeshPath.IsEmpty() ? FString(DefaultDeliveryBotMeshPath) : BodyMeshPath;
	if (LoadedBodyMesh && LoadedBodyMeshPath == PathToLoad && BodyMesh->GetStaticMesh() == LoadedBodyMesh)
	{
		return;
	}
	UStaticMesh* Mesh = nullptr;
	if (UERAssetCatalog* AssetCat = UERAssetCatalog::Get(this))
	{
		Mesh = AssetCat->LoadAsset<UStaticMesh>(*PathToLoad);
	}
	if (!Mesh)
	{
		Mesh = LoadObject<UStaticMesh>(nullptr, *PathToLoad);
	}
	if (Mesh)
	{
		LoadedBodyMesh = Mesh;
		LoadedBodyMeshPath = PathToLoad;
		BodyMesh->SetStaticMesh(Mesh);
	}
	else
	{
		UE_LOG(LogERWFC, Warning, TEXT("[NPC] Failed to load body mesh '%s' for %s"), *PathToLoad, *GetName());
	}
}

void AERNPCActor::CaptureHomePose()
{
	if (const USceneComponent* Root = GetRootComponent())
	{
		HomeLocalLocation = Root->GetRelativeLocation();
		HomeLocalRotation = Root->GetRelativeRotation();
		CurrentLocalYaw = HomeLocalRotation.Yaw;
	}
}

FName AERNPCActor::GetEffectiveNpcId() const
{
	return NpcId.IsNone() ? GetFName() : NpcId;
}

FTransform AERNPCActor::GetParentSpaceTransform() const
{
	if (const USceneComponent* Root = GetRootComponent())
	{
		if (const USceneComponent* Parent = Root->GetAttachParent())
		{
			return Parent->GetComponentTransform();
		}
	}
	return FTransform::Identity;
}

FVector AERNPCActor::GetCurrentLocalLocation() const
{
	if (const USceneComponent* Root = GetRootComponent())
	{
		return Root->GetRelativeLocation();
	}
	return GetActorLocation();
}

FVector AERNPCActor::GetFocalWorldLocation() const
{
	return GetActorLocation() + GetActorUpVector() * (FocusHeight * FMath::Max(0.1f, MeshScale));
}

FVector AERNPCActor::GetMarkerWorldLocation() const
{
	return GetActorLocation() + GetActorUpVector() * (MarkerHeight * FMath::Max(0.1f, MeshScale));
}

void AERNPCActor::ConfigureGuideRobot(
	FName InNpcId,
	FName InDialogueId,
	float InWanderRadius,
	float InPassiveRadius,
	float InInteractRadius,
	float InMeshScale,
	float InMeshYawOffset)
{
	NpcId = InNpcId;
	DialogueId = InDialogueId;
	PassiveDialogueId = InDialogueId;
	DisplayName = TEXT("配送机器人");
	BodyMeshPath = DefaultDeliveryBotMeshPath;
	MeshScale = FMath::Max(0.1f, InMeshScale);
	MeshYawOffset = InMeshYawOffset;
	WanderRadius = FMath::Max(0.f, InWanderRadius);
	InteractRadius = FMath::Max(80.f, InInteractRadius);
	bEnableWander = (InWanderRadius > 10.f);
	bEnablePassiveTrigger = (InPassiveRadius > 0.f);
	PassiveTriggerRadius = FMath::Max(40.f, InPassiveRadius);
	bPassiveTriggerRequiresMove = true;
	PassiveMoveThresholdCm = 22.f;
	bPassiveTriggerOnce = true;
	bHoldPositionUntilPassiveTriggered = true;
	bPassiveRequireLineOfSight = true;
	bInteractable = true;
	InitializeNPC();
}

void AERNPCActor::SetBodyMeshPath(const FString& InMeshPath)
{
	BodyMeshPath = InMeshPath;
	ApplyVisuals();
}

void AERNPCActor::SetPassiveTriggerConfig(
	bool bEnabled,
	float InRadius,
	bool bRequiresMove,
	bool bOnce,
	bool bHoldUntilTriggered,
	FName InDialogueId)
{
	bEnablePassiveTrigger = bEnabled;
	PassiveTriggerRadius = FMath::Max(40.f, InRadius);
	bPassiveTriggerRequiresMove = bRequiresMove;
	bPassiveTriggerOnce = bOnce;
	bHoldPositionUntilPassiveTriggered = bHoldUntilTriggered;
	if (!InDialogueId.IsNone())
	{
		PassiveDialogueId = InDialogueId;
	}
}

bool AERNPCActor::RotateTowardLocalYaw(float TargetLocalYaw, float DeltaSeconds, float SpeedDeg)
{
	const float MaxStep = FMath::Max(1.f, SpeedDeg) * FMath::Max(0.f, DeltaSeconds);
	const float Delta = FMath::FindDeltaAngleDegrees(CurrentLocalYaw, TargetLocalYaw);
	if (FMath::Abs(Delta) <= MaxStep)
	{
		CurrentLocalYaw = FRotator::NormalizeAxis(TargetLocalYaw);
	}
	else
	{
		CurrentLocalYaw = FRotator::NormalizeAxis(CurrentLocalYaw + FMath::Sign(Delta) * MaxStep);
	}
	SetActorRelativeRotation(FRotator(HomeLocalRotation.Pitch, CurrentLocalYaw, HomeLocalRotation.Roll));
	return FMath::Abs(FMath::FindDeltaAngleDegrees(CurrentLocalYaw, TargetLocalYaw)) <= 1.0f;
}

void AERNPCActor::FaceWorldLocation(const FVector& WorldLocation, float DeltaSeconds, float OverrideTurnSpeedDeg)
{
	const FTransform ParentT = GetParentSpaceTransform();
	const FVector TargetLocal = ParentT.InverseTransformPosition(WorldLocation);
	const FVector CurLocal = GetCurrentLocalLocation();
	const FVector2D DeltaXY(TargetLocal.X - CurLocal.X, TargetLocal.Y - CurLocal.Y);
	if (DeltaXY.SizeSquared() < 1.0f)
	{
		return;
	}
	const float DesiredYaw = FMath::RadiansToDegrees(FMath::Atan2(DeltaXY.Y, DeltaXY.X));
	const float Speed = OverrideTurnSpeedDeg > 0.f ? OverrideTurnSpeedDeg : DialogueTurnSpeedDeg;
	RotateTowardLocalYaw(DesiredYaw, DeltaSeconds, Speed);
}

bool AERNPCActor::TraceGroundHeight(const FVector& LocalPos, float& OutLocalZ) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const FTransform ParentT = GetParentSpaceTransform();
	const FVector StartWorld = ParentT.TransformPosition(FVector(LocalPos.X, LocalPos.Y, LocalPos.Z + 80.f));
	const FVector EndWorld = ParentT.TransformPosition(FVector(LocalPos.X, LocalPos.Y, LocalPos.Z - 140.f));

	FCollisionQueryParams Params(SCENE_QUERY_STAT(ERNPCGround), false, this);
	if (const APlayerController* PC = World->GetFirstPlayerController())
	{
		if (const APawn* Pawn = PC->GetPawn())
		{
			Params.AddIgnoredActor(Pawn);
		}
	}
	FHitResult Hit;
	if (!World->LineTraceSingleByChannel(Hit, StartWorld, EndWorld, ECC_Visibility, Params))
	{
		return false;
	}
	const FVector LocalUp = ParentT.GetUnitAxis(EAxis::Z);
	if (FVector::DotProduct(Hit.ImpactNormal, LocalUp) < 0.65f)
	{
		return false;
	}
	OutLocalZ = ParentT.InverseTransformPosition(Hit.ImpactPoint).Z;
	return true;
}

bool AERNPCActor::PickNextWanderTarget(const FVector& CurrentLocal)
{
	UWorld* World = GetWorld();
	if (!World || WanderRadius <= 10.f)
	{
		return false;
	}

	const FTransform ParentT = GetParentSpaceTransform();
	const float ProbeHeight = 36.f * FMath::Max(0.5f, MeshScale);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ERNPCWanderProbe), false, this);
	if (const APlayerController* PC = World->GetFirstPlayerController())
	{
		if (const APawn* Pawn = PC->GetPawn())
		{
			Params.AddIgnoredActor(Pawn);
		}
	}

	for (int32 Attempt = 0; Attempt < 8; ++Attempt)
	{
		const float Angle = WanderRng.FRandRange(0.f, UE_TWO_PI);
		const float Dist = FMath::Sqrt(WanderRng.FRand()) * WanderRadius;
		FVector Candidate = HomeLocalLocation + FVector(FMath::Cos(Angle) * Dist, FMath::Sin(Angle) * Dist, 0.f);
		Candidate.Z = CurrentLocal.Z;
		if (FVector::Dist2D(Candidate, CurrentLocal) < 48.f)
		{
			continue;
		}

		float GroundZ = Candidate.Z;
		if (bSnapToGround && !TraceGroundHeight(Candidate, GroundZ))
		{
			continue;
		}
		Candidate.Z = GroundZ;

		const FVector ProbeStart = ParentT.TransformPosition(CurrentLocal + FVector(0.f, 0.f, ProbeHeight));
		const FVector ProbeEnd = ParentT.TransformPosition(Candidate + FVector(0.f, 0.f, ProbeHeight));
		if (World->LineTraceTestByChannel(ProbeStart, ProbeEnd, ECC_Visibility, Params))
		{
			continue;
		}

		WanderTargetLocal = Candidate;
		return true;
	}
	return false;
}

void AERNPCActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (DeltaSeconds <= 0.f)
	{
		return;
	}
	if (!bInitialized)
	{
		InitializeNPC();
	}

	UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* PlayerPawn = PC ? PC->GetPawn() : nullptr;
	const UERDialogueSubsystem* DialogueSub = UERDialogueSubsystem::Get(this);

	// 对话进行中：停步并平滑转向玩家。
	if (DialogueSub && DialogueSub->IsDialogueOpen() && DialogueSub->GetActiveNPC() == this)
	{
		if (PlayerPawn)
		{
			FaceWorldLocation(PlayerPawn->GetActorLocation(), DeltaSeconds, DialogueTurnSpeedDeg);
		}
		return;
	}

	const bool bPassivePending = bEnablePassiveTrigger && bHoldPositionUntilPassiveTriggered
		&& (!DialogueSub || !DialogueSub->HasPassiveTriggered(GetEffectiveNpcId()));

	// 若尚未完成开局/被动引导对话，则待命在原地，靠近时注视玩家。
	if (bPassivePending)
	{
		if (bFacePlayerWhenClose && PlayerPawn)
		{
			const float WatchDist = FMath::Max(InteractRadius, PassiveTriggerRadius * 1.6f);
			if (FVector::DistSquared(GetActorLocation(), PlayerPawn->GetActorLocation()) <= FMath::Square(WatchDist))
			{
				FaceWorldLocation(PlayerPawn->GetActorLocation(), DeltaSeconds, TurnSpeedDeg);
			}
		}
		return;
	}

	// 玩家进入交互距离时停下来看向玩家，方便按 F 对话。
	if (bFacePlayerWhenClose && bInteractable && PlayerPawn)
	{
		if (FVector::DistSquared(GetActorLocation(), PlayerPawn->GetActorLocation()) <= FMath::Square(InteractRadius))
		{
			FaceWorldLocation(PlayerPawn->GetActorLocation(), DeltaSeconds, TurnSpeedDeg);
			return;
		}
	}

	if (!bEnableWander || WanderRadius <= 10.f || WanderSpeed <= 1.f)
	{
		return;
	}

	const FVector CurrentLocal = GetCurrentLocalLocation();
	if (bIsWaitingAtTarget)
	{
		WanderWaitTimer -= DeltaSeconds;
		if (WanderWaitTimer <= 0.f)
		{
			if (PickNextWanderTarget(CurrentLocal))
			{
				bIsWaitingAtTarget = false;
			}
			else
			{
				WanderWaitTimer = WanderRng.FRandRange(0.8f, 1.8f);
			}
		}
		return;
	}

	const FVector2D ToTargetXY(WanderTargetLocal.X - CurrentLocal.X, WanderTargetLocal.Y - CurrentLocal.Y);
	const float DistXY = ToTargetXY.Size();
	if (DistXY <= 16.f)
	{
		bIsWaitingAtTarget = true;
		WanderWaitTimer = WanderRng.FRandRange(FMath::Min(WanderPauseMin, WanderPauseMax), FMath::Max(WanderPauseMin, WanderPauseMax));
		return;
	}

	const float DesiredYaw = FMath::RadiansToDegrees(FMath::Atan2(ToTargetXY.Y, ToTargetXY.X));
	RotateTowardLocalYaw(DesiredYaw, DeltaSeconds, TurnSpeedDeg);

	// 朝向基本对齐后再推进，避免小车横着滑移。
	const float YawErr = FMath::Abs(FMath::FindDeltaAngleDegrees(CurrentLocalYaw, DesiredYaw));
	const float SpeedFactor = FMath::Clamp(1.f - YawErr / 75.f, 0.15f, 1.f);
	const float Step = FMath::Min(DistXY, WanderSpeed * SpeedFactor * DeltaSeconds);
	const FVector2D DirXY = ToTargetXY / DistXY;
	FVector NextLocal = CurrentLocal + FVector(DirXY.X * Step, DirXY.Y * Step, 0.f);

	// 前方障碍检测（使用父级空间变换，轨道公转时同样准确）。
	if (World)
	{
		const FTransform ParentT = GetParentSpaceTransform();
		const float ProbeHeight = 36.f * FMath::Max(0.5f, MeshScale);
		const FVector ProbeStart = ParentT.TransformPosition(CurrentLocal + FVector(0.f, 0.f, ProbeHeight));
		const FVector ProbeEnd = ParentT.TransformPosition(NextLocal + FVector(DirXY.X * 26.f, DirXY.Y * 26.f, ProbeHeight));
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ERNPCWanderMove), false, this);
		if (PlayerPawn)
		{
			Params.AddIgnoredActor(PlayerPawn);
		}
		if (World->LineTraceTestByChannel(ProbeStart, ProbeEnd, ECC_Visibility, Params))
		{
			bIsWaitingAtTarget = true;
			WanderWaitTimer = WanderRng.FRandRange(0.7f, 1.5f);
			return;
		}
	}

	if (bSnapToGround)
	{
		float GroundZ = CurrentLocal.Z;
		if (TraceGroundHeight(NextLocal, GroundZ))
		{
			NextLocal.Z = FMath::FInterpTo(CurrentLocal.Z, GroundZ, DeltaSeconds, 12.f);
		}
	}
	SetActorRelativeLocation(NextLocal);
}
