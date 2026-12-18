#include "Campaign/Tests/ERSmokeDriverSubsystem.h"
#include "Orbital/OrbitalGameMode.h"

#if !UE_BUILD_SHIPPING
#include "Orbital/OrbitalCharacter.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "Orbital/OrbitalSolarSystem.h"
#include "Sanctum/SanctumRifle.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERLog.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"

namespace
{
struct FViewCheck
{
	int32 Frame = 0;
	FVector GripHome = FVector::ZeroVector, LeftHome = FVector::ZeroVector, EyeHome = FVector::ZeroVector;
	FTransform Mount = FTransform::Identity;
	FTransform MeshHome = FTransform::Identity;
	double MaxGripDrift = 0., MaxLeftDrift = 0., MaxReach = 0.;
	bool bSawEmpty = false;

	void Tick(AOrbitalCharacter* Hero)
	{
		auto Fail = [&](const TCHAR* Reason)
		{
			UE_LOG(LogERWFC, Error, TEXT("[View] FAIL frame=%d %s"), Frame, Reason);
			FPlatformMisc::RequestExit(false);
		};
		auto* Mesh = Hero->GetFirstPersonMesh();
		auto* Rifle = Hero->GetSanctumRifle();
		auto* Gun = Rifle ? Cast<UStaticMeshComponent>(Rifle->GetDefaultSubobjectByName(TEXT("RifleFirstPersonMesh"))) : nullptr;
		if (!Mesh || !Gun || !Mesh->DoesSocketExist(TEXT("HandGrip_R")) || !Mesh->DoesSocketExist(TEXT("hand_l")))
			return Fail(TEXT("Missing view model"));

		const FTransform View = Hero->GetFirstPersonCameraComponent()->GetComponentTransform();
		const FVector Eye = Hero->GetActorTransform().InverseTransformPosition(View.GetLocation());
		const FVector Grip = View.InverseTransformPosition(Mesh->GetSocketLocation(TEXT("HandGrip_R")));
		const FVector Left = View.InverseTransformPosition(Mesh->GetSocketLocation(TEXT("hand_l")));
		constexpr float Pitches[] = {0.f, 35.f, -35.f};
		constexpr int32 Steps = 250;
		constexpr int32 Bays = 3;
		constexpr int32 AutoStart = Steps * Bays * UE_ARRAY_COUNT(Pitches);
		const int32 Bay = (Frame / Steps) % Bays;
		const int32 Step = Frame % Steps;
		if (Frame < AutoStart)
		{
			const FVector Gravity[] = {{0,0,-1}, {0,1,0}, {0,0,1}};
			const float Pitch = Pitches[Frame / (Steps * Bays)];
			if (Step == 0)
			{
				const AOrbitalStageActor* Stage = Hero->GetStageActor();
				const FOrbitalBodyRuntime* Glacier = Stage ? Stage->GetBody(2) : nullptr;
				const AOrbitalGravityZone* Zone = Glacier ? Glacier->PrimaryZone.Get() : nullptr;
				if (!Glacier || !Zone) return Fail(TEXT("Missing Glacier gravity zone for view check"));

				const FVector OutWorld = -Gravity[Bay];
				const FVector Center = Glacier->CurrTransform.GetLocation();
				const float ProbeR = Zone->GetSurfaceRadius() + 4500.f;
				FHitResult GroundHit;
				FVector SpawnLoc = Center + OutWorld * (Zone->GetSurfaceRadius() + 120.f);
				if (Hero->GetWorld()->LineTraceSingleByChannel(
					GroundHit, Center + OutWorld * ProbeR, Center, ECC_Visibility))
				{
					SpawnLoc = GroundHit.ImpactPoint + OutWorld * 105.f;
				}

				Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
				Hero->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
				Hero->SetActorLocation(SpawnLoc, false, nullptr, ETeleportType::TeleportPhysics);
				Hero->GetCharacterMovement()->StopMovementImmediately();
				Hero->RefreshOrbitalFrameAfterTeleport();
				Hero->SetSmokeViewDirection(FVector::ForwardVector);
				Hero->ApplyLookDelta(0.f, Pitch, 0.f);
			}
			if (Step == 40)
			{
				GripHome = Grip;
				LeftHome = Left;
				EyeHome = Eye;
				Mount = Gun->GetRelativeTransform();
				MeshHome = Mesh->GetRelativeTransform();
				MaxGripDrift = MaxLeftDrift = MaxReach = 0.;
			}
			if (Step >= 40)
			{
				if (!Mesh->IsBoneHiddenByName(TEXT("neck_01"))) return Fail(TEXT("Head can clip through camera"));
				if (!Hero->GetActiveGravityDir().Equals(Gravity[Bay], .03)) return Fail(TEXT("Wrong gravity"));
				if (!Eye.Equals(EyeHome, .01) || !View.GetRotation().Equals(Hero->GetViewQuat(), .0001))
					return Fail(TEXT("Animation moved camera"));
			}
			if (Step >= 45 && Step < 118)
			{
				MaxGripDrift = FMath::Max(MaxGripDrift, FVector::Dist(GripHome, Grip));
				MaxLeftDrift = FMath::Max(MaxLeftDrift, FVector::Dist(LeftHome, Left));
				if (Step < 117) Hero->ApplyLookDelta(5.f, 0.f, 0.f);
			}
			if (Step == 120) { Hero->DoStartFiring(); Hero->DoStopFiring(); }
			if (Step == 128) Hero->DoReload();
			if (Step >= 145 && Step <= 210)
			{
				if (!Rifle->IsReloading() || !Gun->GetRelativeTransform().Equals(Mount, .05))
					return Fail(TEXT("Weapon detached from grip during reload"));
				if (Grip.X < 15. || FMath::Abs(Grip.Y) > Grip.X * .7) return Fail(TEXT("Grip outside horizontal view"));
				MaxReach = FMath::Max(MaxReach, FVector::Dist(Left, LeftHome));
			}
			if (Step == Steps - 1)
			{
				const double EndGripDist = FVector::Dist(Grip, GripHome);
				const double EndLeftDist = FVector::Dist(Left, LeftHome);
				const FTransform MeshRel = Mesh->GetRelativeTransform();
				UE_LOG(LogERWFC, Log, TEXT("[View] bay=%d yaw=360 pitch=%.0f gripDrift=%.2f leftDrift=%.2f reloadReach=%.1f cm endGrip=%.2f endLeft=%.2f reloading=%d bullets=%d/%d meshRel=%s"),
					Bay, Pitch, MaxGripDrift, MaxLeftDrift, MaxReach, EndGripDist, EndLeftDist,
					Rifle->IsReloading() ? 1 : 0, Rifle->GetBulletCount(), Rifle->GetMagazineSize(), *MeshRel.ToString());
				if (MaxGripDrift > 1.5 || MaxLeftDrift > 3.) return Fail(TEXT("Yaw changed arm framing"));
				if (MaxReach < 20. || EndGripDist > 2. || EndLeftDist > 4. ||
					Rifle->IsReloading() || Rifle->GetBulletCount() != Rifle->GetMagazineSize() ||
					!MeshRel.Equals(MeshHome, .001))
					return Fail(TEXT("Reload or recovery pose"));
			}
		}
		else
		{
			if (Frame == AutoStart) Hero->DoStartFiring();
			if (Rifle->IsReloading() && Rifle->GetBulletCount() == 0) bSawEmpty = true;
			if (bSawEmpty && !Rifle->IsReloading() && Rifle->GetBulletCount() == Rifle->GetMagazineSize() - 1)
			{
				Hero->DoStopFiring();
				UE_LOG(LogERWFC, Log, TEXT("[View] PASS three gravity frames, manual reload, empty reload and resume"));
				FPlatformMisc::RequestExit(false);
				return;
			}
			if (Frame > AutoStart + 450) return Fail(TEXT("Automatic reload did not resume"));
		}
		++Frame;
		Hero->GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Hero,
			[Next = *this, Hero]() mutable { Next.Tick(Hero); }));
	}
};
}

void UERSmokeDriverSubsystem::StartOrbitalViewSmoke()
{
	auto* Hero = CastChecked<AOrbitalCharacter>(GetWorld()->GetFirstPlayerController()->GetPawn());
	FViewCheck{}.Tick(Hero);
}
#endif
