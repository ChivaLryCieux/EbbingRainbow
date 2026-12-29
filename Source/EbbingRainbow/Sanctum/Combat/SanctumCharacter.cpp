#include "Sanctum/Combat/SanctumCharacter.h"
#include "Campaign/Combat/ERHealthComponent.h"
#include "Campaign/Host/ERLayerGameModeBase.h"
#include "Campaign/Progression/ERRunSubsystem.h"
#include "Campaign/Catalogs/ERWeaponCatalog.h"
#include "Campaign/Combat/ERWeaponSubsystem.h"
#include "Sanctum/Combat/SanctumRifle.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "UObject/ConstructorHelpers.h"

ASanctumCharacter::ASanctumCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	HealthComponent = CreateDefaultSubobject<UERHealthComponent>(TEXT("HealthComponent"));

	static ConstructorHelpers::FObjectFinder<UInputAction> FireFinder(
		TEXT("/Game/Variant_Shooter/Input/Actions/IA_Shoot.IA_Shoot"));
	if (FireFinder.Succeeded())
	{
		FireAction = FireFinder.Object;
	}
}

void ASanctumCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (UWorld* World = GetWorld())
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.Owner = this;
		SpawnParams.Instigator = this;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ASanctumRifle* Rifle = World->SpawnActor<ASanctumRifle>(GetActorLocation(), GetActorRotation(), SpawnParams))
		{
			EquippedRifle = Rifle;
			Rifle->InitWeapon(this);
			ApplyCurrentWeaponDefinition();
			if (const UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
			{
				Rifle->ApplyComputedStats(RunSub->GetStats());
			}
		}
	}

	if (UERWeaponSubsystem* WeaponSub = UERWeaponSubsystem::Get(this))
	{
		WeaponChangedHandle = WeaponSub->OnEquippedWeaponChanged.AddUObject(this, &ASanctumCharacter::HandleEquippedWeaponChanged);
	}

	if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		HandleStatsRecalculated(RunSub->GetStats());
		StatsChangedHandle = RunSub->OnStatsRecalculated.AddUObject(this, &ASanctumCharacter::HandleStatsRecalculated);
	}
}

void ASanctumCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		if (StatsChangedHandle.IsValid())
		{
			RunSub->OnStatsRecalculated.Remove(StatsChangedHandle);
			StatsChangedHandle.Reset();
		}
	}
	if (UERWeaponSubsystem* WeaponSub = UERWeaponSubsystem::Get(this))
	{
		if (WeaponChangedHandle.IsValid())
		{
			WeaponSub->OnEquippedWeaponChanged.Remove(WeaponChangedHandle);
			WeaponChangedHandle.Reset();
		}
	}
	if (EquippedRifle)
	{
		EquippedRifle->Destroy();
		EquippedRifle = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void ASanctumCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		if (FireAction)
		{
			EnhancedInput->BindAction(FireAction, ETriggerEvent::Started, this, &ASanctumCharacter::DoStartFiring);
			EnhancedInput->BindAction(FireAction, ETriggerEvent::Completed, this, &ASanctumCharacter::DoStopFiring);
		}
	}
}

float ASanctumCharacter::TakeDamage(
	float DamageAmount,
	FDamageEvent const& DamageEvent,
	AController* EventInstigator,
	AActor* DamageCauser)
{
	const float SuperApplied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (!HealthComponent || DamageAmount <= 0.f)
	{
		return SuperApplied;
	}
	const int32 Applied = HealthComponent->ApplyDamage(FMath::Max(1, FMath::RoundToInt(DamageAmount)), DamageCauser);
	return FMath::Max(SuperApplied, float(Applied));
}

void ASanctumCharacter::HandleStatsRecalculated(const FERComputedStats& Stats)
{
	MoveSpeedMultiplier = Stats.MoveSpeedMult;
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->MaxWalkSpeed = (bSprinting ? SprintSpeed : WalkSpeed) * MoveSpeedMultiplier;
	}
	if (EquippedRifle)
	{
		EquippedRifle->ApplyComputedStats(Stats);
	}
}

