#include "Orbital/OrbitalReliquary.h"
#include "Orbital/OrbitalBuilder.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Orbital/OrbitalLocalISM.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "Orbital/OrbitalSpiderBoss.h"
#include "Sanctum/Architecture/SanctumRoomRegistry.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERLog.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	UOrbitalLocalISM* AddBoxBatch(
		AActor* Owner,
		USceneComponent* Parent,
		UStaticMesh* Cube,
		UMaterialInterface* Mat,
		const TArray<FTransform>& Transforms,
		bool bSolid,
		bool bCastShadow)
	{
		if (!Owner || !Parent || !Cube || !Mat || Transforms.IsEmpty()) return nullptr;
		auto* Batch = NewObject<UOrbitalLocalISM>(Owner);
		Batch->SetMobility(EComponentMobility::Movable);
		Batch->SetupAttachment(Parent);
		Batch->SetStaticMesh(Cube);
		Batch->SetMaterial(0, Mat);
		Batch->SetCanEverAffectNavigation(false);
		Batch->SetGenerateOverlapEvents(false);
		Batch->SetCollisionProfileName(bSolid ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
		Batch->SetCastShadow(bCastShadow);
		if (!bCastShadow)
		{
			Batch->SetAffectDistanceFieldLighting(false);
			Batch->SetVisibleInRayTracing(false);
		}
		Batch->AddInstances(Transforms, false, false, false);
		Batch->RegisterComponent();
		return Batch;
	}

	UPointLightComponent* AddLocalLight(
		AActor* Owner,
		USceneComponent* Parent,
		const FVector& LocalPos,
		const FLinearColor& Color,
		float Intensity,
		float Radius)
	{
		auto* Light = NewObject<UPointLightComponent>(Owner);
		Light->SetupAttachment(Parent);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetRelativeLocation(LocalPos);
		Light->SetCastShadows(false);
		Light->SetUseInverseSquaredFalloff(false);
		Light->SetIntensity(Intensity);
		Light->SetAttenuationRadius(Radius);
		Light->SetLightColor(Color);
		Light->SetMaxDrawDistance(120000.f);
		Light->RegisterComponent();
		return Light;
	}

	AActor* SpawnPivotChildActor(AOrbitalOrbitPivot* Host)
	{
		if (!Host || !Host->GetWorld()) return nullptr;
		FActorSpawnParameters Params;
		Params.Owner = Host;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* Actor = Host->GetWorld()->SpawnActor<AActor>(Params);
		if (!Actor) return nullptr;
		auto* Root = NewObject<USceneComponent>(Actor);
		Actor->SetRootComponent(Root);
		Root->SetMobility(EComponentMobility::Movable);
		Root->SetupAttachment(Host->GetRootComponent());
		Root->SetRelativeTransform(FTransform::Identity);
		Root->RegisterComponent();
		return Actor;
	}

	UStaticMeshComponent* SpawnShutterComponent(
		AOrbitalOrbitPivot* Host,
		UStaticMesh* Cube,
		UMaterialInterface* Mat)
	{
		auto* Comp = NewObject<UStaticMeshComponent>(Host);
		Comp->SetupAttachment(Host->GetRootComponent());
		Comp->SetMobility(EComponentMobility::Movable);
		Comp->SetStaticMesh(Cube);
		Comp->SetMaterial(0, Mat);
		Comp->SetCanEverAffectNavigation(false);
		Comp->SetGenerateOverlapEvents(false);
		Comp->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Comp->RegisterComponent();
		return Comp;
	}

	void SetShutterState(UStaticMeshComponent* Comp, bool bClosed)
	{
		if (!Comp) return;
		Comp->SetVisibility(bClosed);
		Comp->SetCollisionEnabled(bClosed ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	}
}

void FOrbitalBuilder::BuildReliquary(int32 Seed, const FOrbitalKeplerOrbit& Orbit, const FTransform& InitialPose)
{
	AOrbitalOrbitPivot* Pivot = SpawnPivot(InitialPose);
	if (!Pivot) return;
	BeginBodyBuild(Pivot);
	ReliquaryShell();
	ReliquaryRing();
	ReliquaryDock();
	FlushBody(Pivot);

	FOrbitalBodyRuntime Body;
	Body.BodyIndex = Stage.Bodies.Num();
	Body.BodyKind = EOrbitalBodyKind::Reliquary;
	Body.Label = TEXT("Reliquary 圣匣");
	Body.AccentColor = FLinearColor(.82f, .72f, 1.f);
	Body.Orbit = Orbit;
	Body.Pivot = Pivot;
	Body.PrimaryActor = Pivot;
	Body.FrameCaptureRadius = 105000.f;

	// First 35 m of the outer ring rim stay weightless for docking.
	// PrimaryZone covers the full inner core (including all rooms, pits and the
	// post-clear exit tunnel) plus the -X entrance bay up to X = -36500.
	constexpr double C = FOrbitalReliquary::CoreHalf;
	constexpr double GravOuter = FOrbitalReliquary::RingGravOuter;
	Frame = FTransform(FVector((-GravOuter + C) * .5, 0., -2000.));
	if (AOrbitalGravityZone* Field = Zone())
	{
		Field->ConfigureZone({(GravOuter + C) * .5, C, 10500.}, -FVector::UpVector, 1.25f, 40, Body.Label, Body.AccentColor);
		Body.PrimaryZone = Field;
		Body.Zones.Add(Field);
	}

	// Four overlapping directional slabs carry the exact same -Z gravity all
	// around the square ring trench deck (inner 28900..outer 36500, Z=-4600..4200),
	// with lower priority than PrimaryZone so the entrance bay and core keep PrimaryZone.
	constexpr double Inner = C - 100.;
	constexpr double Mid = (Inner + GravOuter) * .5;
	constexpr double ThickHalf = (GravOuter - Inner) * .5;
	constexpr double RingZ = -200.;
	constexpr double RingHalfZ = 4400.;
	const struct { FVector Center; FVector Extent; } RingZones[4] = {
		{ {-Mid, 0., RingZ}, {ThickHalf, GravOuter, RingHalfZ} },
		{ { Mid, 0., RingZ}, {ThickHalf, GravOuter, RingHalfZ} },
		{ { 0.,  Mid, RingZ}, {GravOuter, ThickHalf, RingHalfZ} },
		{ { 0., -Mid, RingZ}, {GravOuter, ThickHalf, RingHalfZ} }
	};
	for (const auto& Spec : RingZones)
	{
		Frame = FTransform(Spec.Center);
		if (AOrbitalGravityZone* RingZone = Zone())
		{
			RingZone->ConfigureZone(Spec.Extent, -FVector::UpVector, 1.25f, 35, Body.Label, Body.AccentColor);
			Body.Zones.Add(RingZone);
		}
	}

	// Six-face exterior cube gravity (Priority 20 < Ring 35 < Primary 40).
	// Leaves the open equatorial trench mouth weightless outside the floor deck slabs.
	Frame = FTransform::Identity;
	if (AOrbitalGravityZone* CubeZone = Zone())
	{
		CubeZone->ConfigureCubeSurfaceZone(
			float(FOrbitalReliquary::RingDeckOuter),
			float(FOrbitalReliquary::Half),
			50000.f,
			float(FOrbitalReliquary::BayHalf),
			1.25f,
			20,
			Body.Label,
			Body.AccentColor);
		Body.Zones.Add(CubeZone);
	}
	Stage.Bodies.Add(MoveTemp(Body));
	Frame = FTransform::Identity;

	// Only used while staging geometry. Its collision and visibility change together.
	auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	auto* Door = SpawnShutterComponent(Pivot, Cube, Materials[Gold]);
	Door->SetRelativeLocation({FOrbitalReliquary::BulkheadX, 0., FOrbitalReliquary::RingDeckZ + ER::Sanctum::DoorHeight * .5});
	Door->SetRelativeScale3D({.8, ER::Sanctum::DoorHalf * .02, ER::Sanctum::DoorHeight * .01});

	FOrbitalReliquary::FMaterials RelMats;
	RelMats.Ivory = Materials[Ivory];
	RelMats.Basalt = Materials[Basalt];
	RelMats.Gold = Materials[Gold];
	RelMats.Cyan = Materials[Cyan];
	RelMats.Violet = Materials[Violet];
	RelMats.Mint = Materials[Mint];
	RelMats.Amber = Materials[Amber];
	Stage.Reliquary.Initialize(*Pivot, *Door, Seed, RelMats);
	if (AOrbitalSpiderBoss* Boss = Stage.Reliquary.GetSpiderBoss())
	{
		Boss->AddTickPrerequisiteActor(&Stage);
	}
}

void FOrbitalBuilder::ReliquaryShell()
{
	// Each face uses X outward, Y across and Z up. Deep courses are solid.
	// The finer, non-blocking relief is nested inside their projected footprint.
	constexpr double H = FOrbitalReliquary::Half;
	constexpr double B = FOrbitalReliquary::BayHalf;
	constexpr double Cell = B * 2.;
	const FVector Normals[] = {-FVector::ForwardVector, FVector::ForwardVector,
		FVector::RightVector, -FVector::RightVector, FVector::UpVector, -FVector::UpVector};
	for (int32 Face = 0; Face < 6; ++Face)
	{
		const FVector N = Normals[Face];
		const FQuat Q = FRotationMatrix::MakeFromXZ(N, Face < 4 ? FVector::UpVector : FVector::ForwardVector).ToQuat();
		Frame = FTransform(Q);
		// Four continuous perimeter rails bound a recessed 9x9 field.
		// On the four vertical faces (Face < 4), split the vertical corner rails
		// across [-BayHalf, +BayHalf] so the square equatorial trench wraps unbroken.
		for (int32 S : {-1, 1})
		{
			if (Face < 4)
			{
				for (int32 SZ : {-1, 1})
					Box(Basalt, {H - 1100, S * (H - 200), SZ * (H + B) * .5}, {2200, 400, H - B}, true);
			}
			else
			{
				Box(Basalt, {H - 1100, S * (H - 200), 0}, {2200, 400, 2 * H}, true);
			}
			Box(Basalt, {H - 1100, 0, S * (H - 200)}, {2200, 2 * H - 800, 400}, true);
		}
		FRandomStream Relief(0x51A77 + Face * 997); // exterior never consumes floor RNG
		for (int32 U = -4; U <= 4; ++U)
		for (int32 V = -4; V <= 4; ++V)
		{
			if (Face < 4 && V == 0) continue; // Equatorial ring recess around all four vertical faces.
			const double Y = Cell * U, Z = Cell * V;
			const bool bVoid = U % 3 == 0 && V % 3 == 0;
			const double Top = bVoid ? 38100. : Relief.RandRange(388, 396) * 100.;
			Box(Basalt, {(37800 + Top) * .5, Y, Z}, {Top - 37800, Cell, Cell}, true);
			if (bVoid)
			{
				// A single small aperture repeats the silhouette of the entire face.
				Box(Gold, {Top + 16, Y, Z}, {32, 980, 980});
				Box(Basalt, {Top + 36, Y, Z}, {16, 920, 920});
				Box(Violet, {Top + 50, Y, Z}, {12, 150, 150});
				continue;
			}

			// Two more ternary scales. At each scale leave its centre in shadow.
			auto Carve = [&](auto&& Self, double Base, double CY, double CZ, double Width, int32 Depth) -> void
			{
				const double Step = Width / 3.;
				for (int32 J = -1; J <= 1; ++J)
				for (int32 K = -1; K <= 1; ++K)
				{
					if (!J && !K) continue;
					const double Rise = (Depth ? 225. : 91.) * Relief.FRandRange(.32f, 1.f);
					const double PY = CY + J * Step, PZ = CZ + K * Step;
					const bool bInset = Depth && J * K != 0;
					const EFinish Finish = !Depth && Relief.FRand() < .055f ? Ivory : Basalt;
					Box(Finish, {Base + Rise * .5, PY, PZ}, {Rise, Step * .965, Step * .965});
					if (bInset) Self(Self, Base + Rise, PY, PZ, Step * .95, Depth - 1);
					else if (Depth && J == 0)
					{
						for (int32 I = -2; I <= 2; ++I)
							Box(Basalt, {Base + Rise + 48, PY + I * Step * .16, PZ}, {96, Step * .105, Step * .86});
					}
				}
			};
			Carve(Carve, Top, Y, Z, Cell * .98, 1);
		}
		// Interrupted edge inlays converge on the docking face.
		for (int32 S : {-1, 1})
		{
			if (Face < 4)
			{
				for (int32 SZ : {-1, 1})
					Box(Gold, {H + 2, S * 39780., SZ * 21700.}, {5, 65, 34600.});
				// Crisp continuous lip trims outline the equatorial ring trench from space.
				Box(Gold, {H - 140, 0, S * (B + 350.)}, {280, 2 * H - 800, 700});
				Box(Gold, {H + 4, 0, S * (B + 48.)}, {20, 2 * H - 800, 76});
			}
			else
			{
				Box(Gold, {H + 2, S * 39780., 0}, {5, 65, 78000});
			}
			if (Face >= 2)
				Box(Violet, {H + 6, 0, S * 39780.}, {12, 73000., 38});
			if (!Face)
			{
				Box(Violet, {H - 12, 0, S * 22000.}, {24, 94, 35200});
				// Mark the entrance bay above/below the trench without blocking the walkway.
				Box(Cyan, {H + 6, 0, S * (B + 58.)}, {36, B * 2., 108});
			}
		}
	}
	Frame = FTransform::Identity;
}

void FOrbitalBuilder::ReliquaryRing()
{
	// Continuous square ring trench wrapping the inner core [-CoreHalf, +CoreHalf]
	// between Z = -BayHalf (walkable deck) and Z = +BayHalf (overhang ceiling).
	// Partitioned cleanly inside [-RingDeckOuter, +RingDeckOuter] so it never overlaps
	// the outer basalt backing slabs (37800..40000) built by ReliquaryShell().
	constexpr double C = FOrbitalReliquary::CoreHalf;
	constexpr double O = FOrbitalReliquary::RingDeckOuter;
	constexpr double B = FOrbitalReliquary::BayHalf;
	constexpr double DeckZ = FOrbitalReliquary::RingDeckZ;
	constexpr double CeilZ = FOrbitalReliquary::RingCeilZ;
	constexpr double TrackR = FOrbitalReliquary::RingCenterLine;
	constexpr double Mid = (C + O) * .5;
	constexpr double Span = O - C;
	constexpr double WallT = FOrbitalReliquary::CoreWallThick;

	Frame = FTransform::Identity;
	struct FSlabRect { FVector Center; double SX; double SY; };
	const FSlabRect Slabs[4] = {
		{ {-Mid, 0., 0.}, Span, C * 2. },
		{ { Mid, 0., 0.}, Span, C * 2. },
		{ { 0.,  Mid, 0.}, O * 2., Span },
		{ { 0., -Mid, 0.}, O * 2., Span }
	};
	for (const FSlabRect& R : Slabs)
	{
		Box(Ivory, {R.Center.X, R.Center.Y, DeckZ - 90.}, {R.SX, R.SY, 180.}, true);
		Box(Basalt, {R.Center.X, R.Center.Y, CeilZ + 90.}, {R.SX, R.SY, 180.}, true);
	}

	// Non-overlapping square guiding strips around the ring centerline lead from any exit back to the entrance.
	for (double Offset : {-1120., 1120.})
	{
		const double R = TrackR + Offset;
		for (int32 S : {-1, 1})
		{
			Box(Gold, {S * R, 0., DeckZ + 1.}, {28., (R - 14.) * 2., 2.});
			Box(Gold, {0., S * R, DeckZ + 1.}, {(R + 14.) * 2., 28., 2.});
		}
	}
	for (int32 S : {-1, 1})
	{
		Box(Cyan, {S * TrackR, 0., DeckZ + 1.2}, {12., (TrackR - 6.) * 2., 2.4});
		Box(Cyan, {0., S * TrackR, DeckZ + 1.2}, {(TrackR + 6.) * 2., 12., 2.4});
	}

	// Permanent -X inner core walls flanking the central entrance bay (|Y| in [B, C]).
	// The +X, +Y, and -Y inner walls are owned by FOrbitalReliquary::WallHost so
	// reseeding can relocate the post-clear exit doorway across any bay on those faces.
	for (int32 S : {-1, 1})
	{
		Box(Basalt, {-C + WallT * .5, S * (B + C) * .5, 0.}, {WallT, C - B, B * 2.}, true);
		for (double PY : {13200., 22000.})
		{
			Box(Ivory, {-C - 110., S * PY, 0.}, {220., 480., B * 2.}, true);
			Box(Violet, {-C - 230., S * PY, 0.}, {25., 82., 7100.});
		}
	}

	// Corner and mid-side non-shadowing lights illuminate the whole ring canyon cleanly.
	const FLinearColor RingTint(.64f, .78f, 1.f);
	for (int32 SX : {-1, 1})
	for (int32 SY : {-1, 1})
	{
		AddLocalLight(CurrentAttachmentOwner, CurrentAttachmentOwner->GetRootComponent(),
			{SX * TrackR, SY * TrackR, DeckZ + 2200.}, RingTint, 6.f, 22000.f);
	}
	const FVector MidLights[] = {
		{ TrackR, 0., DeckZ + 2200.},
		{ 0.,  TrackR, DeckZ + 2200.},
		{ 0., -TrackR, DeckZ + 2200.},
		{-TrackR,  16000., DeckZ + 2200.},
		{-TrackR, -16000., DeckZ + 2200.}
	};
	for (const FVector& Pos : MidLights)
	{
		AddLocalLight(CurrentAttachmentOwner, CurrentAttachmentOwner->GetRootComponent(),
			Pos, RingTint, 6.f, 20000.f);
	}
}

void FOrbitalBuilder::ReliquaryDock()
{
	constexpr double B = FOrbitalReliquary::BayHalf;
	constexpr double End = FOrbitalReliquary::BulkheadX;
	constexpr double W = ER::Sanctum::DoorHalf, D = ER::Sanctum::DoorHeight;
	constexpr double DeckZ = FOrbitalReliquary::RingDeckZ;
	constexpr double TrackR = FOrbitalReliquary::RingCenterLine;
	const double Stop = FOrbitalReliquary::Arrival().X - 3000.; // fixed Arrival half-width

	// Entrance bulkhead stands 1.6 m proud of the flanking -X trench walls to
	// anchor the main docking bay without obstructing lateral movement around the ring.
	Box(Basalt, {End - 80, 0, D * .5}, {160, B * 2, 2 * B - D}, true);
	for (int32 S : {-1, 1})
	{
		Box(Basalt, {End - 80, S * (B + W) * .5, DeckZ + D * .5}, {160, B - W, D}, true);
		// Monumental bay boundary piers flush against the bulkhead face.
		Box(Ivory, {End - 220, S * (B - 140), 0}, {280, 280, 2 * B}, true);
		Box(Violet, {End - 370, S * (B - 140), 0}, {24, 82, 7100});
		// Inner doorway framing.
		Box(Ivory, {End - 200, S * 565., DeckZ + 1480}, {80, 380, 2960});
		Box(Cyan, {End - 245, S * 388., DeckZ + 1480}, {12, 32, 2960});
		// T-junction guide strips linking the ring centerline directly into the entrance door.
		Box(Gold, {(-TrackR + End) * .5, S * 1120., DeckZ + 1.}, {TrackR + End, 28, 2});
		Box(Cyan, {(-TrackR + End) * .5, S * 248., DeckZ + 1.2}, {TrackR + End, 7, 2.4});
	}
	// High overhead ceiling ribs above the entrance bay stay well clear of the walkway.
	for (int32 I = 0; I < 6; ++I)
	{
		const double X = -FOrbitalReliquary::RingDeckOuter + 900. + I * 1450.;
		Box(Ivory, {X, 0., B - 140.}, {232., (B - 280.) * 2., 280.}, true);
	}
	// Reuse the exact door cross-section all the way to the first room.
	const double C = (End + Stop) * .5;
	Box(Ivory, {C, 0, DeckZ - 50}, {Stop - End, 2 * W + 200, 100}, true);
	Box(Basalt, {C, 0, DeckZ + D + 50}, {Stop - End, 2 * W + 200, 100}, true);
	for (int32 S : {-1, 1})
	{
		Box(Basalt, {C, S * (W + 50), DeckZ + D * .5}, {Stop - End, 100, D}, true);
		Box(Cyan, {C, S * (W - 6), DeckZ + 35}, {Stop - End, 12, 6});
	}
	for (int32 I = 0; I < 6; ++I)
		Box(Ivory, {End + 250 + 500 * I, 0, DeckZ + D - 12}, {35, W * 2., 24});

	for (double X : {-36500., -31400., -27500.})
	{
		const bool bHall = X > End;
		AddLocalLight(CurrentAttachmentOwner, CurrentAttachmentOwner->GetRootComponent(),
			{X, 0., DeckZ + (bHall ? 360. : 1900.)}, FLinearColor(.66f, .79f, 1.f),
			bHall ? 3.f : 6.f, bHall ? 2100.f : 4900.f);
	}
	// Minimalist plinth anchoring the entrance Boss-wake cube (no collision so walking/docking never snags).
	const FVector WakeBase = FOrbitalReliquary::WakeCubePos();
	Box(Ivory, {WakeBase.X, WakeBase.Y, DeckZ + 8.}, {180., 180., 16.}, false);
	Box(Basalt, {WakeBase.X, WakeBase.Y, DeckZ + 20.}, {120., 120., 8.}, false);
}

FOrbitalReliquary::FExitPlan FOrbitalReliquary::PlanExit(const ER::Sanctum::FFloor& Plan)
{
	FExitPlan Result;
	if (!Plan.Rooms.IsValidIndex(Plan.Exit)) return Result;
	const auto& Gate = Plan.Rooms[Plan.Exit];
	const FVector GateCenter = Arrival() + Gate.Center();
	const double GateHalf = Gate.Half;

	// Independent RNG stream so the floor graph and exterior relief stay untouched.
	FRandomStream Rng(Plan.Seed ^ 0x5E71C3B);
	static constexpr double BayCenters[5] = {-17600., -8800., 0., 8800., 17600.};

	Result.Face = 1 + Rng.RandRange(0, 2); // +X (1), +Y (2), or -Y (3)
	Result.TrenchCoord = BayCenters[Rng.RandRange(0, 4)];

	// Leave Gate's monumental +X Eclipse altar intact by opening a side wall (+Y or -Y).
	if (Result.Face == 2) Result.GateWallDir = 1;
	else if (Result.Face == 3) Result.GateWallDir = 3;
	else Result.GateWallDir = Rng.RandRange(0, 1) ? 1 : 3;

	const double SY = (Result.GateWallDir == 1) ? 1. : -1.;
	const FVector Start(GateCenter.X, GateCenter.Y + SY * GateHalf, RingDeckZ);
	Result.Waypoints.Add(Start);

	if (Result.Face == 2 || Result.Face == 3)
	{
		// |Y| = 25600 clears every possible room (max |Y| <= 22520) by > 30 m
		// and the trench inner wall (28840) by > 32 m. Every bay center is >= 38 m
		// away from GateCenter.X (4600 or 13800), so all three legs stay generous.
		const double TurnY = SY * 25600.;
		Result.Waypoints.Emplace(Start.X, TurnY, RingDeckZ);
		Result.Waypoints.Emplace(Result.TrenchCoord, TurnY, RingDeckZ);
		Result.Waypoints.Emplace(Result.TrenchCoord, SY * CoreHalf, RingDeckZ);
	}
	else
	{
		// Gate is always at the maximum X cell, and TurnX = 23400 clears Gate's
		// east outer wall (<= 17920) by > 54 m and the +X trench wall (28840) by > 54 m.
		constexpr double TurnX = 23400.;
		const double StepY = Start.Y + SY * 1800.;
		Result.Waypoints.Emplace(Start.X, StepY, RingDeckZ);
		Result.Waypoints.Emplace(TurnX, StepY, RingDeckZ);
		Result.Waypoints.Emplace(TurnX, Result.TrenchCoord, RingDeckZ);
		Result.Waypoints.Emplace(CoreHalf, Result.TrenchCoord, RingDeckZ);
	}
	return Result;
}

void FOrbitalReliquary::Initialize(AOrbitalOrbitPivot& Host, UStaticMeshComponent& Door, int32 Seed, const FMaterials& InMaterials)
{
	Pivot = &Host;
	Shutter = &Door;
	Mats = InMaterials;
	Layout = ER::Sanctum::Generate(Seed);
	check(Layout.Check());
	check(Layout.Rooms[0].Hall == ER::Sanctum::EHall::Arrival && Layout.Rooms[0].Half == 3000);
	ExitPlan = PlanExit(Layout);
	check(ExitPlan.IsValid());
	bExitOpen = false;
	RebuildWallHost();

	// Simple floating wake cube at the entrance deck (press [F] to awaken the guardian Spider Boss).
	if (auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		auto* WakeCube = NewObject<UStaticMeshComponent>(&Host);
		WakeCube->SetupAttachment(Host.GetRootComponent());
		WakeCube->SetMobility(EComponentMobility::Movable);
		WakeCube->SetStaticMesh(Cube);
		WakeCube->SetRelativeLocation(WakeCubePos());
		WakeCube->SetRelativeScale3D(FVector(1.05));
		WakeCube->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		WakeCube->SetCanEverAffectNavigation(false);
		WakeCube->SetGenerateOverlapEvents(false);
		WakeCube->SetCastShadow(false);
		if (UMaterialInterface* GlowBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow")))
		{
			WakeCubeMID = UMaterialInstanceDynamic::Create(GlowBase, &Host);
			WakeCube->SetMaterial(0, WakeCubeMID.Get());
		}
		else if (Mats.Amber.IsValid())
		{
			WakeCube->SetMaterial(0, Mats.Amber.Get());
		}
		WakeCube->RegisterComponent();
		WakeCubeMesh = WakeCube;

		WakeCubeLight = AddLocalLight(&Host, Host.GetRootComponent(), WakeCubePos() + FVector(0., 0., 45.),
			FLinearColor(1.f, .52f, .14f), 6.f, 1200.f);
	}

	// Spawn the colossal 6-legged Spider Boss dormant on the -X face directly above the entrance.
	if (UWorld* World = Host.GetWorld())
	{
		FActorSpawnParameters Params;
		Params.Owner = &Host;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AOrbitalSpiderBoss* Boss = World->SpawnActor<AOrbitalSpiderBoss>(Params))
		{
			AOrbitalSpiderBoss::FMaterials BossMats;
			BossMats.Ivory = Mats.Ivory.Get();
			BossMats.Basalt = Mats.Basalt.Get();
			BossMats.Gold = Mats.Gold.Get();
			BossMats.Cyan = Mats.Cyan.Get();
			BossMats.Violet = Mats.Violet.Get();
			BossMats.Amber = Mats.Amber.Get();
			Boss->InitializeBoss(Host, BossMats);
			Boss->OnDefeated.BindLambda([this]()
			{
				if (Pivot.IsValid())
				{
					SyncEntranceDoor();
					SyncWakeCubeVisual();
				}
			});
			SpiderBoss = Boss;
		}
	}

	SyncWakeCubeVisual();
	SetOpen(false);
}

void FOrbitalReliquary::RebuildWallHost()
{
	if (AActor* Old = WallHost.Get()) Old->Destroy();
	WallHost.Reset();
	if (UStaticMeshComponent* OldInner = ExitInnerShutter.Get()) OldInner->DestroyComponent();
	ExitInnerShutter.Reset();
	if (UStaticMeshComponent* OldOuter = ExitOuterShutter.Get()) OldOuter->DestroyComponent();
	ExitOuterShutter.Reset();

	AOrbitalOrbitPivot* Host = Pivot.Get();
	if (!Host || !ExitPlan.IsValid()) return;
	auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube) return;

	AActor* Walls = SpawnPivotChildActor(Host);
	if (!Walls) return;
	WallHost = Walls;
	USceneComponent* Root = Walls->GetRootComponent();

	constexpr double C = CoreHalf;
	constexpr double B = BayHalf;
	constexpr double T = CoreWallThick;
	constexpr double W = ER::Sanctum::DoorHalf;
	constexpr double D = ER::Sanctum::DoorHeight;

	TArray<FTransform> SolidBasalt, SolidIvory, VioletDetails;
	auto AddWallBox = [](TArray<FTransform>& Arr, const FVector& Center, const FVector& Size, const FQuat& Rot = FQuat::Identity)
	{
		Arr.Emplace(Rot, Center, Size * .01);
	};

	// Build +X (Face 1), +Y (Face 2), and -Y (Face 3) inner core walls.
	// Face 1 spans Y in [-C, +C]; Faces 2/3 fit between X in [-(C-T), +(C-T)].
	// Pilasters frame all five symmetric bays centered at -17600, -8800, 0, +8800, +17600
	// with zero visual hint before the exit opens.
	for (int32 Face : {1, 2, 3})
	{
		const bool bIsX = (Face == 1);
		const double Sign = (Face == 3) ? -1. : 1.;
		const double MaxAlong = bIsX ? C : (C - T);
		const double WallCoord = Sign * (C - T * .5);
		const FQuat Rot = bIsX ? FQuat::Identity : FRotator(0., 90., 0.).Quaternion();

		auto EmitWallSegment = [&](double A0, double A1, double Z0, double Z1)
		{
			if (A1 <= A0 || Z1 <= Z0) return;
			const double AlongMid = (A0 + A1) * .5;
			const double ZMid = (Z0 + Z1) * .5;
			const FVector Center = bIsX ? FVector(WallCoord, AlongMid, ZMid) : FVector(AlongMid, WallCoord, ZMid);
			AddWallBox(SolidBasalt, Center, {T, A1 - A0, Z1 - Z0}, Rot);
		};

		if (Face == ExitPlan.Face)
		{
			const double E = ExitPlan.TrenchCoord;
			EmitWallSegment(-MaxAlong, E - W, -B, B);
			EmitWallSegment(E + W, MaxAlong, -B, B);
			EmitWallSegment(E - W, E + W, -B + D, B);
		}
		else
		{
			EmitWallSegment(-MaxAlong, MaxAlong, -B, B);
		}

		for (double Along : {-22000., -13200., -4400., 4400., 13200., 22000.})
		{
			const FVector PilCenter = bIsX
				? FVector(Sign * (C + 110.), Along, 0.)
				: FVector(Along, Sign * (C + 110.), 0.);
			const FVector StripCenter = bIsX
				? FVector(Sign * (C + 230.), Along, 0.)
				: FVector(Along, Sign * (C + 230.), 0.);
			AddWallBox(SolidIvory, PilCenter, {220., 480., B * 2.}, Rot);
			AddWallBox(VioletDetails, StripCenter, {25., 82., 7100.}, Rot);
		}
	}

	AddBoxBatch(Walls, Root, Cube, Mats.Basalt.Get(), SolidBasalt, true, true);
	AddBoxBatch(Walls, Root, Cube, Mats.Ivory.Get(), SolidIvory, true, true);
	AddBoxBatch(Walls, Root, Cube, Mats.Violet.Get(), VioletDetails, false, false);

	// Inner shutter plugs Gate's side doorway (thickness 120 cm, flush with Gate wall).
	auto* Inner = SpawnShutterComponent(Host, Cube, Mats.Gold.Get());
	const FVector GateOut = ExitPlan.GateOutward();
	Inner->SetRelativeLocation(ExitPlan.GateDoorPoint() + GateOut * 60. + FVector(0., 0., D * .5));
	Inner->SetRelativeScale3D({W * .02, 1.2, D * .01});
	ExitInnerShutter = Inner;

	// Outer shutter plugs the trench bay aperture flush with the basalt inner core wall.
	auto* Outer = SpawnShutterComponent(Host, Cube, Mats.Basalt.Get());
	const FVector TrenchOut = ExitPlan.TrenchOutward();
	const bool bExitX = (ExitPlan.Face == 1);
	Outer->SetRelativeLocation(ExitPlan.TrenchMouth() - TrenchOut * (T * .5) + FVector(0., 0., D * .5));
	Outer->SetRelativeScale3D(bExitX ? FVector(T * .01, W * .02, D * .01) : FVector(W * .02, T * .01, D * .01));
	ExitOuterShutter = Outer;

	SyncExitShutters();
}

