#include "Sanctum/Architecture/SanctumBuilder.h"

#include "Engine/StaticMesh.h"

namespace ER::Sanctum
{
namespace
{
	// U and V run along the face. Positive local Z always points out of the
	// supporting solid, including on the underside of a ceiling or a tilted ruin.
	struct FPanelField
	{
		FSanctumBuilder& Builder;
		FVector Origin;
		FQuat Rotation;
		UMaterialInterface* Material;
		EFinish Shell = Count;
		FRandomStream Random;
		FVector2D Phase;
		double MaxDepth;
		double Span;

		FPanelField(FSanctumBuilder& B, FVector P, FQuat Q, UMaterialInterface* M, int32 Seed, double Depth, double Size)
			: Builder(B), Origin(P), Rotation(Q), Material(M), Random(Seed), MaxDepth(Depth), Span(Size)
		{
			Phase.X = Random.FRandRange(-90.f, 90.f);
			Phase.Y = Random.FRandRange(-90.f, 90.f);
		}

		FPanelField(FSanctumBuilder& B, FVector P, FQuat Q, EFinish Host, int32 Seed, double Depth, double Size)
			: FPanelField(B, P, Q, B.Mat[Host], Seed, Depth, Size)
		{
			if (Host == WallPanel || Host == CeilingPanel) Shell = Host;
		}

		TArray<FTransform>& Batch(EPanelLayer Layer)
		{
			return Builder.PanelParts[int32(Layer)].FindOrAdd(Material);
		}

		void Plate(TArray<FTransform>& Out, double U, double V, double W, double H, double Base, double Top)
		{
			// Sink the back slightly into its parent. A narrow reveal between
			// siblings shows the original continuous shell, never the void.
			Base -= .6;
			const FVector P = Origin + Rotation.RotateVector({U, V, (Base + Top) * .5});
			Out.Emplace(Rotation, P, FVector(W, H, Top - Base) * .01);
		}

