// Copyright Epic Games, Inc. All Rights Reserved.
#include "Legacy/WFC/Temple/TempleVista.h"

namespace ER::Temple
{
FVista::FVista(int32 Seed, ELayout Layout)
{
	FRandomStream Rng(Seed ^ 0x58AC3E1);
	const FVector Origin(3800,3800,0);
	const float Skew = Rng.FRandRange(-8,8);
	// In the Home view the nave sits on the main diagonal. Set the secondary
	// silhouette off to one side, leaving the opposite side open to the abyss.
	const bool bMirror = Rng.FRand() < .5f;
	const FQuat Quarter = FRotator(0,bMirror ? 90 : 0,0).Quaternion();
	auto Block = [&](TArray<FTransform>& Group, FVector P, FVector Size, FQuat Q = FQuat::Identity)
	{
		Group.Emplace(Q,Origin+P,Size*.01);
	};
	const FVector Focus = bMirror ? FVector(8900,3200,0) : FVector(8900,-3200,0);
	const FQuat Twist = FRotator(0,bMirror ? -27 : 27,0).Quaternion();
	auto Place = [&](TArray<FTransform>& Group, FVector P, FVector Size, FQuat Q = FQuat::Identity)
	{
		Block(Group,Quarter.RotateVector(Focus+Twist.RotateVector(P)),Size,Quarter*Twist*Q);
	};

	// Parallax in the negative spaces. Build a drowned colonnade, not a second
	// walkable board. Its highest lintel stays 23 m below the lowest route.
	for (int32 SideSign : {-1,1})
	{
		const float Z = Rng.FRandRange(-3700,-2650);
		const FQuat R = FRotator(0,SideSign*27,0).Quaternion();
		const FVector Lintel(0,SideSign*1700.,Z);
		Block(Ink,Lintel,{10500,490,360},R);
		Block(Limestone,Lintel+FVector(0,0,220),{10500,550,80},R);
		for (int32 Step = -4; Step <= 4; ++Step)
			Block(Ink,Lintel+R.RotateVector({Step*1200.,0,-3200}),{410,625,6240},R);
	}
	// Distant groups, with open sectors near the camera. Unequal spacings keep
	// the skyline from looking like an evenly sampled ring of towers.
	for (int32 Cluster = 0; Cluster < 6; ++Cluster)
	{
		const FQuat R = FRotator(0,-64+Cluster*42+Rng.FRandRange(-6,6),0).Quaternion();
		const float Radius = Rng.FRandRange(15700,21300);
		const int32 Blades = Rng.RandRange(2,5);
		const float Peak = Rng.FRandRange(5100,11300);
		for (int32 J = 0; J < Blades; ++J)
		{
			const float Top = Peak-1140*J;
			const FVector Base(Radius+J*380,J*1210.,Top-10200);
			Block(J == 0 ? Ink : Limestone,R.RotateVector(Base),{2050,970,20400},R);
			Block(Ink,R.RotateVector(Base+FVector(-1030,0,0)),{38,76,19900},R);
		}
	}

	switch (Layout)
	{
	case ELayout::Cloister:
	{
		// Eclipse. Two concentric interrupted rings, seen edge-on between side
		// walls at play height. Only the inner bevel catches the spectrum.
		SunAngle = FRotator(-28, -42+Skew, 0);
		SunColor = FLinearColor(.88f,.92f,1.f);
		SunIntensity = 3.7f;
		Dispersion = .95f;
		constexpr int32 Segments = 84;
		const FVector Hub(0,0,340);
		for (int32 K = 0; K < Segments; ++K)
		{
			const FQuat Q(FVector::ForwardVector,K*2.*PI/Segments);
			const FVector Ray = Q.RotateVector(FVector::UpVector);
			if (K < 57 || K > 62)
				Place(Ink,Hub+Ray*2370,{740,178,410},Q);
			if ((K+12)%28 > 1)
				Place(Limestone,Hub+Ray*2680,{325,198,135},Q);
			if (K < 15 || K > 72)
				Place(Spectrum,Hub+Ray*2150,{368,163,35},Q);
		}
		Place(Suspended,Hub,{795,795,795},FRotator(35,45,0).Quaternion());
		for (int32 J : {-1,1})
			Place(Ink,{0,J*1230.,-4680},{640,330,5200});
		break;
	}
	case ELayout::Nave:
	{
		// Inverted ziggurat. A wedge of air separates the downward spire from
		// the matching plinth. The stepped rails remain entirely off the board.
		SunAngle = FRotator(-49, -19+Skew, 0);
		SunColor = FLinearColor(1.f,.977f,.94f);
		SunIntensity = 4.4f;
		Dispersion = .73f;
		for (int32 K = 0; K < 9; ++K)
		{
			const float W = 3810-K*352;
			Place(K%3 == 1 ? Ink : Limestone,{0,0,3540.-K*272},{W,W,258});
			Place(Ink,{0,0,-4480.+K*297},{W*.82,W*.82,287});
		}
		for (int32 J = -3; J <= 3; ++J)
		{
			const float H = 2110-FMath::Abs(J)*280;
			Place(Ink,{0,J*426.,3669+H*.5},{1840,298,H});
		}
		Place(Suspended,{0,0,240},{456,456,1580},FQuat(FVector::UpVector,PI*.25));
		Place(Spectrum,{0,0,-1090},{24,24,764});
		break;
	}
	case ELayout::Crossing:
	{
		// A stair folds through three gravity directions around a missing room.
		SunAngle = FRotator(-34, -61+Skew, 0);
		SunColor = FLinearColor(.98f,.985f,1.f);
		SunIntensity = 4.1f;
		Dispersion = .86f;
		for (int32 Run = 0; Run < 3; ++Run)
		{
			const FQuat Q(FVector::ForwardVector,Run*PI*.5);
			for (int32 K = 0; K < 25; ++K)
			{
				const FVector P(0,-1710.+K*137,860.+K*65);
				Place(Limestone,Q.RotateVector(P),{898,138,290},Q);
				Place(Ink,Q.RotateVector(P-FVector(0,0,285)),{712,138,290},Q);
			}
			Place(Ink,Q.RotateVector({0,1790,1670}),{1040,365,1680},Q);
		}
		Place(Suspended,{0,0,0},{816,816,816},FRotator(35,45,0).Quaternion());
		Place(Spectrum,{-633,0,0},{18,870,18});
		break;
	}
	}

	// Large, legible pieces of broken masonry collect on a single spiral.
	// Motion comes from the material so the generator needs no per-frame tick.
	const int32 Fragments = Rng.RandRange(13,21);
	for (int32 K = 0; K < Fragments; ++K)
	{
		const float T = float(K)/(Fragments-1);
		const float A = 3.5f*PI*T;
		const float W = Rng.FRandRange(86,244);
		const float Radius = 1200+T*1020;
		const FRotator Rotation(K*13, K*47, K*7);
		Place(Suspended,{-1390+FMath::Cos(A)*690,Radius*FMath::Sin(A),T*4040-2360},
			{W,W*.61,W*1.34},Rotation.Quaternion());
	}
}
}
