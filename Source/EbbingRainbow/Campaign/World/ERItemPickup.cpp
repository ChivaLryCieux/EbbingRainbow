#include "Campaign/World/ERItemPickup.h"
#include "Audio/ERCombatAudio.h"
#include "Campaign/Progression/ERInventorySubsystem.h"
#include "Campaign/Catalogs/ERItemCatalog.h"
#include "Campaign/Host/ERLayerGameModeBase.h"
#include "Campaign/World/ERWorldRegistrySubsystem.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERAssetCatalog.h"
#include "Core/ERCollisionChannels.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr TCHAR GPickupCubeMeshPath[] = TEXT("/Engine/BasicShapes/Cube.Cube");
	constexpr TCHAR GPickupGlowMatPath[] = TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow");
}

AERItemPickup::AERItemPickup()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	PickupMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PickupMesh"));
	RootComponent = PickupMesh;
	PickupMesh->SetMobility(EComponentMobility::Movable);
	PickupMesh->SetRelativeScale3D(FVector(0.28f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(GPickupCubeMeshPath);
	if (CubeFinder.Succeeded())
	{
		PickupMesh->SetStaticMesh(CubeFinder.Object);
	}

	// 自动吸附拾取物忽略 Pawn 碰撞，避免角色走过去把它踢飞
	PickupMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	PickupMesh->SetCollisionObjectType(ECC_PhysicsBody);
	PickupMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	PickupMesh->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	PickupMesh->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	PickupMesh->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
	PickupMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	PickupMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	PickupMesh->SetCollisionResponseToChannel(ER_TRACE_BATTLELOS, ECR_Ignore);
	PickupMesh->SetCanEverAffectNavigation(false);
	PickupMesh->SetCastShadow(true);
	PickupMesh->SetUseCCD(true);
	PickupMesh->SetLinearDamping(0.6f);
	PickupMesh->SetAngularDamping(0.8f);
	PickupMesh->SetEnableGravity(true);
	PickupMesh->SetSimulatePhysics(true);

	BouncePhysMat = CreateDefaultSubobject<UPhysicalMaterial>(TEXT("BouncePhysMat"));
	BouncePhysMat->Restitution = 0.28f;
	BouncePhysMat->Friction = 0.72f;
	BouncePhysMat->RaiseMassToPower = 0.f;

	GlowLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("GlowLight"));
	GlowLight->SetupAttachment(PickupMesh);
	GlowLight->SetMobility(EComponentMobility::Movable);
	GlowLight->SetCastShadows(false);
	GlowLight->SetUseInverseSquaredFalloff(false);
	GlowLight->SetLightFalloffExponent(2.f);
	GlowLight->SetLightColor(FLinearColor(0.75f, 0.85f, 0.98f));
	GlowLight->SetIntensity(1.35f);
	GlowLight->SetAttenuationRadius(240.f);
}

void AERItemPickup::BeginPlay()
{
	Super::BeginPlay();

	if (UERWorldRegistrySubsystem* Registry = UERWorldRegistrySubsystem::Get(this))
	{
		Registry->RegisterPickup(this);
	}
	if (!bInitialized)
	{
		InitPickup(ItemId, Count, GetActorLocation(), PickupDelay, FVector::ZeroVector);
	}
}

