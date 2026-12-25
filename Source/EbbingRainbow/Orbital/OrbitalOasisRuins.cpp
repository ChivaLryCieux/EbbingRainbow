#include "Orbital/OrbitalBuilder.h"
#include "Orbital/OrbitalMeadowStreamer.h"
#include "Orbital/OrbitalOasisGameplay.h"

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

	// Recessed dark spine, a pair of stepped stone leaves and a narrow metal joint.
	// Only the continuous structural cores block movement. All relief shares the parent finish.
	auto Pier = [&](double U, double H, double W, EFinish Finish)
	{
		const FVector Base = X * U;
		// Keep plinths radial even under a fallen frame. The outer skin is only
		// five metres below the nominal ground, so don't bury the tilted corners.
		const FVector P = Frame.TransformPosition(Base * 100.) / HullScale;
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

	// Symmetrical monumental gateway framing the central-axis Orrery Boss and -X cylinder gate from the Hall.
	Gate(0, {290., -92.}, {290., 92.}, 174., 15., 0., false);
	Gate(0, {-432., 135.}, {-298., 171.}, 113., 17., -68., true);
	Gate(1, {269., 8.}, {394., -38.}, 171., 17., 32., false);
	Kit(Tetra, {0., 0., 10200.}, FVector(56.), FRotator(0., 23., 0.).Quaternion());
	Gate(2, {-426., 29.}, {-221., -2.}, 139., 21., -23., true);

	// Broken orrery centered on the Y=0 central axis facing the Hall doorway and -X cylinder gate.
	// Four separated corner tetrahedra preserve the triangular void at its centre even at a kilometre.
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
	// The 4 corner tetrahedra and central fractal core are owned by AOrbitalOasisBoss
	// so they animate, glow, lift, and fire lasers without duplicating static instances.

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

	// Symmetrical sentinel spires flanking the central-axis Orrery Boss.
	Spire(0, {-170., -148.}, 78., 12., 0.);
	Spire(0, {-170.,  148.}, 78., 12., 0.);

	// Procession beneath the orrery, then a much lower echo across the landing strip.
	Spire(2, {137., -103.}, 52., 11., 21.);
	Spire(2, {199., 11.}, 98., 15., -34.);
	Spire(2, {294., -40.}, 57., 13., 15.);
	Spire(2, {418., -139.}, 126., 16., -25.);
	Spire(2, {694., -37.}, 74., 12., 36.);
	Spire(0, {233., 121.}, 42., 9., 59.);
	Spire(0, {337., 193.}, 72., 13., -15.);
	Spire(0, {-687., 171.}, 86., 15., -36.);
	Spire(1, {68., -133.}, 68., 12., 13.);
	Spire(1, {-735., 150.}, 89., 14., 23.);

	// A hanging gallery follows the cylinder chord by chord. Broken decks end in
	// exposed ribs over the forest, preserving an open sky between monuments.
	auto Gallery = [&](int32 Strip, std::initializer_list<FVector2D> Sites, double H)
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
	Gallery(1, {{-492., -70.}, {-357., 53.}, {-289., 107.}, {-215., 74.}, {-117., 155.}, {-55., 152.}}, 73.);
	Gallery(1, {{647., -110.}, {707., -137.}, {745., -2.}}, 51.);
	Gallery(2, {{-713., 52.}, {-689., 176.}}, 58.);
	Gallery(0, {{626., 129.}, {735., -115.}}, 69.);
}
