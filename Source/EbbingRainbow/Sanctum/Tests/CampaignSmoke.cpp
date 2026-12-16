#include "Sanctum/NatureGameMode.h"

#if !UE_BUILD_SHIPPING
#include "Camera/CameraComponent.h"
#include "Components/LightComponent.h"
#include "Core/ERLog.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Orbital/OrbitalGameMode.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "Sanctum/SanctumCharacter.h"
#include "Sanctum/SanctumEnemy.h"
#include "Sanctum/SanctumRelicDrop.h"
#include "Sanctum/SanctumRifle.h"
#include "TimerManager.h"

namespace
{
void CheckDestination(UWorld* World)
{
	if (!World) return;
	if (auto* GM = World->GetAuthGameMode<AOrbitalGameMode>())
	{
		auto* Stage = GM->GetStageActor();
		if (!GM->IsCampaign() || !Stage || Stage->GetTotalTargetCount() != 9)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Campaign] Missing orbital cores"));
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
					Shot->InitProjectile(GM, true, -Axis * 6800., 100.f, 10.f, FLinearColor::White, 1.f, FVector(.1), 1.f);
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
			if (Stage->GetShatteredCount() == 9) return;
			UE_LOG(LogERWFC, Error, TEXT("[Campaign] Missed orbital core"));
			FPlatformMisc::RequestExit(false);
		}, 2.f, false);
	}
	else if (UGameplayStatics::GetCurrentLevelName(World) == TEXT("Lvl_Hall"))
	{
		UE_LOG(LogERWFC, Log, TEXT("[Campaign] PASS returned to hall"));
		FPlatformMisc::RequestExit(false);
	}
}
}

void ANatureGameMode::CampaignSmoke(int32 Frame)
{
	auto* PC = GetWorld()->GetFirstPlayerController();
	auto* Hero = PC ? Cast<ASanctumCharacter>(PC->GetPawn()) : nullptr;
	auto* Rifle = Hero ? Hero->GetSanctumRifle() : nullptr;
	const auto* Light = Rifle ? Rifle->FindComponentByClass<ULightComponent>() : nullptr;
	if (!Rifle || Frame > 4200 || Run.Vigor <= 0 || Segments.Num() != 24 ||
		(Frame == 0 && (FVector::Dist2D(Spawn, Portal) < 5000. ||
			FVector::Dist(Spawn, Hero->GetActorLocation()) > 60. || IsPortalOpen() ||
			(Light && Light->IsVisible()))))
	{
		UE_LOG(LogERWFC, Error, TEXT("[Nature] FAIL frame=%d kills=%d rewards=%d hp=%d"), Frame, Kills, Rewards, Run.Vigor);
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
		Key(EKeys::E, true);
	}
	if (Frame == 1) Key(EKeys::E, false);
	if (Run.bReward)
	{
		if (PC->IsInputKeyDown(EKeys::E)) Key(EKeys::E, false);
		Key(EKeys::LeftMouseButton, false);
		Key(EKeys::Two, true);
	}
	else
	{
		if (PC->IsInputKeyDown(EKeys::Two)) Key(EKeys::Two, false);
		if (!GetRelicDrops().IsEmpty())
		{
			if (PC->IsInputKeyDown(EKeys::LeftMouseButton)) Key(EKeys::LeftMouseButton, false);
			if (ASanctumRelicDrop* Drop = GetRelicDrops()[0].Get())
			{
				if (!NearRelicDrop(Hero))
				{
					Hero->GetCharacterMovement()->StopMovementImmediately();
					Hero->SetActorLocation(Drop->GetActorLocation() + FVector(0.f, 0.f, 145.f),
						false, nullptr, ETeleportType::TeleportPhysics);
				}
				else
				{
					Key(EKeys::E, !PC->IsInputKeyDown(EKeys::E));
				}
			}
		}
		else if (IsPortalOpen())
		{
			if (Rewards != 2 || Run.Haste != 2 || !Drones.IsEmpty())
			{
				UE_LOG(LogERWFC, Error, TEXT("[Nature] FAIL gate or reward state"));
				FPlatformMisc::RequestExit(false);
				return;
			}
			if (!IsNearPortal(Hero))
			{
				Hero->GetCharacterMovement()->StopMovementImmediately();
				Hero->SetActorLocation(Portal + FVector(0,0,110), false, nullptr, ETeleportType::TeleportPhysics);
			}
			else
			{
				UE_LOG(LogERWFC, Log, TEXT("[Nature] PASS kills=%d rewards=%d frames=%d"), Kills, Rewards, Frame);
				Key(EKeys::E, true);
				return;
			}
		}
		else if (!Drones.IsEmpty() && IsValid(Drones[0]) && !Drones[0]->IsDead())
		{
			const FVector Eye = Hero->GetFirstPersonCameraComponent()->GetComponentLocation();
			PC->SetControlRotation((Drones[0]->GetActorLocation() - Eye).Rotation());
			if (!PC->IsInputKeyDown(EKeys::LeftMouseButton)) Key(EKeys::LeftMouseButton, true);
		}
		else if (PC->IsInputKeyDown(EKeys::LeftMouseButton)) Key(EKeys::LeftMouseButton, false);
	}
	GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &ANatureGameMode::CampaignSmoke, Frame + 1));
}
#endif
