// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/DroneSystem/RecyclePlayerController.h"

#include "Legacy/DroneSystem/RecycleGameMode.h"
#include "Legacy/DroneSystem/RecycleHUD.h"
#include "Legacy/DroneSystem/RecycleJunkActor.h"
#include "Legacy/DroneSystem/RecycleEnemyDrone.h"
#include "Legacy/DroneSystem/RecycleSoundscapeSubsystem.h"
#include "Legacy/DroneSystem/RecycleUpgradeSubsystem.h"
#include "Camera/CameraComponent.h"
#include "Components/SpotLightComponent.h"
#include "Core/ERLog.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Legacy/Legion/FPS/LegionCommanderCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputMappingContext.h"

ARecyclePlayerController::ARecyclePlayerController()
{
	bShowMouseCursor = false;
	bEnableClickEvents = false;
	bEnableMouseOverEvents = false;
	DefaultMappingContext = TSoftObjectPtr<UInputMappingContext>(
		FSoftObjectPath(TEXT("/Game/Input/IMC_Default.IMC_Default")));
	MouseLookMappingContext = TSoftObjectPtr<UInputMappingContext>(
		FSoftObjectPath(TEXT("/Game/Input/IMC_MouseLook.IMC_MouseLook")));
	WeaponsMappingContext = TSoftObjectPtr<UInputMappingContext>(
		FSoftObjectPath(TEXT("/Game/Variant_Shooter/Input/IMC_Weapons.IMC_Weapons")));
}

void ARecyclePlayerController::BeginPlay()
{
	Super::BeginPlay();
	SetDeploymentInputLocked(true);
	if (URecycleUpgradeSubsystem* Upgrades = URecycleUpgradeSubsystem::Get(this))
	{
		UpgradesChangedHandle = Upgrades->OnUpgradesChanged.AddUObject(this, &ARecyclePlayerController::HandleUpgradesChanged);
	}
}

void ARecyclePlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UpgradesChangedHandle.IsValid())
	{
		if (URecycleUpgradeSubsystem* Upgrades = URecycleUpgradeSubsystem::Get(this))
		{
			Upgrades->OnUpgradesChanged.Remove(UpgradesChangedHandle);
		}
		UpgradesChangedHandle.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

void ARecyclePlayerController::SetDeploymentInputLocked(bool bLocked)
{
	const bool bChanged = bDeploymentInputLocked != bLocked;
	bDeploymentInputLocked = bLocked;
	if (bLocked)
	{
		SetInputContextsActive(false);
		// SetIgnoreMoveInput/SetIgnoreLookInput 是堆栈计数; 只有首次锁定时叠加,
		// 否则 BeginPlay 与 HUD 各锁一次会让解锁时残留一层忽略状态。
		if (bChanged)
		{
			SetIgnoreMoveInput(true);
			SetIgnoreLookInput(true);
		}
		bShowMouseCursor = true;
		bEnableClickEvents = true;
		bEnableMouseOverEvents = true;
		CurrentMouseCursor = EMouseCursor::Default;
		FInputModeUIOnly Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(Mode);
	}
	else if (!bStockOverlayOpen)
	{
		ResetIgnoreMoveInput();
		ResetIgnoreLookInput();
		bShowMouseCursor = false;
		bEnableClickEvents = false;
		bEnableMouseOverEvents = false;
		SetInputMode(FInputModeGameOnly());
		SetInputContextsActive(true);
	}
	if (bChanged)
	{
		UE_LOG(LogERRecycle, Log, TEXT("[RecycleInput] lock=%d moveIgnored=%d lookIgnored=%d contexts=%d cursor=%d"),
			(int32)bLocked, (int32)IsMoveInputIgnored(), (int32)IsLookInputIgnored(), (int32)bInputContextsActive, (int32)bShowMouseCursor);
	}
}

void ARecyclePlayerController::SetStockOverlayInput(bool bOverlayOpen)
{
	if (bStockOverlayOpen == bOverlayOpen) { return; }
	bStockOverlayOpen = bOverlayOpen;
	if (!bOverlayOpen)
	{
		LastStockClosedTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	}
	if (bDeploymentInputLocked || bMissionFinishedInput) { return; }

	if (bOverlayOpen)
	{
		SetInputContextsActive(false);
		SetIgnoreMoveInput(true);
		SetIgnoreLookInput(true);
		bShowMouseCursor = true;
		bEnableClickEvents = true;
		bEnableMouseOverEvents = true;
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(Mode);
	}
	else
	{
		ResetIgnoreMoveInput();
		ResetIgnoreLookInput();
		bShowMouseCursor = false;
		bEnableClickEvents = false;
		bEnableMouseOverEvents = false;
		SetInputMode(FInputModeGameOnly());
		SetInputContextsActive(true);
	}
}

void ARecyclePlayerController::SetMissionFinishedInput(bool bFinished)
{
	bMissionFinishedInput = bFinished;
	if (!bFinished) { return; }

	bStockOverlayOpen = false;
	SetInputContextsActive(false);
	SetIgnoreMoveInput(true);
	SetIgnoreLookInput(true);
	bShowMouseCursor = true;
	bEnableClickEvents = true;
	bEnableMouseOverEvents = true;
	CurrentMouseCursor = EMouseCursor::Default;
	FInputModeUIOnly Mode;
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);
}

void ARecyclePlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	bBaseCamCaptured = false;
	bStealthCrouched = false;
	bMissionFinishedInput = false;
	CrouchCameraDip = 0.0f;
	LastObservedBullets = -1;
	TacticalFlashlight = nullptr;
	if (ALegionCommanderCharacter* Commander = Cast<ALegionCommanderCharacter>(InPawn))
	{
		Commander->OnBulletCountUpdated.AddUniqueDynamic(this, &ARecyclePlayerController::HandleWeaponBulletUpdated);
	}
	SetInputContextsActive(!bDeploymentInputLocked);
	EnsureTacticalFlashlight();
}

void ARecyclePlayerController::SetInputContextsActive(bool bActive)
{
	if (bInputContextsActive == bActive || !IsLocalPlayerController()) { return; }
	UEnhancedInputLocalPlayerSubsystem* Subsystem =
		ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
	if (!Subsystem) { return; }

	for (const TSoftObjectPtr<UInputMappingContext>& Ctx : { DefaultMappingContext, MouseLookMappingContext, WeaponsMappingContext })
	{
		if (bActive)
		{
			if (UInputMappingContext* MC = Ctx.LoadSynchronous()) { Subsystem->AddMappingContext(MC, 0); }
		}
		else if (UInputMappingContext* MC = Ctx.Get())
		{
			Subsystem->RemoveMappingContext(MC);
		}
	}
	bInputContextsActive = bActive;
}

void ARecyclePlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (!InputComponent) { return; }
	InputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &ARecyclePlayerController::OnCommandPickup);
	InputComponent->BindKey(EKeys::Q, IE_Pressed, this, &ARecyclePlayerController::OnScanPulse);
	InputComponent->BindKey(EKeys::E, IE_Pressed, this, &ARecyclePlayerController::OnInteractBeacon);
	InputComponent->BindKey(EKeys::M, IE_Pressed, this, &ARecyclePlayerController::OnFinishEarly);
	InputComponent->BindKey(EKeys::Tab, IE_Pressed, this, &ARecyclePlayerController::OnToggleStockMarket);
	InputComponent->BindKey(EKeys::F, IE_Pressed, this, &ARecyclePlayerController::OnToggleFlashlight);
	InputComponent->BindKey(EKeys::C, IE_Pressed, this, &ARecyclePlayerController::OnToggleCrouch);
	InputComponent->BindKey(EKeys::LeftControl, IE_Pressed, this, &ARecyclePlayerController::OnHoldCrouchPressed);
	InputComponent->BindKey(EKeys::LeftControl, IE_Released, this, &ARecyclePlayerController::OnHoldCrouchReleased);
	SetInputContextsActive(!bDeploymentInputLocked && !bStockOverlayOpen);
}

void ARecyclePlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (bDeploymentInputLocked || bStockOverlayOpen || bMissionFinishedInput)
	{
		FocusedJunk = nullptr;
		FocusedEnemy = nullptr;
		return;
	}
	UpdateFocusedJunk();
	UpdateCameraFeel(DeltaTime);
}

void ARecyclePlayerController::UpdateFocusedJunk()
{
	FocusedJunk = nullptr;
	FocusedEnemy = nullptr;
	UWorld* World = GetWorld();
	if (!World) { return; }

	FVector ViewLoc;
	FRotator ViewRot;
	GetPlayerViewPoint(ViewLoc, ViewRot);
	const FVector ViewDir = ViewRot.Vector();
	const float MaxDistance = 650.0f;
	const float MaxEnemyDistance = 4500.0f;

	FHitResult EnemyHit;
	FCollisionQueryParams EnemyParams(SCENE_QUERY_STAT(RecycleEnemyFocus), false);
	EnemyParams.AddIgnoredActor(GetPawn());
	if (World->LineTraceSingleByChannel(EnemyHit, ViewLoc, ViewLoc + ViewDir * MaxEnemyDistance, ECC_Visibility, EnemyParams))
	{
		FocusedEnemy = Cast<ARecycleEnemyDrone>(EnemyHit.GetActor());
	}

	const FVector End = ViewLoc + ViewDir * MaxDistance;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RecyclePickupFocus), false);
	Params.AddIgnoredActor(GetPawn());
	if (World->LineTraceSingleByChannel(Hit, ViewLoc, End, ECC_Visibility, Params))
	{
		FocusedJunk = Cast<ARecycleJunkActor>(Hit.GetActor());
		if (FocusedJunk.IsValid()) { return; }
	}

	ARecycleGameMode* GM = Cast<ARecycleGameMode>(World->GetAuthGameMode());
	if (!GM) { return; }

	ARecycleJunkActor* BestJunk = nullptr;
	float BestAngleDeg = 18.0f;
	for (ARecycleJunkActor* Junk : GM->GetJunkItems())
	{
		if (!Junk || !Junk->IsAvailableForPickup()) { continue; }
		const FVector ToJunk = Junk->GetActorLocation() - ViewLoc;
		const float Distance = ToJunk.Size();
		if (Distance > MaxDistance || Distance <= KINDA_SMALL_NUMBER) { continue; }

		const float AngleDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(ViewDir, ToJunk / Distance), -1.0f, 1.0f)));
		if (AngleDeg > BestAngleDeg) { continue; }

		FHitResult OcclusionHit;
		FCollisionQueryParams OcclusionParams(SCENE_QUERY_STAT(RecyclePickupAssist), false);
		OcclusionParams.AddIgnoredActor(GetPawn());
		OcclusionParams.AddIgnoredActor(Junk);
		if (World->LineTraceSingleByChannel(OcclusionHit, ViewLoc, Junk->GetActorLocation(), ECC_WorldStatic, OcclusionParams)) { continue; }

		BestAngleDeg = AngleDeg;
		BestJunk = Junk;
	}
	FocusedJunk = BestJunk;
}

