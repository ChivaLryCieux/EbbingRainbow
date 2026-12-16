#pragma once

#include "CoreMinimal.h"
#include "Containers/StaticArray.h"

namespace ER::Sanctum
{
	constexpr int32 Pitch = 9200;
	constexpr int32 DoorHalf = 320;
	constexpr int32 DoorHeight = 440;
	enum class EHall : uint8 { Arrival, Hollow, Abbey, Towers, Crypt, Garden, Gate, Reservoir, Archive, Theatre, Count };
	enum class ERole : uint8 { Start, Fork, Trial, Seal, Merge, Rest, Exit };
	enum class EBay : uint8 { Open=1, Pier=2, Screen=4, Arch=8 };
	constexpr int32 BayCount=14;
	using FAisle = TStaticArray<EBay,BayCount>;
	FAisle CollapseAisle(int32 RoomSeed,uint32 Reserved=0);
	bool CheckAisle(const FAisle& Bays);
	FVector AisleBay(int32 Index);

	struct FInterior
	{
		int32 LowerAxis = 0, UpperAxis = 1;
		int32 LowerLane = 0, UpperLane = 0;
		int32 GallerySide = 0;
		int32 StairTurn = 0, StairHand = 1, StairSteps = 60;
		bool bTwinBridges = false, bCrossGallery = false;
		bool operator==(const FInterior&) const = default;
	};

	FInterior PlanInterior(int32 DetailSeed);
	FVector StairPoint(const FInterior& Plan,int32 Step);

	struct FRoom
	{
		FIntPoint Cell;
		EHall Hall;
		ERole Role;
		int32 Half;
		int32 Height;
		int32 Doors = 0;
		int32 DetailSeed;
		FVector Center() const { return FVector(Cell.X*Pitch,Cell.Y*Pitch,0); }
		bool Open(int32 D) const { return (Doors & (1<<D)) != 0; }
		bool Encounter() const { return Role == ERole::Seal || Role == ERole::Trial || Role == ERole::Exit; }
		bool HasAisle() const;
		int32 FocalWall() const;
		FVector InteriorPoint(FVector Local, int32 QuarterTurn = 0) const;
		const TCHAR* Name() const;
		bool operator==(const FRoom&) const = default;
	};

	enum class EUpperGallery : uint8 { ReturnStair, Reliquary, DoubleRoute };

	struct FTowerGallery
	{
		EUpperGallery Layout;
		int32 Relic;
		double Height, Hand, Yaw;
		bool HasStair() const { return Layout != EUpperGallery::Reliquary; }
		bool HasReliquary() const { return Layout != EUpperGallery::ReturnStair; }
		bool HasBend() const { return Layout == EUpperGallery::DoubleRoute; }
		double ChamberEntry() const { return HasBend() ? -860. : -385.; }
		FVector RelicPoint() const { return {2500,ChamberEntry()-595,Height+120}; }
		FVector Point(const FRoom& Room,FVector Local) const;
	};

	FTowerGallery PlanTowerGallery(const FRoom& Room);
	uint32 ReserveAisle(const FRoom& Room);

	struct FRoomAssembly
	{
		int32 Turn, Side, StoreySteps;
		bool bSecondCrossing;
	};

	FRoomAssembly PlanAssembly(const FRoom& Room);
	FVector SideChapel(const FRoom& Room,int32 Side);
	FVector TrialKeyAnchor(const FRoom& Room);

	struct FFloor
	{
		int32 Seed = 0;
		TArray<FRoom> Rooms;
		TArray<FIntPoint> Links;
		int32 Exit = INDEX_NONE;
		int32 Locate(const FVector& P) const;
		bool Check() const;
		bool operator==(const FFloor&) const = default;
	};

	FFloor Generate(int32 Seed);

	struct FRun
	{
		uint32 Visited = 0, Cleared = 0;
		uint32 Recovered = 0;
		int32 Seals = 0, Pressure = 0, Vigor = 100, Capacity = 100;
		int32 Power = 0, Haste = 0, Vitality = 0;
		bool bReward = false, bWon = false;
		bool Done(int32 I) const { return (Cleared & (1u<<I)) != 0; }
		bool Finish(const FFloor& Floor, int32 I);
		bool Choose(int32 Option);
		bool Recover(int32 RoomIndex,int32 Option);
		// Travel carries the build and health only. Encounter state belongs to the old map.
		FString TravelOptions(int32 Seed) const;
		static FRun FromTravel(const FString& Options);
	private:
		void ApplyRelic(int32 Option);
	};
}
