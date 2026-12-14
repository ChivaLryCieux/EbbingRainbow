// Copyright Epic Games, Inc. All Rights Reserved.
#include "Legacy/WFC/Temple/TemplePlan.h"

namespace ER::Temple
{
int32 Neighbor(int32 I, int32 D)
{
	constexpr int32 Offset[] = { 1, Side, -1, -Side };
	if ((D == 0 && I % Side == Side - 1) || (D == 2 && I % Side == 0)) return INDEX_NONE;
	const int32 J = I + Offset[D];
	return J >= 0 && J < Count ? J : INDEX_NONE;
}

int32 FFootprint::Mouth(int32 D) const
{
	const int32 Axis = (D+1)%2;
	int32 Positive = Reach[Axis], Negative = Reach[Axis+2];
	const int32 Along = D%2 == 0 ? CutX : CutY;
	const int32 Across = D%2 == 0 ? CutY : CutX;
	if ((D < 2 ? Along : -Along) > 0)
	{
		Positive -= FMath::Max(0,Across);
		Negative -= FMath::Max(0,-Across);
	}
	return 2*FMath::Min(Positive,Negative);
}

FVector FPlan::Location(int32 I) const
{
	return FVector(800.f + I % Side * Pitch, 800.f + I / Side * Pitch, Courts[I].Level * Rise);
}

const TCHAR* FPlan::Name() const
{
	switch (Layout)
	{
	case ELayout::Nave: return TEXT("Nave");
	case ELayout::Crossing: return TEXT("Crossing");
	default: return TEXT("Cloister");
	}
}

namespace
{
	// Dimension the solved graph without consuming any of its random stream.
	// Each facing edge is independent: yielding space to a stair on the east
	// side never moves the junction, or a bridge already placed on the west.
	void FitCourts(FPlan& Plan, int32 Seed)
	{
		FRandomStream Shape(Seed ^ 0x6C19AB);
		int32 Landing = INDEX_NONE;
		float Best = -1.f;
		for (int32 I = 0; I < Count; ++I)
		{
			if (!Plan.Courts[I].Ports || I == West || I == East || I == Center ||
				I == Plan.Garden || I == Plan.Basin) continue;
			const float Score = Shape.FRand() + (FMath::CountBits(uint32(Plan.Courts[I].Ports)) <= 2 ? 1.f : 0.f);
			if (Score > Best) { Best = Score; Landing = I; }
		}

		auto Rank = [&](int32 I)
		{
			if (I == Plan.Garden || I == Plan.Basin) return 4;
			if (I == West || I == East) return 3;
			if (I == Center) return 2;
			return I == Landing ? 0 : 1;
		};
		for (int32 I = 0; I < Count; ++I)
		{
			const FTile& T = Plan.Courts[I];
			if (!T.Ports) continue;
			FFootprint& F = Plan.Footprints[I];
			const int32 Profile = Shape.RandRange(0,4);
			for (int32 D = 0; D < 4; ++D)
			{
				int32& R = F.Reach[D];
				if (I == Plan.Garden) R = 610;
				else if (I == Plan.Basin) R = D%2 ? 560 : 620;
				else if (I == West || I == East) R = D%2 ? 560 : 440;
				else if (I == Center) R = D%2 ? 590 : 520;
				else if (I == Landing) R = MinReach;
				else if (Profile == 0) R = Shape.RandRange(17,18)*20;
				else if (Profile == 1) R = Shape.RandRange(27,32)*20;
				else if (Profile == 2) R = Shape.RandRange(18,28)*20;
				else R = (D%2 == Profile%2 ? Shape.RandRange(27,32) : Shape.RandRange(17,19))*20;
				if (Plan.Layout == ELayout::Cloister && Neighbor(I,D) == Center)
					R = FMath::Min(R,510); // keep the stepped well clear
			}
		}
		for (int32 I = 0; I < Count; ++I)
		for (int32 D : {0,1})
		{
			if (!Plan.Courts[I].Open(D)) continue;
			const int32 J = Neighbor(I,D);
			int32& A = Plan.Footprints[I].Reach[D];
			int32& B = Plan.Footprints[J].Reach[D+2];
			const int32 Gap = Plan.Courts[I].Level == Plan.Courts[J].Level ? 260 : MinFlight;
			const int32 Excess = A+B+Gap-Pitch;
			if (Excess <= 0) continue;
			const int32 Yield = Rank(I) == Rank(J) ? Excess/2 : (Rank(I) < Rank(J) ? Excess : 0);
			const int32 Take = FMath::Clamp(Yield,FMath::Max(0,Excess-B+MinReach),A-MinReach);
			A -= Take;
			B -= Excess-Take;
		}

		int32 Largest = 0;
		for (int32 I = 0; I < Count; ++I)
		{
			FFootprint& F = Plan.Footprints[I];
			if (!Plan.Courts[I].Ports || Rank(I) != 1) continue;
			if (F.Area() > Largest) { Largest = F.Area(); Plan.Sundial = I; }
		}
		for (int32 I = 0; I < Count; ++I)
		{
			FFootprint& F = Plan.Footprints[I];
			if (I == Plan.Sundial || I == Plan.Basin || I == West || I == East || I == Center) continue;
			const int32 X = I == Plan.Garden ? 2 : (F.Reach[0] > F.Reach[2] ? 0 : 2);
			const int32 Y = I == Plan.Garden ? (I < Center ? 1 : 3) : (F.Reach[1] > F.Reach[3] ? 1 : 3);
			if (F.Reach[X] < 440 || F.Reach[Y] < 440) continue;
			// Keep the garden at least triple the area of a small landing
			// even when a stair shortens every side to six metres.
			const int32 CutLimit = I == Plan.Garden ? 200 : MAX_int32;
			F.CutX = (X == 0 ? 1 : -1)*FMath::Min(CutLimit,F.Reach[X]-MinReach);
			F.CutY = (Y == 1 ? 1 : -1)*FMath::Min(CutLimit,F.Reach[Y]-MinReach);
		}
	}