void FOrbitalReliquary::EnsureExitTunnel()
{
	if (ExitTunnelActor.IsValid() || !bOpen || !bExitOpen || !ExitPlan.IsValid()) return;
	AOrbitalOrbitPivot* Host = Pivot.Get();
	auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Host || !Cube) return;

	AActor* Tunnel = SpawnPivotChildActor(Host);
	if (!Tunnel) return;
	ExitTunnelActor = Tunnel;
	USceneComponent* Root = Tunnel->GetRootComponent();

	constexpr double W = ER::Sanctum::DoorHalf;
	constexpr double D = ER::Sanctum::DoorHeight;
	constexpr double WallT = 100.;
	constexpr double HW = W + WallT;
	constexpr double DeckZ = RingDeckZ;
	constexpr double GateWallT = 120.;

	TArray<FTransform> SolidIvory, SolidBasalt, GoldDetails, CyanDetails, MintDetails;
	auto AddBox = [](TArray<FTransform>& Arr, const FVector& Center, const FVector& Size, const FQuat& Rot)
	{
		Arr.Emplace(Rot, Center, Size * .01);
	};

	const auto& Pts = ExitPlan.Waypoints;
	const int32 NumSegs = Pts.Num() - 1;
	for (int32 I = 0; I < NumSegs; ++I)
	{
		const FVector A = Pts[I];
		const FVector B = Pts[I + 1];
		const FVector Delta = B - A;
		const double TotalLen = Delta.Size();
		if (TotalLen <= KINDA_SMALL_NUMBER) continue;
		const FVector Dir = Delta / TotalLen;
		const FQuat Rot = Dir.Rotation().Quaternion();

		// Doorway thresholds flush inside Gate's 120 cm wall (start) and the 160 cm trench wall (end)
		// get floor/ceiling slabs matched exactly to DoorHalf so they never overlap the wall jambs.
		const double StartTrim = (I == 0) ? GateWallT : HW;
		const double EndTrim = (I == NumSegs - 1) ? CoreWallThick : HW;

		if (I == 0)
		{
			const FVector TCenter = A + Dir * (GateWallT * .5);
			AddBox(SolidIvory, TCenter + FVector(0., 0., -50.), {GateWallT, W * 2., 100.}, Rot);
			AddBox(SolidBasalt, TCenter + FVector(0., 0., D + 50.), {GateWallT, W * 2., 100.}, Rot);
		}
		if (I == NumSegs - 1)
		{
			const FVector TCenter = B - Dir * (CoreWallThick * .5);
			AddBox(SolidIvory, TCenter + FVector(0., 0., -50.), {CoreWallThick, W * 2., 100.}, Rot);
			AddBox(SolidBasalt, TCenter + FVector(0., 0., D + 50.), {CoreWallThick, W * 2., 100.}, Rot);
		}

		const double Span = TotalLen - StartTrim - EndTrim;
		if (Span > 1.)
		{
			const FVector Mid = A + Dir * (StartTrim + Span * .5);
			AddBox(SolidIvory, Mid + FVector(0., 0., -50.), {Span, HW * 2., 100.}, Rot);
			AddBox(SolidBasalt, Mid + FVector(0., 0., D + 50.), {Span, HW * 2., 100.}, Rot);
			for (double S : {-1., 1.})
			{
				const FVector Perp(-Dir.Y, Dir.X, 0.);
				AddBox(SolidBasalt, Mid + Perp * (S * (W + WallT * .5)) + FVector(0., 0., D * .5), {Span, WallT, D}, Rot);
				AddBox(CyanDetails, Mid + Perp * (S * (W - 6.)) + FVector(0., 0., 35.), {Span, 12., 6.}, Rot);
			}
			const int32 Ribs = FMath::Max(1, FMath::FloorToInt(Span / 500.));
			for (int32 K = 0; K < Ribs; ++K)
			{
				const double Offset = StartTrim + (K + .5) * (Span / Ribs);
				AddBox(GoldDetails, A + Dir * Offset + FVector(0., 0., D - 12.), {35., W * 2., 24.}, Rot);
			}
			const int32 Lights = FMath::Max(1, FMath::FloorToInt(Span / 3600.));
			for (int32 K = 0; K < Lights; ++K)
			{
				const double Offset = StartTrim + (K + .5) * (Span / Lights);
				AddLocalLight(Tunnel, Root, A + Dir * Offset + FVector(0., 0., 360.),
					FLinearColor(.72f, .96f, .86f), 3.4f, 2400.f);
			}
		}
	}

	// Watertight 90-degree corner nodes connecting adjacent orthogonal segments.
	for (int32 I = 1; I < NumSegs; ++I)
	{
		const FVector P = Pts[I];
		const FVector DIn = (Pts[I] - Pts[I - 1]).GetSafeNormal();
		const FVector DOut = (Pts[I + 1] - Pts[I]).GetSafeNormal();
		AddBox(SolidIvory, P + FVector(0., 0., -50.), {HW * 2., HW * 2., 100.}, FQuat::Identity);
		AddBox(SolidBasalt, P + FVector(0., 0., D + 50.), {HW * 2., HW * 2., 100.}, FQuat::Identity);
		const FQuat InRot = DIn.Rotation().Quaternion();
		const FQuat OutRot = DOut.Rotation().Quaternion();
		// Closed outer wall facing +DIn (full width), closed outer wall facing -DOut (trimmed to avoid corner overlap),
		// and the inner corner post between -DIn and +DOut.
		AddBox(SolidBasalt, P + DIn * (W + WallT * .5) + FVector(0., 0., D * .5), {WallT, HW * 2., D}, InRot);
		AddBox(SolidBasalt, P - DOut * (W + WallT * .5) - DIn * (WallT * .5) + FVector(0., 0., D * .5), {WallT, HW + W, D}, OutRot);
		AddBox(SolidBasalt, P - DIn * (W + WallT * .5) + DOut * (W + WallT * .5) + FVector(0., 0., D * .5), {WallT, WallT, D}, InRot);
		AddBox(MintDetails, P + FVector(0., 0., D - 10.), {280., 280., 16.}, FQuat::Identity);
		AddLocalLight(Tunnel, Root, P + FVector(0., 0., 360.), FLinearColor(1.f, .86f, .58f), 3.6f, 2200.f);
	}

	// Monumental exit portal arch protruding into the ring trench + floor guide runner out to the ring centerline.
	const FVector Mouth = ExitPlan.TrenchMouth();
	const FVector Out = ExitPlan.TrenchOutward();
	const FVector Side(-Out.Y, Out.X, 0.);
	const FQuat OutRot = Out.Rotation().Quaternion();
	for (double S : {-1., 1.})
	{
		AddBox(SolidIvory, Mouth + Out * 120. + Side * (S * (W + 160.)) + FVector(0., 0., D * .5), {240., 320., D}, OutRot);
		AddBox(MintDetails, Mouth + Out * 246. + Side * (S * (W + 24.)) + FVector(0., 0., D * .5), {18., 38., D}, OutRot);
		AddBox(GoldDetails, Mouth + Out * 2200. + Side * (S * 340.) + FVector(0., 0., 1.5), {4400., 28., 3.}, OutRot);
	}
	AddBox(GoldDetails, Mouth + Out * 140. + FVector(0., 0., D + 60.), {280., (W + 320.) * 2., 120.}, OutRot);
	AddBox(CyanDetails, Mouth + Out * 246. + FVector(0., 0., D + 8.), {18., (W + 48.) * 2., 28.}, OutRot);
	// Link the exit mouth straight onto the ring centerline track (length 4400 cm = 33400 - 29000).
	AddBox(MintDetails, Mouth + Out * 2200. + FVector(0., 0., 1.8), {4400., 26., 3.6}, OutRot);
	AddLocalLight(Tunnel, Root, Mouth + Out * 520. + FVector(0., 0., 360.),
		FLinearColor(.52f, 1.f, .86f), 6.f, 3600.f);

	AddBoxBatch(Tunnel, Root, Cube, Mats.Ivory.Get(), SolidIvory, true, true);
	AddBoxBatch(Tunnel, Root, Cube, Mats.Basalt.Get(), SolidBasalt, true, true);
	AddBoxBatch(Tunnel, Root, Cube, Mats.Gold.Get(), GoldDetails, false, false);
	AddBoxBatch(Tunnel, Root, Cube, Mats.Cyan.Get(), CyanDetails, false, false);
	AddBoxBatch(Tunnel, Root, Cube, Mats.Mint.Get(), MintDetails, false, false);

	UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary exit tunnel opened seed=%d face=%d coord=%.0f gateWall=%d legs=%d"),
		Layout.Seed, ExitPlan.Face, ExitPlan.TrenchCoord, ExitPlan.GateWallDir, NumSegs);
}

