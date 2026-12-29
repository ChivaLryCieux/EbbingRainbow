#include "Campaign/Tests/ERSmokeDriverSubsystem.h"
#include "Sanctum/Mode/NatureGameMode.h"

#if !UE_BUILD_SHIPPING
#include "Campaign/Progression/ERRunSubsystem.h"
#include "Camera/CameraComponent.h"
#include "Components/LightComponent.h"
#include "Core/ERLog.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Orbital/Mode/OrbitalGameMode.h"
#include "Orbital/World/OrbitalSceneBuilder.h"
#include "Sanctum/Combat/SanctumCharacter.h"
#include "Sanctum/Combat/SanctumEnemy.h"
#include "Campaign/Progression/ERRelicDrop.h"
#include "Sanctum/Combat/SanctumRifle.h"
#include "TimerManager.h"

namespace
{
bool bOrbitalCleared = false;

void CheckDestination(UWorld* World)
{
	if (!World) return;
	if (auto* GM = World->GetAuthGameMode<AOrbitalGameMode>())
	{
		// 通关后 ReturnToHall 会重新进入 Lvl_Cosmos 的 Oasis 大厅基地，战役标记已随 EndCampaign 清除。
		if (bOrbitalCleared && !GM->IsCampaign())
		{
			UE_LOG(LogERWFC, Log, TEXT("[Campaign] PASS returned to hall"));
			FPlatformMisc::RequestExit(false);
			return;
		}
		auto* Stage = GM->GetStageActor();
		const UERRunSubsystem* RunSub = UERRunSubsystem::Get(World);
		if (!GM->IsCampaign() || !Stage || Stage->GetTotalTargetCount() != 9 ||
			!RunSub || RunSub->GetHaste() != 2 || RunSub->GetHealth() <= 0 || GM->GetDrones().Num() < 4)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Campaign] Orbital entry check failed (cores=%d haste=%d hp=%d drones=%d)"),
				Stage ? Stage->GetTotalTargetCount() : -1,
				RunSub ? RunSub->GetHaste() : -1,
				RunSub ? RunSub->GetHealth() : -1,
				GM->GetDrones().Num());
			FPlatformMisc::RequestExit(false);
			return;
		}
		// Fire a test projectile along a clear approach to each core, including the far poles.
		for (auto& Target : Stage->GetTargets())
		{
			const FVector Center = Target->GetActorLocation();
			bool bFired = false;
			for (const FVector& Axis : {FVector::UpVector, -FVector::UpVector, FVector::RightVector,
				-FVector::RightVector, FVector::ForwardVector, -FVector::ForwardVector})
			{
				const FVector Start = Center + Axis * 500.;
				FHitResult Hit;
				if (!World->SweepSingleByChannel(Hit, Start, Center, FQuat::Identity, ECC_Visibility,
					FCollisionShape::MakeSphere(10.f)) || Hit.GetActor() != Target) continue;
				if (auto* Shot = World->SpawnActor<ASanctumProjectile>(Start, (-Axis).Rotation()))
				{
					const FVector TargetVel = Stage->GetBodyVelocityForActor(Target);
					Shot->InitProjectile(GM, true, -Axis * 6800. + TargetVel, 100.f, 10.f, FLinearColor::White, 1.f, FVector(.1), 1.f);
					bFired = true;
					break;
				}
			}
			if (!bFired)
			{
				UE_LOG(LogERWFC, Error, TEXT("[Campaign] No clear shot at core %d"), Target->GetTargetIndex());
				FPlatformMisc::RequestExit(false);
				return;
			}
		}
		FTimerHandle Timeout;
		World->GetTimerManager().SetTimer(Timeout, [Stage]()
		{
			if (Stage->GetShatteredCount() == 9)
			{
				bOrbitalCleared = true;
				return;
			}
			UE_LOG(LogERWFC, Error, TEXT("[Campaign] Missed orbital core"));
			FPlatformMisc::RequestExit(false);
		}, 2.f, false);
	}
}
}