void ARecyclePlayerController::UpdateCameraFeel(float DeltaTime)
{
	ALegionCommanderCharacter* Commander = Cast<ALegionCommanderCharacter>(GetPawn());
	if (!Commander) { return; }
	UCameraComponent* Cam = Commander->GetFirstPersonCameraComponent();
	if (!Cam) { return; }

	EnsureTacticalFlashlight();

	if (!bBaseCamCaptured)
	{
		bBaseCamCaptured = true;
		BaseCamRelLoc = Cam->GetRelativeLocation();
	}

	UCharacterMovementComponent* Move = Commander->GetCharacterMovement();
	if (Move)
	{
		if (Move->MaxWalkSpeed > 950.0f)
		{
			// 疾跑状态自动解除蹲伏潜行
			bStealthCrouched = false;
		}
		else
		{
			const URecycleUpgradeSubsystem* Upgrades = URecycleUpgradeSubsystem::Get(this);
			const float CrouchSpeed = Upgrades ? Upgrades->GetCrouchMoveSpeed() : 310.0f;
			Move->MaxWalkSpeed = bStealthCrouched ? CrouchSpeed : 780.0f;
		}
	}
	const bool bOnGround = !Move || !Move->IsFalling();
	if (!bWasOnGround && bOnGround)
	{
		LandingDipOffset = -3.6f;
	}
	bWasOnGround = bOnGround;
	LandingDipOffset = FMath::FInterpTo(LandingDipOffset, 0.0f, DeltaTime, 11.0f);
	CrouchCameraDip = FMath::FInterpTo(CrouchCameraDip, bStealthCrouched ? -40.0f : 0.0f, DeltaTime, 10.0f);

	const float Speed2D = Commander->GetVelocity().Size2D();
	const float MoveAlpha = FMath::Clamp(Speed2D / 780.0f, 0.0f, 1.8f);
	BreathPhase += DeltaTime * 1.45f;

	FVector TargetOffset(0.0f, 0.0f, FMath::Sin(BreathPhase) * 0.35f + LandingDipOffset + CrouchCameraDip);
	if (bOnGround && MoveAlpha > 0.08f)
	{
		StridePhase += DeltaTime * (7.2f + 2.6f * FMath::Min(MoveAlpha, 1.5f));
		const float BobScale = FMath::Min(MoveAlpha, 1.4f);
		TargetOffset.Y += FMath::Cos(StridePhase * 0.5f) * 0.85f * BobScale;
		TargetOffset.Z += FMath::Sin(StridePhase) * 1.05f * BobScale;
	}

	if (const URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this))
	{
		const float Gust = Soundscape->GetGustIntensity();
		if (Gust > 0.55f)
		{
			const float T = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
			TargetOffset.Y += FMath::Sin(T * 11.5f) * 0.22f * (Gust - 0.55f);
		}
	}

	CurrentCamOffset = FMath::VInterpTo(CurrentCamOffset, TargetOffset, DeltaTime, 14.0f);
	Cam->SetRelativeLocation(BaseCamRelLoc + CurrentCamOffset);
}

void ARecyclePlayerController::OnCommandPickup()
{
	if (bDeploymentInputLocked || bStockOverlayOpen || bMissionFinishedInput) { return; }
	if (ARecycleGameMode* GM = GetWorld() ? Cast<ARecycleGameMode>(GetWorld()->GetAuthGameMode()) : nullptr)
	{
		GM->CommandPickup(FocusedJunk.Get());
	}
}

void ARecyclePlayerController::OnScanPulse()
{
	if (bDeploymentInputLocked || bStockOverlayOpen || bMissionFinishedInput) { return; }
	if (ARecycleGameMode* GM = GetWorld() ? Cast<ARecycleGameMode>(GetWorld()->GetAuthGameMode()) : nullptr)
	{
		GM->TriggerScanPulse();
	}
}

void ARecyclePlayerController::OnInteractBeacon()
{
	if (bDeploymentInputLocked || bStockOverlayOpen || bMissionFinishedInput) { return; }
	if (ARecycleGameMode* GM = GetWorld() ? Cast<ARecycleGameMode>(GetWorld()->GetAuthGameMode()) : nullptr)
	{
		GM->TryStartExtractionHold();
	}
}

void ARecyclePlayerController::OnFinishEarly()
{
	if (bDeploymentInputLocked || bStockOverlayOpen || bMissionFinishedInput) { return; }
	if (ARecycleGameMode* GM = GetWorld() ? Cast<ARecycleGameMode>(GetWorld()->GetAuthGameMode()) : nullptr)
	{
		GM->FinishMissionEarly();
	}
}

