#include "Campaign/ERLayerGameModeBase.h"
#include "Audio/ERCombatAudio.h"
#include "Campaign/ERDialogueSubsystem.h"
#include "Campaign/ERFirstPersonCharacter.h"
#include "Campaign/ERInventorySubsystem.h"
#include "Campaign/ERLayerPlayerController.h"
#include "Campaign/ERLoadingScreen.h"
#include "Campaign/ERProjectilePoolSubsystem.h"
#include "Campaign/ERRewardSubsystem.h"
#include "Campaign/ERRunSubsystem.h"
#include "Campaign/ERWeaponSubsystem.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

const FKey AERLayerGameModeBase::InteractKey = EKeys::F;

AERLayerGameModeBase::AERLayerGameModeBase()
{
	DefaultPawnClass = AERFirstPersonCharacter::StaticClass();
	PlayerControllerClass = AERLayerPlayerController::StaticClass();
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
}

void AERLayerGameModeBase::StartPlay()
{
	Super::StartPlay();

	if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		if (!PlayerDamagedHandle.IsValid())
		{
			PlayerDamagedHandle = RunSub->OnPlayerDamaged.AddUObject(this, &AERLayerGameModeBase::HandleRunPlayerDamaged);
		}
		if (!PlayerDiedHandle.IsValid())
		{
			PlayerDiedHandle = RunSub->OnPlayerDied.AddUObject(this, &AERLayerGameModeBase::HandleRunPlayerDied);
		}
	}

	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			if (AERLayerPlayerController* LayerPC = Cast<AERLayerPlayerController>(PC))
			{
				LayerPC->RegisterCombatInputs();
			}
			ConfigurePlayerCamera(PC);
		}
	}
}

void AERLayerGameModeBase::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		if (PlayerDamagedHandle.IsValid())
		{
			RunSub->OnPlayerDamaged.Remove(PlayerDamagedHandle);
			PlayerDamagedHandle.Reset();
		}
		if (PlayerDiedHandle.IsValid())
		{
			RunSub->OnPlayerDied.Remove(PlayerDiedHandle);
			PlayerDiedHandle.Reset();
		}
	}

	if (DeployScreen)
	{
		DeployScreen->RemoveFromParent();
		DeployScreen = nullptr;
	}
	DestroyAllEnemies();
	DestroyAllRelicDrops();
	if (UERWeaponSubsystem* WeaponSub = UERWeaponSubsystem::Get(this))
	{
		WeaponSub->ResetStationState();
	}
	if (UERInventorySubsystem* InvSub = UERInventorySubsystem::Get(this))
	{
		InvSub->ResetModalState();
	}
	if (UERDialogueSubsystem* DialogueSub = UERDialogueSubsystem::Get(this))
	{
		DialogueSub->ResetDialogueState();
	}
	if (UERProjectilePoolSubsystem* Pool = UERProjectilePoolSubsystem::Get(this))
	{
		Pool->DestroyAllProjectiles();
	}
	if (UWorld* World = GetWorld())
	{
		if (AERLayerPlayerController* LayerPC = Cast<AERLayerPlayerController>(World->GetFirstPlayerController()))
		{
			LayerPC->UnregisterCombatInputs();
		}
	}
	Super::EndPlay(Reason);
}

void AERLayerGameModeBase::HandleRunPlayerDamaged(int32 DamageDelta)
{
	if (DamageDelta <= 0)
	{
		return;
	}
	NotifyPlayerHurt();
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::PlayerHurt, 0.85f);
	}
}

void AERLayerGameModeBase::HandleRunPlayerDied()
{
	PauseMovement(true);
}

void AERLayerGameModeBase::ConfigurePlayerCamera(APlayerController* PC)
{
	if (!PC)
	{
		return;
	}
	if (AERFirstPersonCharacter* Hero = Cast<AERFirstPersonCharacter>(PC->GetPawn()))
	{
		if (UCameraComponent* Camera = Hero->GetFirstPersonCameraComponent())
		{
			Camera->PostProcessSettings.bOverride_MotionBlurAmount = true;
			Camera->PostProcessSettings.MotionBlurAmount = 0.f;
			Camera->SetFieldOfView(94.f);
		}
	}
}

