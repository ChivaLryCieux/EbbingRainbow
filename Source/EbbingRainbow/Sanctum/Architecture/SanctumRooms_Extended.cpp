#include "Sanctum/Architecture/SanctumRoomRegistry.h"

namespace ER::Sanctum
{
namespace
{
	void DeckOverChannel(FSanctumBuilder& B, int32 Side, double Y)
	{
		B.Box(Slab, Side * 1050, Y, -53, 960, 434, 106);
		for (int32 Edge : {-1, 1})
		{
			B.Box(Collider, Side * 1050, Y + Edge * 205, 47, 960, 23, 94);
			B.Balustrade({Side * 570., Y + Edge * 205, 0}, {Side * 1530., Y + Edge * 205, 0}, true);
		}
	}

	constexpr FSanctumRoomGenerator GRoomGenerators[] = {
		{ EHall::Arrival,   ERoomFloorMode::FlatPerlinDark,  nullptr,             &BuildArrivalInterior   },
		{ EHall::Hollow,    ERoomFloorMode::Custom,          &BuildHollowFloor,   &BuildHollowInterior    },
		{ EHall::Abbey,     ERoomFloorMode::FlatPerlinLight, nullptr,             &BuildAbbeyInterior     },
		{ EHall::Towers,    ERoomFloorMode::FlatPerlinLight, nullptr,             &BuildTowersInterior    },
		{ EHall::Crypt,     ERoomFloorMode::Custom,          &BuildCryptFloor,    &BuildCryptInterior     },
		{ EHall::Garden,    ERoomFloorMode::FlatPerlinLight, nullptr,             &BuildGardenInterior    },
		{ EHall::Gate,      ERoomFloorMode::FlatPerlinDark,  nullptr,             &BuildGateInterior      },
		{ EHall::Reservoir, ERoomFloorMode::Custom,          &BuildReservoirFloor, nullptr                },
		{ EHall::Archive,   ERoomFloorMode::FlatPerlinDark,  nullptr,             &BuildArchiveInterior   },
		{ EHall::Theatre,   ERoomFloorMode::FlatPerlinLight, nullptr,             &BuildTheatreInterior   },
	};

