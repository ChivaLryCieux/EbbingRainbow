#include "Sanctum/SanctumCharacter.h"
#include "Sanctum/SanctumGameMode.h"
#include "Sanctum/SanctumRifle.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UnrealType.h"

ASanctumCharacter::ASanctumCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(34.f, 96.0f);

	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	FirstPersonMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FirstPersonMesh"));
	FirstPersonMesh->SetupAttachment(GetMesh());
	FirstPersonMesh->SetOnlyOwnerSee(true);
	FirstPersonMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	FirstPersonMesh->SetCollisionProfileName(FName("NoCollision"));

	FirstPersonCameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	// Match the standing eye socket without inheriting head motion from full-body montages.
	FirstPersonCameraComponent->SetupAttachment(GetRootComponent());
	FirstPersonCameraComponent->SetRelativeLocation(FVector(-3.45, 0., BaseEyeHeight));
	FirstPersonCameraComponent->bUsePawnControlRotation = true;
	FirstPersonCameraComponent->bEnableFirstPersonFieldOfView = true;
	FirstPersonCameraComponent->bEnableFirstPersonScale = true;
	FirstPersonCameraComponent->FirstPersonFieldOfView = 70.0f;
	FirstPersonCameraComponent->FirstPersonScale = 0.6f;

	GetMesh()->SetOwnerNoSee(true);
	GetMesh()->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::WorldSpaceRepresentation;
	GetMesh()->SetRelativeLocation(FVector(-10.0f, 0.0f, -96.0f));
	GetMesh()->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> MannyFinder(
		TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	if (MannyFinder.Succeeded())
	{
		GetMesh()->SetSkeletalMesh(MannyFinder.Object);
		FirstPersonMesh->SetSkeletalMesh(MannyFinder.Object);
	}

	static ConstructorHelpers::FObjectFinder<UClass> UnarmedAnimFinder(
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed_C"));
	if (UnarmedAnimFinder.Succeeded())
	{
		GetMesh()->SetAnimInstanceClass(UnarmedAnimFinder.Object);
	}

	static ConstructorHelpers::FObjectFinder<UClass> FPAnimFinder(
		TEXT("/Game/FirstPerson/Anims/ABP_FP_Copy.ABP_FP_Copy_C"));
	if (FPAnimFinder.Succeeded())
	{
		FirstPersonMesh->SetAnimInstanceClass(FPAnimFinder.Object);
	}

	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->MaxWalkSpeed = WalkSpeed;
		Move->MaxAcceleration = 3600.0f;
		Move->BrakingDecelerationWalking = 3200.0f;
		Move->BrakingDecelerationFalling = 1500.0f;
		Move->GroundFriction = 9.0f;
		Move->JumpZVelocity = 460.0f;
		Move->AirControl = 0.5f;
		Move->GravityScale = 1.5f;
		Move->MaxStepHeight = 70.0f;
		Move->SetWalkableFloorAngle(58.0f);
		Move->bOrientRotationToMovement = false;
		Move->RotationRate = FRotator(0.0f, 600.0f, 0.0f);
	}

	static ConstructorHelpers::FObjectFinder<UInputAction> JumpFinder(TEXT("/Game/Input/Actions/IA_Jump.IA_Jump"));
	static ConstructorHelpers::FObjectFinder<UInputAction> MoveFinder(TEXT("/Game/Input/Actions/IA_Move.IA_Move"));
	static ConstructorHelpers::FObjectFinder<UInputAction> LookFinder(TEXT("/Game/Input/Actions/IA_Look.IA_Look"));
	static ConstructorHelpers::FObjectFinder<UInputAction> MouseLookFinder(TEXT("/Game/Input/Actions/IA_MouseLook.IA_MouseLook"));
	static ConstructorHelpers::FObjectFinder<UInputAction> FireFinder(TEXT("/Game/Variant_Shooter/Input/Actions/IA_Shoot.IA_Shoot"));
	static ConstructorHelpers::FObjectFinder<UInputAction> SprintFinder(TEXT("/Game/Input/Actions/IA_Sprint.IA_Sprint"));
	if (JumpFinder.Succeeded()) { JumpAction = JumpFinder.Object; }
	if (MoveFinder.Succeeded()) { MoveAction = MoveFinder.Object; }
	if (LookFinder.Succeeded()) { LookAction = LookFinder.Object; }
	if (MouseLookFinder.Succeeded()) { MouseLookAction = MouseLookFinder.Object; }
	if (FireFinder.Succeeded()) { FireAction = FireFinder.Object; }
	if (SprintFinder.Succeeded()) { SprintAction = SprintFinder.Object; }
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
		}
	}
	BindFirstPersonAnimRefs();
	// The owner uses a full Manny pose. Keep the animated head out of the fixed eye.
	FirstPersonMesh->HideBoneByName(TEXT("neck_01"), EPhysBodyOp::PBO_None);
}

void ASanctumCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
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
		if (JumpAction)
		{
			EnhancedInput->BindAction(JumpAction, ETriggerEvent::Started, this, &ASanctumCharacter::DoJumpStart);
			EnhancedInput->BindAction(JumpAction, ETriggerEvent::Completed, this, &ASanctumCharacter::DoJumpEnd);
		}
		if (MoveAction)
		{
			EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ASanctumCharacter::MoveInput);
		}
		if (LookAction)
		{
			EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &ASanctumCharacter::LookInput);
		}
		if (MouseLookAction)
		{
			EnhancedInput->BindAction(MouseLookAction, ETriggerEvent::Triggered, this, &ASanctumCharacter::LookInput);
		}
		if (FireAction)
		{
			EnhancedInput->BindAction(FireAction, ETriggerEvent::Started, this, &ASanctumCharacter::DoStartFiring);
			EnhancedInput->BindAction(FireAction, ETriggerEvent::Completed, this, &ASanctumCharacter::DoStopFiring);
		}
		if (SprintAction)
		{
			EnhancedInput->BindAction(SprintAction, ETriggerEvent::Started, this, &ASanctumCharacter::DoSprintStart);
			EnhancedInput->BindAction(SprintAction, ETriggerEvent::Completed, this, &ASanctumCharacter::DoSprintEnd);
		}
	}

	if (PlayerInputComponent)
	{
		PlayerInputComponent->BindKey(EKeys::LeftShift, IE_Pressed, this, &ASanctumCharacter::DoSprintStart);
		PlayerInputComponent->BindKey(EKeys::LeftShift, IE_Released, this, &ASanctumCharacter::DoSprintEnd);
		PlayerInputComponent->BindKey(EKeys::RightShift, IE_Pressed, this, &ASanctumCharacter::DoSprintStart);
		PlayerInputComponent->BindKey(EKeys::RightShift, IE_Released, this, &ASanctumCharacter::DoSprintEnd);
	}
}

void ASanctumCharacter::MoveInput(const FInputActionValue& Value)
{
	const FVector2D MovementVector = Value.Get<FVector2D>();
	DoMove(MovementVector.X, MovementVector.Y);
}

void ASanctumCharacter::LookInput(const FInputActionValue& Value)
{
	const FVector2D LookAxisVector = Value.Get<FVector2D>();
	DoAim(LookAxisVector.X, LookAxisVector.Y);
}

void ASanctumCharacter::DoAim(float Yaw, float Pitch)
{
	if (const APlayerController* PC = GetController<APlayerController>())
	{
		if (PC->bShowMouseCursor || PC->IsLookInputIgnored())
		{
			return;
		}
		AddControllerYawInput(Yaw);
		AddControllerPitchInput(Pitch);
	}
}

void ASanctumCharacter::DoMove(float Right, float Forward)
{
	if (GetController())
	{
		AddMovementInput(GetActorRightVector(), Right);
		AddMovementInput(GetActorForwardVector(), Forward);
	}
}

void ASanctumCharacter::DoJumpStart()
{
	Jump();
}

void ASanctumCharacter::DoJumpEnd()
{
	StopJumping();
}