bool AERLayerGameModeBase::IsPlayerDead() const
{
	if (const UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		return RunSub->IsDead();
	}
	return false;
}

bool AERLayerGameModeBase::IsCombatActive() const
{
	return bEntered && !IsRewardOpen() && !IsWeaponStationOpen() && !IsInventoryOpen() && !IsDialogueOpen() && !bLayerWon && !IsPlayerDead() && !bMapOpen;
}

bool AERLayerGameModeBase::IsAutomatedSmoke() const
{
#if !UE_BUILD_SHIPPING
	return FParse::Param(FCommandLine::Get(), TEXT("SanctumSmoke")) ||
		FParse::Param(FCommandLine::Get(), TEXT("SanctumInputSmoke")) ||
		FParse::Param(FCommandLine::Get(), TEXT("WeaponSmoke")) ||
		FParse::Param(FCommandLine::Get(), TEXT("InventorySmoke")) ||
		FParse::Param(FCommandLine::Get(), TEXT("OrbitalSmoke")) ||
		FParse::Param(FCommandLine::Get(), TEXT("ViewSmoke")) ||
		FParse::Param(FCommandLine::Get(), TEXT("NPCDialogueSmoke"));
#else
	return false;
#endif
}

bool AERLayerGameModeBase::ShouldSkipLoadingScreen() const
{
	if (IsAutomatedSmoke())
	{
		return true;
	}
#if !UE_BUILD_SHIPPING
	const TCHAR* Cmd = FCommandLine::Get();
	if (FParse::Param(Cmd, TEXT("CampaignSmoke")) || FParse::Param(Cmd, TEXT("NoDeployScreen")))
	{
		return true;
	}
#endif
	return false;
}

void AERLayerGameModeBase::BeginLayerEntry(APlayerController* PC, bool bWaitForGrass)
{
	if (!PC)
	{
		return;
	}
	if (!ShouldSkipLoadingScreen())
	{
		if (USanctumLoadingScreen* Screen = CreateWidget<USanctumLoadingScreen>(PC, USanctumLoadingScreen::StaticClass()))
		{
			DeployScreen = Screen;
			bEntered = false;
			Screen->SetupLoading(bWaitForGrass);
			Screen->AddToViewport(500);
			if (AERLayerPlayerController* LayerPC = Cast<AERLayerPlayerController>(PC))
			{
				LayerPC->SetLoadingInputMode(Screen);
			}
			else
			{
				PauseMovement(true);
				PC->bShowMouseCursor = true;
				PC->bEnableClickEvents = true;
				PC->bEnableMouseOverEvents = true;
				PC->CurrentMouseCursor = EMouseCursor::Default;
				FInputModeUIOnly Mode;
				Mode.SetWidgetToFocus(Screen->TakeWidget());
				Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
				PC->SetInputMode(Mode);
			}
			return;
		}
	}

	bEntered = true;
	PauseMovement(false);
	if (AERLayerPlayerController* LayerPC = Cast<AERLayerPlayerController>(PC))
	{
		LayerPC->SetGameplayInputMode();
	}
	else
	{
		PC->bShowMouseCursor = false;
		PC->bEnableClickEvents = false;
		PC->bEnableMouseOverEvents = false;
		PC->SetInputMode(FInputModeGameOnly());
	}
}

