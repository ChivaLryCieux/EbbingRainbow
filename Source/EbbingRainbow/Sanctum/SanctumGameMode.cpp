#include "Sanctum/SanctumGameMode.h"
#include "Sanctum/SanctumAudio.h"
#include "Sanctum/SanctumCatalog.h"
#include "Sanctum/SanctumCharacter.h"
#include "Sanctum/SanctumEnemy.h"
#include "Sanctum/SanctumLoadingScreen.h"
#include "Sanctum/SanctumRelicDrop.h"
#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERLog.h"
#include "EngineUtils.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"

ASanctumGameMode::ASanctumGameMode()
{
	DefaultPawnClass = ASanctumCharacter::StaticClass();
	HUDClass = ASanctumHUD::StaticClass();
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
}

void ASanctumGameMode::BuildFloor(int32 Seed)
{
	Floor = ER::Sanctum::Generate(Seed);
	check(Floor.Check());
	Build();
}

void ASanctumGameMode::StartPlay()
{
	using namespace ER::Sanctum;
	int32 Seed=UGameplayStatics::GetIntOption(OptionsString,TEXT("SanctumSeed"),0);
#if !UE_BUILD_SHIPPING
	if (!Seed) FParse::Value(FCommandLine::Get(),TEXT("SanctumSeed="),Seed);
#endif
	if (!Seed) Seed=FMath::Max(1,int32(FPlatformTime::Cycles()&0x7fffffff));
	EntryRun = FRun::FromTravel(OptionsString);
	Run = EntryRun;
	BuildFloor(Seed);
	Super::StartPlay();
	APlayerController* PC=GetWorld()->GetFirstPlayerController();
	if (!PC) return;
	if (auto* Sub=ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
	{
		struct FInputSpec { const TCHAR* Path; int32 Priority; };
		const FInputSpec Specs[] = {
			{TEXT("/Game/Input/IMC_Default.IMC_Default"), 0},
			{TEXT("/Game/Input/IMC_MouseLook.IMC_MouseLook"), 0},
			{TEXT("/Game/Variant_Shooter/Input/IMC_Weapons.IMC_Weapons"), 1}
		};
		for (const FInputSpec& Spec : Specs)
		{
			auto* MC=LoadObject<UInputMappingContext>(nullptr,Spec.Path);
			if (MC && !Sub->HasMappingContext(MC))
			{
				Sub->AddMappingContext(MC,Spec.Priority);
				Inputs.Add(MC);
			}
		}
	}
	if (auto* Hero=Cast<ASanctumCharacter>(PC->GetPawn()))
	{
		auto* Camera=Hero->GetFirstPersonCameraComponent();
		auto& Post=Camera->PostProcessSettings;
		Post.bOverride_MotionBlurAmount=true;
		Post.MotionBlurAmount=0;
		Camera->SetFieldOfView(94.f);
	}
	UE_LOG(LogERWFC,Log,TEXT("[Sanctum] Seed=%d rooms=%d links=%d pawn=%s"),
		Seed,Floor.Rooms.Num(),Floor.Links.Num(),*GetNameSafe(PC->GetPawn()));
	const bool bSkipDeploy=Floor.Rooms.IsEmpty() ||
#if !UE_BUILD_SHIPPING
		FParse::Param(FCommandLine::Get(),TEXT("SanctumSmoke")) ||
		FParse::Param(FCommandLine::Get(),TEXT("SanctumInputSmoke")) ||
		FParse::Param(FCommandLine::Get(),TEXT("NoDeployScreen"));
#else
		false;
#endif
	if (!bSkipDeploy)
	{
		if (USanctumLoadingScreen* Screen=CreateWidget<USanctumLoadingScreen>(PC,USanctumLoadingScreen::StaticClass()))
		{
			DeployScreen=Screen;
			bEntered=false;
			Screen->SetupLoading();
			Screen->AddToViewport(500);
			PauseMovement(true);
			PC->bShowMouseCursor=true;
			PC->bEnableClickEvents=true;
			PC->bEnableMouseOverEvents=true;
			PC->CurrentMouseCursor=EMouseCursor::Default;
			FInputModeUIOnly Mode;
			Mode.SetWidgetToFocus(Screen->TakeWidget());
			Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			PC->SetInputMode(Mode);
		}
	}
	if (!DeployScreen)
	{
		bEntered=true;
		PC->SetInputMode(FInputModeGameOnly());
		PC->bShowMouseCursor=false;
		Message(TEXT("左键射击  /  R 换弹  /  按住 Tab 查看楼层"));
	}
#if !UE_BUILD_SHIPPING
	if (Floor.Rooms.IsEmpty()) return;
	if (FParse::Param(FCommandLine::Get(),TEXT("SanctumSmoke")))
		GetWorldTimerManager().SetTimerForNextTick(this,&ASanctumGameMode::Smoke);
	else if (FParse::Param(FCommandLine::Get(),TEXT("SanctumInputSmoke")) &&
		FParse::Param(FCommandLine::Get(),TEXT("nullrhi")))
		GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this,&ASanctumGameMode::InputSmoke,0,0));
