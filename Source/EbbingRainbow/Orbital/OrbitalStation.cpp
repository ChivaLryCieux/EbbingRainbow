#include "Orbital/OrbitalBuilder.h"
#include "Orbital/OrbitalEditableActors.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Orbital/OrbitalHabitat.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "Core/ERLog.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"

void FOrbitalBuilder::BuildStation(int32 Seed)
{
	// Independent streams: changing a relief pattern must not move another objective.
	Frame = FTransform(FVector(0,0,270));
	Bay(0, Cyan, FRandomStream(Seed ^ 0x61a1));
	Frame = FTransform(FQuat(FVector::ForwardVector, UE_HALF_PI), FVector(3600,1100,520));
	Bay(1, Amber, FRandomStream(Seed ^ 0x61b2));
	Frame = FTransform(FQuat(FVector::ForwardVector, UE_PI), FVector(2000,-1000,1750));
	Bay(2, Violet, FRandomStream(Seed ^ 0x61c3));

	Frame = FTransform::Identity;
	Target({1750,160,470}, Mint);
	// Broken approach, open down the centre from the spawn through the first two cores.
	FRandomStream BridgeRng(Seed ^ 0x22d1);
	for (int32 I = 0; I < 6; ++I)
	{
		const double T = I / 5.;
		Frame = FTransform(FRotator(12*T, 24*T, -65*T), {1110+1410*T, -415+1140*T*T, -66+305*T});
		Box(Basalt, {}, {253,164,54}, true);
		Box(Ivory, {0,-74,-26}, {227,51,74}, true);
		Box(Mint, {0,-65,29}, {165,7,5});
		Box(Gold, {0,56,28}, {246,6,3});
		Box(Glass, {0,78,52}, {210,7,44}, true);
		Box(Gold, {0,78,76}, {216,10,4});
		PanelFace(Basalt, {0,0,-27}, {0,0,-1}, FVector::ForwardVector, -110, -70, 220, 140, 18, 120, BridgeRng);
		if (I % 2 == 1)
		{
			Box(Ivory, {0,0,-58}, {68,140,48});
			Kit(Tetra, {0,-118,95}, FVector(0.28), FRotator(15*I, 40*I, 10).Quaternion());
		}
	}
	Centrifuge(FRandomStream(Seed ^ 0x10af));
	// Match gallery() in model_meridian.py. Both decks share the spindle's
	// angular velocity, so centrifugal acceleration scales with deck radius.
	for (TActorIterator<AStaticMeshActor> It(Stage.GetWorld()); It; ++It)
	{
		if (!It->ActorHasTag(TEXT("Orbital_Meridian"))) continue;
		auto* Hull = It->GetStaticMeshComponent();
		if (!Hull || !Hull->GetStaticMesh()) continue;
		Frame = Hull->GetComponentTransform();
		const FVector Scale = Frame.GetScale3D().GetAbs();
		const auto Deck = [&](double Roof, double Floor, double HalfWidth, const TCHAR* Name)
		{
			if (auto* Field = Zone())
			{
				Field->ConfigureRingZone(Roof*Scale.Y, Floor*Scale.Y, HalfWidth*Scale.X,
					.86f * Floor/68600., 5, Name, FLinearColor::White);
			}
		};
		Deck(66400., 68600., 2000., TEXT("子午外环"));
		Deck(34100., 35300., 1200., TEXT("子午内环"));
	}
	for (TActorIterator<AOrbitalHabitat> It(Stage.GetWorld()); It; ++It)
	{
		Frame = It->GetActorTransform();
		const FVector Scale = Frame.GetScale3D().GetAbs();
		// The last 40 m capture incoming pilots. A full jetpack can still
		// climb out to the zero-g axis and return through the axial airlock.
		if (auto* Field = Zone())
		{
			Field->Tags.Add(TEXT("Orbital_Oasis"));
			Field->ConfigureRingZone(41000.*Scale.Y, 45000.*Scale.Y, 88000.*Scale.X,
				.80f, 5, TEXT("森筒"), FLinearColor(.68f, .87f, .59f));
		}
	}
	const FVector Anchors[] = {{1570,-2350,350}, {1220,2500,2030}, {-2050,-520,1850},
		{4250,620,4050}, {7550,-850,820}, {-1150,5020,-1180}};
	FRandomStream Layout(Seed ^ 0x61d4);
	const int32 CountSat = Layout.RandRange(4,6);
	for (int32 I = 0; I < CountSat; ++I)
	{
		FRandomStream Stream(Seed ^ (0x5300 + 97*I));
		const double Roll = Stream.FRandRange(-34.f,34.f);
		const double Yaw = Stream.FRandRange(-38.f,38.f);
		const double Z = Stream.FRandRange(-105.f,105.f);
		Frame = FTransform(FRotator(0,Yaw,Roll), Anchors[I] + FVector(0,0,Z));
		Satellite(Stream, I == 0, I);
	}
	UE_LOG(LogERWFC, Log, TEXT("[Orbital] Satellites=%d"), CountSat);
}

