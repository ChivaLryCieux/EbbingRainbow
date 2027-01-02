#include "Arena/Tests/ArenaSmokeSubsystem.h"

#if !UE_BUILD_SHIPPING
#include "Arena/ArenaChamber.h"
#include "Arena/ArenaEffects.h"
#include "Arena/ArenaGameMode.h"
#include "Arena/ArenaLayout.h"
#include "Arena/ArenaTestDrone.h"
#include "Arena/QueenBoss.h"
#include "Campaign/Progression/ERRunSubsystem.h"
#include "Campaign/Catalogs/ERWeaponCatalog.h"
#include "Campaign/Combat/ERWeaponSubsystem.h"
#include "Core/ERLog.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Environment/ERPrismVFX.h"
#include "Environment/ERVFXLibrary.h"
#include "Environment/ERVFXSubsystem.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"
#include "NiagaraDataSetAccessor.h"
#include "NiagaraEmitterInstance.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemInstanceController.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sanctum/Combat/SanctumCharacter.h"
#include "Sanctum/Combat/SanctumRifle.h"

namespace
{
	constexpr double BootTimeout = 20.0;
	constexpr double IntroTimeout = 9.0;
	constexpr double StompTimeout = 4.0;
	constexpr double MissileTimeout = 14.0;
	constexpr double LaserTimeout = 12.0;
	constexpr double DeathTimeout = 10.0;

	bool CheckMesh(const TCHAR* Name)
	{
		return ArenaFX::LoadQueenMesh(Name) != nullptr;
	}

	bool CheckMaterial(const TCHAR* Path)
	{
		return LoadObject<UMaterialInterface>(nullptr, Path) != nullptr;
	}

