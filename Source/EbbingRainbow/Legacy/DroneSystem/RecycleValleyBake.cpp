// Copyright Epic Games, Inc. All Rights Reserved.
#include "Legacy/DroneSystem/RecycleValley.h"

#if WITH_EDITOR
#include "Components/InstancedSkinnedMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERLog.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Landscape.h"
#include "Materials/MaterialInterface.h"

namespace RecycleValleyBake
{
	// Work against the landscape heightfield, never against previously baked scenery.
	struct FSite
	{
		FVector Center;
		float Radius;
	};

	struct FLayout
	{
		ALandscape* Land;
		FVector Origin;
		TArray<FSite> Openings;
		// Only spawn-facing sites get radial clearings. Off-axis buildings and
		// distant condensers must not cut more spokes into the forest.
		int32 RadialSites = 0;

		float Height(const FVector& P) const { return Land->GetHeightAtLocation(P).Get(-100000.f); }

		bool IsOpen(const FVector& P, float Margin) const
		{
			for (const FSite& S : Openings)
			{
				if (FVector::DistSquared2D(P, S.Center) < FMath::Square(S.Radius + Margin)) { return true; }
			}
			return false;
		}

		// Favor the authored bearing, then search nearby flatter terraces. Reserve the
		// footprint before accepting another site, including all possible portal pads.
		bool Reserve(float Distance, float Angle, float Radius, float Sample, FVector& Result)
		{
			float Best = MAX_flt;
			for (int32 I = 0; I < 41; ++I)
			{
				const float Turn = ((I % 2) ? 1 : -1) * ((I+1) / 2) * 3.f;
				const FVector Axis = FRotator(0, Angle + Turn, 0).Vector();
				for (float Offset : {0.f, -400.f, 400.f, -800.f, 800.f})
				{
					FVector P = Origin + Axis * (Distance + Offset);
					if (IsOpen(P, Radius + 240.f)) { continue; }
					P.Z = Height(P);
					if (P.Z < -50000) { continue; }
					// Reject summit ledges separated from the valley by a steep climb.
					bool bClimb = false;
					float Prev = Height(Origin);
					for (int32 Step=1; Step<=16; ++Step)
					{
						const float Z = Height(FMath::Lerp(Origin,P,Step/16.0));
						if (FMath::Abs(Z-Prev) > (Distance+Offset)*.05f) { bClimb = true; break; }
						Prev = Z;
					}
					if (bClimb) { continue; }
					float Lo = P.Z, Hi = P.Z;
					for (int32 J = 0; J < 8; ++J)
					{
						const float Z = Height(P + FRotator(0, J * 45, 0).Vector() * Sample);
						Lo = FMath::Min(Lo,Z);
						Hi = FMath::Max(Hi,Z);
					}
					const float Cost = Hi - Lo + 3.5f * FMath::Abs(Turn) + 0.055f * FMath::Abs(Offset);
					if (Cost < Best) { Best = Cost; Result = P; }
				}
			}
			if (Best == MAX_flt) { return false; }
			Openings.Add({Result, Radius});
			UE_LOG(LogERRecycle, Log, TEXT("[Valley] site %d %s radius=%.0f cost=%.0f"), Openings.Num()-1, *Result.ToString(), Radius, Best);
			return true;
		}

		// Thin sight lines, not clear-cut roads. Keep foreground and both flanks.
		bool OnTrail(const FVector& P, float Extra) const
		{
			if (FVector::DistSquared2D(P, Origin) > FMath::Square(14000.f)) { return false; }
			const FVector Flat(P.X,P.Y,0);
			for (int32 I=1; I < (RadialSites ? RadialSites : Openings.Num()); ++I)
			{
				const FVector End(Openings[I].Center.X, Openings[I].Center.Y, 0);
				const FVector Start(Origin.X, Origin.Y, 0);
				const float Width = (I == 1 ? 450.f : 160.f) + Extra;
				if (FMath::PointDistToSegmentSquared(Flat, Start, End) < FMath::Square(Width)) { return true; }
			}
			return false;
		}
	};

	// One baked batch per mesh/material/collision policy. No per-prop actors or runtime scatter.
	struct FBatch
	{
		UStaticMesh* Mesh;
		UMaterialInterface* Material;
		bool bSolid;
		int32 Cull;
		TArray<FTransform> Items;