void ASanctumCharacter::SetSprinting(bool bSprint)
{
	const APlayerController* PC = GetController<APlayerController>();
	const bool bShiftHeld = PC && (PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift));
	// Ignore spurious Completed from IA_Sprint's InputTriggerPressed when Shift is still held.
	if (!bSprint && bShiftHeld)
	{
		return;
	}

	const bool bBlocked = PC && (PC->IsMoveInputIgnored() || PC->bShowMouseCursor);
	bSprinting = bSprint && !bBlocked;
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->MaxWalkSpeed = bSprinting ? SprintSpeed : WalkSpeed;
	}
}

void ASanctumCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (FirstPersonMesh && FirstPersonMesh->GetAnimInstance() != LastBoundFPAnim.Get())
	{
		BindFirstPersonAnimRefs();
	}

	UpdateMovementFeedback(DeltaSeconds);
}

void ASanctumCharacter::UpdateMovementFeedback(float DeltaSeconds)
{
	if (const APlayerController* PC = GetController<APlayerController>())
	{
		const bool bShiftDown = PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift);
		const bool bBlocked = PC->IsMoveInputIgnored() || PC->bShowMouseCursor;
		const bool bWantSprint = bShiftDown && !bBlocked;
		if (bSprinting != bWantSprint)
		{
			bSprinting = bWantSprint;
			if (UCharacterMovementComponent* Move = GetCharacterMovement())
			{
				Move->MaxWalkSpeed = bSprinting ? SprintSpeed : WalkSpeed;
			}
		}
	}

	if (UCameraComponent* Cam = GetFirstPersonCameraComponent())
	{
		const bool bMovingFast = bSprinting && GetVelocity().SizeSquared2D() > FMath::Square(200.0f);
		const float TargetFOV = bMovingFast ? SprintFOV : BaseFOV;
		Cam->SetFieldOfView(FMath::FInterpTo(Cam->FieldOfView, TargetFOV, DeltaSeconds, 10.0f));
	}
}

bool ASanctumCharacter::CanFireWeapon() const
{
	const APlayerController* PC = GetController<APlayerController>();
	if (PC && PC->bShowMouseCursor)
	{
		return false;
	}
	if (const ASanctumGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ASanctumGameMode>() : nullptr)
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

FVector ASanctumCharacter::GetWeaponTargetLocation() const
{
	const FVector Start = FirstPersonCameraComponent->GetComponentLocation();
	const FVector End = Start + (FirstPersonCameraComponent->GetForwardVector() * MaxAimDistance);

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
	if (Montage && FirstPersonMesh)
	{
		if (UAnimInstance* Anim = FirstPersonMesh->GetAnimInstance())
		{
			Anim->Montage_Play(Montage);
		}
	}
}

void ASanctumCharacter::AddWeaponRecoil(float Recoil)
{
	AddControllerPitchInput(Recoil);
}

void ASanctumCharacter::BindFirstPersonAnimRefs()
{
	UAnimInstance* Anim = FirstPersonMesh ? FirstPersonMesh->GetAnimInstance() : nullptr;
	if (!Anim)
	{
		return;
	}
	LastBoundFPAnim = Anim;

	// ABP_FP_Weapon casts TryGetPawnOwner() to Legacy LegionCommanderCharacter in BlueprintBeginPlay;
	// populate its camera/mesh properties directly so SanctumCharacter stays decoupled from Legacy.
	if (FObjectPropertyBase* CamProp = FindFProperty<FObjectPropertyBase>(Anim->GetClass(), TEXT("First Person Camera")))
	{
		CamProp->SetObjectPropertyValue_InContainer(Anim, FirstPersonCameraComponent.Get());
	}
	if (FObjectPropertyBase* MeshProp = FindFProperty<FObjectPropertyBase>(Anim->GetClass(), TEXT("First Person Mesh")))
	{
		MeshProp->SetObjectPropertyValue_InContainer(Anim, FirstPersonMesh.Get());
	}
}
