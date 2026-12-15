#include "Sanctum/SanctumGameMode.h"
#include "Sanctum/SanctumEnemy.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Core/ERLog.h"

namespace ER::Sanctum
{
namespace
{
enum EFinish
{
	Slab, Onyx, Stone, Collider, Guard, Paving, Ink, Porcelain, Metal, Lamp, Amber, Ice, Water,
	Oculus, Arcade, Tower, Rib, Tree, Vault, Lantern, Votive, Clepsydra, Flowers,
	Halo, Sun, Nucleus, Grip, Wire, Shoe, HelixL, HelixR, Spindle, TreadCap, Sector, SectorL, Tetra, Calyx, Count
};
const FLinearColor Cool(.67f,.84f,1.f), Warm(1.f,.79f,.53f);

struct FPosterWall
{
	int32 RoomIndex = INDEX_NONE;
	int32 WallDir = 0;
};

static FPosterWall SelectPosterWall(const FFloor& Floor)
{
	auto WrapDir = [](int32 D) -> int32
	{
		return ((D % 4) + 4) % 4;
	};

	TArray<FPosterWall> Preferred;
	TArray<FPosterWall> Fallback;

	for (int32 RoomIdx = 0; RoomIdx < Floor.Rooms.Num(); ++RoomIdx)
	{
		const FRoom& R = Floor.Rooms[RoomIdx];
		if (R.Hall == EHall::Arrival)
		{
			continue;
		}

		const FInterior Interior = PlanInterior(R.DetailSeed);
		const FRoomAssembly Assembly = PlanAssembly(R);
		const FTowerGallery Gallery = (R.Hall == EHall::Towers) ? PlanTowerGallery(R) : FTowerGallery{};
		const int32 Focal = R.FocalWall();

		for (int32 Dir = 0; Dir < 4; ++Dir)
		{
			if (R.Open(Dir))
			{
				continue;
			}
			Fallback.Add({ RoomIdx, Dir });

			bool bOccupied = false;
			if ((R.Hall == EHall::Hollow || R.Hall == EHall::Gate) && Dir == Focal)
			{
				bOccupied = true;
			}
			else if (R.Hall == EHall::Abbey && Dir == WrapDir(Focal + Interior.GallerySide))
			{
				bOccupied = true;
			}
			else if (R.Hall == EHall::Towers)
			{
				const int32 TowerWall = WrapDir(FMath::RoundToInt((Focal * 90.0 + Gallery.Yaw) / 90.0));
				if (Dir == TowerWall)
				{
					bOccupied = true;
				}
			}
			else if (R.Hall == EHall::Garden)
			{
				if (Dir == WrapDir(Focal + 1) || Dir == WrapDir(Focal + 3))
				{
					bOccupied = true;
				}
			}
			else if (R.Hall == EHall::Archive)
			{
				if (Dir == WrapDir(Focal + Assembly.Turn + 1) || Dir == WrapDir(Focal + Assembly.Turn + 3))
				{
					bOccupied = true;
				}
			}
			else if (R.Hall == EHall::Theatre)
			{
				const int32 BackWall = WrapDir(Focal + Assembly.Turn + (Assembly.Side > 0 ? 0 : 2));
				if (Dir == BackWall || (Assembly.bSecondCrossing && Dir == WrapDir(BackWall + 2)))
				{
					bOccupied = true;
				}
			}

			if (!bOccupied)
			{
				Preferred.Add({ RoomIdx, Dir });
			}
		}
	}

	const TArray<FPosterWall>& Pool = !Preferred.IsEmpty() ? Preferred : Fallback;
	if (Pool.IsEmpty())
	{
		return {};
	}
	FRandomStream PosterRng(Floor.Seed ^ 0x5A1C70B);
	return Pool[PosterRng.RandRange(0, Pool.Num() - 1)];
}

struct FMonolithSpawn
{
	FVector WorldPos = FVector::ZeroVector;
	double WorldYaw = 0.0;
	double Scale = 20.0;
	float BobAmp = 48.0f;
	float BobSpeed = 0.72f;
	float YawSpeed = 4.0f;
	float TiltAmp = 1.6f;
	float Phase = 0.0f;
	TArray<FTransform> SatelliteLocalTransforms;
};

struct FConstruction
{
	AActor* Owner;
	TArray<FTransform> Parts[Count];
	UStaticMesh* Mesh[Count] = {};
	UMaterialInterface* Mat[Count] = {};
	static constexpr int32 FirTreeCount = 8;
	UStaticMesh* FirMeshes[FirTreeCount] = {};
	TArray<FTransform> FirParts[FirTreeCount];
	TArray<FMonolithSpawn> MonolithSpawns;
	FVector Origin = FVector::ZeroVector;
	FQuat Basis = FQuat::Identity;

