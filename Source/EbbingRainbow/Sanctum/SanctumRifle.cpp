#include "Sanctum/SanctumRifle.h"
#include "Campaign/ERLayerGameModeBase.h"
#include "Campaign/ERProjectilePoolSubsystem.h"
#include "Campaign/ERRunSubsystem.h"
#include "Audio/ERCombatAudio.h"
#include "Core/ERAssetCatalog.h"
#include "Core/ERLog.h"
#include "Sanctum/SanctumCharacter.h"
#include "Sanctum/SanctumEnemy.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
FVector ApplyWeaponSpread(const FVector& Dir, float SpreadDeg)
{
	if (SpreadDeg <= 0.01f)
	{
		return Dir;
	}
	FVector Right = FVector::CrossProduct(Dir, FVector::UpVector);
	if (!Right.Normalize())
	{
		Right = FVector::CrossProduct(Dir, FVector::ForwardVector).GetSafeNormal();
	}
	const FVector Up = FVector::CrossProduct(Right, Dir).GetSafeNormal();
	const float Polar = FMath::DegreesToRadians(SpreadDeg) * FMath::Sqrt(FMath::FRand());
	const float Azimuth = FMath::FRandRange(-PI, PI);
	const FVector Tilt = Right * FMath::Cos(Azimuth) + Up * FMath::Sin(Azimuth);
	return (Dir * FMath::Cos(Polar) + Tilt * FMath::Sin(Polar)).GetSafeNormal();
}
}

ASanctumRifle::ASanctumRifle()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	FirstPersonPivot = CreateDefaultSubobject<USceneComponent>(TEXT("FirstPersonPivot"));
	SetRootComponent(FirstPersonPivot);

	ThirdPersonPivot = CreateDefaultSubobject<USceneComponent>(TEXT("ThirdPersonPivot"));
	ThirdPersonPivot->SetupAttachment(FirstPersonPivot);

	RifleFirstPersonMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RifleFirstPersonMesh"));
	RifleFirstPersonMesh->SetupAttachment(FirstPersonPivot);
	RifleFirstPersonMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	RifleFirstPersonMesh->SetCanEverAffectNavigation(false);
	RifleFirstPersonMesh->SetCastShadow(false);
	RifleFirstPersonMesh->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
	RifleFirstPersonMesh->bOnlyOwnerSee = true;
	RifleFirstPersonMesh->SetRelativeLocationAndRotation(BaseRelLoc, BaseRelRot);

	RifleThirdPersonMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RifleThirdPersonMesh"));
	RifleThirdPersonMesh->SetupAttachment(ThirdPersonPivot);
	RifleThirdPersonMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	RifleThirdPersonMesh->SetCanEverAffectNavigation(false);
	RifleThirdPersonMesh->SetCastShadow(true);
	RifleThirdPersonMesh->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::WorldSpaceRepresentation);
	RifleThirdPersonMesh->bOwnerNoSee = true;
	RifleThirdPersonMesh->SetRelativeLocationAndRotation(BaseRelLoc, BaseRelRot);

	// Verified Rifle_1 barrel tip lies at local (0, -46.5, 20.5).
	MuzzlePoint = CreateDefaultSubobject<USceneComponent>(TEXT("MuzzlePoint"));
	MuzzlePoint->SetupAttachment(RifleFirstPersonMesh);
	MuzzlePoint->SetRelativeLocation(FVector(0.f, -46.5f, 20.5f));

	MuzzleFlashLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("MuzzleFlashLight"));
	MuzzleFlashLight->SetupAttachment(MuzzlePoint);
	MuzzleFlashLight->SetMobility(EComponentMobility::Movable);
	MuzzleFlashLight->SetCastShadows(false);
	MuzzleFlashLight->SetLightColor(FLinearColor(1.f, 0.88f, 0.62f));
	MuzzleFlashLight->SetIntensity(0.f);
	MuzzleFlashLight->SetAttenuationRadius(360.f);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> RifleFinder(
		TEXT("/Game/Fab/FPS_Guns_4K_-_Rifle_1/Rifle_1.Rifle_1"));
	if (RifleFinder.Succeeded())
	{
		RifleFirstPersonMesh->SetStaticMesh(RifleFinder.Object);
		RifleThirdPersonMesh->SetStaticMesh(RifleFinder.Object);
	}

	static ConstructorHelpers::FClassFinder<UAnimInstance> FpAnimFinder(
		TEXT("/Game/Variant_Shooter/Anims/ABP_FP_Weapon"));
	if (FpAnimFinder.Succeeded())
	{
		FirstPersonAnimInstanceClass = FpAnimFinder.Class;
	}

	static ConstructorHelpers::FClassFinder<UAnimInstance> TpAnimFinder(
		TEXT("/Game/Variant_Shooter/Anims/ABP_TP_Rifle"));
	if (TpAnimFinder.Succeeded())
	{
		ThirdPersonAnimInstanceClass = TpAnimFinder.Class;
	}

	static ConstructorHelpers::FObjectFinder<UAnimMontage> ShootMontageFinder(
		TEXT("/Game/Variant_Shooter/Anims/FP_Rifle_Shoot_Montage.FP_Rifle_Shoot_Montage"));
	if (ShootMontageFinder.Succeeded())
	{
		FiringMontage = ShootMontageFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UAnimSequence> ReloadFinder(
		TEXT("/Game/Characters/Mannequins/Anims/Rifle/MM_Rifle_Reload.MM_Rifle_Reload"));
	if (ReloadFinder.Succeeded())
	{
		ReloadAnim = ReloadFinder.Object;
	}
}

