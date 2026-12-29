#include "Sanctum/Architecture/SanctumBuilder.h"

#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Core/ERAssetCatalog.h"
#include "Core/ERLog.h"
#include "Engine/CollisionProfile.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace ER::Sanctum
{
namespace
{
	// Orbital primitives travel tens of metres per second. These copies sample
	// primitive-local coordinates so their surface projection does not slide.
	const TCHAR* OrbitalReplacementFor(const UMaterialInterface* Source)
	{
		if (!Source) return nullptr;
		const FName Name = Source->GetFName();
		if (Name == TEXT("M_TemplePrecast")) return TEXT("/Game/Orbital/Materials/M_OrbitalPrecast.M_OrbitalPrecast");
		if (Name == TEXT("M_SanctumAshlar")) return TEXT("/Game/Orbital/Materials/M_OrbitalAshlar.M_OrbitalAshlar");
		if (Name == TEXT("M_TempleInlay")) return TEXT("/Game/Orbital/Materials/M_OrbitalInlay.M_OrbitalInlay");
		if (Name == TEXT("M_Voxel_Glow")) return TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow");
		if (Name == TEXT("M_TempleBark")) return TEXT("/Game/Orbital/Materials/M_OrbitalTempleBark.M_OrbitalTempleBark");
		if (Name == TEXT("M_TempleSilver")) return TEXT("/Game/Orbital/Materials/M_OrbitalTempleSilver.M_OrbitalTempleSilver");
		if (Name == TEXT("M_TemplePearl")) return TEXT("/Game/Orbital/Materials/M_OrbitalTemplePearl.M_OrbitalTemplePearl");
		if (Name == TEXT("M_TempleOrbit")) return TEXT("/Game/Orbital/Materials/M_OrbitalTempleOrbit.M_OrbitalTempleOrbit");
		if (Name == TEXT("M_TempleSpectrum")) return TEXT("/Game/Orbital/Materials/M_OrbitalTempleSpectrum.M_OrbitalTempleSpectrum");
		if (Name == TEXT("MI_Ground_Cover")) return TEXT("/Game/Orbital/Foliage/MI_OrbitalGroundCover.MI_OrbitalGroundCover");
		if (Name == TEXT("MI_Tree_Leaves")) return TEXT("/Game/Orbital/Foliage/MI_OrbitalTreeLeaves.MI_OrbitalTreeLeaves");
		if (Name == TEXT("M_Foliage")) return TEXT("/Game/Orbital/Foliage/M_OrbitalFoliage.M_OrbitalFoliage");
		if (Name == TEXT("MTL_MWAM_CoverFoliage_MASTER")) return TEXT("/Game/Orbital/Foliage/MTL_OrbitalCoverFoliage.MTL_OrbitalCoverFoliage");
		return nullptr;
	}

	void ReplaceWorldProjectionMaterials(const UObject* WorldContext, UStaticMeshComponent* Component)
	{
		if (!Component) return;
		const int32 Slots = Component->GetNumMaterials();
		for (int32 Slot = 0; Slot < Slots; ++Slot)
		{
			const TCHAR* Path = OrbitalReplacementFor(Component->GetMaterial(Slot));
			if (!Path) continue;
			if (UMaterialInterface* Replacement = UERAssetCatalog::Load<UMaterialInterface>(WorldContext, Path))
			{
				Component->SetMaterial(Slot, Replacement);
			}
			else
			{
				UE_LOG(LogERWFC, Error, TEXT("[Sanctum] Missing orbital material %s"), Path);
			}
		}
	}
}

FSanctumBuilder::FSanctumBuilder(AActor* InOwner, TSubclassOf<UInstancedStaticMeshComponent> InMovingBatch,
	bool bInOrbitalMaterials)
	: Owner(InOwner), MovingBatch(InMovingBatch), bOrbitalMaterials(bInOrbitalMaterials)
{
	auto LoadMesh = [this](const TCHAR* Path) { return UERAssetCatalog::Load<UStaticMesh>(Owner, Path); };
	auto LoadMat = [this](const TCHAR* Path) { return UERAssetCatalog::Load<UMaterialInterface>(Owner, Path); };

	auto* Cube = LoadMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	auto* Concrete = LoadMat(bOrbitalMaterials
		? TEXT("/Game/Orbital/Materials/M_OrbitalPrecast.M_OrbitalPrecast")
		: TEXT("/Game/WFC/Temple/M_TemplePrecast.M_TemplePrecast"));
	auto* Inlay = LoadMat(bOrbitalMaterials
		? TEXT("/Game/Orbital/Materials/M_OrbitalInlay.M_OrbitalInlay")
		: TEXT("/Game/WFC/Temple/M_TempleInlay.M_TempleInlay"));
	auto* Ashlar = LoadMat(bOrbitalMaterials
		? TEXT("/Game/Orbital/Materials/M_OrbitalAshlar.M_OrbitalAshlar")
		: TEXT("/Game/Sanctum/Art/M_SanctumAshlar.M_SanctumAshlar"));
	auto* Corona = LoadMat(TEXT("/Game/Sanctum/Art/M_SanctumCorona.M_SanctumCorona"));
	auto* Glow = LoadMat(bOrbitalMaterials
		? TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow")
		: TEXT("/Game/Voxel/Materials/M_Voxel_Glow.M_Voxel_Glow"));
	for (int32 I = 0; I < Oculus; ++I) Mesh[I] = Cube;

	if (Inlay)
	{
		if (auto* WaterMaterial = UMaterialInstanceDynamic::Create(Inlay, Owner))
		{
			WaterMaterial->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.023f, .096f, .113f));
			WaterMaterial->SetScalarParameterValue(TEXT("Metal"), .15f);
			WaterMaterial->SetScalarParameterValue(TEXT("Roughness"), .19f);
			WaterMaterial->SetScalarParameterValue(TEXT("Ripple"), .08f);
			Mat[Water] = WaterMaterial;
		}
	}

	for (int32 I : {Slab, Stone, Metal})
	{
		UMaterialInterface* Base = (I == Metal) ? Inlay : Concrete;
		if (auto* M = Base ? UMaterialInstanceDynamic::Create(Base, Owner) : nullptr)
		{
			M->SetVectorParameterValue(TEXT("Tint"), I == Metal ? FLinearColor(.56f, .37f, .16f) :
				I == Slab ? FLinearColor(.53f, .555f, .565f) : FLinearColor(.73f, .735f, .705f));
			Mat[I] = M;
		}
	}
	Mat[Porcelain] = Mat[Stone]; // Non-blocking white relief.

	auto StoneFinish = [&](EFinish Id, FLinearColor Tone, float Roughness)
	{
		UMaterialInterface* Base = Ashlar ? Ashlar : Concrete;
		if (auto* M = Base ? UMaterialInstanceDynamic::Create(Base, Owner) : nullptr)
		{
			M->SetVectorParameterValue(TEXT("Tint"), Tone);
			M->SetScalarParameterValue(TEXT("Roughness"), Roughness);
			Mat[Id] = M;
		}
	};
	StoneFinish(Onyx, {.026f, .031f, .043f}, .35f);
	StoneFinish(Ink, {.012f, .016f, .024f}, .44f);
	StoneFinish(Paving, {.061f, .074f, .093f}, .29f);
	StoneFinish(CeilingPanel, {.052f, .063f, .082f}, .53f);
	Mat[StairCore] = Mat[Porcelain];
	Mat[WallPanel] = Mat[Stone];

	Mesh[Halo] = Mesh[Sun] = LoadMesh(TEXT("/Engine/BasicShapes/Plane.Plane"));
	Mesh[Nucleus] = LoadMesh(TEXT("/Game/Sanctum/Art/frac_03/StaticMeshes/frac_03.frac_03"));
	Mat[Nucleus] = Mat[Metal];

	if (Corona && Ashlar)
	{
		for (int32 I : {Halo, Sun})
		{
			if (auto* M = UMaterialInstanceDynamic::Create(Corona, Owner))
			{
				M->SetVectorParameterValue(TEXT("Radiance"), I == Halo ? FLinearColor(.86f, 1.13f, 1.21f) : FLinearColor(2.f, 1.18f, .42f));
				Mat[I] = M;
			}
		}
	}
	else
	{
		UE_LOG(LogERWFC, Error, TEXT("[Sanctum] Missing Sanctum art materials"));
	}

	if (Glow)
	{
		for (int32 I : {Lamp, Amber, Ice})
		{
			if (auto* M = UMaterialInstanceDynamic::Create(Glow, Owner))
			{
				const FLinearColor Hue = I == Lamp ? FLinearColor(1, .94f, .81f) : I == Amber ? FLinearColor(1, .24f, .045f) : Cool;
				for (const TCHAR* Param : {TEXT("ColorA"), TEXT("ColorB")}) M->SetVectorParameterValue(Param, Hue);
				M->SetScalarParameterValue(TEXT("EmissiveStrength"), I == Amber ? 5.f : 3.f);
				M->SetScalarParameterValue(TEXT("FlowSpeed"), 0);
				Mat[I] = M;
			}
		}
	}

	const TCHAR* Names[] = {TEXT("Oculus"), TEXT("Arcade"), TEXT("Belfry"), nullptr, TEXT("SilverTree"),
		TEXT("Vault"), TEXT("Lantern"), TEXT("Votive"), TEXT("Clepsydra")};
	static_assert(UE_ARRAY_COUNT(Names) == Flowers - Oculus);
	for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Names)); ++I)
		if (Names[I]) Mesh[Oculus + I] = LoadMesh(*FString::Printf(TEXT("/Game/WFC/Temple/SM_Temple%s.SM_Temple%s"), Names[I], Names[I]));
	Mesh[Rib] = LoadMesh(TEXT("/Game/Sanctum/Art/SM_SanctumArch/StaticMeshes/SM_SanctumArch.SM_SanctumArch"));

	Mesh[Flowers] = LoadMesh(TEXT("/Game/Foliage/Foliage/Flower/SM_Flower_02.SM_Flower_02"));

	const TCHAR* Details[] = {TEXT("Grip"), TEXT("Wire"), TEXT("Shoe"), TEXT("HelixL"), TEXT("HelixR"),
		TEXT("Spindle"), TEXT("Tread"), TEXT("Sector"), TEXT("SectorL"), TEXT("Tetra"), TEXT("Calyx")};
	static_assert(UE_ARRAY_COUNT(Details) == Count - Grip);
	for (int32 I = Grip; I < Count; ++I)
	{
		const FString Name = FString(TEXT("SM_Sanctum")) + Details[I - Grip];
		Mesh[I] = LoadMesh(*FString::Printf(
			TEXT("/Game/Sanctum/Art/%s/StaticMeshes/%s.%s"), *Name, *Name, *Name));
	}

	for (int32 I = 0; I < FirTreeCount; ++I)
	{
		FirMeshes[I] = LoadMesh(*FString::Printf(
			TEXT("/Game/Foliage/Tree/SM_Fir_Tree_%02d.SM_Fir_Tree_%02d"), I + 1, I + 1));
	}
}