#endif
}

void ASanctumGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
	CorePendingShots.Reset();
	CoreStates.Reset();
	for (auto& Drone : Drones)
	{
		if (Drone) Drone->Destroy();
	}
	Drones.Reset();
	DestroyAllRelicDrops();
	DestroyAllProjectiles();
	SharedProjectileMaterials.Reset();
	if (DeployScreen)
	{
		DeployScreen->RemoveFromParent();
		DeployScreen=nullptr;
	}
	if (auto* PC=GetWorld()->GetFirstPlayerController())
		if (auto* Sub=ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
			for (auto Context : Inputs) Sub->RemoveMappingContext(Context);
	Super::EndPlay(Reason);
}

ASanctumProjectile* ASanctumGameMode::AcquireProjectile(const FVector& Location, const FRotator& Rotation)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	while (!FreeProjectiles.IsEmpty())
	{
		ASanctumProjectile* Recycled = FreeProjectiles.Pop().Get();
		if (IsValid(Recycled))
		{
			Recycled->SetActorLocationAndRotation(Location, Rotation, false, nullptr, ETeleportType::TeleportPhysics);
			return Recycled;
		}
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParams.Owner = this;
	ASanctumProjectile* Spawned = World->SpawnActor<ASanctumProjectile>(Location, Rotation, SpawnParams);
	if (Spawned && AllProjectiles.Num() < MaxPooledProjectiles)
	{
		AllProjectiles.Add(Spawned);
	}
	return Spawned;
}

void ASanctumGameMode::ReleaseProjectile(ASanctumProjectile* Projectile)
{
	if (!IsValid(Projectile))
	{
		return;
	}
	if (AllProjectiles.Contains(Projectile))
	{
		if (!FreeProjectiles.Contains(Projectile))
		{
			FreeProjectiles.Add(Projectile);
		}
	}
	else
	{
		Projectile->Destroy();
	}
}

void ASanctumGameMode::DeactivateAllProjectiles()
{
	for (int32 I = AllProjectiles.Num() - 1; I >= 0; --I)
	{
		if (ASanctumProjectile* Proj = AllProjectiles[I].Get())
		{
			if (Proj->IsPoolActive())
			{
				Proj->Deactivate();
			}
		}
		else
		{
			AllProjectiles.RemoveAtSwap(I);
		}
	}
	FreeProjectiles.RemoveAll([](const TObjectPtr<ASanctumProjectile>& Ptr) { return !IsValid(Ptr.Get()); });
}

void ASanctumGameMode::DestroyAllProjectiles()
{
	for (const TObjectPtr<ASanctumProjectile>& ProjPtr : AllProjectiles)
	{
		if (ASanctumProjectile* Proj = ProjPtr.Get())
		{
			Proj->Destroy();
		}
	}
	AllProjectiles.Reset();
	FreeProjectiles.Reset();
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ASanctumProjectile> It(World); It; ++It)
		{
			It->Destroy();
		}
	}
}

ASanctumRelicDrop* ASanctumGameMode::SpawnRelicDrop(const FVector& Location)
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

void ASanctumGameMode::DestroyAllRelicDrops()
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

ASanctumRelicDrop* ASanctumGameMode::FindNearestRelicDrop(const APawn* Pawn) const
{
	if (!Pawn || Run.bReward || Run.bWon || Run.Vigor <= 0)
	{
		return nullptr;
	}
	const FVector Eye = Pawn->GetPawnViewLocation();
	const FVector PawnLoc = Pawn->GetActorLocation();
	const double MaxDistSq = FMath::Square(280.);
	double BestDistSq = MaxDistSq;
	ASanctumRelicDrop* BestDrop = nullptr;

	for (const TObjectPtr<ASanctumRelicDrop>& DropPtr : RelicDrops)
	{
		ASanctumRelicDrop* Drop = DropPtr.Get();
		if (!IsValid(Drop))
		{
			continue;
		}
		const FVector Target = Drop->GetActorLocation();
		const double DistSq = FVector::DistSquared(PawnLoc, Target);
		if (DistSq > BestDistSq)
		{
			continue;
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(SanctumRelicDrop), false, Pawn);
		Params.AddIgnoredActor(Drop);
		if (GetWorld() && !GetWorld()->LineTraceTestByChannel(Eye, Target, ECC_Visibility, Params))
		{
			BestDistSq = DistSq;
			BestDrop = Drop;
		}
	}
	return BestDrop;
}

bool ASanctumGameMode::NearRelicDrop(const APawn* Pawn) const
{
	return FindNearestRelicDrop(Pawn) != nullptr;
}

bool ASanctumGameMode::TryOpenRelicDrop(APlayerController* PC)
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

	DeactivateAllProjectiles();
	Run.bReward = true;
	PauseMovement(true);
	SetRewardInput(PC, true);
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::RelicPickup, 0.88f);
	}
	return true;
}

