#include "Sanctum/SanctumGameMode.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Core/ERLog.h"

namespace ER::Sanctum
{
namespace
{
enum EFinish { Slab, Onyx, Stone, Collider, Ink, Metal, Lamp, Amber, Ice, Water, Oculus, Arcade, Tower, Rib, Tree, Vault, Lantern, Votive, Clepsydra, Flowers, Count };
const FLinearColor Cool(.62f,.82f,1.f), Warm(1.f,.72f,.42f);

struct FConstruction
{
	AActor* Owner;
	TArray<FTransform> Parts[Count];
	UStaticMesh* Mesh[Count] = {};
	UMaterialInterface* Mat[Count] = {};
	FVector Origin = FVector::ZeroVector;
	FQuat Basis = FQuat::Identity;

	explicit FConstruction(AActor* InOwner) : Owner(InOwner)
	{
		auto* Cube = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
		auto* Concrete = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/WFC/Temple/M_TemplePrecast.M_TemplePrecast"));
		auto* Inlay = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/WFC/Temple/M_TempleInlay.M_TempleInlay"));
		auto* Glow = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Voxel/Materials/M_Voxel_Glow.M_Voxel_Glow"));
		for (int32 I=0; I<Oculus; ++I) Mesh[I] = Cube;
		auto* WaterMaterial=UMaterialInstanceDynamic::Create(Inlay,Owner);
		WaterMaterial->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.023f,.096f,.113f));
		WaterMaterial->SetScalarParameterValue(TEXT("Metal"),.15f);
		WaterMaterial->SetScalarParameterValue(TEXT("Roughness"),.19f);
		WaterMaterial->SetScalarParameterValue(TEXT("Ripple"),.08f);
		Mat[Water]=WaterMaterial;
		for (int32 I : {Slab,Onyx,Stone,Ink,Metal})
		{
			auto* M = UMaterialInstanceDynamic::Create(I==Metal ? Inlay : Concrete,Owner);
			const bool bDark = I==Ink || I==Onyx;
			M->SetVectorParameterValue(TEXT("Tint"),bDark ? FLinearColor(.034f,.038f,.042f) :
				I==Metal ? FLinearColor(.29f,.22f,.15f) : FLinearColor(.56f,.55f,.51f));
			Mat[I]=M;
		}
		for (int32 I : {Lamp,Amber,Ice})
		{
			auto* M = UMaterialInstanceDynamic::Create(Glow,Owner);
			const FLinearColor Hue = I==Lamp ? FLinearColor(1,.94f,.81f) : I==Amber ? FLinearColor(1,.24f,.045f) : Cool;
			for (const TCHAR* Param : {TEXT("ColorA"),TEXT("ColorB")}) M->SetVectorParameterValue(Param,Hue);
			M->SetScalarParameterValue(TEXT("EmissiveStrength"),I==Amber ? 5.f : 3.f);
			M->SetScalarParameterValue(TEXT("FlowSpeed"),0);
			Mat[I]=M;
		}
		const TCHAR* Names[] = {TEXT("Oculus"),TEXT("Arcade"),TEXT("Belfry"),TEXT("Rib"),TEXT("SilverTree"),
			TEXT("Vault"),TEXT("Lantern"),TEXT("Votive"),TEXT("Clepsydra")};
		static_assert(UE_ARRAY_COUNT(Names)==Flowers-Oculus);
		for (int32 I=0; I<int32(UE_ARRAY_COUNT(Names)); ++I)
			Mesh[Oculus+I]=LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/WFC/Temple/SM_Temple%s.SM_Temple%s"),Names[I],Names[I]));
		Mesh[Flowers]=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Foliage/Foliage/Flower/SM_Flower_02.SM_Flower_02"));
	}

	void Frame(FVector P,double Yaw=0)
	{
		Origin=P;
		Basis=FRotator(0,Yaw,0).Quaternion();
	}
	FVector World(FVector P) const { return Origin+Basis.RotateVector(P); }

