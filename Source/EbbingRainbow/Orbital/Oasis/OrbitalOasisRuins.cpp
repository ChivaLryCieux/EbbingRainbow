#include "Orbital/World/OrbitalBuilder.h"
#include "Orbital/Framework/OrbitalLocalISM.h"
#include "Orbital/Oasis/OrbitalMeadowStreamer.h"
#include "Orbital/Oasis/OrbitalOasisGameplay.h"
#include "Orbital/Oasis/OrbitalOasisHall.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	enum class ERuinMat : uint8 { Ivory = 0, Basalt, Gold, Amber, Count };

	struct FGateSpec
	{
		int32 Strip;
		FVector2D A;
		FVector2D B;
		double Height;
		double Width;
		double RollDeg;
		bool bBroken;
	};

	struct FSpireSpec
	{
		int32 Strip;
		FVector2D Site;
		double Height;
		double Width;
		double YawDeg;
	};

	// Main Greenway (Strip 0, forward = -X):
	//   +600 m : Hall Base
	//   +300 m : Monumental Gate 1 (midpoint Hall <-> Landing Pad)
	//      0 m : Ruined Brutalist Landing Pad + Skiff (facing -X)
	//   -300 m : Broken-Keystone Gate 2 (midpoint Landing Pad <-> Orrery Boss)
	//   -600 m : Orrery Boss + Broken Ring + flanking Sentinel Spires
	const FGateSpec GStrip0Gates[] = {
		{ 0, { 300., -92.}, { 300.,  92.}, 172., 15., 0., false },
		{ 0, {-300., -94.}, {-300.,  94.}, 168., 15., 0., true  },
	};

	const FSpireSpec GStrip0Spires[] = {
		// Outer rear sentinel (behind Hall, well clear of +600m)
		{ 0, { 755., -148.}, 76., 13., -18. },
		// Span A flanking spires (evenly staggered between Hall +600m, Gate 1 +300m, and Pad 0m)
		{ 0, { 430.,  168.}, 68., 12.,  24. },
		{ 0, { 165., -162.}, 64., 11., -32. },
		// Span B flanking spires (evenly staggered between Pad 0m, Gate 2 -300m, and Boss -600m)
		{ 0, {-165.,  164.}, 66., 11.,  18. },
		{ 0, {-435., -168.}, 74., 12., -22. },
		// Symmetrical sentinel spires flanking the central-axis Orrery Boss (-600m)
		{ 0, {-600., -155.}, 80., 12.,   0. },
		{ 0, {-600.,  155.}, 80., 12.,   0. },
		// Outer front sentinel (past Boss toward -X gate)
		{ 0, {-765.,  152.}, 84., 14.,  28. },
	};

	const FGateSpec GOuterStripGates[] = {
		{ 1, { 269.,   8.}, { 394., -38.}, 171., 17.,  32., false },
		{ 2, {-426.,  29.}, {-221.,  -2.}, 139., 21., -23., true  },
	};

	const FSpireSpec GOuterStripSpires[] = {
		// Left Greenway (Strip 2) spires
		{ 2, { 137., -103.},  52., 11.,  21. },
		{ 2, { 199.,   11.},  98., 15., -34. },
		{ 2, { 294.,  -40.},  57., 13.,  15. },
		{ 2, { 418., -139.}, 126., 16., -25. },
		{ 2, { 694.,  -37.},  74., 12.,  36. },
		// Right Greenway (Strip 1) spires
		{ 1, {  68., -133.},  68., 12.,  13. },
		{ 1, {-735.,  150.},  89., 14.,  23. },
	};

	struct FGallerySpec
	{
		int32 Strip;
		double Height;
		TArrayView<const FVector2D> Sites;
	};

	const FVector2D GGallery1ASites[] = {
		{-492., -70.}, {-357., 53.}, {-289., 107.}, {-215., 74.}, {-117., 155.}, {-55., 152.}
	};
	const FVector2D GGallery1BSites[] = {
		{ 647., -110.}, { 707., -137.}, { 745., -2.}
	};
	const FVector2D GGallery2Sites[] = {
		{-713., 52.}, {-689., 176.}
	};

	const FGallerySpec GGalleries[] = {
		{ 1, 73., GGallery1ASites },
		{ 1, 51., GGallery1BSites },
		{ 2, 58., GGallery2Sites  },
	};

	double DistPointToSegment2D(const FVector2D& P, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D AB = B - A;
		const double LenSq = AB.SizeSquared();
		const double T = (LenSq > 1e-6) ? FMath::Clamp(FVector2D::DotProduct(P - A, AB) / LenSq, 0.0, 1.0) : 0.0;
		return FVector2D::Distance(P, A + AB * T);
	}

	/**
	 * Shared geometry for the central Ruined Brutalist Landing Pad at (0, 0, LandingPadDeckLocalZ).
	 * Called by both FOrbitalBuilder::BuildOasisRuins (PIE) and OrbitalOasisLayout::BuildOasisRuinsPreview (Editor).
	 * Emits boxes in Habitat local coordinates (cm) via Emit(Finish, CenterCm, SizeCm, Rotation, bSolid).
	 */
	template <typename EmitFn>
	void EmitRuinedLandingPad(const FVector& HullScale, EmitFn&& Emit)
	{
		const FVector PadOriginM(
			OrbitalOasisLayout::LandingPadLocalX * 0.01,
			OrbitalOasisLayout::LandingPadLocalY * 0.01,
			OrbitalOasisLayout::LandingPadDeckLocalZ * 0.01);

		auto PadBox = [&](ERuinMat Mat, FVector RelCenterM, FVector SizeM, bool bSolid = false, FRotator Rot = FRotator::ZeroRotator)
		{
			const FVector PosCm = (PadOriginM + RelCenterM) * HullScale * 100.0;
			const FVector SizeCm = SizeM * HullScale * 100.0;
			Emit(Mat, PosCm, SizeCm, Rot.Quaternion(), bSolid);
		};

		// 1. Intact walkable Basalt core apron (28 m x 28 m, top flush at Z=0, buried to -6.4 m -> Radius <= 45120 cm)
		PadBox(ERuinMat::Basalt, {0., 0., -3.2}, {28.0, 28.0, 6.4}, true);
		// Stepped outer Ivory foundation skirt along +-Y flanks (leaves +-X ramps open)
		for (double S : {-1., 1.})
		{
			PadBox(ERuinMat::Ivory, {0., S * 14.8, -3.35}, {26.4, 2.2, 6.1}, true);
			PadBox(ERuinMat::Basalt, {0., S * 15.8, -4.1}, {24.0, 1.4, 4.6}, false);
		}

		// 2. Walkable axial access ramps (solid collision, smooth entry from Hall +X and Boss/Gate -X)
		// +X Ramp (toward Hall): X=+14..+30 m, drops Z=0..-2.2 m (~7.8 deg slope into rising meadow)
		{
			const FVector Start(14.0, 0., 0.), End(30.0, 0., -2.2);
			const FVector Run = End - Start;
			const FQuat Slope = FRotationMatrix::MakeFromXY(Run, FVector::RightVector).ToQuat();
			const FVector Mid = (Start + End) * 0.5 - Slope.GetUpVector() * 1.1;
			Emit(ERuinMat::Ivory, (PadOriginM + Mid) * HullScale * 100.0,
				FVector(Run.Size(), 12.0, 2.2) * HullScale * 100.0, Slope, true);
			for (double S : {-1., 1.})
			{
				const FVector Curb = (Start + End) * 0.5 + FVector(0., S * 6.25, 0.28);
				Emit(ERuinMat::Basalt, (PadOriginM + Curb) * HullScale * 100.0,
					FVector(Run.Size() * 0.94, 0.7, 0.9) * HullScale * 100.0, Slope, false);
			}
		}
		// -X Ramp (toward Boss & Oasis Gate): X=-14..-38 m, drops Z=0..-6.2 m (~14.5 deg slope into lower meadow)
		{
			const FVector Start(-14.0, 0., 0.), End(-38.0, 0., -6.2);
			const FVector Run = End - Start;
			const FQuat Slope = FRotationMatrix::MakeFromXY(Run, -FVector::RightVector).ToQuat();
			const FVector Mid = (Start + End) * 0.5 - Slope.GetUpVector() * 1.1;
			Emit(ERuinMat::Ivory, (PadOriginM + Mid) * HullScale * 100.0,
				FVector(Run.Size(), 12.0, 2.2) * HullScale * 100.0, Slope, true);
			for (double S : {-1., 1.})
			{
				const FVector Curb = (Start + End) * 0.5 + FVector(0., S * 6.25, 0.28);
				Emit(ERuinMat::Basalt, (PadOriginM + Curb) * HullScale * 100.0,
					FVector(Run.Size() * 0.94, 0.7, 0.9) * HullScale * 100.0, Slope, false);
			}
		}

		// 3. Flush runway & Skiff bay markings (Gold inlays + weathered partial Amber guide strips pointing -X)
		// Central -X runway line (segmented/weathered)
		PadBox(ERuinMat::Gold, { 9.2, 0., 0.02}, {4.2, 0.36, 0.04});
		PadBox(ERuinMat::Gold, {-9.2, 0., 0.02}, {4.2, 0.36, 0.04});
		// Forward alignment chevrons pointing -X toward Boss & Gate
		for (double CX : {-10.8, -7.8, 10.2})
		{
			for (double S : {-1., 1.})
			{
				PadBox(ERuinMat::Gold, {CX, S * 1.55, 0.02}, {2.6, 0.34, 0.04}, false, FRotator(0., S * 38., 0.));
			}
		}
		// Octagonal/square Skiff parking frame (16 m x 16 m, with intentional weathered missing segments)
		PadBox(ERuinMat::Gold, { 0.,  8.2, 0.02}, {13.6, 0.32, 0.04});
		PadBox(ERuinMat::Gold, { 1.4, -8.2, 0.02}, {10.4, 0.32, 0.04}); // broken gap near -X/-Y corner
		PadBox(ERuinMat::Gold, { 8.2,  0., 0.02}, {0.32, 11.2, 0.04});
		PadBox(ERuinMat::Gold, {-8.2,  1.2, 0.02}, {0.32,  9.0, 0.04});
		// Corner tie-down bollards (outside Skiff 11.1m wingspan & 8.8m length)
		for (double SX : {-1., 1.})
		{
			for (double SY : {-1., 1.})
			{
				PadBox(ERuinMat::Ivory, {SX * 11.8, SY * 11.8, 0.28}, {1.3, 1.3, 0.56});
				// 3 intact dim Amber corner beacons, 1 dead/shattered (-X, -Y)
				if (!(SX < 0. && SY < 0.))
				{
					PadBox(ERuinMat::Amber, {SX * 11.8, SY * 11.8, 0.59}, {0.72, 0.16, 0.06});
				}
			}
		}

		// 4. Weathered fractured outer slabs & sunken rubble (non-solid decor, grass grows through cracks)
		PadBox(ERuinMat::Ivory, { 16.5,  13.2, -1.65}, {6.4, 5.2, 2.2}, false, FRotator( 7.5,  11., -9.0));
		PadBox(ERuinMat::Ivory, { 17.8, -12.8, -1.45}, {5.6, 4.8, 2.0}, false, FRotator(-6.0, -14.,  8.5));
		PadBox(ERuinMat::Ivory, {-16.8,  13.8, -2.55}, {6.8, 5.4, 2.4}, false, FRotator(-11.,  -8., 10.5));
		PadBox(ERuinMat::Ivory, {-17.4, -13.6, -2.85}, {5.8, 4.6, 2.2}, false, FRotator( 13.,  16.,-12.0));
		PadBox(ERuinMat::Basalt, {-13.5, -16.8, -2.2}, {7.2, 2.8, 1.8}, false, FRotator(-8.0,  22., -6.5));
		PadBox(ERuinMat::Ivory,  { 11.0,  17.4, -1.9}, {6.5, 3.2, 1.6}, false, FRotator( 6.0, -19.,  7.0));

		// 5. Broken blast-deflector parapet walls along +-Y flanks (strictly at |Y| >= 15.2m, clear of Skiff)
		// +Y flank (Left side facing -X): two stepped concrete blast walls with central collapse gap
		PadBox(ERuinMat::Ivory,  {  7.8,  15.3, 1.45}, {7.4, 1.15, 2.9});
		PadBox(ERuinMat::Basalt, {  7.8,  15.3, 2.95}, {7.6, 1.35, 0.32});
		PadBox(ERuinMat::Ivory,  { -8.4,  15.3, 1.15}, {6.2, 1.15, 2.3}, false, FRotator(0., 0., -3.5));
		// -Y flank (Right side): shorter shattered wall & toppled block
		PadBox(ERuinMat::Ivory,  {  8.6, -15.3, 1.10}, {5.8, 1.15, 2.2}, false, FRotator(0., 0.,  4.5));
		PadBox(ERuinMat::Ivory,  { -6.5, -15.9, 0.55}, {4.8, 1.25, 1.5}, false, FRotator(14., -12., 28.));

		// 6. Left Flank (+Y): Weathered Brutalist Flight Control Pylon (~16.5 m tall)
		{
			const double PX = 2.0, PY = 18.2;
			PadBox(ERuinMat::Basalt, {PX, PY, -1.8}, {5.8, 5.4, 6.2});
			PadBox(ERuinMat::Ivory,  {PX, PY,  4.8}, {4.4, 3.8, 11.2});
			PadBox(ERuinMat::Basalt, {PX, PY, 12.2}, {3.2, 2.8,  5.2});
			// Stepped fractal ribs & gold horizontal collar bands
			PadBox(ERuinMat::Gold,   {PX, PY,  6.4}, {4.65, 4.05, 0.28});
			PadBox(ERuinMat::Gold,   {PX, PY, 10.6}, {3.55, 3.15, 0.24});
			PadBox(ERuinMat::Ivory,  {PX - 1.6, PY - 0.6, 13.6}, {4.2, 1.4, 1.1}, false, FRotator(6., -4., -8.)); // bent broken radar arm
			PadBox(ERuinMat::Ivory,  {PX + 1.8, PY,  8.4}, {1.6, 4.6, 6.8});
			// Vertical dim amber beacon facing the pad
			PadBox(ERuinMat::Amber,  {PX, PY - 1.96, 8.8}, {0.28, 0.14, 5.4});
		}

		// 7. Right Flank (-Y): Snapped Twin Pylon Stump (~7.5 m) + Fallen Slab in Meadow
		{
			const double PX = -2.0, PY = -18.2;
			PadBox(ERuinMat::Basalt, {PX, PY, -2.0}, {5.6, 5.2, 6.0});
			PadBox(ERuinMat::Ivory,  {PX, PY,  2.8}, {4.2, 3.6, 6.2}, false, FRotator(-2., 0., 3.5));
			PadBox(ERuinMat::Basalt, {PX + 0.6, PY, 6.2}, {2.4, 2.2, 2.1}, false, FRotator(-11., 8., 14.)); // jagged snapped crown
			PadBox(ERuinMat::Gold,   {PX, PY,  4.4}, {4.4, 3.8, 0.26}, false, FRotator(-2., 0., 3.5));
			// Collapsed upper tower section resting obliquely in the outer grass
			PadBox(ERuinMat::Ivory,  {PX - 4.8, PY - 5.4, -1.6}, {8.2, 3.2, 2.8}, false, FRotator(16., -28., 22.));
			PadBox(ERuinMat::Basalt, {PX - 8.4, PY - 7.2, -2.6}, {3.6, 2.6, 1.9}, false, FRotator(21., -18., -15.));
		}
	}

	/** Emit a lightweight simplified Gate or Spire silhouette (used for Editor transient preview). */
	template <typename EmitFn>
	void EmitSimpleGatePreview(const FGateSpec& G, const FVector& HullScale, EmitFn&& Emit)
	{
		auto GroundM = [](int32 Strip, FVector2D Site)
		{
			FVector P, N;
			UOrbitalMeadowStreamer::SampleSurfaceStatic(Strip, Site.X, Site.Y, P, N);
			return P * 0.01;
		};
		auto Inward = [](FVector P) { return FVector(0., -P.Y, -P.Z).GetSafeNormal(); };
		const FVector X = FVector::ForwardVector, Y = FVector::RightVector, Z = FVector::UpVector;

		const FVector L = GroundM(G.Strip, G.A), R = GroundM(G.Strip, G.B);
		const FVector Mid = (L + R) * 0.5;
		const double Half = (R - L).Size() * 0.5;
		const FTransform Frame(
			FRotationMatrix::MakeFromXZ(R - L, Inward(Mid)).ToQuat() * FQuat(X, FMath::DegreesToRadians(G.RollDeg)),
			Mid * HullScale * 100.0,
			HullScale);

		auto Block = [&](ERuinMat Mat, FVector CenterM, FVector SizeM, FQuat Q = FQuat::Identity)
		{
			const FTransform T = FTransform(Q, CenterM * 100.0, FVector::OneVector) * Frame;
			Emit(Mat, T.GetLocation(), SizeM * HullScale * 100.0, T.GetRotation(), false);
		};

		const double W = G.Width;
		for (double S : {-1., 1.})
		{
			const bool bRuin = G.bBroken && S > 0.;
			const double Top = bRuin ? G.Height * 0.58 : G.Height;
			// Plinth + Pier shaft + Gold collar
			Block(ERuinMat::Basalt, {S * Half, 0., 4.0}, {W * 1.35, W * 1.35, 13.0});
			Block(ERuinMat::Ivory,  {S * Half, 0., (Top + 5.0) * 0.5}, {W, W, Top - 5.0});
			Block(ERuinMat::Gold,   {S * Half, 0., 8.1}, {W * 1.07, W * 1.07, 0.35});
			// Lintel head
			const double Reach = G.bBroken ? Half * (bRuin ? 0.42 : 1.13) : Half;
			const FVector Head(S * (Half - Reach * 0.5 + 0.38 * W), 0., Top);
			const double Width = Reach + W * 0.76;
			Block(ERuinMat::Ivory,  Head, {Width, W * 1.24, W * 1.12});
			Block(ERuinMat::Basalt, Head + Z * (0.64 * W), {Width, W, W * 0.17});
			Block(ERuinMat::Gold,   Head - Z * (0.58 * W), {Width, W * 0.82, W * 0.06});
		}
	}

	template <typename EmitFn>
	void EmitSimpleSpirePreview(const FSpireSpec& Sp, const FVector& HullScale, EmitFn&& Emit)
	{
		FVector P, N;
		UOrbitalMeadowStreamer::SampleSurfaceStatic(Sp.Strip, Sp.Site.X, Sp.Site.Y, P, N);
		const FVector PM = P * 0.01;
		const FVector Up(0., -PM.Y, -PM.Z);
		const FTransform Frame(
			FRotationMatrix::MakeFromZX(Up.GetSafeNormal(), FVector::ForwardVector).ToQuat()
				* FQuat(FVector::UpVector, FMath::DegreesToRadians(Sp.YawDeg)),
			PM * HullScale * 100.0,
			HullScale);

		auto Block = [&](ERuinMat Mat, FVector CenterM, FVector SizeM)
		{
			const FTransform T = FTransform(FQuat::Identity, CenterM * 100.0, FVector::OneVector) * Frame;
			Emit(Mat, T.GetLocation(), SizeM * HullScale * 100.0, T.GetRotation(), false);
		};

		const double H = Sp.Height, W = Sp.Width;
		Block(ERuinMat::Basalt, {0., 0., 4.0}, {W * 1.35, W * 1.35, 13.0});
		Block(ERuinMat::Basalt, {0., 0., (H + 5.0) * 0.5}, {W, W, H - 5.0});
		Block(ERuinMat::Gold,   {0., 0., 8.1}, {W * 1.07, W * 1.07, 0.35});
		for (double S : {-1., 1.})
		{
			double U = 0., Top = H, Width = W;
			for (int32 I = 0; I < 3; ++I)
			{
				const double Parent = Width;
				Width *= 0.64;
				U += S * (Parent + Width) * 0.49;
				Top *= S > 0. ? 0.84 : 0.73;
				const double L = Top * 0.63;
				Block(ERuinMat::Ivory, {U, 0., Top - L * 0.5}, {Width, Width, L});
				Block(ERuinMat::Gold,  {U, 0., Top}, {Width * 1.03, Width * 1.03, Width * 0.1});
				Block(ERuinMat::Ivory, {U, 0., Top + Width * 0.47}, {Width * 0.61, Width * 0.65, Width * 0.84});
			}
		}
		Block(ERuinMat::Ivory, {0., 0., H + W * 0.23}, {W * 0.73, W * 0.73, W * 0.46});
		Block(ERuinMat::Amber, {0., 0., H + W * 0.50}, {W * 0.29, W * 0.29, W * 0.09});
	}
}