		// X runs across the ribs, Y along them. Signed axes mirror the whole
		// family together. Every child footprint fits on its own parent.
		void Branch(FVector2D Corner, FVector2D Across, FVector2D Along, double W, double H,
			double Z, double Rise, int32 Levels, bool bFine)
		{
			auto& Mass = Batch(EPanelLayer::Mass);
			auto& Face = Batch(EPanelLayer::Relief);
			const bool bHorizontal = Across.Y != 0;
			auto Block = [&](TArray<FTransform>& Out, double X, double Y, double A, double B, double Base, double Top)
			{
				const FVector2D Center = Corner + Across * (X + A * .5) + Along * (Y + B * .5);
				Plate(Out, Center.X, Center.Y, bHorizontal ? B : A, bHorizontal ? A : B, Base, Top);
			};

			// A long spine and a shorter counterweight on the opposite edge
			// establish two separate masses before the smaller cuts appear.
			const double Wide = W * Random.FRandRange(.44f, .61f);
			const double Long = H * Random.FRandRange(.64f, .94f);
			const double Rear = W - Wide - FMath::Min(W * .07, 6.);
			const double Short = H * Random.FRandRange(.31f, .65f);
			const double Offset = Random.FRand() < .33f ? H * .07 : H - Short;
			const double Top = Z + Rise * .52;
			const double Shoulder = Z + Rise * Random.FRandRange(.25f, .40f);
			Block(Mass, 0, 0, Wide, Long, Z, Top);
			Block(Mass, W - Rear, Offset, Rear, Short, Z, Shoulder);

			if (Levels > 1 && Wide > 40 && Long > 75)
			{
				// Turn the next pair end for end. Its relief cannot exceed the
				// parent's remaining depth, even on an unusually large panel.
				Branch(Corner + Across * (Wide * .95) + Along * (Long * .97), -Across, -Along,
					Wide * .90, Long * .91, Top, Rise * .48, Levels - 1, false);
			}
			else if (Wide > 26 && Random.FRand() < .43f)
			{
				// A bent rib follows two sides of a recess. Stagger the heights
				// at the turn so the three pieces do not read as a printed line.
				const double Line = FMath::Min(Wide * .18, 15.);
				const double Bend = Long * Random.FRandRange(.32f, .64f);
				Block(Face, Wide * .08, Long * .04, Line, Bend - Long * .04, Top, Top + Rise * .45);
				Block(Face, Wide * .08, Bend, Wide * .80, Long * .09, Top, Top + Rise * .30);
				Block(Face, Wide * .88 - Line, Bend + Long * .09, Line, Long * .85 - Bend, Top, Top + Rise * .39);
			}
			else
			{
				const int32 Ribs = Wide > 46 ? 3 : 2;
				const double Stride = Wide * .80 / Ribs;
				const double Start = Long * Random.FRandRange(.04f, .21f);
				for (int32 I = 0; I < Ribs; ++I)
				{
					const double Length = Long * (.76 - I * .14);
					Block(Face, Wide * .09 + Stride * I, Start, Stride * .74, Length,
						Top, Top + Rise * (.45 - .09 * I));
				}
			}

			// Nested end cap and a broken row of teeth. Keep a broad quiet
			// patch between the cap and the ends of the longer ribs.
			if (Rear > 17.)
			{
				const double Cap = Short * Random.FRandRange(.23f, .52f);
				Block(Face, W - Rear * .92, Offset + Short - Cap, Rear * .84, Cap, Shoulder, Z + Rise * .76);
				if (bFine)
				{
					const double Unit = FMath::Min3(18., Rear * .19, (Short - Cap) * .39);
					const int32 N = Random.RandRange(2, 4);
					for (int32 I = 0; I < N; ++I)
					{
						const double Edge = Unit * Random.FRandRange(.68f, .94f);
						Block(Batch(EPanelLayer::Chip), W - Rear * .92 + Unit * I, Offset + Short - Cap - Unit * 1.2,
							Edge, Edge, Shoulder, Shoulder + Rise * (.49 - .07 * I));
					}
				}
			}
		}

		// Long vertical members need a legible rhythm along their whole height.
		// The buttress, its shorter neighbour and the cap share a datum.
		void Flutes(double U, double V, double W, double H)
		{
			const int32 Bays = FMath::Clamp(FMath::RoundToInt(H / Span), 1, 6);
			const double Bay = H / Bays;
			for (int32 I = 0; I < Bays; ++I)
			{
				const double Center = V - H * .5 + (I + .5) * Bay;
				const double S = Random.RandRange(0, 1) ? 1. : -1.;
				const double L = Bay * Random.FRandRange(.66f, .93f);
				const double D = MaxDepth * Random.FRandRange(.49f, .72f);
				auto& M = Batch(EPanelLayer::Mass);
				Plate(M, U - S * W * .16, Center, W * .63, L, 0, D);
				Plate(M, U + S * W * .34, Center - L * .18, W * .25, L * .64, 0, D * .58);
				Plate(Batch(EPanelLayer::Relief), U - S * W * .16, Center + L * .28, W * .51, L * .35, D, MaxDepth);
				if (W > 64.)
					Plate(Batch(EPanelLayer::Relief), U - S * W * .32, Center - L * .21, W * .16, L * .51, D, D * 1.24);
			}
		}