// Branch into paired outriggers. Only the parent bears collision.
void FOrbitalBuilder::Rib(FVector Base, double Height, double Width, int32 Depth)
{
	Box(Depth ? Ivory : Gold, Base + FVector(0,0,Height*.5), {Width,Width,Height}, Depth == 2);
	if (!Depth) return;
	Box(Basalt, Base + FVector(0,0,Height*.78), {2.4*Width,.84*Width,.22*Height});
	for (double S : {-1.,1.})
		Rib(Base + FVector(S*Width,0,.84*Height), Height*.59, Width*.48, Depth-1);
}

void FOrbitalBuilder::Bay(int32 Index, EFinish Light, FRandomStream Stream)
{
	const double Half = 840 + 60*Stream.RandRange(0,2);
	const double Span = 514 + 36*Stream.RandRange(0,2);
	const double Window = Stream.RandRange(405,530);
	const int32 Bays = Stream.RandRange(3,5);
	const TCHAR* Names[] = {TEXT("主舱"), TEXT("倾覆舱"), TEXT("倒悬舱")};
	if (auto* Field = Zone())
		Field->ConfigureZone({Half,Span,270}, {0,0,-1}, 1.25f, Index, Names[Index], Hues[Light]);

	// Structural floor, ceiling, central light trough & exterior hull fractal brutalism.
	Box(Basalt, {0,0,-300}, {2*Half,2*Span+100,60}, true);
	Box(Ivory, {0,0,302}, {2*Half,2*Span+100,64}, true);
	Box(Basalt, {0,0,263}, {2*Half,274,14});
	Box(Light, {0,0,255}, {2*Half-150,8,3});

	PanelFace(Ivory, {0,0,334}, {0,0,1}, FVector::ForwardVector, -Half+60, -Span, 2*Half-120, 2*Span, 40., 420., Stream);
	PanelFace(Basalt, {0,0,-330}, {0,0,-1}, FVector::ForwardVector, -Half+60, -Span, 2*Half-120, 2*Span, 42., 400., Stream);

	for (double S : {-1.,1.})
	{
		const double Y = S*(Span+25);
		Box(Ivory, {0,Y,-192}, {2*Half,50,156}, true);
		Box(Ivory, {0,Y,215}, {2*Half,50,110}, true);
		Box(Glass, {0,Y,23}, {2*Window,9,282}, true);
		Box(Gold, {0,S*(Span-2),-113}, {2*Half,12,9});
		Box(Light, {0,S*(Span-124),-269}, {2*Half-18,8,3});
		Box(Gold, {0,S*(Span-140),-269}, {2*Half-18,3,2});

		// Interior ceiling soffit & upper/lower wall fractal relief.
		PanelFace(Ivory, {0,S*(145+Span*.5),270}, {0,0,-1}, FVector::ForwardVector,
			-Half+90, -(Span-160)*.5, 2*Half-180, Span-160, 20., 340., Stream);
		PanelFace(Ivory, {0,S*Span,-192}, {0,-S,0}, FVector::UpVector,
			-Half+90, -68, 2*Half-180, 136, 14., 260., Stream);
		PanelFace(Ivory, {0,S*Span,215}, {0,-S,0}, FVector::UpVector,
			-Half+90, -44, 2*Half-180, 88, 12., 260., Stream);
		// Exterior side armor cladding.
		PanelFace(Basalt, {0,S*(Span+50),-192}, {0,S,0}, FVector::UpVector,
			-Half+80, -70, 2*Half-160, 140, 32., 340., Stream);
		PanelFace(Ivory, {0,S*(Span+50),215}, {0,S,0}, FVector::UpVector,
			-Half+80, -48, 2*Half-160, 96, 30., 340., Stream);

		for (double End : {-1.,1.})
		{
			const double X = End*(Half+Window)*.5;
			Box(Basalt, {X,Y,23}, {Half-Window,50,274}, true);
			Box(Ivory, {X,S*(Span-14),0}, {94,28,540}, true);
			PanelFlutes(Ivory, {X,S*(Span-28),0}, {0,-S,0}, FVector::UpVector, 76, 480, 12., 180., Stream);
			for (int32 J = 0; J < 5; ++J)
				Box(Gold, {X+16*(J-2),S*(Span-29),0}, {4,4,487});
		}
		for (int32 I = 0; I <= Bays; ++I)
		{
			const double X = Window*(2.*I/Bays-1);
			Box(Gold, {X,Y,23}, {14,56,284});
			Box(Basalt, {X,0,245}, {26,2*Span,28});
			Box(Light, {X,S*(Span-41),-210}, {9,60,94});
		}
		// Recessed, stepped portal. Nothing protrudes above the floor threshold.
		if (Index == 0 && S < 0.)
			Box(Ivory, {-Half-30,0,0}, {60,2*Span+100,540}, true);
		for (int32 I = 0; I < 3; ++I)
		{
			const double X = S*(Half-22-46*I);
			const double Inset = 25 + 17*I;
			const EFinish M = I == 1 ? Gold : Ivory;
			for (double Edge : {-1.,1.})
			{
				Box(M, {X,Edge*(Span-Inset*.5),0}, {43,Inset,540}, true);
				Box(Light, {X,Edge*(Span-Inset-1),-185}, {16,3,128});
			}
			Box(M, {X,0,270-Inset*.5}, {43,2*Span-2*Inset,Inset}, true);
		}
		// Interior curved Sanctum arch near ends, clear of ViewSmoke & center flight corridor.
		Kit(Arch, {S*(Half-185),0,-270}, {0.40,0.52,0.72}, FRotator(0,90,0).Quaternion());

		// Side cover, clear of both the central flight path and the view-test positions.
		const double CoverX = S*Stream.RandRange(250,420);
		const double CoverH = Stream.RandRange(94,144);
		Box(Ivory, {CoverX,S*314,-270+CoverH*.5}, {172,104,CoverH}, true);
		Box(Gold, {CoverX,S*314,-268+CoverH}, {171,103,5});
		PanelFlutes(Ivory, {CoverX,S*262,-270+CoverH*.5}, {0,-S,0}, FVector::UpVector, 146, CoverH-16, 10., 120., Stream);
		Lamp({S*435,0,178}, Light);
	}
	for (int32 I = 0; I < Bays; ++I)
	{
		const double X = Half*((2.*I+1)/Bays-1.);
		for (double S : {-1.,1.})
			Rib({X,S*(Span-65),333}, Stream.RandRange(90,190), 65, 2);
	}
	Target(Index == 0 ? FVector(730,0,20) : FVector(144,0,0), Light);
}