		void Commit(ARecycleValley* Owner) const
		{
			if (Items.IsEmpty()) { return; }
			auto* C = NewObject<UInstancedStaticMeshComponent>(Owner, NAME_None, RF_Transactional);
			Owner->AddInstanceComponent(C);
			C->SetupAttachment(Owner->GetRootComponent());
			C->SetMobility(EComponentMobility::Static);
			C->SetStaticMesh(Mesh);
			if (Material) { C->SetMaterial(0,Material); }
			C->SetCollisionProfileName(bSolid ? TEXT("BlockAll") : TEXT("NoCollision"));
			C->SetCanEverAffectNavigation(false);
			if (Cull) { C->SetCullDistances(Cull * 4 / 5,Cull); }
			C->SetCastShadow(Cull == 0 || Cull >= 12000);
			C->RegisterComponent();
			C->AddInstances(Items,false,true,false);
		}
	};

	void AddLamp(ARecycleValley* Owner, const FVector& Position, const FLinearColor& Color)
	{
		auto* Light = NewObject<UPointLightComponent>(Owner, NAME_None, RF_Transactional);
		Owner->AddInstanceComponent(Light);
		Light->SetupAttachment(Owner->GetRootComponent());
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetRelativeLocation(Owner->GetTransform().InverseTransformPosition(Position));
		Light->SetCastShadows(false);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(480.f);
		Light->SetAttenuationRadius(920.f);
		Light->SetLightColor(Color);
		Light->RegisterComponent();
	}

	bool InstallObservatory(ARecycleValley* Owner, FLayout& Layout)
	{
		// Both FBXs share the gallery floor origin. +Y is the downhill stair.
		const FTransform Site(FRotator(0,27,0),FVector(1000,-12000,-565));
		constexpr float Clearing = 3500;
		auto* Deck = LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Recycle/Observatory/SM_IrisObservatory.SM_IrisObservatory"));
		auto* Ring = LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Recycle/Observatory/SM_IrisOculus.SM_IrisOculus"));
		if (!Deck || !Ring) { return false; }
		for (UStaticMesh* Mesh : {Deck,Ring})
		{
			auto* Part = NewObject<UStaticMeshComponent>(Owner, NAME_None, RF_Transactional);
			Owner->AddInstanceComponent(Part);
			Part->SetupAttachment(Owner->GetRootComponent());
			Part->SetMobility(EComponentMobility::Static);
			Part->SetStaticMesh(Mesh);
			Part->SetRelativeTransform(Site.GetRelativeTransform(Owner->GetActorTransform()));
			// Do not report the suspended optical assembly as ground to flight queries.
			Part->SetCollisionProfileName(Mesh == Deck ? TEXT("BlockAll") : TEXT("NoCollision"));
			Part->SetCanEverAffectNavigation(false);
			Part->RegisterComponent();
		}
		for (float X : {-850.f,850.f})
		{
			AddLamp(Owner,Site.TransformPosition(FVector(X,90,470)),FLinearColor(1,.56f,.27f));
		}
		FVector Apron = Site.TransformPosition(FVector(-1350,1950,0));
		Apron.Z = Layout.Height(Apron);
		if (Apron.Z < -50000 || Layout.IsOpen(Apron,350)) { return false; }
		Owner->LoadingAprons.Add(Apron);
		Owner->Monuments.Emplace(Site.GetLocation(),Clearing);
		Layout.Openings.Add({Site.GetLocation(),Clearing});
		return true;
	}

