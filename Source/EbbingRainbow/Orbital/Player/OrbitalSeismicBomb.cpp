#include "Orbital/Player/OrbitalSeismicBomb.h"
#include "Orbital/Mode/OrbitalAudio.h"
#include "Orbital/Caldera/OrbitalCalderaFracture.h"
#include "Orbital/Framework/OrbitalGravitySubsystem.h"
#include "Orbital/World/OrbitalSceneBuilder.h"
#include "Core/ERAssetCatalog.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

AOrbitalSeismicBomb::AOrbitalSeismicBomb()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
	BodyMesh->SetupAttachment(Root);
	BodyMesh->SetMobility(EComponentMobility::Movable);
	BodyMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	BodyMesh->SetCanEverAffectNavigation(false);
	BodyMesh->SetGenerateOverlapEvents(false);
	BodyMesh->SetCastShadow(false);

	BandMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BandMesh"));
	BandMesh->SetupAttachment(Root);
	BandMesh->SetMobility(EComponentMobility::Movable);
	BandMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	BandMesh->SetCanEverAffectNavigation(false);
	BandMesh->SetGenerateOverlapEvents(false);
	BandMesh->SetCastShadow(false);
}

void AOrbitalSeismicBomb::Launch(AOrbitalStageActor* InStage, AActor* InInstigator, int32 InRefBodyIndex,
	const FVector& WorldLoc, const FVector& RelVelWorld)
{
	StageActor = InStage;
	ThrowerActor = InInstigator;

	if (UStaticMesh* Tetra = UERAssetCatalog::Load<UStaticMesh>(this, TEXT("/Game/Sanctum/Art/SM_SanctumTetra/StaticMeshes/SM_SanctumTetra.SM_SanctumTetra")))
	{
		BodyMesh->SetStaticMesh(Tetra);
		const FBox Bounds = Tetra->GetBoundingBox();
		const double MaxDim = FMath::Max(1.0, Bounds.GetSize().GetMax());
		BodyMesh->SetRelativeScale3D(FVector(36.0 / MaxDim));
	}
	else if (UStaticMesh* Cube = UERAssetCatalog::Load<UStaticMesh>(this, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		BodyMesh->SetStaticMesh(Cube);
		BodyMesh->SetRelativeScale3D(FVector(0.28f));
	}

	if (UMaterialInterface* Stone = UERAssetCatalog::Load<UMaterialInterface>(this, TEXT("/Game/Orbital/Materials/M_OrbitalAshlar.M_OrbitalAshlar")))
	{
		if (auto* StoneMID = UMaterialInstanceDynamic::Create(Stone, this))
		{
			StoneMID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.06f, 0.055f, 0.06f));
			BodyMesh->SetMaterial(0, StoneMID);
			if (BodyMesh->GetNumMaterials() > 1)
			{
				BodyMesh->SetMaterial(1, StoneMID);
			}
		}
	}

	if (UStaticMesh* Cube = UERAssetCatalog::Load<UStaticMesh>(this, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		BandMesh->SetStaticMesh(Cube);
		BandMesh->SetRelativeScale3D(FVector(0.32f, 0.32f, 0.065f));
	}
	if (UMaterialInterface* Glow = UERAssetCatalog::Load<UMaterialInterface>(this, TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow")))
	{
		GlowMID = UMaterialInstanceDynamic::Create(Glow, this);
		if (GlowMID)
		{
			GlowMID->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(1.0f, 0.48f, 0.08f));
			GlowMID->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(0.9f, 0.16f, 0.02f));
			GlowMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 5.5f);
			GlowMID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.0f);
			BandMesh->SetMaterial(0, GlowMID);
		}
	}

	SetActorLocation(WorldLoc, false, nullptr, ETeleportType::TeleportPhysics);
	if (InStage)
	{
		AddTickPrerequisiteActor(InStage);
		if (AActor* Host = InStage->GetBodyHostActor(InRefBodyIndex))
		{
			HostActor = Host;
			AttachToActor(Host, FAttachmentTransformRules::KeepWorldTransform);
			LocalVelocity = Host->GetActorTransform().InverseTransformVectorNoScale(RelVelWorld);
		}
		else
		{
			LocalVelocity = RelVelWorld;
		}
	}
	else
	{
		LocalVelocity = RelVelWorld;
	}

	bLaunched = true;
	Age = 0.0f;
	LatchTime = 0.0f;
	LocalExplodeTime = 0.0f;
	bLatchedInVent = false;
	bLocalExploding = false;

	if (UOrbitalAudioSubsystem* Audio = UOrbitalAudioSubsystem::Get(this))
	{
		Audio->PlayBombThrow();
	}
}

