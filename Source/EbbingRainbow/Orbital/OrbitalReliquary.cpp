#include "Orbital/OrbitalReliquary.h"
#include "Orbital/OrbitalBuilder.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Orbital/OrbitalLocalISM.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "Sanctum/Architecture/SanctumRoomRegistry.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERLog.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

void FOrbitalBuilder::BuildReliquary(int32 Seed, const FOrbitalKeplerOrbit& Orbit, const FTransform& InitialPose)
{
	AOrbitalOrbitPivot* Pivot = SpawnPivot(InitialPose);
	if (!Pivot) return;
	BeginBodyBuild(Pivot);
	ReliquaryShell();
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

	// First 35 m of the inlet stay weightless. The field covers the whole
	// graph including its pits, but never reaches the outside of the shell.
	Frame = FTransform(FVector(-4500, 0, -2000));
	if (AOrbitalGravityZone* Field = Zone())
	{
		Field->ConfigureZone({32000, 26800, 10500}, -FVector::UpVector, 1.25f, 40, Body.Label, Body.AccentColor);
		Body.PrimaryZone = Field;
		Body.Zones.Add(Field);
	}
	Stage.Bodies.Add(MoveTemp(Body));
	Frame = FTransform::Identity;

	// Only used while staging geometry. Its collision and visibility change together.
	auto* Door = NewObject<UStaticMeshComponent>(Pivot);
	Door->SetupAttachment(Pivot->GetRootComponent());
	Door->SetMobility(EComponentMobility::Movable);
	Door->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Door->SetMaterial(0, Materials[Gold]);
	Door->SetCanEverAffectNavigation(false);
	Door->SetGenerateOverlapEvents(false);
	Door->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Door->SetRelativeLocation({FOrbitalReliquary::BulkheadX, 0., -FOrbitalReliquary::BayHalf + ER::Sanctum::DoorHeight * .5});
	Door->SetRelativeScale3D({.8, ER::Sanctum::DoorHalf * .02, ER::Sanctum::DoorHeight * .01});
	Door->RegisterComponent();
	Stage.Reliquary.Initialize(*Pivot, *Door, Seed);
}

void FOrbitalBuilder::ReliquaryShell()
{
	// Each face uses X outward, Y across and Z up. Deep courses are solid.
	// The finer, non-blocking relief is nested inside their projected footprint.
	constexpr double H = FOrbitalReliquary::Half;
	constexpr double Cell = FOrbitalReliquary::BayHalf * 2.;
	const FVector Normals[] = {-FVector::ForwardVector, FVector::ForwardVector,
		FVector::RightVector, -FVector::RightVector, FVector::UpVector, -FVector::UpVector};
	for (int32 Face = 0; Face < 6; ++Face)
	{
		const FVector N = Normals[Face];
		const FQuat Q = FRotationMatrix::MakeFromXZ(N, Face < 4 ? FVector::UpVector : FVector::ForwardVector).ToQuat();
		Frame = FTransform(Q);
		// Four continuous perimeter rails bound a recessed 9x9 field.
		for (int32 S : {-1, 1})
		{
			Box(Basalt, {H - 1100, S * (H - 200), 0}, {2200, 400, 2*H}, true);
			Box(Basalt, {H - 1100, 0, S * (H - 200)}, {2200, 2*H - 800, 400}, true);
		}
		FRandomStream Relief(0x51A77 + Face * 997); // exterior never consumes floor RNG
		for (int32 U = -4; U <= 4; ++U)
		for (int32 V = -4; V <= 4; ++V)
		{
			if (!Face && !U && !V) continue;
			const double Y = Cell * U, Z = Cell * V;
			const bool bVoid = U % 3 == 0 && V % 3 == 0;
			const double Top = bVoid ? 38100. : Relief.RandRange(388, 396) * 100.;
			Box(Basalt, {(37800 + Top)*.5, Y, Z}, {Top-37800, Cell, Cell}, true);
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
					const double PY = CY + J*Step, PZ = CZ + K*Step;
					const bool bInset = Depth && J*K != 0;
					const EFinish Finish = !Depth && Relief.FRand() < .055f ? Ivory : Basalt;
					Box(Finish, {Base + Rise*.5, PY, PZ}, {Rise, Step*.965, Step*.965});
					if (bInset) Self(Self, Base+Rise, PY, PZ, Step*.95, Depth-1);
					else if (Depth && J == 0)
					{
						for (int32 I = -2; I <= 2; ++I)
							Box(Basalt, {Base+Rise+48, PY+I*Step*.16, PZ}, {96, Step*.105, Step*.86});
					}
				}
			};
			Carve(Carve, Top, Y, Z, Cell*.98, 1);
		}
		// Interrupted edge inlays converge on the docking face.
		for (int32 S : {-1, 1})
		{
			Box(Gold, {H+2, S*39780., 0}, {5, 65, 78000});
			if (Face >= 2)
				Box(Violet, {H+6, 0, S*39780.}, {12, 73000., 38});
			if (!Face)
			{
				Box(Violet, {H-12, 0, S*22000.}, {24, 94, 35200});
				Box(Ivory, {H-130, S*4750., 0}, {260, 700, 10800});
				Box(Cyan, {H-16, S*4460., 0}, {36, 100, 8700});
				Box(Gold, {H-140, 0, S*4750.}, {280, 8800, 700});
			}
		}
	}
	Frame = FTransform::Identity;
}