void AERLayerGameModeBase::TickEntryScreen(APlayerController* PC, float DeltaSeconds)
{
	if (DeployScreen && DeployScreen->IsInViewport())
	{
		DeployScreen->TickLoading(DeltaSeconds);
		return;
	}
	DeployScreen = nullptr;
	bEntered = true;
	PauseMovement(false);
	if (PC)
	{
		if (AERLayerPlayerController* LayerPC = Cast<AERLayerPlayerController>(PC))
		{
			LayerPC->SetGameplayInputMode();
		}
		else
		{
			PC->bShowMouseCursor = false;
			PC->bEnableClickEvents = false;
			PC->bEnableMouseOverEvents = false;
			PC->SetInputMode(FInputModeGameOnly());
		}
	}
}

float AERLayerGameModeBase::GetMusicThreatIntensity() const
{
	return HasEngagedEnemy() ? 0.38f : 0.0f;
}

void AERLayerGameModeBase::NotifyHitFeedback()
{
	HitMarkerTime = 0.14f;
	FeedbackTime = 0.14f;
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::HitMarker, 0.72f, FMath::FRandRange(0.96f, 1.06f));
	}
}

void AERLayerGameModeBase::NotifyPlayerHurt()
{
	HurtTime = 0.5f;
}

void AERLayerGameModeBase::ShowNotice(const FString& Text, float Duration)
{
	NoticeText = Text;
	NoticeDuration = FMath::Max(0.5f, Duration);
	NoticeTime = NoticeDuration;
}

float AERLayerGameModeBase::GetNoticeAlpha() const
{
	if (NoticeTime <= 0.f)
	{
		return 0.f;
	}
	return FMath::Clamp(NoticeTime / 0.45f, 0.f, 1.f);
}

void AERLayerGameModeBase::PauseMovement(bool bPaused)
{
	if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		if (AERLayerPlayerController* LayerPC = Cast<AERLayerPlayerController>(PC))
		{
			LayerPC->SetMovementPaused(bPaused);
			return;
		}
		if (bPaused)
		{
			if (AERFirstPersonCharacter* Hero = Cast<AERFirstPersonCharacter>(PC->GetPawn()))
			{
				Hero->DoStopFiring();
			}
		}
		PC->SetIgnoreMoveInput(bPaused);
		PC->SetIgnoreLookInput(bPaused);
		if (bPaused && PC->GetCharacter() && PC->GetCharacter()->GetCharacterMovement())
		{
			PC->GetCharacter()->GetCharacterMovement()->StopMovementImmediately();
		}
	}
}

void AERLayerGameModeBase::SetRewardInput(APlayerController* PC, bool bActive)
{
	if (UERRewardSubsystem* RewardSub = UERRewardSubsystem::Get(this))
	{
		RewardSub->SetHoveredReward(INDEX_NONE);
	}
	if (!PC)
	{
		return;
	}
	if (AERLayerPlayerController* LayerPC = Cast<AERLayerPlayerController>(PC))
	{
		LayerPC->SetRewardInputMode(bActive);
		return;
	}
	if (bActive)
	{
		if (AERFirstPersonCharacter* Hero = Cast<AERFirstPersonCharacter>(PC->GetPawn()))
		{
			Hero->DoStopFiring();
		}
		PC->bShowMouseCursor = true;
		PC->bEnableClickEvents = true;
		PC->bEnableMouseOverEvents = true;
		PC->CurrentMouseCursor = EMouseCursor::Default;
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
	}
	else
	{
		PC->bShowMouseCursor = false;
		PC->bEnableClickEvents = false;
		PC->bEnableMouseOverEvents = false;
		PC->CurrentMouseCursor = EMouseCursor::Default;
		PC->SetInputMode(FInputModeGameOnly());
	}
}

