// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/Hall/HallResourceMachine.h"

#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Legacy/DroneSystem/RecycleStashSubsystem.h"
#include "Legacy/DroneSystem/RecycleUpgradeSubsystem.h"
#include "Legacy/Hall/HallPhysicsPickup.h"
#include "UObject/ConstructorHelpers.h"

AHallResourceMachine::AHallResourceMachine()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	MachineMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MachineMesh"));
	SetRootComponent(MachineMesh);
	MachineMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	MachineMesh->SetGenerateOverlapEvents(false);

	InteractionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("InteractionSphere"));
	InteractionSphere->SetupAttachment(MachineMesh);
	InteractionSphere->SetSphereRadius(InteractionRadius);
	InteractionSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	InteractionSphere->SetGenerateOverlapEvents(false);
	InteractionSphere->SetHiddenInGame(true);

	MachineLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("MachineLight"));
	MachineLight->SetupAttachment(MachineMesh);
	MachineLight->SetRelativeLocation(FVector(0.0f, 0.0f, 145.0f));
	MachineLight->SetIntensity(BaseLightIntensity);
	MachineLight->SetAttenuationRadius(280.0f);
	MachineLight->SetLightColor(FColor(120, 220, 255));
	MachineLight->SetCastShadows(false);
}

void AHallResourceMachine::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	InteractionSphere->SetSphereRadius(FMath::Max(40.0f, InteractionRadius));
}

void AHallResourceMachine::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (FlashTimeRemaining <= 0.0f)
	{
		MachineLight->SetIntensity(BaseLightIntensity);
		SetActorTickEnabled(false);
		return;
	}

	FlashTimeRemaining = FMath::Max(0.0f, FlashTimeRemaining - DeltaSeconds);
	const float Alpha = FlashTimeRemaining / 0.4f;
	MachineLight->SetIntensity(BaseLightIntensity * (1.0f + 4.0f * Alpha));
}

bool AHallResourceMachine::IsInteractionCandidate(const FVector& ViewLocation, const FVector& ViewForward, float& OutDistanceSq) const
{
	const FVector Center = GetActorLocation();
	OutDistanceSq = FVector::DistSquared(ViewLocation, Center);
	const float Radius = FMath::Max(40.0f, InteractionRadius);
	if (OutDistanceSq > FMath::Square(Radius))
	{
		return false;
	}
	if (OutDistanceSq <= FMath::Square(FMath::Max(0.0f, CloseRangeOverride)))
	{
		return true;
	}

	FVector ToMachine2D = Center - ViewLocation;
	ToMachine2D.Z = 0.0f;
	FVector View2D = ViewForward;
	View2D.Z = 0.0f;
	if (!ToMachine2D.Normalize() || !View2D.Normalize())
	{
		return true;
	}
	return FVector::DotProduct(View2D, ToMachine2D) >= MinViewDot;
}

FText AHallResourceMachine::GetInteractionPrompt(const AHallPhysicsPickup* Held) const
{
	const FText ResourceName = ResourceKind == ERecycleResourceKind::Oxygen ? INVTEXT("氧气") : INVTEXT("电量");
	if (!Held)
	{
		FFormatNamedArguments EmptyArgs;
		EmptyArgs.Add(TEXT("MachineName"), MachineName);
		return FText::Format(INVTEXT("{MachineName} · 拿起回收物后按 E 投入"), EmptyArgs);
	}

	const URecycleUpgradeSubsystem* Upgrades = URecycleUpgradeSubsystem::Get(this);
	const float Efficiency = Upgrades ? Upgrades->GetHallMachineEfficiencyMultiplier() : 1.0f;
	const float Days = ERecycleJunkCatalog::GetInfo(Held->GetJunkType()).GetResourceDays(ResourceKind) * Efficiency;
	FFormatNamedArguments Args;
	Args.Add(TEXT("Item"), Held->GetDisplayName());
	Args.Add(TEXT("Days"), FText::FromString(FString::Printf(TEXT("%.1f"), Days)));
	Args.Add(TEXT("Resource"), ResourceName);
	return FText::Format(INVTEXT("E · 投入{Item}，可获得 {Days} 天{Resource}"), Args);
}

float AHallResourceMachine::AcceptItem(AHallPhysicsPickup* Item)
{
	if (!Item || !ERecycleJunkCatalog::IsValidType(Item->GetJunkType())) { return 0.0f; }
	URecycleStashSubsystem* Stash = URecycleStashSubsystem::Get(this);
	if (!Stash) { return 0.0f; }
	if (Item->IsFromStash() && Stash->GetCount(Item->GetJunkType()) <= 0)
	{
		// 可能已被另一台机器消耗：拒绝交易并保留实体，不能销毁后仍发资源。
		return 0.0f;
	}

	const float Days = Stash->InsertItemForResource(Item->GetJunkType(), ResourceKind, Item->IsFromStash());
	Item->Destroy();

	FlashTimeRemaining = 0.4f;
	SetActorTickEnabled(true);
	return Days;
}

AHallOxygenGenerator::AHallOxygenGenerator()
{
	ResourceKind = ERecycleResourceKind::Oxygen;
	MachineName = INVTEXT("制氧仪");
	MachineLight->SetLightColor(FColor(150, 230, 255));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> MeshFinder(
		TEXT("/Game/WFCKit/Meshes/Props/SM_prop_beacon.SM_prop_beacon"));
	if (MeshFinder.Succeeded())
	{
		MachineMesh->SetStaticMesh(MeshFinder.Object);
	}
}

AHallPowerGenerator::AHallPowerGenerator()
{
	ResourceKind = ERecycleResourceKind::Power;
	MachineName = INVTEXT("发电机");
	MachineLight->SetLightColor(FColor(255, 176, 64));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> MeshFinder(
		TEXT("/Game/WFCKit/Meshes/Props/SM_prop_pipes.SM_prop_pipes"));
	if (MeshFinder.Succeeded())
	{
		MachineMesh->SetStaticMesh(MeshFinder.Object);
	}
}