	explicit FConstruction(AActor* InOwner) : Owner(InOwner)
	{
		auto* Cube = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
		auto* Concrete = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/WFC/Temple/M_TemplePrecast.M_TemplePrecast"));
		auto* Inlay = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/WFC/Temple/M_TempleInlay.M_TempleInlay"));
		auto* Ashlar = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Sanctum/Art/M_SanctumAshlar.M_SanctumAshlar"));
		auto* Corona = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Sanctum/Art/M_SanctumCorona.M_SanctumCorona"));
		auto* Glow = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Voxel/Materials/M_Voxel_Glow.M_Voxel_Glow"));
		for (int32 I=0; I<Oculus; ++I) Mesh[I] = Cube;
		auto* WaterMaterial=UMaterialInstanceDynamic::Create(Inlay,Owner);
		WaterMaterial->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.023f,.096f,.113f));
		WaterMaterial->SetScalarParameterValue(TEXT("Metal"),.15f);
		WaterMaterial->SetScalarParameterValue(TEXT("Roughness"),.19f);
		WaterMaterial->SetScalarParameterValue(TEXT("Ripple"),.08f);
		Mat[Water]=WaterMaterial;
		for (int32 I : {Slab,Stone,Metal})
		{
			auto* M = UMaterialInstanceDynamic::Create(I==Metal ? Inlay : Concrete,Owner);
			M->SetVectorParameterValue(TEXT("Tint"),I==Metal ? FLinearColor(.56f,.37f,.16f) :
				I==Slab ? FLinearColor(.53f,.555f,.565f) : FLinearColor(.73f,.735f,.705f));
			Mat[I]=M;
		}
		Mat[Porcelain]=Mat[Stone]; // Non-blocking white relief.
		auto StoneFinish=[&](EFinish Id,FLinearColor Tone,float Roughness)
		{
			auto* M=UMaterialInstanceDynamic::Create(Ashlar ? Ashlar : Concrete,Owner);
			M->SetVectorParameterValue(TEXT("Tint"),Tone);
			M->SetScalarParameterValue(TEXT("Roughness"),Roughness);
			Mat[Id]=M;
		};
		StoneFinish(Onyx,{.026f,.031f,.043f},.35f);
		StoneFinish(Ink,{.012f,.016f,.024f},.44f);
		StoneFinish(Paving,{.061f,.074f,.093f},.29f);
		Mesh[Halo]=Mesh[Sun]=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane"));
		Mesh[Nucleus]=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Sanctum/Art/frac_03/StaticMeshes/frac_03.frac_03"));
		Mat[Nucleus]=Mat[Metal];
		if (Corona && Ashlar)
		{
			for (int32 I : {Halo,Sun})
			{
				auto* M=UMaterialInstanceDynamic::Create(Corona,Owner);
				M->SetVectorParameterValue(TEXT("Radiance"),I==Halo ? FLinearColor(.86f,1.13f,1.21f) : FLinearColor(2.f,1.18f,.42f));
				Mat[I]=M;
			}
		}
		else UE_LOG(LogERWFC,Error,TEXT("[Sanctum] Missing Sanctum art materials"));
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
		const TCHAR* Details[]={TEXT("Grip"),TEXT("Wire"),TEXT("Shoe"),TEXT("HelixL"),TEXT("HelixR"),
			TEXT("Spindle"),TEXT("Tread"),TEXT("Sector"),TEXT("SectorL"),TEXT("Tetra"),TEXT("Calyx")};
		static_assert(UE_ARRAY_COUNT(Details)==Count-Grip);
		for (int32 I=Grip; I<Count; ++I)
		{
			const FString Name=FString(TEXT("SM_Sanctum"))+Details[I-Grip];
			Mesh[I]=LoadObject<UStaticMesh>(nullptr,*FString::Printf(
				TEXT("/Game/Sanctum/Art/%s/StaticMeshes/%s.%s"),*Name,*Name,*Name));
		}
		for (int32 I=0; I<FirTreeCount; ++I)
		{
			FirMeshes[I]=LoadObject<UStaticMesh>(nullptr,*FString::Printf(
				TEXT("/Game/Foliage/Tree/SM_Fir_Tree_%02d.SM_Fir_Tree_%02d"),I+1,I+1));
		}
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
	void OrientedBox(EFinish M,FVector P,FVector Size,const FQuat& LocalRot)
	{
		check(Size.GetMin()>0);
		Parts[M].Emplace(Basis*LocalRot,World(P),M<Oculus ? Size*.01 : Size);
	}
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
	void Atmosphere()
	{
		if (UWorld* World = Owner ? Owner->GetWorld() : nullptr)
		{
			for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
			{
				return;
			}
		}
		auto* Fog=NewObject<UExponentialHeightFogComponent>(Owner);
		Fog->SetupAttachment(Owner->GetRootComponent());
		Fog->SetFogDensity(.029f);
		Fog->SetFogHeightFalloff(.055f);
		Fog->SetFogInscatteringColor({.13f,.17f,.23f});
		Fog->SetFogMaxOpacity(.32f);
		Fog->SetStartDistance(550);
		Fog->SetVolumetricFog(true);
		Fog->SetVolumetricFogDistance(8500);
		Fog->SetVolumetricFogExtinctionScale(.64f);
		Fog->SetVolumetricFogScatteringDistribution(.35f);
		Fog->RegisterComponent();
	}
	void Light(FVector P,FLinearColor Color,float Power,float Radius,bool bKey=false)
	{
		UPointLightComponent* L;
		if (bKey)
		{
			auto* Spot=NewObject<USpotLightComponent>(Owner);
			Spot->SetInnerConeAngle(16);
			Spot->SetOuterConeAngle(43);
			Spot->SetSourceRadius(42);
			Spot->SetCastVolumetricShadow(true);
			L=Spot;
		}
		else L=NewObject<UPointLightComponent>(Owner);
		L->SetupAttachment(Owner->GetRootComponent());
		L->SetMobility(EComponentMobility::Movable);
		L->SetRelativeLocation(World(P));
		if (bKey) L->SetRelativeRotation(Basis*(-P).Rotation().Quaternion());
		L->SetCastShadows(bKey);
		L->SetVolumetricScatteringIntensity(bKey ? 1.45f : .065f);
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
			if (I>=Grip)
			{
				C->SetMaterialByName(TEXT("Ivory"),Mat[Porcelain]);
				C->SetMaterialByName(TEXT("Aurum"),Mat[Metal]);
				C->SetMaterialByName(TEXT("Basalt"),Mat[Ink]);
			}
			const bool bNav=I==Slab || I==Onyx || I==Collider || I==Paving;
			const bool bSolid=bNav || I==Stone || I==Guard;
			C->SetCollisionProfileName(bSolid ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
			C->SetCanEverAffectNavigation(bNav);
			if (I==Collider || I==Guard)
			{
				C->SetVisibility(false);
				C->SetHiddenInGame(true);
				C->SetCastShadow(false);
			}
			else if ((I>=Lamp && I<=Ice) || I==Halo || I==Sun) C->SetCastShadow(false);
			C->AddInstances(Parts[I],false,false,false);
			C->RegisterComponent();
		}
		for (int32 I=0; I<FirTreeCount; ++I)
		{
			if (FirParts[I].IsEmpty() || !FirMeshes[I]) continue;
			auto* C=NewObject<UInstancedStaticMeshComponent>(Owner);
			C->SetupAttachment(Owner->GetRootComponent());
			C->SetStaticMesh(FirMeshes[I]);
			C->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
			C->SetCanEverAffectNavigation(false);
			C->AddInstances(FirParts[I],false,false,false);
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

	// Small luminaires sit in a stepped plinth, outside the line of travel.
	void Footlight(double X,double Y)
	{
		Box(Porcelain,X,Y,1,82,82,2);
		Box(Ink,X,Y,5,56,56,6);
		Box(Metal,X,Y,9,48,48,2);
		Box(Porcelain,X,Y,17,44,44,14);
		Box(Lamp,X,Y,34,21,21,20);
	}

	void Hallway(const FRoom& A,const FRoom& B)
	{
		const FVector Axis=(B.Center()-A.Center()).GetSafeNormal();
		Frame(A.Center()+Axis*A.Half,Axis.Rotation().Yaw);
		const double L=Pitch-A.Half-B.Half;
		Box(Paving,L/2,0,-50,L,840,100);
		Box(Onyx,L/2,0,490,L,840,100);
		const int32 Bays=FMath::Max(3,FMath::RoundToInt(L/410.));
		const double Span=L/Bays;
		const bool bGold=B.Hall==EHall::Gate;
		const bool bGallery=B.Hall==EHall::Garden || B.Hall==EHall::Abbey;
		// A single broad pool at the midpoint, with a darker bay at each mouth.
		Box(Lamp,L/2,0,435,Span*.84,bGallery ? 390 : 196,8);
		for (int32 J=1; J<Bays; ++J)
		{
			const double X=J*Span;
			Box(Porcelain,X,0,417,38,602,44);
			Box(Metal,X,0,393,8,578,4);
			for (int32 S : {-1,1})
			{
				Box(Stone,X,S*305,220,36,30,440);
				Box(Porcelain,X,S*284,219,22,12,388);
				if (J==1 || J==Bays-1)
				{
					Box(bGold ? Metal : Ice,X,S*276,215,10,5,378);
					Footlight(X,S*235);
				}
			}
		}
		for (int32 S : {-1,1})
		{
			Box(Slab,L/2,370*S,220,L,100,440);
			Box(Ink,L/2,316*S,112,L,9,224);
			Box(Metal,L/2,312*S,227,L,10,6);
			Box(bGold ? Metal : Ice,L/2,309*S,18,L,6,4);
			Box(Porcelain,L/2,180*S,.55,L,9,1.1);
			Box(Metal,L/2,169*S,.55,L,2,1.1);
			Box(Ink,L/2,241*S,415,L,60,48);
			Box(Lamp,L/2,215*S,388,L-110,6,6);
		}
		Light({L/2,0,343},bGold ? Warm : Cool,bGallery ? 3.2f : 2.4f,L*.59f);
	}

	// The fine cuts occupy only one side of each pier. Mirror the massing
	// as a pair and vary the cut pattern without consuming any layout RNG.
	void Relief(double X,double Y,int32 Side,double H,FRandomStream& Cuts)
	{
		const double Drop=H*Cuts.FRandRange(.43f,.80f);
		Box(Porcelain,X-34,Y+Side*99,H-Drop/2,68,80,Drop);
		Box(Ink,X-40,Y+Side*144,H-Drop*.47,31,10,Drop*.94);
		Box(Metal,X-68,Y+Side*82,H-Drop+12,6,42,8);
		for (int32 K=0;K<4;++K)
		{
			const double Length=Drop*Cuts.FRandRange(.16f,.74f);
			const double Base=H-Drop+Cuts.RandRange(24,136);
			const double Face=X-73-K*3;
			const double V=Y+Side*(72+K*16);
			Box(Porcelain,Face,V,Base+Length/2,12+K*6,13,Length);
			if (K%2==0)
			{
				Box(Ink,Face-7-K*3,V,Base+Length*.37,3,3,Length*.72);
				Box(Metal,Face-9-K*3,V,Base+10,3,7,14);
			}
		}
	}

	void Envelope(const FRoom& R)
	{
		const double A=R.Half,H=R.Height;
		Frame(R.Center());
		Box(Onyx,0,0,H+60,2*A+240,2*A+240,120);
		for (int32 D=0;D<4;++D)
		{
			Frame(R.Center(),D*90);
			FRandomStream Cuts(R.DetailSeed ^ (0x3151A+D*7919));
			if (!R.Open(D)) Box(Slab,A+60,0,H/2,120,2*A+120,H);
			else
			{
				Box(Slab,A+60,0,(H+DoorHeight)/2,120,DoorHalf*2,H-DoorHeight);
				for (int32 S : {-1,1})
				{
					Box(Slab,A+60,S*(A+60+DoorHalf)/2,H/2,120,A+60-DoorHalf,H);
					Box(Onyx,A-58,S*393,270,116,146,540);
					Box(Ice,A-118,S*330,220,6,9,440);
					Box(Metal,A-119,S*349,236,7,4,472);
					Box(Porcelain,A-127,S*437,259,24,41,518);
					Box(Ink,A-122,S*394,80,14,36,160);
					for (int32 J=0;J<3;++J)
						Box(Metal,A-132,S*394,170+J*10,7,28,4);
				}
				Box(Onyx,A-58,0,490,116,640,100);
				Box(Ice,A-118,0,444,6,669,8);
				Box(Metal,A-119,0,474,7,702,4);
				Box(Porcelain,A-135,0,527,54,932,24);
				Box(Metal,A-80,0,.6,145,630,1.2);
				Box(Ink,A-81,0,1.55,105,614,.7);
			}
			// A continuous shadow line, coffered ceiling and fine transverse joints.
			Box(Ink,A-22,0,H-160,48,2*A,320);
			Box(Lamp,A-53,0,H-306,16,A*.76,9);
			for (int32 S : {-1,1})
			{
				Box(Ink,A-10,S*(A+520)/2,52,22,A-520,104);
				for (int32 J=0;J<3;++J)
				{
					const double Y=S*(A-225-J*(A-1140)/3);
					Box(Stone,A-69,Y,H/2,138,116,H);
					Box(Ink,A-140,Y,H*.53,8,22,H*.88);
					if (J==1 && H>2000) Relief(A-138,Y,S,H-320,Cuts);
				}
			}
		}
	}

	// A rail is measured between two deck points. Each sweep has its own
	// origin so the grip and both brass cords meet the same vertical posts.
	TSet<FIntVector> EndPosts;

	void Balustrade(FVector A,FVector B,bool bDeck=false)
	{
		const FVector Delta=B-A;
		const double Length=Delta.Size();
		const FQuat Slope=Delta.Rotation().Quaternion();
		auto Sweep=[&](EFinish Id,double Z)
		{
			Parts[Id].Emplace(Basis*Slope,World(A+FVector(0,0,Z)),FVector(Length*.01,1,1));
		};
		Sweep(Grip,102);
		Sweep(Wire,75);
		Sweep(Wire,33);
		Sweep(Shoe,bDeck ? -12 : 0);
		const int32 Bays=FMath::Max(1,FMath::RoundToInt(Delta.Size2D()/164.));
		for (int32 J=0;J<=Bays;++J)
		{
			const FVector Joint=A+Delta*(double(J)/Bays);
			// A flight and the adjoining bridge share one turned post.
			bool bShared=false;
			if (J==0 || J==Bays)
			{
				const FVector P=World(Joint);
				EndPosts.Add(FIntVector(FMath::RoundToInt(P.X),FMath::RoundToInt(P.Y),FMath::RoundToInt(P.Z)),&bShared);
			}
			if (!bShared) Part(Spindle,Joint,{1,1,1});
			if (J==Bays || Length<90) continue;
			for (int32 K : {1,2})
			{
				const FVector Stile=Joint+Delta*(K/(3.*Bays));
				Parts[Wire].Emplace(Basis*FRotator(90,0,0).Quaternion(),World(Stile),FVector(.97,1,1));
			}
		}
		if (!bDeck)
			Parts[Guard].Emplace(Basis*Slope,World((A+B)*.5+FVector(0,0,102)),FVector(Length,14,12)*.01);
	}

	// Preserve the original rectangular walk surface below the rounded nosing.
	void StepBlock(FVector Top,double Run,double Width,double Depth,double Yaw,double Rise)
	{
		Part(Collider,Top-FVector(0,0,Depth*.5),{Run,Width,Depth},Yaw);
		Part(TreadCap,Top,{Run/40.,Width/100.,Rise/20.},Yaw);
		if (Depth>Rise)
			Part(Porcelain,Top-FVector(0,0,(Depth+Rise)*.5),{Run,Width,Depth-Rise},Yaw);
	}

	// Stairs measured from the low end. A 20 cm riser, flat landings at both ends.
	void Flight(FVector Start,int32 Direction,int32 Steps,double Tread,double Width)
	{
		for (int32 J=0; J<Steps; ++J)
		{
			const double X=Start.X+Direction*(J+.5)*Tread;
			const double Rise=(J+1)*20.;
			StepBlock({X,Start.Y,Start.Z+Rise},Tread,Width,Rise,Direction>0 ? 0 : 180,20);
		}
		if (Start.Z<0) return; // The lower stairs share their crosscut with the crypt ribs.
		for (int32 S : {-1,1})
		{
			const FVector Foot=Start+FVector(0,S*(Width/2-7),0);
			const FVector Run(Direction*Steps*Tread,0,Steps*20.);
			Balustrade(Foot,Foot+Run);
			// Two fine chased lines follow the slope on the exposed cheek.
			for (double Drop : {42.,54.})
			{
				const double Fraction=Drop/Run.Z;
				const FVector Inset=Foot+Run*Fraction+FVector(0,S*7.,-Drop);
				Parts[Wire].Emplace(Basis*Run.Rotation().Quaternion(),World(Inset),
					FVector(Run.Size()*(1-Fraction)*.01,.82,.82));
			}
		}
	}

	void PerlinFloor(const FRoom& R,const FInterior& Interior,const FRoomAssembly& Assembly,bool bDark,bool bHasSunkenPit)
	{
		FRandomStream TerrainRng(R.DetailSeed ^ 0x5F1004);
		const double A=R.Half;
		const int32 Cells=FMath::Clamp(FMath::RoundToInt((2.0*A)/340.0),16,24);
		const double Step=(2.0*A)/Cells;
		const EFinish Finish=bDark ? Paving : Slab;

		// Watertight subfloor below maximum depression so no seam can ever expose the void.
		const double CollarOuter=1300.0+Step*1.25;
		if (!bHasSunkenPit)
		{
			Box(Finish,0,0,-210,2*A,2*A,120);
		}
		else
		{
			const double CollarW=CollarOuter-1300.0;
			const double CollarMid=(CollarOuter+1300.0)*0.5;
			for (int32 S : {-1,1})
			{
				Box(Slab,S*CollarMid,0,-300,CollarW,2.0*CollarOuter,600);
				Box(Slab,0,S*CollarMid,-300,2600,CollarW,600);
				Box(Slab,S*(A+1300.)*.5,0,-210,A-1300.,2*A,120);
				Box(Slab,0,S*(A+1300.)*.5,-210,2600,A-1300.,120);
			}
		}

		// Per-room randomized relief severity: calm swells, rolling steps, or dramatic topography.
		const float Severity=TerrainRng.FRand();
		double Amp=40.0, Wavelength=1800.0, Oct2Weight=0.2;
		if (R.Hall==EHall::Arrival)
		{
			Amp=TerrainRng.FRandRange(20.f,48.f);
			Wavelength=TerrainRng.FRandRange(1650.f,2350.f);
			Oct2Weight=0.2;
		}
		else if (Severity<0.25f)
		{
			Amp=TerrainRng.FRandRange(22.f,44.f);
			Wavelength=TerrainRng.FRandRange(2200.f,2900.f);
			Oct2Weight=0.15;
		}
		else if (Severity<0.70f)
		{
			Amp=TerrainRng.FRandRange(50.f,88.f);
			Wavelength=TerrainRng.FRandRange(1500.f,2150.f);
			Oct2Weight=0.28;
		}
		else
		{
			Amp=TerrainRng.FRandRange(94.f,145.f);
			Wavelength=TerrainRng.FRandRange(1150.f,1650.f);
			Oct2Weight=0.38;
		}

		const double OffX=TerrainRng.FRandRange(-500.f,500.f);
		const double OffY=TerrainRng.FRandRange(-500.f,500.f);
		const double Theta=TerrainRng.FRandRange(0.f,float(2.0*PI));
		const double CosT=FMath::Cos(Theta), SinT=FMath::Sin(Theta);
		const double Bias=TerrainRng.FRandRange(-0.15f,0.25f)*Amp;

		const FTowerGallery Gallery=R.Hall==EHall::Towers ? PlanTowerGallery(R) : FTowerGallery{};
		const FVector TowerFoot=R.Hall==EHall::Towers
			? FRotator(0,Gallery.Yaw,0).RotateVector(FVector(2610.0,385.0*Gallery.Hand,0.0))
			: FVector::ZeroVector;
		const FVector Chapel=SideChapel(R,Assembly.Side);

		auto Smooth=[](double E0,double E1,double V) -> double
		{
			return FMath::SmoothStep(E0,E1,V);
		};
		auto Rot2D=[](double X,double Y,int32 QuarterTurns,double& OX,double& OY)
		{
			switch ((QuarterTurns%4+4)%4)
			{
			case 0: OX=X; OY=Y; break;
			case 1: OX=Y; OY=-X; break;
			case 2: OX=-X; OY=-Y; break;
			default: OX=-Y; OY=X; break;
			}
		};

		auto CalcMask=[&](double X,double Y) -> double
		{
			double M=1.0;
			M*=Smooth(0.0,420.0,A-580.0-FMath::Max(FMath::Abs(X),FMath::Abs(Y)));
			for (int32 D=0;D<4;++D)
			{
				if (!R.Open(D)) continue;
				const int32 LD=(D-R.FocalWall()+4)%4;
				const FVector2D DoorPos(LD==0 ? A : LD==2 ? -A : 0.0,LD==1 ? A : LD==3 ? -A : 0.0);
				M*=Smooth(580.0,1180.0,FVector2D::Distance(FVector2D(X,Y),DoorPos));
			}
			M*=Smooth(540.0,960.0,FVector2D::Distance(FVector2D(X,Y),FVector2D(Chapel.X,Chapel.Y)));
			M*=Smooth(260.0,560.0,FVector2D::Distance(FVector2D(X,Y),FVector2D(0.0,-850.0)));

			if (R.Hall==EHall::Arrival)
			{
				M*=Smooth(540.0,880.0,FMath::Abs(Y));
				M*=Smooth(450.0,850.0,FVector2D::Distance(FVector2D(X,Y),FVector2D(-1800.0,0.0)));
			}
			else if (bHasSunkenPit)
			{
				M*=Smooth(CollarOuter+40.0,CollarOuter+520.0,FMath::Max(FMath::Abs(X),FMath::Abs(Y)));
				if (R.Hall==EHall::Hollow)
				{
					double UX,UY;
					Rot2D(X,Y,Interior.UpperAxis,UX,UY);
					auto MaskBridge=[&](int32 Lane)
					{
						if (FMath::Abs(UX)>1150.0 && FMath::Abs(UX)<2750.0)
							M*=Smooth(380.0,720.0,FMath::Abs(UY-Lane*650.0));
					};
					MaskBridge(Interior.UpperLane);
					if (Interior.bTwinBridges) MaskBridge(-Interior.UpperLane);
				}
			}
			else if (R.Hall==EHall::Towers)
			{
				M*=Smooth(960.0,1380.0,FMath::Sqrt(X*X+Y*Y));
				if (Gallery.HasStair())
					M*=Smooth(520.0,960.0,FVector2D::Distance(FVector2D(X,Y),FVector2D(TowerFoot.X,TowerFoot.Y)));
			}
			else if (R.Hall==EHall::Abbey)
			{
				double GX,GY;
				Rot2D(X,Y,Interior.GallerySide,GX,GY);
				M*=Smooth(500.0,860.0,FVector2D::Distance(FVector2D(GX,GY),FVector2D(170.0,0.0)));
				M*=Smooth(0.0,420.0,1580.0-GX);
				if (GX>-780.0)
					M*=Smooth(0.0,360.0,1080.0-FMath::Abs(GY));
			}
			else if (R.Hall==EHall::Garden)
			{
				M*=Smooth(500.0,860.0,FMath::Sqrt(X*X+Y*Y));
				if (FMath::Abs(X)<1920.0)
					M*=Smooth(420.0,740.0,FMath::Abs(FMath::Abs(Y)-1050.0));
				M*=Smooth(0.0,420.0,1520.0-Y*Assembly.Side);
			}
			else if (R.Hall==EHall::Archive)
			{
				double TX,TY;
				Rot2D(X,Y,Assembly.Turn,TX,TY);
				M*=Smooth(0.0,380.0,1080.0-FMath::Abs(TY));
				M*=Smooth(860.0,1220.0,FMath::Sqrt(X*X+Y*Y));
			}
			else if (R.Hall==EHall::Theatre)
			{
				double TX,TY;
				Rot2D(X,Y,Assembly.Turn,TX,TY);
				M*=Smooth(0.0,340.0,820.0-FMath::Abs(TY));
				M*=Smooth(0.0,420.0,1700.0-FMath::Abs(TX));
				M*=Smooth(860.0,1220.0,FMath::Sqrt(X*X+Y*Y));
			}
			else if (R.Hall==EHall::Gate)
			{
				M*=Smooth(0.0,420.0,X-(-A+700.0));
				M*=Smooth(0.0,420.0,(A-1280.0)-X);
				M*=Smooth(860.0,1220.0,FVector2D::Distance(FVector2D(X,Y),FVector2D(-380.0,0.0)));
			}
			return M;
		};

		TArray<double> HGrid;
		TArray<bool> Pinned;
		HGrid.Init(0.0,Cells*Cells);
		Pinned.Init(false,Cells*Cells);

		for (int32 Iy=0;Iy<Cells;++Iy)
		{
			for (int32 Ix=0;Ix<Cells;++Ix)
			{
				const int32 Idx=Iy*Cells+Ix;
				const double Cx=-A+(Ix+0.5)*Step;
				const double Cy=-A+(Iy+0.5)*Step;
				if (bHasSunkenPit && FMath::Abs(Cx)<1300.0+Step*0.5 && FMath::Abs(Cy)<1300.0+Step*0.5)
				{
					Pinned[Idx]=true;
					continue;
				}
				const double M=CalcMask(Cx,Cy);
				if (M<=0.001)
				{
					Pinned[Idx]=true;
					continue;
				}
				const double RX=Cx*CosT-Cy*SinT;
				const double RY=Cx*SinT+Cy*CosT;
				const double N1=FMath::PerlinNoise2D(FVector2D(RX/Wavelength+OffX,RY/Wavelength+OffY));
				const double N2=Oct2Weight>0.0
					? FMath::PerlinNoise2D(FVector2D((RX*2.13)/Wavelength+OffX+37.1,(RY*2.13)/Wavelength+OffY-19.7))
					: 0.0;
				const double Raw=((N1+Oct2Weight*N2)/(1.0+Oct2Weight))*Amp+Bias;
				HGrid[Idx]=FMath::Clamp(Raw*M,-105.0,115.0);
			}
		}

		// Clamp step delta <= 22 cm across adjacent tiles so Recast NavMesh & player movement stay seamless.
		constexpr double MaxStepDelta=22.0;
		for (int32 Pass=0;Pass<8;++Pass)
		{
			for (int32 Iy=0;Iy<Cells;++Iy)
			{
				for (int32 Ix=0;Ix<Cells;++Ix)
				{
					const int32 Idx=Iy*Cells+Ix;
					if (Pinned[Idx]) continue;
					double HVal=HGrid[Idx];
					const int32 DX[4]={1,-1,0,0}, DY[4]={0,0,1,-1};
					for (int32 K=0;K<4;++K)
					{
						const int32 Nx=Ix+DX[K], Ny=Iy+DY[K];
						if (Nx<0 || Nx>=Cells || Ny<0 || Ny>=Cells) continue;
						const double NVal=HGrid[Ny*Cells+Nx];
						HVal=FMath::Clamp(HVal,NVal-MaxStepDelta,NVal+MaxStepDelta);
					}
					HGrid[Idx]=HVal;
				}
			}
		}

		for (int32 Iy=0;Iy<Cells;++Iy)
		{
			for (int32 Ix=0;Ix<Cells;++Ix)
			{
				const int32 Idx=Iy*Cells+Ix;
				const double Cx=-A+(Ix+0.5)*Step;
				const double Cy=-A+(Iy+0.5)*Step;
				if (bHasSunkenPit && FMath::Abs(Cx)<1300.0+Step*0.5 && FMath::Abs(Cy)<1300.0+Step*0.5)
					continue;
				const double Top=HGrid[Idx];
				const double Base=-160.0;
				const double Thick=FMath::Max(40.0,Top-Base);
				Box(Finish,Cx,Cy,Base+Thick*0.5,Step+1.0,Step+1.0,Thick);
				if (!Pinned[Idx] && Top>36.0 && ((Ix+Iy)%3==0))
				{
					Box(bDark ? Metal : Ink,Cx,Cy,Top+0.8,Step*0.72,8.0,1.6);
				}
			}
		}
	}

	void Sunken(const FRoom& R,const FInterior& Plan,const FRoomAssembly& Assembly,bool bBridge)
	{
		const FQuat RoomBasis=Basis;
		PerlinFloor(R,Plan,Assembly,false,true);
		for (int32 S : {-1,1})
		{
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
					Box(Collider,0,Y+S*293,643,2600,20,86);
					Balustrade({-1300,Y+S*293,600},{1300,Y+S*293,600},true);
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
			Part(Collider,P-FVector(0,0,42),{304,94,84},Yaw);
			Part(Guard,P+Radial*148+FVector(0,0,102),{27,94,26},Yaw);
			Part(Plan.StairHand>0 ? Sector : SectorL,{0,0,P.Z},{1,1,1},Yaw);
			// The mesh sweeps from half a tread before the first centre to
			// half a tread after the twelfth. Its pitch is 216 cm per 72°.
			if (J%12==0)
				Part(Plan.StairHand>0 ? HelixR : HelixL,{0,0,J*18.},{1,1,1},Yaw);
			const FVector Seat=P+Radial*148;
			if (J%3==0 || J==Plan.StairSteps-1) Part(Spindle,Seat,{1,1,1},Yaw);
			else Parts[Wire].Emplace(Basis*FRotator(90,Yaw,0).Quaternion(),World(Seat),FVector(.97,1,1));
			if (J%6==0) Part(Ice,P+Radial*160-FVector(0,0,41),{4,16,5},Yaw);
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
		const FVector Landing(0,0,Top);
		const double HalfPitch=UE_DOUBLE_PI/60;
		const FVector LastGrip=(Axis*FMath::Cos(HalfPitch)+Forward*FMath::Sin(HalfPitch))*708;
		Balustrade(Landing+LastGrip+FVector(0,0,9),Landing+Axis*926-Forward*16,true);
		Balustrade(Landing+Axis*728+Forward*304,Landing+Axis*926+Forward*304,true);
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
			Block(Collider,(X0+X1)/2,Y,Z+50,X1-X0,25,100);
			Balustrade({X0,Gallery.Hand*Y,Z},{X1,Gallery.Hand*Y,Z},true);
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
			Block(Collider,1790,-47,Z+50,25,708,100);
			Balustrade({1790,-401*Gallery.Hand,Z},{1790,307*Gallery.Hand,Z},true);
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
		Block(Collider,2785,(TerraceEdge+385)/2,Z+53,24,385-TerraceEdge,106);
		Balustrade({2785,TerraceEdge*Gallery.Hand,Z},{2785,385*Gallery.Hand,Z},true);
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
				StepBlock({FirstX,Y*Gallery.Hand,Z-Down},Tread,Width,112,-90*Gallery.Hand,18);
				StepBlock({SecondX,(770+Run-Y)*Gallery.Hand,Z*.5-Down},Tread,Width,112,90*Gallery.Hand,18);
				if (Step%6==0)
				{
					Block(Ice,FirstX-169,Y,Z-Down+9,6,26,15);
					Block(Lamp,SecondX+169,770+Run-Y,Z*.5-Down+9,6,26,15);
				}
			}
			for (int32 S : {-1,1})
			{
				const double Left=FirstX+S*171, Right=SecondX+S*171;
				Balustrade({Left,385*Gallery.Hand,Z},{Left,(385+Run)*Gallery.Hand,Z*.5});
				Balustrade({Right,385*Gallery.Hand,0},{Right,(385+Run)*Gallery.Hand,Z*.5});
			}
			Deck(2030,2790,385+Run,385+Run+TurnDepth,Z*.5);
			const double EndY=385+Run+TurnDepth-12;
			Block(Collider,2410,EndY,Z*.5+52,760,22,104);
			Balustrade({2030,EndY*Gallery.Hand,Z*.5},{2790,EndY*Gallery.Hand,Z*.5},true);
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

	void Grove(double X,double Y,double Scale,FRandomStream& Rng,int32 TreeSeed)
	{
		Box(Onyx,X,Y,39,640,640,78);
		Box(Metal,X,Y,80,610,610,4);
		Box(Ink,X,Y,83,580,580,5);
		const double Yaw=Rng.FRandRange(0,360);
		TArray<int32,TInlineAllocator<FirTreeCount>> Valid;
		for (int32 I=0; I<FirTreeCount; ++I)
			if (FirMeshes[I]) Valid.Add(I);
		if (!Valid.IsEmpty())
		{
			FRandomStream TreeRng(TreeSeed ^ 0x4F127E);
			const int32 Pick=Valid[TreeRng.RandRange(0,Valid.Num()-1)];
			const FBox Bounds=FirMeshes[Pick]->GetBoundingBox();
			const double AboveGroundH=FMath::Max(Bounds.Max.Z,100.0);
			const double S=(Scale*960.0)/AboveGroundH;
			const FQuat Q(FVector::UpVector,FMath::DegreesToRadians(Yaw));
			// SM_Fir_Tree_01..08 have their ground-line pivot at Z=0 with roots extending below Z=0.
			// Sink the pivot 25 cm below the planter top (Z=83) so all roots stay hidden inside/below the planter.
			FirParts[Pick].Emplace(Basis*Q,World(FVector(X,Y,58.0)),FVector(S));
		}
		else
		{
			Part(Tree,{X,Y,83},FVector(Scale),Yaw);
		}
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
					StepBlock({S*1050.,Bank*(1000+(J+.5)*40),-480+Rise},40,842,Rise,Bank*90,20);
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
		// A bright pendulum on the clock axis reflected in the two channels.
		Box(Metal,0,-Tunnel,1704,7,7,530);
		Part(Ice,{0,-Tunnel,2158},{71,71,106},45);
		for (int32 S : {-1,1})
		{
			Box(Ink,S*417,-Tunnel,1976,55,118,1156);
			Box(Metal,S*417,-Tunnel,2556,63,127,16);
			for (int32 J=0;J<9;++J)
				Box(J%4==0 ? Ice : Metal,S*417,-Tunnel,1620+J*90,63,126,J%4==0 ? 10 : 4);
		}
		Light({0,Tunnel,-302},Warm,2.7f,645);
	}

	void DeckOverChannel(int32 Side,double Y)
	{
		Box(Slab,Side*1050,Y,-53,960,434,106);
		for (int32 Edge : {-1,1})
		{
			Box(Collider,Side*1050,Y+Edge*205,47,960,23,94);
			Balustrade({Side*570.,Y+Edge*205,0},{Side*1530.,Y+Edge*205,0},true);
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
			Box(Collider,0,Side*1783,Z+52,2638,23,104);
			Balustrade({-1319,Side*1783.,Z},{1319,Side*1783.,Z},true);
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
					// Suspended tablets above the low cabinets, lit along one edge.
					for (int32 J=-1;J<=1;++J)
					{
						const double V=X+345+J*148;
						const double Drop=654+((Bay+2+J*J+Assembly.Turn)%4)*102;
						Box(Ink,V,Side*2280,1860-Drop/2,134,82,Drop);
						Box(Metal,V,Side*2236,1880-Drop,118,7,7);
						Box(J==0 ? Lamp : Porcelain,V+44,Side*2237,1840-Drop/2,7,8,Drop-116);
					}
					Box(Porcelain,X+345,Side*2280,1885,574,126,52);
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
			{
				Box(Collider,X+Side*277,0,Z+52,22,2410,104);
				Balustrade({X+Side*277,-1205,Z},{X+Side*277,1205,Z},true);
			}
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
			{
				Box(Stone,End*1942,J*338,1240,21,88,2480);
				const double Drop=735+FMath::Abs(J)*321;
				Box(Porcelain,End*1886,J*338,2600-Drop/2,102,136,Drop);
				Box(Metal,End*1886,J*338,2590-Drop,114,148,18);
				Box(Lamp,End*1831,J*338,2600-Drop*.5,10,8,Drop-62);
			}
			Box(Metal,End*1924,0,2604,64,2190,19);
			Light({End*2280.,0,875},Warm,4.1f,1390);
		};
		Backstage(Assembly.Side);
		if (Assembly.bSecondCrossing) Backstage(-Assembly.Side);
		Light({0,0,1240},Cool,4.2f,2690);
	}

	// A single seed, a winding calyx and a trail of small faceted grains.
	// The sculpture sits on its own turned socket, outside the stair axes.
	void SeedVessel(FVector P,double Scale,double Yaw)
	{
		Part(Spindle,P,{Scale*7,Scale*7,Scale*.47});
		const FVector Root=P+FVector(0,0,Scale*47);
		Part(Calyx,Root,FVector(Scale),Yaw);
		Part(Tetra,Root+FVector(18,0,243)*Scale,FVector(Scale*1.07),Yaw+30);
		for (int32 J=0;J<13;++J)
		{
			const double T=J/12.;
			const double Angle=FMath::DegreesToRadians(Yaw)+T*4.8;
			const double R=146-67*T;
			const FVector Grain(R*FMath::Cos(Angle),R*FMath::Sin(Angle),221+T*291);
			Part(Tetra,Root+Grain*Scale,FVector(Scale*(.24-.16*T)),Yaw+J*27.);
		}
	}

	void Eclipse(const FRoom& R,bool bHollow)
	{
		const double Scale=bHollow ? 1.23 : 1.;
		const double A=R.Half,Z=1800*Scale;
		// These surfaces all sit in front of the sealed focal wall. The
		// luminous disc lies behind the stone reveal and the brass dial.
		for (int32 S : {-1,1}) Box(Stone,A-230,S*680,1950,130,1280,3580);
		Box(Ink,A-314,0,Z,28,3640*Scale,2*Z);
		Part(Oculus,{A-780,0,0},{Scale,1,Scale},90);
		Box(Onyx,A-570,0,110,1120,3660*Scale,220);
		Box(Metal,A-1135,0,184,10,1600,6);
		const EFinish Disc=bHollow ? Halo : Sun;
		Parts[Disc].Emplace(Basis*FRotator(90,0,0).Quaternion(),World({A-360,0,Z}),
			FVector(22.6*Scale,22.6*Scale,1));

		FRandomStream Orbit(R.DetailSeed ^ 0x6DA871);
		const double Phase=Orbit.FRandRange(0,2*PI);
		if (!bHollow && Mesh[Nucleus])
		{
			const FBox Bounds=Mesh[Nucleus]->GetBoundingBox();
			const double Magnification=990./Bounds.GetSize().GetMax();
			const FQuat Turn(FVector::UpVector,Phase);
			const FVector Pivot=FVector(A-1060,0,Z)-Turn.RotateVector(Bounds.GetCenter()*Magnification);
			Part(Nucleus,Pivot,FVector(Magnification),FMath::RadiansToDegrees(Phase));
		}
		// At the fork the centre stays empty. The sparse hanging index
		// marks become a denser, broken astrolabe at the final threshold.
		const int32 Marks=bHollow ? 12 : 48;
		for (int32 J=0;J<Marks;++J)
		{
			const FQuat Q(FVector::ForwardVector,J*2.*PI/Marks);
			const double Length=J%3==0 ? 218. : 79.;
			const FVector Index=FVector(A-830,0,Z)+Q.RotateVector({0,0,(1112.-Length*.5)*Scale});
			Parts[Metal].Emplace(Basis*Q,World(Index),FVector(.42,.18,Length*.01)*Scale);
		}
		if (bHollow)
		{
			for (int32 S : {-1,1})
			{
				const FVector Foot(A-1470,S*1660.,0);
				SeedVessel(Foot,2.24,S*38+FMath::RadiansToDegrees(Phase));
				Box(Collider,Foot.X,Foot.Y,412,198,198,824);
			}
		}
		else
		{
			for (int32 J=0;J<72;++J)
			{
				const double Angle=Phase+J*2.399963;
				const double Radius=Orbit.FRandRange(580,865);
				const double W=Orbit.FRandRange(12,48);
				const FVector P(A-Orbit.FRandRange(655,1180),FMath::Cos(Angle)*Radius,FMath::Sin(Angle)*Radius);
				const FQuat Tilt=FQuat(FVector::ForwardVector,Angle+.34)*FQuat(FVector::UpVector,Angle);
				Parts[Tetra].Emplace(Basis*Tilt,World(P),FVector(.014*W));
			}
		}
		Light({A-1670,420,Z+275},bHollow ? Cool : Warm,bHollow ? 5.f : 8.f,2880);
	}

	void Procession()
	{
		// Keep the original blocking bases. White arches alternate with a
		// thinner rectangular reveal that traces the shape of the exit.
		for (int32 S : {-1,1})
		{
			Box(Porcelain,0,S*319,.5,5690,62,1);
			Box(Metal,0,S*273,.6,5690,4,1.2);
			Box(Metal,0,S*256,.6,5690,2,1.2);
		}
		for (int32 J=-3;J<=4;++J)
		{
			const double X=J*580.;
			const bool bArch=J%2!=0;
			if (bArch) Part(Rib,{X,0,0},{1.36,1,1.4},90);
			else
			{
				Box(Porcelain,X,0,647,54,900,78);
				Box(Ice,X,0,603,12,774,9);
			}
			for (int32 S : {-1,1})
			{
				Box(Onyx,X,423*S,163,90,76,326);
				Box(Metal,X,423*S,329,94,80,6);
				if (bArch) Footlight(X,319*S);
				else
				{
					Box(Porcelain,X,S*423,470,54,76,276);
					Box(Ice,X,S*383,306,12,8,603);
					Box(Ink,X,S*512,537,95,62,733);
					Box(Metal,X,S*479,453,12,5,554);
				}
			}
		}
		Light({2280,0,350},Warm,3.7f,1620);
		Light({-1420,0,376},Cool,2.1f,1250);
	}

	void LightWell(const FRoom& R)
	{
		const double A=R.Half,H=R.Height;
		const bool bLow=R.Hall==EHall::Arrival;
		const bool bNight=R.Hall==EHall::Crypt || R.Hall==EHall::Towers || R.Hall==EHall::Theatre;
		const bool bWater=R.Hall==EHall::Reservoir;
		const bool bSunlit=R.Hall==EHall::Garden || R.Hall==EHall::Abbey;
		FRandomStream Sky(R.DetailSeed ^ 0x1F40D);
		const double Hand=Sky.RandRange(0,1) ? 1. : -1.;
		const double X=bLow ? -260. : A*Sky.FRandRange(.19f,.34f);
		const double Y=bLow ? 0 : Hand*A*.28;
		const double Z=bLow ? 565. : FMath::Min(3650.,H*.79);
		const FLinearColor Key=bNight ? Cool : bWater ? FLinearColor(.58f,.92f,.96f) :
			bSunlit ? FLinearColor(1,.88f,.69f) : FLinearColor(.93f,.97f,1.f);
		if (!bLow)
		{
			const double Span=bSunlit ? 1680. : bNight ? 710. : 1230.;
			Box(Ink,X,Y,H-308,Span+220,520,100);
			Box(bNight || bWater ? Ice : Lamp,X,Y,H-363,Span,318,12);
			for (int32 S : {-1,1})
			{
				Box(Porcelain,X,Y+S*203,H-373,Span+180,80,162);
				Box(Metal,X,Y+S*158,H-402,Span,12,12);
			}
			for (int32 J=-2;J<=2;++J)
				Box(Ink,X+J*Span*.19,Y,H-392,20,328,44);
		}
		Light({X,Y,Z},Key,bLow ? 5.f : bNight ? 8.5f : 12.f,bLow ? 2380.f : 6500.f,true);
		Light({-A*.37,-Hand*A*.23,FMath::Min(1460.,H*.57)},Cool,bNight ? 1.65f : 2.6f,A*1.16);
		Light({A*.55,0,FMath::Min(1340.,H*.62)},bWater ? Cool : Warm,bSunlit ? 3.7f : 2.35f,A*.97);
	}

	void ObliqueSpires(const FRoom& R, int32 PosterLocalSide = INDEX_NONE)
	{
		if (R.Height<2200) return;
		FRandomStream SpireRng(R.DetailSeed ^ 0x9B3C17);
		const double A=R.Half, H=R.Height;
		const bool bEclipseWall=(R.Hall==EHall::Hollow || R.Hall==EHall::Gate);
		const double MinTipZ=(R.Hall==EHall::Towers || R.Hall==EHall::Abbey || R.Hall==EHall::Archive || R.Hall==EHall::Hollow)
			? 1420.0 : 1120.0;

		auto PickSafeWallSide=[&](int32 Side) -> int32
		{
			for (int32 Attempt=0; Attempt<4; ++Attempt)
			{
				const int32 Candidate=(Side+Attempt)%4;
				if (bEclipseWall && Candidate==0) continue;
				if (Candidate==PosterLocalSide) continue;
				return Candidate;
			}
			return Side;
		};

		auto PlaceSpire=[&](FVector Anchor,FVector Dir,double Length,double WidthScale,bool bWarmTip,double Spin)
		{
			Dir=Dir.GetSafeNormal();
			const FVector Tip=Anchor+Dir*Length;
			if (Tip.Z<MinTipZ || Tip.Z>H-100.0) return;
			if (bEclipseWall && Tip.X>A-1150.0) return;
			if (R.Hall==EHall::Towers && Tip.Size2D()<920.0) return;
			const FQuat Rot=FRotationMatrix::MakeFromZ(-Dir).ToQuat()*FQuat(FVector::UpVector,Spin);
			Parts[Tower].Emplace(Basis*Rot,World(Anchor),FVector(WidthScale,WidthScale,Length/2100.0));
			Parts[Tetra].Emplace(Basis*Rot,World(Tip+Dir*(58.0*WidthScale)),FVector(WidthScale*1.25));
			OrientedBox(bWarmTip ? Amber : Ice,Tip+Dir*(14.0*WidthScale),FVector(22.0,22.0,34.0)*WidthScale,Rot);
		};

		// Power-law exaggerated contrast ("越大的越少"):
		// 1) Rare Colossal Mega-Spires (2.6x - 4.0x, 0-1 per room)
		const bool bSpawnColossal=(H>=3800) || (H>=2600 && SpireRng.FRand()<0.45f);
		if (bSpawnColossal)
		{
			const int32 Sx=bEclipseWall ? -1 : (SpireRng.RandRange(0,1) ? 1 : -1);
			const int32 Sy=SpireRng.RandRange(0,1) ? 1 : -1;
			const bool bTopEdge=SpireRng.RandRange(0,1)!=0;
			FVector Anchor;
			if (bTopEdge)
			{
				const int32 Side=PickSafeWallSide(bEclipseWall ? SpireRng.RandRange(1,3) : SpireRng.RandRange(0,3));
				const double Yaw=Side*90.0;
				const FVector Inward=FRotator(0,Yaw+180.0,0).Vector();
				const FVector Tangent=FRotator(0,Yaw+90.0,0).Vector();
				Anchor=(-Inward)*(A-20.0)+Tangent*SpireRng.FRandRange(-float(A*0.62),float(A*0.62))+FVector(0,0,H-20.0);
			}
			else
			{
				Anchor=FVector(Sx*(A-20.0),Sy*(A-20.0),SpireRng.FRandRange(float(H*0.58),float(H-140.0)));
			}
			const FVector ToCenter=FVector(-Anchor.X,-Anchor.Y,0.0).GetSafeNormal();
			const FVector SideVec=FVector(-ToCenter.Y,ToCenter.X,0.0);
			const double Pull=SpireRng.FRandRange(1800.f,float(A*0.92));
			FVector Tip=FVector(Anchor.X,Anchor.Y,0.0)+ToCenter*Pull+SideVec*SpireRng.FRandRange(-850.f,850.f);
			Tip.Z=SpireRng.FRandRange(FMath::Max(float(MinTipZ+220.0),float(H*0.42)),float(H*0.68));
			if (bEclipseWall && Tip.X>A-1250.0) Tip.X=A-1350.0;
			if (R.Hall==EHall::Towers && Tip.Size2D()<1050.0) Tip=Tip.GetSafeNormal2D()*1150.0+FVector(0,0,Tip.Z);
			const double MegaW=SpireRng.FRandRange(2.60f,4.00f);
			PlaceSpire(Anchor,Tip-Anchor,(Tip-Anchor).Size(),MegaW,SpireRng.RandRange(0,1)==0,SpireRng.FRandRange(0.f,360.f));
		}

		// 2) Uncommon Major Hero Spires (1.45x - 2.35x, 1-2 per room)
		const int32 MajorCount=SpireRng.RandRange(1,2);
		for (int32 J=0;J<MajorCount;++J)
		{
			int32 Side=PickSafeWallSide(bEclipseWall ? SpireRng.RandRange(1,3) : SpireRng.RandRange(0,3));
			const double Yaw=Side*90.0;
			const FVector Inward=FRotator(0,Yaw+180.0,0).Vector();
			const FVector Tangent=FRotator(0,Yaw+90.0,0).Vector();
			const bool bEdge=(J%2==0);
			const FVector Anchor=bEdge
				? (-Inward)*(A-20.0)+Tangent*SpireRng.FRandRange(-float(A*0.72),float(A*0.72))+FVector(0,0,H-20.0)
				: (-Inward)*(A-25.0)+Tangent*SpireRng.FRandRange(-float(A*0.70),float(A*0.70))+FVector(0,0,SpireRng.FRandRange(float(H*0.44),float(H-320.0)));
			const double Sway=SpireRng.FRandRange(-24.f,24.f);
			const double SpirePitch=bEdge ? -SpireRng.FRandRange(30.f,52.f) : SpireRng.FRandRange(-26.f,8.f);
			const FVector Dir=FRotator(SpirePitch,Yaw+180.0+Sway,0).Vector();
			PlaceSpire(Anchor,Dir,SpireRng.FRandRange(1650.f,3100.f),SpireRng.FRandRange(1.45f,2.35f),
				SpireRng.RandRange(0,2)==0,SpireRng.FRandRange(0.f,360.f));
		}

		// 3) Abundant Minor Accent Spires (0.35x - 0.95x, 4-8 per room)
		const int32 MinorCount=SpireRng.RandRange(4,8);
		for (int32 J=0;J<MinorCount;++J)
		{
			const int32 Mode=J%3;
			if (Mode==0)
			{
				// Wall-mounted cantilevered spires extending sideways.
				int32 Side=PickSafeWallSide(bEclipseWall ? SpireRng.RandRange(1,3) : SpireRng.RandRange(0,3));
				const double Yaw=Side*90.0;
				const FVector Inward=FRotator(0,Yaw+180.0,0).Vector();
				const FVector Tangent=FRotator(0,Yaw+90.0,0).Vector();
				const double Along=SpireRng.FRandRange(-float(A*0.75),float(A*0.75));
				const double AnchorZ=SpireRng.FRandRange(FMath::Max(1250.0f,float(H*0.30)),float(H-420.0));
				const FVector Anchor=(-Inward)*(A-30.0)+Tangent*Along+FVector(0,0,AnchorZ);
				const double Sway=SpireRng.FRandRange(-25.f,25.f);
				const double SpirePitch=SpireRng.FRandRange(-24.f,14.f);
				const FVector Dir=FRotator(SpirePitch,Yaw+180.0+Sway,0).Vector();
				PlaceSpire(Anchor,Dir,SpireRng.FRandRange(750.f,1750.f),SpireRng.FRandRange(0.35f,0.92f),
					SpireRng.RandRange(0,2)==0,SpireRng.FRandRange(0.f,360.f));
			}
			else if (Mode==1)
			{
				// Top horizontal edges piercing diagonally.
				int32 Side=PickSafeWallSide(bEclipseWall ? SpireRng.RandRange(1,3) : SpireRng.RandRange(0,3));
				const double Yaw=Side*90.0;
				const FVector Inward=FRotator(0,Yaw+180.0,0).Vector();
				const FVector Tangent=FRotator(0,Yaw+90.0,0).Vector();
				const double Along=SpireRng.FRandRange(-float(A*0.75),float(A*0.75));
				const FVector Anchor=(-Inward)*(A-20.0)+Tangent*Along+FVector(0,0,H-20.0);
				const double Sway=SpireRng.FRandRange(-22.f,22.f);
				const double SpirePitch=-SpireRng.FRandRange(34.f,58.f);
				const FVector Dir=FRotator(SpirePitch,Yaw+180.0+Sway,0).Vector();
				PlaceSpire(Anchor,Dir,SpireRng.FRandRange(1050.f,1950.f),SpireRng.FRandRange(0.40f,0.95f),
					SpireRng.RandRange(0,2)==0,SpireRng.FRandRange(0.f,360.f));
			}
			else
			{
				// Vertical box corners piercing inward.
				const int32 Sx=bEclipseWall ? -1 : (SpireRng.RandRange(0,1) ? 1 : -1);
				const int32 Sy=SpireRng.RandRange(0,1) ? 1 : -1;
				const double AnchorZ=SpireRng.FRandRange(float(H*0.42),float(H-220.0));
				const FVector Anchor(Sx*(A-25.0),Sy*(A-25.0),AnchorZ);
				const double DownBias=SpireRng.FRandRange(0.25f,0.85f);
				const FVector Dir=FVector(-Sx*SpireRng.FRandRange(0.75f,1.15f),-Sy*SpireRng.FRandRange(0.75f,1.15f),-DownBias);
				PlaceSpire(Anchor,Dir,SpireRng.FRandRange(1150.f,1950.f),SpireRng.FRandRange(0.42f,0.95f),
					SpireRng.RandRange(0,2)==0,SpireRng.FRandRange(0.f,360.f));
			}
		}
	}

	void RuinedMegastructures(const FRoom& R,const FInterior& Interior,const FRoomAssembly& Assembly)
	{
		if (R.Hall==EHall::Arrival) return;
		FRandomStream RuinRng(R.DetailSeed ^ 0xD47A29);
		const double A=R.Half, H=R.Height;
		const bool bEclipseWall=(R.Hall==EHall::Hollow || R.Hall==EHall::Gate);

		// A) Massive aerial diagonal megastructure girders crossing upper corners in the fog.
		if (H>=2600)
		{
			const int32 GirderCount=RuinRng.RandRange(3,5);
			for (int32 J=0;J<GirderCount;++J)
			{
				const int32 Sx=bEclipseWall ? -1 : (RuinRng.RandRange(0,1) ? 1 : -1);
				const int32 Sy=RuinRng.RandRange(0,1) ? 1 : -1;
				const bool bFlip=RuinRng.RandRange(0,1)!=0;
				const double SpanA=RuinRng.FRandRange(float(A*0.22),float(A*0.85));
				const double SpanB=RuinRng.FRandRange(float(A*0.25),float(A*0.88));
				const FVector P0=bFlip
					? FVector(Sx*(A-40.0),Sy*(A-SpanA),RuinRng.FRandRange(float(H*0.36),float(H*0.64)))
					: FVector(Sx*(A-SpanA),Sy*(A-40.0),RuinRng.FRandRange(float(H*0.36),float(H*0.64)));
				const FVector P1=bFlip
					? FVector(Sx*(A-SpanB),Sy*(A-40.0),RuinRng.FRandRange(float(H-180.0),float(H-60.0)))
					: FVector(Sx*(A-40.0),Sy*(A-SpanB),RuinRng.FRandRange(float(H-180.0),float(H-60.0)));
				if (bEclipseWall && FMath::Max(P0.X,P1.X)>A-1100.0) continue;
				const FVector Mid=(P0+P1)*0.5;
				const FVector Dir=(P1-P0).GetSafeNormal();
				const double Length=(P1-P0).Size();
				const FQuat Rot=Dir.Rotation().Quaternion();
				OrientedBox(Ink,Mid,{Length,290.0,380.0},Rot);
				OrientedBox(Guard,Mid,{Length,290.0,380.0},Rot);
				OrientedBox(Porcelain,Mid+Rot.RotateVector({0,160,0}),{Length*0.94,62.0,260.0},Rot);
				OrientedBox(Metal,Mid+Rot.RotateVector({0,-150,-172}),{Length*0.96,28.0,26.0},Rot);
				if (J%2==1)
				{
					OrientedBox(RuinRng.RandRange(0,1) ? Ice : Lamp,Mid+Rot.RotateVector({0,-152,40}),{Length*0.42,14.0,22.0},Rot);
				}
				else
				{
					// Secondary counter-braced diagonal strut for Blackshard-style jagged frame silhouette.
					const FVector StrutEnd(Mid.X-Sx*620.0,Mid.Y-Sy*620.0,H-50.0);
					const FVector SMid=(Mid+StrutEnd)*0.5;
					const FQuat SRot=(StrutEnd-Mid).Rotation().Quaternion();
					const double SLen=(StrutEnd-Mid).Size();
					OrientedBox(Ink,SMid,{SLen,175.0,230.0},SRot);
					OrientedBox(Metal,SMid+SRot.RotateVector({0,94,0}),{SLen*0.92,24.0,24.0},SRot);
				}
			}
		}

		// B) Enlarged collapsed doorframes, leaning broken arches, and angular basalt rubble in safe corners.
		if (R.Hall==EHall::Theatre || R.Hall==EHall::Reservoir || R.Hall==EHall::Archive) return;

		const FVector Chapel=SideChapel(R,Assembly.Side);
		const FTowerGallery Gallery=R.Hall==EHall::Towers ? PlanTowerGallery(R) : FTowerGallery{};
		const FVector TowerFoot=R.Hall==EHall::Towers
			? FRotator(0,Gallery.Yaw,0).RotateVector(FVector(2610.0,385.0*Gallery.Hand,0.0))
			: FVector::ZeroVector;

		TArray<FIntPoint,TInlineAllocator<4>> Corners;
		for (int32 Sx : {-1,1})
		{
			for (int32 Sy : {-1,1})
			{
				if (bEclipseWall && Sx>0) continue;
				if (R.Hall==EHall::Hollow && Sx<0 && Sy>0) continue;
				if (R.Hall==EHall::Garden && Sy==Assembly.Side) continue;
				const FVector Corner(Sx*(A-860.0),Sy*(A-860.0),0.0);
				if (FVector::Dist2D(Corner,Chapel)<1050.0) continue;
				if (R.Hall==EHall::Towers && Gallery.HasStair() && FVector::Dist2D(Corner,TowerFoot)<1250.0) continue;
				if (R.Hall==EHall::Abbey)
				{
					double GX=Corner.X;
					switch ((Interior.GallerySide%4+4)%4)
					{
					case 0: GX=Corner.X; break;
					case 1: GX=Corner.Y; break;
					case 2: GX=-Corner.X; break;
					default: GX=-Corner.Y; break;
					}
					if (GX>800.0) continue;
				}
				Corners.Add(FIntPoint(Sx,Sy));
			}
		}
		if (Corners.IsEmpty()) return;

		// Shuffle eligible corners deterministically using RuinRng.
		for (int32 I=Corners.Num()-1;I>0;--I)
		{
			const int32 K=RuinRng.RandRange(0,I);
			Corners.Swap(I,K);
		}

		auto ScatterRubble=[&](FVector Base,int32 Count)
		{
			for (int32 K=0;K<Count;++K)
			{
				const double Ang=RuinRng.FRandRange(0.f,float(2.0*PI));
				const double Rad=RuinRng.FRandRange(150.f,760.f);
				const FVector P=Base+FVector(Rad*FMath::Cos(Ang),Rad*FMath::Sin(Ang),RuinRng.FRandRange(-28.f,36.f));
				const FQuat Q=FRotator(RuinRng.FRandRange(-42.f,42.f),RuinRng.FRandRange(0.f,360.f),RuinRng.FRandRange(-42.f,42.f)).Quaternion();
				const EFinish Mat=(K%3==0) ? Porcelain : Ink;
				const double Sx=RuinRng.FRandRange(110.f,380.f);
				const double Sy=RuinRng.FRandRange(80.f,260.f);
				const double Sz=RuinRng.FRandRange(55.f,180.f);
				OrientedBox(Mat,P,{Sx,Sy,Sz},Q);
				if (Sx>=180.0 || Sz>=85.0)
				{
					OrientedBox(Guard,P,{Sx,Sy,Sz},Q);
				}
				if (K%3==1)
				{
					Parts[Tetra].Emplace(Basis*Q,World(P+FVector(0,0,42.0)),FVector(RuinRng.FRandRange(0.65f,1.85f)));
				}
			}
		};

		const int32 PortalCorners=FMath::Min(Corners.Num(),RuinRng.RandRange(1,2));
		for (int32 CIdx=0;CIdx<PortalCorners;++CIdx)
		{
			const int32 Sx=Corners[CIdx].X, Sy=Corners[CIdx].Y;
			const FVector Anchor(Sx*(A-860.0),Sy*(A-860.0),0.0);
			const double CornerYaw=FVector(-Sx,-Sy,0.0).Rotation().Yaw;
			const FQuat TiltRot=FRotator(RuinRng.FRandRange(30.f,60.f),CornerYaw+RuinRng.FRandRange(-28.f,28.f),RuinRng.FRandRange(-22.f,22.f)).Quaternion();

			if (CIdx%2==0)
			{
				// Monumental collapsed doorframe resting diagonally into the corner.
				const double PScale=RuinRng.FRandRange(1.50f,1.85f);
				const FVector Pivot=Anchor+FVector(0,0,75.0);
				for (int32 S : {-1,1})
				{
					const FVector JambCenter=Pivot+TiltRot.RotateVector(FVector(0.0,S*270.0,280.0)*PScale);
					const FVector JambSize=FVector(110.0,125.0,560.0)*PScale;
					OrientedBox(Ink,JambCenter,JambSize,TiltRot);
					OrientedBox(Guard,JambCenter,JambSize,TiltRot);
					OrientedBox(Porcelain,Pivot+TiltRot.RotateVector(FVector(-38.0,S*300.0,270.0)*PScale),FVector(36.0,145.0,540.0)*PScale,TiltRot);
					OrientedBox(Metal,Pivot+TiltRot.RotateVector(FVector(-58.0,S*225.0,260.0)*PScale),FVector(10.0,10.0,490.0)*PScale,TiltRot);
				}
				const FVector LintelCenter=Pivot+TiltRot.RotateVector(FVector(0.0,0.0,550.0)*PScale);
				const FVector LintelSize=FVector(128.0,680.0,115.0)*PScale;
				OrientedBox(Ink,LintelCenter,LintelSize,TiltRot);
				OrientedBox(Guard,LintelCenter,LintelSize,TiltRot);
				OrientedBox(Porcelain,Pivot+TiltRot.RotateVector(FVector(-42.0,0.0,605.0)*PScale),FVector(64.0,740.0,32.0)*PScale,TiltRot);
				OrientedBox(RuinRng.RandRange(0,1) ? Ice : Lamp,Pivot+TiltRot.RotateVector(FVector(-66.0,0.0,495.0)*PScale),FVector(10.0,510.0,12.0)*PScale,TiltRot);
			}
			else
			{
				// Shattered monumental leaning arch rib + displaced keystone block.
				const double ArchScale=RuinRng.FRandRange(1.45f,2.05f);
				Parts[Rib].Emplace(Basis*TiltRot,World(Anchor+FVector(0,0,-70.0)),FVector(ArchScale));
				for (int32 S : {-1,1})
				{
					OrientedBox(Guard,Anchor+TiltRot.RotateVector(FVector(0.0,S*295.0*ArchScale,280.0*ArchScale)),
						FVector(110.0,110.0,560.0)*ArchScale,TiltRot);
				}
				const FQuat CapRot=TiltRot*FRotator(18.f,24.f,-14.f).Quaternion();
				const FVector CapCenter=Anchor+TiltRot.RotateVector({0,0,580.0*ArchScale});
				OrientedBox(Ink,CapCenter,{260.0,460.0,230.0},CapRot);
				OrientedBox(Guard,CapCenter,{260.0,460.0,230.0},CapRot);
				OrientedBox(Porcelain,Anchor+TiltRot.RotateVector({-60.0,0,610.0*ArchScale}),{130.0,510.0,68.0},CapRot);
			}
			ScatterRubble(Anchor,RuinRng.RandRange(8,12));
		}
		if (Corners.Num()>PortalCorners)
		{
			const int32 Sx=Corners[PortalCorners].X, Sy=Corners[PortalCorners].Y;
			ScatterRubble(FVector(Sx*(A-840.0),Sy*(A-840.0),0.0),RuinRng.RandRange(8,11));
		}
	}

	void FloatingTetraMonolith(const FRoom& R)
	{
		FVector Pos=FVector::ZeroVector;
		double Scale=21.0, FloorZ=0.0;
		bool bShrinePad=false, bWarm=false;
		FRandomStream MonoRng(R.DetailSeed ^ 0x7E74A1);

		if (R.Hall==EHall::Theatre)
		{
			Pos=FVector(0,0,1660);
			Scale=MonoRng.FRandRange(20.0f,23.6f);
			bShrinePad=true;
		}
		else if (R.Hall==EHall::Archive)
		{
			Pos=FVector(0,0,2460);
			Scale=MonoRng.FRandRange(18.5f,21.8f);
			bShrinePad=true;
		}
		else if (R.Hall==EHall::Crypt)
		{
			Pos=FVector(0,0,1840);
			Scale=MonoRng.FRandRange(17.5f,20.5f);
			FloorZ=-480.0;
			bShrinePad=true;
		}
		else if (R.Hall==EHall::Hollow)
		{
			Pos=FVector(-320,0,3550);
			Scale=MonoRng.FRandRange(26.0f,30.4f);
		}
		else if (R.Hall==EHall::Gate)
		{
			Pos=FVector(-380,0,2380);
			Scale=MonoRng.FRandRange(19.0f,22.4f);
			bShrinePad=true;
			bWarm=true;
		}
		else return;

		const double LocalYaw=MonoRng.FRandRange(0.f,360.f);
		FMonolithSpawn Spawn;
		Spawn.WorldPos=World(Pos);
		Spawn.WorldYaw=(Basis*FRotator(0,LocalYaw,0).Quaternion()).Rotator().Yaw;
		Spawn.Scale=Scale;
		Spawn.BobAmp=float(Scale)*2.4f;
		Spawn.BobSpeed=MonoRng.FRandRange(0.62f,0.84f);
		Spawn.YawSpeed=(MonoRng.RandRange(0,1) ? 1.f : -1.f)*MonoRng.FRandRange(3.2f,5.2f);
		Spawn.TiltAmp=MonoRng.FRandRange(1.4f,2.2f);
		Spawn.Phase=MonoRng.FRandRange(0.f,float(2.0*PI));

		for (int32 J=0;J<6;++J)
		{
			const double Ang=J*(2.0*PI/6.0)+MonoRng.FRandRange(-0.22f,0.22f);
			const double LocalRad=MonoRng.FRandRange(68.f,92.f);
			const double LocalZ=MonoRng.FRandRange(18.f,36.f);
			const FQuat OrbitTilt=FRotator(MonoRng.FRandRange(-28.f,28.f),MonoRng.FRandRange(0.f,360.f),MonoRng.FRandRange(-28.f,28.f)).Quaternion();
			const double RelScale=MonoRng.FRandRange(0.04f,0.085f);
			Spawn.SatelliteLocalTransforms.Emplace(OrbitTilt,FVector(LocalRad*FMath::Cos(Ang),LocalRad*FMath::Sin(Ang),LocalZ),FVector(RelScale));
		}
		MonolithSpawns.Add(MoveTemp(Spawn));

		if (bShrinePad)
		{
			Box(Lamp,Pos.X,Pos.Y,FloorZ+1.5,540,540,3);
			Box(Ink,Pos.X,Pos.Y,FloorZ+0.8,596,596,1.6);
			for (int32 S : {-1,1})
			{
				Box(Metal,Pos.X,Pos.Y+S*284,FloorZ+1.2,580,8,2.4);
				Box(Metal,Pos.X+S*284,Pos.Y,FloorZ+1.2,8,580,2.4);
			}
			if (R.Hall!=EHall::Crypt)
			{
				for (int32 K=0;K<4;++K)
				{
					const double Deg=45.0+K*90.0;
					const double RadAngle=FMath::DegreesToRadians(Deg);
					const FVector BenchPos(Pos.X+780.0*FMath::Cos(RadAngle),Pos.Y+780.0*FMath::Sin(RadAngle),FloorZ+27.0);
					const FQuat BenchRot=FRotator(0,Deg+90.0,0).Quaternion();
					OrientedBox(Porcelain,BenchPos,{320.0,110.0,54.0},BenchRot);
					OrientedBox(Ink,BenchPos+FVector(0,0,27.8),{296.0,86.0,1.6},BenchRot);
				}
			}
		}

		Light(Pos+FVector(0,0,-Scale*42.0),bWarm ? Warm : FLinearColor(.88f,.95f,1.f),4.4f,2600.f);
	}

	void GiantPoster(const FRoom& R, int32 RoomIndex, int32 WallDir)
	{
		if (!Owner) { return; }

		Frame(R.Center(), WallDir * 90.0);
		const double A = R.Half;

		UTexture2D* PortraitTex = LoadObject<UTexture2D>(
			nullptr, TEXT("/Game/UI/Textures/T_UI_SanctumDispatchPortrait.T_UI_SanctumDispatchPortrait"));
		UMaterialInterface* PosterBaseMat = LoadObject<UMaterialInterface>(
			nullptr, TEXT("/Game/Sanctum/Art/M_SanctumPoster.M_SanctumPoster"));

		double Aspect = 1456.0 / 816.0;
		if (PortraitTex)
		{
			const int32 TexW = PortraitTex->GetSizeX() > 0 ? PortraitTex->GetSizeX() : PortraitTex->GetImportedSize().X;
			const int32 TexH = PortraitTex->GetSizeY() > 0 ? PortraitTex->GetSizeY() : PortraitTex->GetImportedSize().Y;
			if (TexW > 0 && TexH > 0)
			{
				Aspect = double(TexW) / double(TexH);
			}
		}

		const double Width = FMath::Min(2400.0, double(R.Half) * 0.64);
		const double Height = Width / Aspect;
		const double MinCenterZ = 480.0 + Height * 0.5;
		const double MaxCenterZ = FMath::Max(MinCenterZ, double(R.Height) - 480.0 - Height * 0.5);
		const double CenterZ = FMath::Clamp(520.0 + Height * 0.55, MinCenterZ, MaxCenterZ);

		const double HalfW = Width * 0.5;
		const double HalfH = Height * 0.5;

		// Monumental basalt frame & brass trim mounted flush on the concrete wall
		Box(Ink, A - 10.0, 0.0, CenterZ, 20.0, Width + 110.0, Height + 110.0);
		for (int32 S : {-1, 1})
		{
			Box(Metal, A - 22.0, 0.0, CenterZ + S * (HalfH + 10.0), 8.0, Width + 28.0, 12.0);
			Box(Metal, A - 22.0, S * (HalfW + 10.0), CenterZ, 8.0, 12.0, Height + 28.0);
		}
		// Top architectural light valence hood
		Box(Onyx, A - 46.0, 0.0, CenterZ + HalfH + 76.0, 72.0, Width + 90.0, 36.0);
		Box(Lamp, A - 54.0, 0.0, CenterZ + HalfH + 54.0, 18.0, Width + 20.0, 8.0);

		// Warm-neutral gallery wall wash so the portrait stays legible through volumetric fog
		for (int32 S : {-1, 1})
		{
			Light(FVector(A - 360.0, S * Width * 0.28, CenterZ + HalfH * 0.32),
				FLinearColor(0.98f, 0.92f, 0.84f), 3.2f, 1800.0f, false);
		}

		UProceduralMeshComponent* CanvasMesh = NewObject<UProceduralMeshComponent>(Owner);
		CanvasMesh->SetupAttachment(Owner->GetRootComponent());
		CanvasMesh->SetWorldLocationAndRotation(World(FVector(A - 22.0, 0.0, CenterZ)), Basis);
		CanvasMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		CanvasMesh->SetCanEverAffectNavigation(false);
		CanvasMesh->SetCastShadow(false);
		CanvasMesh->ComponentTags.Add(TEXT("SanctumGiantPoster"));

		TArray<FVector> Verts;
		Verts.Reserve(4);
		Verts.Add(FVector(0.0, +HalfW, -HalfH)); // Bottom-Right (viewer +Y)
		Verts.Add(FVector(0.0, +HalfW, +HalfH)); // Top-Right
		Verts.Add(FVector(0.0, -HalfW, +HalfH)); // Top-Left (viewer -Y)
		Verts.Add(FVector(0.0, -HalfW, -HalfH)); // Bottom-Left

		const TArray<int32> Tris = { 0, 1, 3, 1, 2, 3 };
		const TArray<FVector> Norms = {
			FVector(-1.0, 0.0, 0.0),
			FVector(-1.0, 0.0, 0.0),
			FVector(-1.0, 0.0, 0.0),
			FVector(-1.0, 0.0, 0.0)
		};
		const TArray<FVector2D> UVs = {
			FVector2D(1.0, 1.0),
			FVector2D(1.0, 0.0),
			FVector2D(0.0, 0.0),
			FVector2D(0.0, 1.0)
		};
		const TArray<FProcMeshTangent> Tangents = {
			FProcMeshTangent(0.0f, 1.0f, 0.0f),
			FProcMeshTangent(0.0f, 1.0f, 0.0f),
			FProcMeshTangent(0.0f, 1.0f, 0.0f),
			FProcMeshTangent(0.0f, 1.0f, 0.0f)
		};

		CanvasMesh->CreateMeshSection(0, Verts, Tris, Norms, UVs, TArray<FColor>(), Tangents, false);

		if (PosterBaseMat)
		{
			if (UMaterialInstanceDynamic* PosterMID = UMaterialInstanceDynamic::Create(PosterBaseMat, Owner))
			{
				if (PortraitTex)
				{
					PosterMID->SetTextureParameterValue(TEXT("PosterTexture"), PortraitTex);
				}
				CanvasMesh->SetMaterial(0, PosterMID);
			}
		}
		else
		{
			UE_LOG(LogERWFC, Error, TEXT("[Sanctum] Missing /Game/Sanctum/Art/M_SanctumPoster"));
		}

		CanvasMesh->RegisterComponent();
		UE_LOG(LogERWFC, Log, TEXT("[Sanctum] Giant poster room=%d (%s) wall=%d size=%.0fx%.0fcm centerZ=%.0f"),
			RoomIndex, R.Name(), WallDir, Width, Height, CenterZ);
	}

	void Room(const FRoom& R, int32 RoomIndex = INDEX_NONE, int32 PosterWallDir = INDEX_NONE)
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
		if (bHollow || bCrypt) Sunken(R,Interior,Assembly,bHollow);
		else if (R.Hall==EHall::Reservoir)
		{
			Frame(R.Center(),(R.FocalWall()+Assembly.Turn)*90);
			Reservoir(Assembly);
			Frame(R.Center(),R.FocalWall()*90);
		}
		else
		{
			const bool bDark=R.Hall==EHall::Arrival || R.Hall==EHall::Archive || R.Hall==EHall::Gate;
			PerlinFloor(R,Interior,Assembly,bDark,false);
		}
		if (R.HasAisle()) SideAisle(R);
		FurnishPerimeter(R);
		Chapel(R,Assembly.Side);

		LightWell(R);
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
			Eclipse(R,bHollow);
			for (int32 S : {-1,1})
				for (int32 J=0;J<3;++J)
				{
					const double Top=H-520-J*480;
					Box(Slab,A-850-J*170,S*(A-470-J*240),Top/2,310,135,Top);
				}
			if (bHollow) Grove(-1860,1580,1.18,Detail,R.DetailSeed);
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
				Box(Collider,1166,0,770,22,2740,100);
				Balustrade({1166,-1370,720},{1166,1370,720},true);
				for (int32 S : {-1,1})
					Box(Slab,1830,S*1340,667,400,580,106);
				Box(Ice,1152,0,695,8,2610,8);
			}
			for (int32 J=-3;J<=3;++J) ArcadeWithCollision({2630.,J*600.,720},{1,1,1},90);
			for (int32 J=-2;J<=2;++J)
			{
				Part(Tower,{2270.,J*770.,600},{.68,.68,.27});
				Box(Collider,2270.,J*770.,360.,240.,240.,480.);
			}
			Box(Lamp,1880,0,607,22,4090,13);
			Light({2060,0,1430},Warm,3.8f,2530);
			Grove(170,0,1.38,Detail,R.DetailSeed);
		}
		else if (R.Hall==EHall::Towers)
		{
			Lighthouse(Interior);
			for (int32 J=1;J<7;++J)
			{
				const double T=Detail.GetInitialSeed()%17*.12 + J*PI/3;
				const double X=FMath::Cos(T)*2040, Y=FMath::Sin(T)*2040;
				const bool bMajor=J%3==0;
				const double Tip=FMath::Max(double(Detail.RandRange(1840,3320)),Interior.StairSteps*18.+770.);
				const double W=bMajor ? 1.16 : .72;
				Part(Tower,{X,Y,H},{W,W,(H-Tip)/2100},T*180/PI);
				Part(Tetra,{X,Y,Tip-78},FVector(bMajor ? 2.7 : 1.6),T*180/PI);
				Box(Ice,X,Y,Tip-14,19,19,29);
				// The large hanging towers carry two tiers of smaller prisms.
				if (bMajor)
				{
					for (int32 K=0;K<18;++K)
					{
						const double A0=T+K*UE_DOUBLE_PI/9;
						const bool bLong=K%3==0;
						const double Radius=bLong ? 204 : 146;
						const FVector P(X+Radius*FMath::Cos(A0),Y+Radius*FMath::Sin(A0),Tip+(bLong ? 34 : 183));
						Part(Tetra,P,FVector(bLong ? .72 : .32),K*20.);
						Parts[Wire].Emplace(Basis*FRotator(90,0,0).Quaternion(),World(P),
							FVector((H-P.Z)*.01,.83,.83));
					}
				}
			}
			Light({0,0,570},Cool,3.4f,2700);
			UpperGallery(R,PlanTowerGallery(R));
		}
		else if (R.Hall==EHall::Garden)
		{
			Grove(0,0,1.85,Detail,R.DetailSeed);
			const double TerraceY=Assembly.Side*2050.;
			SeedVessel({1290.,-Assembly.Side*1050.,86.},.89,Detail.FRandRange(0,360));
			Box(Collider,1290,-Assembly.Side*1050,234,84,84,296);
			for (int32 S : {-1,1})
			{
				Box(Onyx,0,S*1050,41,3490,640,82);
				Box(Metal,0,S*1050,83,3430,580,3);
				Box(Water,0,S*1050,85,3400,550,3);
				for (int32 End : {-1,1})
				{
					Box(Porcelain,End*1610,S*1050,92,90,478,12);
					Box(Lamp,End*1610,S*1050,101,21,396,6);
				}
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
			Frame(R.Center());
			Procession();
		}
		Frame(R.Center(),R.FocalWall()*90);
		const int32 PosterLocalSide = (PosterWallDir != INDEX_NONE)
			? (((PosterWallDir - R.FocalWall()) % 4 + 4) % 4)
			: INDEX_NONE;
		ObliqueSpires(R, PosterLocalSide);
		RuinedMegastructures(R,Interior,Assembly);
		FloatingTetraMonolith(R);
		if (PosterWallDir != INDEX_NONE)
		{
			GiantPoster(R, RoomIndex, PosterWallDir);
		}
	}
};
}
}

