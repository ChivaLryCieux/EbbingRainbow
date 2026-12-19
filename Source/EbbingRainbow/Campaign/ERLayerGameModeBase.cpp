#include "Campaign/ERLayerGameModeBase.h"
#include "Campaign/ERProjectilePoolSubsystem.h"
#include "Campaign/ERRunSubsystem.h"
#include "Camera/CameraComponent.h"
#include "Core/ERAssetCatalog.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"
#include "Sanctum/SanctumAudio.h"
#include "Sanctum/SanctumCatalog.h"
#include "Sanctum/SanctumCharacter.h"
#include "Sanctum/SanctumEnemy.h"
#include "Sanctum/SanctumLoadingScreen.h"
#include "Sanctum/SanctumRelicDrop.h"

const FKey AERLayerGameModeBase::InteractKey = EKeys::F;

AERLayerGameModeBase::AERLayerGameModeBase()
{
	DefaultPawnClass = ASanctumCharacter::StaticClass();
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	ActiveRewardOptions = {1, 2, 3};
}

void AERLayerGameModeBase::StartPlay()
{
	Super::StartPlay();

	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			RegisterCombatInputs(PC);
			ConfigurePlayerCamera(PC);
		}
	}
}

void AERLayerGameModeBase::EndPlay(const EEndPlayReason::Type Reason)
{
	if (DeployScreen)
	{
		DeployScreen->RemoveFromParent();
		DeployScreen = nullptr;
	}
	DestroyAllDrones();
	DestroyAllRelicDrops();
	if (UERProjectilePoolSubsystem* Pool = UERProjectilePoolSubsystem::Get(this))
	{
		Pool->DestroyAllProjectiles();
	}
	UnregisterCombatInputs();
	Super::EndPlay(Reason);
}

void AERLayerGameModeBase::RegisterCombatInputs(APlayerController* PC)
{
	if (!PC)
	{
		return;
	}
	UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer());
	if (!Sub)
	{
		return;
	}

	struct FInputSpec { const TCHAR* Path; int32 Priority; };
	const FInputSpec Specs[] = {
		{TEXT("/Game/Input/IMC_Default.IMC_Default"), 0},
		{TEXT("/Game/Input/IMC_MouseLook.IMC_MouseLook"), 0},
		{TEXT("/Game/Variant_Shooter/Input/IMC_Weapons.IMC_Weapons"), 1}
	};
	UERAssetCatalog* AssetCat = UERAssetCatalog::Get(this);
	for (const FInputSpec& Spec : Specs)
	{
		UInputMappingContext* MC = AssetCat ? AssetCat->LoadAsset<UInputMappingContext>(Spec.Path) : nullptr;
		if (!MC)
		{
			MC = LoadObject<UInputMappingContext>(nullptr, Spec.Path);
		}
		if (MC && !Sub->HasMappingContext(MC))
		{
			Sub->AddMappingContext(MC, Spec.Priority);
			RegisteredInputs.Add(MC);
		}
	}
}

void AERLayerGameModeBase::UnregisterCombatInputs()
{
	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
			{
				for (UInputMappingContext* MC : RegisteredInputs)
				{
					if (MC)
					{
						Sub->RemoveMappingContext(MC);
					}
				}
			}
		}
	}
	RegisteredInputs.Reset();
}

void AERLayerGameModeBase::ConfigurePlayerCamera(APlayerController* PC)
{
	if (!PC)
	{
		return;
	}
	if (ASanctumCharacter* Hero = Cast<ASanctumCharacter>(PC->GetPawn()))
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
	return bEntered && !bRewardOpen && !bLayerWon && !IsPlayerDead() && !bMapOpen;
}

bool AERLayerGameModeBase::IsAutomatedSmoke() const
{
#if !UE_BUILD_SHIPPING
	return FParse::Param(FCommandLine::Get(), TEXT("SanctumSmoke")) ||
		FParse::Param(FCommandLine::Get(), TEXT("SanctumInputSmoke")) ||
		FParse::Param(FCommandLine::Get(), TEXT("OrbitalSmoke")) ||
		FParse::Param(FCommandLine::Get(), TEXT("ViewSmoke"));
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
			PauseMovement(true);
			PC->bShowMouseCursor = true;
			PC->bEnableClickEvents = true;
			PC->bEnableMouseOverEvents = true;
			PC->CurrentMouseCursor = EMouseCursor::Default;
			FInputModeUIOnly Mode;
			Mode.SetWidgetToFocus(Screen->TakeWidget());
			Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			PC->SetInputMode(Mode);
			return;
		}
	}

	bEntered = true;
	PauseMovement(false);
	PC->bShowMouseCursor = false;
	PC->bEnableClickEvents = false;
	PC->bEnableMouseOverEvents = false;
	PC->SetInputMode(FInputModeGameOnly());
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
		PC->bShowMouseCursor = false;
		PC->bEnableClickEvents = false;
		PC->bEnableMouseOverEvents = false;
		PC->SetInputMode(FInputModeGameOnly());
	}
}

