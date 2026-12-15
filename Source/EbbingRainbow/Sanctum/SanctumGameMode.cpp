#include "Sanctum/SanctumGameMode.h"
#include "Sanctum/SanctumCatalog.h"
#include "Sanctum/SanctumCharacter.h"
#include "Sanctum/SanctumEnemy.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERLog.h"
#include "EngineUtils.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"
#include "Legacy/Legion/UI/LegionDeployScreen.h"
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

void ASanctumGameMode::StartPlay()
{
	using namespace ER::Sanctum;
	int32 Seed=UGameplayStatics::GetIntOption(OptionsString,TEXT("SanctumSeed"),0);
#if !UE_BUILD_SHIPPING
	if (!Seed) FParse::Value(FCommandLine::Get(),TEXT("SanctumSeed="),Seed);
#endif
	if (!Seed) Seed=FMath::Max(1,int32(FPlatformTime::Cycles()&0x7fffffff));
	Floor=Generate(Seed);
	check(Floor.Check());
	Build();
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
	if (auto* Hero=Cast<AHallFirstPersonCharacter>(PC->GetPawn()))
	{
		auto* Camera=Hero->GetFirstPersonCameraComponent();
		auto& Post=Camera->PostProcessSettings;
		Post.bOverride_MotionBlurAmount=true;
		Post.MotionBlurAmount=0;
		Camera->SetFieldOfView(94.f);
	}
	UE_LOG(LogERWFC,Log,TEXT("[Sanctum] Seed=%d rooms=%d links=%d pawn=%s"),
		Seed,Floor.Rooms.Num(),Floor.Links.Num(),*GetNameSafe(PC->GetPawn()));
	const bool bSkipDeploy=
#if !UE_BUILD_SHIPPING
		FParse::Param(FCommandLine::Get(),TEXT("SanctumSmoke")) ||
		FParse::Param(FCommandLine::Get(),TEXT("SanctumInputSmoke")) ||
		FParse::Param(FCommandLine::Get(),TEXT("NoDeployScreen"));
#else
		false;
#endif
	if (!bSkipDeploy)
	{
		if (ULegionDeployScreen* Screen=CreateWidget<ULegionDeployScreen>(PC,ULegionDeployScreen::StaticClass()))
		{
			DeployScreen=Screen;
			bEntered=false;
			Screen->SetupSanctumLoading();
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
	if (FParse::Param(FCommandLine::Get(),TEXT("SanctumSmoke")))
		GetWorldTimerManager().SetTimerForNextTick(this,&ASanctumGameMode::Smoke);
	else if (FParse::Param(FCommandLine::Get(),TEXT("SanctumInputSmoke")) &&
		FParse::Param(FCommandLine::Get(),TEXT("nullrhi")))
		GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this,&ASanctumGameMode::InputSmoke,0,0));
#endif
}

void ASanctumGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
	for (auto& Drone : Drones)
	{
		if (Drone) Drone->Destroy();
	}
	Drones.Reset();
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ASanctumProjectile> It(World); It; ++It)
		{
			It->Destroy();
		}
	}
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

void ASanctumGameMode::ApplyPlayerDamage(int32 Amount)
{
	if (!IsCombatActive() || Amount <= 0) return;
	Run.Vigor = FMath::Max(0, Run.Vigor - Amount);
	Hurt = 0.5f;
	if (!Run.Vigor)
	{
		PauseMovement(true);
	}
}