void ASanctumGameMode::Build()
{
	using namespace ER::Sanctum;
	for (auto& Drone : Drones)
	{
		if (Drone) Drone->Destroy();
	}
	Drones.Reset();
	Cores.Reset();
	Warning.Reset();
	CoreStates.Reset();
	CorePendingShots.Reset();
	TrialKeys.Reset();
	TrialKeyLights.Reset();
	TrialKeyBaseLocs.Reset();
	Relics.Reset();
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ASanctumProjectile> It(World); It; ++It)
		{
			It->Destroy();
		}
	}
	Stage=GetWorld()->SpawnActor<AActor>();
	auto* Root=NewObject<USceneComponent>(Stage);
	Stage->SetRootComponent(Root);
	Root->RegisterComponent();
	FConstruction B(Stage);
	B.Atmosphere();
	const FPosterWall PosterWall = SelectPosterWall(Floor);
	for (int32 RoomIdx = 0; RoomIdx < Floor.Rooms.Num(); ++RoomIdx)
	{
		const int32 PosterDir = (RoomIdx == PosterWall.RoomIndex) ? PosterWall.WallDir : INDEX_NONE;
		B.Room(Floor.Rooms[RoomIdx], RoomIdx, PosterDir);
	}
	for (const FIntPoint& E : Floor.Links) B.Hallway(Floor.Rooms[E.X],Floor.Rooms[E.Y]);
	B.Flush();
	Monoliths.Reset();
	MonolithAnims.Reset();
	for (const FMonolithSpawn& Spawn : B.MonolithSpawns)
	{
		if (!B.Mesh[Tetra]) continue;
		auto* Main=NewObject<UStaticMeshComponent>(Stage);
		Main->SetupAttachment(Root);
		Main->SetMobility(EComponentMobility::Movable);
		Main->SetStaticMesh(B.Mesh[Tetra]);
		Main->SetMaterialByName(TEXT("Ivory"),B.Mat[Porcelain]);
		Main->SetMaterialByName(TEXT("Aurum"),B.Mat[Metal]);
		Main->SetMaterialByName(TEXT("Basalt"),B.Mat[Ink]);
		Main->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		Main->SetCanEverAffectNavigation(false);
		Main->SetCastShadow(true);
		Main->SetWorldTransform(FTransform(FRotator(0,Spawn.WorldYaw,0),Spawn.WorldPos,FVector(Spawn.Scale)));
		Main->RegisterComponent();

		for (const FTransform& SatLocal : Spawn.SatelliteLocalTransforms)
		{
			auto* Sat=NewObject<UStaticMeshComponent>(Stage);
			Sat->SetupAttachment(Main);
			Sat->SetMobility(EComponentMobility::Movable);
			Sat->SetStaticMesh(B.Mesh[Tetra]);
			Sat->SetMaterialByName(TEXT("Ivory"),B.Mat[Porcelain]);
			Sat->SetMaterialByName(TEXT("Aurum"),B.Mat[Metal]);
			Sat->SetMaterialByName(TEXT("Basalt"),B.Mat[Ink]);
			Sat->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
			Sat->SetCanEverAffectNavigation(false);
			Sat->SetCastShadow(false);
			Sat->SetRelativeTransform(SatLocal);
			Sat->RegisterComponent();
		}

		FMonolithAnim Anim;
		Anim.BaseLoc=Spawn.WorldPos;
		Anim.BaseYaw=float(Spawn.WorldYaw);
		Anim.BobAmp=Spawn.BobAmp;
		Anim.BobSpeed=Spawn.BobSpeed;
		Anim.YawSpeed=Spawn.YawSpeed;
		Anim.TiltAmp=Spawn.TiltAmp;
		Anim.Phase=Spawn.Phase;
		Monoliths.Add(Main);
		MonolithAnims.Add(Anim);
	}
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

	TrialKeys.SetNum(Floor.Rooms.Num());
	TrialKeyLights.SetNum(Floor.Rooms.Num());
	TrialKeyBaseLocs.Init(FVector::ZeroVector, Floor.Rooms.Num());
	if (UWorld* World = GetWorld())
	{
		for (int32 I = 0; I < Floor.Rooms.Num(); ++I)
		{
			const FRoom& Room = Floor.Rooms[I];
			if (!Room.Encounter()) continue;

			const FVector Anchor = TrialKeyAnchor(Room);
			FHitResult FloorHit;
			float FloorZ = float(Anchor.Z) - 20.f;
			if (World->LineTraceSingleByChannel(
					FloorHit, Anchor + FVector(0.f, 0.f, 180.f), Anchor - FVector(0.f, 0.f, 240.f), ECC_WorldStatic))
			{
				FloorZ = float(FloorHit.ImpactPoint.Z);
			}

			const FVector KeyLoc(Anchor.X, Anchor.Y, FloorZ + 125.f);
			UStaticMeshComponent* KeyMesh = B.Movable(Amber);
			KeyMesh->SetWorldTransform(FTransform(FRotator(28.f, 45.f, 35.f), KeyLoc, FVector(0.58f, 0.58f, 0.58f)));
			KeyMesh->SetVisibility(true);

			UPointLightComponent* KeyLight = NewObject<UPointLightComponent>(Stage);
			KeyLight->SetupAttachment(KeyMesh);
			KeyLight->SetMobility(EComponentMobility::Movable);
			KeyLight->SetCastShadows(false);
			KeyLight->SetUseInverseSquaredFalloff(false);
			KeyLight->SetLightFalloffExponent(2.f);
			KeyLight->SetLightColor(FLinearColor(1.0f, 0.72f, 0.16f));
			KeyLight->SetIntensity(4.5f);
			KeyLight->SetAttenuationRadius(680.f);
			KeyLight->RegisterComponent();

			TrialKeys[I] = KeyMesh;
			TrialKeyLights[I] = KeyLight;
			TrialKeyBaseLocs[I] = KeyLoc;
		}
	}

	if (UWorld* World = GetWorld())
	{
		for (int32 RoomIdx = 0; RoomIdx < Floor.Rooms.Num(); ++RoomIdx)
		{
			const FRoom& Room = Floor.Rooms[RoomIdx];
			if (Room.Hall == EHall::Arrival || Room.Hall == EHall::Garden) continue;

			FRandomStream DroneRng(Room.DetailSeed ^ 0xD204E1);
			const int32 DroneCount = (Room.Hall == EHall::Gate)
				? 6
				: ((Room.Hall == EHall::Hollow || Room.Hall == EHall::Towers) ? 5 : 4);
			TArray<FVector> RoomDronePositions;

			for (int32 DIdx = 0; DIdx < DroneCount; ++DIdx)
			{
				const EDroneKind Kind = (DIdx % 3 == 1) ? EDroneKind::SciFi : EDroneKind::Concept;
				const float CheckRadius = (Kind == EDroneKind::Concept) ? 145.f : 175.f;
				const float MinRad = (Room.Hall == EHall::Towers) ? 1250.f : 700.f;
				const float MaxRad = FMath::Max(MinRad + 350.f, float(Room.Half) * 0.62f);

				FVector ChosenPos = Room.InteriorPoint(FVector(MinRad, 0.f, 440.f));
				bool bFoundClear = false;
				FVector BestFallback = ChosenPos;

				for (int32 Attempt = 0; Attempt < 24; ++Attempt)
				{
					const float Angle = float(DIdx) * (2.f * PI / float(DroneCount)) + float(Attempt) * 0.68f + DroneRng.FRandRange(-0.4f, 0.4f);
					const float Rad = DroneRng.FRandRange(MinRad, MaxRad);
					FVector LocalXY(Rad * FMath::Cos(Angle), Rad * FMath::Sin(Angle), 0.f);
					if (Room.Hall == EHall::Gate && LocalXY.X > float(Room.Half) - 1400.f)
					{
						LocalXY.X = float(Room.Half) - 1500.f;
					}

					const FVector ProbeTop = Room.InteriorPoint(FVector(LocalXY.X, LocalXY.Y, FMath::Min(float(Room.Height) - 340.f, 1150.f)));
					const FVector ProbeBot = Room.InteriorPoint(FVector(LocalXY.X, LocalXY.Y, -650.f));

					FHitResult FloorHit;
					float LocalFloorZ = float(Room.Center().Z);
					if (World->SweepSingleByChannel(
							FloorHit, ProbeTop, ProbeBot, FQuat::Identity, ECC_WorldStatic,
							FCollisionShape::MakeSphere(CheckRadius * 0.65f)))
					{
						LocalFloorZ = FloorHit.Location.Z - CheckRadius * 0.65f;
					}

					const FVector CeilStart(ProbeTop.X, ProbeTop.Y, LocalFloorZ + 120.f);
					const FVector CeilEnd(ProbeTop.X, ProbeTop.Y, float(Room.Center().Z) + float(Room.Height) - 180.f);
					FHitResult CeilHit;
					float LocalCeilZ = float(Room.Center().Z) + float(Room.Height);
					if (World->SweepSingleByChannel(
							CeilHit, CeilStart, CeilEnd, FQuat::Identity, ECC_WorldStatic,
							FCollisionShape::MakeSphere(CheckRadius * 0.65f)))
					{
						LocalCeilZ = CeilHit.Location.Z + CheckRadius * 0.65f;
					}

					if (LocalCeilZ - LocalFloorZ < CheckRadius * 2.f + 160.f)
					{
						continue;
					}

					const float MinSafeZ = LocalFloorZ + CheckRadius + 75.f;
					const float MaxSafeZ = FMath::Max(MinSafeZ + 20.f, LocalCeilZ - CheckRadius - 75.f);
					const float SpawnZ = FMath::Clamp(LocalFloorZ + DroneRng.FRandRange(240.f, 620.f), MinSafeZ, MaxSafeZ);
					const FVector Candidate(ProbeTop.X, ProbeTop.Y, SpawnZ);
					BestFallback = Candidate;

					const FCollisionShape ProbeShape = FCollisionShape::MakeSphere(CheckRadius);
					if (World->OverlapBlockingTestByChannel(Candidate, FQuat::Identity, ECC_WorldStatic, ProbeShape) ||
						World->OverlapBlockingTestByChannel(Candidate, FQuat::Identity, ECC_WorldDynamic, ProbeShape))
					{
						continue;
					}

					bool bNearMonolith = false;
					for (const TObjectPtr<UStaticMeshComponent>& MonoPtr : Monoliths)
					{
						if (const UStaticMeshComponent* Mono = MonoPtr.Get())
						{
							const float SafeMonoDist = Mono->Bounds.SphereRadius + CheckRadius + 100.f;
							if (FVector::DistSquared(Candidate, Mono->GetComponentLocation()) < FMath::Square(SafeMonoDist))
							{
								bNearMonolith = true;
								break;
							}
						}
					}
					if (bNearMonolith) continue;

					bool bNearSibling = false;
					for (const FVector& PrevPos : RoomDronePositions)
					{
						if (FVector::DistSquared(Candidate, PrevPos) < FMath::Square(360.f))
						{
							bNearSibling = true;
							break;
						}
					}
					if (bNearSibling) continue;

					ChosenPos = Candidate;
					bFoundClear = true;
					break;
				}

				if (!bFoundClear)
				{
					ChosenPos = BestFallback;
				}
				RoomDronePositions.Add(ChosenPos);

				FActorSpawnParameters SpawnParams;
				SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				if (ASanctumDrone* Drone = World->SpawnActor<ASanctumDrone>(ChosenPos, FRotator::ZeroRotator, SpawnParams))
				{
					Drone->InitDrone(Kind, Room.Center(), float(Room.Half), float(Room.Height), RoomIdx, Room.DetailSeed ^ (0x91A0 + DIdx * 131), Run.Pressure);
					Drones.Add(Drone);
				}
			}
		}
	}
}