void ARecyclePlayerController::OnToggleStockMarket()
{
	if (bDeploymentInputLocked || bMissionFinishedInput) { return; }
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	if (!bStockOverlayOpen && Now - LastStockClosedTime < 0.08f) { return; }
	if (ARecycleHUD* RHUD = Cast<ARecycleHUD>(GetHUD()))
	{
		RHUD->ToggleStockMarketPanel();
	}
}

void ARecyclePlayerController::EnsureTacticalFlashlight()
{
	ALegionCommanderCharacter* Commander = Cast<ALegionCommanderCharacter>(GetPawn());
	UCameraComponent* Cam = Commander ? Commander->GetFirstPersonCameraComponent() : nullptr;
	if (!Commander || !Cam) { return; }
	if (IsValid(TacticalFlashlight) && TacticalFlashlight->GetOwner() == Commander) { return; }

	USpotLightComponent* Light = NewObject<USpotLightComponent>(Commander, TEXT("RecycleTacticalFlashlight"));
	if (!Light) { return; }

	Light->SetMobility(EComponentMobility::Movable);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetSourceRadius(4.0f);
	Light->SetCastShadows(true);
	Light->SetupAttachment(Cam);
	Light->SetRelativeLocation(FVector(28.0f, 14.0f, -8.0f));
	Light->SetRelativeRotation(FRotator::ZeroRotator);
	Light->RegisterComponent();
	Commander->AddInstanceComponent(Light);
	TacticalFlashlight = Light;
	ApplyFlashlightVisuals();
}

bool ARecyclePlayerController::IsFlashlightExposing() const
{
	return FlashlightMode == ERecycleFlashlightMode::ColdWhite
		|| FlashlightMode == ERecycleFlashlightMode::LongBeam;
}

float ARecyclePlayerController::GetFlashlightSpotRadius() const
{
	switch (FlashlightMode)
	{
	case ERecycleFlashlightMode::ColdWhite: return 3500.0f;
	case ERecycleFlashlightMode::LongBeam:  return 4100.0f;
	default:                                return 0.0f;
	}
}

FString ARecyclePlayerController::GetFlashlightModeLabel() const
{
	switch (FlashlightMode)
	{
	case ERecycleFlashlightMode::ColdWhite: return TEXT("冷白");
	case ERecycleFlashlightMode::LongBeam:  return TEXT("聚光");
	case ERecycleFlashlightMode::DarkRed:   return TEXT("暗红");
	default:                                return TEXT("关");
	}
}

void ARecyclePlayerController::ApplyFlashlightVisuals()
{
	if (!IsValid(TacticalFlashlight)) { return; }

	switch (FlashlightMode)
	{
	case ERecycleFlashlightMode::ColdWhite:
		TacticalFlashlight->SetIntensity(1250.0f);
		TacticalFlashlight->SetLightColor(FLinearColor(0.90f, 0.95f, 1.0f, 1.0f));
		TacticalFlashlight->SetAttenuationRadius(4800.0f);
		TacticalFlashlight->SetInnerConeAngle(12.0f);
		TacticalFlashlight->SetOuterConeAngle(28.0f);
		TacticalFlashlight->SetVolumetricScatteringIntensity(1.6f);
		TacticalFlashlight->SetVisibility(true);
		break;

	case ERecycleFlashlightMode::LongBeam:
		TacticalFlashlight->SetIntensity(2400.0f);
		TacticalFlashlight->SetLightColor(FLinearColor(0.95f, 0.98f, 1.0f, 1.0f));
		TacticalFlashlight->SetAttenuationRadius(8200.0f);
		TacticalFlashlight->SetInnerConeAngle(7.0f);
		TacticalFlashlight->SetOuterConeAngle(17.0f);
		TacticalFlashlight->SetVolumetricScatteringIntensity(2.2f);
		TacticalFlashlight->SetVisibility(true);
		break;

	case ERecycleFlashlightMode::DarkRed:
		TacticalFlashlight->SetIntensity(340.0f);
		TacticalFlashlight->SetLightColor(FLinearColor(0.95f, 0.12f, 0.08f, 1.0f));
		TacticalFlashlight->SetAttenuationRadius(2600.0f);
		TacticalFlashlight->SetInnerConeAngle(18.0f);
		TacticalFlashlight->SetOuterConeAngle(36.0f);
		TacticalFlashlight->SetVolumetricScatteringIntensity(0.55f);
		TacticalFlashlight->SetVisibility(true);
		break;

	default:
		TacticalFlashlight->SetVisibility(false);
		break;
	}
}