namespace OrbitalOasisLayout
{
	bool IsInsideLandingPadSolidMeters(double XMeters, double YMeters)
	{
		const double AbsX = FMath::Abs(XMeters);
		const double AbsY = FMath::Abs(YMeters);
		// Intact core concrete apron (28 m x 28 m)
		if (AbsX <= LandingPadCoreHalfM + 0.4 && AbsY <= LandingPadCoreHalfM + 0.4)
		{
			return true;
		}
		// Walkable +X ramp (toward Hall) and -X ramp (toward Boss/Gate)
		if (AbsY <= 6.3 && ((XMeters >= LandingPadCoreHalfM && XMeters <= 29.0)
			|| (XMeters <= -LandingPadCoreHalfM && XMeters >= -36.0)))
		{
			return true;
		}
		return false;
	}

	bool IsClearOfOasisBuildings(
		int32 Strip,
		double XMeters,
		double YMeters,
		double ExtraMarginMeters,
		const AOrbitalOasisHall* HallOverride)
	{
		if (Strip < 0 || Strip >= NumStrips || FMath::Abs(XMeters) > 740.0 || FMath::Abs(YMeters) > 180.0)
		{
			return false;
		}
		const double M = FMath::Max(0.0, ExtraMarginMeters);
		const FVector2D P(XMeters, YMeters);

		// Oasis Hall (check across all strips when live transform is provided; InClearing rejects other strips via |Local.Z| > 4000).
		if (HallOverride && HallOverride->GetRootComponent())
		{
			FVector PosCm, InwardN;
			UOrbitalMeadowStreamer::SampleSurfaceStatic(Strip, XMeters, YMeters, PosCm, InwardN);
			const FTransform Deck = HallOverride->GetRootComponent()->GetRelativeTransform();
			if (HallOverride->Shape.InClearing(Deck.InverseTransformPosition(PosCm), (14.0 + M) * 100.0))
			{
				return false;
			}
		}
		else if (Strip == 0)
		{
			if (XMeters >= 490.0 - M && XMeters <= 680.0 + M && FMath::Abs(YMeters) <= 80.0 + M)
			{
				return false;
			}
		}

		// Strip 0 central landmarks: Ruined Landing Pad (+ Skiff/ramps/pylons) & Orrery Boss (+ broken ring).
		if (Strip == 0)
		{
			if (P.Length() < 48.0 + M)
			{
				return false;
			}
			if (XMeters >= -52.0 - M && XMeters <= 44.0 + M && FMath::Abs(YMeters) <= 36.0 + M)
			{
				return false;
			}
			if (FVector2D::Distance(P, FVector2D(-600.0, 0.0)) < 72.0 + M)
			{
				return false;
			}
			if (XMeters >= -710.0 - M && XMeters <= -490.0 + M && FMath::Abs(YMeters) <= 55.0 + M)
			{
				return false;
			}
		}

		auto CheckGate = [&](const FGateSpec& G) -> bool
		{
			if (G.Strip != Strip) return true;
			const double RollClear = FMath::Abs(FMath::Sin(FMath::DegreesToRadians(G.RollDeg))) * 40.0;
			const double PierRad = G.Width * 1.4 + 16.0 + M;
			const double SpanRad = G.Width * 1.2 + 16.0 + RollClear + M;
			if (FVector2D::Distance(P, G.A) < PierRad
				|| FVector2D::Distance(P, G.B) < PierRad
				|| DistPointToSegment2D(P, G.A, G.B) < SpanRad)
			{
				return false;
			}
			return true;
		};
		for (const FGateSpec& G : GStrip0Gates)
		{
			if (!CheckGate(G)) return false;
		}
		for (const FGateSpec& G : GOuterStripGates)
		{
			if (!CheckGate(G)) return false;
		}

		auto CheckSpire = [&](const FSpireSpec& Sp) -> bool
		{
			if (Sp.Strip != Strip) return true;
			const double SpireRad = Sp.Width * 2.2 + 12.0 + M;
			return FVector2D::Distance(P, Sp.Site) >= SpireRad;
		};
		for (const FSpireSpec& Sp : GStrip0Spires)
		{
			if (!CheckSpire(Sp)) return false;
		}
		for (const FSpireSpec& Sp : GOuterStripSpires)
		{
			if (!CheckSpire(Sp)) return false;
		}

		const double GalleryRad = 28.0 + M;
		for (const FGallerySpec& Gal : GGalleries)
		{
			if (Gal.Strip != Strip) continue;
			for (int32 K = 0; K + 1 < Gal.Sites.Num(); ++K)
			{
				if (DistPointToSegment2D(P, Gal.Sites[K], Gal.Sites[K + 1]) < GalleryRad)
				{
					return false;
				}
			}
		}

		return true;
	}

