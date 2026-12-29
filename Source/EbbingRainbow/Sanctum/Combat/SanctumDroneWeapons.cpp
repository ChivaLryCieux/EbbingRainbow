#include "Sanctum/Combat/SanctumEnemy.h"
#include "Campaign/Combat/ERProjectilePoolSubsystem.h"
#include "Audio/ERCombatAudio.h"
#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERAssetCatalog.h"
#include "Core/ERCollisionChannels.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	constexpr float ScanTime = .7f;
	constexpr float LockTime = .34f;
	constexpr float DarkTime = .16f;
	constexpr float FormTime = .68f;
	constexpr float HoldTime = .38f;
	constexpr float BurstSeconds = 1.f;
	constexpr int32 TracersPerBurst = 12;
}

void ASanctumDrone::InitRoomWeapons()
{
	auto MakeEffect = [this](UStaticMesh* Mesh, UMaterialInterface* Material)
	{
		auto* Part = NewObject<UStaticMeshComponent>(this);
		Part->SetupAttachment(BodySphere);
		Part->SetAbsolute(true, true, true);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetStaticMesh(Mesh);
		Part->SetMaterial(0, Material);
		Part->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		Part->SetCanEverAffectNavigation(false);
		Part->SetCastShadow(false);
		Part->SetVisibility(false);
		Part->RegisterComponent();
		return Part;
	};
	if (Kind == EDroneKind::SciFi)
	{
		ChargingBall = MakeEffect(UERAssetCatalog::Load<UStaticMesh>(this, TEXT("/Engine/BasicShapes/Sphere.Sphere")),
			UERAssetCatalog::Load<UMaterialInterface>(this, TEXT("/Game/Sanctum/Art/M_DronePulse.M_DronePulse")));
	}
	else if (auto* Pool = UERProjectilePoolSubsystem::Get(this))
	{
		auto* Cylinder = UERAssetCatalog::Load<UStaticMesh>(this, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		auto* Red = Pool->GetSharedGlowMaterial(FLinearColor(1.f, .002f, .003f), 12.f);
		for (int32 I = 0; I < 5; ++I) AimBeams.Add(MakeEffect(Cylinder, Red));
	}
}

void ASanctumDrone::HideWeaponEffects()
{
	for (auto& Beam : AimBeams) Beam->SetVisibility(false);
	if (ChargingBall) ChargingBall->SetVisibility(false);
}

FVector ASanctumDrone::GetGunOrigin() const
{
	return GetActorLocation() + GetActorForwardVector() * 28.f - GetActorUpVector() * 42.f;
}

void ASanctumDrone::UpdateLaser()
{
	// A moving fan crosses the sampled location and closes into a single stationary ray.
	const float ScanLeft = TelegraphTimer - LockTime - DarkTime;
	const float T = FMath::Clamp(1.f - ScanLeft / ScanTime, 0.f, 1.f);
	const float Spread = 1.f - FMath::SmoothStep(0.f, 1.f, T);
	const float Pan = SweepSign * 12.f * FMath::Sin((T * 2.f - .5f) * PI) * Spread;
	const FVector Start = GetGunOrigin();
	const FVector Aim = (LockedAim - Start).GetSafeNormal();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DroneLaser), false, this);
	for (int32 I = 0; I < AimBeams.Num(); ++I)
	{
		auto* Beam = AimBeams[I].Get();
		const int32 Lane = I - AimBeams.Num() / 2;
		const bool bVisible = TelegraphTimer > DarkTime && (Lane == 0 || ScanLeft > 0.f);
		Beam->SetVisibility(bVisible);
		if (!bVisible) continue;
		// Keep the merged ray fixed in world space until it switches off.
		if (ScanLeft <= 0.f && bLaserLocked) continue;
		const FVector Dir = Aim.RotateAngleAxis(Pan + Lane * 6.f * Spread, FVector::UpVector);
		const FVector End = Start + Dir * (FVector::Distance(Start, LockedAim) + 300.f);
		FHitResult Hit;
		const bool bBlocked = GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ER_TRACE_BATTLELOS, Params);
		const FVector Delta = (bBlocked ? Hit.ImpactPoint : End) - Start;
		const float Width = Lane == 0 ? FMath::Lerp(2.35f, 1.15f, Spread) : .92f;
		Beam->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(Dir).ToQuat(), Start + Delta * .5,
			FVector(Width / 50.f, Width / 50.f, Delta.Size() / 100.f)));
	}
	bLaserLocked = ScanLeft <= 0.f;
}

