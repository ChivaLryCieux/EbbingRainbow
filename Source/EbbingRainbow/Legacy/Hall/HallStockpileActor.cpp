// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/Hall/HallStockpileActor.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERLog.h"
#include "Legacy/DroneSystem/RecycleStashSubsystem.h"
#include "Engine/World.h"
#include "Legacy/Hall/HallPhysicsPickup.h"

AHallStockpileActor::AHallStockpileActor()
	: RandomStream(20261201)
{
	PrimaryActorTick.bCanEverTick = false;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);

	SpawnVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("SpawnVolume"));
	SpawnVolume->SetupAttachment(RootScene);
	SpawnVolume->SetBoxExtent(FVector(80.0f, 80.0f, 40.0f));
	SpawnVolume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SpawnVolume->SetHiddenInGame(true);

	ContainerMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ContainerMesh"));
	ContainerMesh->SetupAttachment(RootScene);
	ContainerMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	ContainerMesh->SetCollisionProfileName(TEXT("BlockAll"));
}

void AHallStockpileActor::BeginPlay()
{
	Super::BeginPlay();
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld()) { return; }

	PendingItems.Reset();
	if (URecycleStashSubsystem* Stash = URecycleStashSubsystem::Get(this))
	{
		for (const FRecycleJunkStock& Stock : Stash->GetStocks())
		{
			for (int32 Index = 0; Index < Stock.Count; ++Index)
			{
				PendingItems.Add({ Stock.Type, true });
			}
		}
	}

	if (PendingItems.Num() == 0 && DemoItemCount > 0)
	{
		const TArray<ERecycleJunkType> Types = ERecycleJunkCatalog::GetAllTypes();
		for (int32 Index = 0; Index < DemoItemCount && Types.Num() > 0; ++Index)
		{
			PendingItems.Add({ Types[RandomStream.RandHelper(Types.Num())], false });
		}
	}

	for (int32 Index = PendingItems.Num() - 1; Index > 0; --Index)
	{
		PendingItems.Swap(Index, RandomStream.RandHelper(Index + 1));
	}
	if (PendingItems.Num() > MaxSpawnedItems)
	{
		PendingItems.SetNum(MaxSpawnedItems);
	}

	UE_LOG(LogERHall, Log, TEXT("[HallStockpile] spawning %d"), PendingItems.Num());
	if (PendingItems.Num() == 0)
	{
		bSpawnComplete = true;
		UE_LOG(LogERHall, Log, TEXT("[HallStockpile] spawned %d"), SpawnedCount);
		return;
	}
	World->GetTimerManager().SetTimer(SpawnTimer, this, &AHallStockpileActor::SpawnNextItem, SpawnInterval, true, 0.0f);
}

void AHallStockpileActor::SpawnNextItem()
{
	UWorld* World = GetWorld();
	if (!World || PendingItems.Num() == 0)
	{
		if (World) { World->GetTimerManager().ClearTimer(SpawnTimer); }
		bSpawnComplete = true;
		UE_LOG(LogERHall, Log, TEXT("[HallStockpile] spawned %d"), SpawnedCount);
		return;
	}

	const FPendingSpawn Pending = PendingItems.Last();
	const FVector Extent = SpawnVolume->GetScaledBoxExtent();
	const FCollisionShape OverlapShape = FCollisionShape::MakeBox(FVector(30.0f));
	FCollisionQueryParams OverlapParams(SCENE_QUERY_STAT(HallStockpileSpawn), false);
	FVector SpawnLocation = FVector::ZeroVector;
	FRotator SpawnRotation = FRotator::ZeroRotator;
	bool bFoundClearPoint = false;

	for (int32 Attempt = 0; Attempt < 6; ++Attempt)
	{
		const FVector LocalPoint(
			RandomStream.FRandRange(-Extent.X, Extent.X),
			RandomStream.FRandRange(-Extent.Y, Extent.Y),
			RandomStream.FRandRange(-Extent.Z, Extent.Z));
		SpawnLocation = SpawnVolume->GetComponentTransform().TransformPosition(LocalPoint);
		SpawnRotation = FRotator(RandomStream.FRandRange(-25.0f, 25.0f), RandomStream.FRandRange(0.0f, 360.0f), RandomStream.FRandRange(-25.0f, 25.0f));
		if (!World->OverlapAnyTestByChannel(SpawnLocation, SpawnRotation.Quaternion(), ECC_PhysicsBody, OverlapShape, OverlapParams))
		{
			bFoundClearPoint = true;
			break;
		}
	}

	if (!bFoundClearPoint)
	{
		++SpawnRetryCount;
		if (SpawnRetryCount < 10)
		{
			return;
		}
		SpawnRetryCount = 0;
	}

	PendingItems.Pop();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AHallPhysicsPickup* Pickup = World->SpawnActor<AHallPhysicsPickup>(SpawnLocation, SpawnRotation, Params);
	if (Pickup)
	{
		Pickup->InitializeFromType(Pending.Type, Pending.bFromStash);
		FVector Velocity = RandomStream.GetUnitVector();
		Velocity *= RandomStream.FRandRange(0.0f, SpawnJitterSpeed);
		Pickup->GetPhysicsBox()->SetPhysicsLinearVelocity(Velocity);
		++SpawnedCount;
	}

	if (PendingItems.Num() == 0)
	{
		World->GetTimerManager().ClearTimer(SpawnTimer);
		bSpawnComplete = true;
		UE_LOG(LogERHall, Log, TEXT("[HallStockpile] spawned %d"), SpawnedCount);
	}
}