	void BuildOasisRuinsPreview(
		AActor* Owner,
		USceneComponent* Parent,
		const FOasisMaterials& Mats,
		UMaterialInstanceDynamic* GlowMID,
		TArray<TObjectPtr<USceneComponent>>& OutComponents)
	{
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		if (!Owner || !Parent || !Cube) return;

		constexpr int32 MatCount = static_cast<int32>(ERuinMat::Count);
		TArray<FTransform> Parts[MatCount];
		auto Emit = [&](ERuinMat Mat, const FVector& CenterCm, const FVector& SizeCm, const FQuat& Rot, bool /*bSolid*/)
		{
			Parts[static_cast<int32>(Mat)].Emplace(Rot, CenterCm, SizeCm * 0.01);
		};

		EmitRuinedLandingPad(FVector::OneVector, Emit);
		for (const FGateSpec& G : GStrip0Gates)
		{
			EmitSimpleGatePreview(G, FVector::OneVector, Emit);
		}
		for (const FSpireSpec& Sp : GStrip0Spires)
		{
			EmitSimpleSpirePreview(Sp, FVector::OneVector, Emit);
		}

		UMaterialInterface* GlowMat = GlowMID ? static_cast<UMaterialInterface*>(GlowMID) : Mats.GlowBase;
		UMaterialInterface* Finishes[MatCount] = { Mats.Ivory, Mats.Basalt, Mats.Gold, GlowMat };
		const EObjectFlags PreviewFlags = RF_Transient | RF_DuplicateTransient | RF_TextExportTransient;
		for (int32 I = 0; I < MatCount; ++I)
		{
			if (Parts[I].IsEmpty() || !Finishes[I]) continue;
			auto* Batch = NewObject<UOrbitalLocalISM>(Owner, NAME_None, PreviewFlags);
			Batch->bIsEditorOnly = true;
			Batch->SetupAttachment(Parent);
			Batch->SetMobility(EComponentMobility::Movable);
			Batch->SetStaticMesh(Cube);
			Batch->SetMaterial(0, Finishes[I]);
			Batch->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
			Batch->SetGenerateOverlapEvents(false);
			Batch->SetCanEverAffectNavigation(false);
			Batch->SetHiddenInGame(true);
			Batch->SetCastShadow(I != static_cast<int32>(ERuinMat::Amber));
			if (I == static_cast<int32>(ERuinMat::Amber))
			{
				Batch->SetAffectDistanceFieldLighting(false);
				Batch->SetVisibleInRayTracing(false);
			}
			Batch->AddInstances(Parts[I], false, false, false);
			Batch->RegisterComponent();
			OutComponents.Add(Batch);
		}
	}
}