	constexpr FRoomStageFn GDecoratorPasses[] = {
		&DecorateObliqueSpires,
		&DecorateRuinedMegastructures,
		&DecorateFloatingMonolith,
		&DecorateGiantPoster,
	};
}

void BuildReservoirFloor(FSanctumBuilder& B, FRoomBuildContext& Ctx)
{
	const FRoom& R = Ctx.Room;
	const FRoomAssembly& Assembly = Ctx.Assembly;
	B.Frame(R.Center(), (R.FocalWall() + Assembly.Turn) * 90);

	const double Tunnel = Assembly.Side * 720.;
	B.Box(Slab, 0, 0, -56, 1140, 2 * B.Extent, 112);
	for (int32 S : {-1, 1})
	{
		B.Box(Slab, S * (B.Extent + 1530) / 2, 0, -60, B.Extent - 1530, 2 * B.Extent, 120);
		B.Box(Slab, S * 1050, 0, -540, 960, 3920, 120);
		B.Box(Slab, S * 1530, 0, -240, 32, 3920, 480);
		for (int32 Bank : {-1, 1})
		{
			B.Box(Slab, S * 1050, Bank * (B.Extent + 1960) / 2, -56, 960, B.Extent - 1960, 112);
			const double End = Bank * 1960.;
			const double Opening = Tunnel + Bank * 252.;
			B.Box(Onyx, S * 554, (End + Opening) / 2, -296, 32, FMath::Abs(End - Opening), 368);
			for (int32 J = 0; J < 24; ++J)
			{
				const double Rise = (J + 1) * 20.;
				B.StepBlock({S * 1050., Bank * (1000 + (J + .5) * 40), -480 + Rise}, 40, 842, Rise, Bank * 90, 20);
			}
			B.StairPanels({S * 1050., Bank * 1000., -480}, {0, Bank * 960., 480}, 842, 24);
		}
		const double Cross = -S * Assembly.Side * 620.;
		DeckOverChannel(B, S, Cross);
		if (Assembly.bSecondCrossing) DeckOverChannel(B, S, -Cross);
		B.Box(Water, S * 1390, 0, -478, 192, 1790, 4);
		B.Box(Metal, S * 1287, 0, -473, 14, 1804, 14);
		B.Box(Ink, S * 1479, 0, -473, 11, 1804, 14);
		for (int32 J = -2; J <= 2; ++J)
		{
			B.Box(Stone, S * 1506, J * 375, -251, 51, 96, 360);
			B.Box(Ice, S * 1474, J * 375, -339, 6, 40, 99);
		}
		B.Box(Stone, S * 416, -Tunnel, 670, 172, 360, 1340);
		B.Box(Ink, S * 327, -Tunnel, 610, 7, 85, 1140);
		B.Box(Lamp, S * 322, -Tunnel, 405, 9, 21, 675);
		B.Light({S * 1070., -380, -214}, Cool, 3.2f, 1280);
	}
	B.Box(Slab, 0, Tunnel, -536, 1140, 544, 112);
	for (int32 Edge : {-1, 1})
		B.Box(Onyx, 0, Tunnel + Edge * 265, -296, 1140, 26, 368);
	B.Box(Lamp, 0, Tunnel, -117, 552, 21, 8);
	B.Box(Stone, 0, -Tunnel, 1320, 976, 414, 154);
	B.Part(Clepsydra, {0, -Tunnel, 1395}, {1.14, 1.44, 1.51});
	B.Box(Metal, 0, -Tunnel, 1704, 7, 7, 530);
	B.Part(Ice, {0, -Tunnel, 2158}, {71, 71, 106}, 45);
	for (int32 S : {-1, 1})
	{
		B.Box(Ink, S * 417, -Tunnel, 1976, 55, 118, 1156);
		B.Box(Metal, S * 417, -Tunnel, 2556, 63, 127, 16);
		for (int32 J = 0; J < 9; ++J)
			B.Box(J % 4 == 0 ? Ice : Metal, S * 417, -Tunnel, 1620 + J * 90, 63, 126, J % 4 == 0 ? 10 : 4);
	}
	B.Light({0, Tunnel, -302}, Warm, 2.7f, 645);

	B.Frame(R.Center(), R.FocalWall() * 90);
}

void BuildArchiveInterior(FSanctumBuilder& B, FRoomBuildContext& Ctx)
{
	const FRoom& R = Ctx.Room;
	const FRoomAssembly& Assembly = Ctx.Assembly;
	B.Frame(R.Center(), (R.FocalWall() + Assembly.Turn) * 90);

	const double Z = Assembly.StoreySteps * 20.;
	const double Tread = 1320. / Assembly.StoreySteps;
	for (int32 Side : {-1, 1})
	{
		B.Flight({Side * Assembly.Side * 2640., Side * 1500., 0}, -Side * Assembly.Side, Assembly.StoreySteps, Tread, 540);
		B.Box(Slab, 0, Side * 1500, Z - 58, 2640, 590, 116);
		B.Box(Slab, -Side * Assembly.Side * 1650., Side * 1500, Z - 58, 660, 590, 116);
		B.Box(Collider, 0, Side * 1783, Z + 52, 2638, 23, 104);
		B.Balustrade({-1319, Side * 1783., Z}, {1319, Side * 1783., Z}, true);
		B.Box(Lamp, 0, Side * 1770, Z - 113, 2590, 14, 13);
		for (int32 Bay = -2; Bay <= 2; ++Bay)
		{
			const double X = Bay * 690.;
			const double Height = 2100. - 112 * FMath::Abs(Bay);
			B.Box(Slab, X, Side * 2330, Height / 2, 128, 930, Height);
			B.Box(Ink, X, Side * 1863, Height * .5, 44, 10, Height * .89);
			if (Bay < 2)
			{
				B.Part(Votive, {X + 345, Side * 2650., 0}, {.72, .77, .46}, Side == 1 ? 0 : 180);
				B.Box(Onyx, X + 343, Side * 2400, 37, 461, 408, 74);
				for (int32 J = -1; J <= 1; ++J)
				{
					const double V = X + 345 + J * 148;
					const double Drop = 654 + ((Bay + 2 + J * J + Assembly.Turn) % 4) * 102;
					B.Box(Ink, V, Side * 2280, 1860 - Drop / 2, 134, 82, Drop);
					B.Box(Metal, V, Side * 2236, 1880 - Drop, 118, 7, 7);
					B.Box(J == 0 ? Lamp : Porcelain, V + 44, Side * 2237, 1840 - Drop / 2, 7, 8, Drop - 116);
				}
				B.Box(Porcelain, X + 345, Side * 2280, 1885, 574, 126, 52);
			}
		}
		B.ArcadeWithCollision({0, Side * 1800., Z}, {.92, .72, .71});
		B.Light({-540, Side * 1560., Z + 400}, Warm, 3.6f, 1540);
	}
	auto Span = [&](double X)
	{
		B.Box(Slab, X, 0, Z - 54, 578, 2410, 108);
		B.Part(Vault, {X, 0, Z - 108}, {2.4, 1.36, .63}, 90);
		for (int32 Side : {-1, 1})
		{
			B.Box(Collider, X + Side * 277, 0, Z + 52, 22, 2410, 104);
			B.Balustrade({X + Side * 277, -1205, Z}, {X + Side * 277, 1205, Z}, true);
		}
	};
	Span(Assembly.Side * 710.);
	if (Assembly.bSecondCrossing) Span(-Assembly.Side * 710.);
}

void BuildTheatreInterior(FSanctumBuilder& B, FRoomBuildContext& Ctx)
{
	const FRoom& R = Ctx.Room;
	const FRoomAssembly& Assembly = Ctx.Assembly;
	B.Frame(R.Center(), (R.FocalWall() + Assembly.Turn) * 90);

	for (int32 Side : {-1, 1})
	{
		for (int32 Tier = 0; Tier < 4; ++Tier)
		{
			const double Height = (Tier + 1) * 120.;
			const double Y = Side * (880 + Tier * 360 + 180);
			for (double X : {-1605., 0., 1605.})
			{
				const double Span = X == 0 ? 940. : 1350.;
				B.Box(Slab, X, Y, Height * .5, Span, 360, Height);
				const bool bTrim = (Tier == 3 && X != 0);
				const double BenchX = bTrim ? FMath::Sign(X) * 1416. : X;
				const double BenchLen = bTrim ? 888. : Span - 84;
				const double InkLen = bTrim ? 862. : Span - 110;
				B.Box(Stone, BenchX, Y + Side * 104, Height + 27, BenchLen, 94, 54);
				B.Box(Ink, BenchX, Y + Side * 156, Height + 41, InkLen, 11, 14);
			}
			for (int32 Lane : {-1, 1})
			{
				B.Box(Lamp, Lane * 495, Y, Height + 3, 13, 297, 6);
			}
		}
		for (int32 Lane : {-1, 1})
			B.Ramp({Lane * 700., Side * 880., 0}, {Lane * 700., Side * 2320., 480}, 460);
		B.Box(Slab, 0, Side * 2460, 421, 4560, 280, 118);
	}
	auto Backstage = [&](int32 End)
	{
		B.Box(Slab, End * 2510, 0, 421, 460, 4640, 118);
		for (int32 Side : {-1, 1})
		{
			B.Box(Slab, End * 2100, Side * 2240, 421, 360, 420, 118);
			B.Ramp({End * 2510., Side * 3150., 0}, {End * 2510., Side * 2320., 480}, 452);
			B.Box(Onyx, End * 2655, Side * 979, 526, 25, 1940, 92);
			B.Part(Rib, {End * 2400., Side * 1940., 480}, {.77, .76, .77});
		}
		B.Box(Onyx, End * 2030, 0, 1340, 155, 2380, 2680);
		for (int32 J = -3; J <= 3; ++J)
		{
			B.Box(Stone, End * 1942, J * 338, 1240, 21, 88, 2480);
			const double Drop = 735 + FMath::Abs(J) * 321;
			B.Box(Porcelain, End * 1886, J * 338, 2600 - Drop / 2, 102, 136, Drop);
			B.Box(Metal, End * 1886, J * 338, 2590 - Drop, 114, 148, 18);
			B.Box(Lamp, End * 1831, J * 338, 2600 - Drop * .5, 10, 8, Drop - 62);
		}
		B.Box(Metal, End * 1924, 0, 2604, 64, 2190, 19);
		B.Light({End * 2280., 0, 875}, Warm, 4.1f, 1390);
	};
	Backstage(Assembly.Side);
	if (Assembly.bSecondCrossing) Backstage(-Assembly.Side);
	B.Light({0, 0, 1240}, Cool, 4.2f, 2690);
}

const FSanctumRoomGenerator* FSanctumRoomRegistry::FindGenerator(EHall Hall)
{
	for (const FSanctumRoomGenerator& Entry : GRoomGenerators)
	{
		if (Entry.Hall == Hall)
		{
			return &Entry;
		}
	}
	return nullptr;
}

TArrayView<const FRoomStageFn> FSanctumRoomRegistry::GetDecoratorPasses()
{
	return MakeArrayView(GDecoratorPasses);
}

void FSanctumRoomRegistry::BuildRoom(FSanctumBuilder& B, const FFloor& Floor, int32 RoomIndex, int32 PosterWallDir)
{
	const FRoom& R = Floor.Rooms[RoomIndex];
	FRoomBuildContext Ctx{
		Floor,
		R,
		RoomIndex,
		PlanInterior(R.DetailSeed),
		PlanAssembly(R),
		FRandomStream(R.DetailSeed),
		PosterWallDir,
		(PosterWallDir != INDEX_NONE) ? (((PosterWallDir - R.FocalWall()) % 4 + 4) % 4) : INDEX_NONE
	};

	B.Extent = R.Half;
	B.DetailSeed = R.DetailSeed;
	const double A = B.Extent, H = R.Height;
	B.Envelope(R, PosterWallDir);
	B.Frame(R.Center(), R.FocalWall() * 90);

	// Only dress this room's interior. The shell and its openings have their own panel layout.
	TStaticArray<int32, Count> First;
	for (int32 I = 0; I < Count; ++I) First[I] = B.Parts[I].Num();
	const FSanctumRoomGenerator* Generator = FindGenerator(R.Hall);
	if (Generator && Generator->FloorMode == ERoomFloorMode::Custom && Generator->BuildFloor)
	{
		Generator->BuildFloor(B, Ctx);
	}
	else
	{
		const bool bDark = Generator && Generator->FloorMode == ERoomFloorMode::FlatPerlinDark;
		B.PerlinFloor(R, Ctx.Interior, Ctx.Assembly, bDark, false);
	}

	if (R.HasAisle()) B.SideAisle(R);
	B.FurnishPerimeter(R);
	B.Chapel(R, Ctx.Assembly.Side);
	B.LightWell(R);

	for (int32 S : {-1, 1})
	{
		for (int32 K = 1; K <= 4; ++K)
		{
			B.Box(Stone, 0, S * (K * A / 5), H - 125, 2 * A, 96, 250);
			B.Box(Ink, 0, S * (K * A / 5), H - 256, 2 * A, 36, 12);
		}
		for (int32 D = 0; D < 2; ++D)
		{
			B.Part(Metal, D == 0 ? FVector(0, S * (A - 690), .7) : FVector(S * (A - 690), 0, .7),
				{2 * A - 1380, 7, 1.4}, D * 90);
		}
	}

	if (Generator && Generator->BuildInterior)
	{
		Generator->BuildInterior(B, Ctx);
	}

	B.Frame(R.Center(), R.FocalWall() * 90);
	for (FRoomStageFn Pass : GetDecoratorPasses())
	{
		if (Pass)
		{
			Pass(B, Ctx);
		}
	}
	B.DetailBlocks(R, First);
	B.DetailOrders(R, First);
}
}
