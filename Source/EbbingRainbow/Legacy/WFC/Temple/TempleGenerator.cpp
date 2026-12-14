// Copyright Epic Games, Inc. All Rights Reserved.
#include "Legacy/WFC/Temple/TempleGenerator.h"
#include "Legacy/WFC/Temple/TemplePlan.h"
#include "Legacy/WFC/Temple/TempleVista.h"
#include "Legacy/WFC/Shared/ERArenaAtmosphere.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Core/ERLog.h"

namespace ER::Temple
{
namespace
{
	enum EBatch { Structure, Wall, Recess, Light, Plinth, Bronze, Water, Prism,
		DistantWhite, DistantBlack, DistantPrism, Orbit, Tree, Flowers, Vault, Wing, Lattice, BatchCount };

	struct FBuilder
	{
		const FPlan& Plan;
		FRandomStream Detail;
		TArray<FTransform> Parts[BatchCount];
		TArray<TPair<FVector,FVector>> Links;
		TArray<FVector> Midpoints;

		FBuilder(const FPlan& InPlan, int32 Seed)
			: Plan(InPlan), Detail(Seed ^ 0x5A7C32) {}

		void Box(EBatch Mat, FVector At, FVector Size, FQuat Rotation = FQuat::Identity)
		{
			Parts[Mat].Emplace(Rotation,At,Size / 100.);
		}

		// All horizontal surfaces use the same physical extents as their collision.
		void Span(int32 I, int32 J)
		{
			if (Plan.Courts[I].Level > Plan.Courts[J].Level) Swap(I,J);
			const FVector A = Plan.Location(I), B = Plan.Location(J);
			const int32 D = (I / Side == J / Side ? 0 : 1) + (I > J ? 2 : 0);
			const FFootprint& From = Plan.Footprints[I];
			const FFootprint& To = Plan.Footprints[J];
			const FVector Axis = (B-A).GetSafeNormal2D();
			const FVector Start = A + Axis*From.Reach[D], End = B - Axis*To.Reach[D^2];
			const FVector Mid = (Start+End)*.5;
			const FQuat Facing = Axis.Rotation().Quaternion();
			const FVector Across = FVector::CrossProduct(FVector::UpVector,Axis);
			const float Length = FVector::Dist2D(Start,End);
			const float Mouth = FMath::Min(From.Mouth(D),To.Mouth(D^2));
			const bool bStair = B.Z > A.Z;
			const bool bAxis = I / Side == 2 && J / Side == 2;
			const bool bLong = Length > Pitch;
			const bool bGallery = !bLong && !bStair && (Plan.Layout == ELayout::Cloister ||
				(Plan.Layout == ELayout::Nave && bAxis) || Detail.FRand() < .32f);
			const float Width = FMath::Min(Mouth, bLong ? 360.f : bGallery ? 1080.f :
				(bAxis ? 620.f : (bStair ? 440.f : 320.f) + Detail.RandRange(0,3)*40.f));
			const int32 Steps = bStair ? 14 : 1;
			for (int32 S = 0; S < Steps; ++S)
			{
				const float Height = (B.Z-A.Z)*(S+1)/Steps;
				const FVector P = Start + Axis*((S+.5f)*Length/Steps);
				Box(Structure,P+FVector(0,0,Height-42),FVector(Length/Steps,Width,84),Facing);
				if (bStair && (S == 0 || S == Steps-1))
					Box(Bronze,P+FVector(0,0,Height+.4),FVector(7,Width-16,.8),Facing);
			}
			Links.Emplace(A,B);
			Midpoints.Add(Mid);
			// The 10x4 m Blender kit has its origin at the upper mating face.
			// Only the lower of two stacked decks may carry a deep support.
			const bool bHighCrossing = bLong && (I+J)/2 == Center && A.Z > 0;
			if (!bStair && !bHighCrossing && Length >= 350)
			{
				const EBatch Kit = bLong ? Lattice : (bGallery || Width >= 520 ? Vault : Wing);
				const float DepthScale = FMath::Clamp(Length/1000.f,.45f,1.45f);
				Parts[Kit].Emplace(Facing,Mid-FVector(0,0,84),FVector(Length/1000.f,Width/400.f,DepthScale));
				for (int32 S : {-1,1})
					Box(Bronze,Mid+Across*(S*(Width*.5-28))+FVector(0,0,.5),{Length,6,1},Facing);
				return;
			}
			if (bGallery)
			{
				Box(Wall,Mid-FVector(0,0,103),{Length,Width,38},Facing);
				Box(Recess,Mid-FVector(0,0,134),{Length+24,Width-42,24},Facing);
				Box(Wall,Mid-FVector(0,0,180),{Length,Width-18,68},Facing);
				return;
			}
			const FQuat Slope = (End-Start).Rotation().Quaternion();
			for (float Sign : {-1.f,1.f})
			{
				const FVector Edge = Mid + Sign*Across*(Width*.5f-35.f);
				Box(Recess,Edge-FVector(0,0,94),{FVector::Dist(Start,End),42,72},Slope);
				if (!bStair)
				{
					Box(Light,Edge-FVector(0,0,88),{Length,48,5},Facing);
					Box(Bronze,Edge+FVector(0,0,.5),{Length,6,1},Facing);
				}
			}
		}