		void Tile(double U, double V, double W, double H, bool bForce = false)
		{
			const bool bWall = Shell == WallPanel;
			const bool bShell = bWall || Shell == CeilingPanel;
			const double Altitude = (Origin + Rotation.RotateVector({U, V, 0})).Z;
			// Keep the bottom of a panel within the 21 cm skirting near the floor.
			const double Limit = bWall ? FMath::Min(MaxDepth, 20. + FMath::Max(0., Altitude - H * .5 - 400.) * .026) : MaxDepth;
			const FVector2D UV(U / (Span * 1.8), V / (Span * 1.8));
			const double Broad = FMath::PerlinNoise2D(Phase + UV);
			const double Cut = FMath::PerlinNoise2D(Phase + UV * 2.73 + FVector2D(17.3, -8.6));
			const double Depth = Limit * FMath::Clamp(.32 + Broad * .42 + Cut * .22, .10, .56);
			const double Gap = bShell ? 4. : 2.;
			W -= Gap;
			H -= Gap;
			Plate(bShell ? Builder.Parts[Shell] : Batch(EPanelLayer::Relief), U, V, W, H, 0, Depth);

			const bool bFine = Altitude < 3100.;
			const double Density = bShell ? (bFine ? .68 : .52) : .80;
			if (!bForce && Random.FRand() > Density + Cut * .18) return;
			const double SX = Random.RandRange(0, 1) ? 1. : -1.;
			const double SY = Random.RandRange(0, 1) ? 1. : -1.;
			const bool bAcross = W > H * 1.35 || (W > H * .75 && Random.FRand() < .32f);
			const FVector2D X(SX, 0), Y(0, SY);
			const double Width = (bAcross ? H : W) * .92;
			const double Length = (bAcross ? W : H) * .94;
			const int32 Levels = Width > 145 && Length > 210 ? 2 : 1;
			Branch({U - SX * W * .47, V - SY * H * .47}, bAcross ? Y : X, bAcross ? X : Y,
				Width, Length, Depth, Limit - Depth, Levels, bFine);
		}

		// Split the longer dimension independently in each bay. Noise is
		// sampled in face coordinates, so it stays continuous across T joints.
		void Fill(double X, double Y, double W, double H)
		{
			if (W < 20 || H < 20) return;
			const double Target = Span * Random.FRandRange(.78f, 1.22f);
			if (FMath::Max(W, H) <= Target)
			{
				Tile(X + W * .5, Y + H * .5, W, H);
				return;
			}
			const double Fraction = Random.FRandRange(.32f, .68f);
			if (W > H)
			{
				const double Split = W * Fraction;
				Fill(X, Y, Split, H);
				Fill(X + Split, Y, W - Split, H);
			}
			else
			{
				const double Split = H * Fraction;
				Fill(X, Y, W, Split);
				Fill(X, Y + Split, W, H - Split);
			}
		}
	};

