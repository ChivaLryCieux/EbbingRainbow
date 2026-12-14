#include "Sanctum/SanctumGameMode.h"
#include "Hall/HallFirstPersonCharacter.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERLog.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"

ASanctumGameMode::ASanctumGameMode()
{
	DefaultPawnClass = AHallFirstPersonCharacter::StaticClass();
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
	PC->SetInputMode(FInputModeGameOnly());
	PC->bShowMouseCursor=false;
	if (auto* Sub=ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
	{
		for (const TCHAR* Path : {TEXT("/Game/Input/IMC_Default.IMC_Default"),TEXT("/Game/Input/IMC_MouseLook.IMC_MouseLook")})
		{
			auto* MC=LoadObject<UInputMappingContext>(nullptr,Path);
			if (MC && !Sub->HasMappingContext(MC))
			{
				Sub->AddMappingContext(MC,0);
				Inputs.Add(MC);
			}
		}
	}
	if (auto* Hero=Cast<AHallFirstPersonCharacter>(PC->GetPawn()))
	{
		auto* Camera=Hero->GetFirstPersonCameraComponent();
		auto& Post=Camera->PostProcessSettings;
		Post.bOverride_AutoExposureMinBrightness=Post.bOverride_AutoExposureMaxBrightness=true;
		Post.AutoExposureMinBrightness=-1.8f;
		Post.AutoExposureMaxBrightness=2.4f;
		Post.bOverride_AutoExposureBias=true;
		Post.AutoExposureBias=0;
		Post.bOverride_MotionBlurAmount=true;
		Post.MotionBlurAmount=0;
		Post.bOverride_BloomIntensity=true;
		Post.BloomIntensity=.28f;
		Camera->SetFieldOfView(94.f);
	}
	UE_LOG(LogERWFC,Log,TEXT("[Sanctum] Seed=%d rooms=%d links=%d pawn=%s"),
		Seed,Floor.Rooms.Num(),Floor.Links.Num(),*GetNameSafe(PC->GetPawn()));
	Message(TEXT("沿白光进入圣殿   /   按住 Tab 查看楼层"));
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
	if (auto* PC=GetWorld()->GetFirstPlayerController())
		if (auto* Sub=ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
			for (auto Context : Inputs) Sub->RemoveMappingContext(Context);
	Super::EndPlay(Reason);
}

void ASanctumGameMode::PauseMovement(bool bPaused)
{
	if (auto* PC=GetWorld()->GetFirstPlayerController())
	{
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
	const bool bFinal=Id==Floor.Exit;
	Integrity.Init((bFinal ? 5 : 3)+Run.Pressure/2,bFinal ? 6 : FMath::Min(5,3+Run.Pressure/2));
	Clock=0;
	RingTime=1.3f;
	Focus=INDEX_NONE;
	for (int32 J=0;J<Cores.Num();++J) Cores[J]->SetVisibility(J<Integrity.Num());
	Message(TEXT("按住左键消解浮印   /   离开琥珀色圆环"));
}

void ASanctumGameMode::UpdateTrial(APlayerController* PC,float Dt)
{
	const bool bInside=Current==Active;
	if (!bInside)
	{
		for (auto& Mark : Warning) Mark->SetVisibility(false);
		RingTime=1.3f;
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
		Feedback=.27f/(1+.32f*Run.Haste);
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
			Run.Vigor=FMath::Max(0,Run.Vigor-12-Run.Pressure*2);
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
	const TCHAR* Names[]={TEXT("棱镜"),TEXT("急拍"),TEXT("白枝")};
	Message(FString::Printf(TEXT("藏室遗物  /  已取得%s"),Names[Option-1]));
	return true;
}

void ASanctumGameMode::Tick(float Dt)
{
	Super::Tick(Dt);
	using namespace ER::Sanctum;
	auto* PC=GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->GetPawn() || !Stage) return;
	bMap=PC->IsInputKeyDown(EKeys::Tab);
	NoticeTime-=Dt;
	Hurt-=Dt;
	Feedback-=Dt;
	if (Run.bWon || Run.Vigor<=0)
	{
		const bool bNew=PC->WasInputKeyJustPressed(EKeys::N);
		if (bNew || PC->WasInputKeyJustPressed(EKeys::R))
		{
			const int32 Seed=bNew ? 1+int32(FPlatformTime::Cycles()&0x3fffffff) : Floor.Seed;
			UGameplayStatics::OpenLevel(this,TEXT("/Game/Battle/Maps/Lvl_Sanctum"),true,FString::Printf(TEXT("SanctumSeed=%d"),Seed));
		}
		return;
	}
	if (Run.bReward)
	{
		int32 Option=1;
		for (auto Key : {EKeys::One,EKeys::Two,EKeys::Three})
		{
			if (PC->WasInputKeyJustPressed(Key) && Run.Choose(Option))
			{
				PauseMovement(false);
				Message(Run.Seals ? TEXT("终门已开启   /   可折返寻找另一枚印记") : TEXT("强化已生效   /   继续寻找印记"));
				break;
			}
			++Option;
		}
		return;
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