	bool CheckPrismGallery(AArenaChamber* Chamber, bool bRender, int32 ProbeCount = 0)
	{
		TMap<FName, float> Widths = {
			{TEXT("NS_Pyre"),212.f}, {TEXT("NS_Aurum"),168.f}, {TEXT("NS_Aureole"),336.f},
			{TEXT("NS_Helix"),260.f}, {TEXT("NS_Lance"),82.f}, {TEXT("NS_Cinders"),7.f},
			{TEXT("NS_Petals"),190.f}, {TEXT("NS_Distortion"),176.f},
			{TEXT("NS_Detonation"),210.f}, {TEXT("NS_Plume"),184.f}
		};
		bool bZiplineFound = false;
		TInlineComponentArray<UNiagaraComponent*> Systems(Chamber);
		for (UNiagaraComponent* FX : Systems)
		{
			if (FX->ComponentHasTag(TEXT("ERZiplineGallery")))
			{
				if (bZiplineFound || !FX->GetAsset() || FX->GetAsset()->GetFName() != TEXT("NS_Zipline")
					|| !FX->HasAllFlags(RF_Transient | RF_DuplicateTransient | RF_TextExportTransient)
					|| FX->GetCollisionEnabled() != ECollisionEnabled::NoCollision) return false;
				using FArrays = UNiagaraDataInterfaceArrayFunctionLibrary;
				const auto Centers = FArrays::GetNiagaraArrayPosition(FX, TEXT("User.Centers"));
				const auto Axes = FArrays::GetNiagaraArrayVector(FX, TEXT("User.Axes"));
				if (Centers.Num() != 3 || Axes.Num() != 3) return false;
				bZiplineFound = true;
				if (!bRender || ProbeCount > 0) continue;
				auto Controller = FX->GetSystemInstanceController();
				if (!Controller || !Controller->IsValid()) return false;
				Controller->WaitForConcurrentTickAndFinalize();
				if (!Controller->IsValid()) return false;
				const auto& Emitters = Controller->GetSystemInstance_Unsafe()->GetEmitters();
				if (Emitters.Num() != 1 || !Emitters[0]->IsLocalSpace()
					|| Emitters[0]->GetNumParticles() != 3 || Emitters[0]->GetTotalSpawnedParticles() != 3) return false;
				const auto& Data = Emitters[0]->GetParticleData();
				const auto Sizes = FNiagaraDataSetAccessor<FVector2f>::CreateReader(Data, TEXT("SpriteSize"));
				const auto Positions = FNiagaraDataSetAccessor<FNiagaraPosition>::CreateReader(Data, TEXT("Position"));
				if (!Sizes.IsValid() || !Positions.IsValid()) return false;
				for (int32 I = 0; I < 3; ++I)
				{
					if (!FVector(Positions.Get(I)).Equals(Centers[I], .05)
						|| Sizes.Get(I).X <= 0.f
						|| !FMath::IsNearlyEqual(Sizes.Get(I).Y, float(Axes[I].Size()), .05f)) return false;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Arena] Zipline PASS segments=3"));
				continue;
			}
			if (!FX->ComponentHasTag(TEXT("ERPrism"))) continue;
			if (!FX->GetAsset() || !FX->HasAllFlags(RF_Transient | RF_DuplicateTransient | RF_TextExportTransient)
				|| FX->GetCollisionEnabled() != ECollisionEnabled::NoCollision) return false;
			const FName Name = FX->GetAsset()->GetFName();
			float ExpectedWidth;
			if (!Widths.RemoveAndCopyValue(Name, ExpectedWidth)) return false;
			const bool bProbe = ProbeCount > 0 && Name == TEXT("NS_Lance");
			if (bProbe) ExpectedWidth = 25.f;
			const int32 Count = bProbe ? ProbeCount : (Name == TEXT("NS_Cinders") ? 38 : 1);
			const bool bPyre = Name == TEXT("NS_Pyre");
			const bool bAurum = Name == TEXT("NS_Aurum");
			const bool bPetals = Name == TEXT("NS_Petals");
			const bool bDistortion = Name == TEXT("NS_Distortion");
			const bool bDetonation = Name == TEXT("NS_Detonation");
			const bool bPlume = Name == TEXT("NS_Plume");
			const int32 Particles = bPyre ? 512
				: ((bPetals || bDetonation) ? 256
				: ((bAurum || bDistortion || bPlume) ? 128 : Count));
			using FArrays = UNiagaraDataInterfaceArrayFunctionLibrary;
			const auto Centers = FArrays::GetNiagaraArrayPosition(FX, TEXT("User.Centers"));
			const auto Axes = FArrays::GetNiagaraArrayVector(FX, TEXT("User.Axes"));
			if (bProbe)
				UE_LOG(LogERWFC, Log, TEXT("[Arena] Volley active=%d centers=%d axes=%d expected=%d"),
					FX->IsActive(), Centers.Num(), Axes.Num(), Count);
			if (Centers.Num() != Count || Axes.Num() != Count) return false;
			if (!bRender) continue;
			if (FX->GetAsset()->SupportsLargeWorldCoordinates()) return false;
			if (ProbeCount && !bProbe) continue;
			auto Controller = FX->GetSystemInstanceController();
			if (!Controller || !Controller->IsValid()) return false;
			Controller->WaitForConcurrentTickAndFinalize();
			if (!Controller->IsValid()) return false;
			const auto& Emitters = Controller->GetSystemInstance_Unsafe()->GetEmitters();
			if (bProbe && Emitters.Num() == 1)
				UE_LOG(LogERWFC, Log, TEXT("[Arena] Volley live=%d spawned=%d"),
					Emitters[0]->GetNumParticles(), Emitters[0]->GetTotalSpawnedParticles());
			if (Emitters.Num() != 1 || !Emitters[0]->IsLocalSpace() || Emitters[0]->GetNumParticles() != Particles
				|| Emitters[0]->GetTotalSpawnedParticles() != Particles) return false;
			const auto& Data = Emitters[0]->GetParticleData();
			const auto Sizes = FNiagaraDataSetAccessor<FVector2f>::CreateReader(Data, TEXT("SpriteSize"));
			const auto Positions = FNiagaraDataSetAccessor<FNiagaraPosition>::CreateReader(Data, TEXT("Position"));
			const auto Colors = FNiagaraDataSetAccessor<FLinearColor>::CreateReader(Data, TEXT("Color"));
			if (!Sizes.IsValid() || !Positions.IsValid() || !Colors.IsValid()) return false;
			UE_LOG(LogERWFC, Log, TEXT("[Arena] %s count=%d size=%s color=%s"), *Name.ToString(),
				Particles, *Sizes.Get(0).ToString(), *Colors.Get(0).ToString());
			if (bAurum)
			{
				const auto Tags = FNiagaraDataSetAccessor<int32>::CreateReader(Data, TEXT("VisibilityTag"));
				if (!Tags.IsValid()) return false;
				int32 Lenses = 0;
				FBox Spread(ForceInit);
				for (int32 I = 0; I < Particles; ++I)
				{
					const FVector Offset = FVector(Positions.Get(I)) - Centers[0];
					const FVector2f Size = Sizes.Get(I);
					if (Offset.ContainsNaN() || Size.ContainsNaN() || Size.X <= 0 || Size.Y <= 0) return false;
					if (Tags.Get(I) == 0)
					{
						++Lenses;
						if (!Offset.IsNearlyZero(.05) || !Size.Equals(FVector2f(ExpectedWidth,270.f),.05f)) return false;
					}
					else
					{
						if (Tags.Get(I) != 1 || Offset.Size2D() > .31 * ExpectedWidth || FMath::Abs(Offset.Z) > 114.) return false;
						Spread += Offset;
					}
				}
				if (Lenses != 1 || Spread.GetSize().GetMin() < 40. || Spread.GetSize().Z < 210.) return false;
				UE_LOG(LogERWFC, Log, TEXT("[Arena] Aurum PASS lens=1 dust=127 spread=%s"), *Spread.GetSize().ToString());
				continue;
			}
			if (bPyre)
			{
				const auto Tags = FNiagaraDataSetAccessor<int32>::CreateReader(Data, TEXT("VisibilityTag"));
				if (!Tags.IsValid()) return false;
				int32 Layers[4] = {};
				FBox Spread(ForceInit);
				for (int32 I = 0; I < Particles; ++I)
				{
					const int32 Tag = Tags.Get(I);
					const FVector Offset = FVector(Positions.Get(I)) - Centers[0];
					const FVector2f Size = Sizes.Get(I);
					if (Tag < 0 || Tag > 3 || Offset.ContainsNaN() || Size.ContainsNaN() ||
						Size.X <= 0 || Size.Y <= 0 || !FMath::IsWithinInclusive(Colors.Get(I).A, 0.f, 1.f)) return false;
					++Layers[Tag];
					if (Tag < 2)
					{
						const float Span = ExpectedWidth * (Tag == 0 ? 1.12f : 2.3f);
						if (!Offset.IsNearlyZero(.05) || !Size.Equals(FVector2f(Span, Span), .05f)) return false;
					}
					else
					{
						if (!FMath::IsWithin(Offset.Size(), .3 * ExpectedWidth, 1.2 * ExpectedWidth)) return false;
						Spread += Offset;
					}
				}
				UE_LOG(LogERWFC, Log, TEXT("[Arena] Pyre layers=%d/%d/%d/%d spread=%s"),
					Layers[0], Layers[1], Layers[2], Layers[3], *Spread.GetSize().ToString());
				if (Layers[0] != 1 || Layers[1] != 1 || Layers[2] != 60 || Layers[3] != 450
					|| Spread.GetSize().GetMin() < ExpectedWidth) return false;
				continue;
			}
			if (bPetals)
			{
				const auto Tags = FNiagaraDataSetAccessor<int32>::CreateReader(Data, TEXT("VisibilityTag"));
				if (!Tags.IsValid()) return false;
				int32 Layers[2] = {};
				FBox Spread(ForceInit);
				for (int32 I = 0; I < Particles; ++I)
				{
					const int32 Tag = Tags.Get(I);
					const FVector Offset = FVector(Positions.Get(I)) - Centers[0];
					const FVector2f Size = Sizes.Get(I);
					if (Tag < 0 || Tag > 1 || Offset.ContainsNaN() || Size.ContainsNaN() || Size.X <= 0 || Size.Y <= 0) return false;
					++Layers[Tag];
					Spread += Offset;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Arena] Petals PASS foils=%d motes=%d spread=%s"),
					Layers[0], Layers[1], *Spread.GetSize().ToString());
				if (Layers[0] != 192 || Layers[1] != 64 || Spread.GetSize().GetMin() < 60.) return false;
				continue;
			}
			if (bDistortion)
			{
				const auto Tags = FNiagaraDataSetAccessor<int32>::CreateReader(Data, TEXT("VisibilityTag"));
				if (!Tags.IsValid()) return false;
				int32 Layers[3] = {};
				FBox Spread(ForceInit);
				for (int32 I = 0; I < Particles; ++I)
				{
					const int32 Tag = Tags.Get(I);
					const FVector Offset = FVector(Positions.Get(I)) - Centers[0];
					const FVector2f Size = Sizes.Get(I);
					if (Tag < 0 || Tag > 2 || Offset.ContainsNaN() || Size.ContainsNaN() || Size.X <= 0 || Size.Y <= 0) return false;
					++Layers[Tag];
					if (Tag < 2)
					{
						if (!Offset.IsNearlyZero(.05)) return false;
					}
					else
					{
						Spread += Offset;
					}
				}
				UE_LOG(LogERWFC, Log, TEXT("[Arena] Distortion PASS core=%d lens=%d slivers=%d spread=%s"),
					Layers[0], Layers[1], Layers[2], *Spread.GetSize().ToString());
				if (Layers[0] != 1 || Layers[1] != 1 || Layers[2] != 126 || Spread.GetSize().GetMin() < 50.) return false;
				continue;
			}
			if (bDetonation)
			{
				const auto Tags = FNiagaraDataSetAccessor<int32>::CreateReader(Data, TEXT("VisibilityTag"));
				if (!Tags.IsValid()) return false;
				int32 Layers[4] = {};
				FBox Spread(ForceInit);
				for (int32 I = 0; I < Particles; ++I)
				{
					const int32 Tag = Tags.Get(I);
					const FVector Offset = FVector(Positions.Get(I)) - Centers[0];
					const FVector2f Size = Sizes.Get(I);
					if (Tag < 0 || Tag > 3 || Offset.ContainsNaN() || Size.ContainsNaN() || Size.X <= 0 || Size.Y <= 0) return false;
					++Layers[Tag];
					if (Tag < 2)
					{
						if (!Offset.IsNearlyZero(.05)) return false;
					}
					else
					{
						Spread += Offset;
					}
				}
				UE_LOG(LogERWFC, Log, TEXT("[Arena] Detonation PASS layers=%d/%d/%d/%d spread=%s"),
					Layers[0], Layers[1], Layers[2], Layers[3], *Spread.GetSize().ToString());
				if (Layers[0] != 1 || Layers[1] != 1 || Layers[2] != 30 || Layers[3] != 224
					|| Spread.GetSize().GetMin() < 40.) return false;
				continue;
			}
			if (bPlume)
			{
				const auto Tags = FNiagaraDataSetAccessor<int32>::CreateReader(Data, TEXT("VisibilityTag"));
				if (!Tags.IsValid()) return false;
				int32 Layers[2] = {};
				FBox Spread(ForceInit);
				for (int32 I = 0; I < Particles; ++I)
				{
					const int32 Tag = Tags.Get(I);
					const FVector Offset = FVector(Positions.Get(I)) - Centers[0];
					const FVector2f Size = Sizes.Get(I);
					if (Tag < 0 || Tag > 1 || Offset.ContainsNaN() || Size.ContainsNaN() || Size.X <= 0 || Size.Y <= 0) return false;
					++Layers[Tag];
					Spread += Offset;
				}
				UE_LOG(LogERWFC, Log, TEXT("[Arena] Plume PASS smoke=%d ash=%d spread=%s"),
					Layers[0], Layers[1], *Spread.GetSize().ToString());
				if (Layers[0] != 96 || Layers[1] != 32 || Spread.GetSize().GetMin() < 40.) return false;
				continue;
			}
			for (int32 I = 0; I < Count; ++I)
			{
				const FLinearColor ExpectedColor = bProbe ? FLinearColor(.5f,1.f,2.f) : FLinearColor::White;
				if (!FVector(Positions.Get(I)).Equals(Centers[I], .05)
					|| !Sizes.Get(I).Equals(FVector2f(ExpectedWidth, Axes[I].Size()), .05f)
					|| !FMath::IsNearlyEqual(Colors.Get(I).R, ExpectedColor.R)
					|| !FMath::IsNearlyEqual(Colors.Get(I).G, ExpectedColor.G)
					|| !FMath::IsNearlyEqual(Colors.Get(I).B, ExpectedColor.B)) return false;
			}
		}
		return Widths.IsEmpty() && bZiplineFound;
	}

	UNiagaraComponent* FindGalleryLance(AArenaChamber* Chamber)
	{
		TInlineComponentArray<UNiagaraComponent*> Systems(Chamber);
		for (auto* FX : Systems)
		{
			if (FX->GetAsset() && FX->GetAsset()->GetFName() == TEXT("NS_Lance")) return FX;
		}
		return nullptr;
	}

	bool CheckUnifiedVFXSystem(AArenaChamber* Chamber, bool bRender)
	{
		if (!Chamber || !Chamber->GetRootComponent()) return false;

		// 1) Verify all geometry builders and deterministic burst generation.
		const auto Pt = UERVFXLibrary::MakePoint(FVector(10, 20, 30), 120.f);
		const auto Seg = UERVFXLibrary::MakeSegment(FVector::ZeroVector, FVector(0, 0, 200));
		const auto PolyOpen = UERVFXLibrary::MakePolyline({{0,0,0}, {100,0,0}, {100,100,0}}, false);
		const auto PolyClosed = UERVFXLibrary::MakePolyline({{0,0,0}, {100,0,0}, {100,100,0}}, true);
		const auto Net = UERVFXLibrary::MakeNetwork({{0,0,0}, {100,0,0}, {0,100,0}}, {0, 1}, {1, 2});
		const auto RingTan = UERVFXLibrary::MakeRing(FVector::ZeroVector, FVector::UpVector, 100.f, 12, true);
		const auto RingAx = UERVFXLibrary::MakeRing(FVector::ZeroVector, FVector::UpVector, 100.f, 8, false, 90.f);
		const auto Arc = UERVFXLibrary::MakeArc(FVector::ZeroVector, FVector::UpVector, FVector::ForwardVector, 120.f, -45.f, 45.f, 6, true);
		const auto Cyl = UERVFXLibrary::MakeCylinderShell(FVector::ZeroVector, FVector::UpVector, 80.f, 180.f, 10);
		const auto BurstA = UERVFXLibrary::MakeRadialBurst(FVector::ZeroVector, 16, 20.f, 100.f, 6.f, 18.f, 1337);
		const auto BurstB = UERVFXLibrary::MakeRadialBurst(FVector::ZeroVector, 16, 20.f, 100.f, 6.f, 18.f, 1337);
		const auto ConeA = UERVFXLibrary::MakeCone(FVector::ZeroVector, FVector::ForwardVector, 240.f, 25.f, 14, 16.f, 48.f, 2027);
		const auto BoxA = UERVFXLibrary::MakeBoxVolume(FVector::ZeroVector, FVector(180, 120, 90), FVector::UpVector, 10, 24.f, 72.f, 2028);
		const FERVFXPaletteColors PrismTriad = UERVFXLibrary::ResolvePaletteTriad(EERVFXPalette::EbbingPrism);
		if (Pt.Num() != 1 || Seg.Num() != 1 || !FMath::IsNearlyEqual(Seg[0].Axis.Size(), 200.0, 0.01)
			|| PolyOpen.Num() != 2 || PolyClosed.Num() != 3 || Net.Num() != 2
			|| RingTan.Num() != 12 || RingAx.Num() != 8 || Arc.Num() != 6 || Cyl.Num() != 10
			|| BurstA.Num() != 16 || BurstB.Num() != 16 || !BurstA[0].Center.Equals(BurstB[0].Center, 1e-4)
			|| ConeA.Num() != 14 || BoxA.Num() != 10 || PrismTriad.Dark.A < 0.9f)
		{
			UE_LOG(LogERWFC, Warning, TEXT("[Arena] UnifiedVFX check 1 (shapes/triad) failed"));
			return false;
		}

		// 2) Verify multi-layer recipe attach (Lance + tinted GlitchBeam + Cinders), update, and clean teardown.
		const auto BeamRecipe = UERVFXLibrary::MakeBeamSweepRecipe(
			FVector(-2500, 0, 120), FVector(-2200, 0, 120), EERVFXPalette::AlertCrimson, 64.f);
		FERVFXHandle Handle = UERVFXLibrary::AttachLayers(Chamber->GetRootComponent(), BeamRecipe, TEXT("ERVFXSmokeProbe"));
		if (Handle.Components.Num() != 3 || Handle.NumValidComponents() != 3
			|| (bRender && Handle.NumActiveComponents() != 3))
		{
			UE_LOG(LogERWFC, Warning, TEXT("[Arena] UnifiedVFX check 2 (attach) num=%d valid=%d active=%d render=%d"),
				Handle.Components.Num(), Handle.NumValidComponents(), Handle.NumActiveComponents(), bRender);
			UERVFXLibrary::StopHandle(Handle, true);
			return false;
		}
		FERVFXParams Updated;
		Updated.WidthCm = 48.f;
		Updated.Palette = EERVFXPalette::GlacierCyan;
		Updated.Gain = 1.3f;
		const bool bUpdated = UERVFXLibrary::UpdateHandleLayer(
			Handle, 1, UERVFXLibrary::MakeSegment(FVector(-2500, 0, 120), FVector(-2150, 0, 160)), Updated);
		UERVFXLibrary::StopHandle(Handle, true);
		if (!bUpdated || Handle.IsValid())
		{
			UE_LOG(LogERWFC, Warning, TEXT("[Arena] UnifiedVFX check 2 (update/stop) updated=%d validAfter=%d"),
				bUpdated, Handle.IsValid());
			return false;
		}

		// 3) Verify timed one-shot burst lifecycle (delay, scale expansion, fade envelope, auto cleanup).
		UERVFXSubsystem* Sub = UERVFXSubsystem::Get(Chamber);
		if (!Sub)
		{
			UE_LOG(LogERWFC, Warning, TEXT("[Arena] UnifiedVFX check 3: missing UERVFXSubsystem"));
			return false;
		}
		const auto ShockRecipe = UERVFXLibrary::MakeShockwaveBurstRecipe(
			EERVFXPalette::VolcanicAmber, 80.f, 320.f, 0.12f);
		if (!Sub->SpawnBurst(Chamber->GetRootComponent(), ShockRecipe, TEXT("ERVFXSmokeBurst"))
			|| Sub->GetActiveBurstCount() != 1)
		{
			UE_LOG(LogERWFC, Warning, TEXT("[Arena] UnifiedVFX check 3 (spawn) active=%d"), Sub->GetActiveBurstCount());
			return false;
		}
		Sub->Tick(0.06f);
		if (Sub->GetActiveBurstCount() != 1)
		{
			UE_LOG(LogERWFC, Warning, TEXT("[Arena] UnifiedVFX check 3 (mid) active=%d"), Sub->GetActiveBurstCount());
			return false;
		}
		Sub->Tick(0.10f);
		if (Sub->GetActiveBurstCount() != 0)
		{
			UE_LOG(LogERWFC, Warning, TEXT("[Arena] UnifiedVFX check 3 (end) active=%d"), Sub->GetActiveBurstCount());
			return false;
		}

		// 4) Verify Phase-1 Detonation burst with soft-stop tail linger + Singularity multi-layer attach.
		const auto DetRecipe = UERVFXLibrary::MakeDetonationRecipe(EERVFXPalette::VolcanicAmber, 180.f, 0.40f);
		if (!Sub->SpawnBurst(Chamber->GetRootComponent(), DetRecipe, TEXT("ERVFXSmokeDet"))
			|| Sub->GetActiveBurstCount() != 1)
		{
			UE_LOG(LogERWFC, Warning, TEXT("[Arena] UnifiedVFX check 4 (det spawn) active=%d"), Sub->GetActiveBurstCount());
			return false;
		}
		Sub->Tick(0.15f); // Mid-active: delayed Plume & Petals layers are spawned and running.
		if (Sub->GetActiveBurstCount() != 1)
		{
			UE_LOG(LogERWFC, Warning, TEXT("[Arena] UnifiedVFX check 4 (det mid) active=%d"), Sub->GetActiveBurstCount());
			return false;
		}
		Sub->Tick(0.30f); // Total 0.45s: active duration (0.40s) elapsed, soft tail layers keep burst alive.
		if (Sub->GetActiveBurstCount() != 1)
		{
			UE_LOG(LogERWFC, Warning, TEXT("[Arena] UnifiedVFX check 4 (soft tail) active=%d"), Sub->GetActiveBurstCount());
			return false;
		}
		Sub->Tick(0.40f); // Tail completes -> auto-cleaned.
		if (Sub->GetActiveBurstCount() != 0)
		{
			UE_LOG(LogERWFC, Warning, TEXT("[Arena] UnifiedVFX check 4 (tail end) active=%d"), Sub->GetActiveBurstCount());
			return false;
		}

		const auto SingRecipe = UERVFXLibrary::MakeSingularityRecipe(EERVFXPalette::EbbingPrism, 160.f);
		FERVFXHandle SingHandle = UERVFXLibrary::AttachLayers(Chamber->GetRootComponent(), SingRecipe, TEXT("ERVFXSmokeSing"));
		const bool bSingOk = SingHandle.Components.Num() == 3 && SingHandle.NumValidComponents() == 3;
		UERVFXLibrary::StopHandle(SingHandle, true);
		if (!bSingOk || SingHandle.IsValid())
		{
			UE_LOG(LogERWFC, Warning, TEXT("[Arena] UnifiedVFX check 4 (singularity) ok=%d validAfter=%d"), bSingOk, SingHandle.IsValid());
			return false;
		}

		UE_LOG(LogERWFC, Log, TEXT("[Arena] UnifiedVFX PASS shapes=11 recipeLayers=3 softTail=1 burstAutoClean=1 rendered=%d"), bRender);
		return true;
	}
}