	FQuat UprightFace(FVector Normal)
	{
		return FRotationMatrix::MakeFromZY(Normal, FVector::UpVector).ToQuat();
	}
}

void FSanctumBuilder::WallPanels(const FRoom& R, int32 Direction, bool bPoster)
{
	const double A = R.Half;
	const double Top = R.Height - 320.; // stop at the black cornice
	const int32 Seed = R.DetailSeed ^ (0x63274 + Direction * 7919);
	FPanelField Wall(*this, World({A, 0, 0}), Basis * UprightFace(-FVector::ForwardVector),
		WallPanel, Seed, bPoster ? 17. : 72., 580.);
	if (R.Open(Direction))
	{
		Wall.Fill(-A, 0, A - DoorHalf, Top);
		Wall.Fill(DoorHalf, 0, A - DoorHalf, Top);
		Wall.Fill(-DoorHalf, DoorHeight, DoorHalf * 2, Top - DoorHeight);
		FPanelField Jamb(*this, World({A - 116, 0, 0}), Wall.Rotation, Onyx, Seed ^ 0x32AA, 18., 175.);
		for (int32 S : {-1, 1}) Jamb.Flutes(S * 386., 360., 52., 290.);
	}
	else
	{
		Wall.Fill(-A, 0, A * 2, Top);
	}
}

void FSanctumBuilder::CeilingPanels(const FRoom& R)
{
	const double A = R.Half - 46.;
	FPanelField Lid(*this, World({0, 0, double(R.Height)}), Basis * FQuat(FVector::ForwardVector, UE_DOUBLE_PI),
		CeilingPanel, R.DetailSeed ^ 0x47B238, R.Height < 1200 ? 44. : 135., 720.);
	Lid.Fill(-A, -A, 2 * A, 2 * A);
}

void FSanctumBuilder::PilasterPanels(FVector Foot, double Height, int32 Seed)
{
	// The vertical ink strip occupies the middle 22 cm of the front.
	const double H = Height - 320.;
	FPanelField Front(*this, World(Foot), Basis * UprightFace(-FVector::ForwardVector), Stone, Seed, 23., 850.);
	for (int32 S : {-1, 1})
	{
		Front.Flutes(S * 35.5, H * .5, 43, H - 24);
		const FVector Normal(0, S, 0);
		FPanelField Return(*this, World(Foot + Normal * 58.), Basis * UprightFace(Normal),
			Stone, Seed ^ (S * 271), 15., 950.);
		Return.Flutes(-S * 57., H * .5, 110, H - 24);
	}
}

void FSanctumBuilder::HallwayPanels(double Length, double LightWidth, int32 Seed)
{
	FPanelField Lid(*this, World({0, 0, 440}), Basis * FQuat(FVector::ForwardVector, UE_DOUBLE_PI),
		Onyx, Seed ^ 0x6C10, 12., 330.);
	for (int32 S : {-1, 1})
	{
		const double Edge = LightWidth * .5 + 4;
		Lid.Fill(0, S > 0 ? Edge : -320., Length, 320. - Edge);
		const FQuat Face = Basis * UprightFace(FVector(0, -S, 0));
		const double X = S > 0 ? 0. : -Length;
		FPanelField Upper(*this, World({0, S * 320., 0}), Face, Slab, Seed ^ (S * 343), 21., 318.);
		FPanelField Lower(*this, World({0, S * 311.5, 0}), Face, Ink, Seed ^ (S * 109), 14., 280.);
		Upper.Fill(X, 232, Length, 208);
		Lower.Fill(X, 25, Length, 196);
	}
}

void FSanctumBuilder::StairPanels(FVector Foot, FVector Run, double Width, int32 Steps)
{
	// At the low end of each bay the available backing is the shortest.
	// Reserve the two diagonal metal strips and keep the landing clear.
	const FVector Axis = Run.GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Axis);
	const double Tread = Run.Size2D() / Steps;
	const double Rise = Run.Z / Steps;
	const int32 Seed = DetailSeed ^ GetTypeHash(FIntVector(World(Foot)));
	for (int32 S : {-1, 1})
	{
		const FVector Normal = Side * S;
		FPanelField Cheek(*this, World(Foot + Normal * (Width * .5)), Basis * UprightFace(Normal),
			StairCore, Seed ^ (S * 367), 21., 360.);
		for (int32 I = 6; I < Steps;)
		{
			const int32 N = Steps - I <= 6 ? Steps - I : Cheek.Random.RandRange(3, 5);
			const double H = I * Rise - 84.;
			const double U = -S * (I + N * .5) * Tread;
			Cheek.Tile(U, 12 + H * .5, N * Tread - 4, H, true);
			I += N;
		}
	}
}

void FSanctumBuilder::FasciaPanels(FVector Start, FVector End, double Width, double Height, EFinish Host)
{
	const FQuat Slope = (End - Start).Rotation().Quaternion();
	const FVector Mid = (Start + End) * .5 - Slope.GetUpVector() * (Height * .5);
	const double Length = FVector::Distance(Start, End);
	const int32 Seed = DetailSeed ^ GetTypeHash(FIntVector(World(Start)));
	for (int32 S : {-1, 1})
	{
		const FVector Normal(0, S, 0);
		FPanelField Edge(*this, World(Mid + Slope.RotateVector(Normal * (Width * .5))),
			Basis * Slope * UprightFace(Normal), Host, Seed ^ (S * 487), 12., 320.);
		Edge.Fill(40 - Length * .5, 3 - Height * .5, Length - 80, Height - 6);
	}
}

