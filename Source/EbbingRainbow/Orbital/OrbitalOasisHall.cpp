#include "Orbital/OrbitalOasisHall.h"
#include "Campaign/ERNPCActor.h"
#include "Orbital/OrbitalLocalISM.h"
#include "Components/ArrowComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Orbital/OrbitalHabitat.h"
#include "Components/InstancedSkinnedMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Core/ERLog.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#if WITH_EDITOR
#include "StaticMeshCompiler.h"
#endif

namespace
{
	// Remove from the play-world copies only. The PCG asset and authored forest stay intact.
	void ClearHallSite(AOrbitalHabitat& Habitat, const FTransform& Hall)
	{
		auto ShouldClearTree = [](const FVector& Local, double Margin)
		{
			if (OrbitalHall::InClearing(Local, Margin)) return true;
			// Open axial forecourt vista in front of the Hall entrance (trees/shrubs only; meadow grass stays).
			return FMath::Abs(Local.Z) <= 4000.
				&& Local.X > OrbitalHall::Half
				&& Local.X <= OrbitalHall::RampEnd + 8000.
				&& FMath::Abs(Local.Y) <= 2200.;
		};
		TInlineComponentArray<UInstancedStaticMeshComponent*> Trees(&Habitat);
		for (auto* Group : Trees)
		{
			TArray<int32> Remove;
			for (int32 I = Group->GetInstanceCount() - 1; I >= 0; --I)
			{
				FTransform T;
				if (Group->GetInstanceTransform(I, T, true) &&
					ShouldClearTree(Hall.InverseTransformPosition(T.GetLocation()), 700.))
					Remove.Add(I);
			}
			if (!Remove.IsEmpty()) Group->RemoveInstances(Remove, true);
		}
		TInlineComponentArray<UInstancedSkinnedMeshComponent*> Canopy(&Habitat);
		for (auto* Group : Canopy)
		{
			TArray<FPrimitiveInstanceId> Remove;
			for (int32 I = 0; I < Group->GetInstanceCount(); ++I)
			{
				const auto Id = Group->GetInstanceId(I);
				FTransform T;
				if (Group->GetInstanceTransform(Id, T, true) &&
					ShouldClearTree(Hall.InverseTransformPosition(T.GetLocation()), 950.))
					Remove.Add(Id);
			}
			if (!Remove.IsEmpty()) Group->RemoveInstances(Remove);
		}
	}
}

AOrbitalOasisHall::AOrbitalOasisHall()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("HallRoot"));
	RootComponent->SetMobility(EComponentMobility::Movable);

	HomeMarker = CreateDefaultSubobject<UArrowComponent>(TEXT("HomeMarker"));
	HomeMarker->SetupAttachment(RootComponent);
	HomeMarker->SetRelativeLocation({OrbitalHall::SpawnX, 0., 100.});
	HomeMarker->SetHiddenInGame(true);

	// Set defaults once. Instance overrides, including component transforms, survive PIE.
	auto Fill = [&](FName Name, FVector P, float Radius, bool bWarm)
	{
		auto* Light = CreateDefaultSubobject<UPointLightComponent>(Name);
		Light->SetupAttachment(RootComponent);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetRelativeLocation(P);
		Light->SetLightingChannels(true, true, false);
		Light->SetCastShadows(false);
		Light->SetUseInverseSquaredFalloff(false);
		Light->SetIntensity(4.f);
		Light->SetAttenuationRadius(Radius);
		Light->SetLightColor(bWarm ? FLinearColor(1.f, .73f, .42f) : FLinearColor(.65f, .82f, 1.f));
		Light->SetMaxDrawDistance(24000.f);
		return Light;
	};
	PortalLight = Fill(TEXT("PortalLight"), {4010., 0., 340.}, 1150.f, true);
	CorridorLight = Fill(TEXT("CorridorLight"), {2600., 0., 360.}, 1350.f, false);
	AtriumLight = Fill(TEXT("AtriumLight"), {800., 0., 820.}, 2300.f, false);
	GalleryLight = Fill(TEXT("GalleryLight"), {-1350., 0., 780.}, 2400.f, true);
	RearLight = Fill(TEXT("RearLight"), {-2750., 0., 640.}, 1900.f, false);
	WestLight = Fill(TEXT("WestLight"), {0., -2080., 780.}, 2050.f, false);
	EastLight = Fill(TEXT("EastLight"), {0., 1200., 420.}, 1700.f, true);
}

