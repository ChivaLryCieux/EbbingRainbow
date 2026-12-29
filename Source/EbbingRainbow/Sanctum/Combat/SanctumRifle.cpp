#include "Sanctum/Combat/SanctumRifle.h"
#include "Core/ERAssetCatalog.h"
#include "Core/ERLog.h"
#include "Sanctum/Combat/SanctumCharacter.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

ASanctumRifle::ASanctumRifle()
{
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

void ASanctumRifle::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ResetReloadPose();
	if (USkeletalMeshComponent* FPMesh = BoundFPMesh.Get(); FPMesh && BoneTransformsFinalizedHandle.IsValid())
	{
		FPMesh->UnregisterOnBoneTransformsFinalizedDelegate(BoneTransformsFinalizedHandle);
	}
	BoneTransformsFinalizedHandle.Reset();
	BoundFPMesh.Reset();
	Super::EndPlay(EndPlayReason);
}

void ASanctumRifle::AttachWeapon(ASanctumCharacter* InOwner)
{
	const FAttachmentTransformRules AttachRule(EAttachmentRule::SnapToTarget, false);
	if (USkeletalMeshComponent* FPMesh = InOwner->GetFirstPersonMesh())
	{
		FirstPersonPivot->AttachToComponent(FPMesh, AttachRule, FName("HandGrip_R"));
		if (USkeletalMeshComponent* OldFP = BoundFPMesh.Get(); OldFP && BoneTransformsFinalizedHandle.IsValid())
		{
			OldFP->UnregisterOnBoneTransformsFinalizedDelegate(BoneTransformsFinalizedHandle);
		}
		BoundFPMesh = FPMesh;
		BoneTransformsFinalizedHandle = FPMesh->RegisterOnBoneTransformsFinalizedDelegate(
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

void ASanctumRifle::ApplyWeaponVisuals(FName WeaponId, const FERWeaponRow& Row)
{
	MuzzleFlashLight->SetLightColor(Row.ProjectileStyle == EERProjectileStyle::Crescent
		? FLinearColor(0.52f, 0.12f, 1.f) : FLinearColor(1.f, 0.88f, 0.62f));
	MuzzleFlashTimer = 0.f;
	MuzzleFlashLight->SetIntensity(0.f);
	KickOffset = 0.f;
	KickPitch = 0.f;
	ResetReloadPose();

	BaseRelLoc = Row.GetVisualLocation();
	BaseRelRot = Row.GetVisualRotation();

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

		UStaticMeshComponent* FPComp = NewObject<UStaticMeshComponent>(this, NAME_None);
		FPComp->SetupAttachment(RifleFirstPersonMesh);
		FPComp->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		FPComp->SetCanEverAffectNavigation(false);
		FPComp->SetCastShadow(false);
		FPComp->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
		FPComp->bOnlyOwnerSee = true;
		FPComp->SetStaticMesh(Mesh);
		FPComp->RegisterComponent();
		ExtraFPParts.Add(FPComp);

		UStaticMeshComponent* TPComp = NewObject<UStaticMeshComponent>(this, NAME_None);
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
}

void ASanctumRifle::DisableMuzzleLight()
{
	MuzzleFlashLight->SetVisibility(false);
}

void ASanctumRifle::PlayReload(float Duration)
{
	if (ReloadAnim && OwnerCharacter.IsValid())
	{
		if (USkeletalMeshComponent* FPArms = OwnerCharacter->GetFirstPersonMesh())
		{
			if (UAnimInstance* Anim = FPArms->GetAnimInstance())
			{
				// Use the slot actually evaluated by the first-person graph.
				const FName Slot = FiringMontage && !FiringMontage->SlotAnimTracks.IsEmpty()
					? FiringMontage->SlotAnimTracks[0].SlotName : FName(TEXT("DefaultSlot"));
				FAlphaBlendArgs BlendIn(FMath::Min(.18f, Duration * .16f));
				FAlphaBlendArgs BlendOut(FMath::Min(.24f, Duration * .20f));
				BlendIn.BlendOption = BlendOut.BlendOption = EAlphaBlendOption::Cubic;
				UAnimMontage* Montage = Anim->PlaySlotAnimationAsDynamicMontage_WithBlendArgs(ReloadAnim, Slot, BlendIn, BlendOut,
					ReloadAnim->GetPlayLength() / Duration);
				if (auto* Instance = Montage ? Anim->GetActiveInstanceForMontage(Montage) : nullptr)
					ReloadMontageID = Instance->GetInstanceID();
			}
		}
	}
}

void ASanctumRifle::ResetReloadPose()
{
	if (ReloadMontageID == INDEX_NONE)
	{
		return;
	}
	if (OwnerCharacter.IsValid())
	{
		if (USkeletalMeshComponent* Arms = OwnerCharacter->GetFirstPersonMesh())
		{
			if (UAnimInstance* Anim = Arms->GetAnimInstance())
			{
				if (FAnimMontageInstance* Instance = Anim->GetMontageInstanceForID(ReloadMontageID))
				{
					Instance->Stop(FAlphaBlendArgs(0.08f));
				}
			}
			const auto* BaseTemplate = Cast<USceneComponent>(Arms->GetArchetype());
			const FTransform BaseFP = BaseTemplate ? BaseTemplate->GetRelativeTransform()
				: FTransform(FRotator(0.f, -90.f, 0.f), FVector(-4.5f, 2.5f, -163.2f));
			Arms->SetRelativeLocationAndRotation(BaseFP.GetLocation(), BaseFP.GetRotation());
		}
	}
	ReloadMontageID = INDEX_NONE;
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

void ASanctumRifle::PlayShot(ASanctumCharacter* Hero)
{
	Hero->PlayFiringMontage(FiringMontage);
	KickOffset = FMath::Min(8.f, KickOffset + 4.5f);
	KickPitch = FMath::Min(5.f, KickPitch + 2.4f);
	if (MuzzleFlashLight->IsVisible()) MuzzleFlashTimer = 0.045f;
	if (GetWeaponId() == TEXT("Fifth_Vesper"))
	{
		OrbitBoost = FMath::Min(7.0, OrbitBoost + 3.5);
	}
}

void ASanctumRifle::UpdateWeaponPose(float DeltaSeconds)
{
	if (MuzzleFlashTimer > 0.f)
	{
		MuzzleFlashTimer = FMath::Max(0.f, MuzzleFlashTimer - DeltaSeconds);
		MuzzleFlashLight->SetIntensity(MuzzleFlashTimer > 0.f ? 8.f : 0.f);
	}
	else if (MuzzleFlashLight->Intensity > 0.f)
	{
		MuzzleFlashLight->SetIntensity(0.f);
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
}

void ASanctumRifle::TickWeaponEffects(float DeltaSeconds)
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
