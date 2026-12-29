#include "Orbital/Caldera/OrbitalCalderaRift.h"

#include "Orbital/Framework/OrbitalLocalISM.h"
#include "Orbital/World/OrbitalTerrain.h"
#include "Orbital/World/OrbitalTerrainMesh.h"
#include "Core/ERLog.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace OrbitalCalderaRift
{
FDescent Descent()
{
	// The three level turns face the actual middle columns of shelf sectors 2, 1, 1.
	// Positions are metres in the dock frame. Increasing azimuth runs downhill.
	FDescent Route;
	Route.Path.Add(Vault);
	Route.Path.Add({Vault.X, 4.5, Vault.Z});
	Route.Path.Add({Vault.X, 0., Vault.Z});
	Route.Path.Add({Vault.X, -3., Vault.Z});
	auto Polar = [](double Angle, double Radius, double Z)
	{
		const double A = FMath::DegreesToRadians(Angle);
		return FVector(Radius * FMath::Cos(A), Radius * FMath::Sin(A), Z);
	};
	const FVector N = Heart.GetAxisZ();
	const double EndZ = Core.Z + (HeartHalfSize + 8. * N.X) / N.Z;
	struct FTurn { double Angle, Radius, Z, FlatDegrees; };
	const FTurn Turns[] = {
		{186., 29., Vault.Z, 0.},
		{380.5, 23., -67., 10.},
		{688.61538, 14., -128., 15.},
		{1126.61538, 9., -175., 22.},
		{1620., 8., EndZ, 0.}
	};
	for (int32 K = 1; K < int32(UE_ARRAY_COUNT(Turns)); ++K)
	{
		const FTurn& A = Turns[K - 1];
		const FTurn& B = Turns[K];
		const double Start = A.Angle + A.FlatDegrees;
		const double End = B.Angle - B.FlatDegrees;
		const int32 Count = FMath::CeilToInt((End - Start) / 9.);
		for (int32 I = 1; I <= Count; ++I)
		{
			const double T = double(I) / Count;
			// Weight the descent by arc length to keep the grade even as the radius shrinks.
			const double S = T * (2. * A.Radius + (B.Radius - A.Radius) * T) / (A.Radius + B.Radius);
			Route.Path.Add(Polar(FMath::Lerp(Start, End, T), FMath::Lerp(A.Radius, B.Radius, T), FMath::Lerp(A.Z, B.Z, S)));
		}
		if (B.FlatDegrees > 0.)
		{
			Route.Junctions[K - 1] = Route.Path.Add(Polar(B.Angle, B.Radius, B.Z));
			Route.Path.Add(Polar(B.Angle + B.FlatDegrees, B.Radius, B.Z));
		}
	}
	return Route;
}

bool RideWell(const FVector& P, const FTransform& SiteToWorld, FVector& Velocity, float DeltaSeconds)
{
	// Only the return shaft supplies lift. Velocity already excludes orbital motion.
	const double H = P.Z - Vault.Z;
	// Retain lift across the gap between the shaft (x=-2.8) and deck (x=-3.5).
	// Once moving sideways a small dip must not hand control back to the jetpack.
	const bool bExit = H >= (P.X < -.75 ? .25 : 1.25) && H < 3.6 && P.X > -7. && P.X < 1. && FMath::Abs(P.Y) < 2.5;
	if (!bExit && (P.SizeSquared2D() > WellRadius * WellRadius || H >= 3.6 || P.Z < Core.Z + 39.)) return false;
	FVector V = SiteToWorld.InverseTransformVector(Velocity);
	const double ExitLift = P.X < -4.4 ? -1.5 : FMath::Clamp((1.95 - H) * 3., 0., 3.);
	const FVector Target = bExit
		? FVector(FMath::Clamp((WellLanding.X - P.X) * 4., -6., 0.), -P.Y * 3., ExitLift)
		: FVector(-P.X * 3., -P.Y * 3., FMath::Clamp((1.9 - H) * 1.5, 1., 23.));
	V = FMath::VInterpTo(V, Target, DeltaSeconds, 10.f);
	Velocity = SiteToWorld.TransformVector(V);
	return true;
}

namespace
{
	// Mesh bounds vary substantially, including off-centre rock pivots and a Y-thin tile.
	// All placements specify the desired centre and full unrotated dimensions in metres.
	struct FBatch
	{
		UStaticMesh* Mesh;
		TArray<FTransform> Parts;

		explicit FBatch(const TCHAR* Path = TEXT("/Engine/BasicShapes/Cube.Cube"))
			: Mesh(LoadObject<UStaticMesh>(nullptr, Path)) {}

		void Add(FVector Centre, FVector Size, FQuat Rotation = FQuat::Identity)
		{
			if (!Mesh) return;
			const FBox Bounds = Mesh->GetBoundingBox();
			const FVector Scale = Size / Bounds.GetSize();
			Parts.Emplace(Rotation, Centre - Rotation.RotateVector(Bounds.GetCenter() * Scale), Scale);
		}
	};

	// One continuous four-sided ribbon avoids steps and gaps at the mitres.
	void BuildSpiral(USceneComponent& Parent, const FTransform& Site, bool bPreview,
		const FDescent& Route, UMaterialInterface* Stone, FBatch& Lamps, FBatch& Trim)
	{
		TArray<FVector> Points, Normals;
		TArray<FVector2D> UVs;
		TArray<int32> Indices;
		auto Quad = [&](FVector A, FVector B, FVector C, FVector D)
		{
			const int32 First = Points.Num();
			const FVector N = Site.TransformVectorNoScale(((B - A) ^ (C - A)).GetSafeNormal());
			for (const FVector& V : {A, B, C, D})
			{
				Points.Add(Site.TransformPosition(V));
				Normals.Add(N);
			}
			const double U = (B - A).Size() * .25, V = (D - A).Size() * .25;
			UVs.Append({{0, 0}, {U, 0}, {U, V}, {0, V}});
			Indices.Append({First, First+2, First+1, First, First+3, First+2});
		};
		FVector Prev[4];
		const FVector Down(0, 0, -.72);
		for (int32 I = 1; I < Route.Path.Num(); ++I)
		{
			const FVector P = Route.Path[I];
			const FVector Outside = FVector(P.X, P.Y, 0.).GetSafeNormal();
			const double Width = FMath::Clamp(1.6 + .032 * P.Size2D(), 1.8, 2.45);
			const FVector Edge = Outside * Width;
			const FVector Row[] = {P - Edge, P + Edge, P + Edge + Down, P - Edge + Down};
			if (I == 1) Quad(Row[3], Row[2], Row[1], Row[0]);
			else
			{
				for (int32 J = 0; J < 4; ++J)
				{
					const int32 Next = (J + 1) % 4;
					Quad(Prev[J], Prev[Next], Row[Next], Row[J]);
				}
				for (int32 Side : {0, 1})
				{
					const FVector D = Row[Side] - Prev[Side];
					const FVector Mid = (Row[Side] + Prev[Side]) * .5;
					const FQuat Q = FRotationMatrix::MakeFromXZ(D, FVector::UpVector).ToQuat();
					Lamps.Add(Mid + FVector(0, 0, .035), {D.Size() + .04, .095, .085}, Q);
					if (Side == 1 && I % 3 == 0)
						Trim.Add(Mid - FVector(0, 0, .34), {D.Size() * .68, .24, .52}, Q);
				}
			}
			if (I == Route.Path.Num() - 1) Quad(Row[0], Row[1], Row[2], Row[3]);
			for (int32 J = 0; J < 4; ++J) Prev[J] = Row[J];
		}
		const EObjectFlags Flags = bPreview ? RF_Transient | RF_DuplicateTransient | RF_TextExportTransient : RF_Transient;
		auto* Mesh = NewObject<UOrbitalTerrainMesh>(Parent.GetOwner(), NAME_None, Flags);
#if WITH_EDITORONLY_DATA
		Mesh->bIsEditorOnly = bPreview;
#endif
		Mesh->ComponentTags.Add(TEXT("CalderaRift"));
		Mesh->ComponentTags.Add(TEXT("CalderaDescent"));
		Mesh->SetupAttachment(&Parent);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCollisionProfileName(bPreview ? UCollisionProfile::NoCollision_ProfileName : UCollisionProfile::BlockAll_ProfileName);
		Mesh->IdentifySurface(Points, Indices);
		Mesh->bUseComplexAsSimpleCollision = true;
		Mesh->CreateMeshSection_LinearColor(0, Points, Indices, Normals, UVs, {}, {}, true, false);
		Mesh->SetMaterial(0, Stone);
		Mesh->RegisterComponent();
	}
}

void Build(USceneComponent& Parent, float RadiusCm, bool bPreview)
{
	AActor* Owner = Parent.GetOwner();
	const FTransform Site = Frame(RadiusCm);
	auto Install = [&](FBatch& Batch, UMaterialInterface* Material, bool bBlocks, FName Tag = NAME_None)
	{
		if (!Batch.Mesh || Batch.Parts.IsEmpty()) return;
		const EObjectFlags Flags = bPreview ? RF_Transient | RF_DuplicateTransient | RF_TextExportTransient : RF_Transient;
		auto* ISM = NewObject<UOrbitalLocalISM>(Owner, NAME_None, Flags);
#if WITH_EDITORONLY_DATA
		ISM->bIsEditorOnly = bPreview;
#endif
		ISM->ComponentTags.Add(TEXT("CalderaRift"));
		if (!Tag.IsNone()) ISM->ComponentTags.Add(Tag);
		ISM->SetMobility(EComponentMobility::Movable);
		ISM->SetupAttachment(&Parent);
		ISM->SetStaticMesh(Batch.Mesh);
		if (Material) ISM->SetMaterial(0, Material);
		ISM->SetCanEverAffectNavigation(false);
		ISM->SetGenerateOverlapEvents(false);
		ISM->SetCollisionProfileName(bBlocks && !bPreview ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
		ISM->SetAffectDistanceFieldLighting(false);
		ISM->SetVisibleInRayTracing(false);
		ISM->SetCastShadow(bBlocks);
		for (FTransform& Part : Batch.Parts) Part = Part * Site;
		ISM->AddInstances(Batch.Parts, false, false, false);
		ISM->RegisterComponent();
	};

	auto Finish = [Owner](const TCHAR* Path)
	{
		auto* Base = LoadObject<UMaterialInterface>(nullptr, Path);
		if (!Base) UE_LOG(LogERWFC, Error, TEXT("[Orbital] Missing Caldera finish %s"), Path);
		return Base ? UMaterialInstanceDynamic::Create(Base, Owner) : nullptr;
	};
	auto* Stone = Finish(TEXT("/Game/Orbital/Materials/M_OrbitalAshlar.M_OrbitalAshlar"));
	if (Stone) Stone->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.055f, .047f, .046f));
	auto* Light = Finish(TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow"));
	if (Light)
	{
		Light->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(1.f, .43f, .07f));
		Light->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(.52f, .17f, .015f));
		Light->SetScalarParameterValue(TEXT("EmissiveStrength"), 3.f);
		Light->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
	}
	auto* Marble = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/Architecture/MI_Marble_1.MI_Marble_1"));
	FBatch Structure, Inlay, Lamps, Landings;
	FBatch Tiles(TEXT("/Game/Fab/Marble_Tile/Dummy_Fbx_file_for_file_upload.Dummy_Fbx_file_for_file_upload"));
	FBatch Tall(TEXT("/Game/RockEnv_Pack/Meshes/Cliff_Rocks/SM_Cliff_Rock_4.SM_Cliff_Rock_4"));
	FBatch Wide(TEXT("/Game/RockEnv_Pack/Meshes/Cliff_Rocks/SM_Cliff_Rock_9.SM_Cliff_Rock_9"));
	FBatch Slab(TEXT("/Game/RockEnv_Pack/Meshes/Cliff_Rocks/SM_Cliff_Rock_3.SM_Cliff_Rock_3"));

	// Solid decks have a single continuous top face. Trim stays outside the walking lane.
	Structure.Add(Dock - FVector(0, 0, 2), {26, 24, 4});
	Structure.Add({26, 0, -14.5}, {8, 27, 3});
	Structure.Add(Vault - FVector(0, 0, 1.5), {14, 12, 3});
	for (double Side : {-1., 1.})
	{
		Lamps.Add(Dock + FVector(0, Side * 9, .025), {19, .19, .05});
		Lamps.Add(Dock + FVector(Side * 11, 0, .025), {.19, 13, .05});
		Structure.Add({-53, -10 + Side * 7, -25}, {8, 3, 55});
		Structure.Add({26, Side * 10, -34}, {4, 4, 39});
		Lamps.Add({26 + Side * 3.6, 0, -12.97}, {.1, 13, .06});
	}
	auto Ramp = [&](FVector From, FVector To)
	{
		const FVector D = To - From;
		const FQuat Q = FRotationMatrix::MakeFromXZ(D, FVector::UpVector).ToQuat();
		const FVector Mid = (From + To) * .5;
		Structure.Add(Mid - Q.GetAxisZ() * .6, {D.Size() + .16, 5.6, 1.2}, Q);
		for (double Side : {-1., 1.})
		{
			Lamps.Add(Mid + Q.RotateVector({0, 2.57 * Side, .025}), {D.Size(), .085, .05}, Q);
			for (int32 I = 0; I < 12; ++I)
			{
				const double X = D.Size() * ((I + .5) / 12. - .5);
				Inlay.Add(Mid + Q.RotateVector({X, 2.28 * Side, .02}), {.32, .33, .04}, Q);
			}
		}
	};
	Ramp(Dock + FVector(13, 0, 0), {22, -10, Lookout.Z});
	Ramp(Lookout - FVector(4, 0, 0), Vault + FVector(7, 0, 0));

	// A3: Fixed upper boarding spur, tectonic guide rails, lower combat balcony & detour catwalk.
	// Boarding spur joins the Lookout south edge (Y=-13.5) to the top slab edge (Y=-16.7).
	Structure.Add({26., -15.1, -14.2}, {8., 3.2, 2.4});
	for (double Side : {-1., 1.})
	{
		Lamps.Add({26. + Side * 3.6, -15.1, -12.97}, {.1, 3.0, .06});
	}
	Lamps.Add({26., -16.55, -12.97}, {7.4, .12, .06});
	// Twin guide rails placed on the -X and -Y faces so the +X docking bridge never clips them.
	Structure.Add({20.6, -22.1, -21.}, {.7, 1.2, 20.});
	Structure.Add({26., -27.9, -21.}, {1.2, .7, 20.});
	Inlay.Add({20.22, -22.1, -21.}, {.12, .65, 19.2});
	Inlay.Add({26., -28.28, -21.}, {.65, .12, 19.2});

	// Lower Combat Balcony aligned precisely to the docked bridge tip.
	const FTransform Balcony = ShiftBalconyFrame();
	const FQuat BalconyQ = Balcony.GetRotation();
	const FVector BalconyC = Balcony.GetTranslation();
	auto BalconyAt = [&](double X, double Y, double Z) { return BalconyC + BalconyQ.RotateVector({X, Y, Z}); };
	Structure.Add(BalconyAt(0., 0., -1.2), {11.2, 10., 2.4}, BalconyQ);
	Inlay.Add(BalconyAt(-5.4, 0., .02), {.35, 9.6, .04}, BalconyQ);
	Lamps.Add(BalconyAt(-5.48, 0., .035), {.14, 5.1, .07}, BalconyQ);
	// Waist-high cover parapets on chasm-facing edges (leave -X docking mouth & east-south detour exit open).
	Structure.Add(BalconyAt(-3.6, -4.75, .575), {3.2, .5, 1.15}, BalconyQ);
	Structure.Add(BalconyAt(-1.2, 4.75, .575), {7.2, .5, 1.15}, BalconyQ);
	Inlay.Add(BalconyAt(-3.6, -4.75, 1.17), {3.2, .56, .08}, BalconyQ);
	Inlay.Add(BalconyAt(-1.2, 4.75, 1.17), {7.2, .56, .08}, BalconyQ);

	// Always-walkable fixed detour route: Balcony -> wide MidLanding -> UpperTurn -> Lookout east edge.
	// Ramp 1 (X=43) and Ramp 2 (X=50) are horizontally separated by 7m to guarantee zero overlap.
	const TArray<FVector> Detour = ShiftDetourPath();
	Structure.Add({46.5, -39., -20.8}, {13.5, 6.5, 1.6});
	Structure.Add({50., -10., -13.8}, {6.5, 6.5, 1.6});
	for (double Side : {-1., 1.})
	{
		Lamps.Add({46.5, -39. + Side * 3.0, -19.97}, {13.1, .1, .06});
		Lamps.Add({50. + Side * 3.0, -10., -12.97}, {.1, 6.1, .06});
	}
	Ramp(Detour[1], Detour[2]);
	Ramp(Detour[5], Detour[6]);
	Ramp(Detour[7], Detour[8]);

	// Editor preview slab & bridge leaf at rest position (runtime owns the movable component).
	if (bPreview)
	{
		Structure.Add(ShiftTopCenter - FVector(0., 0., 1.5), {2. * ShiftDeckHalf, 2. * ShiftDeckHalf, 3.});
		Structure.Add(ShiftTopCenter + FVector(ShiftDeckHalf + ShiftBridgeLength * .5, 0., -.6), {ShiftBridgeLength, 5.2, 1.2});
		Lamps.Add(ShiftTopCenter + FVector(ShiftDeckHalf + ShiftBridgeLength - .1, 0., .035), {.14, 5.0, .07});
		Lamps.Add(ShiftTopCenter + FVector(0., ShiftDeckHalf - .12, .035), {9.4, .12, .07});
		Inlay.Add(ShiftTopCenter + FVector(0., 0., .02), {9.6, .35, .04});
	}

	// The cantilever's underside exposes a row of hanging stelae above the lower gallery.
	Structure.Add({-17, 18, .5}, {45, 29, 5});
	for (int32 I = 0; I < 7; ++I)
	{
		const double X = -35. + I * 6.;
		const double H = 7. + (I * 7 % 11);
		Structure.Add({X, 18, -2. - H * .5}, {4.2, 3.6, H});
		Inlay.Add({X, 16.14, -2. - H * .5}, {2.7, .18, H - .6});
		Lamps.Add({X, 16., -H - 1.2}, {2.2, .12, .15});
	}
	Structure.Add({-35, 10, -36}, {2, 10, 34});
	Tiles.Add({-33.95, 10, -24.8}, {8.3, 1.1, 8.3}, FQuat(FVector::UpVector, UE_HALF_PI));
	Lamps.Add({-33.3, 10, -20.4}, {.14, 8.4, .2});
	Lamps.Add({-28, 10, -28.97}, {.14, 8.4, .06});

	// A broken meridian emerges from the far wall. Leave the sky above the dock open.
	Structure.Add({-25, 27, 8}, {3, 5, 15});
	Structure.Add({19.5, 27, -48}, {4, 5, 11});
	for (int32 I = -6; I <= 20; ++I)
	{
		if (I == 9 || I == 10) continue;
		const double A = FMath::DegreesToRadians(7.5 * I);
		const FQuat Q(FVector::RightVector, A);
		const FVector C = FVector(1, 27, -11) + Q.GetAxisZ() * 37.;
		Structure.Add(C, {4.92, 5, 3.8}, Q);
		Inlay.Add(C + FVector(0, -2.55, 0), {4.63, .16, 2.9}, Q);
		Lamps.Add(C + FVector(0, -2.69, 0), {4.45, .13, .22}, Q);
		if (I % 4 == 0) Structure.Add(C + Q.GetAxisZ() * 3., {1.25, 5.4, 3.4}, Q);
	}
	// Two inclined partial orbits are visible through the missing crust. Keep a
	// clear axial chute under the gallery and expose the ends of each broken span.
	const FDescent Route = Descent();
	BuildSpiral(Parent, Site, bPreview, Route, Stone, Lamps, Inlay);
	// Offset the upper landing to leave the entire centre of the shaft clear.
	Structure.Add({-15., 0., Vault.Z - .6}, {23., 5., 1.2});
	Structure.Add({-28., 0., Vault.Z - .6}, {4., 5., 1.2});
	for (double Side : {-1., 1.})
	{
		Lamps.Add({-15., Side * 2.36, Vault.Z + .035}, {23., .1, .07});
		Inlay.Add({-6., Side * 1.76, Vault.Z + .025}, {3.8, .25, .05});
	}
	const FQuat ToSite = Site.GetRotation().Inverse();
	BuildShelves(Parent, RadiusCm, bPreview, [&](int32 Layer, int32 Sector, const FTransform& Ledge)
	{
		const FQuat Q = ToSite * Ledge.GetRotation();
		const FVector P = Core + ToSite.RotateVector(Ledge.GetTranslation());
		auto At = [&](double X, double Y, double Z) { return P + Q.RotateVector({X, Y, Z}); };
		constexpr int32 Stops[] = {2, 1, 1};
		if (Sector == Stops[Layer])
		{
			// +Y faces the well. Meet the near edge so the sloped deck cannot
			// continue through the level walking area at the centre of the landing.
			const FVector Turn = Route.Path[Route.Junctions[Layer]];
			const FVector Radial = FVector(Turn.X, Turn.Y, 0).GetSafeNormal();
			constexpr double DeckHeight = 1.56;
			Ramp(Turn + Radial * 1.35, At(0, 7.8, DeckHeight));
			Landings.Add(At(0, 3, DeckHeight - 1.05), {10, 10, 2.1}, Q);
			// One, two and three luminous notches can be read from both directions.
			for (int32 Mark = 0; Mark <= Layer; ++Mark)
			{
				const FVector Post = At(4.4, 5. - 1.2 * Mark, 3.2);
				Structure.Add(Post, {.65, .65, 3.6}, Q);
				Lamps.Add(Post + Q.GetAxisZ() * 1.85, {.7, .7, .28}, Q);
			}
		}
		if (Layer == 0)
		{
			// A fan of broken basalt teeth hangs from the underside of the outer shelf.
			for (int32 J = -1; J <= 1; ++J)
			{
				const double Length = 14. + (Sector * 7 + J * 5 + 13) % 13;
				Tall.Add(At(J * 7., 3., -10. - Length * .42), {8., 9., Length},
					Q * FRotator(9. * J, Sector * 31., -7.).Quaternion());
			}
		}
		else if (Layer == 1)
		{
			// Alternating intact and snapped lintels make the middle tier legible end-on.
			Structure.Add(At(0, 1, .25), {21, 8, 2.5}, Q);
			Lamps.Add(At(0, 5.07, .9), {20, .2, .38}, Q);
			const bool bBroken = (Sector % 3 == 1);
			for (int32 J = -1; J <= 1; ++J)
			{
				const double H = bBroken && J == 1 ? 3. : 10.;
				Structure.Add(At(J * 8., -1, 1.5 + H * .5), {2.6, 3.6, H}, Q);
				Inlay.Add(At(J * 8., .88, 1.5 + H * .5), {1.6, .22, H - .25}, Q);
			}
			const double X = bBroken ? -4. : 0.;
			const double W = bBroken ? 12. : 21.;
			Structure.Add(At(X, -1, 12.4), {W, 4.4, 1.8}, Q);
			Inlay.Add(At(X, -1, 13.4), {W, 4.4, .25}, Q);
		}
		else
		{
			// A much smaller and quieter rhythm on the last ledges above the cube.
			const double H = 4. + Sector % 5;
			Structure.Add(At(0, 0, H * .5 - 1.), {3.2, 2.4, H + 2.}, Q);
			Inlay.Add(At(0, 1.25, H * .5), {1.4, .2, H}, Q);
			Lamps.Add(At(0, 0, H + .18), {3.2, 2.4, .4}, Q);
		}
	});
	auto Arc = [&](double Radius, FQuat Plane, int32 Segments, double Width)
	{
		const double Step = UE_TWO_PI / Segments;
		const double Pitch = 2. * Radius * FMath::Tan(.5 * Step);
		for (int32 I = 0; I < Segments; ++I)
		{
			const double Phase = double(I) / Segments;
			if (Phase < .07 || (Phase > .31 && Phase < .42) || (Phase > .70 && Phase < .78)) continue;
			const FQuat Q = Plane * FQuat(FVector::RightVector, Step * I);
			const FVector P = Core + Q.GetAxisZ() * Radius;
			Structure.Add(P, {Pitch * 1.04, Width, 6}, Q);
			for (double Side : {-1., 1.})
			{
				Inlay.Add(P + Q.GetAxisY() * (Side * (Width * .5 + .1)), {Pitch * .94, .4, 4.8}, Q);
				Lamps.Add(P + Q.GetAxisY() * (Side * (Width * .5 + .4)), {Pitch * .91, .35, 1.2}, Q);
				Lamps.Add(P + Q.GetAxisZ() * (Side * 3.15), {Pitch * .97, 1.6, .35}, Q);
			}
			if (I % 5 == 0)
			{
				Structure.Add(P - Q.GetAxisZ() * 6., {4, Width + 4, 24}, Q);
				Inlay.Add(P - Q.GetAxisZ() * 17., {5, Width + 5, 2.4}, Q);
			}
		}
	};
	Arc(151., FRotator(0, -19, 23).Quaternion(), 72, 16.);
	Arc(106., FRotator(16, 68, -44).Quaternion(), 52, 10.);
	Structure.Add(Core, FVector(2. * HeartHalfSize), Heart);
	// A square on the tilted core face and ascending brackets in the open well.
	const FVector FaceUp = Heart.GetAxisZ();
	const FVector WellBase = Core + FVector::UpVector * (HeartHalfSize / FaceUp.Z);
	for (int32 J = 0; J < 4; ++J)
	{
		const FQuat Q = Heart * FQuat(FVector::UpVector, J * UE_HALF_PI);
		Lamps.Add(WellBase + Q.RotateVector({0, 2., .045}), {4.12, .14, .09}, Q);
		Inlay.Add(WellBase + Q.RotateVector({0, 2.4, .03}), {4.9, .27, .06}, Q);
	}
	for (int32 I = 0; I < 22; ++I)
	for (int32 J = 0; J < 4; ++J)
	{
		const FQuat Q(FVector::UpVector, J * UE_HALF_PI);
		const FVector P = WellBase + Q.RotateVector({0, WellRadius, 4. + 8.8 * I});
		for (double Side : {-1., 1.})
			Lamps.Add(P + Q.RotateVector({Side * .35, 0, 0}), {.97, .09, .09}, Q * FRotator(-Side * 40., 0, 0).Quaternion());
	}
	const FVector Axes[] = {Heart.GetAxisX(), Heart.GetAxisY(), Heart.GetAxisZ()};
	for (int32 Axis = 0; Axis < 3; ++Axis)
	for (double Side : {-1., 1.})
	{
		const FQuat Q = FRotationMatrix::MakeFromZX(Axes[Axis] * Side, Axes[(Axis + 1) % 3]).ToQuat();
		for (int32 J = 0; J < 4; ++J)
		{
			const FQuat Edge = Q * FQuat(FVector::UpVector, J * UE_HALF_PI);
			Lamps.Add(Core + Edge.RotateVector({0, 36, 41.15}), {72, 1.1, .4}, Edge);
			Inlay.Add(Core + Edge.RotateVector({-17, 29, 41.4}), {23, 3, 1.}, Edge);
		}
	}
	Install(Structure, Stone, true);
	Install(Landings, Stone, true, TEXT("CalderaLandings"));
	Install(Inlay, Marble, false);
	Install(Tiles, Marble, false);
	Install(Lamps, Light, false);

	FRandomStream Scatter(0xCA1D);
	// A few broken spurs frame the gangway. Keep the long view into the void.
	for (double Side : {-1., 1.})
	for (int32 I : {0, 1, 5, 8})
	{
		const double X = -68. + 17. * I;
		const double Top = Scatter.FRandRange(-6.f, 17.f);
		const FQuat Q = FRotator(Scatter.FRandRange(-11.f, 11.f), Scatter.FRandRange(-22.f, 22.f), Side * 6.).Quaternion();
		(I % 3 == 0 ? Wide : Tall).Add({X, Side * 41., -17.}, {24, 21, 34. + 2. * Top}, Q);
	}
	Slab.Add({-54, -10, -9}, {32, 27, 21});
	Slab.Add({-26, 18, 5}, {28, 29, 12}, FRotator(-8, 4, 0).Quaternion());
	Slab.Add({-5, 19, 5}, {21, 27, 10}, FRotator(12, -6, 3).Quaternion());
	Wide.Add({-33, 32, -23}, {26, 25, 54});
	Tall.Add({43, 5, -23}, {17, 21, 59}, FRotator(8, 14, 0).Quaternion());
	// Broken-off wedges and their wakes, concentrated at the ruptures rather
	// than evenly scattered across the whole sphere. Positions here are planet-local.
	const FVector Spalls[] = {
		{.15, .95, -.34}, {-.36, .91, -.28}, {.42, .79, -.49}, {.83, .44, -.49},
		{.38, .22, -.91}, {-.37, -.14, -.92}, {-.16, -.69, -.69}, {.49, -.75, .46},
		{-.61, -.77, .14}, {-.25, .35, .91}, {-.72, .46, .51}, {-.67, -.26, -.70}
	};
	for (int32 K = 0; K < int32(UE_ARRAY_COUNT(Spalls)); ++K)
	{
		const FVector Out = ToSite.RotateVector(Spalls[K].GetSafeNormal());
		const FVector Along = (Out ^ FVector(.17, .51, .83)).GetSafeNormal();
		const FVector Across = Out ^ Along;
		const double R = K % 3 == 1 ? 223. : Scatter.FRandRange(310.f, 372.f);
		const double Span = Scatter.FRandRange(36.f, 69.f);
		for (int32 J = 0; J <= 12; ++J)
		{
			const double T = J / 12.;
			const double Size = J ? Span * Scatter.FRandRange(.06f, .32f) * (1. - .72 * T) : Span;
			const FVector Centre = Core + Out * (R + T * 47.) + Along * (T * 84.)
				+ Across * (J ? Scatter.FRandRange(-27.f, 27.f) : 0.);
			const FVector Dir = (Centre - Core).GetSafeNormal();
			if (Dir.Z > .90 || FMath::Abs(Dir.X) > .92) continue;
			const FQuat Q = FRotationMatrix::MakeFromZX(Out, Along).ToQuat()
				* FRotator(Scatter.FRandRange(-42.f, 42.f), K * 31., J * 37.).Quaternion();
			(J % 3 == 0 ? Slab : (J % 2 ? Wide : Tall)).Add(Centre, {Size, Size * .67, Size * .49}, Q);
		}
	}
	auto* Rock = Finish(TEXT("/Game/RockEnv_Pack/Instancials/Rock/MI_Rock_2.MI_Rock_2"));
	if (Rock) Rock->SetScalarParameterValue(TEXT("Texture UV"), 5.f);
	Install(Tall, Rock, true);
	Install(Wide, Rock, true);
	Install(Slab, Rock, true);
}