void FSanctumBuilder::DetailOrders(const FRoom& R, const TStaticArray<int32, Count>& First)
{
	// Contact planes in cm from Scripts/WFC/model_temple_orders.py. Transform
	// the anchor with the mesh scale once, then build in orthonormal face space.
	for (EFinish Order : {Tower, Arcade, Rib, Oculus})
	{
		const UStaticMesh* Model = Mesh[Order];
		if (!Model || Parts[Order].Num() == First[Order]) continue;
		const FName StoneSlot = Order == Rib ? TEXT("Ivory") : TEXT("Stone");
		const int32 StoneIdx = Model->GetMaterialIndex(StoneSlot);
		UMaterialInterface* Facing = (StoneIdx != INDEX_NONE) ? Model->GetMaterial(StoneIdx) : nullptr;
		if (!Facing) Facing = Mat[Stone];
		const int32 CoreIdx = (Order == Tower) ? Model->GetMaterialIndex(TEXT("Graphite")) : INDEX_NONE;
		UMaterialInterface* Core = (CoreIdx != INDEX_NONE) ? Model->GetMaterial(CoreIdx) : nullptr;
		if (Order == Tower && !Core) Core = Mat[Ink];
		for (int32 I = First[Order]; I < Parts[Order].Num(); ++I)
		{
			const FTransform& T = Parts[Order][I];
			const FVector Scale = T.GetScale3D();
			const int32 Seed = R.DetailSeed ^ (Order * 997 + (I - First[Order]) * 733);
			if (Order == Tower)
			{
				// Both overhead belfries and oblique spires use the same fluted mesh.
				// Stop before each pointed end. X and Y faces have different offsets.
				for (int32 D = 0; D < 4; ++D)
				{
					const FVector Axis = D % 2 ? FVector::RightVector : FVector::ForwardVector;
					const FVector N = D < 2 ? Axis : -Axis;
					const double W = Scale[(D + 1) % 2];
					const double Depth = FMath::Clamp(22. * W, 9., 68.);
					FPanelField Shaft(*this, T.TransformPosition(N * (D % 2 ? 338.5 : 334.)),
						T.GetRotation() * UprightFace(N), Facing, Seed ^ (D * 137), Depth, 1150.);
					const int32 Wings = W > 1.2 ? 2 : 1;
					for (int32 J = -Wings; J <= Wings; ++J)
					{
						const double Bottom = (-1630. + FMath::Abs(J) * 258.) * Scale.Z;
						const double Top = -200. * Scale.Z;
						const double U = J * 139. * W;
						const double Width = (D % 2 ? 84. : 92.) * W;
						Shaft.Flutes(U, (Bottom + Top) * .5, Width, Top - Bottom);
					}
					// Dark, stepped core visible below the flutes. Keep the tip exposed.
					if (W > .65)
					{
						for (int32 J = 2; J < 6; ++J)
						{
							const double Half = 234. - J * 31.;
							const FVector P = N * Half + FVector(0, 0, -1228. - J * 102.);
							FPanelField Collar(*this, T.TransformPosition(P), Shaft.Rotation,
								J % 2 ? Core : Facing, Seed ^ (J * 353 + D), Depth * .60, 520.);
							// Only the shoulders extend beyond the central white flute.
							const double Exposed = (Half - 55.) * W;
							for (int32 S : {-1, 1})
								Collar.Flutes(S * (Half * W - Exposed * .5), 0, Exposed, 84. * Scale.Z);
						}
					}
				}
				continue;
			}

			if (Order == Oculus)
			{
				// Four non-overlapping bands on the front, outside the 13.2 m reveal.
				FPanelField Rim(*this, T.TransformPosition({0, 300, 1800}),
					T.GetRotation() * UprightFace(FVector::RightVector), Facing, Seed, 48., 610.);
				for (int32 S : {-1, 1})
				{
					Rim.Fill(S > 0 ? 1340 * Scale.X : -1790 * Scale.X, -1790 * Scale.Z, 450 * Scale.X, 3580 * Scale.Z);
					Rim.Fill(-1340 * Scale.X, S > 0 ? 1340 * Scale.Z : -1790 * Scale.Z, 2680 * Scale.X, 450 * Scale.Z);
				}
				continue;
			}

			const bool bArcade = Order == Arcade;
			for (int32 S : {-1, 1})
			{
				const FVector N(0, S, 0);
				FPanelField Pier(*this, T.TransformPosition(N * (bArcade ? 62. : 38.)),
					T.GetRotation() * UprightFace(N), Facing, Seed ^ (S * 449), 13., 510.);
				for (int32 Leg : {-1, 1})
				{
					const double U = Leg * (bArcade ? 258. : 311.) * Scale.X;
					const double W = (bArcade ? 70. : 50.) * Scale.X;
					Pier.Flutes(U, (bArcade ? 231. : 125.) * Scale.Z, W, (bArcade ? 408. : 196.) * Scale.Z);
					if (bArcade) Pier.Flutes(U, 721. * Scale.Z, W, 494. * Scale.Z);
				}
			}
		}
	}
}