void FOrbitalBuilder::ReliquaryDock()
{
	constexpr double H = FOrbitalReliquary::Half;
	constexpr double B = FOrbitalReliquary::BayHalf;
	constexpr double End = FOrbitalReliquary::BulkheadX;
	constexpr double W = ER::Sanctum::DoorHalf, D = ER::Sanctum::DoorHeight;
	const double Stop = FOrbitalReliquary::Arrival().X - 3000.; // fixed Arrival half-width
	const double Mid = (End-H)*.5;
	// The 88 m square hangar and its walkable threshold have separate liners.
	Box(Ivory, {Mid, 0, -B-90}, {H+End, B*2, 180}, true);
	Box(Basalt, {Mid, 0, B+90}, {H+End, B*2, 180}, true);
	Box(Basalt, {End-80, 0, D*.5}, {160, B*2, 2*B-D}, true);
	for (int32 S : {-1, 1})
	{
		Box(Basalt, {Mid, S*(B+90), 0}, {H+End, 180, B*2}, true);
		Box(Basalt, {End-80, S*(B+W)*.5, -B+D*.5}, {160, B-W, D}, true);
		Box(Ivory, {End-200, S*565., -B+1480}, {80, 380, 2960});
		Box(Cyan, {End-245, S*388., -B+1480}, {12, 32, 2960});
		Box(Gold, {Mid, S*1120., -B+1}, {H+End, 28, 2});
		Box(Cyan, {Mid, S*248., -B+1}, {H+End, 7, 2});
	}
	for (int32 I = 0; I < 8; ++I)
	{
		const double X = -H + 600 + I*1350;
		for (int32 S : {-1, 1})
		{
			Box(Ivory, {X, S*(B-140), 0}, {232, 280, 2*B}, true);
			Box(Violet, {X, S*(B-290), 0}, {82, 25, 7100});
			Box(Cyan, {X, S*1240., -B+2}, {74, 240, 4});
			Box(Ivory, {X, S*2080., B-140}, {232, 4160, 280}, true);
		}
	}
	// Reuse the exact door cross-section all the way to the first room.
	const double C = (End+Stop)*.5;
	Box(Ivory, {C, 0, -B-50}, {Stop-End, 2*W+200, 100}, true);
	Box(Basalt, {C, 0, -B+D+50}, {Stop-End, 2*W+200, 100}, true);
	for (int32 S : {-1, 1})
	{
		Box(Basalt, {C, S*(W+50), -B+D*.5}, {Stop-End, 100, D}, true);
		Box(Cyan, {C, S*(W-6), -B+35}, {Stop-End, 12, 6});
	}
	for (int32 I = 0; I < 6; ++I)
		Box(Ivory, {End+250+500*I, 0, -B+D-12}, {35, W*2., 24});

	for (double X : {-36500., -31400., -27500.})
	{
		const bool bHall = X > End;
		auto* Light = NewObject<UPointLightComponent>(CurrentAttachmentOwner);
		Light->SetupAttachment(CurrentAttachmentOwner->GetRootComponent());
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetRelativeLocation({X, 0., -B+(bHall ? 360 : 1900)});
		Light->SetCastShadows(false);
		Light->SetUseInverseSquaredFalloff(false);
		Light->SetIntensity(bHall ? 3.f : 6.f);
		Light->SetAttenuationRadius(bHall ? 2100.f : 4900.f);
		Light->SetLightColor(FLinearColor(.66f, .79f, 1.f));
		Light->SetMaxDrawDistance(120000.f);
		Light->RegisterComponent();
	}
}