void ASanctumRifle::BeginPlay()
{
	Super::BeginPlay();
	CurrentBullets = GetMagazineSize();
}

void ASanctumRifle::ApplyComputedStats(const FERComputedStats& Stats)
{
	const int32 PrevMax = GetMagazineSize();
	MagazineBonus = FMath::Max(0, Stats.MagazineBonus);
	const int32 NewMax = GetMagazineSize();
	if (NewMax > PrevMax)
	{
		CurrentBullets += (NewMax - PrevMax);
	}
	CurrentBullets = FMath::Clamp(CurrentBullets, 0, NewMax);
}

void ASanctumRifle::InitWeapon(ASanctumCharacter* InOwner)
{
	OwnerCharacter = InOwner;
	if (!InOwner)
	{
		return;
	}
	SetOwner(InOwner);
	SetInstigator(InOwner);

	const FAttachmentTransformRules AttachRule(EAttachmentRule::SnapToTarget, false);
	if (USkeletalMeshComponent* FPMesh = InOwner->GetFirstPersonMesh())
	{
		FirstPersonPivot->AttachToComponent(FPMesh, AttachRule, FName("HandGrip_R"));
		FPMesh->RegisterOnBoneTransformsFinalizedDelegate(
			FOnBoneTransformsFinalizedMultiCast::FDelegate::CreateUObject(this, &ASanctumRifle::UpdateReloadPose));
		if (FirstPersonAnimInstanceClass)
		{
			const uint8 PrevUseRefPose = FPMesh->bUseRefPoseOnInitAnim;
			// Defer the initial AnimBP tick until First Person Camera/Mesh refs are bound.
			FPMesh->bUseRefPoseOnInitAnim = 1;
			FPMesh->SetAnimInstanceClass(FirstPersonAnimInstanceClass);
			FPMesh->bUseRefPoseOnInitAnim = PrevUseRefPose;
			InOwner->BindFirstPersonAnimRefs();
		}
	}
	if (USkeletalMeshComponent* TPMesh = InOwner->GetMesh())
	{
		ThirdPersonPivot->AttachToComponent(TPMesh, AttachRule, FName("HandGrip_R"));
		if (ThirdPersonAnimInstanceClass)
		{
			TPMesh->SetAnimInstanceClass(ThirdPersonAnimInstanceClass);
		}
	}
}