	// These meshes use the same local axes as the observatory (+Y faces the valley).
	bool InstallTideworks(ARecycleValley* Owner, FLayout& Layout)
	{
		auto TideMesh = [](const TCHAR* Suffix)
		{
			const FString Path = FString::Printf(TEXT("/Game/Recycle/Observatory/SM_Tide%s.SM_Tide%s"),Suffix,Suffix);
			return LoadObject<UStaticMesh>(nullptr,*Path);
		};
		auto Structure = [&](UStaticMesh* Mesh, const FTransform& World)
		{
			if (!Mesh) { return false; }
			auto* Part = NewObject<UStaticMeshComponent>(Owner, NAME_None, RF_Transactional);
			Owner->AddInstanceComponent(Part);
			Part->SetupAttachment(Owner->GetRootComponent());
			Part->SetMobility(EComponentMobility::Static);
			Part->SetStaticMesh(Mesh);
			Part->SetRelativeTransform(World.GetRelativeTransform(Owner->GetActorTransform()));
			Part->SetCollisionProfileName(TEXT("BlockAll"));
			Part->SetCanEverAffectNavigation(false);
			Part->RegisterComponent();
			return true;
		};
		auto Ground = [&](FVector P)
		{
			P.Z = Layout.Height(P);
			return P;
		};
		// Keep the two approaches to the gate and its existing apron clear.
		const FVector GateBase(Owner->Monuments[0]);
		const FTransform Gate(FRotator(0,(Layout.Origin-GateBase).Rotation().Yaw-90,0),GateBase);
		if (!Structure(TideMesh(TEXT("Gate")),Gate)) { return false; }
		AddLamp(Owner,Gate.TransformPosition(FVector(0,85,770)),FLinearColor(1,.55f,.25f));

		// Surveyed upper threshold at X=64m. The stair crosses the contour path at X=40m.
		const FTransform Pump(FRotator(0,90,0),FVector(5400,0,160));
		if (!Structure(TideMesh(TEXT("Pump")),Pump) || !Structure(TideMesh(TEXT("Stair")),Pump)) { return false; }
		Owner->Monuments.Emplace(Pump.GetLocation(),2700);
		for (int32 Y : {-1700,0,1700}) { Layout.Openings.Add({FVector(5400,Y,0),1320}); }
		for (int32 X=1800; X<=4500; X+=600) { Layout.Openings.Add({FVector(X,0,0),630}); }
		for (int32 S : {-1,1})
		{
			AddLamp(Owner,FVector(5090,S*820,620),FLinearColor(.53f,.76f,1));
		}
		AddLamp(Owner,FVector(4010,0,-575),FLinearColor(1,.48f,.16f));
		Owner->LoadingAprons.Add(Ground(FVector(6600,440,0)));
		Owner->LoadingAprons.Add(Ground(FVector(3600,-900,0)));
		Layout.Openings.Add({Owner->LoadingAprons.Last(),490});

		// Grouped stacks break the skyline beyond the playable clearings.
		UStaticMesh* Stack = TideMesh(TEXT("Condenser"));
		for (const FVector& XYScale : {FVector(13200,-2000,1.08), FVector(13500,400,.74),
			FVector(15600,-2300,.92), FVector(-15400,10000,.9), FVector(-11500,-13700,1.25)})
		{
			const FVector Base = Ground(XYScale);
			const double Scale = XYScale.Z;
			if (Base.Z < -50000 || !Structure(Stack,FTransform(FRotator(0,XYScale.X*.01,0),Base,FVector(Scale)))) { return false; }
			Layout.Openings.Add({Base,float(Scale*1000)});
			Owner->Monuments.Emplace(Base,Scale*1000);
		}

		auto Batch = [](const TCHAR* Path, int32 Cull)
		{
			return FBatch{LoadObject<UStaticMesh>(nullptr,Path),nullptr,false,Cull,{}};
		};
		FBatch Open = Batch(TEXT("/Game/BendylabStudios/BLS_DeliveryRobot_v1/Mesh/SM_DeliveryRobot_Opened.SM_DeliveryRobot_Opened"),8500);
		FBatch Closed = Batch(TEXT("/Game/BendylabStudios/BLS_DeliveryRobot_v1/Mesh/SM_DeliveryRobot_v1.SM_DeliveryRobot_v1"),8500);
		FBatch Dock = Batch(TEXT("/Game/Fab/SciFi_Gadget/scifi_gadget/StaticMeshes/scifi_gadget.scifi_gadget"),9500);
		FBatch Grass = Batch(TEXT("/Game/Fishermans_Cabin/Meshes/Foliage/Grass/SM_Grass_03.SM_Grass_03"),5200);
		FBatch Flowers = Batch(TEXT("/Game/Fishermans_Cabin/Meshes/Foliage/Flower/SM_Flower_01.SM_Flower_01"),4800);
		FBatch Markers{TideMesh(TEXT("Marker")),nullptr,false,11000,{}};
		if (!Open.Mesh || !Closed.Mesh || !Dock.Mesh || !Grass.Mesh || !Flowers.Mesh || !Markers.Mesh) { return false; }
		auto Dressing = [&](FBatch& Group, FVector P, double Yaw, double Scale)
		{
			P = Ground(P);
			const FVector Fwd = FRotator(0,Yaw,0).Vector();
			const FVector Side(-Fwd.Y,Fwd.X,0);
			const FVector Along = Ground(P+Fwd*38)-Ground(P-Fwd*38);
			const FVector Across = Ground(P+Side*38)-Ground(P-Side*38);
			const FRotator Rot = FRotationMatrix::MakeFromXZ(Along,FVector::CrossProduct(Along,Across)).Rotator();
			Group.Items.Emplace(Rot,P-FVector(0,0,3),FVector(Scale));
		};
		// The real pickup sits beside the open hatch. Keep a two-metre lift shaft
		// free of decorative meshes, even where the building turns into the slope.
		const FVector Slots[] = {{600,235,0},{605,255,0},{945,-285,0},{950,270,0}};
		for (int32 I=0; I<UE_ARRAY_COUNT(Slots); ++I)
		{
			const FTransform& Site = Owner->MissionSites[I];
			const FVector Pad = Ground(Site.TransformPosition(Slots[I]));
			Owner->LoadingAprons.Add(Pad);
			Dressing(Open,Pad+Site.TransformVector(FVector(-38,180,0)),Site.Rotator().Yaw+21,1.13);
		}
		Dressing(Closed,FVector(915,-622,0),-39,1.15);
		Dressing(Closed,FVector(984,-571,0),-55,1.15);
		Dressing(Dock,FVector(3600,-1120,0),39,.57);
		Dressing(Dock,FVector(6580,665,0),-15,.49);
		Dressing(Dock,Owner->MissionSites[2].TransformPosition(FVector(-210,-680,0)),85,.61);

		// Route edges use small pools of warm light and grass in irregular drifts.
		FRandomStream Rand(71031);
		auto Trail = [&](FVector From, FVector To, double Begin, double End)
		{
			const FVector Dir = (To-From).GetSafeNormal2D();
			const FVector Side(-Dir.Y,Dir.X,0);
			const double Length = FVector::Dist2D(From,To)-End;
			double NextLamp = Begin;
			for (double D=Begin; D<Length; D+=Rand.FRandRange(115,260))
			{
				const int32 Sign = Rand.RandRange(0,1) ? 1 : -1;
				const FVector Edge = From+Dir*D+Side*Sign*Rand.FRandRange(185,315);
				if (D >= NextLamp)
				{
					FVector Foot = Ground(Edge);
					Markers.Items.Emplace(FRotator(0,Dir.Rotation().Yaw+90,0),Foot,FVector(1));
					NextLamp = D+Rand.FRandRange(1030,1550);
				}
				const int32 N = Rand.RandRange(6,15);
				for (int32 J=0; J<N; ++J)
				{
					const float Along = Rand.FRandRange(-123,123);
					const FVector Spot = Edge+Dir*Along+Side*Sign*Rand.FRandRange(-42,105);
					const float Yaw = Rand.FRandRange(0,360);
					const float Scale = Rand.FRandRange(.48f,1.18f);
					Dressing(J%5==2 ? Flowers : Grass,Spot,Yaw,Scale);
				}
			}
		};
		Trail(Layout.Origin,GateBase,695,1260);
		Trail(Layout.Origin,Owner->MissionSites[2].GetLocation(),1030,1280);
		Trail(Layout.Origin,Owner->MissionSites[0].GetLocation(),830,930);
		Trail(Layout.Origin,Owner->MissionSites[1].GetLocation(),1250,990);
		Trail(Layout.Origin,Owner->MissionSites[3].GetLocation(),1610,1540);
		Trail(GateBase,FVector(Owner->Monuments[2]),1280,2210);
		Trail(Owner->MissionSites[0].GetLocation(),FVector(Owner->Monuments[1]),920,1480);
		Trail(GateBase,Owner->MissionSites[2].GetLocation(),1250,1200);
		for (const FBatch* Group : {&Open,&Closed,&Dock,&Grass,&Flowers,&Markers}) { Group->Commit(Owner); }
		UE_LOG(LogERRecycle,Log,TEXT("[Tideworks] markers=%d grass=%d flowers=%d aprons=%d"),
			Markers.Items.Num(),Grass.Items.Num(),Flowers.Items.Num(),Owner->LoadingAprons.Num());
		return true;
	}
	// Concrete panels sit on buried footings. Slab divisions limit texture stretching.
	void BuildMonument(ARecycleValley* Owner, int32 Type, const FLayout& Layout, FBatch& Stone, FBatch& Metal)
	{
		const FVector Base(Owner->Monuments[Type]);
		const FRotator Facing(0, (Layout.Origin-Base).Rotation().Yaw, 0);
		auto At = [&](double X, double Y, double Z) { return Base + Facing.RotateVector(FVector(X,Y,Z)); };
		auto Box = [&](FBatch& Batch, FVector Center, FVector Size)
		{
			Batch.Items.Emplace(Facing, Center, Size / 100.);
		};
		auto Pier = [&](float X, float Y, float Depth, float Width, float Top)
		{
			const float Foot = FMath::Min(-180.f, Layout.Height(At(X,Y,0)) - float(Base.Z) - 200.f);
			const int32 Panels = FMath::Max(1,FMath::CeilToInt((Top-Foot)/320.f));
			const float H = (Top-Foot)/Panels;
			for (int32 I=0; I<Panels; ++I)
			{
				Box(Stone,At(X,Y,Foot+H*(I+.5f)),FVector(Depth,Width,H));
			}
			Box(Metal,At(X,Y,Top+4),FVector(Depth+6,Width+6,8));
		};
		float LampX = 0, LampY = 0, LampZ = 0;
		if (Type == 0)
		{
			FVector Apron = At(705,0,0);
			Apron.Z = Layout.Height(Apron);
			Owner->LoadingAprons.Add(Apron);
			return; // Twin gate is a single detailed mesh, installed after scattering.
		}
		else if (Type == 1) // Roofless collecting court: broken perimeter, staggered openings.
		{
			for (int32 S : {-1,1})
			{
				for (int32 I=0; I<4; ++I)
				{
					if (S == 1 && I == 2) { continue; }
					Pier(-585+I*390,S*645,390,80,560-75*I);
				}
				Pier(-730,S*380,85,450,560);
				Pier(-400,S*295,110,110,540);
				Box(Stone,At(-545,S*350,600),FVector(510,610,80));
				Box(Metal,At(-285,S*350,590),FVector(12,610,42));
			}
			Pier(215,-310,110,425,280);
			LampX = -325; LampY = 245; LampZ = 430;
		}
		else // Severed aqueduct: three spans, broken deck, open crossing below.
		{
			for (int32 I=-2; I<=2; ++I)
			{
				const float Y = I*690;
				for (int32 S : {-1,1}) { Pier(S*160,Y,110,170,I==2 ? 610 : 1260); }
				if (I==2) { break; }
				Box(Stone,At(0,Y,1325),FVector(510,690,130));
				for (int32 S : {-1,1}) { Box(Metal,At(S*240,Y,1430),FVector(28,690,80)); }
			}
			LampX = 230; LampY = 90; LampZ = 365;
		}
		const FVector Lamp = At(LampX,LampY,LampZ);
		Box(Metal,Lamp,FVector(35,65,12));
		AddLamp(Owner,Lamp-FVector(0,0,22),Type==1 ? FLinearColor(1,.68f,.38f) : FLinearColor(.62f,.79f,1));
		FVector Apron = At(Type==2 ? 780 : 705,0,0);
		Apron.Z = Layout.Height(Apron);
		Owner->LoadingAprons.Add(Apron);
	}
}