	// Domain fits in a word: air + 4 elevations x 15 non-empty socket masks.
	constexpr int32 Variants = 61;
	constexpr uint64 Bit(int32 K) { return uint64(1) << K; }
	FTile Decode(int32 K)
	{
		return K ? FTile{ (K-1)/15, 1+(K-1)%15 } : FTile{};
	}

	struct FCompatibility
	{
		uint64 Allowed[4][Variants] = {};
		FCompatibility()
		{
			for (int32 D = 0; D < 4; ++D)
			for (int32 A = 0; A < Variants; ++A)
			for (int32 B = 0; B < Variants; ++B)
			{
				const FTile L = Decode(A), R = Decode(B);
				if (L.Open(D) == R.Open(D ^ 2) && (!L.Open(D) || FMath::Abs(L.Level-R.Level) <= 1))
					Allowed[D][A] |= Bit(B);
			}
		}
	};

	struct FWave
	{
		uint64 Domain[Count] = {};

		bool Propagate(int32 Changed)
		{
			static const FCompatibility Table;
			uint64 Queue = Changed == INDEX_NONE ? Bit(Count)-1 : Bit(Changed);
			while (Queue)
			{
				const int32 I = FMath::CountTrailingZeros64(Queue);
				Queue &= Queue-1;
				if (!Domain[I]) return false;
				for (int32 D = 0; D < 4; ++D)
				{
					const int32 J = Neighbor(I,D);
					if (J == INDEX_NONE) continue;
					uint64 Union = 0;
					for (uint64 Mask = Domain[I]; Mask; Mask &= Mask-1)
						Union |= Table.Allowed[D][FMath::CountTrailingZeros64(Mask)];
					const uint64 Next = Domain[J] & Union;
					if (!Next) return false;
					if (Next != Domain[J])
					{
						Domain[J] = Next;
						Queue |= Bit(J);
					}
				}
			}
			return true;
		}

