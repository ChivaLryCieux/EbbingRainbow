#include "Orbital/Framework/OrbitalDetailGrid.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"

namespace OrbitalGrid
{
	constexpr float DefaultLocalLampCandelas = 11.f;
	constexpr double CellSize = 20000.0;
	FIntVector Key(const FVector& P)
	{
		return FIntVector(FMath::FloorToInt(P.X / CellSize), FMath::FloorToInt(P.Y / CellSize),
			FMath::FloorToInt(P.Z / CellSize));
	}

	int32 Distance(const FIntVector& A, const FIntVector& B)
	{
		return FMath::Max3(FMath::Abs(A.X-B.X), FMath::Abs(A.Y-B.Y), FMath::Abs(A.Z-B.Z));
	}
}

AOrbitalLocalLamp::AOrbitalLocalLamp()
{
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	RootComponent = Light;
	Light->SetMobility(EComponentMobility::Movable);
	Light->bUseInverseSquaredFalloff = true;
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(OrbitalGrid::DefaultLocalLampCandelas);
	Light->SetAttenuationRadius(1240.f);
	Light->SetSourceRadius(12.f);
	Light->SetCastShadows(false);
}

bool UOrbitalDetailGrid::RegisterDetail(const FOrbitalDetailPlacement& Placement)
{
	if (bUpdating || !Placement.ActorClass || Placement.ActorClass->HasAnyClassFlags(CLASS_Abstract)
		|| !Placement.LocalTransform.IsValid()) return false;
	const FVector P = Placement.LocalTransform.GetLocation();
	Cells.FindOrAdd(OrbitalGrid::Key(P)).Indices.Add(Records.Add(Placement));
	Coverage += P;
	bDirty = true;
	return true;
}

void UOrbitalDetailGrid::UpdateViewer(const FVector& LocalViewer, int32& RemainingOps)
{
	if (Records.IsEmpty() || bUpdating || !GetOwner() || !GetWorld()) return;
	TGuardValue<bool> Guard(bUpdating, true);
	TRACE_CPUPROFILER_EVENT_SCOPE(Orbital_StreamDetails);
	// Reject distant bodies in double precision before converting anything to cell indices.
	const bool bFar = !Coverage.ExpandBy(3.0 * OrbitalGrid::CellSize).IsInsideOrOn(LocalViewer);
	const FIntVector Center = bFar ? FIntVector::ZeroValue : OrbitalGrid::Key(LocalViewer);
	if (bDirty || Center != LastCenter || bFar != bOutside)
	{
		LastCenter = Center;
		bOutside = bFar;
		bDirty = false;
		Pending.Reset();
		Retiring.Reset();
		for (const FIntVector& Key : Loaded)
		{
			if (bFar || OrbitalGrid::Distance(Key, Center) > 2) Retiring.Add(Key);
		}
		if (!bFar)
		{
			// At most 27 hash probes. A one-cell retention band avoids repeated spawn/despawn at seams.
			for (int32 X = -1; X <= 1; ++X)
			for (int32 Y = -1; Y <= 1; ++Y)
			for (int32 Z = -1; Z <= 1; ++Z)
			{
				const FIntVector Key = Center + FIntVector(X,Y,Z);
				const FCell* Cell = Cells.Find(Key);
				if (Cell && Cell->Residents.Num() < Cell->Indices.Num()) Pending.Add(Key);
			}
			Pending.Sort([Center](const FIntVector& A, const FIntVector& B)
			{
				return FVector(A - Center).SizeSquared() > FVector(B - Center).SizeSquared();
			});
		}
	}

	while (RemainingOps > 0 && !Retiring.IsEmpty())
	{
		const FIntVector Key = Retiring.Last();
		FCell& Cell = Cells.FindChecked(Key);
		const FResidentSlot Slot = Cell.Residents.Pop(EAllowShrinking::No);
		if (AActor* Actor = Slot.Actor.Get())
		{
			Actor->Destroy();
		}
		if (Slot.bCounted)
		{
			ResidentCount = FMath::Max(0, ResidentCount - 1);
		}
		--RemainingOps;
		if (Cell.Residents.IsEmpty())
		{
			Loaded.Remove(Key);
			Retiring.Pop(EAllowShrinking::No);
		}
	}
	while (RemainingOps > 0 && !Pending.IsEmpty())
	{
		const FIntVector Key = Pending.Last();
		FCell& Cell = Cells.FindChecked(Key);
		const FOrbitalDetailPlacement& Record = Records[Cell.Indices[Cell.Residents.Num()]];
		FActorSpawnParameters Params;
		Params.Owner = GetOwner();
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* Actor = GetWorld()->SpawnActor<AActor>(Record.ActorClass,
			Record.LocalTransform * GetOwner()->GetActorTransform(), Params);
		bool bCounted = false;
		if (IsValid(Actor) && Actor->AttachToActor(GetOwner(), FAttachmentTransformRules::KeepWorldTransform))
		{
			if (AOrbitalLocalLamp* Lamp = Cast<AOrbitalLocalLamp>(Actor)) Lamp->Light->SetLightColor(Record.Tint);
			++ResidentCount;
			bCounted = true;
		}
		else
		{
			if (IsValid(Actor)) Actor->Destroy();
			Actor = nullptr;
		}
		Cell.Residents.Add(FResidentSlot{ Actor, bCounted });
		Loaded.Add(Key);
		--RemainingOps;
		if (Cell.Residents.Num() == Cell.Indices.Num()) Pending.Pop(EAllowShrinking::No);
	}
}

void UOrbitalDetailGrid::EndPlay(const EEndPlayReason::Type Reason)
{
	bUpdating = true;
	for (const FIntVector& Key : Loaded)
	{
		for (const FResidentSlot& Slot : Cells.FindChecked(Key).Residents)
		{
			if (AActor* Actor = Slot.Actor.Get()) Actor->Destroy();
		}
	}
	Loaded.Reset();
	Cells.Reset();
	Records.Reset();
	ResidentCount = 0;
	Super::EndPlay(Reason);
}