void AOrbitalOasisHall::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	if (IsTemplate() || Interior) return;
	// Keep generated ISMs and dynamic materials out of the level package.
	auto* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Orbital/Oasis/SM_OasisHall.SM_OasisHall"));
	if (!Mesh)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Missing SM_OasisHall, using the trail spawn"));
		return;
	}
	Interior = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient | RF_DuplicateTransient);
	Interior->SetupAttachment(RootComponent);
	Interior->SetMobility(EComponentMobility::Movable);
	Interior->SetStaticMesh(Mesh);
	Interior->SetRelativeTransform(FTransform(FRotator(0., 90., 0.), {0., -OrbitalHall::DoorAxis, 0.}));
	Interior->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Interior->SetGenerateOverlapEvents(false);
	Interior->SetCanEverAffectNavigation(false);
	Interior->SetLightingChannels(false, true, false);
	Interior->RegisterComponent();
	BuildShell();
	ApplyFinishes();
	UpdateGuideRobotPreview();
}

void AOrbitalOasisHall::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyFinishes();
	UpdateGuideRobotPreview();
}

#if WITH_EDITOR
void AOrbitalOasisHall::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	UpdateGuideRobotPreview();
}
#endif

void AOrbitalOasisHall::UpdateGuideRobotPreview()
{
#if WITH_EDITOR
	if (IsTemplate() || !GetWorld() || GetWorld()->IsGameWorld())
	{
		return;
	}
	if (!bSpawnGuideRobot)
	{
		if (GuideRobotPreview)
		{
			GuideRobotPreview->SetVisibility(false, false);
		}
		return;
	}
	UStaticMesh* BotMesh = LoadObject<UStaticMesh>(nullptr, AERNPCActor::DefaultDeliveryBotMeshPath);
	if (!BotMesh)
	{
		return;
	}
	if (!GuideRobotPreview)
	{
		GuideRobotPreview = NewObject<UStaticMeshComponent>(
			this,
			NAME_None,
			RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
		GuideRobotPreview->bIsEditorOnly = true;
		GuideRobotPreview->SetupAttachment(RootComponent);
		GuideRobotPreview->SetMobility(EComponentMobility::Movable);
		GuideRobotPreview->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		GuideRobotPreview->SetGenerateOverlapEvents(false);
		GuideRobotPreview->SetCanEverAffectNavigation(false);
		GuideRobotPreview->SetHiddenInGame(true);
		GuideRobotPreview->SetCastShadow(true);
		GuideRobotPreview->RegisterComponent();
	}
	GuideRobotPreview->SetStaticMesh(BotMesh);
	GuideRobotPreview->SetVisibility(true, false);

	FTransform PoseWorld = FTransform::Identity;
	if (GetGuideRobotSpawnPose(PoseWorld))
	{
		const FTransform LocalPose = PoseWorld.GetRelativeTransform(GetActorTransform());
		const FQuat YawOffsetQ(FVector::UpVector, FMath::DegreesToRadians(GuideRobotYawOffset));
		GuideRobotPreview->SetRelativeLocation(LocalPose.GetLocation());
		GuideRobotPreview->SetRelativeRotation((LocalPose.GetRotation() * YawOffsetQ).Rotator());
		GuideRobotPreview->SetRelativeScale3D(FVector(FMath::Max(0.1f, GuideRobotScale)));
	}
#endif
}

bool AOrbitalOasisHall::GetGuideRobotSpawnPose(FTransform& OutWorld) const
{
	if (!Interior || !HomeMarker)
	{
		return false;
	}
	const FVector Up = GetActorUpVector();
	const FVector Forward = HomeMarker->GetForwardVector();
	const FVector OffsetWorld = HomeMarker->GetComponentRotation().RotateVector(GuideRobotLocalOffset);
	const FVector ProbeCenter = HomeMarker->GetComponentLocation() + OffsetWorld;

	FHitResult Hit;
	FVector GroundPoint = ProbeCenter - Up * 100.f;
	if (Interior->LineTraceComponent(Hit, ProbeCenter + Up * 60.f, ProbeCenter - Up * 350.f, FCollisionQueryParams::DefaultQueryParam)
		&& FVector::DotProduct(Hit.ImpactNormal, Up) >= 0.7f)
	{
		GroundPoint = Hit.ImpactPoint;
	}
	// 面朝玩家出生点（与 HomeMarker 朝向相反）。
	OutWorld = FTransform(FRotationMatrix::MakeFromZX(Up, -Forward).ToQuat(), GroundPoint);
	return true;
}

void AOrbitalOasisHall::ApplyFinishes()
{
	if (Stone) Stone->SetVectorParameterValue(TEXT("Tint"), StoneColor);
	if (Glow)
	{
		Glow->SetVectorParameterValue(TEXT("ColorA"), GlowColor);
		Glow->SetVectorParameterValue(TEXT("ColorB"), GlowColor * .65f);
		Glow->SetScalarParameterValue(TEXT("EmissiveStrength"), GlowStrength);
		Glow->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
	}
}

void AOrbitalOasisHall::PrepareForPlay(AOrbitalHabitat& Habitat)
{
	if (!Interior) return;
#if WITH_EDITOR
	// The game mode traces the deck before the editor's pre-play compilation barrier.
	FStaticMeshCompilingManager::Get().FinishCompilation({Interior->GetStaticMesh()});
#endif
	ClearHallSite(Habitat, GetActorTransform());
}

bool AOrbitalOasisHall::GetSpawnPose(float CapsuleHalfHeight, FTransform& OutWorld) const
{
	if (!Interior) return false;
	const FVector Up = GetActorUpVector(), P = HomeMarker->GetComponentLocation();
	FHitResult Hit;
	if (!Interior->LineTraceComponent(Hit, P+Up*30., P-Up*350., FCollisionQueryParams::DefaultQueryParam)
		|| FVector::DotProduct(Hit.ImpactNormal, Up) < .7) return false;
	OutWorld = FTransform(FRotationMatrix::MakeFromZX(Up, HomeMarker->GetForwardVector()).ToQuat(),
		Hit.ImpactPoint + Up*(CapsuleHalfHeight+8.));
	return true;
}

void AOrbitalOasisHall::BuildShell()
{
	using namespace OrbitalHall;
	enum EFinish { Ivory, Basalt, Gold, Amber, Count };
	TArray<FTransform> Parts[Count][2];
	FTransform Frame = FTransform::Identity;
	auto Box = [&](EFinish Finish, FVector P, FVector Size, bool bSolid = false, FQuat Q = FQuat::Identity)
	{
		Parts[Finish][bSolid].Add(FTransform(Q, P, Size*.01) * Frame);
	};

	// Each facade has an uninterrupted structural back. Its large recesses hold
	// two orders of stone relief, with no tiny collision edges on the walls.
	constexpr double H = Half, Bottom = Threshold - 800., Mid = Bottom + H, Top = Mid + H;
	constexpr double Skin = 240., Core = H - Skin;
	Box(Basalt, {0., 0., Bottom + 345.}, {2*Core, 2*Core, 690.}, true);
	// Deep foundation skirt seats the back wall solidly into the curved meadow end slope.
	Box(Basalt, {0., 0., Bottom - 120.}, {2*H, 2*H, 240.}, true);
	// A small overhang keeps the roof and wall caps from sharing visible planes.
	Box(Ivory, {0., 0., Top - 116.}, {2*H+8., 2*H+8., 240.}, true);
	for (int32 Face = 0; Face < 4; ++Face)
	{
		Frame = FTransform(FRotator(0., Face * 90., 0.), {0., 0., Mid});
		if (Face == 0)
		{
			// Leave a real 12 m square opening above the continuous plinth.
			for (double S : {-1., 1.})
				Box(Basalt, {Core - 100., S*2380., 0.}, {200., 3560., 2*H}, true);
			Box(Basalt, {Core - 100., 0., 1000.}, {200., 1200., 6800.}, true);
			Box(Basalt, {Core - 100., 0., -4000.}, {200., 1200., 800.}, true);
		}
		else Box(Basalt, {Core - 100., 0., 0.}, {200., 2*Core, 2*H}, true);

		for (double S : {-1., 1.})
		{
			Box(Ivory, {H - 120., S*(Face%2 ? 4080. : 4200.), 0.}, {240., Face%2 ? 160. : 400., 2*H}, true);
			Box(Gold, {H - 16., S*3990., 0.}, {18., 20., 8000.});
		}
		Box(Ivory, {H - 120., 0., 4200.}, {240., 8000., 400.}, true);
		// The centre of each 3x3 grid is a shadow well with a gold reveal.
		auto Relief = [&](auto&& Self, double X, double Y, double Z, double Span, int32 Depth) -> void
		{
			const double Cell = Span / 3., Rise = Span * .14;
			for (int32 U = -1; U <= 1; ++U)
			for (int32 V = -1; V <= 1; ++V)
			{
				const double A = Y + Cell*U, B = Z + Cell*V;
				if (!U && !V)
				{
					Box(Gold, {X+4., A, B}, {8., Cell*.95, Cell*.95});
					Box(Basalt, {X+9., A, B}, {6., Cell*.85, Cell*.85});
					if (Depth) Box(Amber, {X+14., A, B}, {5., Cell*.075, Cell*.36});
				}
				else if (Depth && U*V)
					Self(Self, X, A, B, Cell*.98, Depth-1);
				else
					Box(Ivory, {X+Rise*.5, A, B}, {Rise, Cell*.97, Cell*.97}, Depth > 0);
			}
		};
		for (int32 U = -2; U <= 2; ++U)
		for (int32 V = -2; V <= 2; ++V)
		{
			if (Face == 0 && U == 0) continue;
			Relief(Relief, Core, U*1600., V*1600., 1570., 1);
		}
		if (Face == 0)
		{
			// A single gold axis and suspended diamond distinguish the return path
			// from the other three faces, even from the opposite side of the cylinder.
			for (double S : {-1., 1.})
			{
				Box(Ivory, {Core+85., S*725., 800.}, {170., 110., 6400.}, true);
				Box(Gold, {Core+90., S*658., 800.}, {160., 24., 6400.});
				Box(Amber, {Core+22., S*42., 800.}, {42., 12., 6000.});
			}
			const FQuat Diamond(FVector::ForwardVector, UE_PI*.25);
			Box(Gold, {Core+58., 0., 0.}, {36., 910., 910.}, false, Diamond);
			Box(Basalt, {Core+106., 0., 0.}, {60., 855., 855.}, true, Diamond);
			Box(Ivory, {Core+155., 0., 0.}, {38., 530., 530.});
			Box(Gold, {Core+186., 0., 0.}, {24., 355., 355.}, false, Diamond);
			Box(Amber, {Core+206., 0., 0.}, {16., 84., 84.}, false, Diamond);
		}
	}
	Frame = FTransform::Identity;
	// Repeat the negative space of the facade in shallow inlays on the orbital approach.
	auto Crown = [&](auto&& Self, double X, double Y, double Span, int32 Depth) -> void
	{
		const double D = Span / 3.;
		Box(Gold, {X, Y, Top+5.}, {D, D, 2.});
		Box(Basalt, {X, Y, Top+7.}, {D*.89, D*.89, 2.});
		if (!Depth) return;
		Box(Ivory, {X, Y, Top+9.}, {D*.54, D*.54, 2.});
		Box(Amber, {X, Y, Top+11.}, {D*.04, D*.25, 2.});
		for (int32 U = -1; U <= 1; ++U)
		for (int32 V = -1; V <= 1; ++V)
			if (U || V) Self(Self, X+D*U, Y+D*V, D, Depth-1);
	};
	Crown(Crown, 0., 0., 8100., 2);

	// Match the authored floor to the centimetre. Close the upper passage and
	// step the jambs out from 4.8 m at the cut to 12 m at the mouth.
	Box(Basalt, {(Cut+H)*.5, 0., Threshold-70.}, {H-Cut, 1600., 140.}, true);
	for (int32 I = 0; I < 5; ++I)
	{
		const double Step = (H-Cut)/5., X = Cut + (I+.5)*Step;
		const double Width = 240.+90.*I, Height = 400.+200.*I;
		for (double S : {-1., 1.})
		{
			Box(Ivory, {X, S*(800.+Width)*.5, Threshold+Height*.5},
				{Step, 800.-Width, Height}, true);
			Box(Gold, {X+Step*.5, S*(Width+15.), Threshold+Height*.5}, {8., 30., Height});
			Box(Amber, {X+Step*.5+5., S*(Width+15.), Threshold+Height*.5}, {3., 6., Height});
			Box(Gold, {X, S*202., Threshold+1.}, {Step, 10., 2.});
		}
		Box(Basalt, {X, 0., Threshold+(1600.+Height)*.5}, {Step, 1600., 1600.-Height}, true);
		Box(Gold, {X+Step*.5, 0., Threshold+Height+15.}, {8., Width*2.+60., 30.});
	}

	// A single continuous slope ends below the trail, avoiding a lip even
	// where the curved ground meets the left and right edges at different heights.
	const FVector Start(H, 0., Threshold), End(RampEnd, 0., -810.);
	const FVector Run = End-Start;
	const FQuat Slope = FRotationMatrix::MakeFromXY(Run, FVector::RightVector).ToQuat();
	const FVector Bridge = (Start+End)*.5;
	Box(Ivory, Bridge-Slope.GetUpVector()*48., {Run.Size(), 760., 96.}, true, Slope);
	for (double S : {-1., 1.})
	{
		Box(Basalt, Bridge+FVector(0., S*350., 0.), {Run.Size(), 60., 64.}, true, Slope);
		Box(Gold, Bridge+FVector(0., S*350., 0.)+Slope.GetUpVector()*33., {Run.Size(), 35., 3.}, false, Slope);
		for (int32 I = 1; I < 10; ++I)
			Box(Amber, Start+Run*(I*.1)+FVector(0., S*350., 0.)+Slope.GetUpVector()*36., {70., 12., 4.}, false, Slope);
	}

	auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	const TCHAR* Paths[Count] = {
		TEXT("/Game/Orbital/Materials/M_OrbitalPrecast.M_OrbitalPrecast"),
		TEXT("/Game/Orbital/Materials/M_OrbitalAshlar.M_OrbitalAshlar"),
		TEXT("/Game/Orbital/Materials/M_OrbitalInlay.M_OrbitalInlay"),
		TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow")
	};
	for (int32 I = 0; I < Count; ++I)
	{
		auto* Material = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, Paths[I]), this);
		if (!ensure(Material)) continue;
		if (I == Ivory) Stone = Material;
		if (I == Amber) Glow = Material;
		if (I == Gold) Material->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.56f, .37f, .16f));
		if (I == Basalt)
		{
			Material->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.039f, .047f, .067f));
			Material->SetScalarParameterValue(TEXT("Roughness"), .34f);
		}
		for (bool bSolid : {false, true})
		{
			const auto& Instances = Parts[I][bSolid];
			if (Instances.IsEmpty()) continue;
			auto* Batch = NewObject<UOrbitalLocalISM>(this, NAME_None, RF_Transient | RF_DuplicateTransient);
			Batch->SetupAttachment(RootComponent);
			Batch->SetMobility(EComponentMobility::Movable);
			Batch->SetStaticMesh(Cube);
			Batch->SetMaterial(0, Material);
			Batch->SetCanEverAffectNavigation(false);
			Batch->SetGenerateOverlapEvents(false);
			Batch->SetCollisionProfileName(bSolid ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
			Batch->SetCastShadow(I != Amber);
			if (I == Amber)
			{
				Batch->SetAffectDistanceFieldLighting(false);
				Batch->SetVisibleInRayTracing(false);
			}
			Batch->AddInstances(Instances, false, false, false);
			Batch->RegisterComponent();
		}
	}
}