void FOrbitalReliquary::DestroyExitTunnel()
{
	if (AActor* Tunnel = ExitTunnelActor.Get()) Tunnel->Destroy();
	ExitTunnelActor.Reset();
}

void FOrbitalReliquary::SyncExitShutters()
{
	const bool bShut = !(bOpen && bExitOpen);
	SetShutterState(ExitInnerShutter.Get(), bShut);
	SetShutterState(ExitOuterShutter.Get(), bShut);
}

void FOrbitalReliquary::SetExitOpen(bool bShouldOpen)
{
	if (bExitOpen == bShouldOpen)
	{
		if (bExitOpen && bOpen && !ExitTunnelActor.IsValid())
		{
			EnsureExitTunnel();
			SyncExitShutters();
		}
		return;
	}
	bExitOpen = bShouldOpen;
	if (bExitOpen) EnsureExitTunnel();
	else DestroyExitTunnel();
	SyncExitShutters();
}

bool FOrbitalReliquary::RequestLayout(int32 Seed, const FVector& LocalViewer)
{
	if (!Pivot.IsValid() || !Shutter.IsValid() || Seed <= 0 || Seed == Layout.Seed || PendingLayout.IsSet())
		return false;
	// Refuse rebuilds while inside the core (or within 10 m of any core portal)
	// so the floor never vanishes beneath the player inside rooms or the exit tunnel.
	if (IsInsideCore(LocalViewer, 1000.))
		return false;
	auto Next = ER::Sanctum::Generate(Seed);
	if (!Next.Check() || Next.Rooms[0].Hall != ER::Sanctum::EHall::Arrival || Next.Rooms[0].Half != 3000)
		return false;
	PendingLayout.Emplace(MoveTemp(Next));
	bExitOpen = false;
	DestroyExitTunnel();
	SetOpen(false);
	SyncExitShutters();
	return true;
}