bool ASanctumDrone::TickPulseCharge(float Dt)
{
	const FVector Center = GetActorLocation();
	const FVector Dir = (LockedAim - Center).GetSafeNormal();
	if (bBraking)
	{
		TelegraphTimer -= Dt;
		if (TelegraphTimer < 0.f)
		{
			CancelVolley();
			return false;
		}
		const float HoverTolerance = 8.f + 24.f * GetFlightDamage();
		if (BodySphere->GetPhysicsLinearVelocity().Size() > HoverTolerance || GetActorForwardVector().Dot(Dir) < .99)
			return false;
		// Do not form a projectile through a wall or inside cover.
		FCollisionQueryParams Params(SCENE_QUERY_STAT(DroneCharge), false, this);
		FHitResult Hit;
		if (GetWorld()->SweepSingleByChannel(Hit, Center, Center + Dir * 146.f, FQuat::Identity,
			ER_TRACE_BATTLELOS, FCollisionShape::MakeSphere(43.f), Params))
		{
			CancelVolley();
			return false;
		}
		bBraking = false;
		TelegraphTimer = FormTime + HoldTime;
		ChargingBall->SetWorldLocation(Center + Dir * 146.f);
		ChargingBall->SetVisibility(true);
		if (auto* Audio = USanctumAudioSubsystem::Get(this))
			Audio->PlaySFXAtLocation(ESanctumSFX::DroneCharge, Center, .85f, .56f);
	}
	else
	{
		TelegraphTimer -= Dt;
	}
	const float Alpha = FMath::SmoothStep(0.f, FormTime, FormTime + HoldTime - TelegraphTimer);
	if (ChargingBall) ChargingBall->SetWorldScale3D(FVector(FMath::Lerp(.045f, .86f, Alpha)));
	if (HitFlashTimer <= 0.f && GlowLight)
	{
		if (CachedGlowMode != 3)
		{
			GlowLight->SetLightColor(FLinearColor(.62f, .84f, 1.f));
			CachedGlowMode = 3;
		}
		GlowLight->SetIntensity(BaseLightIntensity * (1.5f + 6.f * Alpha));
	}
	if (TelegraphTimer > 0.f) return false;

	const FVector Muzzle = ChargingBall->GetComponentLocation();
	const FVector FireDir = (LockedAim - Muzzle).GetSafeNormal();
	if (GetActorForwardVector().Dot(FireDir) < .99)
	{
		CancelVolley();
		return false;
	}
	SpawnOrb(FireDir, 650.f, 43.f, RoomShotDamage, ESanctumRound::Pulse);
	if (auto* Audio = USanctumAudioSubsystem::Get(this))
		Audio->PlaySFXAtLocation(ESanctumSFX::DroneFire, Muzzle, .95f, .62f);
	return true;
}

void ASanctumDrone::TickRoomAttack(float Dt, const FVector& PlayerAim, bool bCanAim)
{
	if (BurstElapsed >= 0.f)
	{
		TickBurst(Dt);
		return;
	}
	const bool bPulse = Kind == EDroneKind::SciFi;
	if (!bTelegraphing)
	{
		AttackCooldown -= Dt;
		if (!bCanAim || AttackCooldown > 0.f) return;
		const FVector Toward = PlayerAim - GetActorLocation();
		if (Toward.Size2D() > 150.f &&
			GetActorForwardVector().GetSafeNormal2D().Dot(Toward.GetSafeNormal2D()) < .86) return;
		bTelegraphing = true;
		bBraking = bPulse;
		bLaserLocked = false;
		HoverAnchor = GetActorLocation() + BodySphere->GetPhysicsLinearVelocity() * .10f;
		LockedAim = PlayerAim;
		TelegraphTimer = bPulse ? 1.6f : ScanTime + LockTime + DarkTime;
		if (!bPulse)
		{
			SweepSign = StrafeSign;
			const FVector Right = FVector::CrossProduct(FVector::UpVector, Toward).GetSafeNormal();
			LockedAim += Right * WeaponRandom.FRandRange(-85.f, 85.f) - FVector(0, 0, 30);
			if (auto* Audio = USanctumAudioSubsystem::Get(this))
				Audio->PlaySFXAtLocation(ESanctumSFX::DroneCharge, GetGunOrigin(), .74f, .54f);
		}
		Dt = 0.f;
	}

	if (bPulse)
	{
		if (!TickPulseCharge(Dt)) return;
	}
	else
	{
		TelegraphTimer -= Dt;
		UpdateLaser();
		if (TelegraphTimer > 0.f) return;
		BurstShots = 0;
		BurstElapsed = 0.f;
		TickBurst(-TelegraphTimer);
	}
	HideWeaponEffects();
	AttackCooldown = RoomCadence * WeaponRandom.FRandRange(.92f, 1.08f);
	bTelegraphing = false;
	++PatternToggle;
}

void ASanctumDrone::TickBurst(float Dt)
{
	BurstElapsed += Dt;
	// Absolute shot times keep the duration and number of rounds independent of frame rate.
	while (BurstShots < TracersPerBurst && BurstShots * BurstSeconds / TracersPerBurst <= BurstElapsed)
	{
		const float T = float(BurstShots) / (TracersPerBurst - 1);
		const float Pan = SweepSign * FMath::Lerp(-6.5f, 6.5f, T);
		const FVector Axis = (LockedAim - GetGunOrigin()).GetSafeNormal().RotateAngleAxis(Pan, FVector::UpVector);
		const FVector Dir = WeaponRandom.VRandCone(Axis, FMath::DegreesToRadians(4.2f));
		SpawnOrb(Dir, 3850.f, 5.f, RoomShotDamage, ESanctumRound::Tracer);
		if (auto* Audio = USanctumAudioSubsystem::Get(this))
		{
			Audio->PlaySFXAtLocation(ESanctumSFX::DroneFire, GetGunOrigin(), .43f, WeaponRandom.FRandRange(1.42f, 1.65f));
		}
		++BurstShots;
	}
	if (BurstElapsed >= BurstSeconds) BurstElapsed = -1.f;
}
