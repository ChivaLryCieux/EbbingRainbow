#include "Sanctum/Architecture/SanctumPlan.h"
#include "Sanctum/Encounter/SanctumCatalog.h"
#include "Kismet/GameplayStatics.h"

namespace ER::Sanctum
{
FVector FRoom::InteriorPoint(FVector Local,int32 QuarterTurn) const
{
	return Center()+FRotator(0,(FocalWall()+QuarterTurn)*90,0).RotateVector(Local);
}

FInterior PlanInterior(int32 DetailSeed)
{
	FRandomStream Random(DetailSeed^0x747E527);
	FInterior Plan;
	// The two halves of a crossing collapse together. A domain bit is
	// a lane pair: the high and low socket each occupy one of three lanes.
	// Parallel decks cannot occupy the same lane or shadow the lower stairs.
	constexpr int32 LaneCount=3;
	Plan.LowerAxis=Random.RandRange(0,1);
	Plan.UpperAxis=Random.RandRange(0,1);
	uint32 Domain=(1u<<(LaneCount*LaneCount))-1;
	if (Plan.LowerAxis==Plan.UpperAxis)
		Domain&=~((1<<0)|(1<<4)|(1<<8));
	auto CollapseSocket=[&](bool bUpper)
	{
		int32 Available[LaneCount],Num=0;
		uint32 Matches[LaneCount]={};
		for (int32 Lane=0;Lane<LaneCount;++Lane)
		{
			for (int32 Other=0;Other<LaneCount;++Other)
				Matches[Lane]|=1u<<(bUpper ? Other*LaneCount+Lane : Lane*LaneCount+Other);
			if (Domain&Matches[Lane]) Available[Num++]=Lane;
		}
		const int32 Choice=Available[Random.RandRange(0,Num-1)];
		Domain&=Matches[Choice];
		return Choice-1;
	};
	Plan.LowerLane=CollapseSocket(false);
	Plan.UpperLane=CollapseSocket(true);
	Plan.bTwinBridges=Plan.LowerAxis!=Plan.UpperAxis && Plan.UpperLane!=0 && Random.RandRange(0,2)==0;
	Plan.GallerySide=Random.RandRange(0,3);
	Plan.bCrossGallery=Random.RandRange(0,1)!=0;
	Plan.StairTurn=Random.RandRange(0,3);
	Plan.StairHand=Random.RandRange(0,1) ? 1 : -1;
	Plan.StairSteps=Random.RandRange(4,6)*12;
	return Plan;
}

FVector StairPoint(const FInterior& Plan,int32 Step)
{
	const double Angle=(Plan.StairTurn*90.+Plan.StairHand*Step*6.)*UE_DOUBLE_PI/180.;
	return FVector(FMath::Cos(Angle)*560,FMath::Sin(Angle)*560,(Step+1)*18);
}

FTowerGallery PlanTowerGallery(const FRoom& Room)
{
	FRandomStream Random(Room.DetailSeed ^ 0xF74C7D);
	const FInterior Interior=PlanInterior(Room.DetailSeed);
	const auto Layout=static_cast<EUpperGallery>(Random.RandRange(0,2));
	return {Layout,Random.RandRange(1,3),Interior.StairSteps*18.,double(Interior.StairHand),
		Interior.StairTurn*90.+Interior.StairHand*(Interior.StairSteps-1)*6.};
}

FVector FTowerGallery::Point(const FRoom& Room,FVector Local) const
{
	Local.Y*=Hand;
	return Room.InteriorPoint(FRotator(0,Yaw,0).RotateVector(Local));
}

FVector AisleBay(int32 Index)
{
	return {Index<7 ? -2550. : -1750.,(Index%7-3)*785.,0.};
}

uint32 ReserveAisle(const FRoom& Room)
{
	const FRoomAssembly Assembly=PlanAssembly(Room);
	const FVector Chapel=SideChapel(Room,Assembly.Side);
	uint32 Mask=0;
	for (int32 Index=0;Index<BayCount;++Index)
	{
		const FVector Bay=AisleBay(Index);
		if (FMath::Abs(Bay.X-Chapel.X)<720 && FMath::Abs(Bay.Y-Chapel.Y)<920)
			Mask|=1u<<Index;
	}
	if (Room.Hall==EHall::Towers)
	{
		const FTowerGallery Gallery=PlanTowerGallery(Room);
		if (!Gallery.HasStair()) return Mask;
		const FVector Entry=Gallery.Point(Room,{2610,-180,0});
		const FVector Stair=Gallery.Point(Room,{2610,820,0});
		for (int32 Index=0;Index<BayCount;++Index)
			if (FMath::PointDistToSegment(Room.InteriorPoint(AisleBay(Index)),Entry,Stair)<610.)
				Mask|=1u<<Index;
	}
	return Mask;
}

FRoomAssembly PlanAssembly(const FRoom& Room)
{
	FRandomStream Random(Room.DetailSeed ^ 0x26E19B);
	const int32 Turn=Random.RandRange(0,3);
	const int32 Side=Random.RandRange(0,1) ? 1 : -1;
	return {Turn,Side,Random.RandRange(7,9)*4,Random.RandRange(0,1)!=0};
}

FVector SideChapel(const FRoom& Room,int32 Side)
{
	return {510.-Room.Half,Side*(Room.Half-560.),0};
}

FVector TrialKeyAnchor(const FRoom& Room)
{
	FRandomStream Rng(Room.DetailSeed ^ 0x4E57A1);
	const FRoomAssembly Assembly = PlanAssembly(Room);
	const FInterior Interior = PlanInterior(Room.DetailSeed);
	const FVector Chapel = Room.InteriorPoint(SideChapel(Room, Assembly.Side) + FVector(80, 0, 20));
	TArray<FVector> Candidates;
	Candidates.Add(Chapel);

	switch (Room.Hall)
	{
	case EHall::Abbey:
		Candidates.Add(Room.InteriorPoint({2200, 0, 740}, Interior.GallerySide));
		if (Interior.bCrossGallery)
		{
			Candidates.Add(Room.InteriorPoint({1430, 0, 740}, Interior.GallerySide));
		}
		break;
	case EHall::Towers:
	{
		const FTowerGallery Gallery = PlanTowerGallery(Room);
		Candidates.Add(Gallery.Point(Room, {2370, 0, Gallery.Height + 20}));
		break;
	}
	case EHall::Crypt:
	{
		const double End = (Rng.RandRange(0, 1) ? 1. : -1.);
		Candidates.Add(Room.InteriorPoint({End * 250., Interior.LowerLane * 650., -460}, Interior.LowerAxis));
		break;
	}
	case EHall::Reservoir:
		Candidates.Add(Room.InteriorPoint({0, Assembly.Side * 720., -460}, Assembly.Turn));
		break;
	case EHall::Archive:
	{
		const double H = Assembly.StoreySteps * 20. + 20.;
		Candidates.Add(Room.InteriorPoint({Assembly.Side * 710., 0, H}, Assembly.Turn));
		Candidates.Add(Room.InteriorPoint({0, Assembly.Side * 1500., H}, Assembly.Turn));
		break;
	}
	case EHall::Theatre:
		Candidates.Add(Room.InteriorPoint({Assembly.Side * 2490., 0, 500}, Assembly.Turn));
		Candidates.Add(Room.InteriorPoint({700, Assembly.Side * 2435., 500}, Assembly.Turn));
		break;
	case EHall::Gate:
		Candidates.Add(Room.InteriorPoint({-380, 0, 20}));
		break;
	default:
		break;
	}

	return Candidates[Rng.RandRange(0, Candidates.Num() - 1)];
}

int32 FRoom::FocalWall() const
{
	// A second, external portal must not rotate the arrival's axial aisle or the exit gate's focal wall.
	if (Hall == EHall::Arrival && Open(0) && Open(2)) return 2;
	if (Hall == EHall::Gate && Open(2)) return 0;
	for (int32 D=0;D<4;++D)
		if (Open(D) && !Open(D^2)) return D^2;
	const int32 Start=FRandomStream(DetailSeed).RandRange(0,3);
	for (int32 D=0;D<4;++D)
		if (!Open((Start+D)%4)) return (Start+D)%4;
	return INDEX_NONE;
}

// Two parallel rows of seven bays. The centreline belongs to the floor
// graph. The side rooms are free to change without moving its thresholds.
namespace
{
	uint32 Compatible(uint32 Domain,bool bAcross)
	{
		uint32 Allowed=0;
		if (Domain&1) Allowed|=15;
		if (Domain&2) Allowed|=bAcross ? 9 : 13;
		if (Domain&4) Allowed|=bAcross ? 1 : 3;
		if (Domain&8) Allowed|=11;
		return Allowed;
	}
}

FAisle CollapseAisle(int32 RoomSeed,uint32 Reserved)
{
	FRandomStream Random(RoomSeed^0x60B12);
	uint32 Options[BayCount];
	for (int32 I=0;I<BayCount;++I) Options[I]=I%7==3 || (Reserved & (1u<<I)) ? 1 : 15;
	// Pin one side screen to displace the local through lane. Empty always
	// remains legal in unconstrained cells, so propagation cannot dead-end.
	const int32 Candidates[]={1,5,8,12};
	const int32 Start=Random.RandRange(0,1)*2+(Random.RandRange(0,1) ? 0 : 1);
	int32 Pick=INDEX_NONE;
	for (int32 Offset=0;Offset<4;++Offset)
	{
		const int32 Candidate=Candidates[(Start+Offset)%4];
		if (!(Reserved & (1u<<Candidate)))
		{
			Pick=Candidate;
			Options[Pick]=4;
			break;
		}
	}
	if (Pick==INDEX_NONE)
	{
		for (int32 I=0;I<BayCount;++I)
			if (Options[I]>1) {Pick=I; Options[I]=1; break;}
	}
	while (Pick!=INDEX_NONE)
	{
		uint32 Queue=1u<<Pick;
		while (Queue)
		{
			const int32 At=FMath::CountTrailingZeros(Queue);
			Queue&=Queue-1;
			for (int32 J : {At-1,At+1,(At+7)%BayCount})
			{
				const bool bAcross=FMath::Abs(At-J)==7;
				if (J<0 || J>=BayCount || (!bAcross && At/7!=J/7)) continue;
				const uint32 Next=Options[J]&Compatible(Options[At],bAcross);
				if (Next==Options[J]) continue;
				check(Next);
				Options[J]=Next;
				Queue|=1u<<J;
			}
		}
		Pick=INDEX_NONE;
		int32 Min=5,Ties=0;
		for (int32 I=0;I<BayCount;++I)
		{
			const int32 Size=FMath::CountBits(Options[I]);
			if (Size<2 || Size>Min) continue;
			if (Size<Min) { Min=Size; Ties=0; }
			if (!Random.RandRange(0,Ties++)) Pick=I;
		}
		if (Pick!=INDEX_NONE)
		{
			uint32 Choice=1;
			int32 Weight=0;
			for (uint32 Bit : {1u,2u,4u,8u})
			{
				if (!(Options[Pick]&Bit)) continue;
				const int32 W=Bit==1 ? 5 : Bit==4 ? 2 : 3;
				Weight+=W;
				if (Random.RandRange(1,Weight)<=W) Choice=Bit;
			}
			Options[Pick]=Choice;
		}
	}
	FAisle Result;
	for (int32 I=0;I<BayCount;++I) Result[I]=EBay(Options[I]);
	return Result;
}

bool CheckAisle(const FAisle& Bays)
{
	for (int32 I=0;I<BayCount;++I)
	{
		if (I%7==3 && Bays[I]!=EBay::Open) return false;
		if (I%7 && !(Compatible(uint32(Bays[I]),false)&uint32(Bays[I-1]))) return false;
		if (I>=7 && !(Compatible(uint32(Bays[I]),true)&uint32(Bays[I-7]))) return false;
	}
	return true;
}

bool FRoom::HasAisle() const
{
	return FSanctumCatalog::Get().GetRoom(Hall).bHasSideAisleWFC;
}

const TCHAR* FRoom::Name() const
{
	return *FSanctumCatalog::Get().GetRoom(Hall).DisplayName;
}

FFloor Generate(int32 Seed)
{
	FFloor F;
	F.Seed = Seed;
	FRandomStream Shape(Seed ^ 0x317AF5), Art(Seed ^ 0x5CA710D);
	FRandomStream Types(Seed ^ 0x19AD7E);
	const int32 W = Shape.RandRange(2,3), H = Shape.RandRange(2,3);
	const int32 Flip = Shape.RandRange(0,1) ? 1 : -1;
	auto Add = [&](int32 X,int32 Y,ERole Role,EHall Hall)
	{
		const FSanctumRoomRow& Spec = FSanctumCatalog::Get().GetRoom(Hall);
		const int32 Half = (Spec.MinHalfCm == Spec.MaxHalfCm)
			? Spec.MinHalfCm
			: Art.RandRange(Spec.MinHalfCm / 200, Spec.MaxHalfCm / 200) * 200;
		const int32 Id = F.Rooms.Num();
		return F.Rooms.Add(FRoom{FIntPoint(X,Y*Flip),Hall,Role,Half,Spec.HeightCm,0,
			int32(HashCombineFast(uint32(Seed),uint32(Id+1)*7919u))});
	};
	auto Connect = [&](int32 A,int32 B)
	{
		const FIntPoint Delta = F.Rooms[B].Cell-F.Rooms[A].Cell;
		const int32 D = Delta.X == 1 ? 0 : Delta.Y == 1 ? 1 : Delta.X == -1 ? 2 : 3;
		F.Rooms[A].Doors |= 1<<D;
		F.Rooms[B].Doors |= 1<<(D^2);
		F.Links.Emplace(A,B);
	};
	Add(0,0,ERole::Start,EHall::Arrival);
	Add(1,0,ERole::Fork,EHall::Hollow);
	Connect(0,1);
	int32 Ends[2], First[2];
	const int32 High = Art.RandRange(0,1);
	TArray<EHall,TInlineAllocator<4>> OtherHalls={EHall::Crypt,EHall::Reservoir,EHall::Archive,EHall::Theatre};
	auto TakeHall=[&]()
	{
		const int32 Pick=Types.RandRange(0,OtherHalls.Num()-1);
		const EHall Result=OtherHalls[Pick];
		OtherHalls.RemoveAt(Pick);
		return Result;
	};
	for (int32 Side : {0,1})
	{
		int32 X = 1, Y = 0, Last = 1;
		for (int32 K = 0; K < W+H-3; ++K)
		{
			if (Side == 0 ? X<W : Y==H-1) ++X;
			else ++Y;
			const bool bSeal = K == W+H-4;
			// Reserve one of each signature room per floor. Draw the other
			// types without replacement across both branches.
			const EHall Hall = bSeal && Side==High ? EHall::Abbey :
				(!bSeal && K==0 && Side==High ? EHall::Towers : TakeHall());
			const int32 Next = Add(X,Y,bSeal ? ERole::Seal : ERole::Trial,Hall);
			if (K==0) First[Side] = Next;
			Connect(Last,Next);
			Last = Next;
		}
		Ends[Side] = Last;
	}
	const int32 Merge = Add(W,H-1,ERole::Merge,EHall::Towers);
	for (int32 End : Ends) Connect(End,Merge);
	F.Exit = Add(W+1,H-1,ERole::Exit,EHall::Gate);
	Connect(Merge,F.Exit);
	int32 Branch = Shape.RandRange(0,1);
	if (W==3 && H==3 && Shape.RandRange(0,1))
	{
		const int32 Court=Add(2,1,ERole::Rest,EHall::Garden);
		Connect(First[Branch],Court);
		Connect(Court,Ends[1-Branch]);
	}
	else
	{
		if (W!=H && Shape.RandRange(0,1))
		{
			const int32 Side=W==3 ? 0 : 1;
			Connect(First[Side],Ends[1-Side]);
			Branch=1-Side;
		}
		Connect(First[Branch],Add(Branch ? 0 : 2,Branch ? 1 : -1,ERole::Rest,EHall::Garden));
	}
	return F;
}

int32 FFloor::Locate(const FVector& P) const
{
	for (int32 I=0; I<Rooms.Num(); ++I)
	{
		const FVector D = P-Rooms[I].Center();
		if (FMath::Max(FMath::Abs(D.X),FMath::Abs(D.Y)) < Rooms[I].Half) return I;
	}
	return INDEX_NONE;
}

bool FFloor::Check() const
{
	const int32 N = Rooms.Num();
	if (N<7 || N>11 || Links.Num()<N || Links.Num()>N+1 || !Rooms.IsValidIndex(Exit) || Rooms[Exit].Role != ERole::Exit) return false;
	int32 Ports[11] = {};
	uint32 Adj[11] = {}, Seals = 0;
	for (int32 I=0; I<N; ++I)
	{
		const FRoom& R = Rooms[I];
		if (R.Half < 3000 || R.Half > 4000 || R.Height <= DoorHeight || Locate(R.Center())!=I || R.FocalWall()<0) return false;
		if (R.Role == ERole::Seal) Seals |= 1u<<I;
	}
	if (FMath::CountBits(Seals)!=2) return false;
	for (FIntPoint E : Links)
	{
		if (!Rooms.IsValidIndex(E.X) || !Rooms.IsValidIndex(E.Y)) return false;
		const FIntPoint Delta = Rooms[E.Y].Cell-Rooms[E.X].Cell;
		if (FMath::Abs(Delta.X)+FMath::Abs(Delta.Y)!=1) return false;
		const int32 D = Delta.X == 1 ? 0 : Delta.Y == 1 ? 1 : Delta.X == -1 ? 2 : 3;
		if (Ports[E.X] & (1<<D)) return false;
		Ports[E.X] |= 1<<D;
		Ports[E.Y] |= 1<<(D^2);
		Adj[E.X] |= 1u<<E.Y;
		Adj[E.Y] |= 1u<<E.X;
	}
	for (int32 I=0; I<N; ++I) if (Rooms[I].Doors != Ports[I]) return false;
	// Both seals must be obtainable independently, even with the exit locked.
	auto Flood = [&](uint32 Blocked)
	{
		uint32 Reached = 1;
		for (int32 Pass=0; Pass<N; ++Pass)
			for (int32 J=0; J<N; ++J)
				if (Reached & (1u<<J)) Reached |= Adj[J] & ~Blocked;
		return Reached;
	};
	if (Flood(0)!=(1u<<N)-1 || (Flood(1u<<Exit) & Seals)!=Seals) return false;
	for (int32 I=0; I<N; ++I)
		if ((Seals & (1u<<I)) && (!(Flood(1u<<I)&(1u<<Exit)) || !(Flood((1u<<I)|(1u<<Exit))&Seals))) return false;
	return true;
}

bool FRun::Finish(const FFloor& Floor,int32 I)
{
	if (bWon || bReward || Vigor<=0 || !Floor.Rooms.IsValidIndex(I) || Done(I)) return false;
	const ERole Role = Floor.Rooms[I].Role;
	if (Role == ERole::Exit && !Seals) return false;
	if (Role == ERole::Rest) Vigor = Capacity;
	else if (Role == ERole::Exit) bWon = true;
	else if (Role == ERole::Seal || Role == ERole::Trial)
	{
		if (Role == ERole::Seal) ++Seals;
		bReward = true;
	}
	else return false;
	Cleared |= 1u<<I;
	return true;
}

FString FRun::TravelOptions(int32 Seed) const
{
	return FString::Printf(TEXT("SanctumSeed=%d?Power=%d?Haste=%d?Vitality=%d?Capacity=%d?Vigor=%d"),
		Seed, Power, Haste, Vitality, Capacity, Vigor);
}

FRun FRun::FromTravel(const FString& Options)
{
	FRun Result;
	Result.Power = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("Power"), 0), 0, 32);
	Result.Haste = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("Haste"), 0), 0, 32);
	Result.Vitality = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("Vitality"), 0), 0, 32);
	Result.Capacity = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("Capacity"), 100), 100, 2000);
	Result.Vigor = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("Vigor"), 100), 1, Result.Capacity);
	return Result;
}

bool FRun::Choose(int32 Option)
{
	if (!bReward || Option<1 || Option>3) return false;
	ApplyRelic(Option);
	bReward=false;
	return true;
}

bool FRun::Recover(int32 RoomIndex,int32 Option)
{
	if (RoomIndex<0 || RoomIndex>=32 || Option<1 || Option>3 ||
		(Recovered & (1u<<RoomIndex))) return false;
	ApplyRelic(Option);
	Recovered |= 1u<<RoomIndex;
	return true;
}

void FRun::ApplyRelic(int32 Option)
{
	const FSanctumRelicRow& Relic = FSanctumCatalog::Get().GetRelic(Option);
	Power += Relic.PowerDelta;
	Haste += Relic.HasteDelta;
	Vitality += Relic.VitalityDelta;
	Capacity += Relic.MaxVigorDelta;
	Vigor = FMath::Min(Capacity, Vigor + Relic.HealAmount);
}
}
