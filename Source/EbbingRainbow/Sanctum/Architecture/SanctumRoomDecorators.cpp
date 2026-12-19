#include "Sanctum/Architecture/SanctumRoomRegistry.h"
#include "Sanctum/SanctumMuralPool.h"

#include "Core/ERLog.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace ER::Sanctum
{
FPosterWall SelectPosterWall(const FFloor& Floor)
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

void DecorateObliqueSpires(FSanctumBuilder& B, FRoomBuildContext& Ctx)
{
	const FRoom& R = Ctx.Room;
	if (R.Height < 2200) return;

	FRandomStream SpireRng(R.DetailSeed ^ 0x9B3C17);
	const double A = R.Half, H = R.Height;
	const bool bEclipseWall = (R.Hall == EHall::Hollow || R.Hall == EHall::Gate);
	const double MinTipZ = (R.Hall == EHall::Towers || R.Hall == EHall::Abbey || R.Hall == EHall::Archive || R.Hall == EHall::Hollow)
		? 1420.0 : 1120.0;

	auto PickSafeWallSide = [&](int32 Side) -> int32
	{
		for (int32 Attempt = 0; Attempt < 4; ++Attempt)
		{
			const int32 Candidate = (Side + Attempt) % 4;
			if (bEclipseWall && Candidate == 0) continue;
			if (Candidate == Ctx.PosterLocalSide) continue;
			return Candidate;
		}
		return Side;
	};

	auto PlaceSpire = [&](FVector Anchor, FVector Dir, double Length, double WidthScale, bool bWarmTip, double Spin)
	{
		Dir = Dir.GetSafeNormal();
		const FVector Tip = Anchor + Dir * Length;
		if (Tip.Z < MinTipZ || Tip.Z > H - 100.0) return;
		if (bEclipseWall && Tip.X > A - 1150.0) return;
		if (R.Hall == EHall::Towers && Tip.Size2D() < 920.0) return;
		const FQuat Rot = FRotationMatrix::MakeFromZ(-Dir).ToQuat() * FQuat(FVector::UpVector, Spin);
		B.Parts[Tower].Emplace(B.Basis * Rot, B.World(Anchor), FVector(WidthScale, WidthScale, Length / 2100.0));
		B.Parts[Tetra].Emplace(B.Basis * Rot, B.World(Tip + Dir * (58.0 * WidthScale)), FVector(WidthScale * 1.25));
		B.OrientedBox(bWarmTip ? Amber : Ice, Tip + Dir * (14.0 * WidthScale), FVector(22.0, 22.0, 34.0) * WidthScale, Rot);
	};

	const bool bSpawnColossal = (H >= 3800) || (H >= 2600 && SpireRng.FRand() < 0.45f);
	if (bSpawnColossal)
	{
		const int32 Sx = bEclipseWall ? -1 : (SpireRng.RandRange(0, 1) ? 1 : -1);
		const int32 Sy = SpireRng.RandRange(0, 1) ? 1 : -1;
		const bool bTopEdge = SpireRng.RandRange(0, 1) != 0;
		FVector Anchor;
		if (bTopEdge)
		{
			const int32 Side = PickSafeWallSide(bEclipseWall ? SpireRng.RandRange(1, 3) : SpireRng.RandRange(0, 3));
			const double Yaw = Side * 90.0;
			const FVector Inward = FRotator(0, Yaw + 180.0, 0).Vector();
			const FVector Tangent = FRotator(0, Yaw + 90.0, 0).Vector();
			Anchor = (-Inward) * (A - 20.0) + Tangent * SpireRng.FRandRange(-float(A * 0.62), float(A * 0.62)) + FVector(0, 0, H - 20.0);
		}
		else
		{
			Anchor = FVector(Sx * (A - 20.0), Sy * (A - 20.0), SpireRng.FRandRange(float(H * 0.58), float(H - 140.0)));
		}
		const FVector ToCenter = FVector(-Anchor.X, -Anchor.Y, 0.0).GetSafeNormal();
		const FVector SideVec = FVector(-ToCenter.Y, ToCenter.X, 0.0);
		const double Pull = SpireRng.FRandRange(1800.f, float(A * 0.92));
		FVector Tip = FVector(Anchor.X, Anchor.Y, 0.0) + ToCenter * Pull + SideVec * SpireRng.FRandRange(-850.f, 850.f);
		Tip.Z = SpireRng.FRandRange(FMath::Max(float(MinTipZ + 220.0), float(H * 0.42)), float(H * 0.68));
		if (bEclipseWall && Tip.X > A - 1250.0) Tip.X = A - 1350.0;
		if (R.Hall == EHall::Towers && Tip.Size2D() < 1050.0) Tip = Tip.GetSafeNormal2D() * 1150.0 + FVector(0, 0, Tip.Z);
		const double MegaW = SpireRng.FRandRange(2.60f, 4.00f);
		PlaceSpire(Anchor, Tip - Anchor, (Tip - Anchor).Size(), MegaW, SpireRng.RandRange(0, 1) == 0, SpireRng.FRandRange(0.f, 360.f));
	}

	const int32 MajorCount = SpireRng.RandRange(1, 2);
	for (int32 J = 0; J < MajorCount; ++J)
	{
		const int32 Side = PickSafeWallSide(bEclipseWall ? SpireRng.RandRange(1, 3) : SpireRng.RandRange(0, 3));
		const double Yaw = Side * 90.0;
		const FVector Inward = FRotator(0, Yaw + 180.0, 0).Vector();
		const FVector Tangent = FRotator(0, Yaw + 90.0, 0).Vector();
		const bool bEdge = (J % 2 == 0);
		const FVector Anchor = bEdge
			? (-Inward) * (A - 20.0) + Tangent * SpireRng.FRandRange(-float(A * 0.72), float(A * 0.72)) + FVector(0, 0, H - 20.0)
			: (-Inward) * (A - 25.0) + Tangent * SpireRng.FRandRange(-float(A * 0.70), float(A * 0.70)) + FVector(0, 0, SpireRng.FRandRange(float(H * 0.44), float(H - 320.0)));
		const double Sway = SpireRng.FRandRange(-24.f, 24.f);
		const double SpirePitch = bEdge ? -SpireRng.FRandRange(30.f, 52.f) : SpireRng.FRandRange(-26.f, 8.f);
		const FVector Dir = FRotator(SpirePitch, Yaw + 180.0 + Sway, 0).Vector();
		PlaceSpire(Anchor, Dir, SpireRng.FRandRange(1650.f, 3100.f), SpireRng.FRandRange(1.45f, 2.35f),
			SpireRng.RandRange(0, 2) == 0, SpireRng.FRandRange(0.f, 360.f));
	}

	const int32 MinorCount = SpireRng.RandRange(4, 8);
	for (int32 J = 0; J < MinorCount; ++J)
	{
		const int32 Mode = J % 3;
		if (Mode == 0)
		{
			const int32 Side = PickSafeWallSide(bEclipseWall ? SpireRng.RandRange(1, 3) : SpireRng.RandRange(0, 3));
			const double Yaw = Side * 90.0;
			const FVector Inward = FRotator(0, Yaw + 180.0, 0).Vector();
			const FVector Tangent = FRotator(0, Yaw + 90.0, 0).Vector();
			const double Along = SpireRng.FRandRange(-float(A * 0.75), float(A * 0.75));
			const double AnchorZ = SpireRng.FRandRange(FMath::Max(1250.0f, float(H * 0.30)), float(H - 420.0));
			const FVector Anchor = (-Inward) * (A - 30.0) + Tangent * Along + FVector(0, 0, AnchorZ);
			const double Sway = SpireRng.FRandRange(-25.f, 25.f);
			const double SpirePitch = SpireRng.FRandRange(-24.f, 14.f);
			const FVector Dir = FRotator(SpirePitch, Yaw + 180.0 + Sway, 0).Vector();
			PlaceSpire(Anchor, Dir, SpireRng.FRandRange(750.f, 1750.f), SpireRng.FRandRange(0.35f, 0.92f),
				SpireRng.RandRange(0, 2) == 0, SpireRng.FRandRange(0.f, 360.f));
		}
		else if (Mode == 1)
		{
			const int32 Side = PickSafeWallSide(bEclipseWall ? SpireRng.RandRange(1, 3) : SpireRng.RandRange(0, 3));
			const double Yaw = Side * 90.0;
			const FVector Inward = FRotator(0, Yaw + 180.0, 0).Vector();
			const FVector Tangent = FRotator(0, Yaw + 90.0, 0).Vector();
			const double Along = SpireRng.FRandRange(-float(A * 0.75), float(A * 0.75));
			const FVector Anchor = (-Inward) * (A - 20.0) + Tangent * Along + FVector(0, 0, H - 20.0);
			const double Sway = SpireRng.FRandRange(-22.f, 22.f);
			const double SpirePitch = -SpireRng.FRandRange(34.f, 58.f);
			const FVector Dir = FRotator(SpirePitch, Yaw + 180.0 + Sway, 0).Vector();
			PlaceSpire(Anchor, Dir, SpireRng.FRandRange(1050.f, 1950.f), SpireRng.FRandRange(0.40f, 0.95f),
				SpireRng.RandRange(0, 2) == 0, SpireRng.FRandRange(0.f, 360.f));
		}
		else
		{
			const int32 Sx = bEclipseWall ? -1 : (SpireRng.RandRange(0, 1) ? 1 : -1);
			const int32 Sy = SpireRng.RandRange(0, 1) ? 1 : -1;
			const double AnchorZ = SpireRng.FRandRange(float(H * 0.42), float(H - 220.0));
			const FVector Anchor(Sx * (A - 25.0), Sy * (A - 25.0), AnchorZ);
			const double DownBias = SpireRng.FRandRange(0.25f, 0.85f);
			const FVector Dir = FVector(-Sx * SpireRng.FRandRange(0.75f, 1.15f), -Sy * SpireRng.FRandRange(0.75f, 1.15f), -DownBias);
			PlaceSpire(Anchor, Dir, SpireRng.FRandRange(1150.f, 1950.f), SpireRng.FRandRange(0.42f, 0.95f),
				SpireRng.RandRange(0, 2) == 0, SpireRng.FRandRange(0.f, 360.f));
		}
	}
}

void DecorateRuinedMegastructures(FSanctumBuilder& B, FRoomBuildContext& Ctx)
{
	const FRoom& R = Ctx.Room;
	if (R.Hall == EHall::Arrival) return;
	const FInterior& Interior = Ctx.Interior;
	const FRoomAssembly& Assembly = Ctx.Assembly;
	FRandomStream RuinRng(R.DetailSeed ^ 0xD47A29);
	const double A = R.Half, H = R.Height;
	const bool bEclipseWall = (R.Hall == EHall::Hollow || R.Hall == EHall::Gate);

	if (H >= 2600)
	{
		const int32 GirderCount = RuinRng.RandRange(3, 5);
		for (int32 J = 0; J < GirderCount; ++J)
		{
			const int32 Sx = bEclipseWall ? -1 : (RuinRng.RandRange(0, 1) ? 1 : -1);
			const int32 Sy = RuinRng.RandRange(0, 1) ? 1 : -1;
			const bool bFlip = RuinRng.RandRange(0, 1) != 0;
			const double SpanA = RuinRng.FRandRange(float(A * 0.22), float(A * 0.85));
			const double SpanB = RuinRng.FRandRange(float(A * 0.25), float(A * 0.88));
			const FVector P0 = bFlip
				? FVector(Sx * (A - 40.0), Sy * (A - SpanA), RuinRng.FRandRange(float(H * 0.36), float(H * 0.64)))
				: FVector(Sx * (A - SpanA), Sy * (A - 40.0), RuinRng.FRandRange(float(H * 0.36), float(H * 0.64)));
			const FVector P1 = bFlip
				? FVector(Sx * (A - SpanB), Sy * (A - 40.0), RuinRng.FRandRange(float(H - 180.0), float(H - 60.0)))
				: FVector(Sx * (A - 40.0), Sy * (A - SpanB), RuinRng.FRandRange(float(H - 180.0), float(H - 60.0)));
			if (bEclipseWall && FMath::Max(P0.X, P1.X) > A - 1100.0) continue;
			const FVector Mid = (P0 + P1) * 0.5;
			const FVector Dir = (P1 - P0).GetSafeNormal();
			const double Length = (P1 - P0).Size();
			const FQuat Rot = Dir.Rotation().Quaternion();
			B.OrientedBox(Ink, Mid, {Length, 290.0, 380.0}, Rot);
			B.OrientedBox(Guard, Mid, {Length, 290.0, 380.0}, Rot);
			B.OrientedBox(Porcelain, Mid + Rot.RotateVector({0, 160, 0}), {Length * 0.94, 62.0, 260.0}, Rot);
			B.OrientedBox(Metal, Mid + Rot.RotateVector({0, -150, -172}), {Length * 0.96, 28.0, 26.0}, Rot);
			if (J % 2 == 1)
			{
				B.OrientedBox(RuinRng.RandRange(0, 1) ? Ice : Lamp, Mid + Rot.RotateVector({0, -152, 40}), {Length * 0.42, 14.0, 22.0}, Rot);
			}
			else
			{
				const FVector StrutEnd(Mid.X - Sx * 620.0, Mid.Y - Sy * 620.0, H - 50.0);
				const FVector SMid = (Mid + StrutEnd) * 0.5;
				const FQuat SRot = (StrutEnd - Mid).Rotation().Quaternion();
				const double SLen = (StrutEnd - Mid).Size();
				B.OrientedBox(Ink, SMid, {SLen, 175.0, 230.0}, SRot);
				B.OrientedBox(Metal, SMid + SRot.RotateVector({0, 94, 0}), {SLen * 0.92, 24.0, 24.0}, SRot);
			}
		}
	}

	if (R.Hall == EHall::Theatre || R.Hall == EHall::Reservoir || R.Hall == EHall::Archive) return;

	const FVector ChapelLoc = SideChapel(R, Assembly.Side);
	const FTowerGallery Gallery = R.Hall == EHall::Towers ? PlanTowerGallery(R) : FTowerGallery{};
	const FVector TowerFoot = R.Hall == EHall::Towers
		? FRotator(0, Gallery.Yaw, 0).RotateVector(FVector(2610.0, 385.0 * Gallery.Hand, 0.0))
		: FVector::ZeroVector;

	TArray<FIntPoint, TInlineAllocator<4>> Corners;
	for (int32 Sx : {-1, 1})
	{
		for (int32 Sy : {-1, 1})
		{
			if (bEclipseWall && Sx > 0) continue;
			if (R.Hall == EHall::Hollow && Sx < 0 && Sy > 0) continue;
			if (R.Hall == EHall::Garden && Sy == Assembly.Side) continue;
			const FVector Corner(Sx * (A - 860.0), Sy * (A - 860.0), 0.0);
			if (FVector::Dist2D(Corner, ChapelLoc) < 1050.0) continue;
			if (R.Hall == EHall::Towers && Gallery.HasStair() && FVector::Dist2D(Corner, TowerFoot) < 1250.0) continue;
			if (R.Hall == EHall::Abbey)
			{
				double GX = Corner.X;
				switch ((Interior.GallerySide % 4 + 4) % 4)
				{
				case 0: GX = Corner.X; break;
				case 1: GX = Corner.Y; break;
				case 2: GX = -Corner.X; break;
				default: GX = -Corner.Y; break;
				}
				if (GX > 800.0) continue;
			}
			Corners.Add(FIntPoint(Sx, Sy));
		}
	}
	if (Corners.IsEmpty()) return;

	for (int32 I = Corners.Num() - 1; I > 0; --I)
	{
		const int32 K = RuinRng.RandRange(0, I);
		Corners.Swap(I, K);
	}

	auto ScatterRubble = [&](FVector Base, int32 Count)
	{
		for (int32 K = 0; K < Count; ++K)
		{
			const double Ang = RuinRng.FRandRange(0.f, float(2.0 * PI));
			const double Rad = RuinRng.FRandRange(150.f, 760.f);
			const FVector P = Base + FVector(Rad * FMath::Cos(Ang), Rad * FMath::Sin(Ang), RuinRng.FRandRange(-28.f, 36.f));
			const FQuat Q = FRotator(RuinRng.FRandRange(-42.f, 42.f), RuinRng.FRandRange(0.f, 360.f), RuinRng.FRandRange(-42.f, 42.f)).Quaternion();
			const EFinish MatId = (K % 3 == 0) ? Porcelain : Ink;
			const double Sx = RuinRng.FRandRange(110.f, 380.f);
			const double Sy = RuinRng.FRandRange(80.f, 260.f);
			const double Sz = RuinRng.FRandRange(55.f, 180.f);
			B.OrientedBox(MatId, P, {Sx, Sy, Sz}, Q);
			if (Sx >= 180.0 || Sz >= 85.0)
			{
				B.OrientedBox(Guard, P, {Sx, Sy, Sz}, Q);
			}
			if (K % 3 == 1)
			{
				B.Parts[Tetra].Emplace(B.Basis * Q, B.World(P + FVector(0, 0, 42.0)), FVector(RuinRng.FRandRange(0.65f, 1.85f)));
			}
		}
	};

	const int32 PortalCorners = FMath::Min(Corners.Num(), RuinRng.RandRange(1, 2));
	for (int32 CIdx = 0; CIdx < PortalCorners; ++CIdx)
	{
		const int32 Sx = Corners[CIdx].X, Sy = Corners[CIdx].Y;
		const FVector Anchor(Sx * (A - 860.0), Sy * (A - 860.0), 0.0);
		const double CornerYaw = FVector(-Sx, -Sy, 0.0).Rotation().Yaw;
		const FQuat TiltRot = FRotator(RuinRng.FRandRange(30.f, 60.f), CornerYaw + RuinRng.FRandRange(-28.f, 28.f), RuinRng.FRandRange(-22.f, 22.f)).Quaternion();

		if (CIdx % 2 == 0)
		{
			const double PScale = RuinRng.FRandRange(1.50f, 1.85f);
			const FVector Pivot = Anchor + FVector(0, 0, 75.0);
			for (int32 S : {-1, 1})
			{
				const FVector JambCenter = Pivot + TiltRot.RotateVector(FVector(0.0, S * 270.0, 280.0) * PScale);
				const FVector JambSize = FVector(110.0, 125.0, 560.0) * PScale;
				B.OrientedBox(Ink, JambCenter, JambSize, TiltRot);
				B.OrientedBox(Guard, JambCenter, JambSize, TiltRot);
				B.OrientedBox(Porcelain, Pivot + TiltRot.RotateVector(FVector(-38.0, S * 300.0, 270.0) * PScale), FVector(36.0, 145.0, 540.0) * PScale, TiltRot);
				B.OrientedBox(Metal, Pivot + TiltRot.RotateVector(FVector(-58.0, S * 225.0, 260.0) * PScale), FVector(10.0, 10.0, 490.0) * PScale, TiltRot);
			}
			const FVector LintelCenter = Pivot + TiltRot.RotateVector(FVector(0.0, 0.0, 550.0) * PScale);
			const FVector LintelSize = FVector(128.0, 680.0, 115.0) * PScale;
			B.OrientedBox(Ink, LintelCenter, LintelSize, TiltRot);
			B.OrientedBox(Guard, LintelCenter, LintelSize, TiltRot);
			B.OrientedBox(Porcelain, Pivot + TiltRot.RotateVector(FVector(-42.0, 0.0, 605.0) * PScale), FVector(64.0, 740.0, 32.0) * PScale, TiltRot);
			B.OrientedBox(RuinRng.RandRange(0, 1) ? Ice : Lamp, Pivot + TiltRot.RotateVector(FVector(-66.0, 0.0, 495.0) * PScale), FVector(10.0, 510.0, 12.0) * PScale, TiltRot);
		}
		else
		{
			const double ArchScale = RuinRng.FRandRange(1.45f, 2.05f);
			B.Parts[Rib].Emplace(B.Basis * TiltRot, B.World(Anchor + FVector(0, 0, -70.0)), FVector(ArchScale));
			for (int32 S : {-1, 1})
			{
				B.OrientedBox(Guard, Anchor + TiltRot.RotateVector(FVector(0.0, S * 295.0 * ArchScale, 280.0 * ArchScale)),
					FVector(110.0, 110.0, 560.0) * ArchScale, TiltRot);
			}
			const FQuat CapRot = TiltRot * FRotator(18.f, 24.f, -14.f).Quaternion();
			const FVector CapCenter = Anchor + TiltRot.RotateVector({0, 0, 580.0 * ArchScale});
			B.OrientedBox(Ink, CapCenter, {260.0, 460.0, 230.0}, CapRot);
			B.OrientedBox(Guard, CapCenter, {260.0, 460.0, 230.0}, CapRot);
			B.OrientedBox(Porcelain, Anchor + TiltRot.RotateVector({-60.0, 0, 610.0 * ArchScale}), {130.0, 510.0, 68.0}, CapRot);
		}
		ScatterRubble(Anchor, RuinRng.RandRange(8, 12));
	}
	if (Corners.Num() > PortalCorners)
	{
		const int32 Sx = Corners[PortalCorners].X, Sy = Corners[PortalCorners].Y;
		ScatterRubble(FVector(Sx * (A - 840.0), Sy * (A - 840.0), 0.0), RuinRng.RandRange(8, 11));
	}
}

void DecorateFloatingMonolith(FSanctumBuilder& B, FRoomBuildContext& Ctx)
{
	const FRoom& R = Ctx.Room;
	FVector Pos = FVector::ZeroVector;
	double Scale = 21.0, FloorZ = 0.0;
	bool bShrinePad = false, bWarm = false;
	FRandomStream MonoRng(R.DetailSeed ^ 0x7E74A1);

	if (R.Hall == EHall::Theatre)
	{
		Pos = FVector(0, 0, 1660);
		Scale = MonoRng.FRandRange(20.0f, 23.6f);
		bShrinePad = true;
	}
	else if (R.Hall == EHall::Archive)
	{
		Pos = FVector(0, 0, 2460);
		Scale = MonoRng.FRandRange(18.5f, 21.8f);
		bShrinePad = true;
	}
	else if (R.Hall == EHall::Crypt)
	{
		Pos = FVector(0, 0, 1840);
		Scale = MonoRng.FRandRange(17.5f, 20.5f);
		FloorZ = -480.0;
		bShrinePad = true;
	}
	else if (R.Hall == EHall::Hollow)
	{
		Pos = FVector(-320, 0, 3550);
		Scale = MonoRng.FRandRange(26.0f, 30.4f);
	}
	else if (R.Hall == EHall::Gate)
	{
		Pos = FVector(-380, 0, 2380);
		Scale = MonoRng.FRandRange(19.0f, 22.4f);
		bShrinePad = true;
		bWarm = true;
	}
	else return;

	const double LocalYaw = MonoRng.FRandRange(0.f, 360.f);
	FMonolithSpawn Spawn;
	Spawn.WorldPos = B.World(Pos);
	Spawn.WorldYaw = (B.Basis * FRotator(0, LocalYaw, 0).Quaternion()).Rotator().Yaw;
	Spawn.Scale = Scale;
	Spawn.BobAmp = float(Scale) * 2.4f;
	Spawn.BobSpeed = MonoRng.FRandRange(0.62f, 0.84f);
	Spawn.YawSpeed = (MonoRng.RandRange(0, 1) ? 1.f : -1.f) * MonoRng.FRandRange(3.2f, 5.2f);
	Spawn.TiltAmp = MonoRng.FRandRange(1.4f, 2.2f);
	Spawn.Phase = MonoRng.FRandRange(0.f, float(2.0 * PI));

	for (int32 J = 0; J < 6; ++J)
	{
		const double Ang = J * (2.0 * PI / 6.0) + MonoRng.FRandRange(-0.22f, 0.22f);
		const double LocalRad = MonoRng.FRandRange(68.f, 92.f);
		const double LocalZ = MonoRng.FRandRange(18.f, 36.f);
		const FQuat OrbitTilt = FRotator(MonoRng.FRandRange(-28.f, 28.f), MonoRng.FRandRange(0.f, 360.f), MonoRng.FRandRange(-28.f, 28.f)).Quaternion();
		const double RelScale = MonoRng.FRandRange(0.04f, 0.085f);
		Spawn.SatelliteLocalTransforms.Emplace(OrbitTilt, FVector(LocalRad * FMath::Cos(Ang), LocalRad * FMath::Sin(Ang), LocalZ), FVector(RelScale));
	}
	B.MonolithSpawns.Add(MoveTemp(Spawn));

	if (bShrinePad)
	{
		B.Box(Lamp, Pos.X, Pos.Y, FloorZ + 1.5, 540, 540, 3);
		B.Box(Ink, Pos.X, Pos.Y, FloorZ + 0.8, 596, 596, 1.6);
		for (int32 S : {-1, 1})
		{
			B.Box(Metal, Pos.X, Pos.Y + S * 284, FloorZ + 1.2, 580, 8, 2.4);
			B.Box(Metal, Pos.X + S * 284, Pos.Y, FloorZ + 1.2, 8, 580, 2.4);
		}
		if (R.Hall != EHall::Crypt)
		{
			for (int32 K = 0; K < 4; ++K)
			{
				const double Deg = 45.0 + K * 90.0;
				const double RadAngle = FMath::DegreesToRadians(Deg);
				const FVector BenchPos(Pos.X + 780.0 * FMath::Cos(RadAngle), Pos.Y + 780.0 * FMath::Sin(RadAngle), FloorZ + 27.0);
				const FQuat BenchRot = FRotator(0, Deg + 90.0, 0).Quaternion();
				B.OrientedBox(Porcelain, BenchPos, {320.0, 110.0, 54.0}, BenchRot);
				B.OrientedBox(Ink, BenchPos + FVector(0, 0, 27.8), {296.0, 86.0, 1.6}, BenchRot);
			}
		}
	}

	B.Light(Pos + FVector(0, 0, -Scale * 42.0), bWarm ? Warm : FLinearColor(.88f, .95f, 1.f), 4.4f, 2600.f);
}

void DecorateGiantPoster(FSanctumBuilder& B, FRoomBuildContext& Ctx)
{
	if (!B.Owner || Ctx.PosterWallDir == INDEX_NONE) { return; }

	const FRoom& R = Ctx.Room;
	const int32 WallDir = Ctx.PosterWallDir;
	B.Frame(R.Center(), WallDir * 90.0);
	const double A = R.Half;

	const TCHAR* MuralPath = ER::Sanctum::Murals::PickPathForSeed(Ctx.Room.DetailSeed);
	UTexture2D* PortraitTex = ER::Sanctum::Murals::LoadMural(MuralPath);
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

	B.Box(Ink, A - 10.0, 0.0, CenterZ, 20.0, Width + 110.0, Height + 110.0);
	for (int32 S : {-1, 1})
	{
		B.Box(Metal, A - 22.0, 0.0, CenterZ + S * (HalfH + 10.0), 8.0, Width + 28.0, 12.0);
		B.Box(Metal, A - 22.0, S * (HalfW + 10.0), CenterZ, 8.0, 12.0, Height + 28.0);
	}
	B.Box(Onyx, A - 46.0, 0.0, CenterZ + HalfH + 76.0, 72.0, Width + 90.0, 36.0);
	B.Box(Lamp, A - 54.0, 0.0, CenterZ + HalfH + 54.0, 18.0, Width + 20.0, 8.0);

	for (int32 S : {-1, 1})
	{
		B.Light(FVector(A - 360.0, S * Width * 0.28, CenterZ + HalfH * 0.32),
			FLinearColor(0.98f, 0.92f, 0.84f), 3.2f, 1800.0f, false);
	}

	UProceduralMeshComponent* CanvasMesh = NewObject<UProceduralMeshComponent>(B.Owner);
	CanvasMesh->SetupAttachment(B.Owner->GetRootComponent());
	CanvasMesh->SetRelativeLocationAndRotation(B.World(FVector(A - 22.0, 0.0, CenterZ)), B.Basis);
	if (B.MovingBatch)
	{
		CanvasMesh->SetMobility(EComponentMobility::Movable);
		CanvasMesh->SetLightingChannels(false, true, false);
	}
	CanvasMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	CanvasMesh->SetCanEverAffectNavigation(false);
	CanvasMesh->SetCastShadow(false);
	CanvasMesh->ComponentTags.Add(TEXT("SanctumGiantPoster"));

	TArray<FVector> Verts;
	Verts.Reserve(4);
	Verts.Add(FVector(0.0, +HalfW, -HalfH));
	Verts.Add(FVector(0.0, +HalfW, +HalfH));
	Verts.Add(FVector(0.0, -HalfW, +HalfH));
	Verts.Add(FVector(0.0, -HalfW, -HalfH));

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
		if (UMaterialInstanceDynamic* PosterMID = UMaterialInstanceDynamic::Create(PosterBaseMat, B.Owner))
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
	UE_LOG(LogERWFC, Log, TEXT("[Sanctum] Giant poster room=%d (%s) wall=%d size=%.0fx%.0fcm centerZ=%.0f tex=%s"),
		Ctx.RoomIndex, R.Name(), WallDir, Width, Height, CenterZ, *GetNameSafe(PortraitTex));
}
}
