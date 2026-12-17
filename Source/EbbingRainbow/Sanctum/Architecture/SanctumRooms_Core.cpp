#include "Sanctum/Architecture/SanctumRoomRegistry.h"

namespace ER::Sanctum
{
namespace
{
	void BuildSunkenPit(FSanctumBuilder& B, const FRoom& R, const FInterior& Plan, const FRoomAssembly& Assembly, bool bBridge)
	{
		const FQuat RoomBasis = B.Basis;
		B.PerlinFloor(R, Plan, Assembly, false, true);
		for (int32 S : {-1, 1})
		{
			B.Box(Ice, 0, S * 1297, -54, 2530, 6, 14);
			if (!bBridge)
			{
				for (int32 J = -3; J <= 3; ++J)
					B.Box(Stone, J * 364, S * 1210, -245, 134, 180, 470);
			}
		}
		B.Box(Onyx, 0, 0, -530, 2600, 2600, 100);
		B.Light({0, 780, -160}, Cool, 3.5f, 1450);
		B.Basis = RoomBasis * FRotator(0, Plan.LowerAxis * 90, 0).Quaternion();
		for (int32 S : {-1, 1})
			B.Flight({S * 340., Plan.LowerLane * 650., -480}, S, 24, 40, 660);
		if (bBridge)
		{
			B.Basis = RoomBasis * FRotator(0, Plan.UpperAxis * 90, 0).Quaternion();
			auto Bridge = [&](int32 Lane)
			{
				const double Y = Lane * 650.;
				for (int32 S : {-1, 1})
				{
					B.Flight({S * 2500., Y, 0}, -S, 30, 40, 600);
					B.Box(Collider, 0, Y + S * 293, 643, 2600, 20, 86);
					B.Balustrade({-1300, Y + S * 293, 600}, {1300, Y + S * 293, 600}, true);
					B.Box(Lamp, 0, Y + S * 295, 520, 2590, 12, 12);
				}
				B.Box(Slab, 0, Y, 552, 2600, 600, 96);
				B.Part(Vault, {0, Y, 504}, {2.6, 1.5, .95});
			};
			Bridge(Plan.UpperLane);
			if (Plan.bTwinBridges) Bridge(-Plan.UpperLane);
		}
		else
		{
			for (int32 J = -3; J <= 3; ++J)
				B.Part(Rib, {J * 320., 0, -480}, {2.65, 1.25, 1.48}, 90);
		}
		B.Basis = RoomBasis;
	}

	void BuildEclipseWall(FSanctumBuilder& B, const FRoom& R, bool bHollow)
	{
		const double Scale = bHollow ? 1.23 : 1.;
		const double A = R.Half, Z = 1800 * Scale;
		for (int32 S : {-1, 1}) B.Box(Stone, A - 230, S * 680, 1950, 130, 1280, 3580);
		B.Box(Ink, A - 314, 0, Z, 28, 3640 * Scale, 2 * Z);
		B.Part(Oculus, {A - 780, 0, 0}, {Scale, 1, Scale}, 90);
		B.Box(Onyx, A - 570, 0, 110, 1120, 3660 * Scale, 220);
		B.Box(Metal, A - 1135, 0, 184, 10, 1600, 6);
		const EFinish Disc = bHollow ? Halo : Sun;
		B.Parts[Disc].Emplace(B.Basis * FRotator(90, 0, 0).Quaternion(), B.World({A - 360, 0, Z}),
			FVector(22.6 * Scale, 22.6 * Scale, 1));

		FRandomStream Orbit(R.DetailSeed ^ 0x6DA871);
		const double Phase = Orbit.FRandRange(0, 2 * PI);
		if (!bHollow && B.Mesh[Nucleus])
		{
			const FBox Bounds = B.Mesh[Nucleus]->GetBoundingBox();
			const double Magnification = 990. / Bounds.GetSize().GetMax();
			const FQuat Turn(FVector::UpVector, Phase);
			const FVector Pivot = FVector(A - 1060, 0, Z) - Turn.RotateVector(Bounds.GetCenter() * Magnification);
			B.Part(Nucleus, Pivot, FVector(Magnification), FMath::RadiansToDegrees(Phase));
		}
		const int32 Marks = bHollow ? 12 : 48;
		for (int32 J = 0; J < Marks; ++J)
		{
			const FQuat Q(FVector::ForwardVector, J * 2. * PI / Marks);
			const double Length = J % 3 == 0 ? 218. : 79.;
			const FVector Index = FVector(A - 830, 0, Z) + Q.RotateVector({0, 0, (1112. - Length * .5) * Scale});
			B.Parts[Metal].Emplace(B.Basis * Q, B.World(Index), FVector(.42, .18, Length * .01) * Scale);
		}
		if (bHollow)
		{
			for (int32 S : {-1, 1})
			{
				const FVector Foot(A - 1470, S * 1660., 0);
				B.SeedVessel(Foot, 2.24, S * 38 + FMath::RadiansToDegrees(Phase));
				B.Box(Collider, Foot.X, Foot.Y, 412, 198, 198, 824);
			}
		}
		else
		{
			for (int32 J = 0; J < 72; ++J)
			{
				const double Angle = Phase + J * 2.399963;
				const double Radius = Orbit.FRandRange(580, 865);
				const double W = Orbit.FRandRange(12, 48);
				const FVector P(A - Orbit.FRandRange(655, 1180), FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius);
				const FQuat Tilt = FQuat(FVector::ForwardVector, Angle + .34) * FQuat(FVector::UpVector, Angle);
				B.Parts[Tetra].Emplace(B.Basis * Tilt, B.World(P), FVector(.014 * W));
			}
		}
		B.Light({A - 1670, 420, Z + 275}, bHollow ? Cool : Warm, bHollow ? 5.f : 8.f, 2880);
	}

