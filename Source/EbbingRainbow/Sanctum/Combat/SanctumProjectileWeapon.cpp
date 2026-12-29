#include "Sanctum/Combat/SanctumProjectileWeapon.h"
#include "Sanctum/Combat/SanctumCharacter.h"
#include "Audio/ERCombatAudio.h"
#include "Campaign/Host/ERLayerGameModeBase.h"
#include "Campaign/Combat/ERCombatVFX.h"
#include "Campaign/Combat/ERProjectile.h"
#include "Campaign/Combat/ERProjectilePoolSubsystem.h"
#include "Campaign/Progression/ERRunSubsystem.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"

namespace
{
EWeaponAudioProfile ResolveWeaponAudioProfile(const FERWeaponRow& Row, float& OutVolume, float& OutBasePitch)
{
	if (Row.ProjectileStyle == EERProjectileStyle::Crescent)
	{
		OutVolume = 0.80f;
		OutBasePitch = 1.0f;
		return EWeaponAudioProfile::CrescentPlasma;
	}
	if (Row.PelletCount >= 5)
	{
		OutVolume = Row.PelletCount >= 7 ? 0.94f : 0.86f;
		OutBasePitch = Row.Kind == EERWeaponKind::Pistol ? 1.06f : 0.93f;
		return EWeaponAudioProfile::ScatterCannon;
	}
	if (Row.PelletCount >= 2)
	{
		OutVolume = 0.84f;
		OutBasePitch = Row.PelletCount >= 3 ? 0.97f : 1.02f;
		return EWeaponAudioProfile::BurstCarbine;
	}
	if (Row.Kind == EERWeaponKind::LongGun)
	{
		const bool bHeavyRail = Row.ProjectileSpeed >= 10000.f || Row.Damage >= 70.f;
		OutVolume = bHeavyRail ? 0.96f : 0.88f;
		OutBasePitch = bHeavyRail ? 0.88f : 1.02f;
		return EWeaponAudioProfile::RailPrecision;
	}
	if (Row.Kind == EERWeaponKind::Pistol)
	{
		OutVolume = 0.84f;
		OutBasePitch = Row.Damage >= 40.f ? 0.95f : 1.03f;
		return EWeaponAudioProfile::HeavyPistol;
	}
	OutVolume = 0.84f;
	OutBasePitch = 1.0f;
	return EWeaponAudioProfile::AutoRifle;
}

float ResolveWeaponReloadPitch(const FERWeaponRow& Row)
{
	if (Row.Kind == EERWeaponKind::Pistol) return 1.07f;
	if (Row.Kind == EERWeaponKind::LongGun) return (Row.PelletCount >= 5 || Row.Damage >= 70.f) ? 0.86f : 0.93f;
	return 1.0f;
}

FVector ApplyWeaponSpread(const FVector& Dir, float SpreadDeg)
{
	if (SpreadDeg <= 0.01f)
	{
		return Dir;
	}
	FVector Right = FVector::CrossProduct(Dir, FVector::UpVector);
	if (!Right.Normalize())
	{
		Right = FVector::CrossProduct(Dir, FVector::ForwardVector).GetSafeNormal();
	}
	const FVector Up = FVector::CrossProduct(Right, Dir).GetSafeNormal();
	const float Polar = FMath::DegreesToRadians(SpreadDeg) * FMath::Sqrt(FMath::FRand());
	const float Azimuth = FMath::FRandRange(-PI, PI);
	const FVector Tilt = Right * FMath::Cos(Azimuth) + Up * FMath::Sin(Azimuth);
	return (Dir * FMath::Cos(Polar) + Tilt * FMath::Sin(Polar)).GetSafeNormal();
}
}

ASanctumProjectileWeapon::ASanctumProjectileWeapon()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	MuzzlePoint = CreateDefaultSubobject<USceneComponent>(TEXT("MuzzlePoint"));
}

void ASanctumProjectileWeapon::InitWeapon(ASanctumCharacter* InOwner)
{
	if (!InOwner) return;
	OwnerCharacter = InOwner;
	SetOwner(InOwner);
	SetInstigator(InOwner);
	// Parallel evaluation of the camera-mounted arms can finish in PostPhysics too.
	if (USkeletalMeshComponent* Arms = InOwner->GetFirstPersonMesh())
	{
		AddTickPrerequisiteComponent(Arms);
	}
	AttachWeapon(InOwner);
}

