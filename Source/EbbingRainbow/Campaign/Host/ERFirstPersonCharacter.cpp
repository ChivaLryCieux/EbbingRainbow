#include "Campaign/Host/ERFirstPersonCharacter.h"
#include "Animation/AnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UnrealType.h"

AERFirstPersonCharacter::AERFirstPersonCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(34.f, 96.0f);

	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	FirstPersonCameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	// Match the standing eye socket without inheriting head motion from full-body montages.
	FirstPersonCameraComponent->SetupAttachment(GetRootComponent());
	FirstPersonCameraComponent->SetRelativeLocation(FVector(-3.45, 0., BaseEyeHeight));
	FirstPersonCameraComponent->bUsePawnControlRotation = true;
	FirstPersonCameraComponent->bEnableFirstPersonFieldOfView = true;
	FirstPersonCameraComponent->bEnableFirstPersonScale = true;
	FirstPersonCameraComponent->FirstPersonFieldOfView = 70.0f;
	FirstPersonCameraComponent->FirstPersonScale = 0.6f;

	FirstPersonMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FirstPersonMesh"));
	// Anchor the owner viewmodel directly to the camera so steep look pitch/roll never lifts the arms into the crosshair.
	FirstPersonMesh->SetupAttachment(FirstPersonCameraComponent);
	FirstPersonMesh->SetRelativeLocationAndRotation(FVector(-4.5f, 2.5f, -163.2f), FRotator(0.0f, -90.0f, 0.0f));
	FirstPersonMesh->SetOnlyOwnerSee(true);
	FirstPersonMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	FirstPersonMesh->SetCollisionProfileName(FName("NoCollision"));

	GetMesh()->SetOwnerNoSee(true);
	GetMesh()->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::WorldSpaceRepresentation;
	GetMesh()->SetRelativeLocation(FVector(-10.0f, 0.0f, -96.0f));
	GetMesh()->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> CharacterMeshFinder(
		TEXT("/Game/Characters/Meridian/SK_C3_Paradox/SK_C3_Paradox.SK_C3_Paradox"));
	if (CharacterMeshFinder.Succeeded())
	{
		GetMesh()->SetSkeletalMesh(CharacterMeshFinder.Object);
		FirstPersonMesh->SetSkeletalMesh(CharacterMeshFinder.Object);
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
	static ConstructorHelpers::FObjectFinder<UInputAction> SprintFinder(TEXT("/Game/Input/Actions/IA_Sprint.IA_Sprint"));
	if (JumpFinder.Succeeded()) { JumpAction = JumpFinder.Object; }
	if (MoveFinder.Succeeded()) { MoveAction = MoveFinder.Object; }
	if (LookFinder.Succeeded()) { LookAction = LookFinder.Object; }
	if (MouseLookFinder.Succeeded()) { MouseLookAction = MouseLookFinder.Object; }
	if (SprintFinder.Succeeded()) { SprintAction = SprintFinder.Object; }
}

void AERFirstPersonCharacter::BeginPlay()
{
	Super::BeginPlay();

	BindFirstPersonAnimRefs();
	// The owner uses a full Manny pose. Keep the animated head out of the fixed eye.
	if (FirstPersonMesh)
	{
		FirstPersonMesh->HideBoneByName(TEXT("neck_01"), EPhysBodyOp::PBO_None);
	}
}

void AERFirstPersonCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		if (JumpAction)
		{
			EnhancedInput->BindAction(JumpAction, ETriggerEvent::Started, this, &AERFirstPersonCharacter::DoJumpStart);
			EnhancedInput->BindAction(JumpAction, ETriggerEvent::Completed, this, &AERFirstPersonCharacter::DoJumpEnd);
		}
		if (MoveAction)
		{
			EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AERFirstPersonCharacter::MoveInput);
		}
		if (LookAction)
		{
			EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &AERFirstPersonCharacter::LookInput);
		}
		if (MouseLookAction)
		{
			EnhancedInput->BindAction(MouseLookAction, ETriggerEvent::Triggered, this, &AERFirstPersonCharacter::LookInput);
		}
		if (SprintAction)
		{
			EnhancedInput->BindAction(SprintAction, ETriggerEvent::Started, this, &AERFirstPersonCharacter::DoSprintStart);
			EnhancedInput->BindAction(SprintAction, ETriggerEvent::Completed, this, &AERFirstPersonCharacter::DoSprintEnd);
		}
	}

	if (PlayerInputComponent)
	{
		PlayerInputComponent->BindKey(EKeys::LeftShift, IE_Pressed, this, &AERFirstPersonCharacter::DoSprintStart);
		PlayerInputComponent->BindKey(EKeys::LeftShift, IE_Released, this, &AERFirstPersonCharacter::DoSprintEnd);
		PlayerInputComponent->BindKey(EKeys::RightShift, IE_Pressed, this, &AERFirstPersonCharacter::DoSprintStart);
		PlayerInputComponent->BindKey(EKeys::RightShift, IE_Released, this, &AERFirstPersonCharacter::DoSprintEnd);
	}
}

