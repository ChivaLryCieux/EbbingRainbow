#pragma once

#include "CoreMinimal.h"
#include "Containers/ArrayView.h"
#include "Sanctum/Architecture/SanctumBuilder.h"

namespace ER::Sanctum
{
	enum class ERoomFloorMode : uint8
	{
		FlatPerlinLight,
		FlatPerlinDark,
		Custom
	};

	using FRoomStageFn = void(*)(FSanctumBuilder& B, FRoomBuildContext& Ctx);

	/**
	 * 可扩展房型生成器描述：
	 * 新增箱庭房型只需添加对应 EHall 的 FSanctumRoomGenerator 并注册到表内，
	 * 自动继承外壳、侧廊 WFC、边侧壁龛、光井、斜插锥塔、废墟掩体、巨构与海报装饰管线。
	 */
	struct FSanctumRoomGenerator
	{
		EHall Hall = EHall::Arrival;
		ERoomFloorMode FloorMode = ERoomFloorMode::FlatPerlinLight;
		FRoomStageFn BuildFloor = nullptr;
		FRoomStageFn BuildInterior = nullptr;
	};

	struct FPosterWall
	{
		int32 RoomIndex = INDEX_NONE;
		int32 WallDir = 0;
	};

	class FSanctumRoomRegistry
	{
	public:
		static const FSanctumRoomGenerator* FindGenerator(EHall Hall);
		static TArrayView<const FRoomStageFn> GetDecoratorPasses();
		static void BuildRoom(FSanctumBuilder& B, const FFloor& Floor, int32 RoomIndex, int32 PosterWallDir);
	};

	FPosterWall SelectPosterWall(const FFloor& Floor);

	// Host-independent construction. Rooms occupy sections [0,N), followed by
	// one section containing the graph's corridors. No combat or world effects.
	struct FSanctumStructure
	{
		explicit FSanctumStructure(const FFloor& InFloor)
			: Floor(InFloor), Poster(SelectPosterWall(InFloor)) {}

		int32 NumSections() const { return Floor.Rooms.Num() + 1; }
		void BuildSection(FSanctumBuilder& B, int32 Index) const;
		void BuildAll(FSanctumBuilder& B) const;

	private:
		const FFloor& Floor;
		FPosterWall Poster;
	};

	// Core hall generators (SanctumRooms_Core.cpp)
	void BuildHollowFloor(FSanctumBuilder& B, FRoomBuildContext& Ctx);
	void BuildCryptFloor(FSanctumBuilder& B, FRoomBuildContext& Ctx);
	void BuildArrivalInterior(FSanctumBuilder& B, FRoomBuildContext& Ctx);
	void BuildHollowInterior(FSanctumBuilder& B, FRoomBuildContext& Ctx);
	void BuildGateInterior(FSanctumBuilder& B, FRoomBuildContext& Ctx);
	void BuildAbbeyInterior(FSanctumBuilder& B, FRoomBuildContext& Ctx);
	void BuildTowersInterior(FSanctumBuilder& B, FRoomBuildContext& Ctx);
	void BuildCryptInterior(FSanctumBuilder& B, FRoomBuildContext& Ctx);
	void BuildGardenInterior(FSanctumBuilder& B, FRoomBuildContext& Ctx);

	// Extended hall generators (SanctumRooms_Extended.cpp)
	void BuildReservoirFloor(FSanctumBuilder& B, FRoomBuildContext& Ctx);
	void BuildArchiveInterior(FSanctumBuilder& B, FRoomBuildContext& Ctx);
	void BuildTheatreInterior(FSanctumBuilder& B, FRoomBuildContext& Ctx);

	// Decorator passes (SanctumRoomDecorators.cpp)
	void DecorateObliqueSpires(FSanctumBuilder& B, FRoomBuildContext& Ctx);
	void DecorateRuinedMegastructures(FSanctumBuilder& B, FRoomBuildContext& Ctx);
	void DecorateFloatingMonolith(FSanctumBuilder& B, FRoomBuildContext& Ctx);
	void DecorateGiantPoster(FSanctumBuilder& B, FRoomBuildContext& Ctx);
}