		void Garden(FVector P)
		{
			Box(Structure,P+FVector(0,0,33),{288,288,66});
			Box(Recess,P+FVector(0,0,67),{268,268,3});
			for (int32 S : {-1,1})
			{
				Box(Wall,P+FVector(138*S,0,72),{12,288,12});
				Box(Wall,P+FVector(0,138*S,72),{264,12,12});
				Box(Bronze,P+FVector(145*S,0,54),{3,288,8});
			}
			// The asymmetric crown leans out over the edge, away from the walking cross.
			const float Yaw = (P.Y > 3800 ? 45 : -45) + Detail.FRandRange(-18,18);
			Parts[Tree].Emplace(FRotator(0,Yaw,0),P+FVector(0,0,64),FVector(Detail.FRandRange(.91f,1.12f)));
			for (int32 N = 0; N < 23; ++N)
			{
				const float Angle = N*2.39996f;
				const float Radius = Detail.FRandRange(60,111);
				const FVector Foot = P+FVector(FMath::Cos(Angle)*Radius,FMath::Sin(Angle)*Radius,66);
				const float H = Detail.FRandRange(38,72);
				Parts[Flowers].Emplace(FRotator(0,Detail.FRand()*360,0),Foot,FVector(H));
			}
		}

		void Basin(FVector P, int32 S)
		{
			// A single oblong pool at the outer edge. The dark lip is solid;
			// only its inset water plane carries a small animated normal.
			P += FVector(0,S*405,0);
			Box(Structure,P+FVector(0,0,32),{940,248,64});
			Box(Water,P+FVector(0,0,65),{904,212,3});
			for (int32 K : {-1,1})
			{
				Box(Recess,P+FVector(0,K*115,69),{940,18,10});
				Box(Recess,P+FVector(K*461,0,69),{18,212,10});
				Box(Bronze,P+FVector(0,K*115,75),{916,4,2});
			}
			// Small bronze spillway; leave most of the surface still and empty.
			Box(Bronze,P+FVector(-338,S*90,86),{54,64,28});
			Box(Light,P+FVector(-338,S*57,81),{42,2,4});
		}

