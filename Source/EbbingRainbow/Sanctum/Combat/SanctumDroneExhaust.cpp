#include "Sanctum/Combat/SanctumDroneExhaust.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

USanctumDroneExhaust::USanctumDroneExhaust(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	SetCastShadow(false);
	bUseAsOccluder = false;
	EffectsRandom.Initialize(static_cast<int32>(GetTypeHash(this) ^ 0x5EED1234u));
}

void USanctumDroneExhaust::InitializeSeed(int32 InSeed)
{
	EffectsRandom.Initialize(InSeed);
}

void USanctumDroneExhaust::ShiftWorldOrigin(const FVector& Delta)
{
	if (Delta.IsNearlyZero())
	{
		return;
	}
	for (FParticle& P : Particles)
	{
		P.Position += Delta;
	}
}

void USanctumDroneExhaust::Emit(const FVector& Point, const FVector& Drift, bool bSpark)
{
	if (Particles.Num() >= Capacity)
	{
		return;
	}
	auto& R = EffectsRandom;
	FParticle& P = Particles.AddDefaulted_GetRef();
	P.Position = Point;
	P.Velocity = Drift + R.VRand() * (bSpark ? R.FRandRange(180.f, 610.f) : R.FRandRange(15.f, 54.f));
	P.Age = 0.f;
	P.Life = bSpark ? R.FRandRange(.12f, .46f) : R.FRandRange(.95f, 1.75f);
	P.Radius = bSpark ? R.FRandRange(1.2f, 2.7f) : R.FRandRange(48.f, 98.f);
	P.Spin = R.FRandRange(-PI, PI);
	P.Seed = uint8(R.RandRange(0, 255));
	P.bSpark = bSpark;
}

void USanctumDroneExhaust::Strike(const FVector& Point, const FVector& Normal, bool bFatal)
{
	BurstRemaining = bFatal ? .85f : .32f;
	EmitDelay = 0.f;
	for (int32 I = 0; I < (bFatal ? 18 : 7); ++I)
	{
		Emit(Point, Normal * 235.f, true);
	}
	Emit(Point, Normal * 110.f, false);
}

void USanctumDroneExhaust::Advance(float Dt, const FVector& Vent, const FVector& Airspeed, float Severity)
{
	for (int32 I = Particles.Num() - 1; I >= 0; --I)
	{
		FParticle& P = Particles[I];
		P.Age += Dt;
		if (P.Age >= P.Life)
		{
			Particles.RemoveAtSwap(I, 1, EAllowShrinking::No);
			continue;
		}
		if (P.bSpark)
		{
			P.Velocity.Z -= 980.f * Dt;
		}
		else
		{
			P.Velocity = FMath::VInterpTo(P.Velocity, FVector(15, 0, 115), Dt, 2.1f);
		}
		P.Position += P.Velocity * Dt;
	}

	BurstRemaining -= Dt;
	EmitDelay -= Dt;
	if ((BurstRemaining > 0.f || Severity > 0.f) && EmitDelay <= 0.f)
	{
		EmitDelay = BurstRemaining > 0.f ? .038f : FMath::Lerp(.18f, .052f, Severity);
		Emit(Vent, Airspeed * .19f + FVector(0, 0, 78), false);
		if (Severity > .65f && EffectsRandom.FRand() < .24f)
		{
			Emit(Vent, Airspeed * .4f, true);
		}
	}
	if (Particles.IsEmpty())
	{
		SetVisibility(false);
		return;
	}
	SetVisibility(true);
	SetWorldLocation(Vent);
	DrawBatch();
}

void USanctumDroneExhaust::DrawBatch()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC) return;
	FVector Eye;
	FRotator View;
	PC->GetPlayerViewPoint(Eye, View);
	const FRotationMatrix Camera(View);
	const FVector Right = Camera.GetUnitAxis(EAxis::Y);
	const FVector Up = Camera.GetUnitAxis(EAxis::Z);
	Particles.Sort([&Eye](const FParticle& A, const FParticle& B)
	{
		return FVector::DistSquared(A.Position, Eye) > FVector::DistSquared(B.Position, Eye);
	});

	// Reuse one section with fixed topology. Collapse unused quads to degenerate triangles.
	Vertices.Reset(Capacity * 4);
	Colors.Reset(Capacity * 4);
	for (const FParticle& P : Particles)
	{
		const float T = P.Age / P.Life;
		const FVector Center = P.Position - GetComponentLocation();
		FVector X, Y;
		if (P.bSpark)
		{
			const FVector Dir = FVector::VectorPlaneProject(P.Velocity, View.Vector()).GetSafeNormal();
			X = FVector::CrossProduct(Dir, View.Vector()) * P.Radius;
			Y = Dir * (P.Radius * 5.f);
		}
		else
		{
			const float Radius = P.Radius * (.29f + 1.55f * T);
			float S, C;
			FMath::SinCos(&S, &C, P.Spin * (1.f + .35f * T));
			X = (Right * C + Up * S) * Radius;
			Y = (Up * C - Right * S) * Radius;
		}
		Vertices.Add(Center - X - Y);
		Vertices.Add(Center + X - Y);
		Vertices.Add(Center + X + Y);
		Vertices.Add(Center - X + Y);
		const float Heat = FMath::Max(0.f, 1.f - T * 5.5f);
		const float Alpha = (P.bSpark ? 1.f : .78f) * (1.f - T*T);
		const FColor Color(uint8(255 * Heat), P.bSpark ? 255 : 0, P.Seed, uint8(255 * Alpha));
		for (int32 I = 0; I < 4; ++I) Colors.Add(Color);
	}
	Vertices.AddZeroed(Capacity * 4 - Vertices.Num());
	Colors.AddZeroed(Capacity * 4 - Colors.Num());
	if (GetNumSections() == 0)
	{
		TArray<int32> Indices;
		TArray<FVector2D> UV;
		for (int32 I = 0; I < Capacity * 4; I += 4)
		{
			Indices.Append({I, I + 1, I + 2, I, I + 2, I + 3});
			UV.Append({{0, 0}, {1, 0}, {1, 1}, {0, 1}});
		}
		CreateMeshSection(0, Vertices, Indices, {}, UV, Colors, {}, false);
	}
	else
	{
		UpdateMeshSection(0, Vertices, {}, {}, Colors, {});
	}
}