bool FOrbitalReliquary::IsBossDefeated() const
{
	return !SpiderBoss.IsValid() || SpiderBoss->IsDefeated();
}

bool FOrbitalReliquary::CanWakeBoss(const FVector& LocalViewer) const
{
	return SpiderBoss.IsValid() && SpiderBoss->IsDormant()
		&& FVector::DistSquared(LocalViewer, WakeCubePos()) <= FMath::Square(420.);
}

bool FOrbitalReliquary::TryWakeBoss(const FVector& LocalViewer)
{
	if (!CanWakeBoss(LocalViewer)) return false;
	const bool bWoke = SpiderBoss->WakeUp();
	if (bWoke)
	{
		SyncEntranceDoor();
		SyncWakeCubeVisual();
	}
	return bWoke;
}

void FOrbitalReliquary::SyncEntranceDoor()
{
	// Both floor geometry AND the guardian Spider Boss must be cleared to enter the sanctum.
	const int32 WantClosed = !(bOpen && IsBossDefeated()) ? 1 : 0;
	if (WantClosed != CachedDoorClosed)
	{
		CachedDoorClosed = WantClosed;
		SetShutterState(Shutter.Get(), WantClosed != 0);
	}
}

void FOrbitalReliquary::SyncWakeCubeVisual()
{
	const bool bDormant = SpiderBoss.IsValid() && SpiderBoss->IsDormant();
	const bool bDefeated = IsBossDefeated();
	const int32 Mode = bDefeated ? 2 : (bDormant ? 0 : 1);
	if (Mode == CachedWakeVisualMode)
	{
		return;
	}
	CachedWakeVisualMode = Mode;
	const FLinearColor Hue = bDefeated
		? FLinearColor(.19f, .96f, .67f)
		: (bDormant ? FLinearColor(1.f, .52f, .10f) : FLinearColor(1.f, .22f, .16f));
	const float Strength = bDefeated ? 1.8f : (bDormant ? 4.8f : 6.5f);
	if (UMaterialInstanceDynamic* MID = WakeCubeMID.Get())
	{
		MID->SetVectorParameterValue(TEXT("ColorA"), Hue);
		MID->SetVectorParameterValue(TEXT("ColorB"), Hue * .65f);
		MID->SetScalarParameterValue(TEXT("EmissiveStrength"), Strength);
		MID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
	}
	if (UPointLightComponent* Light = WakeCubeLight.Get())
	{
		Light->SetLightColor(Hue);
		Light->SetIntensity(bDefeated ? 2.5f : 6.f);
	}
}