void ASanctumGameMode::NotifyHitFeedback()
{
	HitMarkerTime = 0.14f;
	Feedback = 0.14f;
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
		NotifyHitFeedback();
		if (Integrity[J] <= 0)
		{
			Cores[J]->SetVisibility(false);
			if (Focus == J) Focus = INDEX_NONE;
			if (!Integrity.ContainsByPredicate([](int32 N){ return N > 0; }))
			{
				Run.Finish(Floor, Active);
				SetDoor();
				Active = INDEX_NONE;
				for (auto& Mark : Warning) Mark->SetVisibility(false);
				PauseMovement(true);
				if (Run.bReward) SetRewardInput(GetWorld()->GetFirstPlayerController(), true);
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
		if (ULegionDeployScreen* Screen=CreateWidget<ULegionDeployScreen>(PC,ULegionDeployScreen::StaticClass()))
		{
			Screen->SetupSanctumTransit();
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
	const auto& Cat=ER::Sanctum::FSanctumCatalog::Get();
	const FSanctumEnemyRow* SealSpec=Cat.FindEnemy(TEXT("FloatingSeal"));
	const FSanctumEnemyRow* RingSpec=Cat.FindEnemy(TEXT("ResonanceRing"));
	const int32 BaseCoreHP=SealSpec ? FMath::Max(1,SealSpec->BaseIntegrity) : 3;
	const int32 BaseBudget=FMath::Max(1,Cat.GetRoom(Floor.Rooms[Id].Hall).EncounterBudgetBase);
	const bool bFinal=Id==Floor.Exit;
	Integrity.Init((bFinal ? BaseCoreHP+2 : BaseCoreHP)+Run.Pressure/2,
		bFinal ? 6 : FMath::Min(5,BaseBudget+Run.Pressure/2));
	Clock=0;
	RingTime=RingSpec ? FMath::Max(.4f,RingSpec->CadenceSeconds) : 1.3f;
	Focus=INDEX_NONE;
	for (int32 J=0;J<Cores.Num();++J) Cores[J]->SetVisibility(J<Integrity.Num());
	Message(TEXT("按住左键消解浮印   /   离开琥珀色圆环"));
}

void ASanctumGameMode::UpdateTrial(APlayerController* PC,float Dt)
{
	const auto& Cat=ER::Sanctum::FSanctumCatalog::Get();
	const FSanctumEnemyRow* SealSpec=Cat.FindEnemy(TEXT("FloatingSeal"));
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
	const FVector C=Floor.Rooms[Active].Center();
	FVector Eye;
	FRotator Aim;
	PC->GetPlayerViewPoint(Eye,Aim);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SanctumFocus),false,PC->GetPawn());
	double Best=0;
	Focus=INDEX_NONE;
	for (int32 J=0;J<Integrity.Num();++J)
	{
		if (Integrity[J]<=0) continue;
		const double Angle=J*2*PI/Integrity.Num()+Clock*.19;
		const FVector P=C+FVector(1320*FMath::Cos(Angle),1320*FMath::Sin(Angle),530+110*FMath::Sin(Clock+J));
		Cores[J]->SetWorldTransform(FTransform(FRotator(28,Clock*36+J*60,42),P,FVector(1.28,1.28,2.18)));
		const FVector Ray=P-Eye;
		const double Dot=FVector::DotProduct(Aim.Vector(),Ray.GetSafeNormal());
		const double Len=Ray.Size();
		if (Dot<=Best || Dot<.985 || Len*Len*(1-Dot*Dot)>FMath::Square(146.+Len*.024)) continue;
		if (GetWorld()->LineTraceTestByChannel(Eye,P,ECC_Visibility,Params)) continue;
		Best=Dot;
		Focus=J;
	}
	if (Focus>=0 && Feedback<=0 && PC->IsInputKeyDown(EKeys::LeftMouseButton))
	{
		const float CoreCadence=SealSpec ? FMath::Max(.05f,SealSpec->CadenceSeconds) : .27f;
		Feedback=CoreCadence/(1+.32f*Run.Haste);
		Integrity[Focus]-=1+Run.Power;
		if (Integrity[Focus]<=0)
		{
			Cores[Focus]->SetVisibility(false);
			Focus=INDEX_NONE;
			if (!Integrity.ContainsByPredicate([](int32 N){return N>0;}))
			{
				Run.Finish(Floor,Active);
				SetDoor();
				Active=INDEX_NONE;
				for (auto& Mark : Warning) Mark->SetVisibility(false);
				PauseMovement(true);
				if (Run.bReward) SetRewardInput(PC,true);
				return;
			}
		}
	}
	// A pulse fixes its centre before the tell. Leaving the circle always evades it.
	const float Previous=RingTime;
	RingTime-=Dt;
	const float Tell=FMath::Max(1.12f,1.75f-.075f*Run.Pressure);
	if (Previous>0 && RingTime<=0) Impact=Here;
	const double Radius=375+Run.Pressure*17;
	if (RingTime<=-Tell)
	{
		if (FVector::Dist2D(Here,Impact)<Radius)
		{
			const int32 BaseDmg=RingSpec ? FMath::Max(1,RingSpec->BaseDamage) : 12;
			Run.Vigor=FMath::Max(0,Run.Vigor-BaseDmg-Run.Pressure*2);
			Hurt=.5f;
			if (!Run.Vigor) PauseMovement(true);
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
	if (!bEntered)
	{
		if (DeployScreen && DeployScreen->IsInViewport())
		{
			DeployScreen->TickSanctumLoading(Dt);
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
	if (Run.bWon || Run.Vigor<=0)
	{
		if (PC->WasInputKeyJustPressed(EKeys::H) || PC->WasInputKeyJustPressed(EKeys::Escape))
		{
			ReturnToHall();
			return;
		}
		const bool bNew=PC->WasInputKeyJustPressed(EKeys::N);
		if (bNew || PC->WasInputKeyJustPressed(EKeys::R))
		{
			MountTransitScreen();
			const int32 Seed=bNew ? 1+int32(FPlatformTime::Cycles()&0x3fffffff) : Floor.Seed;
			UGameplayStatics::OpenLevel(this,TEXT("/Game/Battle/Maps/Lvl_Sanctum"),true,FString::Printf(TEXT("SanctumSeed=%d"),Seed));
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
	Current=Floor.Locate(PC->GetPawn()->GetActorLocation());
	if (Current>=0)
	{
		Run.Visited |= 1u<<Current;
		if (PC->WasInputKeyJustPressed(EKeys::E) && !TakeRelic(PC->GetPawn()) && !Run.Done(Current))
		{
			if (Floor.Rooms[Current].Role==ERole::Rest && Run.Finish(Floor,Current))
				Message(TEXT("银树回响   /   生命已恢复"));
			else if (Active==INDEX_NONE) Encounter(Current);
		}
	}
	if (Active>=0) UpdateTrial(PC,Dt);
}
