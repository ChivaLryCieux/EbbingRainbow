#include "Orbital/World/OrbitalProjectileTargets.h"
#include "Orbital/Structures/OrbitalMonolithCube.h"
#include "Orbital/World/OrbitalSceneBuilder.h"
#include "Orbital/Combat/OrbitalTargetCore.h"
#include "Engine/World.h"

void FOrbitalProjectileTargets::Rebuild(const AOrbitalStageActor& Stage)
{
	Reset();
	auto IndexTargets = [&](const auto& Targets, TArray<int32> FGroup::* Indices)
	{
		for (int32 I = 0; I < Targets.Num(); ++I)
		{
			const auto* Target = Targets[I].Get();
			if (!IsValid(Target)) continue;
			const auto* Body = Stage.FindBodyForActor(Target);
			if (!Body) continue;

			FGroup* Group = Groups.FindByPredicate([Body](const FGroup& G) { return G.BodyIndex == Body->BodyIndex; });
			if (!Group)
			{
				Group = &Groups.AddDefaulted_GetRef();
				Group->BodyIndex = Body->BodyIndex;
			}
			(Group->*Indices).Add(I);
			// Rigid attachment keeps this distance invariant under revolution and spin.
			const double Distance = FVector::Dist(Target->GetActorLocation(), Body->CurrTransform.GetLocation());
			Group->Reach = FMath::Max(Group->Reach, Distance + Target->GetHitRadius() + 1.);
		}
	};
	IndexTargets(Stage.GetTargets(), &FGroup::CoreIndices);
	IndexTargets(Stage.GetMonolithCubes(), &FGroup::CubeIndices);
}

FOrbitalProjectileTargets::FHit FOrbitalProjectileTargets::FindHit(
	const AOrbitalStageActor& Stage, const FVector& Start, const FVector& End,
	float Radius, float MaxFraction, AActor* Shooter, AActor* Projectile) const
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Orbital_ProjectileTargets);
	FHit Best;
	const UWorld* World = Stage.GetWorld();
	if (!World) return Best;
	double BestFraction = MaxFraction + 1.e-4;
	int32 BestOrder = MAX_int32;
	for (const FGroup& Group : Groups)
	{
		const auto* Body = Stage.GetBody(Group.BodyIndex);
		if (!Body || !Body->Pivot.IsValid() || Body->CurrTransform.Equals(Body->PrevTransform, 1.e-4f)) continue;

		// Test in the current body frame, including the motion since the previous step.
		const FVector RelativeStart = Body->CurrTransform.TransformPosition(Body->PrevTransform.InverseTransformPosition(Start));
		const FVector Segment = End - RelativeStart;
		const double LengthSq = Segment.SizeSquared();
		const double InvLengthSq = LengthSq > 1.e-4 ? 1. / LengthSq : 0.;
		auto ClosestFraction = [&](const FVector& Point)
		{
			return FMath::Clamp(FVector::DotProduct(Point - RelativeStart, Segment) * InvLengthSq, 0., double(MaxFraction));
		};
		const FVector Center = Body->CurrTransform.GetLocation();
		if (FVector::DistSquared(Center, RelativeStart + Segment * ClosestFraction(Center)) > FMath::Square(Group.Reach + Radius))
			continue;

		// The sweep endpoints, radius and ignored actors are identical for every candidate in this group.
		FHitResult RestHit;
		bool bSwept = false;
		auto Test = [&](AActor* Target, float HitRadius, int32 Order)
		{
			const FVector Position = Target->GetActorLocation();
			const double Fraction = ClosestFraction(Position);
			if (Fraction > BestFraction || (Fraction == BestFraction && Order >= BestOrder)) return;
			const FVector Closest = RelativeStart + Segment * Fraction;
			if (FVector::DistSquared(Closest, Position) > FMath::Square(HitRadius + Radius)) return;

			if (!bSwept)
			{
				FCollisionQueryParams Params(SCENE_QUERY_STAT(OrbitalCoreRestTrace), false, Projectile);
				if (Shooter) Params.AddIgnoredActor(Shooter);
				World->SweepSingleByChannel(RestHit, RelativeStart, RelativeStart + Segment * MaxFraction,
					FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(Radius), Params);
				bSwept = true;
			}
			if (RestHit.bBlockingHit && RestHit.GetActor() != Target) return;
			BestFraction = Fraction;
			BestOrder = Order;
			Best = {Target, RelativeStart, RestHit.bBlockingHit ? FVector(RestHit.ImpactPoint) : Closest};
		};

		// Preserve the original core-before-cube order on ties across different bodies.
		for (int32 I : Group.CoreIndices)
		{
			auto* Core = Stage.GetTargets()[I].Get();
			if (IsValid(Core) && !Core->IsShattered()) Test(Core, Core->GetHitRadius(), I);
		}
		for (int32 I : Group.CubeIndices)
		{
			auto* Cube = Stage.GetMonolithCubes()[I].Get();
			if (IsValid(Cube) && !Cube->IsBroken()) Test(Cube, Cube->GetHitRadius(), Stage.GetTargets().Num() + I);
		}
	}
	return Best;
}