void FSanctumBuilder::Frame(FVector P, double Yaw)
{
	Origin = P;
	Basis = FRotator(0, Yaw, 0).Quaternion();
}

void FSanctumBuilder::Part(EFinish M, FVector P, FVector Size, double Yaw)
{
	check(Size.GetMin() > 0);
	Parts[M].Emplace(Basis * FRotator(0, Yaw, 0).Quaternion(), World(P), M < Oculus ? Size * .01 : Size);
}

void FSanctumBuilder::Ramp(FVector From, FVector To, double Width)
{
	const FQuat Slope = (To - From).Rotation().Quaternion();
	Parts[Slab].Emplace(Basis * Slope, World((From + To) * .5 - Slope.GetUpVector() * 48),
		FVector(FVector::Distance(From, To), Width, 96) * .01);
	FasciaPanels(From, To, Width, 96, Slab);
}

void FSanctumBuilder::OrientedBox(EFinish M, FVector P, FVector Size, const FQuat& LocalRot)
{
	check(Size.GetMin() > 0);
	Parts[M].Emplace(Basis * LocalRot, World(P), M < Oculus ? Size * .01 : Size);
}

void FSanctumBuilder::Box(EFinish M, double X, double Y, double Z, double L, double W, double H)
{
	Part(M, {X, Y, Z}, {L, W, H});
}

void FSanctumBuilder::ArcadeWithCollision(FVector P, FVector Scale, double Yaw)
{
	Part(Arcade, P, Scale, Yaw);
	const FQuat Rot = FRotator(0, Yaw, 0).Quaternion();
	for (int32 S : {-1, 1})
		Part(Collider, P + Rot.RotateVector({S * 258. * Scale.X, 0, 520. * Scale.Z}), {80. * Scale.X, 124. * Scale.Y, 1040. * Scale.Z}, Yaw);
}

void FSanctumBuilder::Atmosphere()
{
	if (UWorld* WorldPtr = Owner ? Owner->GetWorld() : nullptr)
	{
		for (TActorIterator<AExponentialHeightFog> It(WorldPtr); It; ++It)
		{
			return;
		}
	}
	auto* Fog = NewObject<UExponentialHeightFogComponent>(Owner);
	Fog->SetupAttachment(Owner->GetRootComponent());
	Fog->SetFogDensity(.029f);
	Fog->SetFogHeightFalloff(.055f);
	Fog->SetFogInscatteringColor({.13f, .17f, .23f});
	Fog->SetFogMaxOpacity(.32f);
	Fog->SetStartDistance(550);
	Fog->SetVolumetricFog(true);
	Fog->SetVolumetricFogDistance(8500);
	Fog->SetVolumetricFogExtinctionScale(.64f);
	Fog->SetVolumetricFogScatteringDistribution(.35f);
	Fog->RegisterComponent();
}

