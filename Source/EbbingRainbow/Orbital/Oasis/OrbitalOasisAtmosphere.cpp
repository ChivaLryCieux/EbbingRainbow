#include "Orbital/Oasis/OrbitalOasisAtmosphere.h"
#include "Components/BoxComponent.h"
#include "Components/PostProcessComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

AOrbitalOasisAtmosphere::AOrbitalOasisAtmosphere()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	auto* Bounds = CreateDefaultSubobject<UBoxComponent>(TEXT("HabitatBounds"));
	Bounds->SetMobility(EComponentMobility::Movable);
	Bounds->InitBoxExtent(FVector(88000., 45000., 45000.));
	Bounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Bounds->SetGenerateOverlapEvents(false);
	Bounds->SetCanEverAffectNavigation(false);
	Bounds->SetVisibility(false);
	RootComponent = Bounds;
}

void AOrbitalOasisAtmosphere::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	if (IsTemplate()) return;
	if (!Mist)
	{
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Game/Orbital/Oasis/M_OasisAerialPerspective.M_OasisAerialPerspective"));
		if (!Base) return;
		Mist = UMaterialInstanceDynamic::Create(Base, this);
	}
	// Keep the dynamic material and blendable out of the serialized map.
	if (!Volume)
	{
		Volume = NewObject<UPostProcessComponent>(this, NAME_None, RF_Transient | RF_DuplicateTransient);
		Volume->SetupAttachment(RootComponent);
		Volume->bUnbound = false;
		Volume->BlendRadius = 0.f;
		Volume->Priority = 5.f;
		Volume->Settings.AddBlendable(Mist.Get(), 1.f);
		Volume->RegisterComponent();
	}
	UpdateMist();
}

void AOrbitalOasisAtmosphere::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdateMist();
}

void AOrbitalOasisAtmosphere::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// 仅当玩家在生态筒周边（< 2.5 km）时更新局部空气透视 MID，避免在其它星球时每帧脏写材质参数。
	if (const UWorld* World = GetWorld(); World && World->IsGameWorld())
	{
		const APlayerController* PC = World->GetFirstPlayerController();
		const APawn* Viewer = PC ? PC->GetPawn() : nullptr;
		if (Viewer && FVector::DistSquared(Viewer->GetActorLocation(), GetActorLocation()) > FMath::Square(250000.0))
		{
			if (Volume && Volume->bEnabled)
			{
				Volume->bEnabled = false;
			}
			return;
		}
	}
	UpdateMist();
}

bool AOrbitalOasisAtmosphere::HasLocalEffect() const
{
	return Volume && Volume->IsRegistered() && !Volume->bUnbound && Volume->GetAttachParent() == RootComponent && Mist;
}

void AOrbitalOasisAtmosphere::UpdateMist()
{
	if (!Volume || !Mist) return;
	Volume->bEnabled = bEnabled && Density > 0.f && MaxOpacity > 0.f;
	if (!Volume->bEnabled) return;
	const FTransform& Frame = GetActorTransform();
	auto Upload = [this](FName Name, FVector V)
	{
		Mist->SetVectorParameterValue(Name, FLinearColor(V.X, V.Y, V.Z));
	};
	Upload(TEXT("Centre"), Frame.GetLocation());
	Upload(TEXT("Axis"), Frame.GetUnitAxis(EAxis::X));
	Upload(TEXT("Haze"), FVector(Density, StartDistanceMeters, MaxOpacity));
	Mist->SetVectorParameterValue(TEXT("MistColor"), MistColor);
}