		bool Collapse(FRandomStream& Stream, int32& Backtracks)
		{
			int32 Best = INDEX_NONE, Smallest = Variants+1, Ties = 0;
			for (int32 I = 0; I < Count; ++I)
			{
				const int32 Size = FMath::CountBits64(Domain[I]);
				if (Size <= 1 || Size > Smallest) continue;
				if (Size < Smallest) { Smallest = Size; Ties = 0; }
				if (Stream.RandRange(1, ++Ties) == 1) Best = I;
			}
			if (Best == INDEX_NONE) return true;

			// Weighted sampling without replacement. Prefer void along the silhouette,
			// long level runs and through galleries over isolated side chapels.
			uint64 Remaining = Domain[Best];
			while (Remaining && Backtracks < 128)
			{
				int32 Pick = 0, Total = 0;
				for (uint64 M = Remaining; M; M &= M-1)
				{
					const int32 K = FMath::CountTrailingZeros64(M);
					const FTile T = Decode(K);
					int32 Weight = K == 0 ? 50 : (T.Ports == 5 || T.Ports == 10 ? 6 : 2);
					for (int32 D = 0; D < 4; ++D)
					{
						if (!T.Open(D)) continue;
						const uint64 Adj = Domain[Neighbor(Best,D)];
						if ((Adj & (Adj-1)) == 0 && Decode(FMath::CountTrailingZeros64(Adj)).Level == T.Level)
							Weight += 3;
					}
					Total += Weight;
					if (Stream.RandRange(1,Total) <= Weight) Pick = K;
				}
				FWave Branch = *this;
				Branch.Domain[Best] = Bit(Pick);
				if (Branch.Propagate(Best) && Branch.Collapse(Stream,Backtracks))
				{
					*this = Branch;
					return true;
				}
				Remaining &= ~Bit(Pick);
				++Backtracks;
			}
			return false;
		}
	};
}

bool SolveCandidate(int32 RootSeed, int32 Index, FPlan& Out)
{
	Out = FPlan{};
	if (Index < 0 || Index >= CandidateCount) return false;
	Out.Candidate = Index;
	const int32 Seed = Index == 0 ? RootSeed : int32(HashCombineFast(GetTypeHash(RootSeed),GetTypeHash(Index*7919)));
	FRandomStream Stream(Seed);
	// The encounter seed owns the family. Alternative collapses may vary its silhouette.
	FRandomStream Family(RootSeed);
	Out.Layout = static_cast<ELayout>(Family.RandRange(0,2));
	Out.Routes = static_cast<ERoutes>(Family.RandRange(0,2));
	const bool bCross = Out.Layout == ELayout::Crossing;
	const bool bNave = Out.Layout == ELayout::Nave;
	const bool bRift = Out.Routes == ERoutes::Rift;
	const bool bBraid = Out.Routes == ERoutes::Braid;
	const bool bWide = !bCross && Out.Routes == ERoutes::Fork;
	const int32 Top = bRift || (bWide && Stream.RandRange(0,2) == 0) ? 0 : 1;
	const int32 Bottom = bRift || (bWide && Stream.RandRange(0,2) == 0) ? 4 : 3;
	int32 Required[Count] = {}, Closed[Count] = {};
	bool Air[Count] = {};
	int32 Fixed[Count];
	for (int32& L : Fixed) L = INDEX_NONE;

	auto Link = [&](int32 A, int32 D)
	{
		Required[A] |= 1 << D;
		Required[Neighbor(A,D)] |= 1 << (D^2);
	};
	auto Span = [&](int32 A, int32 B)
	{
		Out.Spans.Emplace(A,B);
		Air[(A+B)/2] = true;
	};

	// Route each flank independently. One arm starts at the deployment court,
	// the other one cell in, so no single intermediate court gates both arms.
	const int32 WestOuter = Stream.RandRange(0,1);
	const int32 EastOuter = bBraid ? 1-WestOuter : Stream.RandRange(0,1);
	for (int32 Wing = 0; Wing < 2; ++Wing)
	{
		const int32 Y = Wing ? Bottom : Top;
		const int32 Sign = Wing ? 1 : -1;
		const int32 Outward = Wing ? 1 : 3;
		for (int32 Bank = 0; Bank < 2; ++Bank)
		{
			const int32 Start = Bank ? East : West;
			const int32 Inward = Bank ? 2 : 0;
			const int32 Step = Bank ? -1 : 1;
			const bool bOuter = Wing == (Bank ? EastOuter : WestOuter);
			const int32 Bend = bBraid && bOuter ? 2 :
				(bOuter ? Stream.RandRange(1,FMath::Abs(Y-2)) : 0);
			int32 At = Start;
			for (int32 N = 0; N < Bend; ++N)
			{
				Link(At,Outward);
				At += Sign*Side;
			}
			Link(At,Inward);
			At += Step;
			if (bBraid && bOuter)
			{
				// The outside hairpin must survive propagation. A short horizontal
				// socket here would erase it after collapse.
				Closed[Start+Sign*Side] |= 1 << Inward;
				Link(At,Outward^2);
			}
			else
			{
				for (int32 N = Bend; N < FMath::Abs(Y-2); ++N)
				{
					Link(At,Outward);
					At += Sign*Side;
				}
			}
		}
		if (bRift)
		{
			Span(Y*Side+1,Y*Side+3);
			Fixed[Y*Side+1] = Fixed[Y*Side+3] = Wing ? 0 : 2;
		}
		else
		{
			Link(Y*Side+1,0);
			Link(Y*Side+2,0);
		}
	}

	Fixed[West] = Fixed[East] = bNave || bCross ? 1 : 0;
	Air[Center] = !bNave;
	if (bRift)
	{
		Air[7] = Air[17] = !bCross;
		if (bCross)
		{
			// Tie both ends of the perpendicular bridge back to their own banks.
			Link(6,0);
			Link(17,0);
			Link(11,3);
			Link(13,1);
		}
	}
	if (bNave)
	{
		Link(Center,0);
		Link(Center,2);
		Fixed[Center] = 3;
	}
	if (bCross)
	{
		const int32 Upper = Stream.RandRange(0,1)*2;
		Fixed[11] = Fixed[13] = Upper;
		Fixed[7] = Fixed[17] = 2-Upper;
		Span(11,13);
		Span(7,17);
	}
	else if (!bRift)
	{
		const int32 Crest = Stream.RandRange(0,1);
		Fixed[(Crest ? Top : Bottom)*Side+2] = bNave ? 1 : 3;
		Fixed[(Crest ? Bottom : Top)*Side+2] = bNave ? 0 : 1;
	}

	// Each optional court must open towards a strictly closer neighbour of the
	// required circuit. Reciprocal propagation then proves there are no islands.
	int32 Distance[Count];
	for (int32 I = 0; I < Count; ++I)
	{
		Distance[I] = Count;
		for (int32 J = 0; J < Count; ++J)
			if (Required[J]) Distance[I] = FMath::Min(Distance[I],
				FMath::Abs(I%Side-J%Side)+FMath::Abs(I/Side-J/Side));
	}
	FWave Wave;
	for (int32 I = 0; I < Count; ++I)
	{
		int32 Valid = 0, Inward = 0;
		for (int32 D = 0; D < 4; ++D)
		{
			const int32 J = Neighbor(I,D);
			if (J == INDEX_NONE) continue;
			Valid |= 1 << D;
			if (Distance[J] < Distance[I]) Inward |= 1 << D;
		}
		if (!Required[I]) Wave.Domain[I] = Bit(0);
		if (Air[I]) continue;
		Valid &= ~Closed[I];
		for (int32 K = 1; K < Variants; ++K)
		{
			const FTile T = Decode(K);
			if ((T.Ports & ~Valid) || (T.Ports & Required[I]) != Required[I]) continue;
			if (!Required[I] && !(T.Ports & Inward)) continue;
			if (Fixed[I] != INDEX_NONE && Fixed[I] != T.Level) continue;
			Wave.Domain[I] |= Bit(K);
		}
	}
	if (!Wave.Propagate(INDEX_NONE) || !Wave.Collapse(Stream, Out.Backtracks)) return false;
	for (int32 I = 0; I < Count; ++I)
		Out.Courts[I] = Decode(FMath::CountTrailingZeros64(Wave.Domain[I]));

	// One planted refuge, off the axial sightline.
	const int32 GardenRow = Stream.RandRange(0,1) ? Top : Bottom;
	// The long spans have no middle court. Beside the cloister well the
	// middle court is recessed and too shallow for a full planted terrace.
	const bool bSideGarden = bRift || (Out.Layout == ELayout::Cloister && FMath::Abs(GardenRow-2) == 1);
	Out.Garden = GardenRow * Side + (bSideGarden ? 1+2*Stream.RandRange(0,1) : Stream.RandRange(1,3));
	Out.Basin = (GardenRow == Top ? Bottom : Top)*Side + 4 - Out.Garden%Side;
	// Follow any return stairs to the rim. The solid pool lip must never
	// lie across the approach to a hairpin or an optional outer court.
	const int32 Outward = Out.Basin < Center ? 3 : 1;
	while (Out.HasExit(Out.Basin,Outward))
	{
		Out.Basin = Neighbor(Out.Basin,Outward);
		if (Out.Basin == INDEX_NONE) return false;
	}
	FitCourts(Out,Seed);
	return Out.IsValid();
}

const TCHAR* FPlan::RouteName() const
{
	switch (Routes)
	{
	case ERoutes::Braid: return TEXT("Braid");
	case ERoutes::Rift: return TEXT("Rift");
	default: return TEXT("Fork");
	}
}

bool FPlan::HasExit(int32 I, int32 D) const
{
	if (Courts[I].Open(D)) return true;
	const int32 Middle = Neighbor(I,D);
	for (const auto& Edge : Spans)
		if ((Edge.X == I || Edge.Y == I) && (Edge.X+Edge.Y)/2 == Middle) return true;
	return false;
}

bool FPlan::HasRedundantRoute() const
{
	static_assert(Count <= 32);
	if (!Courts[West].Ports || !Courts[East].Ports) return false;
	// Build the actual graph including both decks but never connect their
	// intersection. Run a vertex-removal test even on the two spawn approaches.
	uint32 Adj[Count] = {};
	for (int32 I = 0; I < Count; ++I)
	for (int32 D = 0; D < 4; ++D)
	{
		if (!Courts[I].Open(D)) continue;
		const int32 J = Neighbor(I,D);
		if (J == INDEX_NONE || !Courts[J].Open(D^2)) return false;
		Adj[I] |= 1u << J;
	}
	for (const FIntPoint& Edge : Spans)
	{
		if (Edge.X < 0 || Edge.Y >= Count || Edge.X >= Edge.Y) return false;
		Adj[Edge.X] |= 1u << Edge.Y;
		Adj[Edge.Y] |= 1u << Edge.X;
	}
	for (int32 Skip = 0; Skip < Count; ++Skip)
	{
		if (Skip == West || Skip == East || !Courts[Skip].Ports) continue;
		uint32 Queue = 1u << West, Seen = Queue | (1u << Skip);
		while (Queue && !(Seen & (1u << East)))
		{
			const int32 At = FMath::CountTrailingZeros(Queue);
			Queue &= Queue-1;
			Queue |= Adj[At] & ~Seen;
			Seen |= Adj[At];
		}
		if (!(Seen & (1u << East))) return false;
	}
	return true;
}

int32 FPlan::CompositionScore() const
{
	// Integer ranking avoids platform-dependent tie breaks. Keep the well open,
	// balance deployment exits and favour large/small changes along each route.
	int32 Occupied = 0, Repetition = 0, Leaves = 0, HeightMask = 0, Transitions = 0;
	for (int32 I = 0; I < Count; ++I)
	{
		const FTile& T = Courts[I];
		if (!T.Ports) continue;
		++Occupied;
		HeightMask |= 1 << T.Level;
		if (I != West && I != East && FMath::CountBits(uint32(T.Ports)) == 1) ++Leaves;
		for (int32 D : {0,1})
		{
			if (!T.Open(D)) continue;
			const int32 J = Neighbor(I,D);
			const int32 Delta = FMath::Abs(Footprints[I].Area()-Footprints[J].Area());
			Repetition += Delta < 95000 && T.Level == Courts[J].Level;
			Transitions += Delta > 380000;
		}
	}
	for (const FIntPoint& Edge : Spans)
	{
		// A single local port plus a long bridge is a through route.
		for (int32 I : {Edge.X,Edge.Y})
			if (FMath::CountBits(uint32(Courts[I].Ports)) == 1) --Leaves;
		const int32 Delta = FMath::Abs(Footprints[Edge.X].Area()-Footprints[Edge.Y].Area());
		Repetition += Delta < 95000;
		Transitions += Delta > 380000;
	}
	const int32 Left = FMath::CountBits(uint32(Courts[West].Ports));
	const int32 Right = FMath::CountBits(uint32(Courts[East].Ports));
	const int32 Target = Routes == ERoutes::Rift ? 15 : Routes == ERoutes::Braid ? 20 :
		(Layout == ELayout::Cloister ? 18 : (Layout == ELayout::Nave ? 16 : 14));
	const int32 Relief = FMath::CountBits(uint32(HeightMask));
	const int32 Separation = FMath::Abs(Garden%Side-Sundial%Side)+FMath::Abs(Garden/Side-Sundial/Side);
	return 100 + Relief*4 + FMath::Min(8,Transitions)*2 + FMath::Min(3,Separation)*3
		- 6*FMath::Abs(Occupied-Target) - 3*Repetition - 3*Leaves
		- 7*FMath::Abs(Left-Right) - (FMath::Min(Left,Right) == 1 ? 9 : 0);
}

bool Solve(int32 Seed, FPlan& Out)
{
	Out = FPlan{};
	int32 Best = MIN_int32;
	for (int32 K = 0; K < CandidateCount; ++K)
	{
		FPlan Trial;
		if (!SolveCandidate(Seed,K,Trial)) continue;
		const int32 Score = Trial.CompositionScore();
		if (Score > Best)
		{
			Out = Trial;
			Best = Score;
		}
	}
	return Out.Candidate != INDEX_NONE;
}

bool FPlan::IsValid() const
{
	if (Garden < 0 || Garden >= Count || !Courts[Garden].Ports ||
		!Courts[West].Ports || !Courts[East].Ports || Courts[West].Level != Courts[East].Level)
		return false;
	if ((Layout == ELayout::Nave) != (Courts[Center].Ports != 0)) return false;
	if (Basin < 0 || Basin >= Count || !Courts[Basin].Ports || Garden == Basin ||
		Sundial < 0 || Sundial >= Count || !Courts[Sundial].Ports) return false;
	if (HasExit(Basin,Basin < Center ? 3 : 1)) return false;
	if (Footprints[Garden].Area() < 3*FMath::Square(2*MinReach)) return false;
	if (Layout == ELayout::Crossing &&
		(Courts[11].Level != Courts[13].Level || Courts[7].Level != Courts[17].Level ||
		 FMath::Abs(Courts[11].Level-Courts[7].Level) != 2)) return false;

	if (Spans.Num() != (Routes == ERoutes::Rift ? 2 : 0) + (Layout == ELayout::Crossing ? 2 : 0)) return false;
	if (Routes == ERoutes::Rift && (!Spans.Contains(FIntPoint(1,3)) || !Spans.Contains(FIntPoint(21,23)))) return false;
	if (Layout == ELayout::Crossing && (!Spans.Contains(FIntPoint(11,13)) || !Spans.Contains(FIntPoint(7,17)))) return false;
	for (const FIntPoint& Edge : Spans)
	{
		const int32 A = Edge.X, B = Edge.Y;
		if (A < 0 || B >= Count || !((B-A == 2 && A/Side == B/Side) || B-A == Side*2)) return false;
		if (!Courts[A].Ports || !Courts[B].Ports || Courts[A].Level != Courts[B].Level ||
			Courts[(A+B)/2].Ports) return false;
	}

	uint64 Seen = Bit(West), Queue = Seen;
	while (Queue)
	{
		const int32 I = FMath::CountTrailingZeros64(Queue);
		Queue &= Queue-1;
		for (const FIntPoint& Edge : Spans)
		{
			if (I != Edge.X && I != Edge.Y) continue;
			const int32 J = I == Edge.X ? Edge.Y : Edge.X;
			if (!(Seen & Bit(J))) Queue |= Bit(J);
			Seen |= Bit(J);
		}
		for (int32 D = 0; D < 4; ++D)
		{
			const auto& F = Footprints[I];
			if (F.Reach[D] < MinReach || F.Reach[D] > 640 || F.Mouth(D) < MinReach*2) return false;
			if (!Courts[I].Open(D)) continue;
			const int32 J = Neighbor(I,D);
			if (J == INDEX_NONE || !Courts[J].Open(D^2) ||
				FMath::Abs(Courts[I].Level-Courts[J].Level) > 1) return false;
			const int32 Gap = Pitch-F.Reach[D]-Footprints[J].Reach[D^2];
			if (Gap < (Courts[I].Level == Courts[J].Level ? 260 : MinFlight)) return false;
			if (!(Seen & Bit(J))) Queue |= Bit(J);
			Seen |= Bit(J);
		}
	}
	for (int32 I = 0; I < Count; ++I)
		if (Courts[I].Ports && !(Seen & Bit(I))) return false;
	return HasRedundantRoute();
}
}
