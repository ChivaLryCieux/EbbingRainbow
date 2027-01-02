#include "Arena/ArenaLayout.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "Environment/ERVFXLibrary.h"
#include "NiagaraComponent.h"

namespace ArenaLayout
{
	static FVector GalleryCenter(int32 Slot)
	{
		switch (Slot)
		{
		case 6: return FVector(-3530.,  3.5 * 420., 158.); // Petals
		case 7: return FVector(-3530.,  4.5 * 420., 158.); // Distortion
		case 8: return FVector(-3530., -3.5 * 420., 158.); // Detonation
		case 9: return FVector(-3530., -4.5 * 420., 158.); // Plume
		default:
			return FVector(-3530., (2.5 - Slot) * 420., 158.);
		}
	}

	void BuildPrismGallery(USceneComponent* Parent, TArray<TObjectPtr<UActorComponent>>& Components)
	{
		auto Display = [&](EERVFXPrimitive Primitive, const TArray<FERPrismSprite>& Sprites,
			const FERVFXParams& Params, FName ExtraTag = NAME_None)
		{
			FERVFXParams P = Params;
			P.CullDistance = 2600.f;
			if (auto* FX = UERVFXLibrary::AttachPrimitive(Parent, Primitive, Sprites, P, ExtraTag))
			{
				Components.Add(FX);
			}
		};

		auto WidthParams = [](float WidthCm)
		{
			FERVFXParams P;
			P.WidthCm = WidthCm;
			return P;
		};

		Display(EERVFXPrimitive::Pyre, UERVFXLibrary::MakePoint(GalleryCenter(0) + FVector(0,0,20), 144.f), WidthParams(212.f));
		Display(EERVFXPrimitive::Aurum, UERVFXLibrary::MakePoint(GalleryCenter(1), 270.f), WidthParams(168.f));

		// Slot 2: Glitch Flicker Beam (NS_Zipline) — two risers plus one overhead span built via unified polyline geometry.
		{
			const FVector ZC = GalleryCenter(2);
			const TArray<FVector> FramePts = {
				FVector(ZC.X, ZC.Y + 115., 22.),
				FVector(ZC.X, ZC.Y + 115., 302.),
				FVector(ZC.X, ZC.Y - 115., 254.),
				FVector(ZC.X, ZC.Y - 115., 22.)
			};
			FERVFXParams ZipParams;
			ZipParams.WidthCm = 144.f * 0.55f;
			ZipParams.Palette = EERVFXPalette::Monochrome;
			Display(EERVFXPrimitive::GlitchBeam, UERVFXLibrary::MakePolyline(FramePts, false),
				ZipParams, TEXT("ERZiplineGallery"));
		}

		Display(EERVFXPrimitive::Aureole, UERVFXLibrary::MakePoint(GalleryCenter(3), 336.f), WidthParams(336.f));
		Display(EERVFXPrimitive::Helix, UERVFXLibrary::MakePoint(GalleryCenter(4), 260.f), WidthParams(260.f));
		const FVector Tip = GalleryCenter(5) + FVector(0,-140,54);
		Display(EERVFXPrimitive::Lance, {{GalleryCenter(5), FVector(0,-280,108)}}, WidthParams(82.f));

		// One burst for the whole row. Keep the varied lengths: they also seed the drift phase.
		TArray<FERPrismSprite> Sparks = UERVFXLibrary::MakeRadialBurst(GalleryCenter(3), 24, 24.f, 119.f, 6.f, 21.f, 8346);
		Sparks.Append(UERVFXLibrary::MakeRadialBurst(Tip, 14, 24.f, 57.f, 6.f, 21.f, 8347));
		Display(EERVFXPrimitive::Cinders, Sparks, WidthParams(7.f));

		// Phase-1 wing booths (Slots 6..9): Petals, Distortion, Detonation, Plume.
		{
			FERVFXParams PetalsP;
			PetalsP.WidthCm = 190.f;
			PetalsP.Palette = EERVFXPalette::SanctumGold;
			PetalsP.Iridescence = 0.55f;
			Display(EERVFXPrimitive::Petals, UERVFXLibrary::MakePoint(GalleryCenter(6), 250.f), PetalsP);

			FERVFXParams DistP;
			DistP.WidthCm = 176.f;
			DistP.Palette = EERVFXPalette::EbbingPrism;
			DistP.Polarity = -1.f;
			Display(EERVFXPrimitive::Distortion, UERVFXLibrary::MakePoint(GalleryCenter(7), 176.f), DistP);

			FERVFXParams DetP;
			DetP.WidthCm = 210.f;
			DetP.Palette = EERVFXPalette::VolcanicAmber;
			Display(EERVFXPrimitive::Detonation, UERVFXLibrary::MakePoint(GalleryCenter(8) + FVector(0, 0, 12), 210.f), DetP);

			FERVFXParams PlumeP;
			PlumeP.WidthCm = 184.f;
			PlumeP.Palette = EERVFXPalette::EbbingPrism;
			PlumeP.Mode = 0.f;
			Display(EERVFXPrimitive::Plume, UERVFXLibrary::MakePoint(GalleryCenter(9) - FVector(0, 0, 26), 256.f), PlumeP);
		}

		// Local spill only in the gallery. A beam volley in gameplay never spawns lights.
		for (const int32 Slot : {0, 5, 8})
		{
			auto* Light = NewObject<UPointLightComponent>(Parent->GetOwner(), NAME_None,
				RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
#if WITH_EDITORONLY_DATA
			Light->bIsEditorOnly = !Parent->GetWorld()->IsGameWorld();
			Light->bVisualizeComponent = false;
#endif
			Light->SetMobility(EComponentMobility::Movable);
			Light->SetupAttachment(Parent);
			Light->SetRelativeLocation(Slot == 0 ? GalleryCenter(0) - FVector(0,0,22)
				: (Slot == 8 ? GalleryCenter(8) - FVector(0,0,16) : Tip));
			Light->SetCastShadows(false);
			Light->SetLightColor(Slot == 0 ? FLinearColor(1,.052f,.15f)
				: (Slot == 8 ? FLinearColor(1.f, .38f, .08f) : FLinearColor(.39f,.07f,1)));
			Light->SetAttenuationRadius(305.f);
			Light->SetIntensity(3200.f);
			Light->RegisterComponent();
			Components.Add(Light);
		}
	}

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

		// Recessed backplates and fine vertical inlays give the refraction, smoke and blackout cuts a readable background.
		for (int32 I = 0; I < 10; ++I)
		{
			const FVector C = GalleryCenter(I);
			if (I == 0 || I == 8)
			{
				// A fluted arc makes the displaced background and detonation flashes readable at oblique angles.
				for (int32 J = -9; J <= 9; ++J)
				{
					const FRotator R(0, J * 6., 0);
					const FVector Face = C + R.RotateVector(FVector(-238,0,40));
					Add("PyreBasalt", Face, FVector(22,26,394), false, EShape::Cube, R);
					const double H = 296. + 38. * FMath::Cos(J * 1.4);
					Add(J % 3 ? "PyreVein" : "BrassDim", Face + R.RotateVector(FVector(11,0,0)),
						FVector(2,J % 3 ? 1.2 : 2.,H), false, EShape::Cube, R);
				}
				Add("PyreBasalt", C - FVector(0,0,154), FVector(295,295,6), false, EShape::Cylinder);
				Add("BrassDim", C - FVector(0,0,150), FVector(262,262,3), false, EShape::Cylinder);
				Add("PyreBasalt", C - FVector(0,0,147), FVector(255,255,4), false, EShape::Cylinder);
				Add("PyreVein", C - FVector(0,0,144), FVector(173,173,2), false, EShape::Cylinder);
				Add("PyreBasalt", C - FVector(0,0,143), FVector(168,168,2), false, EShape::Cylinder);
				continue;
			}
			if (I == 1 || I == 7)
			{
				// High-contrast vertical flutes behind the refraction field and gravitational singularity lens.
				for (int32 J = -11; J <= 11; ++J)
				{
					const FRotator R(0, J * 4.6, 0);
					const FVector Face = C + R.RotateVector(FVector(-241,0,42));
					Add("PyreBasalt", Face, FVector(20,19.9,398), false, EShape::Cube, R);
					const double Step = FMath::Abs(J) % 4;
					Add("PyreBasalt", Face + R.RotateVector(FVector(12 + Step,0,0)),
						FVector(7 + 2*Step,17,387), false, EShape::Cube, R);
					if (J % 3 == 0 || FMath::Abs(J) == 1)
						Add(I == 7 && J % 3 == 0 ? "TrimWhite" : "BrassDim",
							Face + R.RotateVector(FVector(17 + 2*Step,0,0)),
							FVector(2, I == 7 ? 1.4 : .87, 342 - 21*Step), false, EShape::Cube, R);
				}
				Add("PyreBasalt", C - FVector(0,0,152), FVector(258,258,10), false, EShape::Cylinder);
				Add("BrassDim", C - FVector(0,0,146), FVector(212,212,3), false, EShape::Cylinder);
				Add("PyreBasalt", C - FVector(0,0,143), FVector(206,206,5), false, EShape::Cylinder);
				if (I == 1)
				{
					Add("BrassDim", C + FVector(-29,0,0), FVector(2,2,286), false, EShape::Cylinder);
					for (const double Sign : {-1.,1.})
					{
						Add("BrassDim", C + FVector(-29,0,Sign*140), FVector(10,10,9), false, EShape::Cylinder);
						Add("CoverTrim", C + FVector(-29,0,Sign*146), FVector(9,9,9), false, EShape::Cube, FRotator(0,0,45));
					}
				}
				continue;
			}
			if (I == 2 || I == 9)
			{
				// Split dark/light backing lets both dark smoke/blackout cuts and bright silver-lining rims read clearly.
				Add("PyreBasalt", C + FVector(-203,0,16), FVector(24,378,346));
				Add("TrimWhite", C + FVector(-189,0,17), FVector(4, I == 9 ? 132 : 92, 292));
				for (const double YOff : {-115., 115.})
				{
					Add("BrassDim", C + FVector(-189,YOff,17), FVector(5,4,296));
					if (I == 2)
					{
						Add("PyreBasalt", FVector(C.X, C.Y + YOff, 11.), FVector(30,30,18), false, EShape::Cylinder);
						Add("BrassDim", FVector(C.X, C.Y + YOff, 21.), FVector(20,20,4), false, EShape::Cylinder);
					}
				}
				Add("PyreBasalt", C - FVector(0,0,154), FVector(272,272,6), false, EShape::Cylinder);
				Add("BrassDim", C - FVector(0,0,150), FVector(252,252,3), false, EShape::Cylinder);
				Add("CoverBase", C - FVector(0,0,147), FVector(240,240,4), false, EShape::Cylinder);
				continue;
			}
			Add(I == 6 ? "PyreBasalt" : "WallPanel", C + FVector(-203,0,16), FVector(24,378,346));
			for (int32 J = -5; J <= 5; ++J)
			{
				Add(J % 3 == 0 ? "TrimWhite" : "BrassDim", C + FVector(-189,30*J,17), FVector(5,3,286));
			}
			Add("BrassDim", C - FVector(0,0,155), FVector(254,254,5), false, EShape::Cylinder);
			Add("CoverBase", C - FVector(0,0,151), FVector(240,240,5), false, EShape::Cylinder);
			Add("FloorLine", C - FVector(0,0,148), FVector(167,167,2), false, EShape::Cylinder);
		}
		return P;
	}
}