UMaterialInstanceDynamic* ASanctumGameMode::GetSharedProjectileMaterial(const FLinearColor& Color, float EmissiveStrength)
{
	const uint32 Key =
		(uint32(FMath::Clamp(FMath::RoundToInt(Color.R * 255.f), 0, 255))) |
		(uint32(FMath::Clamp(FMath::RoundToInt(Color.G * 255.f), 0, 255)) << 8) |
		(uint32(FMath::Clamp(FMath::RoundToInt(Color.B * 255.f), 0, 255)) << 16) |
		(uint32(FMath::Clamp(FMath::RoundToInt(EmissiveStrength * 10.f), 0, 255)) << 24);

	if (TObjectPtr<UMaterialInstanceDynamic>* Found = SharedProjectileMaterials.Find(Key))
	{
		if (UMaterialInstanceDynamic* Existing = Found->Get())
		{
			return Existing;
		}
	}

	UMaterialInterface* GlowBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/Materials/M_Voxel_Glow.M_Voxel_Glow"));
	if (!GlowBase)
	{
		return nullptr;
	}
	UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(GlowBase, this);
	if (MID)
	{
		MID->SetVectorParameterValue(TEXT("ColorA"), Color);
		MID->SetVectorParameterValue(TEXT("ColorB"), Color);
		MID->SetScalarParameterValue(TEXT("EmissiveStrength"), EmissiveStrength);
		MID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
		SharedProjectileMaterials.Add(Key, MID);
	}
	return MID;
}

bool ASanctumGameMode::IsCombatActive() const
{
	return bEntered && !Run.bReward && !Run.bWon && Run.Vigor > 0 && !bMap && Stage != nullptr;
}

bool ASanctumGameMode::IsAutomatedSmoke() const
{
#if !UE_BUILD_SHIPPING
	return FParse::Param(FCommandLine::Get(), TEXT("SanctumSmoke")) ||
		FParse::Param(FCommandLine::Get(), TEXT("SanctumInputSmoke"));
#else
	return false;
#endif
}

bool ASanctumGameMode::HasEngagedDrone() const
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

void ASanctumGameMode::ApplyPlayerDamage(int32 Amount)
{
	if (!IsCombatActive() || Amount <= 0) return;
	Run.Vigor = FMath::Max(0, Run.Vigor - Amount);
	Hurt = 0.5f;
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::PlayerHurt, 0.85f);
	}
	if (!Run.Vigor)
	{
		PauseMovement(true);
	}
}

void ASanctumGameMode::NotifyHitFeedback()
{
	HitMarkerTime = 0.14f;
	Feedback = 0.14f;
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::HitMarker, 0.72f, FMath::FRandRange(0.96f, 1.06f));
	}
}

void ASanctumGameMode::CompleteTrial(APlayerController* PC, const FVector& LastCoreLoc)
{
	const int32 PrevSeals = Run.Seals;
	CorePendingShots.Reset();
	Run.Finish(Floor, Active);
	SetDoor();
	Active = INDEX_NONE;
	for (auto& Mark : Warning)
	{
		if (Mark) Mark->SetVisibility(false);
	}
	if (Run.bReward)
	{
		Run.bReward = false;
		SpawnRelicDrop(LastCoreLoc);
		Message(TEXT("试炼完成   /   靠近黑白立方体按 E 选择藏品"));
	}
	else if (Run.bWon)
	{
		PauseMovement(true);
	}
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		if (Run.bWon)
		{
			Audio->PlaySFX2D(ESanctumSFX::Victory, 0.95f);
		}
		else if (PrevSeals == 0 && Run.Seals > 0)
		{
			Audio->PlaySFX2D(ESanctumSFX::DoorUnlock, 0.92f);
		}
		else
		{
			Audio->PlaySFX2D(ESanctumSFX::RelicPickup, 0.82f);
		}
	}
}

bool ASanctumGameMode::TryHitTrialCore(const FVector& SegmentStart, const FVector& SegmentEnd, int32 Damage)
{
	if (Active == INDEX_NONE || Current != Active) return false;
	for (int32 J = 0; J < Integrity.Num(); ++J)
	{
		if (Integrity[J] <= 0 || !Cores.IsValidIndex(J) || !Cores[J]) continue;
		const float DistSq = FMath::PointDistToSegmentSquared(Cores[J]->GetComponentLocation(), SegmentStart, SegmentEnd);
		if (DistSq > FMath::Square(115.f)) continue;

		Integrity[J] -= FMath::Max(1, Damage);
		if (CoreStates.IsValidIndex(J))
		{
			CoreStates[J].HitFlashTimer = 0.14f;
		}
		NotifyHitFeedback();
		if (Integrity[J] <= 0)
		{
			const FVector CoreLoc = Cores[J]->GetComponentLocation();
			Cores[J]->SetVisibility(false);
			CorePendingShots.RemoveAll([J](const FCorePendingShot& Shot) { return Shot.CoreIndex == J; });
			if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
			{
				Audio->PlaySFXAtLocation(ESanctumSFX::CubeShatter, CoreLoc, 0.88f, FMath::FRandRange(0.95f, 1.07f));
			}
			if (Focus == J) Focus = INDEX_NONE;
			if (!Integrity.ContainsByPredicate([](int32 N){ return N > 0; }))
			{
				CompleteTrial(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, CoreLoc);
			}
		}
		return true;
	}
	return false;
}