	void Part(EFinish M,FVector P,FVector Size,double Yaw=0)
	{
		check(Size.GetMin()>0);
		Parts[M].Emplace(Basis*FRotator(0,Yaw,0).Quaternion(),World(P),M<Oculus ? Size*.01 : Size);
	}
	void Ramp(FVector From,FVector To,double Width)
	{
		const FQuat Slope=(To-From).Rotation().Quaternion();
		Parts[Slab].Emplace(Basis*Slope,World((From+To)*.5-Slope.GetUpVector()*48),
			FVector(FVector::Distance(From,To),Width,96)*.01);
	}
	// Local coordinates always point at the focal wall or down the corridor.
	void Box(EFinish M,double X,double Y,double Z,double L,double W,double H)
	{
		Part(M,{X,Y,Z},{L,W,H});
	}
	void ArcadeWithCollision(FVector P,FVector Scale,double Yaw=0)
	{
		Part(Arcade,P,Scale,Yaw);
		const FQuat Rot=FRotator(0,Yaw,0).Quaternion();
		for (int32 S : {-1,1})
			Part(Collider,P+Rot.RotateVector({S*258.*Scale.X,0,520.*Scale.Z}),{80.*Scale.X,124.*Scale.Y,1040.*Scale.Z},Yaw);
	}
	void Light(FVector P,FLinearColor Color,float Power,float Radius,bool bKey=false)
	{
		UPointLightComponent* L;
		if (bKey)
		{
			auto* Spot=NewObject<USpotLightComponent>(Owner);
			Spot->SetInnerConeAngle(24);
			Spot->SetOuterConeAngle(57);
			L=Spot;
		}
		else L=NewObject<UPointLightComponent>(Owner);
		L->SetupAttachment(Owner->GetRootComponent());
		L->SetMobility(EComponentMobility::Movable);
		L->SetRelativeLocation(World(P));
		L->SetRelativeRotation(Basis*FRotator(-77,180,0).Quaternion());
		L->SetCastShadows(bKey);
		L->SetUseInverseSquaredFalloff(false);
		L->SetLightFalloffExponent(2);
		L->SetLightColor(Color);
		L->SetIntensity(Power);
		L->SetAttenuationRadius(Radius);
		L->RegisterComponent();
	}
	void Flush()
	{
		for (int32 I=0; I<Count; ++I)
		{
			if (Parts[I].IsEmpty()) continue;
			if (!Mesh[I]) { UE_LOG(LogERWFC,Error,TEXT("[Sanctum] Missing mesh %d"),I); continue; }
			auto* C=NewObject<UInstancedStaticMeshComponent>(Owner);
			C->SetupAttachment(Owner->GetRootComponent());
			C->SetStaticMesh(Mesh[I]);
			if (Mat[I]) C->SetMaterial(0,Mat[I]);
			const bool bSolid=I==Slab || I==Onyx || I==Stone || I==Collider;
			const bool bNav=I==Slab || I==Onyx || I==Collider;
			C->SetCollisionProfileName(bSolid ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
			C->SetCanEverAffectNavigation(bNav);
			if (I==Collider)
			{
				C->SetVisibility(false);
				C->SetHiddenInGame(true);
				C->SetCastShadow(false);
			}
			else if (I>=Lamp && I<=Ice) C->SetCastShadow(false);
			C->AddInstances(Parts[I],false,false,false);
			C->RegisterComponent();
		}
	}

	UStaticMeshComponent* Movable(EFinish M)
	{
		auto* C=NewObject<UStaticMeshComponent>(Owner);
		C->SetupAttachment(Owner->GetRootComponent());
		C->SetMobility(EComponentMobility::Movable);
		C->SetStaticMesh(Mesh[M]);
		C->SetMaterial(0,Mat[M]);
		C->SetCollisionProfileName(M==Onyx ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
		C->SetCanEverAffectNavigation(false);
		C->SetCastShadow(false);
		C->SetVisibility(false);
		C->RegisterComponent();
		return C;
	}

	void Hallway(const FRoom& A,const FRoom& B)
	{
		const FVector Axis=(B.Center()-A.Center()).GetSafeNormal();
		Frame(A.Center()+Axis*A.Half,Axis.Rotation().Yaw);
		const double L=Pitch-A.Half-B.Half;
		Box(Slab,L/2,0,-50,L,840,100);
		Box(Onyx,L/2,0,490,L,840,100);
		Box(Lamp,L/2,0,437,L-110,15,5);
		for (int32 S : {-1,1})
		{
			Box(Slab,L/2,370*S,220,L,100,440);
			Box(Ink,L/2,316*S,112,L,9,224);
			Box(Metal,L/2,312*S,227,L,10,6);
			Box(Ice,L/2,301*S,18,L,6,4);
			for (int32 J=1;J<L/380.;++J)
				Box(Stone,J*380,S*305,220,36,30,440);
		}
		Light({L/2,0,343},Cool,2.2f,L*.64f);
	}

	void Envelope(const FRoom& R)
	{
		const double A=R.Half,H=R.Height;
		Frame(R.Center());
		Box(Onyx,0,0,H+60,2*A+240,2*A+240,120);
		for (int32 D=0;D<4;++D)
		{
			Frame(R.Center(),D*90);
			if (!R.Open(D)) Box(Slab,A+60,0,H/2,120,2*A+120,H);
			else
			{
				Box(Slab,A+60,0,(H+DoorHeight)/2,120,DoorHalf*2,H-DoorHeight);
				for (int32 S : {-1,1})
				{
					Box(Slab,A+60,S*(A+60+DoorHalf)/2,H/2,120,A+60-DoorHalf,H);
					Box(Onyx,A-58,S*393,270,116,146,540);
					Box(Ice,A-118,S*339,212,6,9,417);
				}
				Box(Onyx,A-58,0,490,116,640,100);
				Box(Lamp,A-121,0,465,8,420,9);
				Box(Metal,A-80,0,1,145,630,2);
			}
			// A continuous shadow line, coffered ceiling and fine transverse joints.
			Box(Ink,A-22,0,H-160,48,2*A,320);
			Box(Lamp,A-53,0,H-306,16,2*A-160,9);
			for (int32 S : {-1,1})
			{
				Box(Ink,A-10,S*(A+520)/2,52,22,A-520,104);
				for (int32 J=0;J<3;++J)
				{
					const double Y=S*(A-225-J*(A-1140)/3);
					Box(Stone,A-69,Y,H/2,138,116,H);
					Box(Ink,A-140,Y,H*.53,8,22,H*.88);
				}
			}
		}
	}

	// Stairs measured from the low end. A 20 cm riser, flat landings at both ends.
	void Flight(FVector Start,int32 Direction,int32 Steps,double Tread,double Width)
	{
		for (int32 J=0; J<Steps; ++J)
		{
			const double X=Start.X+Direction*(J+.5)*Tread;
			Box(Slab,X,Start.Y,Start.Z+(J+1)*10,Tread,Width,(J+1)*20);
			if (J%5==0) Box(Metal,X,Start.Y,Start.Z+(J+1)*20+1,6,Width-12,2);
		}
	}

	void Sunken(const FInterior& Plan,bool bBridge)
	{
		const FQuat RoomBasis=Basis;
		for (int32 S : {-1,1})
		{
			Box(Slab,S*(Extent+1300)/2,0,-300,Extent-1300,2*Extent,600);
			Box(Slab,0,S*(Extent+1300)/2,-300,2600,Extent-1300,600);
			Box(Ice,0,S*1297,-54,2530,6,14);
			if (!bBridge)
			{
				for (int32 J=-3;J<=3;++J)
					Box(Stone,J*364,S*1210,-245,134,180,470);
			}
		}
		Box(Onyx,0,0,-530,2600,2600,100);
		Light({0,780,-160},Cool,3.5f,1450);
		Basis=RoomBasis*FRotator(0,Plan.LowerAxis*90,0).Quaternion();
		for (int32 S : {-1,1})
			Flight({S*340.,Plan.LowerLane*650.,-480},S,24,40,660);
		if (bBridge)
		{
			Basis=RoomBasis*FRotator(0,Plan.UpperAxis*90,0).Quaternion();
			auto Bridge=[&](int32 Lane)
			{
				const double Y=Lane*650.;
				for (int32 S : {-1,1})
				{
					Flight({S*2500.,Y,0},-S,30,40,600);
					Box(Onyx,0,Y+S*293,643,2600,20,86);
					Box(Metal,0,Y+S*290,689,2600,15,6);
					Box(Lamp,0,Y+S*295,520,2590,12,12);
				}
				Box(Slab,0,Y,552,2600,600,96);
				Part(Vault,{0,Y,504},{2.6,1.5,.95});
			};
			Bridge(Plan.UpperLane);
			if (Plan.bTwinBridges) Bridge(-Plan.UpperLane);
		}
		else
		{
			for (int32 J=-3;J<=3;++J)
				Part(Rib,{J*320.,0,-480},{2.65,1.25,1.48},90);
		}
		Basis=RoomBasis;
	}
	double Extent=0;

	void Lighthouse(const FInterior& Plan)
	{
		const double Top=Plan.StairSteps*18.;
		Box(Onyx,0,0,(Top-100)*.5,446,446,Top-100);
		for (int32 J=0;J<12;++J)
		{
			const double Angle=J*30.;
			const FQuat Turn=FRotator(0,Angle,0).Quaternion();
			const FVector Foot=Turn.RotateVector({245,0,Top*.5-76});
			Part(Stone,Foot,{105,74,Top-152},Angle);
			Part(Ice,Foot+Turn.RotateVector({54,0,0}),{5,10,Top-224},Angle);
		}
		for (int32 J=0;J<Plan.StairSteps;++J)
		{
			const FVector P=StairPoint(Plan,J);
			const double Yaw=Plan.StairTurn*90.+Plan.StairHand*J*6.;
			const FVector Radial=FVector(P.X,P.Y,0).GetSafeNormal();
			Part(Slab,P-FVector(0,0,42),{304,94,84},Yaw);
			Part(Ink,P+Radial*142-FVector(0,0,46),{30,91,69},Yaw);
			Part(Metal,P+FVector(0,0,1),{295,8,2},Yaw);
			Part(Stone,P+Radial*148+FVector(0,0,102),{27,94,26},Yaw);
			if (J%4==0) Part(Metal,P+Radial*146+FVector(0,0,52),{19,22,104},Yaw);
			if (J%6==0) Part(Ice,P+Radial*152-FVector(0,0,41),{5,40,14},Yaw);
		}
		const FVector End=StairPoint(Plan,Plan.StairSteps-1);
		const FVector Axis=End.GetSafeNormal2D();
		const double Yaw=Axis.Rotation().Yaw;
		const FVector Forward=FVector::CrossProduct(FVector::UpVector,Axis)*Plan.StairHand;
		// A landing that extends back over the approach forms a wall across
		// three treads at once. Extend it in the direction of travel.
		Part(Slab,Axis*586+Forward*145+FVector(0,0,Top-45),{680,332,90},Yaw);
		Box(Slab,0,0,Top-74,620,620,148);
		Box(Onyx,0,0,Top+41,492,492,82);
		Part(Lantern,{0,0,Top},{1,1,1});
		Part(Ice,{0,0,Top+189},{82,82,152},45);
		Light({0,0,Top+218},Warm,5.9f,2420);
		for (int32 S : {-1,1})
		{
			const FVector Offset=FRotator(0,Yaw,0).RotateVector({0,S*162.,0});
			Part(Metal,Axis*824+Forward*145+Offset+FVector(0,0,Top+94),{192,18,18},Yaw);
		}
	}

	void UpperGallery(const FRoom& Room,const FTowerGallery& Gallery)
	{
		const double Z=Gallery.Height;
		Frame(Room.Center(),Room.FocalWall()*90+Gallery.Yaw);
		auto Block=[&](EFinish Mat,double X,double Y,double Height,double L,double W,double H)
		{
			Box(Mat,X,Gallery.Hand*Y,Height,L,W,H);
		};
		auto Deck=[&](double X0,double X1,double Y0,double Y1,double Height)
		{
			Block(Slab,(X0+X1)/2,(Y0+Y1)/2,Height-56,X1-X0,Y1-Y0,112);
			Block(Ink,(X0+X1)/2,(Y0+Y1)/2,Height-132,X1-X0-30,Y1-Y0-32,40);
		};
		auto Rail=[&](double X0,double X1,double Y)
		{
			Block(Onyx,(X0+X1)/2,Y,Z+50,X1-X0,25,100);
			Block(Metal,(X0+X1)/2,Y,Z+104,X1-X0,34,8);
		};

		// The narrow segment mates to the last spiral landing at X=926.
		const double TerraceEdge=Gallery.ChamberEntry();
		if (Gallery.HasBend())
		{
			Deck(926,1420,-21,311,Z);
			Deck(1420,1800,-808,311,Z);
			Deck(1800,1970,-808,-408,Z);
			Rail(926,1800,304);
			Rail(926,1420,-16);
			Rail(1420,1970,-802);
			Rail(1800,1970,-412);
			Block(Onyx,1790,-47,Z+50,25,708,100);
			Part(Vault,{1483,-640*Gallery.Hand,Z-112},{1.08,1.06,.72},90);
		}
		else
		{
			Deck(926,1970,-21,311,Z);
			Rail(926,1970,-16);
			Rail(926,1970,304);
			Part(Vault,{1448,145*Gallery.Hand,Z-112},{1.04,.83,.74});
		}
		Deck(1970,2795,TerraceEdge,385,Z);
		Block(Onyx,2785,(TerraceEdge+385)/2,Z+53,24,385-TerraceEdge,106);
		for (int32 X : {2020,2750})
		{
			Block(Onyx,X,210,Z+245,92,98,490);
			Block(Lamp,X-48,210,Z+252,4,17,326);
		}
		const double SuspensionBase=Z+490;
		for (double Y : {TerraceEdge+73,315.})
		{
			Block(Stone,2730,Y,(Room.Height+SuspensionBase)*.5,114,94,Room.Height-SuspensionBase);
			Block(Ink,2729,Y,(Room.Height+SuspensionBase)*.5,44,103,Room.Height-SuspensionBase-80);
			Block(Stone,2730,Y,Z+462,250,210,56);
		}
		if (Gallery.HasStair())
		{
			const int32 Steps=FMath::RoundToInt(Z/36.);
			constexpr double Run=1020, TurnDepth=330, Width=360;
			const double Tread=Run/Steps;
			const double FirstX=2210, SecondX=2610;
			for (int32 Step=0;Step<Steps;++Step)
			{
				const double Y=385+(Step+.5)*Tread;
				const double Down=(Step+1)*18.;
				Block(Slab,FirstX,Y,Z-Down-56,Width,Tread,112);
				Block(Slab,SecondX,385+Run-(Step+.5)*Tread,Z*.5-Down-56,Width,Tread,112);
				if (Step%6==0)
				{
					Block(Ice,FirstX-169,Y,Z-Down+9,6,26,15);
					Block(Lamp,SecondX+169,770+Run-Y,Z*.5-Down+9,6,26,15);
				}
			}
			Deck(2030,2790,385+Run,385+Run+TurnDepth,Z*.5);
			Block(Onyx,2410,385+Run+TurnDepth-12,Z*.5+52,760,22,104);
			Block(Stone,2410,385+Run+TurnDepth*.5,Z*.25-56,545,200,Z*.5);
			Rail(1970,2030,378);
		}
		else Rail(1970,2795,378);

		if (Gallery.HasReliquary())
		{
			const double Back=TerraceEdge-815;
			Deck(1980,2795,Back,TerraceEdge,Z);
			Block(Onyx,1993,(Back+TerraceEdge)/2,Z+267,26,815,534);
			Block(Slab,2782,(Back+TerraceEdge)/2,Z+267,26,815,534);
			Block(Onyx,2388,Back+27,Z+267,815,54,534);
			Block(Slab,2388,(Back+TerraceEdge)/2,Z+548,815,815,90);
			// An offset masonry screen conceals the pedestal until the
			// player passes through the opening on the left.
			Block(Slab,2580,TerraceEdge-240,Z+237,414,114,474);
			Block(Stone,2361,TerraceEdge-240,Z+237,26,142,480);
			Block(Onyx,2500,TerraceEdge-595,Z+38,182,182,76);
			Block(Metal,2500,TerraceEdge-595,Z+81,193,193,10);
			Block(Lamp,2395,TerraceEdge-768,Z+454,502,24,8);
			Block(Ice,2080,TerraceEdge-55,Z+10,12,86,12);
			Part(Votive,{2388,Gallery.Hand*(Back+82),Z+40},{.79,.62,.90});
			Light({2460,Gallery.Hand*(TerraceEdge-600),Z+337},Warm,5.2f,750);
		}
		else Rail(1970,2795,-379);

		Light({2230,160*Gallery.Hand,Z+490},Cool,3.9f,1260);
	}

	void Grove(double X,double Y,double Scale,FRandomStream& Rng)
	{
		Box(Onyx,X,Y,39,640,640,78);
		Box(Metal,X,Y,80,610,610,4);
		Box(Ink,X,Y,83,580,580,5);
		Part(Tree,{X,Y,83},FVector(Scale),Rng.FRandRange(0,360));
		Box(Collider,X,Y,83+220*Scale,90*Scale,90*Scale,440*Scale);
		if (Mesh[Flowers])
		{
			const FBox Bounds=Mesh[Flowers]->GetBoundingBox();
			const FVector Base(Bounds.GetCenter().X,Bounds.GetCenter().Y,Bounds.Min.Z);
			for (int32 J=0;J<54;++J)
			{
				const double A=J*2.39996, Radius=100+150*FMath::Sqrt(J/54.);
				const double S=Rng.FRandRange(52,95)/FMath::Max(Bounds.GetSize().GetMax(),1.);
				const FQuat Q(FVector::UpVector,A);
				Parts[Flowers].Emplace(Basis*Q,World(FVector(X+Radius*FMath::Sin(A),Y+Radius*FMath::Cos(A),84)-Q.RotateVector(Base*S)),FVector(S));
			}
		}
		Light({X-270,Y,640},Warm,4.2f,1580);
	}

	void SideAisle(const FRoom& R)
	{
		const FAisle Bays=CollapseAisle(R.DetailSeed,ReserveAisle(R));
		for (int32 I=0;I<BayCount;++I)
		{
			const FVector Bay=AisleBay(I);
			const double X=Bay.X, Y=Bay.Y;
			switch (Bays[I])
			{
			case EBay::Open: break;
			case EBay::Pier:
				Box(Slab,X,Y,421,156,146,842);
				Box(Metal,X,Y,849,162,150,15);
				Box(Ink,X+79,Y,437,4,19,790);
				break;
			case EBay::Screen:
				Box(Onyx,X,Y,160,108,648,320);
				Box(Stone,X,Y,339,122,665,38);
				Box(Ice,X+56,Y,277,6,485,5);
				break;
			case EBay::Arch:
				Part(Rib,{X,Y,0},{1,1,1.16},90);
				for (int32 S : {-1,1}) Box(Slab,X,Y+S*311,153,74,57,306);
				Box(Onyx,X,Y,652,68,580,68);
				break;
			}
		}
	}

	void FurnishPerimeter(const FRoom& Room)
	{
		const FQuat RoomBasis=Basis;
		FRandomStream Detail(Room.DetailSeed ^ 0x04E8AF);
		const double Wall=Room.Half;
		for (int32 Side : {-1,1})
		{
			// Keep the portal axes and the playable routes in the middle
			// clear. Furnish two asymmetrical bays against the side walls.
			Basis=RoomBasis*FRotator(0,Side*90,0).Quaternion();
			const double Offset=Side*Wall*.59;
			const double Gap=Detail.RandRange(94,138);
			const double Crown=Room.Hall==EHall::Arrival ? 558. : Detail.RandRange(615,976);
			const bool bVotive=Detail.RandRange(0,2)!=0 && Room.Hall!=EHall::Crypt;
			auto Bay=[&](EFinish Mat,double X,double Y,double Z,double L,double W,double H)
			{
				Box(Mat,Wall-X,Offset+Y,Z,L,W,H);
			};
			Bay(Onyx,80,0,Crown/2,160,8*Gap,Crown);
			Bay(Stone,196,0,Crown+22,375,8*Gap,44);
			Bay(Stone,195,0,25,375,8*Gap,50);
			if (bVotive)
			{
				Part(Votive,{Wall-233,Offset,48},{Gap/99.,1.35,(Crown-48)/480.},90);
			}
			else
			{
				for (int32 J : {-3,-2,-1,1,2,3})
				{
					const double Rise=Crown-30*FMath::Abs(J);
					Bay(Stone,202,J*Gap,Rise*.5,385,42,Rise);
					Bay(Ink,396,J*Gap,Rise*.56,6,12,Rise*.73);
				}
			}
			Bay(Lamp,381,0,Crown-9,14,Gap*6.8,8);
			for (int32 J=0;J<4;++J)
				Bay(Metal,445+J*64,0,1,8,Gap*(5.-.7*J),2);

			if (Room.Hall==EHall::Crypt || Room.Hall==EHall::Gate)
			{
				// Covered cisterns and stepping ledges signal water at floor level.
				Bay(Onyx,308,0,40,405,Gap*4.3,80);
				Bay(Metal,310,0,82,380,Gap*3.8,4);
				for (int32 J : {-1,1}) Bay(Ice,447,J*Gap,83,36,5,6);
			}
			else if (Room.Hall==EHall::Towers)
			{
				Bay(Onyx,308,0,54,350,Gap*4.5,108);
				for (int32 J : {-1,0,1})
				{
					const double Height=J==0 ? 280 : 157;
					Bay(Stone,292,J*Gap,108+Height*.5,158,46,Height);
					Bay(Amber,290,J*Gap,114+Height,40,38,12);
				}
			}
			else
			{
				Bay(Onyx,298,0,26,348,Gap*4.5,52);
				Bay(Stone,301,0,54,338,Gap*4.4,8);
				Bay(Metal,469,0,42,10,Gap*4,10);
			}
			Light({Wall-544,Offset,Crown*.79},Side>0 ? Warm : Cool,2.15f,1050);
			if (Room.Hall==EHall::Hollow || Room.Hall==EHall::Towers || Room.Hall==EHall::Abbey)
			{
				// Smaller light wells and inlaid course joints give a visual
				// scale between the occupied alcoves and the far ceiling.
				for (int32 Level : {1,2})
				{
					const double Z=Crown+Level*850.;
					Bay(Stone,133,0,Z,265,8.7*Gap,125);
					Bay(Ink,266,0,Z-81,21,8.5*Gap,42);
					for (int32 J : {-3,-1,1,3})
					{
						Bay(Stone,157,J*Gap,Z+270,307,62,485);
						Bay(Ink,315,J*Gap,Z+300,9,16,432);
					}
				}
			}
		}
		Basis=RoomBasis;
	}

	void Chapel(const FRoom& Room,int32 Side)
	{
		const FVector Center=SideChapel(Room,Side);
		const double X=Center.X,Y=Center.Y;
		Box(Slab,X,Y,440,740,840,104);
		Box(Onyx,X-354,Y,196,32,840,392);
		Box(Slab,X,Y+Side*402,196,680,36,392);
		Box(Slab,X+354,Y+Side*173,196,32,494,392);
		Box(Onyx,X-155,Y-Side*406,196,354,28,392);
		Box(Onyx,X-268,Y,62,127,329,124);
		Box(Metal,X-268,Y,126,130,331,4);
		Box(Lamp,X,Y+Side*333,379,556,16,8);
		Box(Ice,X+357,Y-Side*227,33,5,84,16);
		Part(Votive,{X-320,Y,0},{.83,.44,.73},90);
		Light({X+50,Y,308},Warm,1.9f,560);
	}

	void Reservoir(const FRoomAssembly& Assembly)
	{
		// Two walkable channels flank the central dam. Its lower crosscut
		// is offset from the bridges at floor level.
		const double Tunnel=Assembly.Side*720.;
		Box(Slab,0,0,-56,1140,2*Extent,112);
		for (int32 S : {-1,1})
		{
			Box(Slab,S*(Extent+1530)/2,0,-60,Extent-1530,2*Extent,120);
			Box(Slab,S*1050,0,-540,960,3920,120);
			Box(Slab,S*1530,0,-240,32,3920,480);
			for (int32 Bank : {-1,1})
			{
				Box(Slab,S*1050,Bank*(Extent+1960)/2,-56,960,Extent-1960,112);
				const double End=Bank*1960.;
				const double Opening=Tunnel+Bank*252.;
				Box(Onyx,S*554,(End+Opening)/2,-296,32,FMath::Abs(End-Opening),368);
				for (int32 J=0;J<24;++J)
				{
					const double Rise=(J+1)*20.;
					Box(Slab,S*1050,Bank*(1000+(J+.5)*40),-480+Rise*.5,842,40,Rise);
				}
			}
			const double Cross=-S*Assembly.Side*620.;
			DeckOverChannel(S,Cross);
			if (Assembly.bSecondCrossing) DeckOverChannel(S,-Cross);
			Box(Water,S*1390,0,-478,192,1790,4);
			Box(Metal,S*1287,0,-473,14,1804,14);
			Box(Ink,S*1479,0,-473,11,1804,14);
			for (int32 J=-2;J<=2;++J)
			{
				Box(Stone,S*1506,J*375,-251,51,96,360);
				Box(Ice,S*1474,J*375,-339,6,40,99);
			}
			Box(Stone,S*416,-Tunnel,670,172,360,1340);
			Box(Ink,S*327,-Tunnel,610,7,85,1140);
			Box(Lamp,S*322,-Tunnel,405,9,21,675);
			Light({S*1070.,-380,-214},Cool,3.2f,1280);
		}
		Box(Slab,0,Tunnel,-536,1140,544,112);
		for (int32 Edge : {-1,1})
			Box(Onyx,0,Tunnel+Edge*265,-296,1140,26,368);
		Box(Lamp,0,Tunnel,-117,552,21,8);
		Box(Stone,0,-Tunnel,1320,976,414,154);
		Part(Clepsydra,{0,-Tunnel,1395},{1.14,1.44,1.51});
		Light({0,Tunnel,-302},Warm,2.7f,645);
	}

	void DeckOverChannel(int32 Side,double Y)
	{
		Box(Slab,Side*1050,Y,-53,960,434,106);
		for (int32 Edge : {-1,1})
		{
			Box(Onyx,Side*1050,Y+Edge*205,47,960,23,94);
			Box(Metal,Side*1050,Y+Edge*205,97,958,28,6);
		}
	}

	void Archive(const FRoomAssembly& Assembly)
	{
		const double Z=Assembly.StoreySteps*20.;
		const double Tread=1320./Assembly.StoreySteps;
		for (int32 Side : {-1,1})
		{
			Flight({Side*Assembly.Side*2640.,Side*1500.,0},-Side*Assembly.Side,Assembly.StoreySteps,Tread,540);
			Box(Slab,0,Side*1500,Z-58,2640,590,116);
			Box(Slab,-Side*Assembly.Side*1650.,Side*1500,Z-58,660,590,116);
			Box(Onyx,0,Side*1783,Z+52,2638,23,104);
			Box(Lamp,0,Side*1770,Z-113,2590,14,13);
			for (int32 Bay=-2;Bay<=2;++Bay)
			{
				const double X=Bay*690.;
				const double Height=2100.-112*FMath::Abs(Bay);
				Box(Slab,X,Side*2330,Height/2,128,930,Height);
				Box(Ink,X,Side*1863,Height*.5,44,10,Height*.89);
				if (Bay<2)
				{
					Part(Votive,{X+345,Side*2650.,0},{.72,.77,.46},Side==1 ? 0 : 180);
					Box(Onyx,X+343,Side*2400,37,461,408,74);
				}
			}
			ArcadeWithCollision({0,Side*1800.,Z},{.92,.72,.71});
			Light({-540,Side*1560.,Z+400},Warm,3.6f,1540);
		}
		auto Span=[&](double X)
		{
			Box(Slab,X,0,Z-54,578,2410,108);
			Part(Vault,{X,0,Z-108},{2.4,1.36,.63},90);
			for (int32 Side : {-1,1})
				Box(Onyx,X+Side*277,0,Z+52,22,2410,104);
		};
		Span(Assembly.Side*710.);
		if (Assembly.bSecondCrossing) Span(-Assembly.Side*710.);
	}

	void Theatre(const FRoomAssembly& Assembly)
	{
		// Four seating terraces have two continuous ramped aisles.
		// The uppermost terrace leads behind the tall stage wall.
		for (int32 Side : {-1,1})
		{
			for (int32 Tier=0;Tier<4;++Tier)
			{
				const double Height=(Tier+1)*120.;
				const double Y=Side*(880+Tier*360+180);
				for (double X : {-1605.,0.,1605.})
				{
					const double Span=X==0 ? 940. : 1350.;
					Box(Slab,X,Y,Height*.5,Span,360,Height);
					const bool bTrim=(Tier==3 && X!=0);
					const double BenchX=bTrim ? FMath::Sign(X)*1416. : X;
					const double BenchLen=bTrim ? 888. : Span-84;
					const double InkLen=bTrim ? 862. : Span-110;
					Box(Stone,BenchX,Y+Side*104,Height+27,BenchLen,94,54);
					Box(Ink,BenchX,Y+Side*156,Height+41,InkLen,11,14);
				}
				for (int32 Lane : {-1,1})
				{
					Box(Lamp,Lane*495,Y,Height+3,13,297,6);
				}
			}
			for (int32 Lane : {-1,1})
				Ramp({Lane*700.,Side*880.,0},{Lane*700.,Side*2320.,480},460);
			Box(Slab,0,Side*2460,421,4560,280,118);
		}
		auto Backstage=[&](int32 End)
		{
			// A dedicated end landing overlaps the tier at full height.
			// The long rear deck then runs past the end of the stage wall.
			Box(Slab,End*2510,0,421,460,4640,118);
			for (int32 Side : {-1,1})
			{
				Box(Slab,End*2100,Side*2240,421,360,420,118);
				Ramp({End*2510.,Side*3150.,0},{End*2510.,Side*2320.,480},452);
				Box(Onyx,End*2655,Side*979,526,25,1940,92);
				Part(Rib,{End*2400.,Side*1940.,480},{.77,.76,.77});
			}
			Box(Onyx,End*2030,0,1340,155,2380,2680);
			for (int32 J=-3;J<=3;++J)
				Box(Stone,End*1942,J*338,1240,21,88,2480);
			Box(Lamp,End*1930,0,2220,8,2190,31);
			Light({End*2280.,0,875},Warm,4.1f,1390);
		};
		Backstage(Assembly.Side);
		if (Assembly.bSecondCrossing) Backstage(-Assembly.Side);
		Light({0,0,1240},Cool,4.2f,2690);
	}

	void Room(const FRoom& R)
	{
		FRandomStream Detail(R.DetailSeed);
		Extent=R.Half;
		const double A=Extent,H=R.Height;
		Envelope(R);
		Frame(R.Center(),R.FocalWall()*90);
		const FInterior Interior=PlanInterior(R.DetailSeed);
		const FRoomAssembly Assembly=PlanAssembly(R);
		const bool bHollow=R.Hall==EHall::Hollow;
		const bool bCrypt=R.Hall==EHall::Crypt;
		if (bHollow || bCrypt) Sunken(Interior,bHollow);
		else if (R.Hall==EHall::Reservoir)
		{
			Frame(R.Center(),(R.FocalWall()+Assembly.Turn)*90);
			Reservoir(Assembly);
			Frame(R.Center(),R.FocalWall()*90);
		}
		else Box(Slab,0,0,-65,2*A,2*A,130);
		if (R.HasAisle()) SideAisle(R);
		FurnishPerimeter(R);
		Chapel(R,Assembly.Side);

		// Shallow door-side galleries give a human scale under the roof.
		// A sealed light chamber is backed by concrete, including behind the oculus.
		const bool bTall=R.Hall!=EHall::Arrival;
		Light({A*.22,-A*.18,FMath::Min(3050.,H*.77)},bCrypt ? Cool : FLinearColor(1,.91f,.79f),7.8f,
			bTall ? 6050.f : 3150.f,true);
		Light({-A*.37,A*.23,FMath::Min(1460.,H*.57)},Cool,2.3f,A*1.13);
		Light({A*.55,0,FMath::Min(1340.,H*.62)},Warm,2.9f,A*.97);
		for (int32 S : {-1,1})
		{
			for (int32 K=1;K<=4;++K)
			{
				Box(Stone,0,S*(K*A/5),H-125,2*A,96,250);
				Box(Ink,0,S*(K*A/5),H-256,2*A,36,12);
			}
			// Segmented bands outline a safe perimeter lane around the central structure.
			for (int32 D=0;D<2;++D)
			{
				Part(Metal,D==0 ? FVector(0,S*(A-690),.7) : FVector(S*(A-690),0,.7),
					{2*A-1380,7,1.4},D*90);
			}
		}
		if (R.Hall==EHall::Archive || R.Hall==EHall::Theatre)
		{
			Frame(R.Center(),(R.FocalWall()+Assembly.Turn)*90);
			if (R.Hall==EHall::Archive) Archive(Assembly);
			else Theatre(Assembly);
		}
		else if (bHollow || R.Hall==EHall::Gate)
		{
			const double Scale=bHollow ? 1.23 : 1.;
			Box(Ink,A-160,0,2230,40,4720,4460);
			for (int32 S : {-1,1})
			{
				Box(Stone,A-230,S*680,1950,130,1280,3580);
				Box(Lamp,A-306,S*28,1890,8,30,3520);
			}
			Part(Oculus,{A-780,0,0},{Scale,1,Scale},90);
			// Solid sill and plinth keep the decorative mesh out of playable space.
			Box(Onyx,A-570,0,110,1120,3660*Scale,220);
			Box(Amber,A-1135,0,184,10,1600,6);
			Light({A-1240,150,1990},Warm,5,2550);
			for (int32 S : {-1,1})
				for (int32 J=0;J<3;++J)
				{
					const double Top=H-520-J*480;
					Box(Slab,A-850-J*170,S*(A-470-J*240),Top/2,310,135,Top);
				}
			if (bHollow) Grove(-1860,1580,1.18,Detail);
		}
		else if (R.Hall==EHall::Abbey)
		{
			// The upper route can circumnavigate the court or run as a
			// single flying cloister along a different face of the hall.
			Basis*=FRotator(0,Interior.GallerySide*90,0).Quaternion();
			for (int32 S : {-1,1})
			{
				Flight({-420.,S*1550.,0},1,36,45,600);
				Box(Slab,1540,S*1550,660,680,600,120);
				Box(Onyx,1790,S*1550,300,180,600,600);
			}
			Box(Slab,2280,0,660,800,4110,120);
			Box(Onyx,2630,0,798,100,4110,156);
			if (Interior.bCrossGallery)
			{
				Box(Slab,1430,0,667,550,2740,106);
				Box(Onyx,1166,0,770,22,2740,100);
				for (int32 S : {-1,1})
					Box(Slab,1830,S*1340,667,400,580,106);
				Box(Ice,1152,0,808,8,2610,12);
			}
			for (int32 J=-3;J<=3;++J) ArcadeWithCollision({2630.,J*600.,720},{1,1,1},90);
			for (int32 J=-2;J<=2;++J)
			{
				Part(Tower,{2270.,J*770.,600},{.68,.68,.27});
				Box(Collider,2270.,J*770.,360.,240.,240.,480.);
			}
			Box(Lamp,1880,0,607,22,4090,13);
			Light({2060,0,1430},Warm,3.8f,2530);
			Grove(170,0,1.38,Detail);
		}
		else if (R.Hall==EHall::Towers)
		{
			Lighthouse(Interior);
			for (int32 J=1;J<7;++J)
			{
				const double T=Detail.GetInitialSeed()%17*.12 + J*PI/3;
				const double X=FMath::Cos(T)*2040, Y=FMath::Sin(T)*2040;
				const double Tip=Detail.RandRange(1840,3320), W=1.16;
				Part(Tower,{X,Y,H},{W,W,(H-Tip)/2100},T*180/PI);
				Box(Ice,X,Y,Tip-26,24,24,44);
			}
			Light({0,0,570},Cool,3.4f,2700);
			UpperGallery(R,PlanTowerGallery(R));
		}
		else if (R.Hall==EHall::Garden)
		{
			Grove(0,0,1.85,Detail);
			const double TerraceY=Assembly.Side*2050.;
			for (int32 S : {-1,1})
			{
				Box(Onyx,0,S*1050,41,3490,640,82);
				Box(Metal,0,S*1050,83,3430,580,3);
				Flight({S*2490.,TerraceY,0},-S,18,42,526);
				for (int32 J=-2;J<=2;++J)
					ArcadeWithCollision({J*610.,S*(S==Assembly.Side ? 2350. : 2130.),S==Assembly.Side ? 360. : 0.},
						{1,1,1},S>0 ? 0 : 180);
			}
			Box(Slab,0,TerraceY,308,3468,526,104);
			Box(Onyx,0,Assembly.Side*2303,410,3466,20,100);
			Box(Lamp,0,Assembly.Side*1790,242,3260,16,12);
			Light({0,TerraceY,690},Warm,3.2f,1350);
		}
		else if (bCrypt)
		{
			Box(Lamp,0,0,758,2740,21,12);
			Light({0,0,395},Warm,3.6f,1990);
			for (int32 S : {-1,1})
				for (int32 J=-3;J<=3;++J)
					Box(Stone,J*395,S*1760,560,82,156,1120);
		}
		else if (R.Hall==EHall::Arrival)
		{
			// A low processional sequence frames the first doorway.
			Frame(R.Center());
			for (int32 J=-3; J<=4; ++J)
			{
				Part(Rib,{J*580.,0,0},{1.36,1,1.5},90);
				for (int32 S : {-1,1})
				{
					Box(Onyx,J*580,423*S,163,90,76,326);
					Box(Lamp,J*580,380*S,116,12,8,180);
				}
			}
			Light({2280,0,350},Warm,3.7f,1620);
		}
	}
};
}
}