void FSanctumBuilder::DetailBlocks(const FRoom& R, const TStaticArray<int32, Count>& First)
{
	// Consume only original architectural cubes. The output batches are
	// disjoint, so a new plate can never become a source for another pass.
	for (EFinish M : {Slab, Stone, Onyx, Porcelain, Ink})
	{
		for (int32 I = First[M]; I < Parts[M].Num(); ++I)
		{
			const FTransform& T = Parts[M][I];
			const FVector Size = T.GetScale3D() * 100.;
			const FVector P = T.GetLocation();
			// Leave paving, tread skins, thin inlays and the mural backing alone.
			if (Size.Z < 74 || Size.GetMin() < 32) continue;
			if (M == Slab && P.Z <= 0 && (Size.Z < 320 || Size.X > 400)) continue;
			if (M == Slab && FMath::Abs(T.GetRotation().GetUpVector().Z) < .999) continue; // ramp
			if (Size.Z < 145 && P.Z < 100 && M != Onyx) continue;
			const int32 Seed = R.DetailSeed ^ (M * 193 + (I - First[M]) * 104729);
			for (int32 D = 0; D < 4; ++D)
			{
				const double Width = Size[(D + 1) % 2];
				if (Width < 65 || (Size.Z < 145 && Width < 310)) continue;
				const FVector N = D % 2 ? FVector::RightVector : FVector::ForwardVector;
				const FVector Normal = D >= 2 ? -N : N;
				const FVector Face = P + T.GetRotation().RotateVector(Normal * Size[D % 2] * .5);
				const bool bBeam = P.Z > R.Height - 300 && Width > R.Half;
				const double Depth = bBeam ? 44. : FMath::Clamp(Width * .12, 9., Size.Z < 145 ? 11. : 19.);
				FPanelField Field(*this, Face, T.GetRotation() * UprightFace(Normal), M,
					Seed ^ (D * 811), Depth, bBeam ? 1120. : 490.);
				// Keep the light on the WFC screen and the water-clock dam exposed.
				if (M == Onyx && D == 0 && FMath::IsNearlyEqual(Size.X, 108.) && FMath::IsNearlyEqual(Width, 648.))
				{
					Field.Fill(-Width * .5 + 2, -Size.Z * .5 + 6, Width - 4, 246.);
				}
				else if (Width < 190 || (M == Stone && Width <= 365 && Size.Z > 1200))
				{
					for (int32 S : {-1, 1})
						Field.Flutes(S * Width * .31, 0, Width * .34, Size.Z - 10);
				}
				else
				{
					// Recess the rim below the deck trim and keep overhead beams
					// clear of the panel field on the ceiling.
					const double Above = bBeam ? 142. : Size.Z < 145 ? 28. : 6.;
					const double Below = Size.Z < 145 ? 16. : 6.;
					Field.Fill(-Width * .5 + 2, -Size.Z * .5 + Below, Width - 4, Size.Z - Above - Below);
				}
			}
		}
	}
}
}
