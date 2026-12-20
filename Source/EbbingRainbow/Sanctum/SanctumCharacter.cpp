#include "Sanctum/SanctumCharacter.h"
#include "Campaign/ERHealthComponent.h"
#include "Campaign/ERLayerGameModeBase.h"
#include "Campaign/ERRunSubsystem.h"
#include "Sanctum/SanctumRifle.h"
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
			if (const UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
			{
				Rifle->ApplyComputedStats(RunSub->GetStats());
			}
		}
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