void ASanctumProjectileWeapon::ApplyWeaponDefinition(FName WeaponId, const FERWeaponRow& Row)
{
	CurrentWeaponId = WeaponId;
	CurrentWeaponRow = Row;
	CurrentWeaponRow.MagazineSize = FMath::Max(1, Row.MagazineSize);
	CurrentWeaponRow.PelletCount = FMath::Max(1, Row.PelletCount);
	CurrentWeaponRow.ProjectileSpeed = FMath::Max(1.f, Row.ProjectileSpeed);
	CurrentWeaponRow.RefireRate = FMath::Max(.02f, Row.RefireRate);
	CurrentWeaponRow.ReloadDuration = FMath::Max(.1f, Row.ReloadDuration);
	CurrentWeaponRow.Damage = FMath::Max(0.f, Row.Damage);
	CurrentWeaponRow.SpreadDeg = FMath::Max(0.f, Row.SpreadDeg);

	bPendingShot = bIsFiring = bReloading = false;
	FireCooldown = ReloadElapsed = 0.f;
	MagazineBonus = 0;
	CurrentBullets = GetMagazineSize();
	MuzzlePoint->SetRelativeLocation(Row.GetMuzzleLocal());
	ApplyWeaponVisuals(WeaponId, CurrentWeaponRow);
}

void ASanctumProjectileWeapon::ApplyComputedStats(const FERComputedStats& Stats)
{
	const int32 PrevMax = GetMagazineSize();
	MagazineBonus = FMath::Max(0, Stats.MagazineBonus);
	const int32 NewMax = GetMagazineSize();
	if (NewMax > PrevMax)
	{
		CurrentBullets += (NewMax - PrevMax);
	}
	CurrentBullets = FMath::Clamp(CurrentBullets, 0, NewMax);
}

float ASanctumProjectileWeapon::GetReloadProgress() const
{
	if (!bReloading || EffectiveReloadDuration <= 0.f)
	{
		return 0.f;
	}
	return FMath::Clamp(ReloadElapsed / EffectiveReloadDuration, 0.f, 1.f);
}

void ASanctumProjectileWeapon::StartFiring()
{
	bIsFiring = true;
	// Preserve a short tap, even if released before this frame's post-physics tick.
	if (!bReloading && FireCooldown <= 0.f)
	{
		bPendingShot = true;
	}
}

void ASanctumProjectileWeapon::StopFiring()
{
	bIsFiring = false;
}

void ASanctumProjectileWeapon::StartReload()
{
	if (bReloading || CurrentBullets >= GetMagazineSize())
	{
		return;
	}
	bReloading = true;
	bPendingShot = false;
	ReloadElapsed = 0.f;
	float ReloadMult = 1.f;
	if (const UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		ReloadMult = RunSub->GetStats().ReloadSpeedMult;
	}
	EffectiveReloadDuration = FMath::Max(0.45f, CurrentWeaponRow.ReloadDuration / FMath::Max(0.25f, ReloadMult));

	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::RifleReloadStart, 0.82f, ResolveWeaponReloadPitch(CurrentWeaponRow));
	}

	PlayReload(EffectiveReloadDuration);
}

void ASanctumProjectileWeapon::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	FireCooldown = FMath::Max(0.f, FireCooldown - DeltaSeconds);

	if (bReloading)
	{
		ReloadElapsed += DeltaSeconds;

		if (ReloadElapsed >= EffectiveReloadDuration)
		{
			bReloading = false;
			ReloadElapsed = 0.f;
			CurrentBullets = GetMagazineSize();
			if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
			{
				Audio->PlaySFX2D(ESanctumSFX::RifleReloadDone, 0.86f, ResolveWeaponReloadPitch(CurrentWeaponRow));
			}
		}
	}
	// Resolve the previous kick before sampling the muzzle. New recoil starts next frame.
	UpdateWeaponPose(DeltaSeconds);
	const bool bFire = bPendingShot || (bIsFiring && IsFullAuto());
	bPendingShot = false;
	if (bFire && !bReloading && FireCooldown <= 0.f)
	{
		FireShot();
	}
	TickWeaponEffects(DeltaSeconds);
}