void AERItemPickup::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UERWorldRegistrySubsystem* Registry = UERWorldRegistrySubsystem::Get(this))
	{
		Registry->UnregisterPickup(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AERItemPickup::RefreshVisuals()
{
	const FERItemRow* Row = ER::Campaign::FERItemCatalog::Get().FindItem(ItemId);
	const FLinearColor Tint = Row ? Row->GetTintColor() : FLinearColor(0.78f, 0.84f, 0.94f, 1.f);
	const FString IconKind = Row ? Row->IconKind : TEXT("Hex");

	FVector Scale(0.28f);
	if (IconKind == TEXT("Plate"))
	{
		Scale = FVector(0.36f, 0.36f, 0.14f);
	}
	else if (IconKind == TEXT("Cell"))
	{
		Scale = FVector(0.22f, 0.22f, 0.38f);
	}
	else if (IconKind == TEXT("Crystal"))
	{
		Scale = FVector(0.20f, 0.20f, 0.42f);
	}
	else if (IconKind == TEXT("Diamond"))
	{
		Scale = FVector(0.28f);
	}
	PickupMesh->SetRelativeScale3D(Scale);

	PickupMID = nullptr;
	if (UERWorldRegistrySubsystem* Registry = UERWorldRegistrySubsystem::Get(this))
	{
		if (UMaterialInstanceDynamic* SharedMID = Registry->GetOrCreatePickupMaterial(ItemId, Tint))
		{
			PickupMID = SharedMID;
			PickupMesh->SetMaterial(0, SharedMID);
		}
	}
	if (!PickupMID)
	{
		UMaterialInterface* GlowBase = nullptr;
		if (UERAssetCatalog* Cat = UERAssetCatalog::Get(this))
		{
			GlowBase = Cat->LoadAsset<UMaterialInterface>(GPickupGlowMatPath);
		}
		if (!GlowBase)
		{
			GlowBase = LoadObject<UMaterialInterface>(nullptr, GPickupGlowMatPath);
		}
		if (GlowBase)
		{
			PickupMID = UMaterialInstanceDynamic::Create(GlowBase, this);
			const FLinearColor DarkBase(Tint.R * 0.08f, Tint.G * 0.08f, Tint.B * 0.08f, 1.f);
			PickupMID->SetVectorParameterValue(TEXT("ColorA"), DarkBase);
			PickupMID->SetVectorParameterValue(TEXT("ColorB"), Tint);
			PickupMID->SetVectorParameterValue(TEXT("GradientDir"), FLinearColor(0.45f, 0.35f, 0.85f, 0.f));
			PickupMID->SetScalarParameterValue(TEXT("GradientScale"), 120.f);
			PickupMID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.22f);
			PickupMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 1.65f);
			PickupMesh->SetMaterial(0, PickupMID);
		}
	}
	if (GlowLight)
	{
		GlowLight->SetLightColor(Tint);
	}
}

void AERItemPickup::InitPickup(
	FName InItemId,
	int32 InCount,
	const FVector& InSafeOrigin,
	float InPickupDelay,
	const FVector& InLaunchVelocity)
{
	ItemId = InItemId;
	Count = FMath::Max(1, InCount);
	SafeOrigin = InSafeOrigin;
	RemainingPickupDelay = FMath::Max(0.f, InPickupDelay);
	bMagnetizing = false;
	bInitialized = true;

	if (!BouncePhysMat)
	{
		BouncePhysMat = NewObject<UPhysicalMaterial>(this);
		BouncePhysMat->Restitution = 0.28f;
		BouncePhysMat->Friction = 0.72f;
		BouncePhysMat->RaiseMassToPower = 0.f;
	}
	PickupMesh->SetPhysMaterialOverride(BouncePhysMat);
	PickupMesh->SetMassOverrideInKg(NAME_None, 4.f, true);
	RefreshVisuals();

	PickupMesh->SetSimulatePhysics(true);
	PickupMesh->WakeRigidBody();

	const AERLayerGameModeBase* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AERLayerGameModeBase>() : nullptr;
	if (GM && GM->HasCustomGravityEnvironment())
	{
		FVector GravityDir = FVector::DownVector;
		float GravityScale = 1.f;
		AActor* AttachHost = nullptr;
		const bool bInGravity = GM->SampleCustomGravityAt(InSafeOrigin, GravityDir, GravityScale, AttachHost);
		if (bInGravity && AttachHost)
		{
			AttachToOrbitHost(AttachHost);
		}
		else if (AActor* Host = GM->FindOrbitHostForLocation(InSafeOrigin))
		{
			AttachToOrbitHost(Host);
		}
		PickupMesh->SetEnableGravity(false);
		if (!InLaunchVelocity.IsNearlyZero())
		{
			PickupMesh->SetPhysicsLinearVelocity(InLaunchVelocity);
		}
		else if (bInGravity && bUseGravity)
		{
			const FVector LocalUp = -GravityDir.GetSafeNormal();
			PickupMesh->SetPhysicsLinearVelocity(LocalUp * 150.f);
		}
		else
		{
			PickupMesh->SetLinearDamping(1.8f);
			PickupMesh->SetPhysicsLinearVelocity(FVector::ZeroVector);
		}
		PickupMesh->SetPhysicsAngularVelocityInDegrees(FVector(28.f, 42.f, 20.f));
		return;
	}

	PickupMesh->SetEnableGravity(bUseGravity);
	if (!InLaunchVelocity.IsNearlyZero())
	{
		PickupMesh->SetPhysicsLinearVelocity(InLaunchVelocity);
	}
	else if (bUseGravity)
	{
		PickupMesh->SetPhysicsLinearVelocity(FVector(0.f, 0.f, 160.f));
	}
	PickupMesh->SetPhysicsAngularVelocityInDegrees(FVector(28.f, 42.f, 20.f));
}