		void Dial(FVector P, const FFootprint& F)
		{
			// Segmented rings are flush with the deck. A single peripheral blade
			// casts the moving viewpoint's reference shadow across the markings.
			constexpr int32 N = 48;
			for (int32 K = 0; K < N; ++K)
			{
				const FQuat Turn(FVector::UpVector,2*PI*K/N);
				const FVector Ray = Turn.RotateVector(FVector::ForwardVector);
				const bool bCardinal = K%12 == 0;
				Box(K%3 == 0 ? Bronze : Recess,P+Ray*232+FVector(0,0,.6),{10,29,1.2},Turn);
				Box(Bronze,P+Ray*260+FVector(0,0,.6),{bCardinal ? 38. : 14.,bCardinal ? 8. : 4.,1.2},Turn);
			}
			const int32 X = F.Reach[0] > F.Reach[2] ? 0 : 2;
			const int32 Y = F.Reach[1] > F.Reach[3] ? 1 : 3;
			if (F.Reach[X] < 412 || F.Reach[Y] < 412) return;
			const FVector Base = P+FVector((X == 0 ? 1 : -1)*(F.Reach[X]-84),(Y == 1 ? 1 : -1)*(F.Reach[Y]-84),0);
			Box(Structure,Base+FVector(0,0,192),{86,96,384});
			Box(Bronze,Base+FVector(0,0,399),{86,96,30});
			Box(Recess,Base+FVector(-44,0,204),{4,15,344});
		}

		void Foundation(int32 I)
		{
			const FFootprint& F = Plan.Footprints[I];
			const FVector C = Plan.Location(I)+FVector((F.Reach[0]-F.Reach[2])*.5,(F.Reach[1]-F.Reach[3])*.5,0);
			const float W = F.Width(), H = F.Depth();
			const float CX = FMath::Abs(F.CutX), CY = FMath::Abs(F.CutY);
			auto Slab = [&](FVector At, float X, float Y)
			{
				Box(Structure,At-FVector(0,0,52),{X,Y,104});
				Box(Recess,At-FVector(0,0,114),{X-24,Y-24,20});
				Box(Wall,At-FVector(0,0,149),{X-8,Y-8,50});
			};
			Slab(C-FVector(F.CutX*.5,0,0),W-CX,H);
			if (CX)
				Slab(C+FVector(FMath::Sign(F.CutX)*(W-CX)*.5,-F.CutY*.5,0),CX,H-CY);

			// Keep the base inside the cut. Short drops read as cantilevers among
			// the longer buttresses instead of repeating a column under every deck.
			const FVector Stem = C-FVector(F.CutX*.5,0,0);
			const float Drop = Detail.RandRange(6,12)*240.f;
			const float X = W-CX-72, Y = H-72;
			const bool bCantilever = F.Area() < 620000 && I != West && I != East;
			const int32 Tiers = bCantilever ? 4 : Detail.RandRange(1,3);
			for (int32 K = 0; K < Tiers; ++K)
				Box(Wall,Stem-FVector(0,0,211+74*K),{X-68*K,Y-68*K,74});
			const float Base = 174+Tiers*74;
			if (bCantilever)
			{
				Box(Bronze,Stem-FVector(0,0,Base+6),{X-258,Y-258,12});
				return;
			}
			const float U = X-68*(Tiers-1), V = Y-68*(Tiers-1);
			if (I == Plan.Basin || I == Plan.Garden || Detail.FRand() < .32f)
			{
				Box(Plinth,Stem-FVector(0,0,Base+Drop*.5),{U*.79,V*.79,Drop});
				for (int32 K = -2; K <= 2; ++K)
					Box(Wall,Stem+FVector(K*U*.17,-V*.40,-Base-Drop*.42),{U*.11,52,Drop*.84});
				return;
			}
			for (int32 S : {-1,1})
				Box(Plinth,Stem+FVector(S*U*.23,0,-Base-Drop*.5),{U*.4,V*.81,Drop});
			Box(Recess,Stem-FVector(0,0,Base+Drop*.44),{U*.12,V*.68,Drop*.88});
		}