void ASanctumProjectileWeapon::FireShot()
{
	ASanctumCharacter* Hero = OwnerCharacter.Get();
	if (!Hero || !Hero->CanFireWeapon() || CurrentWeaponId.IsNone()) return;
	if (CurrentBullets <= 0)
	{
		StartReload();
		return;
	}

	float FireRateMult = 1.f;
	float PerPelletDamage = CurrentWeaponRow.Damage;
	if (const UERRunSubsystem* RunSub = UERRunSubsystem::Get(this))
	{
		const FERComputedStats& Stats = RunSub->GetStats();
		FireRateMult = Stats.FireRateMult;
		// A relic's flat damage bonus applies once to the whole shot.
		PerPelletDamage += (Stats.WeaponDamage - FERComputedStats::BaseWeaponDamage) / float(GetPelletCount());
	}
	if (!LaunchPellets(*Hero, FMath::Max(0.f, PerPelletDamage))) return;

	FireCooldown = FMath::Max(0.055f, CurrentWeaponRow.RefireRate / FMath::Max(0.25f, FireRateMult));
	--CurrentBullets;
	PlayShot(Hero);
	Hero->AddWeaponRecoil(CurrentWeaponRow.ViewKickPitch);
	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		float ShotVol = 0.84f;
		float BasePitch = 1.0f;
		const EWeaponAudioProfile Profile = ResolveWeaponAudioProfile(CurrentWeaponRow, ShotVol, BasePitch);
		Audio->PlayWeaponFire(Profile, ShotVol, BasePitch * FMath::FRandRange(0.96f, 1.04f));
	}

	if (CurrentBullets <= 0)
	{
		StartReload();
	}
}

bool ASanctumProjectileWeapon::LaunchPellets(ASanctumCharacter& Hero, float PerPelletDamage)
{
	UWorld* World = GetWorld();
	UCameraComponent* Camera = Hero.GetFirstPersonCameraComponent();
	if (!World || !Camera) return false;

	// One view, origin and pre-recoil velocity for the whole burst of pellets.
	FMinimalViewInfo View;
	Camera->GetCameraView(0.f, View);
	const FVector Muzzle = View.TransformWorldToFirstPerson(MuzzlePoint->GetComponentLocation(), true);
	const FVector ToTarget = Hero.GetWeaponTargetLocation() - Muzzle;
	const FVector Aim = ToTarget.SizeSquared() < FMath::Square(120.) ? Camera->GetForwardVector() : ToTarget.GetSafeNormal();
	const FVector Up = Camera->GetUpVector();
	const auto* GM = World->GetAuthGameMode<AERLayerGameModeBase>();
	AActor* CombatFrame = GM ? GM->GetCombatFrame() : nullptr;
	const FVector RelativeVelocity = Hero.GetVelocity();
	FVector InheritedVelocity = RelativeVelocity;
	// The combat frame carries attached shots. Free shots need the body's velocity explicitly.
	if (!CombatFrame)
	{
		InheritedVelocity += Hero.GetProjectileInertialVelocity();
	}

	const bool bCrescent = CurrentWeaponRow.ProjectileStyle == EERProjectileStyle::Crescent;
	const FLinearColor Color = bCrescent ? FLinearColor(.45f, .04f, 1.f) : FLinearColor(1.f, .88f, .54f);
	auto* Pool = UERProjectilePoolSubsystem::Get(World);
	bool bLaunched = false;
	for (int32 Pellet = 0; Pellet < GetPelletCount(); ++Pellet)
	{
		const FVector Dir = ApplyWeaponSpread(Aim, CurrentWeaponRow.SpreadDeg);
		const FRotator Rotation = FRotationMatrix::MakeFromXZ(Dir, Up).Rotator();
		ASanctumProjectile* Bolt = Pool ? Pool->AcquireProjectile(Muzzle, Rotation, &Hero) : nullptr;
		if (!Bolt)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Params.Owner = &Hero;
			Params.Instigator = &Hero;
			Bolt = World->SpawnActor<ASanctumProjectile>(Muzzle, Rotation, Params);
		}
		if (!Bolt) continue;

		Bolt->InitProjectile(&Hero, true, Dir * CurrentWeaponRow.ProjectileSpeed + InheritedVelocity,
			PerPelletDamage, 10.f, Color, 7.f, FVector(.48, .08, .08), 3.5f,
			bCrescent ? ESanctumRound::Crescent : ESanctumRound::Standard, EProjectileLaunch::PostPhysicsMuzzle);
		bLaunched = true;
	}
	if (bLaunched)
	{
		if (auto* VFX = World->GetSubsystem<UERCombatVFX>())
		{
			const float Scale = GetPelletCount() > 1 ? .86f : (bCrescent ? .68f : .56f);
			// Surface particles follow the exact orbit and spin. Ballistics stay inertial.
			AActor* VFXFrame = CombatFrame ? CombatFrame : Hero.GetMuzzleVFXFrame();
			VFX->Muzzle(*MuzzlePoint, Muzzle, Aim, Scale, VFXFrame ? RelativeVelocity : InheritedVelocity, VFXFrame);
		}
	}
	return bLaunched;
}