void FOrbitalReliquary::Initialize(AOrbitalOrbitPivot& Host, UStaticMeshComponent& Door, int32 Seed)
{
	Pivot = &Host;
	Shutter = &Door;
	Layout = ER::Sanctum::Generate(Seed);
	check(Layout.Check());
	check(Layout.Rooms[0].Hall == ER::Sanctum::EHall::Arrival && Layout.Rooms[0].Half == 3000);
	SetOpen(false);
}

bool FOrbitalReliquary::RequestLayout(int32 Seed, const FVector& LocalViewer)
{
	if (!Pivot.IsValid() || !Shutter.IsValid() || Seed <= 0 || Seed == Layout.Seed || PendingLayout.IsSet())
		return false;
	// Leave room for the suit and a docked skiff on the permanent side of
	// the shutter. Never rebuild beneath a player inside the passages.
	if (LocalViewer.GetAbsMax() <= Half + 1000. && LocalViewer.X > BulkheadX - 1000.)
		return false;
	auto Next = ER::Sanctum::Generate(Seed);
	if (!Next.Check() || Next.Rooms[0].Hall != ER::Sanctum::EHall::Arrival || Next.Rooms[0].Half != 3000)
		return false;
	PendingLayout.Emplace(MoveTemp(Next));
	SetOpen(false);
	return true;
}

void FOrbitalReliquary::SetOpen(bool bReady)
{
	bOpen = bReady;
	if (UStaticMeshComponent* Door = Shutter.Get())
	{
		Door->SetVisibility(!bReady);
		Door->SetCollisionEnabled(bReady ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly);
	}
}

void FOrbitalReliquary::Update(const FVector& LocalViewer)
{
	AOrbitalOrbitPivot* Host = Pivot.Get();
	if (!Host) return;
	// Hysteresis and a single section per tick also cover reversals mid-load.
	const double RangeSq = LocalViewer.SizeSquared();
	if (RangeSq < FMath::Square(250000.)) bLoading = true;
	if (RangeSq > FMath::Square(310000.)) bLoading = false;
	if (!bLoading || PendingLayout.IsSet())
	{
		if (bOpen) SetOpen(false);
		if (!Sections.IsEmpty())
		{
			if (AActor* Last = Sections.Pop().Get()) Last->Destroy();
		}
		if (Sections.IsEmpty() && PendingLayout.IsSet())
		{
			Layout = MoveTemp(PendingLayout.GetValue());
			PendingLayout.Reset();
		}
		return;
	}
	// ISM physics moves a separate rigid body for every blocking instance.
	// Retain the visible architecture, but only carry the nearby room bodies.
	// The dock and connecting tunnels always have collision while traversable.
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
	if (bOpen) return;

	// Add the external west port only to the construction copy. The playable
	// graph and its validation still describe exactly the original links.
	ER::Sanctum::FFloor BuildPlan = Layout;
	BuildPlan.Rooms[0].Doors |= 1 << 2;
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
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary ready seed=%d rooms=%d links=%d"),
			Layout.Seed, Layout.Rooms.Num(), Layout.Links.Num());
	}
}