float AERLayerGameModeBase::GetMusicThreatIntensity() const
{
	return HasEngagedDrone() ? 0.38f : 0.0f;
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
		if (bPaused)
		{
			if (ASanctumCharacter* Hero = Cast<ASanctumCharacter>(PC->GetPawn()))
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
	HoveredReward = INDEX_NONE;
	if (!PC)
	{
		return;
	}
	if (bActive)
	{
		if (ASanctumCharacter* Hero = Cast<ASanctumCharacter>(PC->GetPawn()))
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
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	SpawnParams.Owner = this;
	if (ASanctumRelicDrop* Drop = World->SpawnActor<ASanctumRelicDrop>(Location, FRotator::ZeroRotator, SpawnParams))
	{
		Drop->InitDrop(Location);
		RelicDrops.Add(Drop);
		return Drop;
	}
	return nullptr;
}

void AERLayerGameModeBase::DestroyRelicDropsFor(AActor* Frame)
{
	RelicDrops.RemoveAll([Frame](const TObjectPtr<ASanctumRelicDrop>& Drop)
	{
		if (!IsValid(Drop)) return true;
		if (Drop->GetOwner() != Frame) return false;
		Drop->Destroy();
		return true;
	});
}

bool AERLayerGameModeBase::IsLocalDrop(const ASanctumRelicDrop* Drop) const
{
	const AActor* Frame = GetCombatFrame();
	return IsValid(Drop) && !Drop->IsHidden() && Drop->GetOwner() == (Frame ? Frame : this);
}

void AERLayerGameModeBase::DestroyAllRelicDrops()
{
	for (const TObjectPtr<ASanctumRelicDrop>& DropPtr : RelicDrops)
	{
		if (ASanctumRelicDrop* Drop = DropPtr.Get())
		{
			Drop->Destroy();
		}
	}
	RelicDrops.Reset();
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ASanctumRelicDrop> It(World); It; ++It)
		{
			It->Destroy();
		}
	}
}

void AERLayerGameModeBase::DestroyAllDrones()
{
	for (const TObjectPtr<ASanctumDrone>& DronePtr : Drones)
	{
		if (ASanctumDrone* Drone = DronePtr.Get())
		{
			Drone->Destroy();
		}
	}
	Drones.Reset();
}

ASanctumRelicDrop* AERLayerGameModeBase::FindNearestRelicDrop(const APawn* Pawn) const
{
	if (!Pawn || bRewardOpen || bLayerWon || IsPlayerDead())
	{
		return nullptr;
	}
	const FVector Eye = Pawn->GetPawnViewLocation();
	const FVector PawnLoc = Pawn->GetActorLocation();
	const double MaxDistSq = FMath::Square(290.);
	double BestDistSq = MaxDistSq;
	ASanctumRelicDrop* BestDrop = nullptr;

	for (const TObjectPtr<ASanctumRelicDrop>& DropPtr : RelicDrops)
	{
		ASanctumRelicDrop* Drop = DropPtr.Get();
		if (!IsLocalDrop(Drop))
		{
			continue;
		}
		const FVector Target = Drop->GetActorLocation();
		const double DistSq = FVector::DistSquared(PawnLoc, Target);
		if (DistSq > BestDistSq)
		{
			continue;
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ERRelicDrop), false, Pawn);
		Params.AddIgnoredActor(Drop);
		if (GetWorld() && !GetWorld()->LineTraceTestByChannel(Eye, Target, ECC_Visibility, Params))
		{
			BestDistSq = DistSq;
			BestDrop = Drop;
		}
	}
	return BestDrop;
}

bool AERLayerGameModeBase::NearRelicDrop(const APawn* Pawn) const
{
	return FindNearestRelicDrop(Pawn) != nullptr;
}

bool AERLayerGameModeBase::TryOpenRelicDrop(APlayerController* PC)
{
	ASanctumRelicDrop* Drop = FindNearestRelicDrop(PC ? PC->GetPawn() : nullptr);
	if (!Drop)
	{
		return false;
	}
	RelicDrops.RemoveAll([Drop](const TObjectPtr<ASanctumRelicDrop>& Ptr)
	{
		return !IsValid(Ptr.Get()) || Ptr.Get() == Drop;
	});
	Drop->Destroy();

	OpenRewardModal(PC);
	return true;
}

void AERLayerGameModeBase::OpenRewardModal(APlayerController* PC)
{
	if (UERProjectilePoolSubsystem* Pool = UERProjectilePoolSubsystem::Get(this))
	{
		Pool->DeactivateInFrame(GetCombatFrame());
	}

	ActiveRewardOptions = {1, 2, 3};
	if (const UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		FRandomStream RollRng(LayerSeed ^ int32(FPlatformTime::Cycles() & 0x7fffffff));
		TArray<int32> Rolled = RunSub->RollRelicOptionIndices(3, GetLayerRewardTag(), RollRng);
		if (Rolled.Num() >= 3)
		{
			ActiveRewardOptions = MoveTemp(Rolled);
		}
	}

	bRewardOpen = true;
	OnRewardModalOpened();
	PauseMovement(true);
	SetRewardInput(PC, true);
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::RelicPickup, 0.88f);
	}
}