void BuildIntactVentDetails(USceneComponent& Parent, const FOrbitalTerrain& Terrain, float RadiusCm, bool bPreview,
	UMaterialInstanceDynamic** OutVentGlowMID)
{
	AActor* Owner = Parent.GetOwner();
	const double Unit = double(RadiusCm) / ReferenceRadius;
	const double VentH = double(Terrain.Offset(VentDir)) / Unit;
	const double VentSurfaceR = ReferenceRadius + VentH;
	const FTransform VentSite(FRotationMatrix::MakeFromZX(VentDir, FVector::ForwardVector).ToQuat(),
		VentDir * (VentSurfaceR * Unit), FVector(Unit));

	const EObjectFlags Flags = bPreview ? (RF_Transient | RF_DuplicateTransient | RF_TextExportTransient) : RF_Transient;
	auto Install = [&](USceneComponent& TargetParent, const FTransform& LocalFrame, FBatch& Batch,
		UMaterialInterface* Material, bool bBlocks, FName ExtraTag = NAME_None)
	{
		if (!Batch.Mesh || Batch.Parts.IsEmpty()) return;
		auto* ISM = NewObject<UOrbitalLocalISM>(Owner, NAME_None, Flags);
#if WITH_EDITORONLY_DATA
		ISM->bIsEditorOnly = bPreview;
#endif
		ISM->ComponentTags.Add(TEXT("CalderaRift"));
		ISM->ComponentTags.Add(VentTag);
		if (!ExtraTag.IsNone()) ISM->ComponentTags.Add(ExtraTag);
		if (bBlocks && !bPreview) ISM->ComponentTags.Add(SolidTag);
		ISM->SetMobility(EComponentMobility::Movable);
		ISM->SetupAttachment(&TargetParent);
		ISM->SetStaticMesh(Batch.Mesh);
		if (Material) ISM->SetMaterial(0, Material);
		ISM->SetCanEverAffectNavigation(false);
		ISM->SetGenerateOverlapEvents(false);
		ISM->SetCollisionProfileName(bBlocks && !bPreview ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
		ISM->SetAffectDistanceFieldLighting(false);
		ISM->SetVisibleInRayTracing(false);
		ISM->SetCastShadow(bBlocks);
		for (FTransform& Part : Batch.Parts) Part = Part * LocalFrame;
		ISM->AddInstances(Batch.Parts, false, false, false);
		ISM->RegisterComponent();
	};

	UMaterialInterface* GlowBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow"));
	UMaterialInstanceDynamic* VentGlow = GlowBase ? UMaterialInstanceDynamic::Create(GlowBase, Owner) : nullptr;
	if (VentGlow)
	{
		VentGlow->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(1.0f, 0.42f, 0.06f));
		VentGlow->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(0.75f, 0.14f, 0.01f));
		VentGlow->SetScalarParameterValue(TEXT("EmissiveStrength"), 5.5f);
		VentGlow->SetScalarParameterValue(TEXT("FlowSpeed"), 0.35f);
	}
	if (OutVentGlowMID) *OutVentGlowMID = VentGlow;

	UMaterialInterface* RockBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RockEnv_Pack/Instancials/Rock/MI_Rock_2.MI_Rock_2"));
	UMaterialInstanceDynamic* RockMat = RockBase ? UMaterialInstanceDynamic::Create(RockBase, Owner) : nullptr;
	if (RockMat) RockMat->SetScalarParameterValue(TEXT("Texture UV"), 5.f);

	FBatch GlowPlug(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	FBatch GlowCracks(TEXT("/Engine/BasicShapes/Cube.Cube"));
	FBatch RimRocksA(TEXT("/Game/RockEnv_Pack/Meshes/Cliff_Rocks/SM_Cliff_Rock_3.SM_Cliff_Rock_3"));
	FBatch RimRocksB(TEXT("/Game/RockEnv_Pack/Meshes/Cliff_Rocks/SM_Cliff_Rock_4.SM_Cliff_Rock_4"));

	// Molten glowing floor pocket at the bottom of the borehole.
	GlowPlug.Add({0.0, 0.0, -(VentDepthM - 0.5)}, {8.8, 8.8, 2.4});

	// 8 vertical glowing magma fissure ribs lining the lower shaft wall.
	for (int32 I = 0; I < 8; ++I)
	{
		const double A = UE_TWO_PI * double(I) / 8.0;
		const FQuat Q(FVector::UpVector, A);
		const FVector Pos(FMath::Cos(A) * 5.2, FMath::Sin(A) * 5.2, -24.0);
		GlowCracks.Add(Pos, {0.42, 0.55, 22.0}, Q);
	}

	// 8 glowing radial hairline fissures on the crater rim & surrounding crust (clearly visible from orbit).
	FRandomStream Rng(0x7E47);
	for (int32 I = 0; I < 8; ++I)
	{
		const double BaseA = UE_TWO_PI * double(I) / 8.0 + Rng.FRandRange(-0.12f, 0.12f);
		for (int32 Seg = 0; Seg < 3; ++Seg)
		{
			const double R0 = 8.2 + Seg * 5.4;
			const double R1 = R0 + 5.8;
			const double Ang = BaseA + Rng.FRandRange(-0.18f, 0.18f);
			const double Rm = (R0 + R1) * 0.5;
			const FVector Pos(FMath::Cos(Ang) * Rm, FMath::Sin(Ang) * Rm, 2.2 - Seg * 0.9);
			const FQuat Q = FRotator(-6.0 + Seg * 1.5, FMath::RadiansToDegrees(Ang), 0.0).Quaternion();
			GlowCracks.Add(Pos, {R1 - R0, 0.65 - Seg * 0.12, 0.75}, Q);
		}
	}

	// 10 jagged basalt boulders framing the borehole lip (clear of the 6.8m opening!).
	for (int32 I = 0; I < 10; ++I)
	{
		const double A = UE_TWO_PI * double(I) / 10.0 + Rng.FRandRange(-0.15f, 0.15f);
		const double Dist = Rng.FRandRange(12.8f, 18.2f);
		const double ScaleW = Rng.FRandRange(3.2f, 5.8f);
		const double ScaleH = Rng.FRandRange(2.4f, 5.2f);
		const FVector Pos(FMath::Cos(A) * Dist, FMath::Sin(A) * Dist, 1.4 + ScaleH * 0.15);
		const FQuat Q = FRotator(Rng.FRandRange(-16.f, 16.f), FMath::RadiansToDegrees(A) + Rng.FRandRange(-45.f, 45.f), Rng.FRandRange(-18.f, 18.f)).Quaternion();
		(I % 2 ? RimRocksA : RimRocksB).Add(Pos, {ScaleW, ScaleW * 0.78, ScaleH}, Q);
	}

	Install(Parent, VentSite, GlowPlug, VentGlow, false);
	Install(Parent, VentSite, GlowCracks, VentGlow, false);
	Install(Parent, VentSite, RimRocksA, RockMat, false);
	Install(Parent, VentSite, RimRocksB, RockMat, false);
}