int32 ASanctumGameMode::HitTestRewardCard(float MouseX, float MouseY, float ViewW, float ViewH)
{
	if (ViewW <= 0.f || ViewH <= 0.f) return INDEX_NONE;
	const float S = FMath::Min(ViewW / 1520.f, ViewH / 870.f);
	const float X = ViewW * .5f, Y = ViewH * .5f;
	for (int32 K = 0; K < 3; ++K)
	{
		const float U = X + (K - 1) * 318.f * S;
		if (MouseX >= U - 147.f * S && MouseX <= U + 147.f * S &&
			MouseY >= Y - 54.f * S && MouseY <= Y + 107.f * S)
			return K;
	}
	return INDEX_NONE;
}

void ASanctumGameMode::SetRewardInput(APlayerController* PC, bool bActive)
{
	HoveredReward = INDEX_NONE;
	if (!PC) return;
	if (bActive)
	{
		if (auto* Hero = Cast<ASanctumCharacter>(PC->GetPawn()))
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

void ASanctumGameMode::MountTransitScreen()
{
	if (APlayerController* PC=GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		if (USanctumLoadingScreen* Screen=CreateWidget<USanctumLoadingScreen>(PC,USanctumLoadingScreen::StaticClass()))
		{
			Screen->SetupTransit();
			Screen->AddToViewport(999);
		}
	}
}

void ASanctumGameMode::ReturnToHall()
{
	if (DeployScreen)
	{
		DeployScreen->RemoveFromParent();
		DeployScreen=nullptr;
	}
	UGameplayStatics::OpenLevel(this,TEXT("/Game/Battle/Maps/Lvl_Hall"),true,TEXT("DirectFP=1"));
}

void ASanctumGameMode::PauseMovement(bool bPaused)
{
	if (auto* PC=GetWorld()->GetFirstPlayerController())
	{
		if (bPaused)
		{
			if (auto* Hero=Cast<ASanctumCharacter>(PC->GetPawn())) Hero->DoStopFiring();
		}
		PC->SetIgnoreMoveInput(bPaused);
		PC->SetIgnoreLookInput(bPaused);
		if (bPaused && PC->GetCharacter()) PC->GetCharacter()->GetCharacterMovement()->StopMovementImmediately();
	}
}

void ASanctumGameMode::Message(const FString& Text)
{
	Notice=Text;
	NoticeTime=3.8f;
}

void ASanctumGameMode::SetDoor()
{
	const bool bLocked = Run.Seals==0;
	Door->SetVisibility(bLocked);
	Door->SetCollisionEnabled(bLocked ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
}

void ASanctumGameMode::Encounter(int32 Id)
{
	if (Active!=INDEX_NONE || Run.Done(Id) || !Floor.Rooms[Id].Encounter() ||
		(Id==Floor.Exit && !Run.Seals) || Run.bReward || Run.bWon || Run.Vigor<=0) return;
	Active=Id;
	++Run.Pressure;
	if (TrialKeys.IsValidIndex(Id) && TrialKeys[Id])
	{
		TrialKeys[Id]->SetVisibility(false);
	}
	if (TrialKeyLights.IsValidIndex(Id) && TrialKeyLights[Id])
	{
		TrialKeyLights[Id]->SetIntensity(0.f);
		TrialKeyLights[Id]->SetVisibility(false);
	}
	const auto& Cat=ER::Sanctum::FSanctumCatalog::Get();
	const FSanctumEnemyRow* SealSpec=Cat.FindEnemy(TEXT("FloatingSeal"));
	const FSanctumEnemyRow* RingSpec=Cat.FindEnemy(TEXT("ResonanceRing"));
	const int32 BaseCoreHP=SealSpec ? FMath::Max(1,SealSpec->BaseIntegrity) : 3;
	const int32 BaseBudget=FMath::Max(1,Cat.GetRoom(Floor.Rooms[Id].Hall).EncounterBudgetBase);
	const bool bFinal=Id==Floor.Exit;
	const int32 CoreCount=bFinal ? 6 : FMath::Clamp(BaseBudget+1+Run.Pressure/2,4,6);
	const int32 CoreHP=(bFinal ? BaseCoreHP+5 : BaseCoreHP+3)+Run.Pressure;
	Integrity.Init(CoreHP,CoreCount);
	CoreStates.SetNum(CoreCount);
	for (int32 J=0;J<CoreCount;++J)
	{
		CoreStates[J].AttackCooldown=1.1f+float(J)*0.52f;
		CoreStates[J].TelegraphTimer=0.f;
		CoreStates[J].bTelegraphing=false;
		CoreStates[J].PatternToggle=J%3;
		CoreStates[J].HitFlashTimer=0.f;
	}
	CorePendingShots.Reset();
	Clock=0;
	RingTime=RingSpec ? FMath::Max(.4f,RingSpec->CadenceSeconds) : 1.3f;
	Focus=INDEX_NONE;
	for (int32 J=0;J<Cores.Num();++J)
	{
		if (Cores[J]) Cores[J]->SetVisibility(J<Integrity.Num());
	}
	Message(TEXT("已取走钥匙   /   击毁金色立方体，躲避弹幕与光圈"));
}

void ASanctumGameMode::SpawnCoreOrb(const FVector& Origin, const FVector& Dir, float Speed, float Radius, float Damage)
{
	const FVector SpawnPos = Origin + Dir * 145.f;
	if (ASanctumProjectile* Orb = AcquireProjectile(SpawnPos, Dir.Rotation()))
	{
		const float Vis = (Radius / 50.f) * 1.05f;
		Orb->InitProjectile(
			this,
			false,
			Dir * Speed,
			Damage,
			Radius,
			FLinearColor(1.f, 0.70f, 0.08f),
			8.5f,
			FVector(Vis),
			4.2f);
	}
}

void ASanctumGameMode::FireCoreBarrage(int32 CoreIdx, const FVector& AimDir)
{
	if (!Cores.IsValidIndex(CoreIdx) || !Cores[CoreIdx] || !CoreStates.IsValidIndex(CoreIdx)) return;
	const FVector Origin = Cores[CoreIdx]->GetComponentLocation();
	const FRotator BaseRot = AimDir.Rotation();
	const int32 Pattern = CoreStates[CoreIdx].PatternToggle++ % 3;

	if (Pattern == 0)
	{
		for (float YawOff : {-11.f, 0.f, 11.f})
		{
			const FVector Dir = (BaseRot + FRotator(0.f, YawOff, 0.f)).Vector();
			SpawnCoreOrb(Origin, Dir, 1320.f, 22.f, 9.f);
		}
	}
	else if (Pattern == 1)
	{
		const float Sweeps[5] = {-16.f, -8.f, 0.f, 8.f, 16.f};
		const float Sign = (CoreIdx % 2 == 0) ? 1.f : -1.f;
		for (int32 K = 0; K < 5; ++K)
		{
			if (K == 0)
			{
				const FVector Dir = (BaseRot + FRotator(0.f, Sweeps[K] * Sign, 0.f)).Vector();
				SpawnCoreOrb(Origin, Dir, 1380.f, 20.f, 8.f);
			}
			else
			{
				FCorePendingShot Shot;
				Shot.Delay = float(K) * 0.085f;
				Shot.CoreIndex = CoreIdx;
				Shot.Dir = (BaseRot + FRotator(0.f, Sweeps[K] * Sign, 0.f)).Vector();
				Shot.Speed = 1380.f;
				Shot.Radius = 20.f;
				Shot.Damage = 8.f;
				CorePendingShots.Add(Shot);
			}
		}
	}
	else
	{
		const FVector2D Offsets[4] = {{-9.f, 0.f}, {9.f, 0.f}, {0.f, 6.f}, {0.f, -6.f}};
		for (const FVector2D& Off : Offsets)
		{
			const FVector Dir = (BaseRot + FRotator(Off.Y, Off.X, 0.f)).Vector();
			SpawnCoreOrb(Origin, Dir, 1260.f, 24.f, 9.f);
		}
	}

	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFXAtLocation(ESanctumSFX::CubeFire, Origin, 0.80f, FMath::FRandRange(0.95f, 1.05f));
	}
}

void ASanctumGameMode::UpdateTrial(APlayerController* PC,float Dt)
{
	const auto& Cat=ER::Sanctum::FSanctumCatalog::Get();
	const FSanctumEnemyRow* RingSpec=Cat.FindEnemy(TEXT("ResonanceRing"));
	const float BaseCadence=RingSpec ? FMath::Max(.4f,RingSpec->CadenceSeconds) : 1.3f;
	const bool bInside=Current==Active;
	if (!bInside)
	{
		for (auto& Mark : Warning) Mark->SetVisibility(false);
		RingTime=BaseCadence;
		Focus=INDEX_NONE;
		return;
	}
	Clock+=Dt;
	const FVector Here=PC->GetPawn()->GetActorLocation();
	const FVector PlayerAim=Here+FVector(0.f,0.f,48.f);
	const FVector C=Floor.Rooms[Active].Center();
	FVector Eye;
	FRotator Aim;
	PC->GetPlayerViewPoint(Eye,Aim);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SanctumFocus),false,PC->GetPawn());
	double Best=0;
	Focus=INDEX_NONE;

	for (int32 I=CorePendingShots.Num()-1;I>=0;--I)
	{
		CorePendingShots[I].Delay-=Dt;
		if (CorePendingShots[I].Delay<=0.f)
		{
			const int32 CIdx=CorePendingShots[I].CoreIndex;
			if (Integrity.IsValidIndex(CIdx) && Integrity[CIdx]>0 && Cores.IsValidIndex(CIdx) && Cores[CIdx] &&
				IsCombatActive() && !IsAutomatedSmoke())
			{
				SpawnCoreOrb(
					Cores[CIdx]->GetComponentLocation(),
					CorePendingShots[I].Dir,
					CorePendingShots[I].Speed,
					CorePendingShots[I].Radius,
					CorePendingShots[I].Damage);
			}
			CorePendingShots.RemoveAtSwap(I);
		}
	}

	const bool bCanFire=IsCombatActive() && !IsAutomatedSmoke();
	for (int32 J=0;J<Integrity.Num();++J)
	{
		if (Integrity[J]<=0 || !Cores.IsValidIndex(J) || !Cores[J]) continue;
		const double Angle=J*2*PI/Integrity.Num()+Clock*(0.19+(J%2)*0.05);
		const double OrbitR=1120.+(J%2)*260.;
		const double BaseZ=440.+(J%3)*145.+95.*FMath::Sin(Clock*1.3f+J);
		const FVector P=C+FVector(OrbitR*FMath::Cos(Angle),OrbitR*FMath::Sin(Angle),BaseZ);

		float ScaleMul=1.f;
		float SpinRate=36.f;
		if (CoreStates.IsValidIndex(J))
		{
			FCoreCombatState& State=CoreStates[J];
			if (State.HitFlashTimer>0.f)
			{
				State.HitFlashTimer=FMath::Max(0.f,State.HitFlashTimer-Dt);
				ScaleMul=1.22f;
			}
			if (State.bTelegraphing)
			{
				const float Pulse=0.5f+0.5f*FMath::Sin(Clock*24.f+J);
				ScaleMul=FMath::Max(ScaleMul,1.18f+0.16f*Pulse);
				SpinRate=170.f;
			}

			if (bCanFire)
			{
				const FVector ToPlayer=PlayerAim-P;
				const float Dist=ToPlayer.Size();
				const bool bHasLOS=(Dist<=4600.f) && !GetWorld()->LineTraceTestByChannel(P,PlayerAim,ECC_Visibility,Params);
				if (State.bTelegraphing)
				{
					State.TelegraphTimer-=Dt;
					if (State.TelegraphTimer<=0.f)
					{
						State.bTelegraphing=false;
						if (bHasLOS)
						{
							FireCoreBarrage(J,ToPlayer.GetSafeNormal());
						}
						State.AttackCooldown=FMath::Max(1.65f,3.1f-0.14f*float(Run.Pressure))+FMath::FRandRange(0.f,0.75f);
					}
				}
				else
				{
					State.AttackCooldown-=Dt;
					if (State.AttackCooldown<=0.f && bHasLOS)
					{
						State.bTelegraphing=true;
						State.TelegraphTimer=0.55f;
						if (USanctumAudioSubsystem* Audio=USanctumAudioSubsystem::Get(this))
						{
							Audio->PlaySFXAtLocation(ESanctumSFX::CubeCharge,P,0.72f,FMath::FRandRange(0.94f,1.06f));
						}
					}
				}
			}
		}

		Cores[J]->SetWorldTransform(FTransform(FRotator(28,Clock*SpinRate+J*60,42),P,FVector(1.28,1.28,2.18)*ScaleMul));
		const FVector Ray=P-Eye;
		const double Dot=FVector::DotProduct(Aim.Vector(),Ray.GetSafeNormal());
		const double Len=Ray.Size();
		if (Dot<=Best || Dot<.985 || Len*Len*(1-Dot*Dot)>FMath::Square(146.+Len*.024)) continue;
		if (GetWorld()->LineTraceTestByChannel(Eye,P,ECC_Visibility,Params)) continue;
		Best=Dot;
		Focus=J;
	}
	// A pulse fixes its centre before the tell. Leaving the circle always evades it.
	const float Previous=RingTime;
	RingTime-=Dt;
	const float Tell=FMath::Max(1.12f,1.75f-.075f*Run.Pressure);
	if (Previous>0 && RingTime<=0)
	{
		Impact=Here;
		if (!IsAutomatedSmoke())
		{
			if (USanctumAudioSubsystem* Audio=USanctumAudioSubsystem::Get(this))
			{
				Audio->PlaySFXAtLocation(ESanctumSFX::RingWarn,Impact,0.82f);
			}
		}
	}
	const double Radius=375+Run.Pressure*17;
	if (RingTime<=-Tell)
	{
		if (!IsAutomatedSmoke())
		{
			if (USanctumAudioSubsystem* Audio=USanctumAudioSubsystem::Get(this))
			{
				Audio->PlaySFXAtLocation(ESanctumSFX::RingDetonate,Impact,0.90f);
			}
		}
		if (FVector::Dist2D(Here,Impact)<Radius)
		{
			const int32 BaseDmg=RingSpec ? FMath::Max(1,RingSpec->BaseDamage) : 12;
			ApplyPlayerDamage(BaseDmg+Run.Pressure*2);
		}
		RingTime=FMath::Max(.45f,1.13f-.09f*Run.Pressure);
	}
	for (int32 J=0;J<Warning.Num();++J)
	{
		auto* Mark=Warning[J].Get();
		Mark->SetVisibility(RingTime<=0);
		if (RingTime>0) continue;
		const double Angle=J*2*PI/Warning.Num();
		const FVector P=Impact+FVector(Radius*FMath::Cos(Angle),Radius*FMath::Sin(Angle),0);
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByChannel(Hit,P+FVector(0,0,140),P-FVector(0,0,900),ECC_Visibility,Params))
			Mark->SetWorldTransform(FTransform(FRotator(0,FMath::RadiansToDegrees(Angle),0),Hit.ImpactPoint+FVector(0,0,6),
				FVector(.1-.2*RingTime/Tell,.73,.1)));
		else Mark->SetVisibility(false);
	}
}