void UERSmokeDriverSubsystem::TickCampaignSmoke(int32 Frame)
{
	UWorld* World = GetWorld();
	ANatureGameMode* GM = World ? World->GetAuthGameMode<ANatureGameMode>() : nullptr;
	if (!World || !GM) return;

	auto* PC = World->GetFirstPlayerController();
	auto* Hero = PC ? Cast<ASanctumCharacter>(PC->GetPawn()) : nullptr;
	auto* Rifle = Hero ? Hero->GetSanctumRifle() : nullptr;
	const auto* Light = Rifle ? Rifle->FindComponentByClass<ULightComponent>() : nullptr;
	const UERRunSubsystem* RunSub = UERRunSubsystem::Get(World);
	const int32 Health = RunSub ? RunSub->GetHealth() : 0;
	const int32 Haste = RunSub ? RunSub->GetHaste() : 0;
	if (!Rifle || Frame > 4200 || Health <= 0 || GM->Segments.Num() != 24 ||
		(Frame == 0 && (FVector::Dist2D(GM->Spawn, GM->Portal) < 5000. ||
			FVector::Dist(GM->Spawn, Hero->GetActorLocation()) > 60. || GM->IsPortalOpen() ||
			(Light && Light->IsVisible()))))
	{
		UE_LOG(LogERWFC, Error, TEXT("[Nature] FAIL frame=%d kills=%d rewards=%d hp=%d"), Frame, GM->Kills, GM->Rewards, Health);
		FPlatformMisc::RequestExit(false);
		return;
	}
	auto Key = [PC](const FKey& K, bool Down)
	{
		PC->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), K,
			Down ? IE_Pressed : IE_Released, Down ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
	};
	if (Frame == 0)
	{
		FCoreUObjectDelegates::PostLoadMapWithWorld.AddStatic(&CheckDestination);
		Key(EKeys::F, true);
	}
	if (Frame == 1) Key(EKeys::F, false);
	if (GM->IsRewardOpen())
	{
		if (PC->IsInputKeyDown(EKeys::F)) Key(EKeys::F, false);
		Key(EKeys::LeftMouseButton, false);
		Key(EKeys::Two, true);
	}
	else
	{
		if (PC->IsInputKeyDown(EKeys::Two)) Key(EKeys::Two, false);
		if (!GM->GetRelicDrops().IsEmpty())
		{
			if (PC->IsInputKeyDown(EKeys::LeftMouseButton)) Key(EKeys::LeftMouseButton, false);
			if (ASanctumRelicDrop* Drop = GM->GetRelicDrops()[0].Get())
			{
				if (!GM->NearRelicDrop(Hero))
				{
					Hero->GetCharacterMovement()->StopMovementImmediately();
					Hero->SetActorLocation(Drop->GetActorLocation() + FVector(0.f, 0.f, 145.f),
						false, nullptr, ETeleportType::TeleportPhysics);
				}
				else
				{
					Key(EKeys::F, !PC->IsInputKeyDown(EKeys::F));
				}
			}
		}
		else if (GM->IsPortalOpen())
		{
			if (GM->Rewards != 2 || Haste != 2 || !GM->Drones.IsEmpty())
			{
				UE_LOG(LogERWFC, Error, TEXT("[Nature] FAIL gate or reward state rewards=%d haste=%d drones=%d"),
					GM->Rewards, Haste, GM->Drones.Num());
				FPlatformMisc::RequestExit(false);
				return;
			}
			if (!GM->IsNearPortal(Hero))
			{
				Hero->GetCharacterMovement()->StopMovementImmediately();
				Hero->SetActorLocation(GM->Portal + FVector(0, 0, 110), false, nullptr, ETeleportType::TeleportPhysics);
			}
			else
			{
				UE_LOG(LogERWFC, Log, TEXT("[Nature] PASS kills=%d rewards=%d frames=%d"), GM->Kills, GM->Rewards, Frame);
				Key(EKeys::F, true);
				return;
			}
		}
		else if (!GM->Drones.IsEmpty() && IsValid(GM->Drones[0]) && !GM->Drones[0]->IsDead())
		{
			const FVector Eye = Hero->GetFirstPersonCameraComponent()->GetComponentLocation();
			PC->SetControlRotation((GM->Drones[0]->GetActorLocation() - Eye).Rotation());
			if (!PC->IsInputKeyDown(EKeys::LeftMouseButton)) Key(EKeys::LeftMouseButton, true);
		}
		else if (PC->IsInputKeyDown(EKeys::LeftMouseButton)) Key(EKeys::LeftMouseButton, false);
	}
	World->GetTimerManager().SetTimerForNextTick(
		FTimerDelegate::CreateUObject(this, &UERSmokeDriverSubsystem::TickCampaignSmoke, Frame + 1));
}
#endif