void FOrbitalBuilder::Centrifuge(FRandomStream Stream)
{
	// Local X is the spin axis. Four axial gates lead to a free 0G hub.
	AOrbitalCentrifugeActor* RingActor = nullptr;
	if (UWorld* World = Stage.GetWorld())
	{
		for (TActorIterator<AOrbitalCentrifugeActor> It(World); It; ++It)
		{
			if (IsValid(*It))
			{
				RingActor = *It;
				break;
			}
		}
	}

	double Radius = Stream.RandRange(4440, 4860);
	double HalfWidth = Stream.RandRange(1125, 1365);
	double BandDepth = 1650.;
	double Tilt = Stream.FRandRange(-12.f, 12.f);
	FTransform Hub(FRotator(Tilt, 0, 0), FVector(5800, 10600, 1600));
	float GravScale = 0.86f;
	int32 GravPriority = 5;
	FString Label = TEXT("回廊");
	FLinearColor Accent = Hues[Mint];
	int32 Segments = 8 * Stream.RandRange(9, 12);

	if (RingActor)
	{
		RingActor->ConsumeForRuntime();
		const double BaseRadius = RingActor->GetEffectiveRadius();
		const double BaseHalfWidth = RingActor->GetEffectiveHalfWidth();
		BandDepth = RingActor->GetEffectiveBandDepth();
		Radius = RingActor->bRandomizeInPlay ? BaseRadius * Stream.FRandRange(0.96f, 1.04f) : BaseRadius;
		HalfWidth = RingActor->bRandomizeInPlay ? BaseHalfWidth * Stream.FRandRange(0.94f, 1.06f) : BaseHalfWidth;
		const double CosLimit = FMath::Clamp(1. - 5. / FMath::Max(400., Radius), 0.5, 0.99999);
		const int32 MinSeg = ((FMath::CeilToInt(UE_PI / FMath::Acos(CosLimit)) + 7) / 8) * 8;
		Segments = FMath::Clamp(
			RingActor->bRandomizeInPlay ? (MinSeg + 8 * Stream.RandRange(0, 2)) : FMath::Max(MinSeg, (RingActor->PreviewSegments / 8) * 8),
			32, 128);
		const FQuat ActorQ = RingActor->GetActorQuat();
		if (ActorQ.IsIdentity(1e-3f) && RingActor->bRandomizeInPlay)
		{
			Hub = FTransform(FRotator(Tilt, 0, 0), RingActor->GetActorLocation());
		}
		else
		{
			Tilt = RingActor->GetActorRotation().Pitch;
			Hub = FTransform(ActorQ, RingActor->GetActorLocation());
		}
		GravScale = RingActor->GravityScale;
		GravPriority = RingActor->GravityPriority;
		Label = RingActor->ZoneLabel;
		Accent = RingActor->AccentColor;
	}

	const double HubR = FMath::Clamp(Radius * 0.145, 220., 1100.);
	const double FractalScale = FMath::Clamp(HubR / 70., 3.0, 16.0);
	const double SpokeEnd = FMath::Max(720., Radius - HubR - 55.);

	Frame = Hub;
	if (auto* Field = Zone())
		Field->ConfigureRingZone(FMath::Max(HubR + 120., Radius - BandDepth), Radius, HalfWidth, GravScale, GravPriority, Label, Accent);
	const int32 Objective = Stream.RandRange(0, 3) * Segments / 4 + Segments / 8;
	const double Arc = 2. * FMath::Tan(UE_PI / Segments);

	// Central 0G axial hub core & fractal sculpture suspended inside the ring void.
	const int32 HubSides = 8;
	const double HubSegW = 2. * HubR * FMath::Tan(UE_PI / HubSides) + 18.;
	for (int32 H = 0; H < HubSides; ++H)
	{
		const FQuat HRot(FVector::ForwardVector, H * UE_TWO_PI / HubSides);
		Frame = FTransform(HRot, HRot.RotateVector({0, 0, -HubR})) * Hub;
		Box(Basalt, {0,0,0}, {640, HubSegW, 96}, true);
		Box(Ivory, {0,0,-56}, {560, HubSegW * .84, 34});
		Box(Mint, {0,0,50}, {580, 16, 8});
		Box(Gold, {316,0,0}, {18, HubSegW * .9, 108});
		Box(Gold, {-316,0,0}, {18, HubSegW * .9, 108});
		PanelFace(Ivory, {0,0,-74}, {0,0,-1}, FVector::ForwardVector, -250, -HubSegW * .4, 500, HubSegW * .8, 32., 240., Stream);
	}
	Frame = Hub;
	Kit(Fractal, {0,0,0}, FVector(FractalScale), FRotator(12, 28, 0).Quaternion());
	Lamp({0,0,0}, Mint);

	for (int32 I = 0; I < Segments; ++I)
	{
		const FQuat Rot(FVector::ForwardVector, I * UE_TWO_PI / Segments);
		Frame = FTransform(Rot, Rot.RotateVector({0, 0, -Radius})) * Hub;
		const bool bGate = I % (Segments / 4) == 0;
		// Tangent plates overlap below the walking surface, leaving no step at the joints.
		// Keep Local Z in [0, 340] clear along X=+155 for the 96-angle deck probe & landing drop.
		Box(Basalt, {0,0,-45}, {2 * HalfWidth, Arc * (Radius + 90) + 4, 90}, true);
		for (double S : {-1., 1.})
		{
			Box(Mint, {S * (HalfWidth - 180), 0, 2}, {12, Arc * Radius, 4});
			Box(Gold, {S * (HalfWidth - 220), 0, 2}, {8, Arc * Radius, 3});
			Box(Ivory, {S * (HalfWidth - 70), 0, -135}, {180, Arc * (Radius + 140) - 4, 90}, true);
			if (bGate) continue;
			const double X = S * (HalfWidth - 24);
			Box(Ivory, {X, 0, 42}, {48, Arc * Radius, 84}, true);
			Box(Glass, {X, 0, 224}, {12, Arc * (Radius - 68), 280}, true);
			Box(Gold, {X, 0, 370}, {44, Arc * (Radius - 202), 18});
			Box(Ivory, {X, Arc * (Radius - 138) * .5, 190}, {48, 28, 360});
			if (I % 2 == 0)
			{
				PanelFlutes(Ivory, {X - S * 26, 0, 42}, {-S, 0, 0}, FVector::UpVector, Arc * (Radius - 40), 72, 12., 160., Stream);
			}
		}
		if (bGate)
		{
			for (double S : {-1., 1.})
			{
				Box(Ivory, {-HalfWidth + 45, S * Arc * (Radius - 220) * .5, 310}, {90, 56, 620}, true);
				Box(Mint, {-HalfWidth - 1, S * Arc * (Radius - 220) * .5, 310}, {5, 18, 560});
			}
			Box(Ivory, {-HalfWidth + 45, 0, 620}, {90, Arc * (Radius - 220) + 56, 68}, true);
			Lamp({0, 0, 520}, Mint);

			// Radial brutalist truss spoke connecting gate crown (Z=660) inward to Hub rim.
			const double SpokeStart = 660.;
			const double SpokeLen = FMath::Max(240., SpokeEnd - SpokeStart);
			const double SpokeMid = (SpokeStart + SpokeEnd) * 0.5;
			Box(Basalt, {0, 0, SpokeMid}, {140, 110, SpokeLen});
			Box(Ivory, {0, 0, SpokeMid}, {188, 52, SpokeLen - 48});
			Box(Mint, {0, 58, SpokeMid}, {18, 7, SpokeLen - 70});
			Box(Gold, {0, -58, SpokeMid}, {24, 7, SpokeLen - 70});
			PanelFlutes(Ivory, {95, 0, SpokeMid}, FVector::ForwardVector, FVector::UpVector, 44, SpokeLen - 64, 18., 280., Stream);
		}
		else
		{
			if (I % 8 == 0)
			{
				// High overhead brutalist arch rib + skylight glass strip (strictly above Z=340).
				Box(Ivory, {0, 0, 580}, {2 * HalfWidth - 28, 76, 56});
				Box(Glass, {0, 0, 552}, {2 * HalfWidth - 160, 44, 12});
				Box(Gold, {0, 0, 612}, {2 * HalfWidth - 80, 32, 10});
			}
			if (I % 4 == 0)
			{
				Box(Ivory, {0, 0, -165}, {2 * HalfWidth - 360, 140, 130}, true);
				for (double S : {-1., 1.})
					Box(Gold, {S * (HalfWidth * 0.42), 0, -270}, {160, 86, 110});
				PanelFace(Basalt, {0, 0, -230}, {0, 0, -1}, FVector::ForwardVector,
					-(HalfWidth - 220), -62, 2 * (HalfWidth - 220), 124, 34., 320., Stream);
			}
		}
		if (I == Objective) Target({0, 0, 264}, Mint);
	}
	UE_LOG(LogERWFC, Log, TEXT("[Orbital] Ring facets=%d radius=%.0f tilt=%.1f core=%d"), Segments, Radius, Tilt, Objective);
}