void FSanctumBuilder::Light(FVector P, FLinearColor Color, float Power, float Radius, bool bKey)
{
	UPointLightComponent* L;
	if (bKey)
	{
		auto* Spot = NewObject<USpotLightComponent>(Owner);
		Spot->SetInnerConeAngle(16);
		Spot->SetOuterConeAngle(43);
		Spot->SetSourceRadius(42);
		Spot->SetCastVolumetricShadow(true);
		L = Spot;
	}
	else
	{
		L = NewObject<UPointLightComponent>(Owner);
	}
	L->SetupAttachment(Owner->GetRootComponent());
	L->SetMobility(EComponentMobility::Movable);
	L->SetRelativeLocation(World(P));
	if (bKey) L->SetRelativeRotation(Basis * (-P).Rotation().Quaternion());
	L->SetCastShadows(bKey);
	if (MovingBatch)
	{
		L->SetLightingChannels(true, true, false);
	}
	// 独立 Lvl_Sanctum 与轨道圣匣统一启用最大绘制距离与淡出，避免 60-100+ Movable 灯光全图常驻着色。
	L->MaxDrawDistance = bKey ? 13500.f : 9400.f;
	L->MaxDistanceFadeRange = 1800.f;
	L->SetVolumetricScatteringIntensity(bKey ? 1.45f : .065f);
	L->SetUseInverseSquaredFalloff(false);
	L->SetLightFalloffExponent(2);
	L->SetLightColor(Color);
	L->SetIntensity(Power);
	L->SetAttenuationRadius(Radius);
	L->RegisterComponent();
}