void AERLayerGameModeBase::SetWeaponStationInput(APlayerController* PC, bool bActive)
{
	if (!PC)
	{
		return;
	}
	if (AERLayerPlayerController* LayerPC = Cast<AERLayerPlayerController>(PC))
	{
		LayerPC->SetModalInputMode(bActive);
		return;
	}
	if (bActive)
	{
		if (AERFirstPersonCharacter* Hero = Cast<AERFirstPersonCharacter>(PC->GetPawn()))
		{
			Hero->DoStopFiring();
		}
		PC->bShowMouseCursor = true;
		PC->bEnableClickEvents = true;
		PC->bEnableMouseOverEvents = true;
		PC->CurrentMouseCursor = EMouseCursor::Default;
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
	}
	else
	{
		PC->bShowMouseCursor = false;
		PC->bEnableClickEvents = false;
		PC->bEnableMouseOverEvents = false;
		PC->CurrentMouseCursor = EMouseCursor::Default;
		PC->SetInputMode(FInputModeGameOnly());
	}
}

void AERLayerGameModeBase::SetInventoryInput(APlayerController* PC, bool bActive)
{
	SetWeaponStationInput(PC, bActive);
}

void AERLayerGameModeBase::SetDialogueInput(APlayerController* PC, bool bActive)
{
	SetWeaponStationInput(PC, bActive);
}

void AERLayerGameModeBase::MountTransitScreen()
{
	if (ShouldSkipLoadingScreen())
	{
		return;
	}
	if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		if (USanctumLoadingScreen* Screen = CreateWidget<USanctumLoadingScreen>(PC, USanctumLoadingScreen::StaticClass()))
		{
			Screen->SetupTransit();
			Screen->AddToViewport(999);
		}
	}
}

void AERLayerGameModeBase::ReturnToHall()
{
	if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		RunSub->ReturnToHall(this);
		return;
	}
	UGameplayStatics::OpenLevel(this, TEXT("/Game/Battle/Maps/Lvl_Hall"), true, TEXT("DirectFP=1"));
}

void AERLayerGameModeBase::RetryCurrentLayer(bool bNewSeed)
{
	MountTransitScreen();
	const int32 NextSeed = bNewSeed ? (1 + int32(FPlatformTime::Cycles() & 0x3fffffff)) : LayerSeed;
	if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		RunSub->RestoreLayerEntrySnapshot(NextSeed);
		const FString Opts = RunSub->BuildTravelOptions(NextSeed);
		UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true, Opts);
		return;
	}
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true);
}

void AERLayerGameModeBase::OnLayerRetryRequested(bool bNewSeed)
{
	RetryCurrentLayer(bNewSeed);
}

ASanctumRelicDrop* AERLayerGameModeBase::SpawnRelicDrop(const FVector& Location)
{
	UERRewardSubsystem* RewardSub = UERRewardSubsystem::Get(this);
	return RewardSub ? RewardSub->SpawnRelicDrop(*this, Location) : nullptr;
}

void AERLayerGameModeBase::DestroyAllRelicDrops()
{
	if (UERRewardSubsystem* RewardSub = UERRewardSubsystem::Get(this))
	{
		RewardSub->DestroyAllRelicDrops();
	}
}

void AERLayerGameModeBase::DestroyRelicDropsFor(AActor* Frame)
{
	if (UERRewardSubsystem* RewardSub = UERRewardSubsystem::Get(this))
	{
		RewardSub->DestroyRelicDropsFor(Frame);
	}
}

bool AERLayerGameModeBase::IsLocalDrop(const ASanctumRelicDrop* Drop) const
{
	const UERRewardSubsystem* RewardSub = UERRewardSubsystem::Get(this);
	return RewardSub && RewardSub->IsLocalDrop(*this, Drop);
}

ASanctumRelicDrop* AERLayerGameModeBase::FindNearestRelicDrop(const APawn* Pawn) const
{
	const UERRewardSubsystem* RewardSub = UERRewardSubsystem::Get(this);
	return RewardSub ? RewardSub->FindNearestRelicDrop(*this, Pawn) : nullptr;
}

bool AERLayerGameModeBase::NearRelicDrop(const APawn* Pawn) const
{
	const UERRewardSubsystem* RewardSub = UERRewardSubsystem::Get(this);
	return RewardSub && RewardSub->NearRelicDrop(*this, Pawn);
}