void ASanctumRifle::ApplyWeaponDefinition(FName WeaponId, const FERWeaponRow& Row)
{
	CurrentWeaponId = WeaponId;
	CurrentWeaponRow = Row;

	BaseMagazineSize = FMath::Max(1, Row.MagazineSize);
	MagazineBonus = 0;
	RefireRate = FMath::Max(0.02f, Row.RefireRate);
	ReloadDuration = FMath::Max(0.1f, Row.ReloadDuration);
	EffectiveReloadDuration = ReloadDuration;
	DamagePerPellet = FMath::Max(0.f, Row.Damage);
	PelletCount = FMath::Max(1, Row.PelletCount);
	SpreadDeg = FMath::Max(0.f, Row.SpreadDeg);
	bFullAuto = Row.bFullAuto;
	ProjectileSpeed = FMath::Max(1.f, Row.ProjectileSpeed);
	FiringRecoil = Row.ViewKickPitch;

	bIsFiring = false;
	bReloading = false;
	ReloadElapsed = 0.f;
	FireCooldown = 0.f;
	KickOffset = 0.f;
	KickPitch = 0.f;
	ReloadMontageID = INDEX_NONE;

	BaseRelLoc = Row.GetVisualLocation();
	BaseRelRot = Row.GetVisualRotation();
	if (MuzzlePoint)
	{
		MuzzlePoint->SetRelativeLocation(Row.GetMuzzleLocal());
	}

	for (const TObjectPtr<UStaticMeshComponent>& Part : ExtraFPParts)
	{
		if (Part)
		{
			Part->DestroyComponent();
		}
	}
	ExtraFPParts.Reset();
	for (const TObjectPtr<UStaticMeshComponent>& Part : ExtraTPParts)
	{
		if (Part)
		{
			Part->DestroyComponent();
		}
	}
	ExtraTPParts.Reset();
	RotatingParts.Reset();
	OrbitBoost = 0.0;

	// Grip-space transforms from the generator's anchors.json (UE centimetres).
	static const struct FSpinSpec
	{
		FName MeshName;
		FVector Pivot;
		FVector Axis;
		double DegreesPerSecond;
	} Spins[] = {
		{ TEXT("SM_Fifth_Vesper_OrbitOuter"),  {43.3, 0, 10.3}, {1, .65, .12}, 18 },
		{ TEXT("SM_Fifth_Vesper_OrbitMiddle"), {43.3, 0, 10.3}, {-.85, 1, .21}, 26 },
		{ TEXT("SM_Fifth_Vesper_OrbitInner"),  {43.3, 0, 10.3}, {.27, 1, -.18}, -36 },
		{ TEXT("SM_Fifth_Censer_Turbine"),     {14.4, 0, 6.1},  {0, 1, 0}, 96 }
	};

	const TArray<FString> Paths = Row.GetMeshPathList();
	for (int32 Idx = 0; Idx < Paths.Num(); ++Idx)
	{
		UStaticMesh* Mesh = nullptr;
		if (UERAssetCatalog* Cat = UERAssetCatalog::Get(this))
		{
			Mesh = Cat->LoadAsset<UStaticMesh>(*Paths[Idx]);
		}
		if (!Mesh)
		{
			Mesh = LoadObject<UStaticMesh>(nullptr, *Paths[Idx]);
		}
		if (!Mesh)
		{
			UE_LOG(LogERWFC, Warning, TEXT("[Weapon] Mesh '%s' for weapon '%s' failed to load"),
				*Paths[Idx], *WeaponId.ToString());
			continue;
		}
		if (Idx == 0)
		{
			RifleFirstPersonMesh->SetStaticMesh(Mesh);
			RifleThirdPersonMesh->SetStaticMesh(Mesh);
			RifleFirstPersonMesh->SetRelativeLocationAndRotation(BaseRelLoc, BaseRelRot);
			RifleThirdPersonMesh->SetRelativeLocationAndRotation(BaseRelLoc, BaseRelRot);
			continue;
		}

		UStaticMeshComponent* FPComp = NewObject<UStaticMeshComponent>(this,
			*FString::Printf(TEXT("WeaponPartFP_%d"), Idx));
		FPComp->SetupAttachment(RifleFirstPersonMesh);
		FPComp->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		FPComp->SetCanEverAffectNavigation(false);
		FPComp->SetCastShadow(false);
		FPComp->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
		FPComp->bOnlyOwnerSee = true;
		FPComp->SetStaticMesh(Mesh);
		FPComp->RegisterComponent();
		ExtraFPParts.Add(FPComp);

		UStaticMeshComponent* TPComp = NewObject<UStaticMeshComponent>(this,
			*FString::Printf(TEXT("WeaponPartTP_%d"), Idx));
		TPComp->SetupAttachment(RifleThirdPersonMesh);
		TPComp->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		TPComp->SetCanEverAffectNavigation(false);
		TPComp->SetCastShadow(true);
		TPComp->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::WorldSpaceRepresentation);
		TPComp->bOwnerNoSee = true;
		TPComp->SetStaticMesh(Mesh);
		TPComp->RegisterComponent();
		const int32 PartIndex = ExtraTPParts.Add(TPComp);
		for (const FSpinSpec& Spec : Spins)
		{
			if (Spec.MeshName == Mesh->GetFName())
			{
				RotatingParts.Add(FRotatingPart{PartIndex, Spec.Pivot, Spec.Axis.GetSafeNormal(),
					FMath::DegreesToRadians(Spec.DegreesPerSecond)});
				break;
			}
		}
	}

	CurrentBullets = GetMagazineSize();
}