	void BuildLighthouse(FSanctumBuilder& B, const FInterior& Plan)
	{
		const double Top = Plan.StairSteps * 18.;
		B.Box(Onyx, 0, 0, (Top - 100) * .5, 446, 446, Top - 100);
		for (int32 J = 0; J < 12; ++J)
		{
			const double Angle = J * 30.;
			const FQuat Turn = FRotator(0, Angle, 0).Quaternion();
			const FVector Foot = Turn.RotateVector({245, 0, Top * .5 - 76});
			B.Part(Stone, Foot, {105, 74, Top - 152}, Angle);
			B.Part(Ice, Foot + Turn.RotateVector({54, 0, 0}), {5, 10, Top - 224}, Angle);
		}
		for (int32 J = 0; J < Plan.StairSteps; ++J)
		{
			const FVector P = StairPoint(Plan, J);
			const double Yaw = Plan.StairTurn * 90. + Plan.StairHand * J * 6.;
			const FVector Radial = FVector(P.X, P.Y, 0).GetSafeNormal();
			B.Part(Collider, P - FVector(0, 0, 42), {304, 94, 84}, Yaw);
			B.Part(Guard, P + Radial * 148 + FVector(0, 0, 102), {27, 94, 26}, Yaw);
			B.Part(Plan.StairHand > 0 ? Sector : SectorL, {0, 0, P.Z}, {1, 1, 1}, Yaw);
			if (J % 12 == 0)
				B.Part(Plan.StairHand > 0 ? HelixR : HelixL, {0, 0, J * 18.}, {1, 1, 1}, Yaw);
			const FVector Seat = P + Radial * 148;
			if (J % 3 == 0 || J == Plan.StairSteps - 1) B.Part(Spindle, Seat, {1, 1, 1}, Yaw);
			else B.Parts[Wire].Emplace(B.Basis * FRotator(90, Yaw, 0).Quaternion(), B.World(Seat), FVector(.97, 1, 1));
			if (J % 6 == 0) B.Part(Ice, P + Radial * 160 - FVector(0, 0, 41), {4, 16, 5}, Yaw);
		}
		const FVector End = StairPoint(Plan, Plan.StairSteps - 1);
		const FVector Axis = End.GetSafeNormal2D();
		const double Yaw = Axis.Rotation().Yaw;
		const FVector Forward = FVector::CrossProduct(FVector::UpVector, Axis) * Plan.StairHand;
		B.Part(Slab, Axis * 586 + Forward * 145 + FVector(0, 0, Top - 45), {680, 332, 90}, Yaw);
		B.Box(Slab, 0, 0, Top - 74, 620, 620, 148);
		B.Box(Onyx, 0, 0, Top + 41, 492, 492, 82);
		B.Part(Lantern, {0, 0, Top}, {1, 1, 1});
		B.Part(Ice, {0, 0, Top + 189}, {82, 82, 152}, 45);
		B.Light({0, 0, Top + 218}, Warm, 5.9f, 2420);
		const FVector Landing(0, 0, Top);
		const double HalfPitch = UE_DOUBLE_PI / 60;
		const FVector LastGrip = (Axis * FMath::Cos(HalfPitch) + Forward * FMath::Sin(HalfPitch)) * 708;
		B.Balustrade(Landing + LastGrip + FVector(0, 0, 9), Landing + Axis * 926 - Forward * 16, true);
		B.Balustrade(Landing + Axis * 728 + Forward * 304, Landing + Axis * 926 + Forward * 304, true);
	}