bool ASanctumGameMode::NearTrialKey(const APawn* Pawn) const
{
	if (Active!=INDEX_NONE || !Pawn || !Floor.Rooms.IsValidIndex(Current) || Run.Done(Current) ||
		!Floor.Rooms[Current].Encounter() || (Current==Floor.Exit && Run.Seals<=0) ||
		!TrialKeys.IsValidIndex(Current) || !TrialKeys[Current] || !TrialKeys[Current]->IsVisible())
	{
		return false;
	}
	const FVector Eye=Pawn->GetPawnViewLocation();
	const FVector Target=TrialKeys[Current]->GetComponentLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SanctumTrialKey),false,Pawn);
	return FVector::DistSquared(Pawn->GetActorLocation(),Target)<=FMath::Square(320.) &&
		!GetWorld()->LineTraceTestByChannel(Eye,Target,ECC_Visibility,Params);
}

bool ASanctumGameMode::TryTakeTrialKey(const APawn* Pawn)
{
	if (!NearTrialKey(Pawn)) return false;
	if (USanctumAudioSubsystem* Audio=USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::KeyPickup,0.92f);
	}
	Encounter(Current);
	return Active==Current;
}

bool ASanctumGameMode::NearRelic(const APawn* Pawn) const
{
	if (!Pawn || !Relics.IsValidIndex(Current) || !Relics[Current] || (Run.Recovered & (1u<<Current))) return false;
	const FVector Eye=Pawn->GetPawnViewLocation();
	const FVector Target=Relics[Current]->GetComponentLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SanctumReliquary),false,Pawn);
	return FVector::DistSquared(Pawn->GetActorLocation(),Target)<=FMath::Square(225.) &&
		!GetWorld()->LineTraceTestByChannel(Eye,Target,ECC_Visibility,Params);
}

