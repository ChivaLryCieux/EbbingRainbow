#include "Arena/ArenaLayout.h"

namespace ArenaLayout
{
	TArray<FPart> BuildParts()
	{
		TArray<FPart> P;
		auto Add = [&P](FName Material, const FVector& Center, const FVector& Size, bool bCollision = false,
			EShape Shape = EShape::Cube, const FRotator& Rotation = FRotator::ZeroRotator)
		{
			FPart Part;
			Part.Material = Material;
			Part.Shape = Shape;
			Part.Center = Center;
			Part.Size = Size;
			Part.Rotation = Rotation;
			Part.bCollision = bCollision;
			P.Add(Part);
		};

		const float HX = ArenaHalfX;
		const float HY = ArenaHalfY;
		const float WallT = 220.f;
		const float WallH = 900.f;

		// ---- Ground and layered combat floor ------------------------------------------------
		Add("FloorBase", FVector(0.f, 0.f, -50.f), FVector((HX + 220.f) * 2.f, (HY + 220.f) * 2.f, 100.f), true);
		Add("BrassDim", FVector(0.f, 0.f, 0.20f), FVector(5780.f, 5780.f, 0.40f), false, EShape::Cylinder);
		Add("FloorInlay", FVector(0.f, 0.f, 0.45f), FVector(5630.f, 5630.f, 0.70f), false, EShape::Cylinder);
		Add("FloorWarm", FVector(0.f, 0.f, 0.85f), FVector(2680.f, 2680.f, 0.60f), false, EShape::Cylinder);
		Add("BrassDim", FVector(900.f, 0.f, 1.20f), FVector(2790.f, 2790.f, 0.70f), false, EShape::Cylinder);
		Add("BossPad", FVector(900.f, 0.f, 1.60f), FVector(2600.f, 2600.f, 0.80f), false, EShape::Cylinder);
		Add("FloorLine", FVector(900.f, 0.f, 2.05f), FVector(2440.f, 2440.f, 0.16f), false, EShape::Cylinder);

		// South staging apron and the threshold line that wakes the Queen.
		Add("FloorBay", FVector(-2785.f, 0.f, 0.45f), FVector(1650.f, 1790.f, 0.90f));
		Add("Threshold", FVector(WakeLineX, 0.f, 0.85f), FVector(28.f, 6180.f, 1.7f));
		for (int32 I = -6; I <= 6; ++I)
		{
			Add("FloorLine", FVector(WakeLineX, float(I) * 520.f, 0.85f), FVector(120.f, 22.f, 1.5f));
		}

		// Proving-ground grid (reads in perspective; gold/blue-grey hairlines).
		for (float X : {-2700.f, -1800.f, -900.f, 0.f, 900.f, 1800.f, 2700.f})
		{
			Add("FloorLine", FVector(X, 0.f, 0.62f), FVector(5.f, 6600.f, 0.8f));
		}
		for (float Y : {-2400.f, -1800.f, -1200.f, -600.f, 0.f, 600.f, 1200.f, 1800.f, 2400.f})
		{
			Add("FloorLine", FVector(0.f, Y, 0.62f), FVector(7500.f, 5.f, 0.8f));
		}

		// ---- Perimeter wall, base skirting, caps -------------------------------------------
		Add("WallBase", FVector(HX + WallT * 0.5f, 0.f, WallH * 0.5f), FVector(WallT, (HY + WallT) * 2.f, WallH), true);
		Add("WallBase", FVector(-HX - WallT * 0.5f, 0.f, WallH * 0.5f), FVector(WallT, (HY + WallT) * 2.f, WallH), true);
		Add("WallBase", FVector(0.f, HY + WallT * 0.5f, WallH * 0.5f), FVector((HX + WallT) * 2.f, WallT, WallH), true);
		Add("WallBase", FVector(0.f, -HY - WallT * 0.5f, WallH * 0.5f), FVector((HX + WallT) * 2.f, WallT, WallH), true);

		for (int32 S : {-1, 1})
		{
			Add("TrimWhite", FVector(float(S) * (HX + WallT * 0.5f), 0.f, WallH + 15.f), FVector(WallT + 90.f, (HY + WallT) * 2.f + 100.f, 30.f));
			Add("TrimWhite", FVector(0.f, float(S) * (HY + WallT * 0.5f), WallH + 15.f), FVector((HX + WallT) * 2.f + 100.f, WallT + 90.f, 30.f));
			Add("WallPanel", FVector(float(S) * (HX - 7.f), 0.f, 48.f), FVector(14.f, 6660.f, 96.f));
			Add("WallPanel", FVector(0.f, float(S) * (HY - 7.f), 48.f), FVector(7460.f, 14.f, 96.f));
			Add("BrassDim", FVector(float(S) * (HX - 26.f), 0.f, 818.f), FVector(28.f, 6260.f, 18.f));
			Add("BrassDim", FVector(0.f, float(S) * (HY - 26.f), 818.f), FVector(7060.f, 28.f, 18.f));
		}

		// Repeating buttress bays with restrained ember light slots.
		for (float X : {-3000.f, -2000.f, -1000.f, 0.f, 1000.f, 2000.f, 3000.f})
		{
			for (int32 S : {-1, 1})
			{
				Add("WallPanel", FVector(X, float(S) * (HY - 14.f), 400.f), FVector(154.f, 28.f, 760.f));
				Add("Ember", FVector(X, float(S) * (HY - 31.f), 520.f), FVector(30.f, 10.f, 286.f));
				Add("BrassDim", FVector(X, float(S) * (HY - 22.f), 790.f), FVector(186.f, 40.f, 24.f));
			}
		}
		for (float Y : {-2400.f, -1200.f, 0.f, 1200.f, 2400.f})
		{
			for (int32 S : {-1, 1})
			{
				Add("WallPanel", FVector(float(S) * (HX - 14.f), Y, 400.f), FVector(28.f, 154.f, 760.f));
				Add("Ember", FVector(float(S) * (HX - 31.f), Y, 520.f), FVector(10.f, 30.f, 286.f));
				Add("BrassDim", FVector(float(S) * (HX - 22.f), Y, 790.f), FVector(40.f, 186.f, 24.f));
			}
		}

		// Corner buttresses inside the wall line.
		for (float SX : {-1.f, 1.f})
		{
			for (float SY : {-1.f, 1.f})
			{
				const FVector C(SX * 3500.f, SY * 3080.f, 0.f);
				Add("WallBase", C + FVector(0.f, 0.f, 52.f), FVector(410.f, 410.f, 104.f), true);
				Add("WallPanel", C + FVector(0.f, 0.f, 405.f), FVector(340.f, 340.f, 650.f), true);
				Add("CoverTrim", C + FVector(0.f, 0.f, 758.f), FVector(392.f, 392.f, 32.f));
				Add("Ember", C + FVector(-SX * 172.f, 0.f, 510.f), FVector(10.f, 34.f, 230.f));
				Add("Ember", C + FVector(0.f, -SY * 172.f, 510.f), FVector(34.f, 10.f, 230.f));
			}
		}

		// ---- Cover blocks --------------------------------------------------------------------
		auto Cover = [&](float X, float Y)
		{
			Add("CoverBase", FVector(X, Y, 77.f), FVector(440.f, 170.f, 150.f), true);
			Add("CoverTrim", FVector(X, Y, 160.f), FVector(472.f, 200.f, 20.f));
			Add("FloorLine", FVector(X, Y, 87.f), FVector(330.f, 4.f, 38.f));
		};
		Cover(-360.f, -2060.f);
		Cover(-360.f, 2060.f);
		Cover(1580.f, -2270.f);
		Cover(1580.f, 2270.f);

		// ---- Weapon terminal and drone wave console ----------------------------------------
		const FVector W = WeaponStationLocation();
		Add("CoverBase", FVector(W.X, W.Y, 48.f), FVector(176.f, 176.f, 96.f), true);
		Add("CoverTrim", FVector(W.X, W.Y, 104.f), FVector(212.f, 212.f, 16.f), true);
		Add("BrassDim", FVector(W.X, W.Y - 112.f, 58.f), FVector(96.f, 12.f, 64.f));
		Add("Ember", FVector(W.X, W.Y - 119.f, 62.f), FVector(54.f, 8.f, 18.f));

		const FVector D = DroneConsoleLocation();
		Add("CoverBase", FVector(D.X, D.Y, 55.f), FVector(164.f, 164.f, 110.f), true);
		Add("CoverTrim", FVector(D.X, D.Y, 118.f), FVector(198.f, 198.f, 16.f), true);
		Add("BrassDim", FVector(D.X - 86.f, D.Y, 198.f), FVector(14.f, 22.f, 146.f));
		Add("BrassDim", FVector(D.X + 86.f, D.Y, 198.f), FVector(14.f, 22.f, 146.f));
		Add("Ember", FVector(D.X - 78.f, D.Y, 206.f), FVector(7.f, 12.f, 108.f));
		Add("Ember", FVector(D.X + 78.f, D.Y, 206.f), FVector(7.f, 12.f, 108.f));
		// Hovering drone-swarm hologram above the console.
		Add("Ember", FVector(D.X, D.Y, 302.f), FVector(56.f, 56.f, 56.f), false, EShape::Sphere);
		Add("CoverTrim", FVector(D.X, D.Y, 302.f), FVector(112.f, 112.f, 6.f), false, EShape::Cylinder);
		Add("FloorWarm", FVector(D.X, D.Y, 3.0f), FVector(360.f, 360.f, 1.2f), false, EShape::Cylinder);
		Add("Ember", FVector(D.X - 64.f, D.Y - 64.f, 304.f), FVector(20.f, 20.f, 20.f), false, EShape::Sphere);
		Add("Ember", FVector(D.X + 66.f, D.Y - 58.f, 312.f), FVector(16.f, 16.f, 16.f), false, EShape::Sphere);
		Add("Ember", FVector(D.X + 8.f, D.Y + 78.f, 296.f), FVector(16.f, 16.f, 16.f), false, EShape::Sphere);

		// Three drone launch pads in the south bay.
		Add("FloorWarm", FVector(-2350.f, -1150.f, 0.70f), FVector(460.f, 460.f, 1.4f), false, EShape::Cylinder);
		Add("BrassDim", FVector(-2350.f, -1150.f, 0.35f), FVector(492.f, 492.f, 0.7f), false, EShape::Cylinder);
		Add("FloorWarm", FVector(-2180.f, 0.f, 0.70f), FVector(470.f, 470.f, 1.4f), false, EShape::Cylinder);
		Add("BrassDim", FVector(-2180.f, 0.f, 0.35f), FVector(502.f, 502.f, 0.7f), false, EShape::Cylinder);
		Add("FloorWarm", FVector(-2350.f, 1150.f, 0.70f), FVector(460.f, 460.f, 1.4f), false, EShape::Cylinder);
		Add("BrassDim", FVector(-2350.f, 1150.f, 0.35f), FVector(492.f, 492.f, 0.7f), false, EShape::Cylinder);

		return P;
	}
}
