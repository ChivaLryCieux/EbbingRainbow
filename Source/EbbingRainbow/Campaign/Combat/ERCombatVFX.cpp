#include "Campaign/Combat/ERCombatVFX.h"
#include "Core/ERAssetCatalog.h"
#include "Core/ERLog.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

bool UERCombatVFX::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && World->GetNetMode() != NM_DedicatedServer;
}

void UERCombatVFX::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (!GetWorld() || !GetWorld()->IsGameWorld() || GetWorld()->GetNetMode() == NM_DedicatedServer) return;
	Flash = UERAssetCatalog::Load<UNiagaraSystem>(this, TEXT("/Game/EbbingRainbow/VFX/Combat/NS_WeaponFire.NS_WeaponFire"));
	Ejecta = UERAssetCatalog::Load<UNiagaraSystem>(this, TEXT("/Game/EbbingRainbow/VFX/Combat/NS_MuzzleEjecta.NS_MuzzleEjecta"));
	Sparks = UERAssetCatalog::Load<UNiagaraSystem>(this, TEXT("/Game/EbbingRainbow/VFX/Combat/NS_ImactSparksCharacter.NS_ImactSparksCharacter"));
	ScratchImpactPositions.SetNum(1);
	ScratchImpactPositions[0] = FVector::ZeroVector;
	ScratchImpactNormals.SetNum(1);
	if (!Flash || !Ejecta || !Sparks) UE_LOG(LogERBattle, Warning, TEXT("[CombatVFX] Missing Niagara systems"));
}

void UERCombatVFX::Deinitialize()
{
	Plumes.Reset();
	Flash = nullptr;
	Ejecta = nullptr;
	Sparks = nullptr;
	Super::Deinitialize();
}

TStatId UERCombatVFX::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UERCombatVFX, STATGROUP_Tickables);
}

void UERCombatVFX::Tick(float DeltaTime)
{
	// Advect the local simulation origin, so Niagara's drag only damps the
	// particles' own velocity. Never damp a 57 m/s orbital translation.
	for (auto It = Plumes.CreateIterator(); It; ++It)
	{
		UNiagaraComponent* FX = It.Key().Get();
		const FPlume& Plume = It.Value();
		if (!FX || FX->PoolingMethod == ENCPoolMethod::FreeInPool || FX->GetAsset() != Ejecta
			|| (Plume.bAttached && (!Plume.ExpectedParent.IsValid() || FX->GetAttachParent() != Plume.ExpectedParent.Get())))
		{
			It.RemoveCurrent();
			continue;
		}
		// PostPhysics already sampled this frame's muzzle, just like the projectile.
		if (Plume.LaunchFrame != GFrameCounter)
			FX->SetRelativeLocation(FX->GetRelativeLocation() + Plume.Velocity * DeltaTime);
	}
}

void UERCombatVFX::Muzzle(USceneComponent& Mount, const FVector& Tip, const FVector& Direction, float Scale,
	const FVector& InheritedVelocity, AActor* VFXFrame)
{
	if (!Flash || !Ejecta || !FApp::CanEverRender()) return;
	auto Fire = [](UNiagaraComponent* FX)
	{
		if (!FX) return;
		FX->SetVariableVec3(TEXT("User.Direction"), FVector::ForwardVector);
		FX->SetVariableBool(TEXT("User.Trigger"), true);
		FX->Activate(true);
	};
	// Tip already includes the camera's first-person projection. Do not project the FX twice.
	const FRotator Aim = Direction.Rotation();
	Fire(UNiagaraFunctionLibrary::SpawnSystemAttached(Flash, &Mount, NAME_None, Tip, Aim,
		FVector(Scale), EAttachLocation::KeepWorldPosition, true, ENCPoolMethod::AutoRelease, false, false));

	// Detached smoke and sparks keep their shot-time inertia through recoil, turns
	// and stops. The body pivot or encounter root carries orbital motion once.
	USceneComponent* Parent = IsValid(VFXFrame) ? VFXFrame->GetRootComponent() : nullptr;
	auto* Cloud = Parent
		? UNiagaraFunctionLibrary::SpawnSystemAttached(Ejecta, Parent, NAME_None, Tip, Aim,
			FVector(Scale), EAttachLocation::KeepWorldPosition, true, ENCPoolMethod::AutoRelease, false, false)
		: UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Ejecta, Tip, Aim, FVector(Scale),
			true, false, ENCPoolMethod::AutoRelease, false);
	if (!Cloud) return;
	const FVector Velocity = Parent ? Parent->GetComponentTransform().InverseTransformVector(InheritedVelocity)
		: InheritedVelocity;
	// Reacquiring a pooled component replaces the previous launch in the same slot.
	Plumes.Add(Cloud, FPlume{Velocity, GFrameCounter, Parent, Parent != nullptr});
	Fire(Cloud);
}

void UERCombatVFX::Impact(const FVector& Point, const FVector& Normal, const FVector& Travel, AActor* Frame)
{
	if (!Sparks || !FApp::CanEverRender()) return;
	if (ImpactFrame != GFrameCounter)
	{
		ImpactFrame = GFrameCounter;
		HitsThisFrame = 0;
	}
	if (HitsThisFrame >= 12) return;
	if (const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		FVector Eye;
		FRotator View;
		PC->GetPlayerViewPoint(Eye, View);
		if (FVector::DistSquared(Eye, Point) > FMath::Square(40000.)) return;
	}

	USceneComponent* Parent = IsValid(Frame) ? Frame->GetRootComponent() : nullptr;
	auto* FX = Parent
		? UNiagaraFunctionLibrary::SpawnSystemAttached(Sparks, Parent, NAME_None, Point, FRotator::ZeroRotator,
			FVector::OneVector, EAttachLocation::KeepWorldPosition, true, ENCPoolMethod::AutoRelease, false, false)
		: UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Sparks, Point, FRotator::ZeroRotator,
			FVector::OneVector, true, false, ENCPoolMethod::AutoRelease, false);
	if (!FX) return;
	++HitsThisFrame;
	// Both active emitters simulate locally. The component carries the double-precision
	// hit position and follows the body, never the recycled projectile. Only the incoming
	// direction matters to the reflection module, so use a short, local incident ray.
	const FVector N = Normal.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	const FVector Dir = Travel.GetSafeNormal(UE_SMALL_NUMBER, -N);
	FX->SetVariableInt(TEXT("User.NumberOfHits"), 1);
	FX->SetVariableInt(TEXT("User.StartOffset"), 0);
	FX->SetVariablePosition(TEXT("User.MuzzlePosition"), -Dir * 150.);
	if (ScratchImpactPositions.Num() != 1)
	{
		ScratchImpactPositions.SetNum(1);
		ScratchImpactPositions[0] = FVector::ZeroVector;
	}
	if (ScratchImpactNormals.Num() != 1)
	{
		ScratchImpactNormals.SetNum(1);
	}
	ScratchImpactNormals[0] = N;
	UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayPosition(FX, TEXT("User.ImpactPositions"), ScratchImpactPositions);
	UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector(FX, TEXT("User.ImpactNormals"), ScratchImpactNormals);
	FX->Activate(true);
}