bool AERLayerGameModeBase::TryOpenRelicDrop(APlayerController* PC)
{
	UERRewardSubsystem* RewardSub = UERRewardSubsystem::Get(this);
	return RewardSub && RewardSub->TryOpenRelicDrop(*this, PC);
}

void AERLayerGameModeBase::OpenRewardModal(APlayerController* PC)
{
	if (UERRewardSubsystem* RewardSub = UERRewardSubsystem::Get(this))
	{
		RewardSub->OpenRewardModal(*this, PC);
	}
}

bool AERLayerGameModeBase::ApplyRewardSelection(APlayerController* PC, int32 OptionIndex)
{
	UERRewardSubsystem* RewardSub = UERRewardSubsystem::Get(this);
	return RewardSub && RewardSub->ApplyRewardSelection(*this, PC, OptionIndex);
}

const TArray<TObjectPtr<ASanctumRelicDrop>>& AERLayerGameModeBase::GetRelicDrops() const
{
	if (const UERRewardSubsystem* RewardSub = UERRewardSubsystem::Get(this))
	{
		return RewardSub->GetRelicDrops();
	}
	static const TArray<TObjectPtr<ASanctumRelicDrop>> Empty;
	return Empty;
}

bool AERLayerGameModeBase::IsRewardOpen() const
{
	const UERRewardSubsystem* RewardSub = UERRewardSubsystem::Get(this);
	return RewardSub && RewardSub->IsRewardOpen();
}

int32 AERLayerGameModeBase::GetHoveredReward() const
{
	const UERRewardSubsystem* RewardSub = UERRewardSubsystem::Get(this);
	return RewardSub ? RewardSub->GetHoveredReward() : INDEX_NONE;
}

const TArray<int32>& AERLayerGameModeBase::GetActiveRewardOptions() const
{
	if (const UERRewardSubsystem* RewardSub = UERRewardSubsystem::Get(this))
	{
		return RewardSub->GetActiveRewardOptions();
	}
	static const TArray<int32> DefaultOptions = {1, 2, 3};
	return DefaultOptions;
}

int32 AERLayerGameModeBase::HitTestRewardCard(float MouseX, float MouseY, float ViewW, float ViewH)
{
	return UERRewardSubsystem::HitTestRewardCard(MouseX, MouseY, ViewW, ViewH);
}

bool AERLayerGameModeBase::NearWeaponStation(const APawn* Pawn) const
{
	const UERWeaponSubsystem* WeaponSub = UERWeaponSubsystem::Get(this);
	return WeaponSub && WeaponSub->NearWeaponStation(*this, Pawn);
}

bool AERLayerGameModeBase::TryOpenWeaponStation(APlayerController* PC)
{
	UERWeaponSubsystem* WeaponSub = UERWeaponSubsystem::Get(this);
	return WeaponSub && WeaponSub->TryOpenWeaponStation(*this, PC);
}

bool AERLayerGameModeBase::IsWeaponStationOpen() const
{
	const UERWeaponSubsystem* WeaponSub = UERWeaponSubsystem::Get(this);
	return WeaponSub && WeaponSub->IsWeaponStationOpen();
}

int32 AERLayerGameModeBase::GetHoveredWeaponSlot() const
{
	const UERWeaponSubsystem* WeaponSub = UERWeaponSubsystem::Get(this);
	return WeaponSub ? WeaponSub->GetHoveredWeaponSlot() : INDEX_NONE;
}

bool AERLayerGameModeBase::IsInventoryOpen() const
{
	const UERInventorySubsystem* InvSub = UERInventorySubsystem::Get(this);
	return InvSub && InvSub->IsInventoryOpen();
}

int32 AERLayerGameModeBase::GetHoveredInventorySlot() const
{
	const UERInventorySubsystem* InvSub = UERInventorySubsystem::Get(this);
	return InvSub ? InvSub->GetHoveredSlot() : INDEX_NONE;
}