bool ARecycleValley::BakeValley(AActor* Forest)
{
	using namespace RecycleValleyBake;
	if (!Forest || !GetWorld() || GetWorld()->IsGameWorld() || !Monuments.IsEmpty()) { return false; }
	TActorIterator<ALandscape> Land(GetWorld());
	TActorIterator<APlayerStart> Start(GetWorld());
	if (!Land || !Start) { return false; }
	FLayout Layout{*Land,Start->GetActorLocation(),{}};
	Layout.Openings.Add({Layout.Origin,1750});
	const float Bearing = Start->GetActorRotation().Yaw;
	FVector P;
	// The broken viaduct runs across the valley. Spawn pads are on the open side.
	if (!Layout.Reserve(5450,Bearing+5,1180,650,P)) { return false; }
	Monuments.Emplace(P,1180);
	if (!Layout.Reserve(9200,Bearing+110,1430,810,P)) { return false; }
	Monuments.Emplace(P,1430);
	if (!Layout.Reserve(10600,Bearing-28,2100,1430,P)) { return false; }
	Monuments.Emplace(P,2100);

	struct FPad {float Distance, Angle, Radius, Probe;};
	for (const FPad& Pad : {FPad{3900,125,850,410}, FPad{4600,165,850,410}, FPad{6400,274,1180,650}, FPad{8600,210,1500,550}})
	{
		if (!Layout.Reserve(Pad.Distance,Bearing+Pad.Angle,Pad.Radius,Pad.Probe,P)) { return false; }
		const float Yaw = (Layout.Origin-P).Rotation().Yaw;
		FTransform Site(FRotator(0,Yaw,0),P);
		if (MissionSites.Num() < 3)
		{
			// Level floor above the highest corner. Turn the door toward the uphill
			// side so the stair can meet the terrain without a floating threshold.
			const bool bBunker = MissionSites.Num()==2;
			const float X = bBunker ? 630.f : 350.f;
			const float Y = bBunker ? 480.f : 275.f;
			float Best = MAX_flt;
			for (int32 Turn=-165; Turn<=180; Turn+=15)
			{
				const FRotator Facing(0,Yaw+Turn,0);
				float High = P.Z;
				for (float DX : {-X,0.f,X})
				for (float DY : {-Y,0.f,Y})
				{
					High = FMath::Max(High,Layout.Height(P+Facing.RotateVector(FVector(DX,DY,0))));
				}
				const float Rise = High-Layout.Height(P+Facing.Vector()*(X+100));
				const float Cost = FMath::Abs(Rise-15.f)+.28f*FMath::Abs(Turn);
				if (Cost < Best)
				{
					Best = Cost;
					Site = FTransform(Facing,FVector(P.X,P.Y,High-(bBunker ? 20 : 10)));
				}
			}
		}
		MissionSites.Add(Site);
	}
	for (float Angle : {190.f,121.f,164.f,238.f,292.f})
	{
		if (!Layout.Reserve(7850,Bearing+Angle,1180,420,P)) { return false; }
		PortalSites.Add(P);
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
	FBatch Stone{Cube,LoadObject<UMaterialInterface>(nullptr,ConcretePath),true,0,{}};
	FBatch Metal{Cube,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/WFCKit/Materials/MI_WFC_Dark.MI_WFC_Dark")),false,0,{}};
	if (!Cube || !Stone.Material || !Metal.Material) { return false; }
	for (int32 I=0; I<Monuments.Num(); ++I) { BuildMonument(this,I,Layout,Stone,Metal); }
	Stone.Commit(this);
	Metal.Commit(this);

	TArray<FBatch> Rocks, Rubble, Shrubs;
	for (int32 I : {1,2,3,4,5,6})
	{
		const FString Name = FString::Printf(TEXT("SM_Cliff_Rock_%d"),I);
		auto* Mesh = LoadObject<UStaticMesh>(nullptr,*(TEXT("/Game/RockEnv_Pack/Meshes/Cliff_Rocks/")+Name+TEXT(".")+Name));
		if (!Mesh) { return false; }
		Rocks.Add({Mesh,nullptr,true,0,{}});
		Rubble.Add({Mesh,nullptr,false,8500,{}});
	}
	for (int32 I : {1,3,6,8})
	{
		const FString Name = FString::Printf(TEXT("SM_Bush_0%d"),I);
		auto* Mesh = LoadObject<UStaticMesh>(nullptr,*(TEXT("/Game/Fishermans_Cabin/Meshes/Foliage/Bush/")+Name+TEXT(".")+Name));
		if (!Mesh) { return false; }
		Shrubs.Add({Mesh,nullptr,false,11000,{}});
	}

	FRandomStream Rng(719208);
	TArray<FSite> Outcrops;
	int32 BoulderCount=0, ChipCount=0, ShrubCount=0;
	auto Shrub = [&](FVector Pos)
	{
		if (Layout.IsOpen(Pos,20) || Layout.OnTrail(Pos,45)) { return; }
		Pos.Z = Layout.Height(Pos);
		if (Pos.Z >= -100 || Pos.Z < -50000) { return; }
		const float Scale = Rng.FRandRange(.32f,.88f);
		const float Yaw = Rng.FRandRange(0,360);
		Shrubs[Rng.RandRange(0,Shrubs.Num()-1)].Items.Emplace(FRotator(0,Yaw,0),Pos-FVector(0,0,7),FVector(Scale));
		++ShrubCount;
	};
	auto Scatter = [&](FVector Center)
	{
		Center.Z = Layout.Height(Center);
		if (Center.Z < -50000 || Center.Z > 4200) { return; }
		const float Slope = FMath::Abs(Layout.Height(Center+FVector(250,0,0))-Layout.Height(Center-FVector(250,0,0)))
			+ FMath::Abs(Layout.Height(Center+FVector(0,250,0))-Layout.Height(Center-FVector(0,250,0)));
		const bool bNear = FVector::DistSquared2D(Center,Layout.Origin)<FMath::Square(14000.f);
		const bool bCliff = !bNear && Slope > 200;
		const float Size = bCliff ? Rng.FRandRange(500,1150) : Rng.FRandRange(155,bNear ? 420 : 540);
		if (Layout.IsOpen(Center,Size) || Layout.OnTrail(Center,.65f*Size)) { return; }
		const float Axis = Rng.FRandRange(0,360);
		const int32 N = Rng.RandRange(3,6);
		for (int32 I=0; I<N+6; ++I)
		{
			const bool bChip = I >= N;
			const float Width = I==0 ? Size : bChip ? Rng.FRandRange(16,66) : Size*Rng.FRandRange(.32f,.70f);
			const float Along = I==0 ? 0.f : Rng.FRandRange(-1.3f,1.3f)*Size;
			const float Across = I==0 ? 0.f : Rng.FRandRange(-.55f,.55f)*Size;
			FVector Pos = Center + FRotator(0,Axis,0).RotateVector(FVector(Along,Across,0));
			Pos.Z = Layout.Height(Pos);
			if (Pos.Z < -50000 || Layout.IsOpen(Pos,Width*.75f) || Layout.OnTrail(Pos,Width*.6f)) { continue; }
			FBatch& Group = (bChip ? Rubble : Rocks)[Rng.RandRange(0,Rocks.Num()-1)];
			const FVector Dim = Group.Mesh->GetBoundingBox().GetSize();
			const double S = Width/FMath::Max(Dim.X,Dim.Y);
			const double H = Width * (bCliff ? Rng.FRandRange(.78f,1.58f) : Rng.FRandRange(.38f,.87f));
			const float Yaw = Axis + Rng.FRandRange(-38,38);
			const float Tilt = Rng.FRandRange(-13,13);
			Pos.Z -= H*Rng.FRandRange(.22f,.45f);
			Group.Items.Emplace(FRotator(Tilt,Yaw,-Tilt*.55f),Pos,FVector(S,S,H/Dim.Z));
			if (bChip) { ++ChipCount; }
			else
			{
				++BoulderCount;
				Outcrops.Add({Pos,float(Width*.47)});
				Shrub(Pos+FRotator(0,Yaw,0).Vector()*Width*.65);
			}
		}
	};
	for (int32 I=0; I<1050; ++I)
	{
		const float X=Rng.FRandRange(-49200,49200);
		const float Y=Rng.FRandRange(-49200,49200);
		if (FMath::PerlinNoise2D(FVector2D(X,Y)/7200.) > -.16f) { Scatter(FVector(X,Y,0)); }
	}
	for (int32 I=0; I<95; ++I)
	{
		const float Angle = Rng.FRandRange(0,360);
		Scatter(Layout.Origin + FRotator(0,Angle,0).Vector()*Rng.FRandRange(2100,12500));
	}

	// Cut the site after scattering so the random stream keeps the other rock
	// formations in place, including their existing gaps in the baked forest.
	const int32 FirstNewSite = Layout.Openings.Num();
	if (!InstallObservatory(this,Layout)) { return false; }
	Layout.RadialSites = Layout.Openings.Num();
	if (!InstallTideworks(this,Layout)) { return false; }
	auto ClearSite = [&Layout,FirstNewSite](TArray<FBatch>& Groups, float Margin)
	{
		int32 Removed = 0;
		for (auto& Group : Groups)
		{
			Removed += Group.Items.RemoveAll([&](const FTransform& T)
			{
				for (int32 I=FirstNewSite; I<Layout.Openings.Num(); ++I)
				{
					const FSite& Site = Layout.Openings[I];
					if (FVector::DistSquared2D(T.GetLocation(),Site.Center) < FMath::Square(Site.Radius+Margin)) { return true; }
				}
				return false;
			});
		}
		return Removed;
	};
	BoulderCount -= ClearSite(Rocks,400);
	ChipCount -= ClearSite(Rubble,50);
	ShrubCount -= ClearSite(Shrubs,60);

	// Small spatial grid keeps tree/rock rejection local even when rebaking the full square kilometre.
	TMultiMap<FIntPoint,FSite> Grid;
	auto Cell = [](FVector V){ return FIntPoint(FMath::FloorToInt(V.X/1000),FMath::FloorToInt(V.Y/1000)); };
	for (const FSite& Site : Outcrops) { Grid.Add(Cell(Site.Center),Site); }
	auto InRock = [&](FVector V)
	{
		for(int32 X=-1; X<=1; ++X)
		for(int32 Y=-1; Y<=1; ++Y)
		{
			for (auto It=Grid.CreateConstKeyIterator(Cell(V)+FIntPoint(X,Y)); It; ++It)
			{
				if (FVector::DistSquared2D(It.Value().Center,V)<FMath::Square(It.Value().Radius)) { return true; }
			}
		}
		return false;
	};
	TInlineComponentArray<UInstancedStaticMeshComponent*> Trees(Forest);
	int32 Total=0, FirTotal=0, SkinnedTotal=0, Tall=0, Young=0, Near=0, NearTall=0;
	Forest->Modify();
	for (auto* C : Trees)
	{
		if (!C->GetStaticMesh() || !C->GetStaticMesh()->GetName().StartsWith(TEXT("SM_Fir_Tree_"))) { continue; }
		const double Crown = C->GetStaticMesh()->GetBoundingBox().Max.Z;
		TArray<FTransform> Updates;
		TArray<int32> Remove;
		for (int32 I=0; I<C->GetInstanceCount(); ++I)
		{
			FTransform T;
			if (!C->GetInstanceTransform(I,T,true)) { return false; }
			const FVector V = T.GetLocation();
			if (Layout.IsOpen(V,165) || Layout.OnTrail(V,50) || InRock(V)) { Remove.Add(I); continue; }
			FRandomStream Local(HashCombine(GetTypeHash(FMath::RoundToInt(V.X)),GetTypeHash(FMath::RoundToInt(V.Y))));
			const float Band = FMath::PerlinNoise2D(FVector2D(V)/4900.);
			const float Draw = Local.FRand();
			const bool bGiant = Draw>.953f || C->GetInstanceCount()<30;
			const bool bYoung = !bGiant && Draw<.14f-.10f*Band;
			const float Height = bGiant ? Local.FRandRange(3300,4150) : bYoung ? Local.FRandRange(620,1280)
				: FMath::Clamp(Local.FRandRange(1660,2670)+Band*800,1450.f,3150.f);
			const double Z = Height/Crown;
			const double XY = FMath::Clamp(Z*.62, .75, 2.05)*Local.FRandRange(.85f,1.08f);
			T.SetScale3D(FVector(XY,XY,Z));
			const float Yaw = Local.FRandRange(0,360);
			T.SetRotation(FRotator(Local.FRandRange(-1.7f,1.7f),Yaw,0).Quaternion());
			Updates.Add(T);
			++Total;
			++FirTotal;
			Tall += Height>2600;
			Young += bYoung;
			if (FVector::DistSquared2D(V,Layout.Origin)<FMath::Square(12000.f)) { ++Near; NearTall += Height>2600; }
			if (Band<.08f && Local.FRand()<.20f)
			{
				for(int32 K=0; K<3; ++K)
				{
					const float ShrubYaw = Local.FRandRange(0,360);
					Shrub(V+FRotator(0,ShrubYaw,0).Vector()*Local.FRandRange(110,330));
				}
			}
		}
		C->Modify();
		if (!Remove.IsEmpty() && !C->RemoveInstances(Remove)) { return false; }
		if (!Updates.IsEmpty() && !C->BatchUpdateInstancesTransforms(0,Updates,true,true,true)) { return false; }
	}
	TInlineComponentArray<UInstancedSkinnedMeshComponent*> SkinnedTrees(Forest);
	for (auto* C : SkinnedTrees)
	{
		USkinnedAsset* Asset = C->GetSkinnedAsset();
		const int32 Count = C->GetInstanceCount();
		if (!Asset || Count == 0) { continue; }
		const FBoxSphereBounds Bounds = Asset->GetBounds();
		const double Crown = FMath::Max(100.0, double(Bounds.Origin.Z + Bounds.BoxExtent.Z));
		TArray<TPair<FPrimitiveInstanceId, FTransform>> KeptUpdates;
		TArray<FPrimitiveInstanceId> RemoveIds;
		KeptUpdates.Reserve(Count);
		for (int32 I = 0; I < Count; ++I)
		{
			const FPrimitiveInstanceId Id = C->GetInstanceId(I);
			FTransform T;
			if (!C->GetInstanceTransform(Id, T, true)) { return false; }
			const FVector V = T.GetLocation();
			if (Layout.IsOpen(V, 165) || Layout.OnTrail(V, 50) || InRock(V)) { RemoveIds.Add(Id); continue; }
			FRandomStream Local(HashCombine(GetTypeHash(FMath::RoundToInt(V.X)), GetTypeHash(FMath::RoundToInt(V.Y))));
			const float Band = FMath::PerlinNoise2D(FVector2D(V) / 4900.);
			const double Scale = FMath::Clamp(double(Local.FRandRange(0.85f, 1.22f) + Band * 0.12f), 0.72, 1.38);
			T.SetScale3D(FVector(Scale));
			T.SetRotation(FRotator(Local.FRandRange(-2.0f, 2.0f), Local.FRandRange(0.f, 360.f), Local.FRandRange(-2.0f, 2.0f)).Quaternion());
			KeptUpdates.Emplace(Id, T);
			const double Height = Scale * Crown;
			++Total;
			++SkinnedTotal;
			Tall += Height > 2600.0;
			Young += Height < 1300.0;
			if (FVector::DistSquared2D(V, Layout.Origin) < FMath::Square(12000.f)) { ++Near; NearTall += Height > 2600.0; }
			if (Band < .08f && Local.FRand() < .18f)
			{
				for (int32 K = 0; K < 3; ++K)
				{
					const float ShrubYaw = Local.FRandRange(0, 360);
					Shrub(V + FRotator(0, ShrubYaw, 0).Vector() * Local.FRandRange(110, 330));
				}
			}
		}
		C->Modify();
		for (const auto& Pair : KeptUpdates)
		{
			if (!C->SetInstanceTransform(Pair.Key, Pair.Value, true)) { return false; }
		}
		if (!RemoveIds.IsEmpty()) { C->RemoveInstances(RemoveIds); }
	}
	for (const auto& Group : Rocks) { Group.Commit(this); }
	for (const auto& Group : Rubble) { Group.Commit(this); }
	for (const auto& Group : Shrubs) { Group.Commit(this); }
	UE_LOG(LogERRecycle, Log, TEXT("[Valley] trees=%d fir=%d megaplant=%d tall=%d young=%d near=%d nearTall=%d rocks=%d rubble=%d shrubs=%d concrete=%d"),
		Total,FirTotal,SkinnedTotal,Tall,Young,Near,NearTall,BoulderCount,ChipCount,ShrubCount,Stone.Items.Num());
	return Total>2500 && Near>15 && NearTall>0 && BoulderCount>500 && ShrubCount>500;
}
#endif
