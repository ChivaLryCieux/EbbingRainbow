#include "Orbital/Player/OrbitalSkiffTrail.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#if WITH_EDITOR
#include "Containers/Ticker.h"
#include "EditorSupportDelegates.h"
#endif

UOrbitalSkiffTrail::UOrbitalSkiffTrail(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetAbsolute(true, true, true);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	SetCastShadow(false);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
		TEXT("/Game/Orbital/Skiff/M_SkiffContact.M_SkiffContact"));
	SetMaterial(0, Material.Object);
}

void UOrbitalSkiffTrail::ResetTrail()
{
	Fragments.Reset();
	Frame.Reset();
	SetVisibility(false);
	SetComponentTickEnabled(false);
}

void UOrbitalSkiffTrail::Emit(AActor* SurfaceFrame, const FVector& Point, const FVector& Normal,
	const FVector& Slide, const FVector& Gravity, float Strength, bool bGround, bool bStrike)
{
	if (Frame.Get() != SurfaceFrame) ResetTrail();
#if WITH_EDITOR
	const bool bNewPreview = bIsEditorOnly && Fragments.IsEmpty();
#endif
	Frame = SurfaceFrame;
	const FTransform Basis = SurfaceFrame ? SurfaceFrame->GetActorTransform() : FTransform::Identity;
	const FVector P = Basis.InverseTransformPosition(Point);
	if (Fragments.IsEmpty()) Origin = P;
	const FVector Up = Basis.InverseTransformVectorNoScale(Normal);
	FVector Along = Basis.InverseTransformVectorNoScale(Slide).GetSafeNormal();
	FVector Side;
	if (Along.IsNearlyZero()) Up.FindBestAxisVectors(Along, Side);
	else Side = (Up ^ Along).GetSafeNormal();
	const FVector G = Basis.InverseTransformVectorNoScale(Gravity);
	const int32 Sparks = FMath::RoundToInt((bStrike ? 19.f : 6.f) * Strength) + 2;
	const int32 Dust = bGround ? (bStrike ? 8 : 3) : 0;
	const int32 Excess = Fragments.Num() + Sparks + Dust - Capacity;
	if (Excess > 0) Fragments.RemoveAt(0, Excess, EAllowShrinking::No);
	for (int32 I = 0; I < Sparks + Dust; ++I)
	{
		const bool bDust = I >= Sparks;
		const double Spread = bDust ? 150. : 460.;
		const double Lift = bDust ? Random.FRandRange(42, 115) : Random.FRandRange(75, 410);
		const double Drift = FMath::Min(Slide.Size() * .18, bDust ? 250. : 1150.);
		const FVector Velocity = Up * Lift + Side * Random.FRandRange(-Spread, Spread)
			+ Along * (Drift + Random.FRandRange(-Spread, Spread));
		FFragment& F = Fragments.AddDefaulted_GetRef();
		F.Position = P - Origin + Up * (bDust ? 11. : 3.) + Side * Random.FRandRange(-14, 14);
		F.Velocity = Velocity * (.48 + .72 * Strength);
		F.Acceleration = bDust ? FVector::ZeroVector : G;
		F.Age = 0.f;
		F.Lifetime = bDust ? Random.FRandRange(.58f, 1.12f) : Random.FRandRange(.12f, .43f);
		F.Radius = bDust ? Random.FRandRange(45.f, 100.f) : Random.FRandRange(.7f, 1.9f);
		F.Strength = Strength;
		F.bDust = bDust;
	}
#if WITH_EDITOR
	// A non-realtime editor viewport may never tick the level. Drive this
	// transient preview independently without changing viewport settings.
	if (bIsEditorOnly)
	{
		if (bNewPreview)
		{
			UpdateDebris(.045f);
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float Dt)
			{
				UpdateDebris(FMath::Min(Dt, .1f));
				FEditorSupportDelegates::RedrawAllViewports.Broadcast();
				if (!Fragments.IsEmpty()) return true;
				DestroyComponent();
				return false;
			}));
		}
		return;
	}