void FOrbitalBuilder::Satellite(FRandomStream Stream, bool bObjective, int32 Index)
{
	const int32 Archetype = (Index + Stream.RandRange(0, 2)) % 3;
	const EFinish Light = Stream.RandRange(0,1) ? Amber : Cyan;

	if (Archetype == 1)
	{
		// Glass Observation Pod: transparent observation cube framed in stepped brutalist ribs + fractal core.
		Box(Basalt, {0,0,-108}, {226,226,44}, true);
		Box(Ivory, {0,0,108}, {226,226,44}, true);
		Box(Glass, {0,0,0}, {184,184,172}, true);
		Kit(Fractal, {0,0,0}, FVector(1.45), FRotator(0, Stream.FRandRange(0.f,180.f), 20).Quaternion());
		for (double SX : {-1.,1.})
		for (double SY : {-1.,1.})
		{
			Box(Ivory, {SX*96,SY*96,0}, {28,28,184}, true);
			Box(Gold, {SX*106,SY*106,0}, {10,10,174});
		}
		for (double S : {-1.,1.})
		{
			Box(Ivory, {0,S*220,0}, {36,210,36}, true);
			Box(Gold, {0,S*330,0}, {18,90,64});
			Kit(Tetra, {0,S*385,0}, FVector(0.42), FRotator(0, 45*S, 15).Quaternion());
		}
		PanelFace(Basalt, {0,0,-130}, {0,0,-1}, FVector::ForwardVector, -100, -100, 200, 200, 18., 110., Stream);
		Lamp({0,0,0}, Light);
	}
	else if (Archetype == 2)
	{
		// Brutalist Relay Monolith: vertical fluted spire + cantilevered glass/gold wings + arch crown.
		const double H = Stream.FRandRange(340.f, 440.f);
		Box(Basalt, {0,0,-80}, {184,184,130}, true);
		Box(Ivory, {0,0,40}, {132,132,H*.55}, true);
		for (int32 D = 0; D < 4; ++D)
		{
			const FVector N = D % 2 ? FVector(0, D == 1 ? 1 : -1, 0) : FVector(D == 0 ? 1 : -1, 0, 0);
			PanelFlutes(Ivory, N*66 + FVector(0,0,40), N, FVector::UpVector, 108, H*.48, 12., 120., Stream);
		}
		for (double S : {-1.,1.})
		{
			Box(Gold, {S*195,0,20}, {240,28,22});
			Box(Glass, {S*215,0,20}, {190,120,8}, true);
			Box(Light, {S*315,0,20}, {10,110,16});
		}
		Kit(Arch, {0,0,-145}, FVector(0.32), FRotator(180, 90, 0).Quaternion());
		Kit(Tetra, {0,0,40+H*.28+70}, FVector(0.46), FRotator(18, Stream.FRandRange(0.f,180.f), 0).Quaternion());
	}
	else
	{
		// Fractal Solar Array: tiered solar wings + brutalist panel bus + sensor prism.
		const int32 Panels = Stream.RandRange(2,4);
		const double Reach = 116 + 98*Panels;
		Box(Basalt, {}, {216,208,246}, true);
		Box(Gold, {}, {227,221,42});
		Box(Light, {0,0,127}, {128,128,9});
		Box(Glass, {118,0,0}, {14,136,128}, true);
		PanelFace(Ivory, {-108,0,0}, -FVector::ForwardVector, FVector::UpVector, -92, -108, 184, 216, 16., 110., Stream);
		for (double S : {-1.,1.})
		{
			Box(Ivory, {0,S*(Reach+100)*.5,0}, {42,Reach-100,32}, true);
			for (int32 I = 0; I < Panels; ++I)
			{
				const double Y = S*(168+I*98);
				const double Length = 278 - 30*I;
				Box(Basalt, {0,Y,0}, {Length,89,17}, true);
				for (double Edge : {-1.,1.})
				{
					Box(Gold, {0,Y+Edge*43,0}, {Length,4,22});
					for (int32 K = 0; K < 3; ++K)
						Box(Light, {Edge*Length*(.16+.12*K),Y,0}, {3,76,20});
				}
			}
		}
		const FTransform Body = Frame;
		Frame = FTransform(FQuat(FVector::ForwardVector, UE_PI), FVector(0,0,-119)) * Body;
		Rib({}, Stream.RandRange(125,215), 73, 2);
		Frame = Body;
		Kit(Tetra, {0,0,-195}, FVector(0.38));
	}
	if (bObjective) Target({0,0,332}, Light);
}