		void Court(int32 I)
		{
			const FVector P = Plan.Location(I);
			const FFootprint& F = Plan.Footprints[I];
			Foundation(I);
			const int32 S = I / Side < 2 ? -1 : 1;
			if (I == Plan.Garden)
			{
				Garden(P+FVector(F.Reach[0]-167,S*(F.Reach[S < 0 ? 3 : 1]-167),0));
				return;
			}
			if (I == Plan.Basin) { Basin(P,S); return; }
			if (I == Plan.Sundial) { Dial(P,F); return; }
			if (I == West || I == East)
			{
				// Bronze thresholds mark the two deployment aprons.
				for (int32 K : {-1,1})
				{
					Box(Bronze,P+FVector(0,K*433,.6),{632,12,1.2});
					Box(Recess,P+FVector(0,K*458,.6),{374,6,1.2});
				}
				return;
			}

			if (I == Center)
			{
				for (int32 SideSign : {-1,1})
				{
					const float X = SideSign*(F.Reach[SideSign > 0 ? 0 : 2]-80);
					const float H = SideSign < 0 ? 585.f : 803.f;
					const float Y = (F.Reach[1]-F.Reach[3])*.5f;
					for (int32 K : {-1,1})
					{
						const FVector Foot = P+FVector(X,K*(F.Reach[K > 0 ? 1 : 3]-76),0);
						Box(Structure,Foot+FVector(0,0,H*.5),{98,108,H});
						Box(Bronze,Foot+FVector(0,0,H-45),{102,112,21});
					}
					Box(Wall,P+FVector(X,Y,H+46),{114,F.Depth()-22.,92});
					Box(Light,P+FVector(X,Y,H-3),{8,F.Depth()-265.,6});
				}
				return;
			}

			// Reserve the centre and stair mouths. Place the furnishing along a
			// sufficiently deep *closed* edge first, otherwise use one intact corner.
			const int32 Rotation = Detail.RandRange(0,3);
			for (int32 K = 0; K < 4; ++K)
			{
				const int32 D = (Rotation+K)%4;
				if (Plan.HasExit(I,D) || F.Reach[D] < 424) continue;
				const FQuat R = FRotator(0,D*90,0).Quaternion();
				const FVector Edge = P+R.RotateVector(FVector(F.Reach[D]-87,0,0));
				const bool bScreen = (D < 2 && I / Side >= 2 && Detail.FRand() < .46f);
				if (bScreen)
				{
					for (int32 N = -1; N <= 1; ++N)
					{
						const float Height = 350+N*96;
						const FVector Base = Edge+R.RotateVector({0,N*132.,0});
						Box(Structure,Base+FVector(0,0,Height*.5),{84,96,Height},R);
						Box(Bronze,Base+FVector(0,0,Height+4),{84,96,8},R);
					}
				}
				else
				{
					const float Width = FMath::Min(Detail.RandRange(3,6)*80,F.Mouth(D)-80);
					Box(Structure,Edge+FVector(0,0,65),{122,Width,130},R);
					Box(Plinth,Edge+FVector(0,0,136),{130,Width+8,12},R);
					Box(Bronze,Edge+R.RotateVector({-62,0,105}),{4,Width-24,7},R);
				}
				return;
			}
			if (F.Area() < 560000) return;
			for (int32 K = 0; K < 4; ++K)
			{
				const int32 Q = (Rotation+K)%4;
				const int32 X = Q%2 ? 1 : -1, Y = Q < 2 ? 1 : -1;
				if (F.CutX*X > 0 && F.CutY*Y > 0) continue;
				const int32 A = F.Reach[X > 0 ? 0 : 2], B = F.Reach[Y > 0 ? 1 : 3];
				if (A < 440 || B < 382) continue;
				const FVector Base = P+FVector(X*(A-101),Y*(B-76),0);
				Box(Structure,Base+FVector(0,0,93),{152,98,186});
				Box(Bronze,Base+FVector(0,0,191),{152,98,10});
				return;
			}
		}

		void Build()
		{
			for (int32 I = 0; I < Count; ++I)
			{
				const FTile T = Plan.Courts[I];
				if (!T.Ports) continue;
				Court(I);
				for (int32 D : {0,1})
					if (T.Open(D)) Span(I,Neighbor(I,D));
			}
			for (const FIntPoint& Edge : Plan.Spans) Span(Edge.X,Edge.Y);
			Sanctuary();
		}