#endif
	SetComponentTickEnabled(true);
}

void UOrbitalSkiffTrail::TickComponent(float Dt, ELevelTick TickType, FActorComponentTickFunction* Tick)
{
	Super::TickComponent(Dt, TickType, Tick);
	UpdateDebris(Dt);
}

void UOrbitalSkiffTrail::UpdateDebris(float Dt)
{
	Fragments.RemoveAll([Dt](FFragment& F) { F.Age += Dt; return F.Age >= F.Lifetime; });
	if (Fragments.IsEmpty() || Frame.IsStale())
	{
		ResetTrail();
		return;
	}

	const FTransform Basis = Frame.IsValid() ? Frame->GetActorTransform() : FTransform::Identity;
	const FVector Center = Basis.TransformPosition(Origin);
	SetWorldLocationAndRotation(Center, Basis.GetRotation());
	const AActor* Owner = GetOwner();
	FVector Eye = Owner
		? (Center + Owner->GetActorUpVector() * 220. - Owner->GetActorForwardVector() * 750.)
		: (Center + FVector(-750., 0., 220.));
	if (const UWorld* World = GetWorld())
	{
		if (const APlayerController* PC = World->GetFirstPlayerController())
		{
			FRotator View;
			PC->GetPlayerViewPoint(Eye, View);
		}
	}
	const FVector LocalEye = Basis.InverseTransformVectorNoScale(Eye - Center);
	Vertices.Reset(Capacity * 4);
	Colors.Reset(Capacity * 4);
	// Draw dust first, so hot fragments can still be seen through the plume.
	for (bool bDust : {true, false})
	{
		for (FFragment& F : Fragments)
		{
			if (F.bDust != bDust) continue;
			F.Velocity += F.Acceleration * Dt;
			F.Velocity *= FMath::Exp(-(bDust ? 2.6f : .65f) * Dt);
			F.Position += F.Velocity * Dt;
			const float T = F.Age / F.Lifetime;
			const FVector View = (LocalEye - F.Position).GetSafeNormal();
			FVector X, Y;
			FLinearColor Color;
			if (bDust)
			{
				View.FindBestAxisVectors(X, Y);
				X *= F.Radius * (.4f + 1.45f * T);
				Y *= F.Radius * (.32f + T);
				Color = FLinearColor(.031f,.027f,.022f, (.14f + .27f * F.Strength) * (1.f-T) * FMath::Min(1.f,T*9.f));
			}
			else
			{
				const FVector Projected = FVector::VectorPlaneProject(F.Velocity, View);
				X = Projected.GetSafeNormal() * FMath::Clamp(Projected.Size() * .023, 3., 36.);
				Y = (View ^ X).GetSafeNormal() * F.Radius;
				Color = FLinearColor(1.f, .12f + .63f * (1.f-T), .02f + .23f * FMath::Square(1.f-T), 1.f-T*T);
			}
			Vertices.Append({F.Position-X-Y, F.Position+X-Y, F.Position+X+Y, F.Position-X+Y});
			Colors.Append({Color, Color, Color, Color});
		}
	}
	// A single fixed index buffer. Unused quads collapse to zero area.
	Vertices.AddZeroed(Capacity * 4 - Vertices.Num());
	Colors.AddZeroed(Capacity * 4 - Colors.Num());
	if (!GetNumSections())
	{
		TArray<int32> Indices;
		TArray<FVector2D> UV;
		for (int32 I = 0; I < Capacity * 4; I += 4)
		{
			Indices.Append({I, I+1, I+2, I, I+2, I+3});
			UV.Append({FVector2D(0,0), FVector2D(1,0), FVector2D(1,1), FVector2D(0,1)});
		}
		CreateMeshSection_LinearColor(0, Vertices, Indices, {}, UV, Colors, {}, false, false);
	}
	else
	{
		UpdateMeshSection_LinearColor(0, Vertices, {}, {}, Colors, {}, false);
	}
	SetVisibility(true);
}