// Sites are in metres on each unrolled strip, in the clearings of PCG_Oasis.
// Construct in hull space so no world position, orbit phase or gameplay seed enters the layout.
void FOrbitalBuilder::BuildOasisRuins(const UOrbitalMeadowStreamer& Meadow, FVector HullScale)
{
	TGuardValue<FTransform> RestoreFrame(Frame, FTransform::Identity);
	FRandomStream Stone(0x0A515);
	const FVector X = FVector::ForwardVector, Y = FVector::RightVector, Z = FVector::UpVector;
	auto Ground = [&](int32 Strip, FVector2D Site)
	{
		FVector P, Normal;
		Meadow.SampleSurface(Strip, Site.X, Site.Y, P, Normal);
		return P * .01;
	};
	auto Inward = [](FVector P) { return FVector(0., -P.Y, -P.Z).GetSafeNormal(); };
	auto Place = [&](FVector P, FQuat Q)
	{
		Frame = FTransform(Q, P * HullScale * 100., HullScale);
	};
	auto Block = [&](EFinish Finish, FVector Center, FVector Size, bool bSolid = false, FQuat Q = FQuat::Identity)
	{
		Box(Finish, Center * 100., Size * 100., bSolid, Q);
	};

	// Central Main Greenway landmark (0, 0): Ruined Brutalist Landing Pad where the player's Skiff sits facing -X.
	{
		Frame = FTransform::Identity;
		EmitRuinedLandingPad(HullScale, [&](ERuinMat Mat, const FVector& CenterCm, const FVector& SizeCm, const FQuat& Rot, bool bSolid)
		{
			const EFinish Finish = (Mat == ERuinMat::Ivory) ? Ivory
				: (Mat == ERuinMat::Basalt) ? Basalt
				: (Mat == ERuinMat::Gold) ? Gold
				: Amber;
			Box(Finish, CenterCm, SizeCm, bSolid, Rot);
		});
	}

	// Recessed dark spine, a pair of stepped stone leaves and a narrow metal joint.
	// Only the continuous structural cores block movement. All relief shares the parent finish.
	auto Pier = [&](double U, double H, double W, EFinish Finish)
	{
		const FVector Base = X * U;
		// Keep plinths radial even under a fallen frame. The outer skin is only
		// five metres below the nominal ground, so don't bury the tilted corners.
		const FVector P = Frame.TransformPosition(Base * 100.) / HullScale.ComponentMax(FVector(0.001));
		const FVector LocalUp = Frame.GetRotation().UnrotateVector(Inward(P));
		const FQuat Plinth = FRotationMatrix::MakeFromZX(LocalUp, X).ToQuat();
		Block(Basalt, Base + LocalUp * 4., {W * 1.35, W * 1.35, 13.}, true, Plinth);
		const double Start = LocalUp.Z < .6 ? 9. : 5.;
		Block(Finish, Base + Z * ((H + Start) * .5), {W, W, H - Start}, true);
		Block(Gold, Base + Z * 8.1, {W * 1.07, W * 1.07, .35});
		for (double S : {-1., 1.})
		{
			const FVector Face = Base + S * Y * (W * .5);
			const double L = H - 11.;
			Block(Basalt, Face + Z * (9. + L * .5), {W * .29, .34, L});
			Block(Gold, Face + S * Y * .22 + Z * (9. + L * .43), {W * .063, .16, L * .86});
			for (double Side : {-1., 1.})
			{
				const FVector Rib = Face + X * (Side * W * .32);
				PanelFlutes(Finish, (Rib + Z * (9. + L * .5)) * 100., S * Y, Z,
					W * 31., L * 100., W * 20., 3800., Stone);
			}
			PanelFace(Finish, (Base + S * X * (.5 * W) + Z * 11.) * 100., S * X, Z,
				-W * 44., 0., W * 88., FMath::Min(1700., (H - 12.) * 100.), 85., 810., Stone);
		}
	};

	// Two surveyed footings define the chord, including the drop between different slopes.
	// The entire surround rolls about that chord, including the soffit and the split lintel.
	auto Gate = [&](int32 Strip, FVector2D A, FVector2D B, double H, double W, double Roll, bool bBroken)
	{
		const FVector L = Ground(Strip, A), R = Ground(Strip, B);
		const FVector Mid = (L + R) * .5;
		const double Half = (R - L).Size() * .5;
		Place(Mid, FRotationMatrix::MakeFromXZ(R - L, Inward(Mid)).ToQuat()
			* FQuat(X, FMath::DegreesToRadians(Roll)));
		for (double S : {-1., 1.})
		{
			const bool bRuin = bBroken && S > 0.;
			const double Top = bRuin ? H * .58 : H;
			Pier(S * Half, Top, W, Ivory);
			const double Reach = bBroken ? Half * (bRuin ? .42 : 1.13) : Half;
			const FVector Head(S * (Half - Reach * .5 + .38 * W), 0., Top);
			const double Width = Reach + W * .76;
			Block(Ivory, Head, {Width, W * 1.24, W * 1.12}, true);
			Block(Basalt, Head + Z * (.64 * W), {Width, W, W * .17});
			Block(Gold, Head - Z * (.58 * W), {Width, W * .82, W * .06});
			for (double Face : {-1., 1.})
			{
				PanelFace(Ivory, (Head + Face * Y * (.62 * W)) * 100., Face * Y, Z,
					-Width * 49., -W * 48., Width * 98., W * 96., W * 17., 2650., Stone);
			}
			// Nested reveal follows the opening, diminishing toward the missing keystone.
			for (int32 I = 0; I < 3; ++I)
			{
				const double Rib = W * (.16 - .035 * I);
				const double Run = Reach * (.79 - I * .18);
				Block(Ivory, {S * (Half - Run * .5), 0., Top - W * (.65 + I * .135)},
					{Run, W * (.69 - I * .17), Rib});
				if (bBroken)
				{
					const double Tooth = W * (.94 - I * .25);
					Block(Basalt, {S * (Half - Reach - Tooth * .45), 0., Top + W * (.32 - I * .3)},
						{Tooth, W * .64, W * .17});
				}
			}
		}
	};

	// Main Greenway (Strip 0): monumental gates evenly positioned between Hall (+600m), Pad (0m), and Boss (-600m).
	for (const FGateSpec& G : GStrip0Gates)
	{
		Gate(G.Strip, G.A, G.B, G.Height, G.Width, G.RollDeg, G.bBroken);
	}
	// Right Greenway (Strip 1) & Left Greenway (Strip 2) monumental gates
	Gate(GOuterStripGates[0].Strip, GOuterStripGates[0].A, GOuterStripGates[0].B, GOuterStripGates[0].Height, GOuterStripGates[0].Width, GOuterStripGates[0].RollDeg, GOuterStripGates[0].bBroken);
	Kit(Tetra, {0., 0., 10200.}, FVector(56.), FRotator(0., 23., 0.).Quaternion());
	Gate(GOuterStripGates[1].Strip, GOuterStripGates[1].A, GOuterStripGates[1].B, GOuterStripGates[1].Height, GOuterStripGates[1].Width, GOuterStripGates[1].RollDeg, GOuterStripGates[1].bBroken);

	// Broken orrery centered on the Y=0 central axis at -600m (symmetrical with Hall at +600m).
	FTransform EyeT;
	FVector EyeInward;
	OrbitalOasisLayout::ComputeOrreryPose(FVector::OneVector, EyeT, EyeInward);
	Place(EyeT.GetLocation() * 0.01, EyeT.GetRotation());
	constexpr double Radius = OrbitalOasisLayout::OrreryRingRadiusM;
	constexpr int32 Sectors = 48;
	const double Arc = UE_TWO_PI / Sectors;
	for (int32 I = 0; I < Sectors; ++I)
	{
		if ((I >= 6 && I <= 10) || (I >= 26 && I <= 28) || I == 39) continue;
		const FQuat Q(Y, I * Arc);
		const FVector N = Q.RotateVector(Z);
		const double Span = 2. * Radius * FMath::Tan(Arc * .5);
		Block(Basalt, N * Radius, {Span, 8., 6.}, false, Q);
		Block(Gold, N * (Radius - 3.7), {Span * .95, 5., 1.45}, false, Q);
		if (I % 3 == 0)
		{
			const double L = I % 12 == 0 ? 18. : 7.;
			Block(Ivory, N * (Radius + L * .5), {5., 10., L}, false, Q);
			Block(Amber, N * (Radius - 5.), {1.4, 5.2, 1.4}, false, Q);
		}
	}

	// Stepped, branching organ pipes. Each smaller pair grows out of the shoulder
	// of the previous tier. Keep a single collision spine down to the grass.
	auto Spire = [&](int32 Strip, FVector2D Site, double H, double W, double Yaw)
	{
		const FVector P = Ground(Strip, Site);
		Place(P, FRotationMatrix::MakeFromZX(Inward(P), X).ToQuat() * FQuat(Z, FMath::DegreesToRadians(Yaw)));
		Pier(0., H, W, Basalt);
		for (double S : {-1., 1.})
		{
			double U = 0., Top = H, Width = W;
			for (int32 I = 0; I < 3; ++I)
			{
				const double Parent = Width;
				Width *= .64;
				U += S * (Parent + Width) * .49;
				Top *= S > 0. ? .84 : .73;
				const double L = Top * .63;
				Block(Ivory, {U, 0., Top - L * .5}, {Width, Width, L});
				Block(Gold, {U, 0., Top}, {Width * 1.03, Width * 1.03, Width * .1});
				Block(Ivory, {U, 0., Top + Width * .47}, {Width * .61, Width * .65, Width * .84});
			}
		}
		Block(Ivory, {0., 0., H + W * .23}, {W * .73, W * .73, W * .46});
		Block(Amber, {0., 0., H + W * .5}, {W * .29, W * .29, W * .09});
	};

	// Main Greenway (Strip 0) evenly-spaced flanking & sentinel spires
	for (const FSpireSpec& Sp : GStrip0Spires)
	{
		Spire(Sp.Strip, Sp.Site, Sp.Height, Sp.Width, Sp.YawDeg);
	}

	// Left Greenway (Strip 2) & Right Greenway (Strip 1) spires
	for (const FSpireSpec& Sp : GOuterStripSpires)
	{
		Spire(Sp.Strip, Sp.Site, Sp.Height, Sp.Width, Sp.YawDeg);
	}

	// A hanging gallery follows the cylinder chord by chord. Broken decks end in
	// exposed ribs over the forest, preserving an open sky between monuments.
	auto Gallery = [&](int32 Strip, TArrayView<const FVector2D> Sites, double H)
	{
		FVector Last = FVector::ZeroVector;
		int32 Index = 0;
		for (FVector2D Site : Sites)
		{
			const FVector P = Ground(Strip, Site);
			const FVector Up = Inward(P);
			Place(P, FRotationMatrix::MakeFromZX(Up, X).ToQuat());
			Pier(0., H, 12., Ivory);
			const FVector End = P + H * Up;
			if (Index > 0)
			{
				const double Span = (End - Last).Size();
				Place(Last, FRotationMatrix::MakeFromXZ(End - Last, Inward(Last + End)).ToQuat());
				const double Run = Index == 2 ? Span * .46 : Span;
				Block(Basalt, {Run * .5, 0., 0.}, {Run, 16., 9.}, true);
				Block(Ivory, {Run * .5, 0., 5.}, {Run + 3., 19., 2.});
				for (double S : {-1., 1.})
				{
					Block(Gold, {Run * .5, S * 8., 2.}, {Run, .6, .85});
					for (int32 I = 0; I < 5; ++I)
					{
						const double Drop = (5 - I) * H * .063;
						Block(Ivory, {Run * (.1 + I * .18), S * 7., -Drop * .5}, {3.2, 4., Drop + 6.});
					}
				}
			}
			Last = End;
			++Index;
		}
	};
	for (const FGallerySpec& Gal : GGalleries)
	{
		Gallery(Gal.Strip, Gal.Sites, Gal.Height);
	}
}