		// The unreachable sanctuary is across a moat, beyond the edge of the
		// board. Its sightline continues the nave, or turns along the low gallery.
		void Sanctuary()
		{
			const bool bNorth = Plan.Layout == ELayout::Crossing ? Plan.Courts[7].Level == 0 :
				(Plan.Layout == ELayout::Cloister && Detail.FRand() < .5f);
			const FQuat Facing = FRotator(0,bNorth ? 90 : 0,0).Quaternion();
			const FVector Origin(3800,3800,0);
			auto Place = [&](EBatch Mat, FVector At, FVector Size, FQuat R = FQuat::Identity)
			{
				Box(Mat,Origin+Facing.RotateVector(At),Size,Facing*R);
			};
			const float Altar = 5650;
			const int32 Pairs = Detail.RandRange(3,5);
			const float Crown = Plan.Layout == ELayout::Nave ? 3420 : 2880;
			for (int32 S : {-1,1})
			{
				// Enormous paired blades; a shaft of warm light splits the apse.
				Place(Wall,{Altar+1250,S*888.,Crown-3060},{850,1740,6120});
				Place(Recess,{Altar+810,S*888.,Crown-3060},{32,1540,5920});
				Place(Light,{Altar+800,S*43.,Crown-2950},{55,12,5470});
				for (int32 K = 0; K < Pairs; ++K)
				{
					const float Top = Crown-600-K*320;
					const FVector Post(Altar-K*340,S*(1370+K*420),Top-2480);
					Place(Wall,Post,{300,330,4960});
					Place(Recess,Post-FVector(151,0,20),{8,38,4670});
				}
				// One broken cloister and one distant, staggered choir of fins.
				// Open intervals reveal the mist instead of enclosing the whole board.
				if (S > 0)
				{
					const float Height = Detail.RandRange(9,14)*120.f;
					const float Run = Detail.RandRange(4,6)*415.f;
					for (int32 J = 0; J < 4; ++J)
					{
						const float X = 2560-J*Run/3;
						Place(Wall,{X,4820,Height-2180},{185,470,4360});
						Place(Bronze,{X,4820,Height-84},{192,480,22});
					}
					Place(Wall,{2560-Run*.5,4820,Height+103},{Run+416,540,206});
					Place(Recess,{2560-Run*.5,4820,Height+227},{Run+180,475,42});
					for (int32 K = 0; K < 17; ++K)
						Place(Wall,{2330-Run-K*89,4820,Height-210.-K*74},{90,424,190});
				}
				else
				{
					const int32 Fins = Detail.RandRange(4,7);
					for (int32 K = 0; K < Fins; ++K)
					{
						const float X = 3050-365*K;
						const float H = 1520-181*K;
						const float Y = -5320-88*K;
						Place(Plinth,{X,Y,H-2550},{187,722,5100});
						Place(Wall,{X,Y,H+24},{205,754,48});
					}
				}
			}
			// Receding thresholds and a stair descending into the void.
			for (int32 K = 0; K < 3; ++K)
			{
				const float X = Altar+490-K*388;
				const float H = Crown-400-K*215;
				const float W = 1190-K*114;
				for (int32 S : {-1,1})
					Place(Wall,{X,S*W,H-2260},{225,156,4520});
				Place(Wall,{X,0,H+84},{225,W*2+156,168});
			}
			for (int32 K = 0; K < 32; ++K)
				Place(Wall,{Altar+600-K*62,0,-450.-K*38},{62,1630+12.*K,980});

			// Annular stone voussoirs with a fine luminous inner reveal.
			const float R = Plan.Layout == ELayout::Nave ? 735 : 620;
			constexpr int32 Segments = 64;
			for (int32 K = 0; K < Segments; ++K)
			{
				const float A = K*2*PI/Segments;
				const FQuat Turn(FVector::ForwardVector,A);
				const FVector Radial = Turn.RotateVector(FVector::UpVector);
				const FVector Hub(Altar-650,0,1300);
				Place(Wall,Hub+Radial*R,{126,(R+33)*2*PI/Segments,76},Turn);
				Place(Prism,Hub+Radial*(R-43),{38,(R-37)*2*PI/Segments,12},Turn);
			}
			Place(Recess,{Altar-675,0,1300},{164,164,516},FQuat(FVector::UpVector,PI*.25));
			Place(Light,{Altar-796,0,1300},{14,14,468});
			if (Plan.Layout == ELayout::Cloister)
			{
				// Negative centre: a sunken, stepped light well with a suspended seal.
				for (int32 K = 0; K < 5; ++K)
				{
					const float W = 874-K*125;
					for (int32 S : {-1,1})
					{
						Place(Wall,{S*W,0,-180.-K*150},{120,2*W+120,150});
						Place(Wall,{0,S*W,-180.-K*150},{2*W-120,120,150});
					}
				}
				Place(Light,{0,0,-990},{718,718,32});
				Place(Recess,{0,0,270},{306,306,306},FRotator(35,45,0).Quaternion());
			}
		}
	};
}
}

