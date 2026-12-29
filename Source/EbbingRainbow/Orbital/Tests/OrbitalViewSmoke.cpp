#include "Campaign/Tests/ERSmokeDriverSubsystem.h"
#include "Orbital/Mode/OrbitalGameMode.h"

#if !UE_BUILD_SHIPPING
#include "Campaign/Combat/ERProjectile.h"
#include "Orbital/Player/OrbitalCharacter.h"
#include "Orbital/Framework/OrbitalGravityZone.h"
#include "Orbital/Framework/OrbitalMovementComponent.h"
#include "Orbital/World/OrbitalSceneBuilder.h"
#include "Orbital/World/OrbitalSolarSystem.h"
#include "Sanctum/Combat/SanctumRifle.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERLog.h"
#include "Engine/World.h"
#include "EngineUtils.h"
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
	int32 CheckedLaunches = 0;
	TWeakObjectPtr<ASanctumProjectile> FlightProbe;
	FVector LaunchPosition = FVector::ZeroVector;
	bool bVerifiedInertia = false;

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
			// Forward speed alone exceeds Vesper's muzzle speed. Both transverse axes
			// must also be inherited, even if the pilot stops immediately after firing.
			const FVector Drift(12000., 6000., 8000.);
			constexpr int32 GroundShots = 6;
			if (Frame == AutoStart) Hero->DoStartFiring();
			if (CheckedLaunches > GroundShots && !bVerifiedInertia)
			{
				ASanctumProjectile* Wave = FlightProbe.Get();
				if (!Wave || !Wave->IsPoolActive()) return Fail(TEXT("Lost free-flight projectile"));
				const FVector Measured = (Wave->GetActorLocation() - LaunchPosition) / Hero->GetWorld()->GetDeltaSeconds();
				const FVector Relative = Wave->GetActorForwardVector() * Rifle->GetWeaponRow().ProjectileSpeed;
				if (!(Measured - Drift).Equals(Relative, .1))
					return Fail(TEXT("Vesper did not retain launch velocity after braking"));
				bVerifiedInertia = true;
				UE_LOG(LogERWFC, Log, TEXT("[View] Vesper inertia PASS drift=%.2f relative=%.2f m/s"),
					Drift.Size() * .01, (Measured - Drift).Size() * .01);
			}
			if (CheckedLaunches <= GroundShots)
			{
				if (Rifle->GetBulletCount() < Rifle->GetMagazineSize() - CheckedLaunches)
				{
					const auto* Muzzle = CastChecked<USceneComponent>(Rifle->GetDefaultSubobjectByName(TEXT("MuzzlePoint")));
					FMinimalViewInfo POV;
					Hero->GetFirstPersonCameraComponent()->GetCameraView(0.f, POV);
					const FVector Tip = POV.TransformWorldToFirstPerson(Muzzle->GetComponentLocation(), true);
					double Miss = UE_DOUBLE_BIG_NUMBER;
					for (TActorIterator<ASanctumProjectile> It(Hero->GetWorld()); It; ++It)
					{
						if (It->IsPoolActive() && It->IsFromPlayer())
						{
							const double Distance = FVector::Dist(It->GetActorLocation(), Tip);
							if (Distance < Miss)
							{
								FlightProbe = *It;
								Miss = Distance;
							}
						}
					}
					UE_LOG(LogERWFC, Log, TEXT("[View] launch=%d muzzle error=%.4f cm"), CheckedLaunches + 1, Miss);
					if (Miss > .1) return Fail(TEXT("Shot detached from muzzle during orbital carry and turn"));
					++CheckedLaunches;
					if (CheckedLaunches == GroundShots)
					{
						// Leave the solar gravity field and all moving reference frames.
						const auto* Stage = Hero->GetStageActor();
						double Extent = Stage->GetSunActor()->GravityOuterRadius;
						for (const FOrbitalBodyRuntime& Body : Stage->GetBodies())
						{
							const double Far = Body.Orbit.SemiMajorAxis * (1. + Body.Orbit.Eccentricity);
							Extent = FMath::Max(Extent, Far + Body.CylinderHalfLength + Body.FrameCaptureRadius);
						}
						Hero->SetActorLocation(Stage->GetSunLocation() + FVector::UpVector * (Extent + 100000.),
							false, nullptr, ETeleportType::TeleportPhysics);
						Hero->SetSmokeViewDirection(FVector::ForwardVector);
						if (!Hero->IsInZeroG() || Hero->GetReferenceBodyIndex() != INDEX_NONE)
							return Fail(TEXT("Missing deep-space launch frame"));
						Hero->GetOrbitalMovement()->SetInertialDampeners(false);
						Hero->GetOrbitalMovement()->Velocity = Drift;
					}
					else if (CheckedLaunches > GroundShots)
					{
						LaunchPosition = FlightProbe->GetActorLocation();
						Hero->GetOrbitalMovement()->StopMovementImmediately();
					}
				}
				if (CheckedLaunches < GroundShots)
				{
					Hero->ApplyLookDelta(4.f, 0.f, 0.f);
					Hero->AddMovementInput(Hero->GetBodyQuat().GetRightVector(), .5f);
				}
			}
			if (Rifle->IsReloading() && Rifle->GetBulletCount() == 0) bSawEmpty = true;
			if (bSawEmpty && !Rifle->IsReloading() && Rifle->GetBulletCount() == Rifle->GetMagazineSize() - 1)
			{
				Hero->DoStopFiring();
				if (!bVerifiedInertia) return Fail(TEXT("Missing automatic fire launch checks"));
				UE_LOG(LogERWFC, Log, TEXT("[View] Vesper moving muzzle PASS shots=%d"), CheckedLaunches);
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