void ARecyclePlayerController::HandleUpgradesChanged()
{
	const URecycleUpgradeSubsystem* Upgrades = URecycleUpgradeSubsystem::Get(this);
	const int32 Lv = Upgrades ? Upgrades->GetFlashlightLevel() : 0;
	if ((FlashlightMode == ERecycleFlashlightMode::LongBeam && Lv < 1)
		|| (FlashlightMode == ERecycleFlashlightMode::DarkRed && Lv < 2))
	{
		FlashlightMode = ERecycleFlashlightMode::ColdWhite;
	}
	ApplyFlashlightVisuals();
}

void ARecyclePlayerController::OnToggleFlashlight()
{
	if (bDeploymentInputLocked || bStockOverlayOpen || bMissionFinishedInput) { return; }
	EnsureTacticalFlashlight();

	const URecycleUpgradeSubsystem* Upgrades = URecycleUpgradeSubsystem::Get(this);
	const int32 Lv = Upgrades ? Upgrades->GetFlashlightLevel() : 0;
	switch (FlashlightMode)
	{
	case ERecycleFlashlightMode::Off:
		FlashlightMode = ERecycleFlashlightMode::ColdWhite;
		break;
	case ERecycleFlashlightMode::ColdWhite:
		FlashlightMode = (Lv >= 1) ? ERecycleFlashlightMode::LongBeam : ERecycleFlashlightMode::Off;
		break;
	case ERecycleFlashlightMode::LongBeam:
		FlashlightMode = (Lv >= 2) ? ERecycleFlashlightMode::DarkRed : ERecycleFlashlightMode::Off;
		break;
	default:
		FlashlightMode = ERecycleFlashlightMode::Off;
		break;
	}

	ApplyFlashlightVisuals();
	if (URecycleSoundscapeSubsystem* Soundscape = URecycleSoundscapeSubsystem::Get(this))
	{
		Soundscape->PlayFlashlightToggle(IsFlashlightOn());
	}
}

void ARecyclePlayerController::OnToggleCrouch()
{
	if (bDeploymentInputLocked || bStockOverlayOpen || bMissionFinishedInput) { return; }
	bStealthCrouched = !bStealthCrouched;
}

void ARecyclePlayerController::OnHoldCrouchPressed()
{
	if (bDeploymentInputLocked || bStockOverlayOpen || bMissionFinishedInput) { return; }
	bStealthCrouched = true;
}

void ARecyclePlayerController::OnHoldCrouchReleased()
{
	bStealthCrouched = false;
}

void ARecyclePlayerController::HandleWeaponBulletUpdated(int32 MagazineSize, int32 Bullets)
{
	if (!bDeploymentInputLocked && !bStockOverlayOpen && LastObservedBullets > 0 && Bullets < LastObservedBullets)
	{
		if (ARecycleGameMode* GM = GetWorld() ? Cast<ARecycleGameMode>(GetWorld()->GetAuthGameMode()) : nullptr)
		{
			if (const APawn* P = GetPawn())
			{
				GM->NotifyPlayerGunshot(P->GetActorLocation());
			}
		}
	}
	LastObservedBullets = Bullets;
}