void ASanctumGameMode::Build()
{
	using namespace ER::Sanctum;
	Stage=GetWorld()->SpawnActor<AActor>();
	auto* Root=NewObject<USceneComponent>(Stage);
	Stage->SetRootComponent(Root);
	Root->RegisterComponent();
	FConstruction B(Stage);
	for (const FRoom& R : Floor.Rooms) B.Room(R);
	for (const FIntPoint& E : Floor.Links) B.Hallway(Floor.Rooms[E.X],Floor.Rooms[E.Y]);
	B.Flush();
	Relics.Reset(Floor.Rooms.Num());
	Relics.SetNum(Floor.Rooms.Num());
	for (int32 I=0;I<Floor.Rooms.Num();++I)
	{
		const FRoom& Room=Floor.Rooms[I];
		if (Room.Hall!=EHall::Towers) continue;
		const FTowerGallery Gallery=PlanTowerGallery(Room);
		if (!Gallery.HasReliquary()) continue;
		auto* Relic=B.Movable(Gallery.Relic==1 ? Amber : Gallery.Relic==2 ? Ice : Lamp);
		Relic->SetWorldTransform(FTransform(FRotator(29,42,45),Gallery.Point(Room,Gallery.RelicPoint()),FVector(.31,.31,.78)));
		Relic->SetVisibility(true);
		Relics[I]=Relic;
	}

	const FRoom& End=Floor.Rooms[Floor.Exit];
	const FVector P=End.Center()-FVector(End.Half-20,0,-DoorHeight*.5);
	Door=B.Movable(Onyx);
	Door->SetWorldTransform(FTransform(FQuat::Identity,P,FVector(.5,6.4,4.4)));
	Door->SetVisibility(true);
	for (int32 J=0;J<6;++J) Cores.Add(B.Movable(Amber));
	for (int32 J=0;J<32;++J) Warning.Add(B.Movable(Amber));
}
