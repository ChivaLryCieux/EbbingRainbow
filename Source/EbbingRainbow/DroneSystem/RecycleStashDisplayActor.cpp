// Copyright Epic Games, Inc. All Rights Reserved.

#include "DroneSystem/RecycleStashDisplayActor.h"

#include "Core/ERAssetCatalog.h"
#include "DroneSystem/RecycleStashSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

ARecycleStashDisplayActor::ARecycleStashDisplayActor()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
}

void ARecycleStashDisplayActor::BeginPlay()
{
	Super::BeginPlay();
	Rebuild();
}

void ARecycleStashDisplayActor::Rebuild()
{
	for (UStaticMeshComponent* Comp : VisualComponents)
	{
		if (Comp) { Comp->DestroyComponent(); }
	}
	VisualComponents.Reset();

	URecycleStashSubsystem* Stash = URecycleStashSubsystem::Get(this);
	if (!Stash) { return; }

	int32 VisualIndex = 0;
	FRandomStream Rng(90210);
	for (const FRecycleJunkStock& Stock : Stash->GetStocks())
	{
		const FRecycleJunkTypeInfo& Info = ERecycleJunkCatalog::GetInfo(Stock.Type);
		UStaticMesh* Mesh = UERAssetCatalog::Get(this) ? UERAssetCatalog::Get(this)->LoadAsset<UStaticMesh>(*Info.MeshPath) : nullptr;
		if (!Mesh) { continue; }

		const int32 Copies = FMath::Min(Stock.Count, FMath::Max(1, MaxVisualItems / 5));
		for (int32 i = 0; i < Copies && VisualIndex < MaxVisualItems; ++i, ++VisualIndex)
		{
			UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
			if (!Comp) { continue; }
			Comp->SetStaticMesh(Mesh);
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Comp->AttachToComponent(Root, FAttachmentTransformRules::KeepRelativeTransform);
			Comp->RegisterComponent();

			// 黄金角散射成低矮小堆; 每 18 件抬一层, 防止大库存全挤在地面上。
			const int32 Layer = VisualIndex / 18;
			const int32 InLayer = VisualIndex % 18;
			const float Angle = InLayer * 2.39996f + Layer * 0.71f;
			const float Radius = 24.0f + 23.0f * FMath::Sqrt((float)InLayer) + Rng.FRandRange(-8.0f, 8.0f);
			const FVector Local(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 12.0f + Layer * 34.0f);
			Comp->SetRelativeLocation(Local);
			Comp->SetRelativeRotation(FRotator(Rng.FRandRange(-8.0f, 8.0f), Rng.FRandRange(0.0f, 360.0f), Rng.FRandRange(-8.0f, 8.0f)));
			Comp->SetRelativeScale3D(FVector(Info.MeshScale));
			VisualComponents.Add(Comp);
		}
	}
}