bool AERFirstPersonCharacter::IsFirstPersonInputBlocked() const
{
	const APlayerController* PC = GetController<APlayerController>();
	return PC && (PC->bShowMouseCursor || PC->IsMoveInputIgnored());
}

void AERFirstPersonCharacter::MoveInput(const FInputActionValue& Value)
{
	const FVector2D MovementVector = Value.Get<FVector2D>();
	DoMove(MovementVector.X, MovementVector.Y);
}

void AERFirstPersonCharacter::LookInput(const FInputActionValue& Value)
{
	const FVector2D LookAxisVector = Value.Get<FVector2D>();
	DoAim(LookAxisVector.X, LookAxisVector.Y);
}

void AERFirstPersonCharacter::DoAim(float Yaw, float Pitch)
{
	if (IsFirstPersonInputBlocked())
	{
		return;
	}
	if (const APlayerController* PC = GetController<APlayerController>())
	{
		if (PC->IsLookInputIgnored())
		{
			return;
		}
		AddControllerYawInput(Yaw);
		AddControllerPitchInput(Pitch);
	}
}

void AERFirstPersonCharacter::DoMove(float Right, float Forward)
{
	if (IsFirstPersonInputBlocked())
	{
		return;
	}
	if (GetController())
	{
		AddMovementInput(GetActorRightVector(), Right);
		AddMovementInput(GetActorForwardVector(), Forward);
	}
}

void AERFirstPersonCharacter::DoJumpStart()
{
	if (IsFirstPersonInputBlocked())
	{
		return;
	}
	Jump();
}

void AERFirstPersonCharacter::DoJumpEnd()
{
	StopJumping();
}

void AERFirstPersonCharacter::SetSprinting(bool bSprint)
{
	const APlayerController* PC = GetController<APlayerController>();
	const bool bShiftHeld = PC && (PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift));
	// Ignore spurious Completed from IA_Sprint's InputTriggerPressed when Shift is still held.
	if (!bSprint && bShiftHeld)
	{
		return;
	}

	bSprinting = bSprint && !IsFirstPersonInputBlocked();
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->MaxWalkSpeed = (bSprinting ? SprintSpeed : WalkSpeed) * MoveSpeedMultiplier;
	}
}

void AERFirstPersonCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (FirstPersonMesh && FirstPersonMesh->GetAnimInstance() != LastBoundFPAnim.Get())
	{
		BindFirstPersonAnimRefs();
	}

	UpdateMovementFeedback(DeltaSeconds);
}

void AERFirstPersonCharacter::UpdateMovementFeedback(float DeltaSeconds)
{
	if (const APlayerController* PC = GetController<APlayerController>())
	{
		const bool bShiftDown = PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift);
		const bool bWantSprint = bShiftDown && !IsFirstPersonInputBlocked();
		if (bSprinting != bWantSprint)
		{
			bSprinting = bWantSprint;
			if (UCharacterMovementComponent* Move = GetCharacterMovement())
			{
				Move->MaxWalkSpeed = (bSprinting ? SprintSpeed : WalkSpeed) * MoveSpeedMultiplier;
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

void AERFirstPersonCharacter::BindFirstPersonAnimRefs()
{
	UAnimInstance* Anim = FirstPersonMesh ? FirstPersonMesh->GetAnimInstance() : nullptr;
	if (!Anim)
	{
		return;
	}
	LastBoundFPAnim = Anim;

	if (FObjectPropertyBase* CamProp = FindFProperty<FObjectPropertyBase>(Anim->GetClass(), TEXT("First Person Camera")))
	{
		CamProp->SetObjectPropertyValue_InContainer(Anim, FirstPersonCameraComponent.Get());
	}
	if (FObjectPropertyBase* MeshProp = FindFProperty<FObjectPropertyBase>(Anim->GetClass(), TEXT("First Person Mesh")))
	{
		MeshProp->SetObjectPropertyValue_InContainer(Anim, FirstPersonMesh.Get());
	}
}