bool AERLayerGameModeBase::ApplyRewardSelection(APlayerController* PC, int32 OptionIndex)
{
	bool bApplied = false;
	if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		bApplied = RunSub->ApplyRelicByOption(OptionIndex);
	}
	else
	{
		bApplied = ER::Sanctum::FSanctumCatalog::Get().FindRelicByOption(OptionIndex) != nullptr;
	}

	if (!bApplied)
	{
		return false;
	}

	bRewardOpen = false;
	OnRelicChosen(OptionIndex);

	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::RelicPickup, 0.88f);
	}
	SetRewardInput(PC, false);
	PauseMovement(false);
	const FString PostNotice = GetPostRewardNotice();
	if (!PostNotice.IsEmpty())
	{
		ShowNotice(PostNotice);
	}
	return true;
}

bool AERLayerGameModeBase::HasEngagedDrone() const
{
	for (const TObjectPtr<ASanctumDrone>& DronePtr : Drones)
	{
		if (const ASanctumDrone* Drone = DronePtr.Get())
		{
			if (!Drone->IsDead() && Drone->IsEngaged())
			{
				return true;
			}
		}
	}
	return false;
}

int32 AERLayerGameModeBase::HitTestRewardCard(float MouseX, float MouseY, float ViewW, float ViewH)
{
	if (ViewW <= 0.f || ViewH <= 0.f)
	{
		return INDEX_NONE;
	}
	const float S = FMath::Min(ViewW / 1520.f, ViewH / 870.f);
	const float X = ViewW * .5f;
	const float Y = ViewH * .5f;
	for (int32 K = 0; K < 3; ++K)
	{
		const float U = X + (K - 1) * 318.f * S;
		if (MouseX >= U - 147.f * S && MouseX <= U + 147.f * S &&
			MouseY >= Y - 54.f * S && MouseY <= Y + 107.f * S)
		{
			return K;
		}
	}
	return INDEX_NONE;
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

	bMapOpen = ShouldToggleMapWithTab() && PC->IsInputKeyDown(EKeys::Tab);
	NoticeTime = FMath::Max(0.f, NoticeTime - DeltaSeconds);
	HurtTime = FMath::Max(0.f, HurtTime - DeltaSeconds);
	FeedbackTime = FMath::Max(0.f, FeedbackTime - DeltaSeconds);
	HitMarkerTime = FMath::Max(0.f, HitMarkerTime - DeltaSeconds);

	if (bLayerWon)
	{
		TickVictoryTransition(DeltaSeconds);
		return;
	}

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

	if (bMapOpen && !bRewardOpen && PC->WasInputKeyJustPressed(EKeys::H))
	{
		ReturnToHall();
		return;
	}

	if (bRewardOpen)
	{
		int32 VW = 0, VH = 0;
		float MX = 0.f, MY = 0.f;
		PC->GetViewportSize(VW, VH);
		const bool bHasMouse = PC->GetMousePosition(MX, MY);
		HoveredReward = bHasMouse ? HitTestRewardCard(MX, MY, float(VW), float(VH)) : INDEX_NONE;
		PC->CurrentMouseCursor = (HoveredReward != INDEX_NONE) ? EMouseCursor::Hand : EMouseCursor::Default;

		int32 ChosenSlot = INDEX_NONE;
		if (HoveredReward != INDEX_NONE && PC->WasInputKeyJustPressed(EKeys::LeftMouseButton))
		{
			ChosenSlot = HoveredReward;
		}
		else
		{
			int32 Slot = 0;
			for (const FKey& Key : {EKeys::One, EKeys::Two, EKeys::Three})
			{
				if (PC->WasInputKeyJustPressed(Key))
				{
					ChosenSlot = Slot;
					break;
				}
				++Slot;
			}
		}

		if (ChosenSlot != INDEX_NONE)
		{
			const int32 OptionIndex = ActiveRewardOptions.IsValidIndex(ChosenSlot)
				? ActiveRewardOptions[ChosenSlot]
				: (ChosenSlot + 1);
			ApplyRewardSelection(PC, OptionIndex);
		}
		return;
	}

	if (IsCombatActive() && PC->WasInputKeyJustPressed(EKeys::R))
	{
		if (ASanctumCharacter* Hero = Cast<ASanctumCharacter>(PC->GetPawn()))
		{
			Hero->DoReload();
		}
	}

	if (IsCombatActive() && PC->WasInputKeyJustPressed(InteractKey))
	{
		if (TryOpenRelicDrop(PC))
		{
			return;
		}
		if (HandleLayerInteract(PC))
		{
			return;
		}
	}

	TickLayer(PC, DeltaSeconds);
}