float ASanctumRifle::GetReloadProgress() const
{
	if (!bReloading || EffectiveReloadDuration <= 0.f)
	{
		return 0.f;
	}
	return FMath::Clamp(ReloadElapsed / EffectiveReloadDuration, 0.f, 1.f);
}

void ASanctumRifle::StartFiring()
{
	bIsFiring = true;
	if (!bReloading && FireCooldown <= 0.f)
	{
		FireShot();
	}
}

void ASanctumRifle::StopFiring()
{
	bIsFiring = false;
}

void ASanctumRifle::DisableMuzzleLight()
{
	MuzzleFlashLight->SetVisibility(false);
}

void ASanctumRifle::StartReload()
{
	if (bReloading || CurrentBullets >= GetMagazineSize())
	{
		return;
	}
	bReloading = true;
	ReloadElapsed = 0.f;
	float ReloadMult = 1.f;
	if (const UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		ReloadMult = RunSub->GetStats().ReloadSpeedMult;
	}
	EffectiveReloadDuration = FMath::Max(0.45f, ReloadDuration / FMath::Max(0.25f, ReloadMult));

	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::RifleReloadStart, 0.78f);
	}

	if (ReloadAnim && OwnerCharacter.IsValid())
	{
		if (USkeletalMeshComponent* FPArms = OwnerCharacter->GetFirstPersonMesh())
		{
			if (UAnimInstance* Anim = FPArms->GetAnimInstance())
			{
				// Use the slot actually evaluated by the first-person graph.
				const FName Slot = FiringMontage && !FiringMontage->SlotAnimTracks.IsEmpty()
					? FiringMontage->SlotAnimTracks[0].SlotName : FName(TEXT("DefaultSlot"));
				FAlphaBlendArgs BlendIn(FMath::Min(.18f, EffectiveReloadDuration * .16f));
				FAlphaBlendArgs BlendOut(FMath::Min(.24f, EffectiveReloadDuration * .20f));
				BlendIn.BlendOption = BlendOut.BlendOption = EAlphaBlendOption::Cubic;
				UAnimMontage* Montage = Anim->PlaySlotAnimationAsDynamicMontage_WithBlendArgs(ReloadAnim, Slot, BlendIn, BlendOut,
					ReloadAnim->GetPlayLength() / EffectiveReloadDuration);
				if (auto* Instance = Montage ? Anim->GetActiveInstanceForMontage(Montage) : nullptr)
					ReloadMontageID = Instance->GetInstanceID();
			}
		}
	}
}