void BuildShatteredCoreAndDebris(USceneComponent& CoreParent, USceneComponent& DebrisParent, float RadiusCm, bool bPreview)
{
	AActor* Owner = CoreParent.GetOwner();
	const double Unit = double(RadiusCm) / ReferenceRadius;
	const FTransform PlanetScale(FQuat::Identity, FVector::ZeroVector, FVector(Unit));
	const EObjectFlags Flags = bPreview ? (RF_Transient | RF_DuplicateTransient | RF_TextExportTransient) : RF_Transient;

	auto Install = [&](USceneComponent& TargetParent, FBatch& Batch, UMaterialInterface* Material,
		bool bBlocks, FName ExtraTag = NAME_None)
	{
		if (!Batch.Mesh || Batch.Parts.IsEmpty()) return;
		auto* ISM = NewObject<UOrbitalLocalISM>(Owner, NAME_None, Flags);
#if WITH_EDITORONLY_DATA
		ISM->bIsEditorOnly = bPreview;
#endif
		ISM->ComponentTags.Add(TEXT("CalderaRift"));
		if (!ExtraTag.IsNone()) ISM->ComponentTags.Add(ExtraTag);
		if (bBlocks && !bPreview) ISM->ComponentTags.Add(SolidTag);
		ISM->SetMobility(EComponentMobility::Movable);
		ISM->SetupAttachment(&TargetParent);
		ISM->SetStaticMesh(Batch.Mesh);
		if (Material) ISM->SetMaterial(0, Material);
		ISM->SetCanEverAffectNavigation(false);
		ISM->SetGenerateOverlapEvents(false);
		ISM->SetCollisionProfileName(bBlocks && !bPreview ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
		ISM->SetAffectDistanceFieldLighting(false);
		ISM->SetVisibleInRayTracing(false);
		ISM->SetCastShadow(bBlocks);
		for (FTransform& Part : Batch.Parts) Part = Part * PlanetScale;
		ISM->AddInstances(Batch.Parts, false, false, false);
		ISM->RegisterComponent();
	};

	auto Finish = [Owner](const TCHAR* Path)
	{
		auto* Base = LoadObject<UMaterialInterface>(nullptr, Path);
		if (!Base) UE_LOG(LogERWFC, Error, TEXT("[Orbital] Missing Caldera finish %s"), Path);
		return Base ? UMaterialInstanceDynamic::Create(Base, Owner) : nullptr;
	};

	auto* Stone = Finish(TEXT("/Game/Orbital/Materials/M_OrbitalAshlar.M_OrbitalAshlar"));
	if (Stone) Stone->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.055f, .047f, .046f));
	auto* AmberGlow = Finish(TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow"));
	if (AmberGlow)
	{
		AmberGlow->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(1.f, .46f, .08f));
		AmberGlow->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(.58f, .19f, .02f));
		AmberGlow->SetScalarParameterValue(TEXT("EmissiveStrength"), 3.6f);
		AmberGlow->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
	}
	auto* BlueGlow = Finish(TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow"));
	if (BlueGlow)
	{
		BlueGlow->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(.42f, .72f, 1.f));
		BlueGlow->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(.14f, .34f, .82f));
		BlueGlow->SetScalarParameterValue(TEXT("EmissiveStrength"), 3.8f);
		BlueGlow->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
	}
	auto* Marble = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/Architecture/MI_Marble_1.MI_Marble_1"));
	auto* Rock = Finish(TEXT("/Game/RockEnv_Pack/Instancials/Rock/MI_Rock_2.MI_Rock_2"));
	if (Rock) Rock->SetScalarParameterValue(TEXT("Texture UV"), 5.f);

	// 1. Layer 3: Tilted Monolith Cube Core at planet center (0,0,0).
	FBatch CoreSolid, CoreInlay, CoreLamps;
	CoreSolid.Add(FVector::ZeroVector, FVector(2.0 * HeartHalfSize), Heart);
	const FVector Axes[] = {Heart.GetAxisX(), Heart.GetAxisY(), Heart.GetAxisZ()};
	for (int32 Axis = 0; Axis < 3; ++Axis)
	for (double Side : {-1., 1.})
	{
		const FQuat Q = FRotationMatrix::MakeFromZX(Axes[Axis] * Side, Axes[(Axis + 1) % 3]).ToQuat();
		for (int32 J = 0; J < 4; ++J)
		{
			const FQuat Edge = Q * FQuat(FVector::UpVector, J * UE_HALF_PI);
			CoreLamps.Add(Edge.RotateVector({0, 36, HeartHalfSize + 0.15}), {72, 1.1, 0.45}, Edge);
			CoreInlay.Add(Edge.RotateVector({-17, 29, HeartHalfSize + 0.40}), {23, 3.0, 1.0}, Edge);
		}
	}
	Install(CoreParent, CoreSolid, Stone, true, CoreTag);
	Install(CoreParent, CoreInlay, Marble, false, CoreTag);
	Install(CoreParent, CoreLamps, AmberGlow, false, CoreTag);

	// 2. Ejected rock debris wakes around Layer 0 ruptures (strictly clear of anchors & breach flight lanes).
	FBatch Tall(TEXT("/Game/RockEnv_Pack/Meshes/Cliff_Rocks/SM_Cliff_Rock_4.SM_Cliff_Rock_4"));
	FBatch Wide(TEXT("/Game/RockEnv_Pack/Meshes/Cliff_Rocks/SM_Cliff_Rock_9.SM_Cliff_Rock_9"));
	FBatch Slab(TEXT("/Game/RockEnv_Pack/Meshes/Cliff_Rocks/SM_Cliff_Rock_3.SM_Cliff_Rock_3"));
	FBatch RimAmber, RimBlue;

	const double AnchorCos = FMath::Cos(FMath::DegreesToRadians(18.0));
	const double BreachCos = FMath::Cos(FMath::DegreesToRadians(14.0));
	auto IsClearForDebris = [&](const FVector& Dir) -> bool
	{
		if ((Dir | (-FVector::ForwardVector)) > AnchorCos || (Dir | FVector::UpVector) > AnchorCos) return false;
		for (const FVector& M : MonolithDirs) if ((Dir | M) > AnchorCos) return false;
		for (const FVector& B : Layer0Breaches) if ((Dir | B) > BreachCos) return false;
		return true;
	};

	FRandomStream Scatter(0xCA1D);
	for (int32 K = 0; K < int32(UE_ARRAY_COUNT(Layer0Breaches)); ++K)
	{
		const FVector Out = Layer0Breaches[K];
		FVector Along, Across;
		Out.FindBestAxisVectors(Along, Across);
		for (int32 J = 0; J < 16; ++J)
		{
			const double Ang = UE_TWO_PI * double(J) / 16.0 + Scatter.FRandRange(-0.2f, 0.2f);
			const double ConeRad = FMath::DegreesToRadians(Scatter.FRandRange(18.f, 34.f));
			const FVector Dir = (Out * FMath::Cos(ConeRad)
				+ (Along * FMath::Cos(Ang) + Across * FMath::Sin(Ang)) * FMath::Sin(ConeRad)).GetSafeNormal();
			if (!IsClearForDebris(Dir)) continue;
			const double R = Scatter.FRandRange(298.f, 375.f);
			const double Size = Scatter.FRandRange(11.f, 36.f) * (J % 4 == 0 ? 1.35 : 0.72);
			const FQuat Q = FRotationMatrix::MakeFromZX(Dir, Along).ToQuat()
				* FRotator(Scatter.FRandRange(-42.f, 42.f), K * 37. + J * 19., J * 43.).Quaternion();
			(J % 3 == 0 ? Slab : (J % 2 ? Wide : Tall)).Add(Dir * R, {Size, Size * 0.68, Size * 0.50}, Q);
		}
	}

	// Subtle wayfinding breach rim accents (18..24 deg off breach axis so the inner 16 deg tunnel is 100% open).
	auto AddBreachRing = [&](const FVector& BreachAxis, double RadiusM, FBatch& GlowBatch, bool bWithTeeth)
	{
		FVector X, Y;
		BreachAxis.FindBestAxisVectors(X, Y);
		for (int32 I = 0; I < 6; ++I)
		{
			const double Ang = UE_TWO_PI * double(I) / 6.0 + 0.25;
			const double Cone = FMath::DegreesToRadians(20.5);
			const FVector Tangent = X * FMath::Cos(Ang) + Y * FMath::Sin(Ang);
			const FVector Dir = (BreachAxis * FMath::Cos(Cone) + Tangent * FMath::Sin(Cone)).GetSafeNormal();
			const FQuat Q = FRotationMatrix::MakeFromZX(Dir, BreachAxis ^ Tangent).ToQuat();
			GlowBatch.Add(Dir * RadiusM, {10.5, 1.3, 1.1}, Q);
			if (bWithTeeth && I % 2 == 0)
			{
				Tall.Add(Dir * (RadiusM - 4.0), {8.5, 7.0, 16.0},
					Q * FRotator(14.0, I * 37.0, -8.0).Quaternion());
			}
		}
	};
	for (const FVector& B : Layer1Breaches) AddBreachRing(B, ShellRadii[1], RimAmber, true);
	for (const FVector& B : Layer2Breaches) AddBreachRing(B, ShellRadii[2], RimBlue, false);

	Install(DebrisParent, Tall, Rock, true);
	Install(DebrisParent, Wide, Rock, true);
	Install(DebrisParent, Slab, Rock, true);
	Install(DebrisParent, RimAmber, AmberGlow, false);
	Install(DebrisParent, RimBlue, BlueGlow, false);
}
}