bool ASanctumGameMode::TakeRelic(const APawn* Pawn)
{
	if (!NearRelic(Pawn)) return false;
	const int32 Option=ER::Sanctum::PlanTowerGallery(Floor.Rooms[Current]).Relic;
	if (!Run.Recover(Current,Option)) return false;
	Relics[Current]->SetVisibility(false);
	const FString& RelicName=ER::Sanctum::FSanctumCatalog::Get().GetRelic(Option).DisplayName;
	Message(FString::Printf(TEXT("藏室遗物  /  已取得%s"),*RelicName));
	if (USanctumAudioSubsystem* Audio=USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::RelicPickup,0.88f);
	}
	return true;
}

void ASanctumGameMode::Tick(float Dt)
{
	Super::Tick(Dt);
	using namespace ER::Sanctum;
	auto* PC=GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->GetPawn() || !Stage) return;
	AmbientClock+=Dt;
	for (int32 I=0;I<Monoliths.Num();++I)
	{
		if (UStaticMeshComponent* Comp=Monoliths[I].Get())
		{
			const FMonolithAnim& A=MonolithAnims[I];
			const float T=AmbientClock*A.BobSpeed+A.Phase;
			const float BobZ=FMath::Sin(T)*A.BobAmp+FMath::Sin(T*0.5f+1.1f)*(A.BobAmp*0.25f);
			const float MonolithPitch=FMath::Sin(T*0.63f+0.7f)*A.TiltAmp;
			const float MonolithRoll=FMath::Cos(T*0.51f+2.0f)*A.TiltAmp;
			const float MonolithYaw=A.BaseYaw+AmbientClock*A.YawSpeed;
			Comp->SetWorldLocationAndRotation(A.BaseLoc+FVector(0,0,BobZ),FRotator(MonolithPitch,MonolithYaw,MonolithRoll));
		}
	}
	for (int32 I=0;I<TrialKeys.Num();++I)
	{
		if (UStaticMeshComponent* KeyComp=TrialKeys[I].Get())
		{
			if (!KeyComp->IsVisible()) continue;
			const float T=AmbientClock*2.2f+float(I)*1.37f;
			const FVector BaseLoc=TrialKeyBaseLocs.IsValidIndex(I) ? TrialKeyBaseLocs[I] : KeyComp->GetComponentLocation();
			const float BobZ=FMath::Sin(T)*16.f;
			KeyComp->SetWorldLocationAndRotation(
				BaseLoc+FVector(0.f,0.f,BobZ),
				FRotator(28.f+FMath::Sin(T*0.7f)*8.f,AmbientClock*52.f+float(I)*47.f,35.f));
		}
	}
	if (!bEntered)
	{
		if (DeployScreen && DeployScreen->IsInViewport())
		{
			DeployScreen->TickLoading(Dt);
			return;
		}
		DeployScreen=nullptr;
		bEntered=true;
		PauseMovement(false);
		PC->bShowMouseCursor=false;
		PC->bEnableClickEvents=false;
		PC->bEnableMouseOverEvents=false;
		PC->SetInputMode(FInputModeGameOnly());
		Message(TEXT("左键射击  /  R 换弹  /  按住 Tab 查看楼层"));
	}
	bMap=PC->IsInputKeyDown(EKeys::Tab);
	NoticeTime-=Dt;
	Hurt-=Dt;
	Feedback-=Dt;
	HitMarkerTime=FMath::Max(0.f,HitMarkerTime-Dt);
	if (Run.bWon)
	{
		TravelDelay -= Dt;
		if (TravelDelay <= 0.f)
		{
			SetActorTickEnabled(false);
			UGameplayStatics::OpenLevel(this, TEXT("/Game/Battle/Maps/Lvl_NatureLevel"), true, Run.TravelOptions(Floor.Seed));
		}
		return;
	}
	if (Run.Vigor<=0)
	{
		if (PC->WasInputKeyJustPressed(EKeys::H) || PC->WasInputKeyJustPressed(EKeys::Escape))
		{
			ReturnToHall();
			return;
		}
		const bool bNew=PC->WasInputKeyJustPressed(EKeys::N);
		if (bNew || PC->WasInputKeyJustPressed(EKeys::R))
		{
			if (!Floor.Rooms.IsEmpty()) MountTransitScreen();
			const int32 Seed=bNew ? 1+int32(FPlatformTime::Cycles()&0x3fffffff) : Floor.Seed;
			UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true, EntryRun.TravelOptions(Seed));
		}
		return;
	}
	if (bMap && !Run.bReward && PC->WasInputKeyJustPressed(EKeys::H))
	{
		ReturnToHall();
		return;
	}
	if (Run.bReward)
	{
		int32 VW=0,VH=0;
		float MX=0.f,MY=0.f;
		PC->GetViewportSize(VW,VH);
		const bool bHasMouse=PC->GetMousePosition(MX,MY);
		HoveredReward=bHasMouse ? HitTestRewardCard(MX,MY,float(VW),float(VH)) : INDEX_NONE;
		PC->CurrentMouseCursor=(HoveredReward!=INDEX_NONE) ? EMouseCursor::Hand : EMouseCursor::Default;

		int32 Chosen=0;
		if (HoveredReward!=INDEX_NONE && PC->WasInputKeyJustPressed(EKeys::LeftMouseButton))
		{
			Chosen=HoveredReward+1;
		}
		else
		{
			int32 Option=1;
			for (auto Key : {EKeys::One,EKeys::Two,EKeys::Three})
			{
				if (PC->WasInputKeyJustPressed(Key)) { Chosen=Option; break; }
				++Option;
			}
		}
		if (Chosen>0 && Run.Choose(Chosen))
		{
			if (USanctumAudioSubsystem* Audio=USanctumAudioSubsystem::Get(this))
			{
				Audio->PlaySFX2D(ESanctumSFX::RelicPickup,0.88f);
			}
			SetRewardInput(PC,false);
			PauseMovement(false);
			Message(Run.Seals ? TEXT("终门已开启   /   可折返寻找另一枚印记") : TEXT("强化已生效   /   继续寻找印记"));
		}
		return;
	}
	if (IsCombatActive() && PC->WasInputKeyJustPressed(EKeys::R))
	{
		if (auto* Hero=Cast<ASanctumCharacter>(PC->GetPawn())) Hero->DoReload();
	}
	if (IsCombatActive() && PC->WasInputKeyJustPressed(EKeys::E) && TryOpenRelicDrop(PC))
	{
		return;
	}
	TickFloor(PC, Dt);
}

void ASanctumGameMode::TickFloor(APlayerController* PC, float Dt)
{
	using namespace ER::Sanctum;
	Current=Floor.Locate(PC->GetPawn()->GetActorLocation());
	if (Current>=0)
	{
		Run.Visited |= 1u<<Current;
		if (PC->WasInputKeyJustPressed(EKeys::E) && !TakeRelic(PC->GetPawn()) && !TryTakeTrialKey(PC->GetPawn()) && !Run.Done(Current))
		{
			if (Floor.Rooms[Current].Role==ERole::Rest && Run.Finish(Floor,Current))
			{
				if (USanctumAudioSubsystem* Audio=USanctumAudioSubsystem::Get(this))
				{
					Audio->PlaySFX2D(ESanctumSFX::SilverTreeHeal,0.90f);
				}
				Message(TEXT("银树回响   /   生命已恢复"));
			}
		}
	}
	if (Active>=0) UpdateTrial(PC,Dt);
}