void AOrbitalSeismicBomb::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bLaunched || DeltaSeconds <= 1e-6f) return;

	if (bLatchedInVent)
	{
		LatchTime += DeltaSeconds;
		const FVector CurLocal = GetRootComponent()->GetRelativeLocation();
		SetActorRelativeLocation(FMath::VInterpTo(CurLocal, PocketLocalPos, DeltaSeconds, 8.0f), false, nullptr, ETeleportType::None);
		AddActorLocalRotation(FRotator(0.0f, 220.0f * DeltaSeconds, 90.0f * DeltaSeconds));
		if (GlowMID)
		{
			const float Freq = FMath::Lerp(4.0f, 18.0f, FMath::Clamp(LatchTime / UOrbitalCalderaFractureComponent::DetonatingDuration, 0.0f, 1.0f));
			const float Blink = 0.5f + 0.5f * FMath::Sin(LatchTime * UE_TWO_PI * Freq);
			GlowMID->SetScalarParameterValue(TEXT("EmissiveStrength"), FMath::Lerp(4.0f, 18.0f, Blink));
		}
		return;
	}

	if (bLocalExploding)
	{
		LocalExplodeTime += DeltaSeconds;
		const float T = FMath::Clamp(LocalExplodeTime / 0.32f, 0.0f, 1.0f);
		SetActorScale3D(FVector(FMath::Lerp(1.0f, 12.0f, T)));
		if (GlowMID) GlowMID->SetScalarParameterValue(TEXT("EmissiveStrength"), FMath::Lerp(16.0f, 0.0f, T));
		if (LocalExplodeTime >= 0.32f)
		{
			Destroy();
		}
		return;
	}

	Age += DeltaSeconds;
	if (Age >= 4.5f)
	{
		bLocalExploding = true;
		if (UOrbitalAudioSubsystem* Audio = UOrbitalAudioSubsystem::Get(this))
		{
			Audio->PlayHullImpact(0.85f);
		}
		return;
	}

	if (GlowMID)
	{
		const float Freq = FMath::Lerp(2.0f, 9.0f, Age / 4.5f);
		const float Blink = 0.5f + 0.5f * FMath::Sin(Age * UE_TWO_PI * Freq);
		GlowMID->SetScalarParameterValue(TEXT("EmissiveStrength"), FMath::Lerp(3.0f, 8.5f, Blink));
	}

	UWorld* World = GetWorld();
	if (!World) return;

	const AActor* Host = HostActor.Get();
	const FTransform HostT = Host ? Host->GetActorTransform() : FTransform::Identity;
	const FVector OldWorld = GetActorLocation();

	// Apply local gravitational acceleration from the active orbital gravity subsystem.
	if (const UOrbitalGravitySubsystem* Grav = UOrbitalGravitySubsystem::Get(this))
	{
		FOrbitalGravitySample Sample;
		if (Grav->SampleGravity(OldWorld, Sample))
		{
			const FVector WorldAccel = Sample.GravityDir * (Sample.GravityScale * 980.0f);
			LocalVelocity += HostT.InverseTransformVectorNoScale(WorldAccel) * DeltaSeconds;
		}
	}

	const FVector DeltaWorld = HostT.TransformVectorNoScale(LocalVelocity * DeltaSeconds);
	const FVector TargetWorld = OldWorld + DeltaWorld;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(SeismicBombSweep), false, this);
	if (const AActor* Thrower = ThrowerActor.Get())
	{
		Params.AddIgnoredActor(Thrower);
	}
	FHitResult Hit;
	constexpr float BombRadiusCm = 18.0f;
	const bool bHit = World->SweepSingleByChannel(
		Hit, OldWorld, TargetWorld, FQuat::Identity, ECC_Pawn,
		FCollisionShape::MakeSphere(BombRadiusCm), Params);

	if (bHit)
	{
		const FVector PushNormal = Hit.bStartPenetrating ? Hit.Normal : Hit.ImpactNormal;
		const FVector RestWorld = Hit.bStartPenetrating
			? (OldWorld + PushNormal * (FMath::Max(0.f, Hit.PenetrationDepth) + 1.5f))
			: (Hit.ImpactPoint + PushNormal * 19.5f);
		SetActorLocation(RestWorld, false, nullptr, ETeleportType::None);

		const FVector LocalN = HostT.InverseTransformVectorNoScale(PushNormal).GetSafeNormal();
		const double VDotN = FVector::DotProduct(LocalVelocity, LocalN);
		if (VDotN < 0.0)
		{
			const FVector VNormal = LocalN * VDotN;
			const FVector VTangent = LocalVelocity - VNormal;
			LocalVelocity = VTangent * 0.72 - VNormal * 0.38;
			if (FMath::Abs(VDotN) > 120.0)
			{
				if (UOrbitalAudioSubsystem* Audio = UOrbitalAudioSubsystem::Get(this))
				{
					Audio->PlayHullImpact(0.26f);
				}
			}
		}
	}
	else
	{
		SetActorLocation(TargetWorld, false, nullptr, ETeleportType::None);
		AddActorLocalRotation(FRotator(180.0f * DeltaSeconds, 240.0f * DeltaSeconds, 0.0f));
	}

	// Check if the bomb has entered Caldera's borehole.
	if (AOrbitalStageActor* Stage = StageActor.Get())
	{
		if (UOrbitalCalderaFractureComponent* Fracture = Stage->GetCalderaFracture())
		{
			FVector PocketWorld;
			if (Fracture->TryLatchBomb(GetActorLocation(), PocketWorld))
			{
				bLatchedInVent = true;
				LatchTime = 0.0f;
				const FOrbitalBodyRuntime* Caldera = Stage->FindBodyForActor(Fracture->GetOwner());
				if (!Caldera) Caldera = Stage->GetBody(0);
				if (Caldera && Caldera->Pivot.IsValid())
				{
					HostActor = Caldera->Pivot.Get();
					AttachToActor(Caldera->Pivot.Get(), FAttachmentTransformRules::KeepWorldTransform);
					PocketLocalPos = Caldera->Pivot->GetActorTransform().InverseTransformPosition(PocketWorld);
				}
				else
				{
					PocketLocalPos = PocketWorld;
				}
				LocalVelocity = FVector::ZeroVector;
				Fracture->TriggerDetonation(this);
			}
		}
	}
}