void ASanctumRifle::UpdateReloadPose()
{
	if (ReloadMontageID == INDEX_NONE || !OwnerCharacter.IsValid()) return;
	auto* Arms = OwnerCharacter->GetFirstPersonMesh();
	if (!Arms) return;
	const auto* BaseTemplate = Cast<USceneComponent>(Arms->GetArchetype());
	const FTransform BaseFP = BaseTemplate ? BaseTemplate->GetRelativeTransform()
		: FTransform(FRotator(0.f, -90.f, 0.f), FVector(-4.5f, 2.5f, -163.2f));
	auto* Anim = Arms->GetAnimInstance();
	const auto* Instance = Anim ? Anim->GetMontageInstanceForID(ReloadMontageID) : nullptr;
	if (!Instance)
	{
		Arms->SetRelativeLocationAndRotation(BaseFP.GetLocation(), BaseFP.GetRotation());
		ReloadMontageID = INDEX_NONE;
		return;
	}

	// FirstPersonMesh is parented to the camera; apply the reload framing tweak directly in camera space.
	const float Weight = Instance->GetWeight();
	const FQuat Rotation = FQuat::Slerp(FQuat::Identity, FRotator(-9., -36., 0.).Quaternion(), Weight);
	const FVector Offset = FVector(1., -4., 10.) * Weight;
	const FTransform Relative = BaseFP * FTransform(Rotation, Offset);
	Arms->SetRelativeLocationAndRotation(Relative.GetLocation(), Relative.GetRotation());
}

void ASanctumRifle::FireShot()
{
	UWorld* World = GetWorld();
	ASanctumCharacter* Hero = OwnerCharacter.Get();
	if (!World || !Hero)
	{
		return;
	}
	if (bReloading)
	{
		return;
	}
	if (CurrentBullets <= 0)
	{
		StartReload();
		return;
	}

	auto* GM = World->GetAuthGameMode<AERLayerGameModeBase>();
	if (GM && !GM->IsCombatActive())
	{
		return;
	}

	float FireRateMult = 1.f;
	// 注册表行伤害为每颗弹丸基础值；藏品棱镜的 +9 总加值以步枪基础 24 为原点均分到弹丸
	float PerPelletDamage = DamagePerPellet;
	if (const UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		const FERComputedStats& Stats = RunSub->GetStats();
		FireRateMult = Stats.FireRateMult;
		PerPelletDamage += (Stats.WeaponDamage - 24.f) / float(PelletCount);
	}
	PerPelletDamage = FMath::Max(0.f, PerPelletDamage);
	FireCooldown = FMath::Max(0.055f, RefireRate / FMath::Max(0.25f, FireRateMult));

	const FVector TargetLoc = Hero->GetWeaponTargetLocation();
	const FVector MuzzleLoc = MuzzlePoint ? MuzzlePoint->GetComponentLocation() : GetActorLocation();
	FVector AimDir = (TargetLoc - MuzzleLoc).GetSafeNormal();
	if (FVector::DistSquared(MuzzleLoc, TargetLoc) < FMath::Square(120.f))
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			FVector Eye;
			FRotator EyeRot;
			PC->GetPlayerViewPoint(Eye, EyeRot);
			AimDir = EyeRot.Vector();
		}
	}

	for (int32 Pellet = 0; Pellet < PelletCount; ++Pellet)
	{
		const FVector PelletDir = ApplyWeaponSpread(AimDir, SpreadDeg);
		ASanctumProjectile* Bolt = nullptr;
		if (UERProjectilePoolSubsystem* Pool = UERProjectilePoolSubsystem::Get(World))
		{
			Bolt = Pool->AcquireProjectile(MuzzleLoc, PelletDir.Rotation(), Hero);
		}
		if (!Bolt)
		{
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			SpawnParams.Owner = Hero;
			SpawnParams.Instigator = Hero;
			Bolt = World->SpawnActor<ASanctumProjectile>(MuzzleLoc, PelletDir.Rotation(), SpawnParams);
		}
		if (Bolt)
		{
			Bolt->InitProjectile(
				Hero,
				true,
				PelletDir * ProjectileSpeed + (GM && GM->GetCombatFrame() ? FVector::ZeroVector : Hero->GetProjectileInertialVelocity()),
				PerPelletDamage,
				10.f,
				FLinearColor(1.f, 0.88f, 0.54f),
				7.f,
				FVector(0.48f, 0.08f, 0.08f),
				3.5f);
		}
	}

	Hero->PlayFiringMontage(FiringMontage);
	Hero->AddWeaponRecoil(FiringRecoil);
	KickOffset = FMath::Min(8.f, KickOffset + 4.5f);
	KickPitch = FMath::Min(5.f, KickPitch + 2.4f);
	if (MuzzleFlashLight->IsVisible()) MuzzleFlashTimer = 0.045f;

	--CurrentBullets;
	if (CurrentWeaponId == TEXT("Fifth_Vesper"))
	{
		OrbitBoost = FMath::Min(7.0, OrbitBoost + 3.5);
	}
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::RifleShot, 0.72f, FMath::FRandRange(0.95f, 1.05f));
	}

	if (CurrentBullets <= 0)
	{
		StartReload();
	}
}