void AERItemPickup::AttachToOrbitHost(AActor* InHost)
{
	OrbitHost = InHost;
	if (InHost)
	{
		LastHostLocation = InHost->GetActorLocation();
	}
}

void AERItemPickup::SetRoomAwake(bool bAwake)
{
	if (IsActorTickEnabled() == bAwake || !OrbitHost.IsValid())
	{
		return;
	}
	if (bAwake)
	{
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		SafeOrigin += OrbitHost->GetActorLocation() - LastHostLocation;
		LastHostLocation = OrbitHost->GetActorLocation();
		bMagnetizing = false;
		SetActorEnableCollision(true);
		PickupMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		PickupMesh->SetSimulatePhysics(true);
		PickupMesh->SetPhysicsLinearVelocity(StoredVelocity);
		PickupMesh->SetPhysicsAngularVelocityInRadians(StoredSpin);
	}
	else
	{
		StoredVelocity = PickupMesh->GetPhysicsLinearVelocity();
		StoredSpin = PickupMesh->GetPhysicsAngularVelocityInRadians();
		PickupMesh->SetSimulatePhysics(false);
		SetActorEnableCollision(false);
		const FVector Now = OrbitHost->GetActorLocation();
		SetActorLocation(GetActorLocation() + Now - LastHostLocation);
		SafeOrigin += Now - LastHostLocation;
		LastHostLocation = Now;
		AttachToActor(OrbitHost.Get(), FAttachmentTransformRules::KeepWorldTransform);
	}
	SetActorHiddenInGame(!bAwake);
	SetActorTickEnabled(bAwake);
}

void AERItemPickup::RestorePhysicsState()
{
	if (!bMagnetizing)
	{
		return;
	}
	bMagnetizing = false;
	PickupMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	PickupMesh->SetSimulatePhysics(true);
	PickupMesh->WakeRigidBody();
	const AERLayerGameModeBase* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AERLayerGameModeBase>() : nullptr;
	PickupMesh->SetEnableGravity(bUseGravity && !(GM && GM->HasCustomGravityEnvironment()));
}