void ATempleGenerator::ClearGenerated()
{
	for (auto& Comp : Batches)
		if (IsValid(Comp)) Comp->DestroyComponent();
	Batches.Reset();
	for (auto& Actor : Atmosphere)
		if (IsValid(Actor)) Actor->Destroy();
	Atmosphere.Reset();
	LastResult = FWFCGenerationResult();
}

bool ATempleGenerator::Generate(const FWFCGenerationRequest& Request)
{
	using namespace ER::Temple;
	ClearGenerated();
	const double Start = FPlatformTime::Seconds();
	const int32 Seed = Request.Seed ? Request.Seed : FMath::RandRange(1,MAX_int32/2);
	FPlan Plan;
	if (!Solve(Seed,Plan)) return false;
	FBuilder Builder(Plan,Seed);
	Builder.Build();
	FVista Vista(Seed,Plan.Layout);
	Builder.Parts[DistantWhite] = MoveTemp(Vista.Limestone);
	Builder.Parts[DistantBlack] = MoveTemp(Vista.Ink);
	Builder.Parts[DistantPrism] = MoveTemp(Vista.Spectrum);
	Builder.Parts[Orbit] = MoveTemp(Vista.Suspended);

	auto LoadMat = [](const TCHAR* Path) { return LoadObject<UMaterialInterface>(nullptr,Path); };
	UMaterialInterface* Stone = LoadMat(TEXT("/Game/WFC/Temple/M_TemplePrecast.M_TemplePrecast"));
	UMaterialInterface* Trim = LoadMat(TEXT("/Game/WFC/Temple/M_TempleInlay.M_TempleInlay"));
	UMaterialInterface* Glow = LoadMat(TEXT("/Game/Voxel/Materials/M_Voxel_Glow.M_Voxel_Glow"));
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
	auto* Spectrum = LoadMat(TEXT("/Game/WFC/Temple/M_TempleSpectrum.M_TempleSpectrum"));
	auto* Levitation = LoadMat(TEXT("/Game/WFC/Temple/M_TempleOrbit.M_TempleOrbit"));
	if (!Cube || !Stone || !Glow || !Trim || !Spectrum || !Levitation) return false;

	auto* Deck = UMaterialInstanceDynamic::Create(Stone,this);
	Deck->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.435f,.445f,.455f));
	const FVector Dial = GetActorTransform().TransformPosition(Plan.Location(Plan.Sundial));
	Deck->SetVectorParameterValue(TEXT("PrismOrigin"),FLinearColor(Dial.X,Dial.Y,Dial.Z));
	Deck->SetScalarParameterValue(TEXT("PrismPower"),Vista.Dispersion);
	auto* Chalk = UMaterialInstanceDynamic::Create(Stone,this);
	Chalk->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.62f,.623f,.629f));
	UMaterialInstanceDynamic* Shadow = UMaterialInstanceDynamic::Create(Stone,this);
	Shadow->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.021f,.023f,.028f));
	UMaterialInstanceDynamic* Sun = UMaterialInstanceDynamic::Create(Glow,this);
	Sun->SetVectorParameterValue(TEXT("ColorA"),FLinearColor::White);
	Sun->SetVectorParameterValue(TEXT("ColorB"),FLinearColor::White);
	Sun->SetScalarParameterValue(TEXT("EmissiveStrength"),2.7f);
	Sun->SetScalarParameterValue(TEXT("FlowSpeed"),0.f);
	auto* Base = UMaterialInstanceDynamic::Create(Stone,this);
	Base->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.115f,.122f,.133f));
	auto* Metal = UMaterialInstanceDynamic::Create(Trim,this);
	Metal->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.18f,.176f,.169f));
	auto* Pool = UMaterialInstanceDynamic::Create(Trim,this);
	Pool->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.019f,.033f,.039f));
	Pool->SetScalarParameterValue(TEXT("Metal"),.14f);
	Pool->SetScalarParameterValue(TEXT("Roughness"),.16f);
	Pool->SetScalarParameterValue(TEXT("Ripple"),.065f);
	UMaterialInterface* Surfaces[] = {Deck,Chalk,Shadow,Sun,Base,Metal,Pool,Spectrum,
		Chalk,Shadow,Spectrum,Levitation};
	static_assert(UE_ARRAY_COUNT(Surfaces) == Tree);
	static const TCHAR* const KitPaths[] = {
		TEXT("/Game/WFC/Temple/SM_TempleVault.SM_TempleVault"),
		TEXT("/Game/WFC/Temple/SM_TempleWing.SM_TempleWing"),
		TEXT("/Game/WFC/Temple/SM_TempleLattice.SM_TempleLattice")
	};
	static_assert(UE_ARRAY_COUNT(KitPaths) == BatchCount - Vault);

	for (int32 Slot = 0; Slot < BatchCount; ++Slot)
	{
		auto& Instances = Builder.Parts[Slot];
		if (Instances.IsEmpty()) continue;
		UStaticMesh* Mesh = Cube;
		if (Slot >= Vault)
		{
			Mesh = LoadObject<UStaticMesh>(nullptr,KitPaths[Slot-Vault]);
			if (!Mesh) return false;
		}
		if (Slot == Tree)
		{
			Mesh = LoadObject<UStaticMesh>(nullptr,TEXT("/Game/WFC/Temple/SM_TempleSilverTree.SM_TempleSilverTree"));
			if (!Mesh) return false;
		}
		if (Slot == Flowers)
		{
			Mesh = LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Foliage/Foliage/Flower/SM_Flower_02.SM_Flower_02"));
			if (!Mesh) continue;
			const FBox Bounds = Mesh->GetBoundingBox();
			// Match actual imported height and base pivot, including off-centre flower clumps.
			const FVector Foot(Bounds.GetCenter().X,Bounds.GetCenter().Y,Bounds.Min.Z);
			for (FTransform& T : Instances)
			{
				const float MaxWidth = 76.f;
				const float Scale = FMath::Min(T.GetScale3D().Z / FMath::Max(1.,Bounds.GetSize().Z),
					MaxWidth / FMath::Max(1.,FMath::Max(Bounds.GetSize().X,Bounds.GetSize().Y)));
				T.SetScale3D(FVector(Scale));
				T.AddToTranslation(-T.TransformVector(Foot));
			}
		}
		auto* Comp = NewObject<UInstancedStaticMeshComponent>(this);
		Batches.Add(Comp);
		Comp->SetupAttachment(GetRootComponent());
		Comp->SetStaticMesh(Mesh);
		if (Slot < Tree) Comp->SetMaterial(0,Surfaces[Slot]);
		if (Slot >= DistantWhite && Slot <= Orbit)
		{
			// Never throw a skyline-scale shadow over the playable routes.
			Comp->SetCastShadow(false);
			Comp->SetAffectDistanceFieldLighting(false);
			if (Slot == Orbit) Comp->SetBoundsScale(1.1f);
		}
		Comp->SetCollisionProfileName(Slot == Structure ?
			UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
		Comp->SetCanEverAffectNavigation(Slot == Structure);
		Comp->AddInstances(Instances,false,false,false);
		Comp->RegisterComponent();
	}
	FRandomStream AtmosphereStream(Seed);
	ER::Atmosphere::SpawnVoidAtmosphere(this,AtmosphereStream,Atmosphere);
	// The original arena has only a skylight. Respect a hand-placed key and -Atmo.
	if (GetWorld()->IsGameWorld() && !TActorIterator<ADirectionalLight>(GetWorld()))
	{
		FActorSpawnParameters Spawn;
		Spawn.Owner = this;
		Spawn.ObjectFlags |= RF_Transient;
		const FRotator Angle = Vista.SunAngle;
		if (auto* Key = GetWorld()->SpawnActor<ADirectionalLight>(
			ADirectionalLight::StaticClass(),GetActorLocation(),Angle,Spawn))
		{
			auto* LightComponent = CastChecked<UDirectionalLightComponent>(Key->GetLightComponent());
			LightComponent->SetMobility(EComponentMobility::Movable);
			LightComponent->SetAtmosphereSunLight(false);
			LightComponent->SetLightColor(Vista.SunColor);
			LightComponent->SetIntensity(Vista.SunIntensity);
			LightComponent->SetLightSourceAngle(1.15f);
			Key->SetActorRotation(Angle);
			Atmosphere.Add(Key);
		}
	}

	auto WorldPoint = [&](FVector P) { return GetActorTransform().TransformPosition(P+FVector(0,0,16)); };
	LastResult.GroundNavProbe = WorldPoint(Plan.Location(West));
	for (int32 K = 0; K < Builder.Links.Num(); ++K)
	{
		const auto& Link = Builder.Links[K];
		LastResult.WalkLinks.Emplace(WorldPoint(Link.Key),WorldPoint(Link.Value));
		LastResult.LandingProbes.Add(WorldPoint(Builder.Midpoints[K]));
	}
	int32 NumCourts = 0;
	for (int32 I = 0; I < Count; ++I)
	{
		if (!Plan.Courts[I].Ports) continue;
		++NumCourts;
		const FVector P = Plan.Location(I);
		for (int32 X : {-1,1})
		for (int32 Y : {-1,1})
			LastResult.LandingProbes.Add(WorldPoint(P+FVector(X*LandingOffset,Y*LandingOffset,0)));
	}
	for (int32 X : {1,-1})
	for (int32 Y : {-1,1})
	{
		LastResult.WestFormation.Add(WorldPoint(Plan.Location(West)+FVector(X*180,Y*190,0)));
		LastResult.EastFormation.Add(WorldPoint(Plan.Location(East)+FVector(-X*180,Y*190,0)));
	}
	LastResult.bSuccess = true;
	LastResult.UsedSeed = Seed;
	LastResult.UsedScale = FIntVector(19,19,2);
	LastResult.CellWorldSize = GetCellWorldSize();
	LastResult.ModuleCount = 61;
	LastResult.CellCount = Count;
	LastResult.DurationMs = (FPlatformTime::Seconds()-Start)*1000.;
	UE_LOG(LogERWFC,Log,TEXT("[Temple] Seed=%d layout=%s routes=%s kits=%d/%d/%d courts=%d spans=%d choice=%d/%d score=%d garden=%d dial=%d sky=%d batches=%d in %.2f ms"),
		Seed,Plan.Name(),Plan.RouteName(),Builder.Parts[Vault].Num(),Builder.Parts[Wing].Num(),Builder.Parts[Lattice].Num(),
		NumCourts,Builder.Links.Num(),Plan.Candidate+1,CandidateCount,Plan.CompositionScore(),
		Plan.Garden,Plan.Sundial,Builder.Parts[DistantWhite].Num()+Builder.Parts[DistantBlack].Num(),
		Batches.Num(),LastResult.DurationMs);
	return true;
}