void FSanctumBuilder::Flush()
{
	auto NewBatch = [this]()
	{
		auto* C = NewObject<UInstancedStaticMeshComponent>(Owner,
			MovingBatch ? MovingBatch.Get() : UInstancedStaticMeshComponent::StaticClass());
		C->SetupAttachment(Owner->GetRootComponent());
		if (MovingBatch)
		{
			C->SetMobility(EComponentMobility::Movable);
			C->SetGenerateOverlapEvents(false);
			// Receive interior lights without the unshadowed solar key.
			C->SetLightingChannels(false, true, false);
		}
		return C;
	};
	for (int32 I = 0; I < Count; ++I)
	{
		if (Parts[I].IsEmpty()) continue;
		if (!Mesh[I]) { UE_LOG(LogERWFC, Error, TEXT("[Sanctum] Missing mesh %d"), I); continue; }
		auto* C = NewBatch();
		C->SetStaticMesh(Mesh[I]);
		if (Mat[I]) C->SetMaterial(0, Mat[I]);
		if (I >= Grip)
		{
			C->SetMaterialByName(TEXT("Ivory"), Mat[Porcelain]);
			C->SetMaterialByName(TEXT("Aurum"), Mat[Metal]);
			C->SetMaterialByName(TEXT("Basalt"), Mat[Ink]);
		}
		if (bOrbitalMaterials) ReplaceWorldProjectionMaterials(Owner, C);
		const bool bNav = I == Slab || I == Onyx || I == Collider || I == Paving;
		const bool bSolid = bNav || I == Stone || I == Guard;
		C->SetCollisionProfileName(bSolid ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
		C->SetCanEverAffectNavigation(bNav && !MovingBatch);
		if (I == WallPanel || I == CeilingPanel)
		{
			C->ComponentTags.Add(I == WallPanel ? TEXT("SanctumWallPanel") : TEXT("SanctumCeilingPanel"));
			C->SetCullDistances(0, 12500);
			C->SetAffectDistanceFieldLighting(false);
			C->SetAffectDynamicIndirectLighting(false);
			C->SetVisibleInRayTracing(false);
		}
		if (I == Collider || I == Guard)
		{
			C->SetVisibility(false);
			C->SetHiddenInGame(true);
			C->SetCastShadow(false);
		}
		else if ((I >= Lamp && I <= Ice) || I == Halo || I == Sun)
		{
			C->SetCastShadow(false);
		}
		C->AddInstances(Parts[I], false, false, false);
		C->RegisterComponent();
	}
	for (EPanelLayer Layer : {EPanelLayer::Mass, EPanelLayer::Relief, EPanelLayer::Chip})
	{
		const bool bChip = Layer == EPanelLayer::Chip;
		for (const auto& Batch : PanelParts[int32(Layer)])
		{
			auto* C = NewBatch();
			C->SetStaticMesh(Mesh[Slab]);
			C->SetMaterial(0, Batch.Key);
			if (bOrbitalMaterials) ReplaceWorldProjectionMaterials(Owner, C);
			C->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
			C->SetCanEverAffectNavigation(false);
			C->ComponentTags.Add(bChip ? TEXT("SanctumChip") :
				Layer == EPanelLayer::Mass ? TEXT("SanctumMass") : TEXT("SanctumRelief"));
			C->SetCullDistances(0, bChip ? 4200 : 12500);
			C->SetAffectDistanceFieldLighting(false);
			C->SetAffectDynamicIndirectLighting(false);
			C->SetVisibleInRayTracing(false);
			if (bChip || MovingBatch) C->SetCastShadow(false);
			C->AddInstances(Batch.Value, false, false, false);
			C->RegisterComponent();
		}
	}
	for (int32 I = 0; I < FirTreeCount; ++I)
	{
		if (FirParts[I].IsEmpty() || !FirMeshes[I]) continue;
		auto* C = NewBatch();
		C->SetStaticMesh(FirMeshes[I]);
		if (bOrbitalMaterials) ReplaceWorldProjectionMaterials(Owner, C);
		C->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		C->SetCanEverAffectNavigation(false);
		C->AddInstances(FirParts[I], false, false, false);
		C->RegisterComponent();
	}
}

UStaticMeshComponent* FSanctumBuilder::Movable(EFinish M)
{
	auto* C = NewObject<UStaticMeshComponent>(Owner);
	C->SetupAttachment(Owner->GetRootComponent());
	C->SetMobility(EComponentMobility::Movable);
	C->SetStaticMesh(Mesh[M]);
	C->SetMaterial(0, Mat[M]);
	if (bOrbitalMaterials) ReplaceWorldProjectionMaterials(Owner, C);
	C->SetCollisionProfileName(M == Onyx ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
	C->SetCanEverAffectNavigation(false);
	C->SetCastShadow(false);
	C->SetVisibility(false);
	C->RegisterComponent();
	return C;
}

void FSanctumBuilder::Footlight(double X, double Y)
{
	Box(Porcelain, X, Y, 1, 82, 82, 2);
	Box(Ink, X, Y, 5, 56, 56, 6);
	Box(Metal, X, Y, 9, 48, 48, 2);
	Box(Porcelain, X, Y, 17, 44, 44, 14);
	Box(Lamp, X, Y, 34, 21, 21, 20);
}

void FSanctumBuilder::Hallway(const FRoom& A, const FRoom& B)
{
	const FVector Axis = (B.Center() - A.Center()).GetSafeNormal();
	Frame(A.Center() + Axis * A.Half, Axis.Rotation().Yaw);
	const double L = Pitch - A.Half - B.Half;
	Box(Paving, L / 2, 0, -50, L, 840, 100);
	Box(Onyx, L / 2, 0, 490, L, 840, 100);
	const int32 Bays = FMath::Max(3, FMath::RoundToInt(L / 410.));
	const double Span = L / Bays;
	const bool bGold = B.Hall == EHall::Gate;
	const bool bGallery = B.Hall == EHall::Garden || B.Hall == EHall::Abbey;
	const double LightWidth = bGallery ? 390. : 196.;
	Box(Lamp, L / 2, 0, 435, Span * .84, LightWidth, 8);
	HallwayPanels(L, LightWidth, A.DetailSeed ^ B.DetailSeed);
	for (int32 J = 1; J < Bays; ++J)
	{
		const double X = J * Span;
		Box(Porcelain, X, 0, 417, 38, 602, 44);
		Box(Metal, X, 0, 393, 8, 578, 4);
		for (int32 S : {-1, 1})
		{
			Box(Stone, X, S * 305, 220, 36, 30, 440);
			Box(Porcelain, X, S * 284, 219, 22, 12, 388);
			if (J == 1 || J == Bays - 1)
			{
				Box(bGold ? Metal : Ice, X, S * 276, 215, 10, 5, 378);
				Footlight(X, S * 235);
			}
		}
	}
	for (int32 S : {-1, 1})
	{
		Box(Slab, L / 2, 370 * S, 220, L, 100, 440);
		Box(Ink, L / 2, 316 * S, 112, L, 9, 224);
		Box(Metal, L / 2, 312 * S, 227, L, 10, 6);
		Box(bGold ? Metal : Ice, L / 2, 309 * S, 18, L, 6, 4);
		Box(Porcelain, L / 2, 180 * S, .55, L, 9, 1.1);
		Box(Metal, L / 2, 169 * S, .55, L, 2, 1.1);
		Box(Ink, L / 2, 241 * S, 415, L, 60, 48);
		Box(Lamp, L / 2, 215 * S, 388, L - 110, 6, 6);
	}
	Light({L / 2, 0, 343}, bGold ? Warm : Cool, bGallery ? 3.2f : 2.4f, L * .59f);
}

void FSanctumBuilder::Relief(double X, double Y, int32 Side, double H, FRandomStream& Cuts)
{
	const double Drop = H * Cuts.FRandRange(.43f, .80f);
	Box(Porcelain, X - 34, Y + Side * 99, H - Drop / 2, 68, 80, Drop);
	Box(Ink, X - 40, Y + Side * 144, H - Drop * .47, 31, 10, Drop * .94);
	Box(Metal, X - 68, Y + Side * 82, H - Drop + 12, 6, 42, 8);
	for (int32 K = 0; K < 4; ++K)
	{
		const double Length = Drop * Cuts.FRandRange(.16f, .74f);
		const double Base = H - Drop + Cuts.RandRange(24, 136);
		const double Face = X - 73 - K * 3;
		const double V = Y + Side * (72 + K * 16);
		Box(Porcelain, Face, V, Base + Length / 2, 12 + K * 6, 13, Length);
		if (K % 2 == 0)
		{
			Box(Ink, Face - 7 - K * 3, V, Base + Length * .37, 3, 3, Length * .72);
			Box(Metal, Face - 9 - K * 3, V, Base + 10, 3, 7, 14);
		}
	}
}

void FSanctumBuilder::Envelope(const FRoom& R, int32 PosterWallDir)
{
	const double A = R.Half, H = R.Height;
	Frame(R.Center());
	Box(Onyx, 0, 0, H + 60, 2 * A + 240, 2 * A + 240, 120);
	CeilingPanels(R);
	for (int32 D = 0; D < 4; ++D)
	{
		Frame(R.Center(), D * 90);
		WallPanels(R, D, D == PosterWallDir);
		FRandomStream Cuts(R.DetailSeed ^ (0x3151A + D * 7919));
		if (!R.Open(D)) Box(Slab, A + 60, 0, H / 2, 120, 2 * A + 120, H);
		else
		{
			Box(Slab, A + 60, 0, (H + DoorHeight) / 2, 120, DoorHalf * 2, H - DoorHeight);
			for (int32 S : {-1, 1})
			{
				Box(Slab, A + 60, S * (A + 60 + DoorHalf) / 2, H / 2, 120, A + 60 - DoorHalf, H);
				Box(Onyx, A - 58, S * 393, 270, 116, 146, 540);
				Box(Ice, A - 118, S * 330, 220, 6, 9, 440);
				Box(Metal, A - 119, S * 349, 236, 7, 4, 472);
				Box(Porcelain, A - 127, S * 437, 259, 24, 41, 518);
				Box(Ink, A - 122, S * 394, 80, 14, 36, 160);
				for (int32 J = 0; J < 3; ++J)
					Box(Metal, A - 132, S * 394, 170 + J * 10, 7, 28, 4);
			}
			Box(Onyx, A - 58, 0, 490, 116, 640, 100);
			Box(Ice, A - 118, 0, 444, 6, 669, 8);
			Box(Metal, A - 119, 0, 474, 7, 702, 4);
			Box(Porcelain, A - 135, 0, 527, 54, 932, 24);
			Box(Metal, A - 80, 0, .6, 145, 630, 1.2);
			Box(Ink, A - 81, 0, 1.55, 105, 614, .7);
		}
		Box(Ink, A - 22, 0, H - 160, 48, 2 * A, 320);
		Box(Lamp, A - 53, 0, H - 306, 16, A * .76, 9);
		for (int32 S : {-1, 1})
		{
			Box(Ink, A - 10, S * (A + 520) / 2, 52, 22, A - 520, 104);
			for (int32 J = 0; J < 3; ++J)
			{
				const double Y = S * (A - 225 - J * (A - 1140) / 3);
				Box(Stone, A - 69, Y, H / 2, 138, 116, H);
				PilasterPanels({A - 138, Y, 0}, H, R.DetailSeed ^ (D * 937 + S * (J + 1) * 131));
				Box(Ink, A - 140, Y, H * .53, 8, 22, H * .88);
				if (J == 1 && H > 2000) Relief(A - 138, Y, S, H - 320, Cuts);
			}
		}
	}
}

void FSanctumBuilder::Balustrade(FVector A, FVector B, bool bDeck)
{
	const FVector Delta = B - A;
	const double Length = Delta.Size();
	const FQuat Slope = Delta.Rotation().Quaternion();
	auto Sweep = [&](EFinish Id, double Z)
	{
		Parts[Id].Emplace(Basis * Slope, World(A + FVector(0, 0, Z)), FVector(Length * .01, 1, 1));
	};
	Sweep(Grip, 102);
	Sweep(Wire, 75);
	Sweep(Wire, 33);
	Sweep(Shoe, bDeck ? -12 : 0);
	const int32 Bays = FMath::Max(1, FMath::RoundToInt(Delta.Size2D() / 164.));
	for (int32 J = 0; J <= Bays; ++J)
	{
		const FVector Joint = A + Delta * (double(J) / Bays);
		bool bShared = false;
		if (J == 0 || J == Bays)
		{
			const FVector P = World(Joint);
			EndPosts.Add(FIntVector(FMath::RoundToInt(P.X), FMath::RoundToInt(P.Y), FMath::RoundToInt(P.Z)), &bShared);
		}
		if (!bShared) Part(Spindle, Joint, {1, 1, 1});
		if (J == Bays || Length < 90) continue;
		for (int32 K : {1, 2})
		{
			const FVector Stile = Joint + Delta * (K / (3. * Bays));
			Parts[Wire].Emplace(Basis * FRotator(90, 0, 0).Quaternion(), World(Stile), FVector(.97, 1, 1));
		}
	}
	if (!bDeck)
		Parts[Guard].Emplace(Basis * Slope, World((A + B) * .5 + FVector(0, 0, 102)), FVector(Length, 14, 12) * .01);
}

void FSanctumBuilder::StepBlock(FVector Top, double Run, double Width, double Depth, double Yaw, double Rise)
{
	Part(Collider, Top - FVector(0, 0, Depth * .5), {Run, Width, Depth}, Yaw);
	Part(TreadCap, Top, {Run / 40., Width / 100., Rise / 20.}, Yaw);
	if (Depth > Rise)
		Part(StairCore, Top - FVector(0, 0, (Depth + Rise) * .5), {Run, Width, Depth - Rise}, Yaw);
}

void FSanctumBuilder::Flight(FVector Start, int32 Direction, int32 Steps, double Tread, double Width)
{
	for (int32 J = 0; J < Steps; ++J)
	{
		const double X = Start.X + Direction * (J + .5) * Tread;
		const double Rise = (J + 1) * 20.;
		StepBlock({X, Start.Y, Start.Z + Rise}, Tread, Width, Rise, Direction > 0 ? 0 : 180, 20);
	}
	StairPanels(Start, {Direction * Steps * Tread, 0, Steps * 20.}, Width, Steps);
	if (Start.Z < 0) return;
	for (int32 S : {-1, 1})
	{
		const FVector Foot = Start + FVector(0, S * (Width / 2 - 7), 0);
		const FVector Run(Direction * Steps * Tread, 0, Steps * 20.);
		Balustrade(Foot, Foot + Run);
		for (double Drop : {42., 54.})
		{
			const double Fraction = Drop / Run.Z;
			const FVector Inset = Foot + Run * Fraction + FVector(0, S * 7., -Drop);
			Parts[Wire].Emplace(Basis * Run.Rotation().Quaternion(), World(Inset),
				FVector(Run.Size() * (1 - Fraction) * .01, .82, .82));
		}
	}
}

void FSanctumBuilder::PerlinFloor(const FRoom& R, const FInterior& Interior, const FRoomAssembly& Assembly, bool bDark, bool bHasSunkenPit)
{
	FRandomStream TerrainRng(R.DetailSeed ^ 0x5F1004);
	const double A = R.Half;
	const int32 Cells = FMath::Clamp(FMath::RoundToInt((2.0 * A) / 340.0), 16, 24);
	const double Step = (2.0 * A) / Cells;
	const EFinish Finish = bDark ? Paving : Slab;

	const double CollarOuter = 1300.0 + Step * 1.25;
	if (!bHasSunkenPit)
	{
		Box(Finish, 0, 0, -210, 2 * A, 2 * A, 120);
	}
	else
	{
		const double CollarW = CollarOuter - 1300.0;
		const double CollarMid = (CollarOuter + 1300.0) * 0.5;
		for (int32 S : {-1, 1})
		{
			Box(Slab, S * CollarMid, 0, -300, CollarW, 2.0 * CollarOuter, 600);
			Box(Slab, 0, S * CollarMid, -300, 2600, CollarW, 600);
			Box(Slab, S * (A + 1300.) * .5, 0, -210, A - 1300., 2 * A, 120);
			Box(Slab, 0, S * (A + 1300.) * .5, -210, 2600, A - 1300., 120);
		}
	}

	const float Severity = TerrainRng.FRand();
	double Amp = 40.0, Wavelength = 1800.0, Oct2Weight = 0.2;
	if (R.Hall == EHall::Arrival)
	{
		Amp = TerrainRng.FRandRange(20.f, 48.f);
		Wavelength = TerrainRng.FRandRange(1650.f, 2350.f);
		Oct2Weight = 0.2;
	}
	else if (Severity < 0.25f)
	{
		Amp = TerrainRng.FRandRange(22.f, 44.f);
		Wavelength = TerrainRng.FRandRange(2200.f, 2900.f);
		Oct2Weight = 0.15;
	}
	else if (Severity < 0.70f)
	{
		Amp = TerrainRng.FRandRange(50.f, 88.f);
		Wavelength = TerrainRng.FRandRange(1500.f, 2150.f);
		Oct2Weight = 0.28;
	}
	else
	{
		Amp = TerrainRng.FRandRange(94.f, 145.f);
		Wavelength = TerrainRng.FRandRange(1150.f, 1650.f);
		Oct2Weight = 0.38;
	}

	const double OffX = TerrainRng.FRandRange(-500.f, 500.f);
	const double OffY = TerrainRng.FRandRange(-500.f, 500.f);
	const double Theta = TerrainRng.FRandRange(0.f, float(2.0 * PI));
	const double CosT = FMath::Cos(Theta), SinT = FMath::Sin(Theta);
	const double Bias = TerrainRng.FRandRange(-0.15f, 0.25f) * Amp;
	FRandomStream JointRng(R.DetailSeed ^ 0x6A9E32);

	const FTowerGallery Gallery = R.Hall == EHall::Towers ? PlanTowerGallery(R) : FTowerGallery{};
	const FVector TowerFoot = R.Hall == EHall::Towers
		? FRotator(0, Gallery.Yaw, 0).RotateVector(FVector(2610.0, 385.0 * Gallery.Hand, 0.0))
		: FVector::ZeroVector;
	const FVector ChapelLoc = SideChapel(R, Assembly.Side);

	auto Smooth = [](double E0, double E1, double V) -> double
	{
		return FMath::SmoothStep(E0, E1, V);
	};
	auto Rot2D = [](double X, double Y, int32 QuarterTurns, double& OX, double& OY)
	{
		switch ((QuarterTurns % 4 + 4) % 4)
		{
		case 0: OX = X; OY = Y; break;
		case 1: OX = Y; OY = -X; break;
		case 2: OX = -X; OY = -Y; break;
		default: OX = -Y; OY = X; break;
		}
	};

	auto CalcMask = [&](double X, double Y) -> double
	{
		double M = 1.0;
		M *= Smooth(0.0, 420.0, A - 580.0 - FMath::Max(FMath::Abs(X), FMath::Abs(Y)));
		for (int32 D = 0; D < 4; ++D)
		{
			if (!R.Open(D)) continue;
			const int32 LD = (D - R.FocalWall() + 4) % 4;
			const FVector2D DoorPos(LD == 0 ? A : LD == 2 ? -A : 0.0, LD == 1 ? A : LD == 3 ? -A : 0.0);
			M *= Smooth(580.0, 1180.0, FVector2D::Distance(FVector2D(X, Y), DoorPos));
		}
		M *= Smooth(540.0, 960.0, FVector2D::Distance(FVector2D(X, Y), FVector2D(ChapelLoc.X, ChapelLoc.Y)));
		M *= Smooth(260.0, 560.0, FVector2D::Distance(FVector2D(X, Y), FVector2D(0.0, -850.0)));

		if (R.Hall == EHall::Arrival)
		{
			M *= Smooth(540.0, 880.0, FMath::Abs(Y));
			M *= Smooth(450.0, 850.0, FVector2D::Distance(FVector2D(X, Y), FVector2D(-1800.0, 0.0)));
		}
		else if (bHasSunkenPit)
		{
			M *= Smooth(CollarOuter + 40.0, CollarOuter + 520.0, FMath::Max(FMath::Abs(X), FMath::Abs(Y)));
			if (R.Hall == EHall::Hollow)
			{
				double UX, UY;
				Rot2D(X, Y, Interior.UpperAxis, UX, UY);
				auto MaskBridge = [&](int32 Lane)
				{
					if (FMath::Abs(UX) > 1150.0 && FMath::Abs(UX) < 2750.0)
						M *= Smooth(380.0, 720.0, FMath::Abs(UY - Lane * 650.0));
				};
				MaskBridge(Interior.UpperLane);
				if (Interior.bTwinBridges) MaskBridge(-Interior.UpperLane);
			}
		}
		else if (R.Hall == EHall::Towers)
		{
			M *= Smooth(960.0, 1380.0, FMath::Sqrt(X * X + Y * Y));
			if (Gallery.HasStair())
				M *= Smooth(520.0, 960.0, FVector2D::Distance(FVector2D(X, Y), FVector2D(TowerFoot.X, TowerFoot.Y)));
		}
		else if (R.Hall == EHall::Abbey)
		{
			double GX, GY;
			Rot2D(X, Y, Interior.GallerySide, GX, GY);
			M *= Smooth(500.0, 860.0, FVector2D::Distance(FVector2D(GX, GY), FVector2D(170.0, 0.0)));
			M *= Smooth(0.0, 420.0, 1580.0 - GX);
			if (GX > -780.0)
				M *= Smooth(0.0, 360.0, 1080.0 - FMath::Abs(GY));
		}
		else if (R.Hall == EHall::Garden)
		{
			M *= Smooth(500.0, 860.0, FMath::Sqrt(X * X + Y * Y));
			if (FMath::Abs(X) < 1920.0)
				M *= Smooth(420.0, 740.0, FMath::Abs(FMath::Abs(Y) - 1050.0));
			M *= Smooth(0.0, 420.0, 1520.0 - Y * Assembly.Side);
		}
		else if (R.Hall == EHall::Archive)
		{
			double TX, TY;
			Rot2D(X, Y, Assembly.Turn, TX, TY);
			M *= Smooth(0.0, 380.0, 1080.0 - FMath::Abs(TY));
			M *= Smooth(860.0, 1220.0, FMath::Sqrt(X * X + Y * Y));
		}
		else if (R.Hall == EHall::Theatre)
		{
			double TX, TY;
			Rot2D(X, Y, Assembly.Turn, TX, TY);
			M *= Smooth(0.0, 340.0, 820.0 - FMath::Abs(TY));
			M *= Smooth(0.0, 420.0, 1700.0 - FMath::Abs(TX));
			M *= Smooth(860.0, 1220.0, FMath::Sqrt(X * X + Y * Y));
		}
		else if (R.Hall == EHall::Gate)
		{
			M *= Smooth(0.0, 420.0, X - (-A + 700.0));
			M *= Smooth(0.0, 420.0, (A - 1280.0) - X);
			M *= Smooth(860.0, 1220.0, FVector2D::Distance(FVector2D(X, Y), FVector2D(-380.0, 0.0)));
		}
		return M;
	};

	TArray<double> HGrid;
	TArray<bool> Pinned;
	HGrid.Init(0.0, Cells * Cells);
	Pinned.Init(false, Cells * Cells);

	for (int32 Iy = 0; Iy < Cells; ++Iy)
	{
		for (int32 Ix = 0; Ix < Cells; ++Ix)
		{
			const int32 Idx = Iy * Cells + Ix;
			const double Cx = -A + (Ix + 0.5) * Step;
			const double Cy = -A + (Iy + 0.5) * Step;
			if (bHasSunkenPit && FMath::Abs(Cx) < 1300.0 + Step * 0.5 && FMath::Abs(Cy) < 1300.0 + Step * 0.5)
			{
				Pinned[Idx] = true;
				continue;
			}
			const double M = CalcMask(Cx, Cy);
			if (M <= 0.001)
			{
				Pinned[Idx] = true;
				continue;
			}
			const double RX = Cx * CosT - Cy * SinT;
			const double RY = Cx * SinT + Cy * CosT;
			const double N1 = FMath::PerlinNoise2D(FVector2D(RX / Wavelength + OffX, RY / Wavelength + OffY));
			const double N2 = Oct2Weight > 0.0
				? FMath::PerlinNoise2D(FVector2D((RX * 2.13) / Wavelength + OffX + 37.1, (RY * 2.13) / Wavelength + OffY - 19.7))
				: 0.0;
			const double Raw = ((N1 + Oct2Weight * N2) / (1.0 + Oct2Weight)) * Amp + Bias;
			HGrid[Idx] = FMath::Clamp(Raw * M, -105.0, 115.0);
		}
	}

	constexpr double MaxStepDelta = 22.0;
	for (int32 Pass = 0; Pass < 8; ++Pass)
	{
		for (int32 Iy = 0; Iy < Cells; ++Iy)
		{
			for (int32 Ix = 0; Ix < Cells; ++Ix)
			{
				const int32 Idx = Iy * Cells + Ix;
				if (Pinned[Idx]) continue;
				double HVal = HGrid[Idx];
				const int32 DX[4] = {1, -1, 0, 0}, DY[4] = {0, 0, 1, -1};
				for (int32 K = 0; K < 4; ++K)
				{
					const int32 Nx = Ix + DX[K], Ny = Iy + DY[K];
					if (Nx < 0 || Nx >= Cells || Ny < 0 || Ny >= Cells) continue;
					const double NVal = HGrid[Ny * Cells + Nx];
					HVal = FMath::Clamp(HVal, NVal - MaxStepDelta, NVal + MaxStepDelta);
				}
				HGrid[Idx] = HVal;
			}
		}
	}

	for (int32 Iy = 0; Iy < Cells; ++Iy)
	{
		for (int32 Ix = 0; Ix < Cells; ++Ix)
		{
			const int32 Idx = Iy * Cells + Ix;
			const double Cx = -A + (Ix + 0.5) * Step;
			const double Cy = -A + (Iy + 0.5) * Step;
			if (bHasSunkenPit && FMath::Abs(Cx) < 1300.0 + Step * 0.5 && FMath::Abs(Cy) < 1300.0 + Step * 0.5)
				continue;
			const double Top = HGrid[Idx];
			const double Base = -160.0;
			const double Thick = FMath::Max(40.0, Top - Base);
			Box(Finish, Cx, Cy, Base + Thick * 0.5, Step + 1.0, Step + 1.0, Thick);
			if (!Pinned[Idx] && Top > 36.0 && ((Ix + Iy) % 3 == 0))
			{
				Box(bDark ? Metal : Ink, Cx, Cy, Top + 0.8, Step * 0.72, 8.0, 1.6);
			}
			else if (!Pinned[Idx] && JointRng.FRand() < .23f)
			{
				// Echo the stepped wall joints at tile edges. Keep the middle
				// and all pinned door / landing tiles clear of surface accents.
				auto& Insets = PanelParts[int32(EPanelLayer::Chip)].FindOrAdd(Mat[Finish]);
				auto Inset = [&](double X, double Y, double Z, double L, double W, double H)
				{
					Insets.Emplace(Basis, World({X, Y, Z}), FVector(L, W, H) * .01);
				};
				const double SX = JointRng.RandRange(0, 1) ? 1. : -1.;
				const double SY = JointRng.RandRange(0, 1) ? 1. : -1.;
				const double L = Step * JointRng.FRandRange(.28f, .61f);
				const double X = Cx + SX * Step * .44, Y = Cy + SY * Step * .44;
				Inset(X - SX * L * .5, Y, Top + .20, L, 10, 1.2);
				Inset(X, Y - SY * L * .27, Top + .13, 19, L * .46, 1.);
				Inset(X - SX * 22, Y - SY * L * .17, Top + .08, 8, L * .22, .8);
			}
		}
	}
}

void FSanctumBuilder::Grove(double X, double Y, double Scale, FRandomStream& Rng, int32 TreeSeed)
{
	Box(Onyx, X, Y, 39, 640, 640, 78);
	Box(Metal, X, Y, 80, 610, 610, 4);
	Box(Ink, X, Y, 83, 580, 580, 5);
	const double Yaw = Rng.FRandRange(0, 360);
	TArray<int32, TInlineAllocator<FirTreeCount>> Valid;
	for (int32 I = 0; I < FirTreeCount; ++I)
		if (FirMeshes[I]) Valid.Add(I);
	if (!Valid.IsEmpty())
	{
		FRandomStream TreeRng(TreeSeed ^ 0x4F127E);
		const int32 Pick = Valid[TreeRng.RandRange(0, Valid.Num() - 1)];
		const FBox Bounds = FirMeshes[Pick]->GetBoundingBox();
		const double AboveGroundH = FMath::Max(Bounds.Max.Z, 100.0);
		const double S = (Scale * 960.0) / AboveGroundH;
		const FQuat Q(FVector::UpVector, FMath::DegreesToRadians(Yaw));
		FirParts[Pick].Emplace(Basis * Q, World(FVector(X, Y, 58.0)), FVector(S));
	}
	else
	{
		Part(Tree, {X, Y, 83}, FVector(Scale), Yaw);
	}
	Box(Collider, X, Y, 83 + 220 * Scale, 90 * Scale, 90 * Scale, 440 * Scale);
	if (Mesh[Flowers])
	{
		const FBox Bounds = Mesh[Flowers]->GetBoundingBox();
		const FVector Base(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Min.Z);
		for (int32 J = 0; J < 54; ++J)
		{
			const double Ang = J * 2.39996, Radius = 100 + 150 * FMath::Sqrt(J / 54.);
			const double S = Rng.FRandRange(52, 95) / FMath::Max(Bounds.GetSize().GetMax(), 1.);
			const FQuat Q(FVector::UpVector, Ang);
			Parts[Flowers].Emplace(Basis * Q, World(FVector(X + Radius * FMath::Sin(Ang), Y + Radius * FMath::Cos(Ang), 84) - Q.RotateVector(Base * S)), FVector(S));
		}
	}
	Light({X - 270, Y, 640}, Warm, 4.2f, 1580);
}

void FSanctumBuilder::SideAisle(const FRoom& R)
{
	const FAisle Bays = CollapseAisle(R.DetailSeed, ReserveAisle(R));
	for (int32 I = 0; I < BayCount; ++I)
	{
		const FVector Bay = AisleBay(I);
		const double X = Bay.X, Y = Bay.Y;
		switch (Bays[I])
		{
		case EBay::Open: break;
		case EBay::Pier:
			Box(Slab, X, Y, 421, 156, 146, 842);
			Box(Metal, X, Y, 849, 162, 150, 15);
			Box(Ink, X + 79, Y, 437, 4, 19, 790);
			break;
		case EBay::Screen:
			Box(Onyx, X, Y, 160, 108, 648, 320);
			Box(Stone, X, Y, 339, 122, 665, 38);
			Box(Ice, X + 56, Y, 277, 6, 485, 5);
			break;
		case EBay::Arch:
			Part(Rib, {X, Y, 0}, {1, 1, 1.16}, 90);
			for (int32 S : {-1, 1}) Box(Slab, X, Y + S * 311, 153, 74, 57, 306);
			Box(Onyx, X, Y, 652, 68, 580, 68);
			break;
		}
	}
}

void FSanctumBuilder::FurnishPerimeter(const FRoom& Room)
{
	const FQuat RoomBasis = Basis;
	FRandomStream Detail(Room.DetailSeed ^ 0x04E8AF);
	const double Wall = Room.Half;
	for (int32 Side : {-1, 1})
	{
		const int32 SideDir = (Room.FocalWall() + (Side > 0 ? 1 : 3)) % 4;
		if (Room.Hall == EHall::Gate && Room.Open(SideDir)) continue;
		Basis = RoomBasis * FRotator(0, Side * 90, 0).Quaternion();
		const double Offset = Side * Wall * .59;
		const double Gap = Detail.RandRange(94, 138);
		const double Crown = Room.Hall == EHall::Arrival ? 558. : Detail.RandRange(615, 976);
		const bool bVotive = Detail.RandRange(0, 2) != 0 && Room.Hall != EHall::Crypt;
		auto Bay = [&](EFinish MatId, double X, double Y, double Z, double L, double W, double H)
		{
			Box(MatId, Wall - X, Offset + Y, Z, L, W, H);
		};
		Bay(Onyx, 80, 0, Crown / 2, 160, 8 * Gap, Crown);
		Bay(Stone, 196, 0, Crown + 22, 375, 8 * Gap, 44);
		Bay(Stone, 195, 0, 25, 375, 8 * Gap, 50);
		if (bVotive)
		{
			Part(Votive, {Wall - 233, Offset, 48}, {Gap / 99., 1.35, (Crown - 48) / 480.}, 90);
		}
		else
		{
			for (int32 J : {-3, -2, -1, 1, 2, 3})
			{
				const double Rise = Crown - 30 * FMath::Abs(J);
				Bay(Stone, 202, J * Gap, Rise * .5, 385, 42, Rise);
				Bay(Ink, 396, J * Gap, Rise * .56, 6, 12, Rise * .73);
			}
		}
		Bay(Lamp, 381, 0, Crown - 9, 14, Gap * 6.8, 8);
		for (int32 J = 0; J < 4; ++J)
			Bay(Metal, 445 + J * 64, 0, 1, 8, Gap * (5. - .7 * J), 2);

		if (Room.Hall == EHall::Crypt || Room.Hall == EHall::Gate)
		{
			Bay(Onyx, 308, 0, 40, 405, Gap * 4.3, 80);
			Bay(Metal, 310, 0, 82, 380, Gap * 3.8, 4);
			for (int32 J : {-1, 1}) Bay(Ice, 447, J * Gap, 83, 36, 5, 6);
		}
		else if (Room.Hall == EHall::Towers)
		{
			Bay(Onyx, 308, 0, 54, 350, Gap * 4.5, 108);
			for (int32 J : {-1, 0, 1})
			{
				const double Height = J == 0 ? 280 : 157;
				Bay(Stone, 292, J * Gap, 108 + Height * .5, 158, 46, Height);
				Bay(Amber, 290, J * Gap, 114 + Height, 40, 38, 12);
			}
		}
		else
		{
			Bay(Onyx, 298, 0, 26, 348, Gap * 4.5, 52);
			Bay(Stone, 301, 0, 54, 338, Gap * 4.4, 8);
			Bay(Metal, 469, 0, 42, 10, Gap * 4, 10);
		}
		Light({Wall - 544, Offset, Crown * .79}, Side > 0 ? Warm : Cool, 2.15f, 1050);
		if (Room.Hall == EHall::Hollow || Room.Hall == EHall::Towers || Room.Hall == EHall::Abbey)
		{
			for (int32 Level : {1, 2})
			{
				const double Z = Crown + Level * 850.;
				Bay(Stone, 133, 0, Z, 265, 8.7 * Gap, 125);
				Bay(Ink, 266, 0, Z - 81, 21, 8.5 * Gap, 42);
				for (int32 J : {-3, -1, 1, 3})
				{
					Bay(Stone, 157, J * Gap, Z + 270, 307, 62, 485);
					Bay(Ink, 315, J * Gap, Z + 300, 9, 16, 432);
				}
			}
		}
	}
	Basis = RoomBasis;
}

void FSanctumBuilder::Chapel(const FRoom& Room, int32 Side)
{
	const FVector Center = SideChapel(Room, Side);
	const double X = Center.X, Y = Center.Y;
	Box(Slab, X, Y, 440, 740, 840, 104);
	Box(Onyx, X - 354, Y, 196, 32, 840, 392);
	Box(Slab, X, Y + Side * 402, 196, 680, 36, 392);
	Box(Slab, X + 354, Y + Side * 173, 196, 32, 494, 392);
	Box(Onyx, X - 155, Y - Side * 406, 196, 354, 28, 392);
	Box(Onyx, X - 268, Y, 62, 127, 329, 124);
	Box(Metal, X - 268, Y, 126, 130, 331, 4);
	Box(Lamp, X, Y + Side * 333, 379, 556, 16, 8);
	Box(Ice, X + 357, Y - Side * 227, 33, 5, 84, 16);
	Part(Votive, {X - 320, Y, 0}, {.83, .44, .73}, 90);
	Light({X + 50, Y, 308}, Warm, 1.9f, 560);
}

void FSanctumBuilder::SeedVessel(FVector P, double Scale, double Yaw)
{
	Part(Spindle, P, {Scale * 7, Scale * 7, Scale * .47});
	const FVector Root = P + FVector(0, 0, Scale * 47);
	Part(Calyx, Root, FVector(Scale), Yaw);
	Part(Tetra, Root + FVector(18, 0, 243) * Scale, FVector(Scale * 1.07), Yaw + 30);
	for (int32 J = 0; J < 13; ++J)
	{
		const double T = J / 12.;
		const double Angle = FMath::DegreesToRadians(Yaw) + T * 4.8;
		const double R = 146 - 67 * T;
		const FVector Grain(R * FMath::Cos(Angle), R * FMath::Sin(Angle), 221 + T * 291);
		Part(Tetra, Root + Grain * Scale, FVector(Scale * (.24 - .16 * T)), Yaw + J * 27.);
	}
}

void FSanctumBuilder::LightWell(const FRoom& R)
{
	const double A = R.Half, H = R.Height;
	const bool bLow = R.Hall == EHall::Arrival;
	const bool bNight = R.Hall == EHall::Crypt || R.Hall == EHall::Towers || R.Hall == EHall::Theatre;
	const bool bWater = R.Hall == EHall::Reservoir;
	const bool bSunlit = R.Hall == EHall::Garden || R.Hall == EHall::Abbey;
	FRandomStream Sky(R.DetailSeed ^ 0x1F40D);
	const double Hand = Sky.RandRange(0, 1) ? 1. : -1.;
	const double X = bLow ? -260. : A * Sky.FRandRange(.19f, .34f);
	const double Y = bLow ? 0 : Hand * A * .28;
	const double Z = bLow ? 565. : FMath::Min(3650., H * .79);
	const FLinearColor Key = bNight ? Cool : bWater ? FLinearColor(.58f, .92f, .96f) :
		bSunlit ? FLinearColor(1, .88f, .69f) : FLinearColor(.93f, .97f, 1.f);
	if (!bLow)
	{
		const double Span = bSunlit ? 1680. : bNight ? 710. : 1230.;
		Box(Ink, X, Y, H - 308, Span + 220, 520, 100);
		Box(bNight || bWater ? Ice : Lamp, X, Y, H - 363, Span, 318, 12);
		for (int32 S : {-1, 1})
		{
			Box(Porcelain, X, Y + S * 203, H - 373, Span + 180, 80, 162);
			Box(Metal, X, Y + S * 158, H - 402, Span, 12, 12);
		}
		for (int32 J = -2; J <= 2; ++J)
			Box(Ink, X + J * Span * .19, Y, H - 392, 20, 328, 44);
	}
	Light({X, Y, Z}, Key, bLow ? 5.f : bNight ? 8.5f : 12.f, bLow ? 2380.f : 6500.f, true);
	Light({-A * .37, -Hand * A * .23, FMath::Min(1460., H * .57)}, Cool, bNight ? 1.65f : 2.6f, A * 1.16);
	Light({A * .55, 0, FMath::Min(1340., H * .62)}, bWater ? Cool : Warm, bSunlit ? 3.7f : 2.35f, A * .97);
}
}