bool UArenaSmokeSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}
	const UWorld* World = Cast<UWorld>(Outer);
	if (!World || !World->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), TEXT("ArenaSmoke"));
#endif
}

void UArenaSmokeSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(), TEXT("ArenaSmoke")))
	{
		bSmokeActive = true;
		bFinished = false;
		Step = 0;
		StepStart = InWorld.GetTimeSeconds();
		UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke driver start map=%s"), *InWorld.GetMapName());
	}
#endif
}

TStatId UArenaSmokeSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UArenaSmokeSubsystem, STATGROUP_Tickables);
}

void UArenaSmokeSubsystem::Fail(const FString& Reason)
{
	if (bFinished)
	{
		return;
	}
	bFinished = true;
	bSmokeActive = false;
	UE_LOG(LogERWFC, Error, TEXT("[Arena] Smoke FAIL step=%d %s"), Step, *Reason);
	FPlatformMisc::RequestExit(false);
}

void UArenaSmokeSubsystem::Go(int32 NewStep, double Now)
{
	Step = NewStep;
	StepStart = Now;
	bFlagA = false;
	bFlagB = false;
}

void UArenaSmokeSubsystem::MovePlayer(APawn* Player, const FVector& Location) const
{
	if (!Player)
	{
		return;
	}
	Player->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
	if (ACharacter* Character = Cast<ACharacter>(Player))
	{
		if (UCharacterMovementComponent* Move = Character->GetCharacterMovement())
		{
			Move->StopMovementImmediately();
		}
	}
}