void AERItemPickup::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// 跟踪公转/生态筒宿主位移，确保掉落物始终留在天体局部参考系
	if (AActor* Host = OrbitHost.Get())
	{
		const FVector CurrHostLoc = Host->GetActorLocation();
		const FVector HostDelta = CurrHostLoc - LastHostLocation;
		LastHostLocation = CurrHostLoc;
		if (!HostDelta.IsNearlyZero())
		{
			SafeOrigin += HostDelta;
			SetActorLocation(GetActorLocation() + HostDelta, false, nullptr, ETeleportType::TeleportPhysics);
		}
	}

	RemainingPickupDelay = FMath::Max(0.f, RemainingPickupDelay - DeltaSeconds);
	VisualSpin += 90.f * DeltaSeconds;

	UWorld* World = GetWorld();
	const AERLayerGameModeBase* GM = World ? World->GetAuthGameMode<AERLayerGameModeBase>() : nullptr;
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	UERInventorySubsystem* InvSub = UERInventorySubsystem::Get(this);

	// 自动吸附与拾取判定（背包/对话/奖励/武器库打开或死亡时不吸附；先做平方距离早退，避免全图每帧扫背包）
	const bool bCanCheckPickup =
		Pawn && InvSub && RemainingPickupDelay <= 0.f &&
		(!GM || (GM->IsEntered() && !GM->IsPlayerDead() && !GM->IsInventoryOpen() && !GM->IsRewardOpen() && !GM->IsWeaponStationOpen() && !GM->IsDialogueOpen()));

	if (bCanCheckPickup)
	{
		const FVector TargetLoc = Pawn->GetActorLocation();
		const float DistSq = FVector::DistSquared(GetActorLocation(), TargetLoc);
		const float MaxCheckRadius = FMath::Max(MagnetRadius, CollectRadius);
		if (DistSq <= FMath::Square(MaxCheckRadius))
		{
			const float Dist = FMath::Sqrt(DistSq);
			const bool bCanFit = InvSub->CanAcceptAny(ItemId, Count);

			if (bCanFit && Dist <= CollectRadius)
			{
				int32 Remaining = 0;
				const int32 Added = InvSub->AddItem(ItemId, Count, Remaining);
				if (Added > 0)
				{
					if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
					{
						Audio->PlaySFX2D(ESanctumSFX::RelicPickup, 0.56f, 1.38f);
					}
				}
				if (Remaining <= 0)
				{
					Destroy();
					return;
				}
				// 仅吸收了部分数量：保留余量并略微弹出，防止原地无限吸回
				Count = Remaining;
				RemainingPickupDelay = 0.7f;
				RestorePhysicsState();
				const FVector Away = (GetActorLocation() - TargetLoc).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
				PickupMesh->SetPhysicsLinearVelocity(Away * 180.f + FVector(0.f, 0.f, 120.f));
				return;
			}

			if (bCanFit && Dist <= MagnetRadius)
			{
				if (!bMagnetizing)
				{
					bMagnetizing = true;
					PickupMesh->SetSimulatePhysics(false);
					PickupMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				}
				const float Alpha = 1.f - FMath::Clamp(Dist / FMath::Max(1.f, MagnetRadius), 0.f, 1.f);
				const float StepSpeed = MagnetSpeed * (0.55f + 1.15f * Alpha);
				const FVector NewLoc = FMath::VInterpConstantTo(GetActorLocation(), TargetLoc, DeltaSeconds, StepSpeed);
				SetActorLocation(NewLoc, false, nullptr, ETeleportType::TeleportPhysics);
				SetActorRotation(FRotator(35.f, VisualSpin * 2.2f, 45.f));
				return;
			}
		}
	}

	RestorePhysicsState();

	// 非吸附态下维持自定义引力或防掉落回弹
	if (GM && GM->HasCustomGravityEnvironment())
	{
		PickupMesh->SetEnableGravity(false);
		if (bUseGravity)
		{
			FVector GravityDir = FVector::DownVector;
			float GravityScale = 1.f;
			AActor* AttachHost = nullptr;
			if (GM->SampleCustomGravityAt(GetActorLocation(), GravityDir, GravityScale, AttachHost))
			{
				PickupMesh->AddForce(GravityDir * (980.f * GravityScale), NAME_None, true);
			}
			else if (FVector::DistSquared(GetActorLocation(), SafeOrigin) > FMath::Square(900.f))
			{
				const FVector PullDir = (SafeOrigin - GetActorLocation()).GetSafeNormal();
				PickupMesh->AddForce(PullDir * 200.f, NAME_None, true);
			}
		}
		return;
	}

	if (bUseGravity && GetActorLocation().Z < SafeOrigin.Z - 3500.f)
	{
		SetActorLocation(SafeOrigin, false, nullptr, ETeleportType::TeleportPhysics);
		PickupMesh->SetPhysicsLinearVelocity(FVector::ZeroVector);
		PickupMesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	}
}