void ASanctumRifle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (FireCooldown > 0.f)
	{
		FireCooldown = FMath::Max(0.f, FireCooldown - DeltaSeconds);
	}

	if (MuzzleFlashTimer > 0.f)
	{
		MuzzleFlashTimer = FMath::Max(0.f, MuzzleFlashTimer - DeltaSeconds);
		MuzzleFlashLight->SetIntensity(MuzzleFlashTimer > 0.f ? 8.f : 0.f);
	}
	else if (MuzzleFlashLight->Intensity > 0.f)
	{
		MuzzleFlashLight->SetIntensity(0.f);
	}

	if (bReloading)
	{
		ReloadElapsed += DeltaSeconds;

		if (ReloadElapsed >= EffectiveReloadDuration)
		{
			bReloading = false;
			ReloadElapsed = 0.f;
			CurrentBullets = GetMagazineSize();
			if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
			{
				Audio->PlaySFX2D(ESanctumSFX::RifleReloadDone, 0.82f);
			}
			if (bIsFiring && bFullAuto)
			{
				FireShot();
			}
		}
	}
	else if (bIsFiring && bFullAuto && FireCooldown <= 0.f)
	{
		FireShot();
	}

	if (!FMath::IsNearlyZero(KickOffset, 1e-4f) || !FMath::IsNearlyZero(KickPitch, 1e-4f))
	{
		KickOffset = FMath::FInterpTo(KickOffset, 0.f, DeltaSeconds, 18.f);
		KickPitch = FMath::FInterpTo(KickPitch, 0.f, DeltaSeconds, 18.f);
		if (FMath::IsNearlyZero(KickOffset, 1e-4f)) KickOffset = 0.f;
		if (FMath::IsNearlyZero(KickPitch, 1e-4f)) KickPitch = 0.f;

		// Since RifleFirstPersonMesh is rotated 180 deg around Z, local +Y is backward toward the camera.
		const FVector FinalLoc = BaseRelLoc + FVector(0.f, KickOffset, 0.f);
		const FRotator FinalRot = BaseRelRot + FRotator(-KickPitch, 0.f, 0.f);
		RifleFirstPersonMesh->SetRelativeLocationAndRotation(FinalLoc, FinalRot);
	}
	TickRotatingParts(DeltaSeconds);
}

void ASanctumRifle::TickRotatingParts(float DeltaSeconds)
{
	if (RotatingParts.IsEmpty())
	{
		return;
	}

	// Integrate the exponential tail so a single shot adds the same travel at any FPS.
	constexpr double CoastSeconds = 0.32;
	const double NextBoost = OrbitBoost * FMath::Exp(-DeltaSeconds / CoastSeconds);
	const double Elapsed = DeltaSeconds + (OrbitBoost - NextBoost) * CoastSeconds;
	OrbitBoost = NextBoost;

	for (FRotatingPart& Part : RotatingParts)
	{
		Part.Angle = FMath::Fmod(Part.Angle + Part.RadiansPerSecond * Elapsed, UE_DOUBLE_TWO_PI);
		const FQuat Rotation(Part.Axis, Part.Angle);
		const FVector Offset = Part.Pivot - Rotation.RotateVector(Part.Pivot);
		ExtraFPParts[Part.PartIndex]->SetRelativeLocationAndRotation(Offset, Rotation);
		ExtraTPParts[Part.PartIndex]->SetRelativeLocationAndRotation(Offset, Rotation);
	}
}