	void BuildUpperGallery(FSanctumBuilder& B, const FRoom& Room, const FTowerGallery& Gallery)
	{
		const double Z = Gallery.Height;
		B.Frame(Room.Center(), Room.FocalWall() * 90 + Gallery.Yaw);
		auto Block = [&](EFinish MatId, double X, double Y, double Height, double L, double W, double H)
		{
			B.Box(MatId, X, Gallery.Hand * Y, Height, L, W, H);
		};
		auto Deck = [&](double X0, double X1, double Y0, double Y1, double Height)
		{
			Block(Slab, (X0 + X1) / 2, (Y0 + Y1) / 2, Height - 56, X1 - X0, Y1 - Y0, 112);
			Block(Ink, (X0 + X1) / 2, (Y0 + Y1) / 2, Height - 132, X1 - X0 - 30, Y1 - Y0 - 32, 40);
		};
		auto Rail = [&](double X0, double X1, double Y)
		{
			Block(Collider, (X0 + X1) / 2, Y, Z + 50, X1 - X0, 25, 100);
			B.Balustrade({X0, Gallery.Hand * Y, Z}, {X1, Gallery.Hand * Y, Z}, true);
		};

		const double TerraceEdge = Gallery.ChamberEntry();
		if (Gallery.HasBend())
		{
			Deck(926, 1420, -21, 311, Z);
			Deck(1420, 1800, -808, 311, Z);
			Deck(1800, 1970, -808, -408, Z);
			Rail(926, 1800, 304);
			Rail(926, 1420, -16);
			Rail(1420, 1970, -802);
			Rail(1800, 1970, -412);
			Block(Collider, 1790, -47, Z + 50, 25, 708, 100);
			B.Balustrade({1790, -401 * Gallery.Hand, Z}, {1790, 307 * Gallery.Hand, Z}, true);
			B.Part(Vault, {1483, -640 * Gallery.Hand, Z - 112}, {1.08, 1.06, .72}, 90);
		}
		else
		{
			Deck(926, 1970, -21, 311, Z);
			Rail(926, 1970, -16);
			Rail(926, 1970, 304);
			B.Part(Vault, {1448, 145 * Gallery.Hand, Z - 112}, {1.04, .83, .74});
		}
		Deck(1970, 2795, TerraceEdge, 385, Z);
		Block(Collider, 2785, (TerraceEdge + 385) / 2, Z + 53, 24, 385 - TerraceEdge, 106);
		B.Balustrade({2785, TerraceEdge * Gallery.Hand, Z}, {2785, 385 * Gallery.Hand, Z}, true);
		for (int32 X : {2020, 2750})
		{
			Block(Onyx, X, 210, Z + 245, 92, 98, 490);
			Block(Lamp, X - 48, 210, Z + 252, 4, 17, 326);
		}
		const double SuspensionBase = Z + 490;
		for (double Y : {TerraceEdge + 73, 315.})
		{
			Block(Stone, 2730, Y, (Room.Height + SuspensionBase) * .5, 114, 94, Room.Height - SuspensionBase);
			Block(Ink, 2729, Y, (Room.Height + SuspensionBase) * .5, 44, 103, Room.Height - SuspensionBase - 80);
			Block(Stone, 2730, Y, Z + 462, 250, 210, 56);
		}
		if (Gallery.HasStair())
		{
			const int32 Steps = FMath::RoundToInt(Z / 36.);
			constexpr double Run = 1020, TurnDepth = 330, Width = 360;
			const double Tread = Run / Steps;
			const double FirstX = 2210, SecondX = 2610;
			// Follow the two floating runs below the tread caps, above the stepped soffit.
			B.FasciaPanels({FirstX, 385 * Gallery.Hand, Z - 36}, {FirstX, (385 + Run) * Gallery.Hand, Z * .5 - 36}, Width, 60, StairCore);
			B.FasciaPanels({SecondX, 385 * Gallery.Hand, -36}, {SecondX, (385 + Run) * Gallery.Hand, Z * .5 - 36}, Width, 60, StairCore);
			for (int32 Step = 0; Step < Steps; ++Step)
			{
				const double Y = 385 + (Step + .5) * Tread;
				const double Down = (Step + 1) * 18.;
				B.StepBlock({FirstX, Y * Gallery.Hand, Z - Down}, Tread, Width, 112, -90 * Gallery.Hand, 18);
				B.StepBlock({SecondX, (770 + Run - Y) * Gallery.Hand, Z * .5 - Down}, Tread, Width, 112, 90 * Gallery.Hand, 18);
				if (Step % 6 == 0)
				{
					Block(Ice, FirstX - 169, Y, Z - Down + 9, 6, 26, 15);
					Block(Lamp, SecondX + 169, 770 + Run - Y, Z * .5 - Down + 9, 6, 26, 15);
				}
			}
			for (int32 S : {-1, 1})
			{
				const double Left = FirstX + S * 171, Right = SecondX + S * 171;
				B.Balustrade({Left, 385 * Gallery.Hand, Z}, {Left, (385 + Run) * Gallery.Hand, Z * .5});
				B.Balustrade({Right, 385 * Gallery.Hand, 0}, {Right, (385 + Run) * Gallery.Hand, Z * .5});
			}
			Deck(2030, 2790, 385 + Run, 385 + Run + TurnDepth, Z * .5);
			const double EndY = 385 + Run + TurnDepth - 12;
			Block(Collider, 2410, EndY, Z * .5 + 52, 760, 22, 104);
			B.Balustrade({2030, EndY * Gallery.Hand, Z * .5}, {2790, EndY * Gallery.Hand, Z * .5}, true);
			Block(Stone, 2410, 385 + Run + TurnDepth * .5, Z * .25 - 56, 545, 200, Z * .5);
			Rail(1970, 2030, 378);
		}
		else Rail(1970, 2795, 378);

		if (Gallery.HasReliquary())
		{
			const double Back = TerraceEdge - 815;
			Deck(1980, 2795, Back, TerraceEdge, Z);
			Block(Onyx, 1993, (Back + TerraceEdge) / 2, Z + 267, 26, 815, 534);
			Block(Slab, 2782, (Back + TerraceEdge) / 2, Z + 267, 26, 815, 534);
			Block(Onyx, 2388, Back + 27, Z + 267, 815, 54, 534);
			Block(Slab, 2388, (Back + TerraceEdge) / 2, Z + 548, 815, 815, 90);
			Block(Slab, 2580, TerraceEdge - 240, Z + 237, 414, 114, 474);
			Block(Stone, 2361, TerraceEdge - 240, Z + 237, 26, 142, 480);
			Block(Onyx, 2500, TerraceEdge - 595, Z + 38, 182, 182, 76);
			Block(Metal, 2500, TerraceEdge - 595, Z + 81, 193, 193, 10);
			Block(Lamp, 2395, TerraceEdge - 768, Z + 454, 502, 24, 8);
			Block(Ice, 2080, TerraceEdge - 55, Z + 10, 12, 86, 12);
			B.Part(Votive, {2388, Gallery.Hand * (Back + 82), Z + 40}, {.79, .62, .90});
			B.Light({2460, Gallery.Hand * (TerraceEdge - 600), Z + 337}, Warm, 5.2f, 750);
		}
		else Rail(1970, 2795, -379);

		B.Light({2230, 160 * Gallery.Hand, Z + 490}, Cool, 3.9f, 1260);
	}
}

void BuildHollowFloor(FSanctumBuilder& B, FRoomBuildContext& Ctx)
{
	BuildSunkenPit(B, Ctx.Room, Ctx.Interior, Ctx.Assembly, true);
}

void BuildCryptFloor(FSanctumBuilder& B, FRoomBuildContext& Ctx)
{
	BuildSunkenPit(B, Ctx.Room, Ctx.Interior, Ctx.Assembly, false);
}

void BuildArrivalInterior(FSanctumBuilder& B, FRoomBuildContext& Ctx)
{
	B.Frame(Ctx.Room.Center());
	for (int32 S : {-1, 1})
	{
		B.Box(Porcelain, 0, S * 319, .5, 5690, 62, 1);
		B.Box(Metal, 0, S * 273, .6, 5690, 4, 1.2);
		B.Box(Metal, 0, S * 256, .6, 5690, 2, 1.2);
	}
	for (int32 J = -3; J <= 4; ++J)
	{
		const double X = J * 580.;
		const bool bArch = J % 2 != 0;
		if (bArch) B.Part(Rib, {X, 0, 0}, {1.36, 1, 1.4}, 90);
		else
		{
			B.Box(Porcelain, X, 0, 647, 54, 900, 78);
			B.Box(Ice, X, 0, 603, 12, 774, 9);
		}
		for (int32 S : {-1, 1})
		{
			B.Box(Onyx, X, 423 * S, 163, 90, 76, 326);
			B.Box(Metal, X, 423 * S, 329, 94, 80, 6);
			if (bArch) B.Footlight(X, 319 * S);
			else
			{
				B.Box(Porcelain, X, S * 423, 470, 54, 76, 276);
				B.Box(Ice, X, S * 383, 306, 12, 8, 603);
				B.Box(Ink, X, S * 512, 537, 95, 62, 733);
				B.Box(Metal, X, S * 479, 453, 12, 5, 554);
			}
		}
	}
	B.Light({2280, 0, 350}, Warm, 3.7f, 1620);
	B.Light({-1420, 0, 376}, Cool, 2.1f, 1250);
}

void BuildHollowInterior(FSanctumBuilder& B, FRoomBuildContext& Ctx)
{
	const FRoom& R = Ctx.Room;
	const double A = B.Extent, H = R.Height;
	BuildEclipseWall(B, R, true);
	for (int32 S : {-1, 1})
	{
		for (int32 J = 0; J < 3; ++J)
		{
			const double Top = H - 520 - J * 480;
			B.Box(Slab, A - 850 - J * 170, S * (A - 470 - J * 240), Top / 2, 310, 135, Top);
		}
	}
	B.Grove(-1860, 1580, 1.18, Ctx.DetailRng, R.DetailSeed);
}

void BuildGateInterior(FSanctumBuilder& B, FRoomBuildContext& Ctx)
{
	const FRoom& R = Ctx.Room;
	const double A = B.Extent, H = R.Height;
	BuildEclipseWall(B, R, false);
	for (int32 S : {-1, 1})
	{
		for (int32 J = 0; J < 3; ++J)
		{
			const double Top = H - 520 - J * 480;
			B.Box(Slab, A - 850 - J * 170, S * (A - 470 - J * 240), Top / 2, 310, 135, Top);
		}
	}
}

void BuildAbbeyInterior(FSanctumBuilder& B, FRoomBuildContext& Ctx)
{
	const FInterior& Interior = Ctx.Interior;
	B.Basis *= FRotator(0, Interior.GallerySide * 90, 0).Quaternion();
	for (int32 S : {-1, 1})
	{
		B.Flight({-420., S * 1550., 0}, 1, 36, 45, 600);
		B.Box(Slab, 1540, S * 1550, 660, 680, 600, 120);
		B.Box(Onyx, 1790, S * 1550, 300, 180, 600, 600);
	}
	B.Box(Slab, 2280, 0, 660, 800, 4110, 120);
	B.Box(Onyx, 2630, 0, 798, 100, 4110, 156);
	if (Interior.bCrossGallery)
	{
		B.Box(Slab, 1430, 0, 667, 550, 2740, 106);
		B.Box(Collider, 1166, 0, 770, 22, 2740, 100);
		B.Balustrade({1166, -1370, 720}, {1166, 1370, 720}, true);
		for (int32 S : {-1, 1})
			B.Box(Slab, 1830, S * 1340, 667, 400, 580, 106);
		B.Box(Ice, 1152, 0, 695, 8, 2610, 8);
	}
	for (int32 J = -3; J <= 3; ++J) B.ArcadeWithCollision({2630., J * 600., 720}, {1, 1, 1}, 90);
	for (int32 J = -2; J <= 2; ++J)
	{
		B.Part(Tower, {2270., J * 770., 600}, {.68, .68, .27});
		B.Box(Collider, 2270., J * 770., 360., 240., 240., 480.);
	}
	B.Box(Lamp, 1880, 0, 607, 22, 4090, 13);
	B.Light({2060, 0, 1430}, Warm, 3.8f, 2530);
	B.Grove(170, 0, 1.38, Ctx.DetailRng, Ctx.Room.DetailSeed);
}

void BuildTowersInterior(FSanctumBuilder& B, FRoomBuildContext& Ctx)
{
	const FRoom& R = Ctx.Room;
	const double H = R.Height;
	BuildLighthouse(B, Ctx.Interior);
	for (int32 J = 1; J < 7; ++J)
	{
		const double T = Ctx.DetailRng.GetInitialSeed() % 17 * .12 + J * PI / 3;
		const double X = FMath::Cos(T) * 2040, Y = FMath::Sin(T) * 2040;
		const bool bMajor = J % 3 == 0;
		const double Tip = FMath::Max(double(Ctx.DetailRng.RandRange(1840, 3320)), Ctx.Interior.StairSteps * 18. + 770.);
		const double W = bMajor ? 1.16 : .72;
		B.Part(Tower, {X, Y, H}, {W, W, (H - Tip) / 2100}, T * 180 / PI);
		B.Part(Tetra, {X, Y, Tip - 78}, FVector(bMajor ? 2.7 : 1.6), T * 180 / PI);
		B.Box(Ice, X, Y, Tip - 14, 19, 19, 29);
		if (bMajor)
		{
			for (int32 K = 0; K < 18; ++K)
			{
				const double A0 = T + K * UE_DOUBLE_PI / 9;
				const bool bLong = K % 3 == 0;
				const double Radius = bLong ? 204 : 146;
				const FVector P(X + Radius * FMath::Cos(A0), Y + Radius * FMath::Sin(A0), Tip + (bLong ? 34 : 183));
				B.Part(Tetra, P, FVector(bLong ? .72 : .32), K * 20.);
				B.Parts[Wire].Emplace(B.Basis * FRotator(90, 0, 0).Quaternion(), B.World(P),
					FVector((H - P.Z) * .01, .83, .83));
			}
		}
	}
	B.Light({0, 0, 570}, Cool, 3.4f, 2700);
	BuildUpperGallery(B, R, PlanTowerGallery(R));
}

void BuildCryptInterior(FSanctumBuilder& B, FRoomBuildContext& Ctx)
{
	B.Box(Lamp, 0, 0, 758, 2740, 21, 12);
	B.Light({0, 0, 395}, Warm, 3.6f, 1990);
	for (int32 S : {-1, 1})
		for (int32 J = -3; J <= 3; ++J)
			B.Box(Stone, J * 395, S * 1760, 560, 82, 156, 1120);
}

void BuildGardenInterior(FSanctumBuilder& B, FRoomBuildContext& Ctx)
{
	const FRoomAssembly& Assembly = Ctx.Assembly;
	B.Grove(0, 0, 1.85, Ctx.DetailRng, Ctx.Room.DetailSeed);
	const double TerraceY = Assembly.Side * 2050.;
	B.SeedVessel({1290., -Assembly.Side * 1050., 86.}, .89, Ctx.DetailRng.FRandRange(0, 360));
	B.Box(Collider, 1290, -Assembly.Side * 1050, 234, 84, 84, 296);
	for (int32 S : {-1, 1})
	{
		B.Box(Onyx, 0, S * 1050, 41, 3490, 640, 82);
		B.Box(Metal, 0, S * 1050, 83, 3430, 580, 3);
		B.Box(Water, 0, S * 1050, 85, 3400, 550, 3);
		for (int32 End : {-1, 1})
		{
			B.Box(Porcelain, End * 1610, S * 1050, 92, 90, 478, 12);
			B.Box(Lamp, End * 1610, S * 1050, 101, 21, 396, 6);
		}
		B.Flight({S * 2490., TerraceY, 0}, -S, 18, 42, 526);
		for (int32 J = -2; J <= 2; ++J)
			B.ArcadeWithCollision({J * 610., S * (S == Assembly.Side ? 2350. : 2130.), S == Assembly.Side ? 360. : 0.},
				{1, 1, 1}, S > 0 ? 0 : 180);
	}
	B.Box(Slab, 0, TerraceY, 308, 3468, 526, 104);
	B.Box(Onyx, 0, Assembly.Side * 2303, 410, 3466, 20, 100);
	B.Box(Lamp, 0, Assembly.Side * 1790, 242, 3260, 16, 12);
	B.Light({0, TerraceY, 690}, Warm, 3.2f, 1350);
}
}