void FOrbitalReliquary::SetOpen(bool bReady)
{
	bOpen = bReady;
	SyncEntranceDoor();
	SyncWakeCubeVisual();
	SyncExitShutters();
}

void FOrbitalReliquary::Update(const FVector& LocalViewer)
{
	AOrbitalOrbitPivot* Host = Pivot.Get();
	if (!Host) return;
	// Hysteresis and a single section per tick also cover reversals mid-load.
	const double RangeSq = LocalViewer.SizeSquared();
	const bool bNearReliquary = RangeSq <= FMath::Square(350000.0);
	if (bNearReliquary)
	{
		if (UStaticMeshComponent* Cube = WakeCubeMesh.Get())
		{
			const float Time = Host->GetWorld() ? float(Host->GetWorld()->GetTimeSeconds()) : 0.f;
			const bool bDefeated = IsBossDefeated();
			const float Bob = bDefeated ? -28.f : (FMath::Sin(Time * 2.1f) * 14.f);
			Cube->SetRelativeLocationAndRotation(
				WakeCubePos() + FVector(0., 0., Bob),
				bDefeated ? FRotator(0., 45., 0.) : FRotator(22.f * FMath::Sin(Time * 0.9f), Time * 36.f, 35.f));
		}
		SyncEntranceDoor();
		SyncWakeCubeVisual();
	}
	if (RangeSq < FMath::Square(250000.)) bLoading = true;
	if (RangeSq > FMath::Square(310000.)) bLoading = false;
	if (!bLoading || PendingLayout.IsSet())
	{
		if (bOpen) SetOpen(false);
		DestroyExitTunnel();
		if (!Sections.IsEmpty())
		{
			if (AActor* Last = Sections.Pop().Get()) Last->Destroy();
		}
		if (Sections.IsEmpty() && PendingLayout.IsSet())
		{
			Layout = MoveTemp(PendingLayout.GetValue());
			PendingLayout.Reset();
			ExitPlan = PlanExit(Layout);
			bExitOpen = false;
			RebuildWallHost();
		}
		return;
	}
	// ISM physics moves a separate rigid body for every blocking instance.
	// Retain the visible architecture, but only carry the nearby room bodies.
	// The dock, ring trench, exit tunnel and connecting tunnels always have collision while traversable.
	const FVector FloorPoint = LocalViewer - Arrival();
	auto NeedsCollision = [&](int32 Index, bool bResident)
	{
		if (!Layout.Rooms.IsValidIndex(Index)) return true; // corridor section
		const FVector Delta = FloorPoint - Layout.Rooms[Index].Center();
		return Delta.GetAbsMax() <= (bResident ? 11500. : 9600.);
	};
	for (int32 I = 0; I < Sections.Num(); ++I)
	{
		AActor* Room = Sections[I].Get();
		if (!Room) continue;
		const bool bActive = Room->GetActorEnableCollision();
		if (NeedsCollision(I, bActive) == bActive) continue;
		Room->SetActorEnableCollision(!bActive);
		// The owner flag alone only changes filters. Release/restore actual
		// physics bodies so distant tiles pay no per-instance transform cost.
		TInlineComponentArray<UOrbitalLocalISM*> Batches(Room);
		for (UOrbitalLocalISM* Batch : Batches)
			if (Batch->IsPhysicsStateCreated() || Batch->IsCollisionEnabled())
				Batch->RecreatePhysicsState();
	}
	if (bOpen)
	{
		if (bExitOpen && !ExitTunnelActor.IsValid()) EnsureExitTunnel();
		return;
	}

	// Add the external Arrival west port and the sealed post-clear Gate side port
	// only to the construction copy. The playable graph stays untouched.
	ER::Sanctum::FFloor BuildPlan = Layout;
	BuildPlan.Rooms[0].Doors |= 1 << 2;
	if (ExitPlan.IsValid() && BuildPlan.Rooms.IsValidIndex(BuildPlan.Exit))
		BuildPlan.Rooms[BuildPlan.Exit].Doors |= 1 << ExitPlan.GateWallDir;
	const ER::Sanctum::FSanctumStructure Structure(BuildPlan);
	AActor* Section = Host->GetWorld()->SpawnActor<AActor>();
	if (!Section) return;
	Section->SetActorEnableCollision(NeedsCollision(Sections.Num(), false));
	auto* Root = NewObject<USceneComponent>(Section);
	Section->SetRootComponent(Root);
	Root->SetMobility(EComponentMobility::Movable);
	Root->SetupAttachment(Host->GetRootComponent());
	Root->SetRelativeLocation(Arrival());
	Root->RegisterComponent();

	ER::Sanctum::FSanctumBuilder Builder(Section, UOrbitalLocalISM::StaticClass(), true);
	Structure.BuildSection(Builder, Sections.Num());
	Builder.Flush();
	// The streaming builder is discarded after this section. Keep the
	// monolith records here so the shared encounter can spawn the same
	// landmarks as the standalone test scene once the floor is ready.
	if (Sections.IsEmpty()) MonolithSpawns.Reset();
	MonolithSpawns.Append(Builder.MonolithSpawns);
	Sections.Add(Section);
	if (Sections.Num() == Structure.NumSections())
	{
		SetOpen(true);
		if (bExitOpen) EnsureExitTunnel();
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary ready seed=%d rooms=%d links=%d exitFace=%d exitCoord=%.0f"),
			Layout.Seed, Layout.Rooms.Num(), Layout.Links.Num(), ExitPlan.Face, ExitPlan.TrenchCoord);
	}
}
