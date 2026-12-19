#include "Sanctum/Architecture/SanctumRoomRegistry.h"

namespace ER::Sanctum
{
void FSanctumStructure::BuildSection(FSanctumBuilder& B, int32 Index) const
{
	check(Index >= 0 && Index < NumSections());
	if (Index < Floor.Rooms.Num())
	{
		FSanctumRoomRegistry::BuildRoom(B, Floor, Index, Index == Poster.RoomIndex ? Poster.WallDir : INDEX_NONE);
		return;
	}
	for (const FIntPoint& Link : Floor.Links)
	{
		B.Hallway(Floor.Rooms[Link.X], Floor.Rooms[Link.Y]);
	}
}

void FSanctumStructure::BuildAll(FSanctumBuilder& B) const
{
	for (int32 Index = 0; Index < NumSections(); ++Index)
	{
		BuildSection(B, Index);
	}
	B.Flush();
}
}