FName ASanctumCharacter::GetEquippedWeaponId() const
{
	return EquippedRifle ? EquippedRifle->GetWeaponId() : NAME_None;
}

void ASanctumCharacter::ApplyCurrentWeaponDefinition()
{
	if (!EquippedRifle)
	{
		return;
	}
	const UERWeaponSubsystem* WeaponSub = UERWeaponSubsystem::Get(this);
	const FName WeaponId = WeaponSub ? WeaponSub->GetEquippedWeaponId() : UERWeaponSubsystem::GetDefaultWeaponId();
	if (const FERWeaponRow* Row = ER::Campaign::FERWeaponCatalog::Get().FindWeapon(WeaponId))
	{
		EquippedRifle->ApplyWeaponDefinition(WeaponId, *Row);
	}
}

void ASanctumCharacter::HandleEquippedWeaponChanged(FName WeaponId)
{
	if (!EquippedRifle)
	{
		return;
	}
	if (const FERWeaponRow* Row = ER::Campaign::FERWeaponCatalog::Get().FindWeapon(WeaponId))
	{
		EquippedRifle->ApplyWeaponDefinition(WeaponId, *Row);
		if (const UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
		{
			EquippedRifle->ApplyComputedStats(RunSub->GetStats());
		}
	}
}

bool ASanctumCharacter::CanFireWeapon() const
{
	const APlayerController* PC = GetController<APlayerController>();
	if (PC && PC->bShowMouseCursor)
	{
		return false;
	}
	if (const AERLayerGameModeBase* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AERLayerGameModeBase>() : nullptr)
	{
		return GM->IsCombatActive();
	}
	return true;
}

void ASanctumCharacter::DoStartFiring()
{
	if (EquippedRifle && CanFireWeapon())
	{
		EquippedRifle->StartFiring();
	}
}

void ASanctumCharacter::DoStopFiring()
{
	if (EquippedRifle)
	{
		EquippedRifle->StopFiring();
	}
}

void ASanctumCharacter::DoReload()
{
	if (EquippedRifle)
	{
		EquippedRifle->StartReload();
	}
}

bool ASanctumCharacter::GetWeaponHUDState(bool& bOutReloading, float& OutReloadProgress, int32& OutBullets, int32& OutMagazineSize) const
{
	if (!EquippedRifle)
	{
		return false;
	}
	bOutReloading = EquippedRifle->IsReloading();
	OutReloadProgress = EquippedRifle->GetReloadProgress();
	OutBullets = EquippedRifle->GetBulletCount();
	OutMagazineSize = EquippedRifle->GetMagazineSize();
	return true;
}

FVector ASanctumCharacter::GetWeaponTargetLocation() const
{
	const UCameraComponent* Cam = GetFirstPersonCameraComponent();
	if (!Cam)
	{
		return GetActorLocation() + GetActorForwardVector() * MaxAimDistance;
	}
	const FVector Start = Cam->GetComponentLocation();
	const FVector End = Start + (Cam->GetForwardVector() * MaxAimDistance);

	FHitResult OutHit;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(SanctumAim), false, this);
	if (GetWorld() && GetWorld()->LineTraceSingleByChannel(OutHit, Start, End, ECC_Visibility, QueryParams) && OutHit.bBlockingHit)
	{
		return OutHit.ImpactPoint;
	}
	return End;
}

void ASanctumCharacter::PlayFiringMontage(UAnimMontage* Montage)
{
	if (Montage && GetFirstPersonMesh())
	{
		if (UAnimInstance* Anim = GetFirstPersonMesh()->GetAnimInstance())
		{
			Anim->Montage_Play(Montage);
		}
	}
}

void ASanctumCharacter::AddWeaponRecoil(float Recoil)
{
	AddControllerPitchInput(Recoil);
}