bool AERLayerGameModeBase::NearNPC(const APawn* Pawn) const
{
	const UERDialogueSubsystem* DialogueSub = UERDialogueSubsystem::Get(this);
	return DialogueSub && DialogueSub->NearNPC(*this, Pawn);
}

bool AERLayerGameModeBase::TryStartDialogue(APlayerController* PC)
{
	UERDialogueSubsystem* DialogueSub = UERDialogueSubsystem::Get(this);
	return DialogueSub && DialogueSub->TryStartDialogueWithNearest(*this, PC);
}

bool AERLayerGameModeBase::IsDialogueOpen() const
{
	const UERDialogueSubsystem* DialogueSub = UERDialogueSubsystem::Get(this);
	return DialogueSub && DialogueSub->IsDialogueOpen();
}

void AERLayerGameModeBase::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->GetPawn())
	{
		return;
	}

	TickAmbient(DeltaSeconds);

	if (!bEntered)
	{
		TickEntryScreen(PC, DeltaSeconds);
		return;
	}

	NoticeTime = FMath::Max(0.f, NoticeTime - DeltaSeconds);
	HurtTime = FMath::Max(0.f, HurtTime - DeltaSeconds);
	FeedbackTime = FMath::Max(0.f, FeedbackTime - DeltaSeconds);
	HitMarkerTime = FMath::Max(0.f, HitMarkerTime - DeltaSeconds);
	if (UERInventorySubsystem* InvSub = UERInventorySubsystem::Get(this))
	{
		InvSub->TickPickupFeed(DeltaSeconds);
	}
	if (UERDialogueSubsystem* DialogueSub = UERDialogueSubsystem::Get(this))
	{
		DialogueSub->TickDialogueReveal(DeltaSeconds);
	}

	if (bLayerWon)
	{
		TickVictoryTransition(DeltaSeconds);
		return;
	}

	if (AERLayerPlayerController* LayerPC = Cast<AERLayerPlayerController>(PC))
	{
		if (LayerPC->ProcessLayerInput(*this))
		{
			return;
		}
	}
	else
	{
		bMapOpen = ShouldToggleMapWithTab() && PC->IsInputKeyDown(EKeys::Tab);
		if (IsPlayerDead())
		{
			if (PC->WasInputKeyJustPressed(EKeys::H) || PC->WasInputKeyJustPressed(EKeys::Escape))
			{
				ReturnToHall();
				return;
			}
			const bool bNew = PC->WasInputKeyJustPressed(EKeys::N);
			if (bNew || PC->WasInputKeyJustPressed(EKeys::R))
			{
				OnLayerRetryRequested(bNew);
			}
			return;
		}
		if (bMapOpen && !IsRewardOpen() && PC->WasInputKeyJustPressed(EKeys::H))
		{
			ReturnToHall();
			return;
		}
		if (IsRewardOpen())
		{
			return;
		}
		if (IsWeaponStationOpen())
		{
			return;
		}
		if (IsInventoryOpen())
		{
			return;
		}
		if (IsDialogueOpen())
		{
			return;
		}
		if (IsCombatActive() && PC->WasInputKeyJustPressed(EKeys::R))
		{
			if (AERFirstPersonCharacter* Hero = Cast<AERFirstPersonCharacter>(PC->GetPawn()))
			{
				Hero->DoReload();
			}
		}
		if (IsCombatActive() && PC->WasInputKeyJustPressed(InteractKey))
		{
			if (TryOpenRelicDrop(PC) || TryOpenWeaponStation(PC) || TryStartDialogue(PC) || HandleLayerInteract(PC))
			{
				return;
			}
		}
	}

	if (IsCombatActive())
	{
		if (UERDialogueSubsystem* DialogueSub = UERDialogueSubsystem::Get(this))
		{
			DialogueSub->TickPassiveTriggers(*this, PC, DeltaSeconds);
		}
	}

	TickLayer(PC, DeltaSeconds);
}
