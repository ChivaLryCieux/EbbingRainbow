#include "Orbital/Oasis/OrbitalOasisHall.h"
#include "Environment/ERLightFilaments.h"
#include "Campaign/World/ERNPCActor.h"
#include "Orbital/Framework/OrbitalLocalISM.h"
#include "Orbital/World/OrbitalTerrainMesh.h"
#include "Engine/World.h"
#include "Components/ArrowComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Orbital/Oasis/OrbitalHabitat.h"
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
	const FName HallShellTag(TEXT("OasisHallShell"));

	// Remove from the play-world copies only. The PCG asset and authored forest stay intact.
	void ClearHallSite(AOrbitalHabitat& Habitat, const FTransform& Hall, const FOrbitalHallShape& Shape)
	{
		auto ShouldClearTree = [&Shape](const FVector& Local, double Margin)
		{
			if (Shape.InClearing(Local, Margin)) return true;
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
#if WITH_EDITOR
	RefreshShapePreview();
#endif
	ApplyFinishes();
	UpdateGuideRobotPreview();
}

#if WITH_EDITOR
void AOrbitalOasisHall::RefreshShapePreview()
{
	if (!Interior || !GetWorld() || GetWorld()->IsGameWorld() || Shape == BuiltShape) return;
	// Leave the interior, custom light transforms, home marker and NPC intact.
	TInlineComponentArray<UPrimitiveComponent*> Parts(this);
	for (auto* Part : Parts)
		if (Part->ComponentHasTag(HallShellTag)) Part->DestroyComponent();
	BuildShell();
	ApplyFinishes();
}

void AOrbitalOasisHall::PostEditUndo()
{
	Super::PostEditUndo();
	RefreshShapePreview();
}

void AOrbitalOasisHall::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	RefreshShapePreview();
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
	ClearHallSite(Habitat, GetActorTransform(), Shape);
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

namespace HallFacade
{
	// The parameter across a wing runs from the central lancet to the eave.
	// Along runs from the entrance to the apse. All dimensions are local cm.
	constexpr int32 Across = 48, Along = 48;
	constexpr double Sill = OrbitalHall::Threshold + 1200.;
	constexpr double Foot = OrbitalHall::Threshold - 1300.;
	constexpr double RearReveal = 160.;
	constexpr double FrontCorner = 4010.;
	constexpr double GlassInset = 100.;
	// End the skylight on a complete row of the vault. The remaining rows
	// form the solid horizontal return across the full width of the apse.
	constexpr int32 LightRows = Along - 6;
	constexpr double CrownStart = double(LightRows)/Along;

	// Share vertices inside a patch for smooth shading. Separate patches give
	// the formwork a crisp edge at the eaves, reveals and window sills.
	struct FSurface
	{
		TArray<FVector> Points, Normals;
		TArray<int32> Indices;
		TArray<FProcMeshTangent> Tangents;

		template<class F>
		void Patch(int32 Columns, int32 Rows, double Orientation, F Sample)
		{
			const int32 Start = Points.Num(), Stride = Columns + 1;
			for (int32 J = 0; J <= Rows; ++J)
			for (int32 I = 0; I <= Columns; ++I)
			{
				const int32 A = Points.Add(Sample(double(I)/Columns, double(J)/Rows));
				if (I && J)
				{
					const int32 B = A-Stride-1, C = A-Stride, D = A-1;
					if (Orientation > 0.) Indices.Append({B, A, C, B, D, A});
					else Indices.Append({B, C, A, B, A, D});
				}
			}
			for (int32 J = 0; J <= Rows; ++J)
			for (int32 I = 0; I <= Columns; ++I)
			{
				const int32 K = Start + J*Stride + I;
				const FVector U = Points[K+(I<Columns)] - Points[K-(I>0)];
				const FVector V = Points[K+(J<Rows ? Stride : 0)] - Points[K-(J>0 ? Stride : 0)];
				Normals.Add((U ^ V).GetSafeNormal() * Orientation);
				Tangents.Emplace(U.GetSafeNormal(), Orientation < 0.);
			}
		}

		void Install(AActor& Owner, FName Tag, UMaterialInterface* Material, bool bPreview, bool bGlass = false) const
		{
			auto* Mesh = NewObject<UOrbitalTerrainMesh>(&Owner, NAME_None,
				RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
#if WITH_EDITORONLY_DATA
			Mesh->bIsEditorOnly = bPreview;
#endif
			Mesh->ComponentTags.Add(Tag);
			Mesh->ComponentTags.Add(HallShellTag);
			Mesh->SetupAttachment(Owner.GetRootComponent());
			Mesh->SetMobility(EComponentMobility::Movable);
			Mesh->SetCanEverAffectNavigation(false);
			Mesh->SetGenerateOverlapEvents(false);
			Mesh->SetCastShadow(!bGlass);
			if (bGlass)
			{
				Mesh->SetAffectDistanceFieldLighting(false);
				Mesh->SetVisibleInRayTracing(false);
			}
			Mesh->SetCollisionProfileName(bPreview ? UCollisionProfile::NoCollision_ProfileName : UCollisionProfile::BlockAll_ProfileName);
			if (!bPreview) Mesh->IdentifySurface(Points, Indices);
			Mesh->bUseComplexAsSimpleCollision = true;
			Mesh->bUseAsyncCooking = false;
			Mesh->CreateMeshSection_LinearColor(0, Points, Indices, Normals, {}, {}, Tangents, !bPreview, false);
			Mesh->SetMaterial(0, Material);
			Mesh->RegisterComponent();
		}
	};

	struct FShell
	{
		FSurface Concrete, Glass;

		explicit FShell(const FOrbitalHallShape& Shape)
			: Peak(Shape.SpireHeight*100.), WingExponent(Shape.WingExponent),
			  CrownDepth(Shape.CrownDepth*100.), MouthHalfWidth(Shape.SkylightWidth*50.),
			  FlareCm(Shape.FootFlare*100.) {}

		const double Peak, WingExponent, CrownDepth, MouthHalfWidth, FlareCm;

		double Rise(double Z) const
		{
			return FMath::Clamp((Z-Sill)/(Peak-Sill), 0., 1.);
		}

		// The jambs meet the existing 12 m portal exactly, then lean back and
		// narrow to a 1.9 m opening. The rear slit has parallel edges.
		FVector Window(bool bFront, double Z) const
		{
			const double T = Rise(Z);
			return bFront ? FVector(4450.-350.*T, 600.-505.*T, Z)
				: FVector(-OrbitalHall::Half + RearReveal, 95., Z);
		}

		FVector Gable(bool bFront, double T, double Z) const
		{
			const double W = FMath::Pow(T, 1.55);
			FVector Edge = Window(bFront, Z);
			if (!bFront)
				return {-OrbitalHall::Half, FMath::Lerp(Edge.Y, OrbitalHall::Half, W), Z};
			// Leave the width of the two projecting piers out of the wing skins.
			Edge.Y += FMath::Lerp(158., 88., Rise(Z));
			Edge.X += 235.*(1.-Rise(Z));
			return {FMath::Lerp(Edge.X, FrontCorner, W) - 480.*FMath::Sin(UE_PI*W),
				FMath::Lerp(Edge.Y, OrbitalHall::Half, W), Z};
		}

		// Use the same deformation on both faces of each arris, the glass band
		// and its mullions. Keep the central entrance and rear slit plumb.
		FVector Flare(FVector P) const
		{
			using namespace OrbitalHall;
			const double W = FMath::Clamp((FMath::Abs(P.Y)-800.)/(Half-800.), 0., 1.);
			const double D = FMath::Clamp((FrontCorner-P.X)/(FrontCorner+Half), 0., 1.);
			const double Shoulder = FMath::Lerp(3750., Peak, D*D);
			const double Fall = FMath::Clamp((Shoulder-P.Z)/(Shoulder+800.), 0., 1.);
			const double Spread = FlareCm * FMath::Pow(W, 1.5) * FMath::Pow(Fall, 2.4);
			P.X += Spread * (1.-2.*D);
			P.Y += FMath::Sign(P.Y) * Spread * (1.-D*(1.-D));
			return P;
		}

		double Height(double T, double D) const
		{
			// Tangent to the broad rear crown, with the steepest sweep two
			// thirds of the way back rather than at the very last row.
			const double Q = FMath::Min(D/CrownStart, 1.);
			const double Shoulder = 2650. + (Peak-2650.)*FMath::Pow(1.-T, WingExponent);
			return FMath::Lerp(Shoulder, Peak, Q*Q*Q*(4.-3.*Q))
				+ 1100.*FMath::Pow(1.-Q, 5.)*FMath::Pow(T, 7.);
		}

		FVector Vault(double T, double D) const
		{
			using namespace OrbitalHall;
			// The widening mouth displaces the whole cross-section. The outer
			// edge remains common to the roof and the longitudinal wall.
			const double Q = FMath::Min(D/CrownStart, 1.);
			const double W = FMath::Pow(T, 1.55);
			const FVector Front = Gable(true, T, Height(T, 0.));
			const double Throat = Gable(true, 0., Peak).Y;
			const double Bell = .12*Q + .34*Q*Q + .54*FMath::Pow(Q, 5.);
			const double Edge = FMath::Lerp(Throat, MouthHalfWidth, Bell);
			const double X = FMath::Lerp(Front.X, CrownDepth-Half, Q)
				- CrownDepth*FMath::Max(0., (D-CrownStart)/(1.-CrownStart));
			const double Y = FMath::Lerp(Edge, Half, W)
				+ (1.-Q)*(Front.Y-FMath::Lerp(Throat, Half, W))
				- 380.*FMath::Square(FMath::Sin(UE_PI*Q))*T*T;
			return {X, Y, Height(T, D)};
		}

		// Each pier has a deep inner return, two chamfers and an exposed
		// outer flank. Its back edge meets the wing, including the slot.
		void FrontPier(double S, double Bottom, double Top, double Inset)
		{
			auto Profile = [&](double Z, int32 Corner)
			{
				const FVector Pane = Window(true, Z);
				const FVector Wing = Gable(true, 0., Z);
				const double Nose = Pane.X + FMath::Lerp(410., 270., Rise(Z));
				constexpr double Bevel = 18.;
				switch (Corner)
				{
				case 0: return FVector(Bottom < Sill ? OrbitalHall::Half : Pane.X, S*Pane.Y, Z);
				case 1: return FVector(Nose-Bevel, S*Pane.Y, Z);
				case 2: return FVector(Nose, S*(Pane.Y+Bevel), Z);
				case 3: return FVector(Nose, S*(Wing.Y-Bevel), Z);
				case 4: return FVector(Nose-Bevel, S*Wing.Y, Z);
				default: return FVector(Wing.X*(1.-Inset), S*Wing.Y, Z);
				}
			};
			for (int32 I = 0; I < 5; ++I)
				Concrete.Patch(1, 1, S, [=](double U, double V)
				{
					return Profile(FMath::Lerp(Bottom, Top, V), I + int32(U));
				});
			if (Top == Peak)
			{
				Concrete.Patch(3, 1, -S, [&](double U, double V)
				{
					FVector P = Profile(Peak, 1 + FMath::RoundToInt(3.*U));
					if (V == 0.) P.X = Window(true, Peak).X;
					return P;
				});
			}
		}

		// Wrap one recessed ribbon around the four walls. Each reveal
		// returns into the glass plane, including the turns at the corners.
		template<class F, class G>
		void Wall(int32 Steps, double Facing, F Point, G Heights, bool bEnd)
		{
			auto Row = [&](double U, int32 Level, double Depth)
			{
				const FVector H = Heights(U); // lower reveal, upper reveal, roof
				const double Z = Level < 0 ? Foot : Level == 0 ? FMath::Min(Sill, H.X*.75) : H[Level-1];
				FVector P = Point(U, Z);
				P.X *= 1.-Depth;
				P.Y *= 1.-Depth*(bEnd ? U : 1.);
				return P;
			};
			auto Strip = [&](FSurface& Surface, int32 Low, int32 High, double From, double To)
			{
				// Identical vertical knots at all four corners prevent cracks
				// after bending. The side ribbon drops below the entrance sill.
				const int32 Rows = Low == High ? 1 : High == 3 ? 32 : High == 2 ? 4 : 12;
				Surface.Patch(Steps, Rows, Facing, [&](double U, double V)
				{
					return Flare(FMath::Lerp(Row(U, Low, From), Row(U, High, To), V));
				});
			};
			Strip(Concrete, -1, 0, 0., 0.);
			Strip(Concrete, 0, 1, 0., 0.);
			Strip(Concrete, 1, 1, 0., .03);
			Strip(Glass, 1, 2, .02, .02);
			Strip(Concrete, 2, 2, .03, 0.);
			Strip(Concrete, 2, 3, 0., 0.);
		}
	};
}

void AOrbitalOasisHall::BuildShell()
{
	using namespace OrbitalHall;
	using namespace HallFacade;
	enum EFinish { Ivory, Basalt, Gold, Amber, Count };
	TArray<FTransform> Parts[Count][2];
	auto Box = [&](EFinish Finish, FVector P, FVector Size, bool bSolid = false, FQuat Q = FQuat::Identity)
	{
		Parts[Finish][bSolid].Emplace(Q, P, Size*.01);
	};
	auto Bar = [&](EFinish Finish, FVector A, FVector B, double Width)
	{
		Box(Finish, (A+B)*.5, {(B-A).Size()+1., Width, Width}, false, FRotationMatrix::MakeFromX(B-A).ToQuat());
	};

	constexpr double H = Half;
#if WITH_EDITOR
	BuiltShape = Shape;
#endif
	FShell Shell(Shape);
	const double Peak = Shell.Peak;
	const double RearHead = Peak - 550.;
	Box(Basalt, {0., 0., (Foot-65.)*.5}, {7400., 7400., -65.-Foot}, true);
	Box(Basalt, {(Cut+H)*.5, 0., (Foot+Threshold-140.)*.5}, {H-Cut, 1200., Threshold-140.-Foot}, true);

	// Twin concrete sails over the intact interior, separated by a skylight.
	for (double S : {-1., 1.})
	{
		const FVector Mirror(1., S, 1.);
		Shell.Concrete.Patch(Across, Along, S, [&](double T, double D) { return Shell.Flare(Shell.Vault(T, D))*Mirror; });
		auto Side = [&](double D, double Z)
		{
			FVector P = Shell.Vault(1., D)*Mirror;
			P.Z = Z;
			return P;
		};
		auto SideHeights = [&](double D)
		{
			const double Bow = FMath::Square(FMath::Sin(UE_PI*D));
			return FVector(1990.-1510.*Bow, 2040.-910.*Bow, Shell.Height(1., D));
		};
		Shell.Wall(Along, S, Side, SideHeights, false);
		for (int32 I = 1; I < Along; ++I)
		{
			const double D = double(I)/Along;
			const FVector Heights = SideHeights(D);
			const FVector Inset(.984, .984, 1.);
			Bar(Gold, Shell.Flare(Side(D, Heights.X)*Inset), Shell.Flare(Side(D, Heights.Y)*Inset), I%4 ? 9. : 22.);
		}

		for (bool bFront : {true, false})
		{
			const double Sign = bFront ? 1. : -1.;
			Shell.Wall(Across, S*Sign,
				[&](double T, double Z) { return Shell.Gable(bFront, T, Z)*Mirror; },
				[&](double T)
				{
					const double W = FMath::Pow(T, 1.55);
					return FVector(2440.-450.*W, 2570.-530.*W, Shell.Height(T, bFront ? 0. : 1.));
				}, true);

			auto Reveal = [&](double Bottom, double Top, double Inset)
			{
				if (bFront)
				{
					Shell.FrontPier(S, Bottom, Top, Inset);
					return;
				}
				Shell.Concrete.Patch(1, 1, S, [&](double U, double V)
				{
					FVector P = Shell.Window(false, FMath::Lerp(Bottom, Top, V))*Mirror;
					P.X = FMath::Lerp(-H*(1.-Inset), P.X, U);
					return P;
				});
			};
			Reveal(Foot, Sill, 0.);
			Reveal(Sill, 2440., 0.);
			Reveal(2440., 2570., .03);
			Reveal(2570., bFront ? Peak : RearHead, 0.);
		}
	}

	// Clear glazing with an unobstructed view through the high nave.
	for (bool bFront : {true, false})
	{
		const double Sign = bFront ? 1. : -1.;
		const double Base = bFront ? Sill : Foot, Top = bFront ? Peak : RearHead;
		auto Pane = [&](double U, double V)
		{
			FVector P = Shell.Window(bFront, FMath::Lerp(Base, Top, V));
			P.Y *= 2.*U-1.;
			return P;
		};
		Shell.Glass.Patch(1, 1, Sign, Pane);
		if (!bFront)
		{
			// Return the top of the rear light into a continuous square parapet.
			Shell.Concrete.Patch(1, 1, 1., [&](double U, double V)
			{
				return Pane(U, 1.) - FVector(RearReveal*(1.-V), 0., 0.);
			});
			Shell.Concrete.Patch(1, 1, -1., [&](double U, double V)
			{
				return Pane(U, 1.) + FVector(-RearReveal, 0., V*(Peak-RearHead));
			});
			for (int32 I = 1; I < 18; ++I)
				Bar(Gold, Pane(0., I/18.), Pane(1., I/18.), 10.);
			continue;
		}

		// Fine bronze glazing bars and a diminishing chain of diamond tracery.
		auto FramePoint = [&](double U, double V) { return Pane(U,V)+FVector(Sign*18., 0., 0.); };
		for (double U : {.03, .25, .5, .75, .97})
			Bar(Gold, FramePoint(U, 0.), FramePoint(U, 1.), U == .5 ? 18. : 10.);
		constexpr int32 Lights = 9;
		for (int32 I = 0; I < Lights; ++I)
		{
			auto Level = [&](double Index) { return 1.-FMath::Pow(1.-Index/Lights, 1.45); };
			const double A = Level(I), B = Level(I+1), Mid = (A+B)*.5;
			Bar(Gold, FramePoint(0., A), FramePoint(1., A), 14.);
			for (double U : {.03, .97})
			{
				const FVector Lift(Sign*28., 0., 0.);
				const FVector Node = FramePoint(U, Mid)+Lift;
				Bar(Ivory, FramePoint(.5, A)+Lift, Node, 25.);
				Bar(Ivory, Node, FramePoint(.5, B)+Lift, 25.);
			}
		}
		Bar(Amber, FramePoint(.5, .01)+FVector(Sign*12., 0., 0.),
			FramePoint(.5, .99)+FVector(Sign*12., 0., 0.), 6.);
	}
	// Cut the fan of clear glass into the crown. Its two cheeks and the
	// transverse returns close the metre-deep recess on all four sides.
	auto Ridge = [&](double U, double D)
	{
		FVector P = Shell.Vault(0., D);
		P.Y *= 2.*U-1.;
		return P;
	};
	auto Skylight = [&](double U, double V)
	{
		return Ridge(U, V*CrownStart) - FVector(0., 0., GlassInset);
	};
	Shell.Glass.Patch(1, LightRows, 1., Skylight);
	TArray<FVector> LightShafts;
	for (int32 Row : { 6, 12, 18, 26, 32, 36, 40 })
	{
		const double U = .5 + .28 * FMath::Sin(Row * 1.7);
		LightShafts.Add(Skylight(U, double(Row) / LightRows));
	}
	UERLightFilaments::Skylight(RootComponent, LightShafts, HallShellTag);
	for (double Edge : {0., 1.})
	{
		Shell.Concrete.Patch(LightRows, 1, 1.-2.*Edge, [&](double U, double V)
		{
			return Skylight(Edge, U) + FVector(0., 0., V*GlassInset);
		});
		Shell.Concrete.Patch(1, 1, 2.*Edge-1., [&](double U, double V)
		{
			return Skylight(U, Edge) + FVector(0., 0., V*GlassInset);
		});
	}
	Shell.Concrete.Patch(1, Along-LightRows, 1., [&](double U, double V)
	{
		return Ridge(U, FMath::Lerp(CrownStart, 1., V));
	});
	for (int32 I = 1; I < LightRows; I += 2)
		Bar(Gold, Skylight(0., double(I)/LightRows), Skylight(1., double(I)/LightRows), 16.);

	// Projecting portal head under the central window.
	Box(Ivory, {H+230., 0., Sill+48.}, {460., 1200., 96.}, true);
	Box(Gold, {H+462., 0., Sill+8.}, {9., 1200., 16.});
	Box(Amber, {H+468., 0., Sill+8.}, {4., 1140., 4.});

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

	const bool bPreview = !GetWorld() || !GetWorld()->IsGameWorld();
	auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	const TCHAR* Paths[Count] = {
		TEXT("/Game/Orbital/Materials/MI_HallPrecast.MI_HallPrecast"),
		TEXT("/Game/Orbital/Materials/M_OrbitalAshlar.M_OrbitalAshlar"),
		TEXT("/Game/Orbital/Materials/M_OrbitalInlay.M_OrbitalInlay"),
		TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow")
	};
	for (int32 I = 0; I < Count; ++I)
	{
		auto* Material = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, Paths[I]), this);
		if (!ensure(Material)) continue;
		if (I == Ivory)
		{
			Stone = Material;
			Shell.Concrete.Install(*this, TEXT("HallVault"), Material, bPreview);
		}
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
			auto* Batch = NewObject<UOrbitalLocalISM>(this, NAME_None, RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
#if WITH_EDITORONLY_DATA
			Batch->bIsEditorOnly = bPreview;
#endif
			Batch->ComponentTags.Add(HallShellTag);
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
	auto* Glass = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_HallClearGlass.M_HallClearGlass"));
	if (ensure(Glass)) Shell.Glass.Install(*this, TEXT("HallGlass"), Glass, bPreview, true);
}
