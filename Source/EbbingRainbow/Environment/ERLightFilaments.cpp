#include "Environment/ERLightFilaments.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

UERLightFilaments::UERLightFilaments(const FObjectInitializer& Init) : Super(Init)
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	bTickInEditor = false;
	SetMobility(EComponentMobility::Movable);
	SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	SetCastShadow(false);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Glow(
		TEXT("/Game/EbbingRainbow/VFX/Environment/M_ERFilament.M_ERFilament"));
	SetMaterial(0, Glow.Object);
}

UERLightFilaments* UERLightFilaments::Make(USceneComponent* Parent, ESource Source)
{
	if (!Parent || !Parent->GetOwner() || !Parent->GetWorld() || !FApp::CanEverRender()) return nullptr;
	auto* Part = NewObject<UERLightFilaments>(Parent->GetOwner(), NAME_None,
		RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
	Part->Kind = Source;
#if WITH_EDITORONLY_DATA
	Part->bIsEditorOnly = !Parent->GetWorld()->IsGameWorld();
#endif
	Part->SetupAttachment(Parent);
	Part->SetAbsolute(false, false, true);
	Part->PrimaryComponentTick.TickInterval = Source == ESource::Burst ? 0.f : 1.f / 30.f;
	Part->RegisterComponent();
	return Part;
}

UERLightFilaments* UERLightFilaments::Solar(USceneComponent* Parent, double Radius)
{
	if (!Parent) return nullptr;
	// Construction, BeginPlay and the orbital bootstrap may all request the same corona.
	for (USceneComponent* Child : Parent->GetAttachChildren())
	{
		auto* Part = Cast<UERLightFilaments>(Child);
		if (Part && Part->Kind == ESource::Sun)
		{
			Part->Size = Radius;
			Part->Refresh();
			return Part;
		}
	}
	auto* Part = Make(Parent, ESource::Sun);
	if (Part)
	{
		Part->Size = Radius;
		Part->Refresh();
	}
	return Part;
}

void UERLightFilaments::Skylight(USceneComponent* Parent, const TArray<FVector>& Apertures, FName ShellTag)
{
	if (auto* Part = Make(Parent, ESource::Glass))
	{
		Part->ComponentTags.Add(ShellTag);
		Part->Windows = Apertures;
		Part->SetCullDistance(29000.f);
		Part->Refresh();
	}
}

UERLightFilaments* UERLightFilaments::Halo(USceneComponent* Parent)
{
	auto* Part = Make(Parent, ESource::Seal);
	if (Part)
	{
		Part->SetCullDistance(16000.f);
		Part->SetVisibility(Parent->IsVisible());
		Part->Refresh();
	}
	return Part;
}

void UERLightFilaments::Shatter(USceneComponent* Parent, const FVector& Hit)
{
	if (auto* Part = Make(Parent, ESource::Burst))
	{
		Part->SetWorldLocation(Hit);
		Part->Refresh();
	}
}

void UERLightFilaments::TickComponent(float Dt, ELevelTick TickType, FActorComponentTickFunction* Tick)
{
	Super::TickComponent(Dt, TickType, Tick);
	Age += Dt;
	if (Kind == ESource::Burst && Age >= 1.05)
	{
		DestroyComponent();
		return;
	}
	if (Kind == ESource::Seal)
	{
		const bool bShow = GetAttachParent() && GetAttachParent()->IsVisible();
		if (IsVisible() != bShow) SetVisibility(bShow);
		if (!bShow) return;
	}
	// Resume at the current phase after culling, without integrating missed frames.
	UWorld* World = GetWorld();
	if (Kind != ESource::Burst && World && World->IsGameWorld() && !WasRecentlyRendered(.3f)) return;
	Refresh();
}

// Two triangles on either side of a hot spine. The outer edges fade to transparent.
void UERLightFilaments::Strand(FVector A, FVector B, FVector WidthA, FVector WidthB, FLinearColor From, FLinearColor To)
{
	const int32 I = Points.Num();
	Points.Append({A-WidthA, A, A+WidthA, B-WidthB, B, B+WidthB});
	Light.Append({From.CopyWithNewOpacity(0), From, From.CopyWithNewOpacity(0),
		To.CopyWithNewOpacity(0), To, To.CopyWithNewOpacity(0)});
	if (!GetNumSections()) Triangles.Append({I,I+1,I+3, I+1,I+4,I+3, I+1,I+2,I+4, I+2,I+5,I+4});
}

void UERLightFilaments::Crystal(FVector P, FVector Axis, double Width, FLinearColor Tint)
{
	FVector X, Y;
	Axis.GetSafeNormal().FindBestAxisVectors(X, Y);
	const int32 I = Points.Num();
	Points.Append({P+Axis, P-Axis, P+X*Width, P+Y*Width, P-X*Width, P-Y*Width});
	const FLinearColor Shade = Tint.CopyWithNewOpacity(.19f*Tint.A);
	Light.Append({Tint, Shade, Tint, Shade, Shade, Tint});
	if (!GetNumSections())
	{
		for (int32 J = 0; J < 4; ++J)
		{
			const int32 L = I+2+J, R = I+2+(J+1)%4;
			Triangles.Append({I,L,R, I+1,R,L});
		}
	}
}

void UERLightFilaments::BuildGlass()
{
	// Apertures are sampled from the same curved fan as the mullions. All rays
	// share an inclination. Keep the floor end soft, including at the portal.
	FRandomStream Rand(6731);
	for (const FVector& Top : Windows)
	{
		const FVector Foot = Top + FVector(-.105, .082, -1.) * (Top.Z - 50.);
		const FVector Ray = Top - Foot;
		for (int32 J = 0; J < 3; ++J)
		{
			const double Angle = J*UE_PI/3.;
			const FVector Axis(FMath::Cos(Angle), FMath::Sin(Angle), 0.);
			const FVector W = Axis * (J == 0 ? 58. : 135.);
			const FVector Mid = Foot + Ray * .68;
			const FLinearColor Pale(.5f,.44f,.32f, J == 0 ? .024f : .012f);
			Strand(Foot, Mid, W*2.8, W*1.35, Pale.CopyWithNewOpacity(0), Pale);
			Strand(Mid, Top, W*1.35, W, Pale, Pale.CopyWithNewOpacity(.036f));
		}
		for (int32 I = 0; I < 48; ++I)
		{
			const double Phase = Rand.FRand() * UE_TWO_PI;
			const double H = Rand.FRand();
			const double T = Phase + Age * (.13 + .17*Rand.FRand());
			const double Span = 65. + 190.*(1.-H);
			const double X = Rand.FRandRange(-1.f,1.f)*Span + 37.*FMath::Sin(T);
			const double Y = Rand.FRandRange(-1.f,1.f)*Span + 28.*FMath::Cos(T*.73);
			const FVector P = Foot + Ray*H*H + FVector(X,Y,36.*FMath::Sin(T*.54));
			const double R = Rand.FRandRange(.46f,1.55f);
			Crystal(P, FVector(.5*FMath::Sin(T),.33,1.)*R, .64*R,
				FLinearColor(.93f,.79f,.49f,.21f+.16f*FMath::Sin(2.*T)));
		}
	}
}

void UERLightFilaments::BuildSeal(bool bBurst)
{
	const double T = bBurst ? FMath::Clamp(Age/1.05, 0., 1.) : 0.;
	FRandomStream Rand(2503);
	for (int32 I = 0; I < (bBurst ? 52 : 18); ++I)
	{
		const double Phase = Rand.FRand()*UE_TWO_PI;
		const FVector Dir = Rand.VRand();
		const double A = Phase + Age*(bBurst ? 7. : .49);
		const double R = Rand.FRandRange(95.f,155.f);
		const FVector P = bBurst
			? Dir*(55. + R*3.*(1.-FMath::Square(1.-T))) - FVector(0,0,170.*T*T)
			: FVector(R*FMath::Cos(A),R*FMath::Sin(A),Dir.Z*137.+13.*FMath::Sin(3.*A));
		const FVector Axis = bBurst ? Dir + FVector(0,.2*FMath::Sin(A),0) : FVector(0,0,1);
		const double Width = (bBurst ? 8. : 2.2) * (1.-T) * Rand.FRandRange(.45f,1.25f);
		Crystal(P, Axis*Width*2.1, Width, FLinearColor(1.f,.54f,.105f, (1.-T)*(.59+.31*FMath::Cos(A))));
	}
	for (int32 I = 0; I < 3; ++I)
	{
		const FQuat Tilt(FVector::ForwardVector, .4+I*1.04);
		const double R = bBurst ? 78.+380.*FMath::Sqrt(T) : 119.+I*9.;
		const double Head = Age*1.7 + I*2.12;
		for (int32 K = 0; K < 18; ++K)
		{
			auto Arc = [&](int32 J)
			{
				const double A = Head - (bBurst ? UE_TWO_PI : 1.85)*J/18.;
				return Tilt.RotateVector(FVector(FMath::Cos(A), FMath::Sin(A), 0));
			};
			const FVector A = Arc(K), B = Arc(K+1);
			const float Fade = bBurst ? FMath::Square(1.-T) : .69f;
			const FLinearColor Gold(1.f,.52f,.08f,Fade);
			const double W = bBurst ? 13.*(1.-T) : 2.8;
			Strand(A*R,B*R,A*W,B*W,Gold.CopyWithNewOpacity(Fade*(1.f-K/18.f)),
				Gold.CopyWithNewOpacity(Fade*(1.f-(K+1)/18.f)));
		}
	}
}

void UERLightFilaments::BuildSun()
{
	// Magnetic loops with two footpoints below the photosphere. Neighbouring
	// strands share the eruption envelope but carry offset travelling knots.
	for (int32 I = 0; I < 11; ++I)
	{
		const double Phase = Age/(19.+3.*(I%5)) + I*.381966;
		const double T = Phase - FMath::FloorToDouble(Phase);
		const double Envelope = FMath::Square(FMath::Sin(UE_PI*T));
		const double Lon = I*2.4 + Age*.024435;
		const double Lat = .71*FMath::Sin(I*3.83);
		const FVector Radial(FMath::Cos(Lat)*FMath::Cos(Lon),FMath::Cos(Lat)*FMath::Sin(Lon),FMath::Sin(Lat));
		const FVector East(-FMath::Sin(Lon),FMath::Cos(Lon),0.);
		const FVector North = Radial ^ East;
		const FVector Across = East*.8 + North*(I%2 ? .6 : -.6);
		const FVector Cross = Across ^ Radial;
		for (int32 J = 0; J < 4; ++J)
		{
			FVector Prev = FVector::ZeroVector, PrevWidth = FVector::ZeroVector;
			FLinearColor Last = FLinearColor::Transparent;
			for (int32 K = 0; K <= 28; ++K)
			{
				const double U = K/28.;
				const double H = FMath::Sin(UE_PI*U);
				const double Twist = U*14.-Age*1.35+J*1.57;
				const double Rise = (.12+.035*(I%4))*Envelope;
				const FVector P = Size*(Radial*(.97+H*(Rise+.012*FMath::Cos(Twist)))
					+ Across*((.095+.018*(I%4))*FMath::Cos(UE_PI*U)+.055*H*Envelope)
					+ Cross*(.016*H*FMath::Sin(Twist)));
				const double W = Size*(J == 0 ? .023 : .0045)*(.5+.5*Envelope);
				const FVector Width = W*(J%2 ? Cross : Radial*H + Across*FMath::Cos(UE_PI*U));
				const float Hot = .57+.43*FMath::Cos(U*21.-Age*2.3+I);
				const FLinearColor C(1.f,.049f+Hot*.14f,.011f,Envelope*(J == 0 ? .14 : .64)*(.4+.6*Hot));
				if (K) Strand(Prev,P,PrevWidth,Width,Last,C);
				Prev = P;
				PrevWidth = Width;
				Last = C;
			}
		}
	}
}

void UERLightFilaments::Refresh()
{
	const int32 ExpectedVerts = (Kind == ESource::Sun) ? 7392
		: (Kind == ESource::Glass ? Windows.Num() * 324 : (Kind == ESource::Burst ? 636 : 432));
	Points.Reset(ExpectedVerts);
	Light.Reset(ExpectedVerts);
	switch (Kind)
	{
	case ESource::Sun: BuildSun(); break;
	case ESource::Glass: BuildGlass(); break;
	default: BuildSeal(Kind == ESource::Burst); break;
	}
	if (!GetNumSections())
	{
		CreateMeshSection_LinearColor(0, Points, Triangles, {}, {}, Light, {}, false, false);
		Triangles.Empty();
	}
	else
	{
		UpdateMeshSection_LinearColor(0, Points, {}, {}, Light, {}, false);
	}
}