void UArenaSmokeSubsystem::KeepAlive(double Now)
{
	if (const UWorld* World = GetWorld())
	{
		if (UERRunSubsystem* RunSub = UERRunSubsystem::Get(World))
		{
			if (!RunSub->IsDead() && RunSub->GetHealth() < 65)
			{
				RunSub->HealToFull();
			}
		}
	}
}

void UArenaSmokeSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
#if UE_BUILD_SHIPPING
	return;
#else
	if (!bSmokeActive || bFinished)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	AArenaGameMode* GM = World->GetAuthGameMode<AArenaGameMode>();
	APlayerController* PC = World->GetFirstPlayerController();
	APawn* Player = PC ? PC->GetPawn() : nullptr;
	UERRunSubsystem* RunSub = UERRunSubsystem::Get(World);
	if (!GM)
	{
		if (Now - StepStart > BootTimeout)
		{
			Fail(TEXT("ArenaGameMode not available (wrong map?)"));
		}
		return;
	}
	AQueenBoss* Queen = GM->GetQueenBoss();
	AArenaChamber* Chamber = GM->GetChamber();

	switch (Step)
	{
	case 0:
	{
		if (Now - StepStart > BootTimeout)
		{
			Fail(TEXT("boot timeout (assets missing or Arena failed to initialize)"));
			return;
		}
		if (!Queen || !Chamber || !GM->GetTestWeaponStation() || !Player || !RunSub)
		{
			return;
		}
		if (Queen->GetAssembledPartCount() < 14 || Chamber->GetBuiltPartCount() < 80)
		{
			return;
		}
		static const TCHAR* MeshNames[] = {
			TEXT("Body"), TEXT("Carapace"), TEXT("Head"), TEXT("Abdomen"), TEXT("HatchL"), TEXT("HatchR"),
			TEXT("LegFrontL"), TEXT("LegFrontR"), TEXT("LegMidFL"), TEXT("LegMidFR"),
			TEXT("LegMidRL"), TEXT("LegMidRR"), TEXT("LegRearL"), TEXT("LegRearR"), TEXT("Missile"), TEXT("MarkerRing")
		};
		for (const TCHAR* MeshName : MeshNames)
		{
			if (!CheckMesh(MeshName))
			{
				Fail(FString::Printf(TEXT("missing Queen mesh %s"), MeshName));
				return;
			}
		}
		for (const TCHAR* MatPath : {
			TEXT("/Game/Arena/Materials/M_Arena_PBR.M_Arena_PBR"),
			TEXT("/Game/Arena/Materials/M_Arena_Additive.M_Arena_Additive"),
			TEXT("/Game/Arena/Materials/MI_Arena_FloorBase.MI_Arena_FloorBase"),
			TEXT("/Game/Arena/Materials/MI_Arena_Ember.MI_Arena_Ember"),
			TEXT("/Game/Arena/Materials/MI_Queen_Core.MI_Queen_Core") })
		{
			if (!CheckMaterial(MatPath))
			{
				Fail(FString::Printf(TEXT("missing material %s"), MatPath));
				return;
			}
		}
		UERWeaponSubsystem* WeaponSub = UERWeaponSubsystem::Get(World);
		const ER::Campaign::FERWeaponCatalog& Catalog = ER::Campaign::FERWeaponCatalog::Get();
		if (!WeaponSub || WeaponSub->GetUnlockedWeaponCount() != Catalog.GetWeaponCount() || Catalog.GetWeaponCount() < 7)
		{
			Fail(FString::Printf(TEXT("weapon loadout not fully unlocked (%d/%d)"),
				WeaponSub ? WeaponSub->GetUnlockedWeaponCount() : -1, Catalog.GetWeaponCount()));
			return;
		}
		if (Queen->GetQueenState() != EQueenState::Dormant || Queen->GetAssembledPartCount() != 14 ||
			FMath::Abs(Queen->GetHP() - Queen->GetMaxHP()) > 1.f || Queen->GetPhase() != 1)
		{
			Fail(TEXT("boss initial state wrong"));
			return;
		}
		if (Player->GetActorLocation().X > ArenaLayout::WakeLineX)
		{
			Fail(TEXT("boss woke before player reached the arena threshold"));
			return;
		}
		BootChamberParts = Chamber->GetBuiltPartCount();
		const bool bRender = FParse::Param(FCommandLine::Get(), TEXT("RenderVFX"));
		if (bRender)
		{
			PC->SetControlRotation(FRotator(0,180,0));
			TInlineComponentArray<UNiagaraComponent*> Systems(Chamber);
			for (auto* FX : Systems)
			{
				if (FX->GetAsset() && !FX->GetAsset()->IsReadyToRun()) return;
			}
			if (Now - StepStart < .5) return;
		}
		if (!CheckPrismGallery(Chamber, bRender))
		{
			Fail(TEXT("Prism gallery assets, buffers or particle attributes"));
			return;
		}
		if (!CheckUnifiedVFXSystem(Chamber, bRender))
		{
			Fail(TEXT("Unified VFX shapes, multi-layer recipe or timed burst lifecycle"));
			return;
		}
		UE_LOG(LogERWFC, Log, TEXT("[Arena] Prism PASS systems=11 sources=50 sprites=1452 rendered=%d"), bRender);
		UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke boot PASS chamberParts=%d components=%d envActors=%d queenParts=%d weapons=%d"),
			BootChamberParts, Chamber->GetRuntimeComponentCount(), Chamber->GetEnvironmentActorCount(),
			Queen->GetAssembledPartCount(), WeaponSub->GetUnlockedWeaponCount());
		Go(bRender ? 8 : 1, Now);
		break;
	}

	// Exercise a moving salvo far from the origin, then restore the display before the combat test.
	case 8:
	case 9:
	case 10:
	{
		auto* Lance = FindGalleryLance(Chamber);
		if (!Lance || Now - StepStart > 4.) return Fail(TEXT("Prism volley timeout"));
		if (!bFlagA)
		{
			Lance->SetRelativeLocation(FVector(8000000.,0,0));
			TArray<FERPrismSprite> Salvo;
			for (int32 I = 0; I < (Step == 10 ? 1 : 12); ++I)
			{
				Salvo.Add({FVector(Step*40., I*30., 110.), FVector(20., 190.+I, 50.)});
			}
			if (!UERPrismVFX::UpdatePrism(Lance, Salvo, 25.f, FLinearColor(.25f,.5f,1.f), 2.f))
				return Fail(TEXT("Prism update"));
			bFlagA = true;
		}
		if (Now - StepStart < .15) return;
		if (!CheckPrismGallery(Chamber, true, Step == 10 ? 1 : 12))
			return Fail(TEXT("Prism batch resize or movement"));
		if (Step < 10)
		{
			Go(Step + 1, Now);
			return;
		}
		Lance->SetRelativeLocation(FVector::ZeroVector);
		UERPrismVFX::UpdatePrism(Lance, {{FVector(-3530,-1050,158), FVector(0,-280,108)}}, 82.f);
		PC->SetControlRotation(FRotator::ZeroRotator);
		UE_LOG(LogERWFC, Log, TEXT("[Arena] Prism volley PASS 1->12->12->1 at 80 km"));
		Go(1, Now);
		break;
	}

	case 1:
	{
		ASanctumCharacter* Hero = Cast<ASanctumCharacter>(Player);
		UERWeaponSubsystem* WeaponSub = UERWeaponSubsystem::Get(World);
		if (!Hero || !WeaponSub)
		{
			Fail(TEXT("player or weapon subsystem missing"));
			return;
		}
		GM->SpawnTestDrones();
		const auto& Drones = GM->GetTestDrones();
		if (Drones.Num() != 3 || !Drones[0] || !Drones[1] || !Drones[2])
		{
			Fail(FString::Printf(TEXT("drone wave spawn count=%d"), Drones.Num()));
			return;
		}
		const float HP0 = Drones[0]->GetHP();
		FHitResult Hit;
		FPointDamageEvent Probe(50.f, Hit, FVector::ForwardVector, nullptr);
		Drones[0]->TakeDamage(50.f, Probe, nullptr, Player);
		if (FMath::Abs(Drones[0]->GetHP() - (HP0 - 50.f)) > 0.1f)
		{
			Fail(TEXT("test drone did not take projectile-style damage"));
			return;
		}
		FPointDamageEvent Kill(9999.f, Hit, FVector::ForwardVector, nullptr);
		Drones[2]->TakeDamage(9999.f, Kill, nullptr, Player);
		Drones[0]->TakeDamage(9999.f, Kill, nullptr, Player);
		Drones[1]->TakeDamage(9999.f, Kill, nullptr, Player);
		if (GM->GetDronesDefeated() != 3 || !Drones[2]->IsDroneDead())
		{
			Fail(TEXT("test drone kill was not registered"));
			return;
		}
		if (!WeaponSub->EquipWeapon(TEXT("Caldera_Fault")) || !Hero->GetSanctumRifle() ||
			Hero->GetSanctumRifle()->GetWeaponId() != TEXT("Caldera_Fault"))
		{
			Fail(TEXT("Arena could not equip Caldera_Fault through the shared weapon subsystem"));
			return;
		}
		WeaponSub->EquipWeapon(TEXT("Rifle_1"));
		UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke drones+weapons PASS wave=%d defeated=%d equipped=%s"),
			GM->GetWaveIndex(), GM->GetDronesDefeated(), *Hero->GetEquippedWeaponId().ToString());

		const FVector QLoc = Queen->GetActorLocation();
		MovePlayer(Player, FVector(QLoc.X - 760.f, QLoc.Y, 108.f));
		Go(2, Now);
		break;
	}

	case 2:
		if (Now - StepStart > IntroTimeout)
		{
			Fail(FString::Printf(TEXT("intro/stomp windup timeout state=%s"), *Queen->GetStateLabel()));
			return;
		}
		if (Queen->GetQueenState() == EQueenState::StompWindup)
		{
			UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke auto-wake + stomp windup PASS phase=%d"), Queen->GetPhase());
			Go(3, Now);
		}
		break;

	case 3:
		if (Now - StepStart > StompTimeout)
		{
			Fail(FString::Printf(TEXT("stomp impact timeout state=%s"), *Queen->GetStateLabel()));
			return;
		}
		if (Queen->GetQueenState() == EQueenState::StompRecover)
		{
			const int32 HP = RunSub ? RunSub->GetHealth() : -1;
			if (HP >= 100 || HP <= 0)
			{
				Fail(FString::Printf(TEXT("stomp did not damage grounded player inside the ring hp=%d"), HP));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke stomp PASS hp=%d"), HP);
			if (RunSub)
			{
				RunSub->HealToFull();
			}
			MovePlayer(Player, FVector(Queen->GetActorLocation().X - 1650.f, 0.f, 108.f));
			Go(4, Now);
		}
		break;

	case 4:
	{
		if (Now - StepStart > MissileTimeout)
		{
			Fail(FString::Printf(TEXT("missile test timeout state=%s launched=%d active=%d"),
				*Queen->GetStateLabel(), Queen->GetLaunchedMissileCount(), GM->GetActiveMissileCount()));
			return;
		}
		KeepAlive(Now);
		if (!bFlagA)
		{
			if (Queen->GetQueenState() == EQueenState::MissileLaunch && Queen->GetLaunchedMissileCount() > 0 && GM->GetActiveMissileCount() > 0)
			{
				if (!Queen->HasOpenedMissileRack())
				{
					Fail(TEXT("missile salvo started with dorsal rack still closed"));
					return;
				}
				bFlagA = true;
				SeenLaunched = Queen->GetLaunchedMissileCount();
				UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke missile rack PASS open=%.2f inAir=%d launched=%d"),
					Queen->GetMissileRackOpen(), GM->GetActiveMissileCount(), SeenLaunched);
			}
		}
		else if (GM->GetActiveMissileCount() == 0)
		{
			UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke missiles PASS totalLaunched=%d"), Queen->GetLaunchedMissileCount());
			FHitResult Hit;
			FPointDamageEvent Phase2Hit(3300.f, Hit, FVector::UpVector, nullptr);
			Queen->TakeDamage(3300.f, Phase2Hit, nullptr, Player);
			if (Queen->GetPhase() != 2 || Queen->GetQueenState() != EQueenState::Stagger)
			{
				Fail(FString::Printf(TEXT("phase 2 transition wrong phase=%d state=%s hp=%.0f"),
					Queen->GetPhase(), *Queen->GetStateLabel(), Queen->GetHP()));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke phase2 PASS hp=%.0f state=%s"), Queen->GetHP(), *Queen->GetStateLabel());
			if (RunSub)
			{
				RunSub->HealToFull();
			}
			MovePlayer(Player, FVector(Queen->GetActorLocation().X - 1700.f, 0.f, 108.f));
			Go(5, Now);
		}
		break;
	}

	case 5:
		if (Now - StepStart > LaserTimeout)
		{
			Fail(FString::Printf(TEXT("phase2 laser windup timeout state=%s lastAction=%d"), *Queen->GetStateLabel(), static_cast<int32>(Queen->GetLastAction())));
			return;
		}
		KeepAlive(Now);
		if (Queen->GetQueenState() == EQueenState::LaserWindup)
		{
			if (RunSub)
			{
				RunSub->HealToFull();
			}
			MovePlayer(Player, FVector(Queen->GetActorLocation().X - 1450.f, 0.f, 108.f));
			UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke laser windup PASS phase=%d"), Queen->GetPhase());
			Go(6, Now);
		}
		break;

	case 6:
		if (Now - StepStart > LaserTimeout)
		{
			Fail(FString::Printf(TEXT("laser test timeout state=%s hp=%d"), *Queen->GetStateLabel(), RunSub ? RunSub->GetHealth() : -1));
			return;
		}
		if (!bFlagA)
		{
			if (Queen->GetQueenState() == EQueenState::LaserWindup || Queen->GetQueenState() == EQueenState::LaserSweep)
			{
				if (RunSub)
				{
					RunSub->HealToFull();
				}
				bFlagA = true;
			}
			else
			{
				KeepAlive(Now);
			}
		}
		if (bFlagA && !bFlagB && Queen->GetQueenState() == EQueenState::LaserSweep && RunSub && RunSub->GetHealth() < 100)
		{
			bFlagB = true;
			UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke laser damage PASS hp=%d progress=%.2f"),
				RunSub->GetHealth(), Queen->GetLaserProgress());
		}
		if (bFlagA && Queen->GetQueenState() != EQueenState::LaserSweep && Queen->GetQueenState() != EQueenState::LaserWindup)
		{
			if (!bFlagB)
			{
				Fail(TEXT("low laser sweep never damaged the stationary grounded player"));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke laser PASS"));
			if (RunSub)
			{
				RunSub->HealToFull();
			}
			Go(7, Now);
		}
		break;

	case 7:
		if (Now - StepStart > DeathTimeout)
		{
			Fail(FString::Printf(TEXT("boss death/victory timeout state=%s hp=%.0f won=%d"),
				*Queen->GetStateLabel(), Queen->GetHP(), GM->IsLayerWon() ? 1 : 0));
			return;
		}
		if (!bFlagA)
		{
			FHitResult Hit;
			FPointDamageEvent Phase3Hit(3100.f, Hit, FVector::UpVector, nullptr);
			Queen->TakeDamage(3100.f, Phase3Hit, nullptr, Player);
			if (Queen->GetPhase() != 3 || Queen->GetQueenState() != EQueenState::Stagger)
			{
				Fail(FString::Printf(TEXT("phase 3 transition wrong phase=%d state=%s hp=%.0f"),
					Queen->GetPhase(), *Queen->GetStateLabel(), Queen->GetHP()));
				return;
			}
			UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke phase3 PASS hp=%.0f"), Queen->GetHP());
			FPointDamageEvent Lethal(99999.f, Hit, FVector::UpVector, nullptr);
			Queen->TakeDamage(99999.f, Lethal, nullptr, Player);
			if (!Queen->IsBossDead())
			{
				Fail(TEXT("boss did not enter Dead state on lethal damage"));
				return;
			}
			bFlagA = true;
		}
		if (GM->IsLayerWon())
		{
			UE_LOG(LogERWFC, Log, TEXT("[Arena] Smoke PASS parts=%d fight=%.1fs phase=%d launched=%d defeated=%d weapons=%d"),
				BootChamberParts, GM->GetFightDurationSeconds(), Queen->GetPhase(), Queen->GetLaunchedMissileCount(),
				GM->GetDronesDefeated(), UERWeaponSubsystem::Get(World) ? UERWeaponSubsystem::Get(World)->GetUnlockedWeaponCount() : 0);
			bFinished = true;
			bSmokeActive = false;
			FPlatformMisc::RequestExit(false);
		}
		break;

	default:
		break;
	}
#endif
}
#endif
