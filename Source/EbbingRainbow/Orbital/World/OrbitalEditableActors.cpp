#include "Orbital/World/OrbitalEditableActors.h"
#include "Orbital/Caldera/OrbitalCalderaChapel.h"
#include "Orbital/Caldera/OrbitalCalderaRift.h"
#include "Orbital/Glacier/OrbitalGlacierAtmosphere.h"
#include "Orbital/Glacier/OrbitalGlacierSite.h"
#include "Orbital/Glacier/OrbitalGlacierOcean.h"
#include "Orbital/World/OrbitalSceneBuilder.h"
#include "Orbital/World/OrbitalTerrain.h"
#include "Orbital/World/OrbitalTerrainMesh.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

void ApplyOrbitalStrataMaterialParams(UMaterialInstanceDynamic* Surface, bool bIce)
{
	if (!Surface)
	{
		return;
	}
	if (bIce)
	{
		Surface->SetScalarParameterValue(TEXT("IceBlend"), 1.0f);
		Surface->SetScalarParameterValue(TEXT("VeinStrength"), 0.22f);
		Surface->SetVectorParameterValue(TEXT("Basin"), FLinearColor(.012f, .085f, .135f));
		Surface->SetVectorParameterValue(TEXT("Shelf"), FLinearColor(.14f, .44f, .56f));
		Surface->SetVectorParameterValue(TEXT("Crown"), FLinearColor(.86f, .95f, 1.0f));
		Surface->SetVectorParameterValue(TEXT("Scarp"), FLinearColor(.045f, .065f, .105f));
		Surface->SetVectorParameterValue(TEXT("VeinColor"), FLinearColor(.28f, .90f, 1.0f));
	}
	else
	{
		Surface->SetScalarParameterValue(TEXT("IceBlend"), 0.0f);
		Surface->SetScalarParameterValue(TEXT("VeinStrength"), 0.45f);
		Surface->SetVectorParameterValue(TEXT("Basin"), FLinearColor(.032f, .014f, .018f));
		Surface->SetVectorParameterValue(TEXT("Shelf"), FLinearColor(.46f, .14f, .055f));
		Surface->SetVectorParameterValue(TEXT("Crown"), FLinearColor(.90f, .58f, .30f));
		Surface->SetVectorParameterValue(TEXT("Scarp"), FLinearColor(.085f, .042f, .036f));
		Surface->SetVectorParameterValue(TEXT("VeinColor"), FLinearColor(1.0f, .38f, .08f));
	}
}

namespace
{
	float ComputeUniformActorScale(const AActor* Actor)
	{
		const FVector S = Actor ? Actor->GetActorScale3D() : FVector::OneVector;
		return FMath::Max(0.05f, float((FMath::Abs(S.X) + FMath::Abs(S.Y) + FMath::Abs(S.Z)) / 3.0));
	}
}

AOrbitalSkyboxActor::AOrbitalSkyboxActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;
}

void AOrbitalSkyboxActor::ClearPreview()
{
	if (PreviewMesh)
	{
		PreviewMesh->DestroyComponent();
		PreviewMesh = nullptr;
	}
}

void AOrbitalSkyboxActor::ConfigureSkyComponent(UStaticMeshComponent* Comp)
{
	if (!Comp)
	{
		return;
	}
	if (UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
	{
		Comp->SetStaticMesh(Sphere);
	}
	Comp->SetRelativeLocation(FVector::ZeroVector);
	Comp->SetMobility(EComponentMobility::Movable);
	Comp->SetRelativeScale3D(FVector(FMath::Max(3500000.f, SkyRadius) / 50.f));
	Comp->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Comp->SetCastShadow(false);
	Comp->SetCanEverAffectNavigation(false);
	if (UMaterialInterface* SkyMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_OrbitalSkybox.M_OrbitalSkybox")))
	{
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(SkyMat, this);
		MID->SetScalarParameterValue(TEXT("EmissiveScale"), FMath::Max(0.f, EmissiveScale));
		MID->SetScalarParameterValue(TEXT("StarBrightness"), FMath::Max(0.f, StarBrightness));
		MID->SetScalarParameterValue(TEXT("StarDensity"), FMath::Max(0.f, StarDensity));
		Comp->SetMaterial(0, MID);
	}
}

void AOrbitalSkyboxActor::EnsureRuntimeSky()
{
	ClearPreview();
	if (RuntimeMesh)
	{
		ConfigureSkyComponent(RuntimeMesh);
		return;
	}
	RuntimeMesh = NewObject<UStaticMeshComponent>(this, TEXT("RuntimeSkyboxMesh"));
	RuntimeMesh->SetupAttachment(RootComponent);
	ConfigureSkyComponent(RuntimeMesh);
	RuntimeMesh->RegisterComponent();
}

void AOrbitalSkyboxActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bFollowCameraInPlay || !RuntimeMesh || !GetWorld() || !GetWorld()->IsGameWorld())
	{
		return;
	}
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		FVector CamLoc;
		FRotator CamRot;
		PC->GetPlayerViewPoint(CamLoc, CamRot);
		SetActorLocation(CamLoc, false, nullptr, ETeleportType::None);
	}
}

void AOrbitalSkyboxActor::BeginPlay()
{
	Super::BeginPlay();
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		EnsureRuntimeSky();
	}
}

void AOrbitalSkyboxActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (HasAnyFlags(RF_ClassDefaultObject) || !GetWorld())
	{
		return;
	}
	if (GetWorld()->IsGameWorld())
	{
		EnsureRuntimeSky();
		return;
	}

	ClearPreview();
	constexpr EObjectFlags PreviewFlags = RF_Transient | RF_DuplicateTransient | RF_TextExportTransient;
	PreviewMesh = NewObject<UStaticMeshComponent>(this, NAME_None, PreviewFlags);
#if WITH_EDITORONLY_DATA
	PreviewMesh->bIsEditorOnly = true;
#endif
	PreviewMesh->SetupAttachment(RootComponent);
	ConfigureSkyComponent(PreviewMesh);
	PreviewMesh->RegisterComponent();
}

AOrbitalPlanetActor::AOrbitalPlanetActor()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AOrbitalPlanetActor::PostLoad()
{
	Super::PostLoad();
	// Older maps can serialize only part of the original preset (e.g. an 800 m outer ring).
	// Match that preset as a whole so hand-authored planets retain their dimensions.
	if (!bIceWorld || IsTemplate()) return;
	const auto* Defaults = GetDefault<AOrbitalPlanetActor>();
	if ((SurfaceRadius == 4950.f || SurfaceRadius == Defaults->SurfaceRadius)
		&& (GravityOuterRadius == 9600.f || GravityOuterRadius == Defaults->GravityOuterRadius)
		&& (GlacierRingInnerRadius == 400.f || GlacierRingInnerRadius == Defaults->GlacierRingInnerRadius)
		&& (GlacierRingOuterRadius == 760.f || GlacierRingOuterRadius == 800.f
			|| GlacierRingOuterRadius == Defaults->GlacierRingOuterRadius))
	{
		SurfaceRadius = Defaults->SurfaceRadius;
		GravityOuterRadius = Defaults->GravityOuterRadius;
		GlacierRingInnerRadius = Defaults->GlacierRingInnerRadius;
		GlacierRingOuterRadius = Defaults->GlacierRingOuterRadius;
		if (MeshSteps == 96) MeshSteps = Defaults->MeshSteps;
	}
}

float AOrbitalPlanetActor::GetUniformScale() const
{
	return ComputeUniformActorScale(this);
}

float AOrbitalPlanetActor::GetLocalDustInner() const
{
	using namespace OrbitalGlacierSite;
	return bIceWorld ? float(FMath::Max(GlacierRingInnerRadius, MinRingInnerM) * SurfaceRadius / ReferenceRadius)
		: DustRingInner * DustRingScale;
}

float AOrbitalPlanetActor::GetLocalDustOuter() const
{
	using namespace OrbitalGlacierSite;
	if (!bIceWorld) return DustRingOuter * DustRingScale;
	const float InnerM = FMath::Max(GlacierRingInnerRadius, MinRingInnerM);
	return float(FMath::Max(GlacierRingOuterRadius, InnerM + MinRingWidthM) * SurfaceRadius / ReferenceRadius);
}

#if WITH_EDITOR
void AOrbitalPlanetActor::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	const FName Name = Event.GetPropertyName();
	if (bIceWorld && (Name == GET_MEMBER_NAME_CHECKED(AOrbitalPlanetActor, GlacierRingInnerRadius)
		|| Name == GET_MEMBER_NAME_CHECKED(AOrbitalPlanetActor, GlacierRingOuterRadius)))
	{
		GlacierRingInnerRadius = FMath::Max(GlacierRingInnerRadius, OrbitalGlacierSite::MinRingInnerM);
		GlacierRingOuterRadius = FMath::Max(GlacierRingOuterRadius, GlacierRingInnerRadius + OrbitalGlacierSite::MinRingWidthM);
	}
	Super::PostEditChangeProperty(Event);
}
#endif

int32 AOrbitalPlanetActor::GetClampedSteps() const
{
	const int32 Even = (FMath::Clamp(MeshSteps, 16, 128) / 2) * 2;
	return FMath::Max(16, Even);
}

void AOrbitalPlanetActor::ApplyCalderaPalette(UMaterialInstanceDynamic* Surface) const
{
	if (!Surface) return;
	Surface->SetScalarParameterValue(TEXT("SurfaceBrightness"), SurfaceBrightness);
	Surface->SetScalarParameterValue(TEXT("SurfaceSaturation"), SurfaceSaturation);
	Surface->SetVectorParameterValue(TEXT("SurfaceTint"), SurfaceTint);
}

void AOrbitalPlanetActor::ConsumeForRuntime()
{
	PreviewRegolith.Reset();
	PreviewMist.Reset();
	if (PreviewRoot)
	{
		TArray<USceneComponent*> PreviewChildren;
		PreviewRoot->GetChildrenComponents(true, PreviewChildren);
		for (int32 I = PreviewChildren.Num() - 1; I >= 0; --I)
		{
			if (PreviewChildren[I]) PreviewChildren[I]->DestroyComponent();
		}
		PreviewRoot->DestroyComponent();
		PreviewRoot = nullptr;
	}
	if (PreviewTerrain)
	{
		TArray<USceneComponent*> RiftBatches;
		PreviewTerrain->GetChildrenComponents(false, RiftBatches);
		for (USceneComponent* Batch : RiftBatches)
		{
			if (Batch->ComponentHasTag(TEXT("CalderaRift")) || Batch->ComponentHasTag(TEXT("GlacierSite"))) Batch->DestroyComponent();
		}
		PreviewTerrain->DestroyComponent();
		PreviewTerrain = nullptr;
	}
	if (PreviewDustRing)
	{
		PreviewDustRing->DestroyComponent();
		PreviewDustRing = nullptr;
	}
	BuiltPreviewKey.Reset();
}

void AOrbitalPlanetActor::BeginPlay()
{
	Super::BeginPlay();
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		ConsumeForRuntime();
	}
}

void AOrbitalPlanetActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (HasAnyFlags(RF_ClassDefaultObject) || !GetWorld())
	{
		return;
	}
	if (GetWorld()->IsGameWorld())
	{
		ConsumeForRuntime();
		return;
	}

	const int32 Steps = GetClampedSteps();
	auto RefreshMist = [this]()
	{
		if (UMaterialInstanceDynamic* Mist = PreviewMist.Get())
		{
			TActorIterator<AOrbitalSunActor> Sun(GetWorld());
			AOrbitalGlacierAtmosphere::UpdateMist(*Mist, GetActorTransform(), Sun ? Sun->GetActorLocation() : FVector::ZeroVector,
				GetEffectiveRadius(), PreviewGroundRadius * GetUniformScale(), GetEffectiveOuterRadius(), OrbitalGlacierSite::EvaluateTide(0.));
		}
	};
	const FString Key = FString::Printf(TEXT("%s|%.1f|%.1f|%d|%d|%d|%.1f"),
		*HeightFile, SurfaceRadius, Relief, Steps, bIceWorld ? 1 : 0, int32(CalderaPreviewMode), GravityOuterRadius);
	if ((PreviewTerrain || PreviewRoot) && BuiltPreviewKey == Key)
	{
		ApplyCalderaPalette(PreviewRegolith.Get());
		RefreshMist();
		RefreshDustRingPreview();
		return;
	}

	ConsumeForRuntime();
	BuiltPreviewKey = Key;

	constexpr EObjectFlags PreviewFlags = RF_Transient | RF_DuplicateTransient | RF_TextExportTransient;

	if (!bIceWorld && CalderaPreviewMode == ECalderaEditorPreviewMode::Shattered)
	{
		FOrbitalTerrain Terrain;
		Terrain.Load(*HeightFile, Relief, SurfaceRadius);

		PreviewRoot = NewObject<USceneComponent>(this, NAME_None, PreviewFlags);
#if WITH_EDITORONLY_DATA
		PreviewRoot->bIsEditorOnly = true;
#endif
		PreviewRoot->SetupAttachment(RootComponent);
		PreviewRoot->RegisterComponent();

		TArray<UOrbitalTerrainMesh*> DummyPlates, DummyS1, DummyS2;
		TArray<OrbitalCalderaRift::FShell0PlateAnim> DummyAnim;
		TArray<FVector> DummyD1, DummyD2;
		OrbitalCalderaRift::BuildShell0Plates(Terrain, *PreviewRoot, SurfaceRadius, Steps, true, true, DummyPlates, DummyAnim);
		if (!DummyPlates.IsEmpty()) PreviewRegolith = Cast<UMaterialInstanceDynamic>(DummyPlates[0]->GetMaterial(0));
		OrbitalCalderaRift::BuildInnerShellClusters(1, *PreviewRoot, SurfaceRadius, true, DummyS1, DummyD1);
		OrbitalCalderaRift::BuildInnerShellClusters(2, *PreviewRoot, SurfaceRadius, true, DummyS2, DummyD2);
		OrbitalCalderaRift::BuildShatteredCoreAndDebris(*PreviewRoot, *PreviewRoot, SurfaceRadius, true);
	}
	else
	{
		PreviewTerrain = NewObject<UOrbitalTerrainMesh>(this, NAME_None, PreviewFlags);
#if WITH_EDITORONLY_DATA
		PreviewTerrain->bIsEditorOnly = true;
#endif
		PreviewTerrain->SetupAttachment(RootComponent);
		PreviewTerrain->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PreviewTerrain->SetCanEverAffectNavigation(false);
		PreviewTerrain->SetCastShadow(true);

		FOrbitalTerrain Terrain;
		Terrain.Load(*HeightFile, Relief, bIceWorld ? 0.f : SurfaceRadius);
		if (bIceWorld) Terrain.PrepareGlacierSite(SurfaceRadius);
		Terrain.Build(*PreviewTerrain, SurfaceRadius, Steps, bIceWorld, /*bCreateCollision=*/false);
		PreviewTerrain->SetCollisionEnabled(ECollisionEnabled::NoCollision);

		if (bIceWorld)
		{
			if (auto* Strata = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_OrbitalStrata.M_OrbitalStrata")))
			{
				auto* Surface = UMaterialInstanceDynamic::Create(Strata, this);
				ApplyOrbitalStrataMaterialParams(Surface, true);
				PreviewTerrain->SetMaterial(0, Surface);
			}
		}
		PreviewTerrain->RegisterComponent();
		if (!bIceWorld)
		{
			PreviewRoot = NewObject<USceneComponent>(this, NAME_None, PreviewFlags);
#if WITH_EDITORONLY_DATA
			PreviewRoot->bIsEditorOnly = true;
#endif
			PreviewTerrain->ComponentTags.Add(OrbitalCalderaRift::IntactTag);
			PreviewRoot->SetupAttachment(PreviewTerrain);
			PreviewRoot->RegisterComponent();
			OrbitalCalderaRift::BuildIntactVentDetails(*PreviewRoot, Terrain, SurfaceRadius, true);
			PreviewRegolith = Cast<UMaterialInstanceDynamic>(PreviewTerrain->GetMaterial(0));
		}
		else
		{
			const float GroundRadius = SurfaceRadius + Terrain.Offset(OrbitalGlacierSite::SiteNormal);
			OrbitalGlacierSite::Build(*PreviewTerrain, SurfaceRadius, GroundRadius, *PreviewTerrain, true);
			OrbitalGlacierOcean::Build(*PreviewTerrain, SurfaceRadius, true);
			auto* Bounds = NewObject<UBoxComponent>(this, NAME_None, PreviewFlags);
#if WITH_EDITORONLY_DATA
			Bounds->bIsEditorOnly = true;
#endif
			Bounds->SetupAttachment(RootComponent);
			Bounds->InitBoxExtent(FVector(GravityOuterRadius));
			Bounds->SetCollisionResponseToAllChannels(ECR_Ignore);
			Bounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Bounds->SetGenerateOverlapEvents(false);
			Bounds->SetCanEverAffectNavigation(false);
			Bounds->SetVisibility(false);
			Bounds->RegisterComponent();
			PreviewRoot = Bounds;
			UMaterialInstanceDynamic* Mist = nullptr;
			AOrbitalGlacierAtmosphere::CreateMist(*Bounds, true, Mist);
			PreviewMist = Mist;
			PreviewGroundRadius = GroundRadius;
			RefreshMist();
			if (UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
			{
				auto* CloudPreview = NewObject<UStaticMeshComponent>(this, NAME_None, PreviewFlags);
#if WITH_EDITORONLY_DATA
				CloudPreview->bIsEditorOnly = true;
#endif
				CloudPreview->ComponentTags.Add(TEXT("GlacierSite"));
				CloudPreview->SetupAttachment(PreviewTerrain);
				CloudPreview->SetMobility(EComponentMobility::Movable);
				CloudPreview->SetStaticMesh(Sphere);
				const float CloudR = SurfaceRadius * float(OrbitalGlacierSite::CloudPreviewRadiusM / OrbitalGlacierSite::ReferenceRadius);
				CloudPreview->SetRelativeScale3D(FVector(CloudR / 50.f));
				CloudPreview->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
				CloudPreview->SetCanEverAffectNavigation(false);
				CloudPreview->SetGenerateOverlapEvents(false);
				CloudPreview->SetCastShadow(false);
				UMaterialInterface* CloudMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/MI_GlacierCloudShell.MI_GlacierCloudShell"));
				if (!CloudMat)
				{
					CloudMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_GlacierCloudShell.M_GlacierCloudShell"));
				}
				if (CloudMat) CloudPreview->SetMaterial(0, CloudMat);
				CloudPreview->RegisterComponent();
			}
		}
	}

	if (!bIceWorld)
	{
		ApplyCalderaPalette(PreviewRegolith.Get());
		TArray<AActor*> Attached;
		GetAttachedActors(Attached);
		for (AActor* Child : Attached)
			if (auto* Chapel = Cast<AOrbitalCalderaChapel>(Child)) Chapel->RefreshPreviewPose();
	}
	RefreshDustRingPreview();
}

void AOrbitalPlanetActor::RefreshDustRingPreview()
{
	// Sliding either radius should not rebuild the terrain, mist or city.
	const float Inner = GetLocalDustInner();
	const float Outer = GetLocalDustOuter();
	if (PreviewDustRing)
	{
		const auto* Section = PreviewDustRing->GetProcMeshSection(0);
		if (bHasDustRing && Section && Section->ProcVertexBuffer.Num() >= 2
			&& FMath::IsNearlyEqual(Section->ProcVertexBuffer[0].Position.Size2D(), double(Inner))
			&& FMath::IsNearlyEqual(Section->ProcVertexBuffer[1].Position.Size2D(), double(Outer))
			&& PreviewDustRing->GetRelativeRotation().Equals(DustRingRotation)) return;
		PreviewDustRing->DestroyComponent();
		PreviewDustRing = nullptr;
	}
	if (bHasDustRing)
	{
		PreviewDustRing = CreateOrbitalDustRingMesh(this, RootComponent, FVector::ZeroVector, DustRingRotation,
			Inner, Outer, SurfaceRadius, 192, true);
	}
}

AOrbitalCentrifugeActor::AOrbitalCentrifugeActor()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

float AOrbitalCentrifugeActor::GetUniformScale() const
{
	return ComputeUniformActorScale(this);
}

void AOrbitalCentrifugeActor::ConsumeForRuntime()
{
	for (TObjectPtr<UInstancedStaticMeshComponent>& Batch : PreviewBatches)
	{
		if (Batch)
		{
			Batch->DestroyComponent();
		}
	}
	PreviewBatches.Reset();
	for (TObjectPtr<UPointLightComponent>& Light : PreviewLights)
	{
		if (Light)
		{
			Light->DestroyComponent();
		}
	}
	PreviewLights.Reset();
	BuiltPreviewKey.Reset();
}

void AOrbitalCentrifugeActor::BeginPlay()
{
	Super::BeginPlay();
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		ConsumeForRuntime();
	}
}

void AOrbitalCentrifugeActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (HasAnyFlags(RF_ClassDefaultObject) || !GetWorld())
	{
		return;
	}
	if (GetWorld()->IsGameWorld())
	{
		ConsumeForRuntime();
		return;
	}

	const int32 Segments = FMath::Clamp((PreviewSegments / 8) * 8, 24, 128);
	const FString Key = FString::Printf(TEXT("%.1f|%.1f|%d|%s"), RingRadius, RingHalfWidth, Segments, *AccentColor.ToString());
	if (PreviewBatches.Num() > 0 && BuiltPreviewKey == Key)
	{
		return;
	}

	ConsumeForRuntime();
	BuiltPreviewKey = Key;

	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return;
	}

	enum EPrevMat : uint8 { Basalt, Ivory, Gold, Glass, Mint, PrevCount };
	TArray<FTransform> Parts[PrevCount];
	auto PushBox = [&](EPrevMat M, const FTransform& Frame, FVector Local, FVector Size)
	{
		Parts[M].Add(FTransform(FQuat::Identity, Local, Size * 0.01) * Frame);
	};

	const double Radius = RingRadius;
	const double HalfWidth = RingHalfWidth;
	const double Arc = 2. * FMath::Tan(UE_PI / Segments);
	const double HubR = FMath::Clamp(Radius * 0.145, 220., 1100.);
	const double HubSegW = 2. * HubR * FMath::Tan(UE_PI / 8.) + 18.;

	for (int32 H = 0; H < 8; ++H)
	{
		const FQuat HRot(FVector::ForwardVector, H * UE_TWO_PI / 8.);
		const FTransform HFrame(HRot, HRot.RotateVector({0, 0, -HubR}));
		PushBox(Basalt, HFrame, {0, 0, 0}, {640, HubSegW, 96});
		PushBox(Ivory, HFrame, {0, 0, -56}, {560, HubSegW * .84, 34});
		PushBox(Mint, HFrame, {0, 0, 50}, {580, 16, 8});
	}

	constexpr EObjectFlags PreviewFlags = RF_Transient | RF_DuplicateTransient | RF_TextExportTransient;

	for (int32 I = 0; I < Segments; ++I)
	{
		const FQuat Rot(FVector::ForwardVector, I * UE_TWO_PI / Segments);
		const FTransform Seg(Rot, Rot.RotateVector({0, 0, -Radius}));
		const bool bGate = I % (Segments / 4) == 0;
		PushBox(Basalt, Seg, {0, 0, -45}, {2 * HalfWidth, Arc * (Radius + 90) + 4, 90});
		for (double S : {-1., 1.})
		{
			PushBox(Ivory, Seg, {S * (HalfWidth - 70), 0, -135}, {180, Arc * (Radius + 140) - 4, 90});
			if (bGate) continue;
			const double X = S * (HalfWidth - 24);
			PushBox(Ivory, Seg, {X, 0, 42}, {48, Arc * Radius, 84});
			PushBox(Glass, Seg, {X, 0, 224}, {12, Arc * (Radius - 68), 280});
			PushBox(Gold, Seg, {X, 0, 370}, {44, Arc * (Radius - 202), 18});
			PushBox(Ivory, Seg, {X, Arc * (Radius - 138) * .5, 190}, {48, 28, 360});
		}
		if (bGate)
		{
			auto* GateLight = NewObject<UPointLightComponent>(this, NAME_None, PreviewFlags);
#if WITH_EDITORONLY_DATA
			GateLight->bIsEditorOnly = true;
#endif
			GateLight->SetupAttachment(RootComponent);
			GateLight->SetRelativeLocation(Seg.TransformPosition(FVector(0, 0, 520)));
			GateLight->SetLightColor(FMath::Lerp(FLinearColor::White, AccentColor, 0.43f));
			GateLight->SetIntensity(6800.f);
			GateLight->SetAttenuationRadius(1240.f);
			GateLight->SetCastShadows(false);
			GateLight->RegisterComponent();
			PreviewLights.Add(GateLight);

			for (double S : {-1., 1.})
			{
				PushBox(Ivory, Seg, {-HalfWidth + 45, S * Arc * (Radius - 220) * .5, 310}, {90, 56, 620});
			}
			PushBox(Ivory, Seg, {-HalfWidth + 45, 0, 620}, {90, Arc * (Radius - 220) + 56, 68});
			const double SpokeStart = 660.;
			const double SpokeEnd = FMath::Max(720., Radius - HubR - 55.);
			const double SpokeLen = FMath::Max(240., SpokeEnd - SpokeStart);
			const double SpokeMid = (SpokeStart + SpokeEnd) * 0.5;
			PushBox(Basalt, Seg, {0, 0, SpokeMid}, {140, 110, SpokeLen});
			PushBox(Ivory, Seg, {0, 0, SpokeMid}, {188, 52, SpokeLen - 48});
			PushBox(Mint, Seg, {0, 58, SpokeMid}, {18, 7, SpokeLen - 70});
		}
		else if (I % 8 == 0)
		{
			PushBox(Ivory, Seg, {0, 0, 580}, {2 * HalfWidth - 28, 76, 56});
			PushBox(Glass, Seg, {0, 0, 552}, {2 * HalfWidth - 160, 44, 12});
		}
	}

	const TCHAR* MatPaths[PrevCount] = {
		TEXT("/Game/Orbital/Materials/M_OrbitalAshlar.M_OrbitalAshlar"),
		TEXT("/Game/Orbital/Materials/M_OrbitalPrecast.M_OrbitalPrecast"),
		TEXT("/Game/Orbital/Materials/M_OrbitalInlay.M_OrbitalInlay"),
		TEXT("/Game/AdvancedRealisticGlass/Materials/MI_GlassClean_NoCaustic.MI_GlassClean_NoCaustic"),
		TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow")
	};

	UMaterialInterface* GoldMat = nullptr;
	for (int32 M = 0; M < PrevCount; ++M)
	{
		if (Parts[M].IsEmpty()) continue;
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, MatPaths[M]);
		if (!Base && M == Glass)
		{
			Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/Materials/M_Voxel_Glass.M_Voxel_Glass"));
		}
		UMaterialInstanceDynamic* MID = Base ? UMaterialInstanceDynamic::Create(Base, this) : nullptr;
		if (MID)
		{
			if (M == Basalt)
			{
				MID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.039f, .047f, .067f));
				MID->SetScalarParameterValue(TEXT("Roughness"), .34f);
			}
			else if (M == Ivory)
			{
				MID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.73f, .735f, .705f));
			}
			else if (M == Gold)
			{
				MID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.56f, .37f, .16f));
				GoldMat = MID;
			}
			else if (M == Glass)
			{
				if (MID->GetMaterial() && MID->GetMaterial()->GetFName() == TEXT("M_AdvancedGlass"))
				{
					MID->SetVectorParameterValue(TEXT("Color"), FLinearColor(.56f, .84f, .96f));
					MID->SetScalarParameterValue(TEXT("Opacity"), 0.22f);
					MID->SetScalarParameterValue(TEXT("Roughness"), 0.045f);
					MID->SetScalarParameterValue(TEXT("Specular"), 0.85f);
					MID->SetScalarParameterValue(TEXT("IOR"), 1.06f);
				}
			}
			else if (M == Mint)
			{
				MID->SetVectorParameterValue(TEXT("ColorA"), AccentColor);
				MID->SetVectorParameterValue(TEXT("ColorB"), AccentColor * 0.65f);
				MID->SetScalarParameterValue(TEXT("EmissiveStrength"), 2.65f);
				MID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
			}
		}

		auto* Batch = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, PreviewFlags);
#if WITH_EDITORONLY_DATA
		Batch->bIsEditorOnly = true;
#endif
		Batch->SetupAttachment(RootComponent);
		Batch->SetStaticMesh(Cube);
		if (MID) Batch->SetMaterial(0, MID);
		Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Batch->SetCanEverAffectNavigation(false);
		Batch->SetCastShadow(M < Glass);
		Batch->AddInstances(Parts[M], false, false, false);
		Batch->RegisterComponent();
		PreviewBatches.Add(Batch);
	}

	if (UStaticMesh* Frac = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Sanctum/Art/frac_03/StaticMeshes/frac_03.frac_03")))
	{
		const FBox Bounds = Frac->GetBoundingBox();
		const double DesiredSize = FMath::Clamp(HubR / 70., 3.0, 16.0) * 100.;
		const FVector Scale(DesiredSize / FMath::Max(1., Bounds.GetSize().GetMax()));
		const FQuat Rot = FRotator(12, 28, 0).Quaternion();
		const FTransform T(Rot, -Rot.RotateVector(Bounds.GetCenter() * Scale), Scale);

		auto* Batch = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, PreviewFlags);
#if WITH_EDITORONLY_DATA
		Batch->bIsEditorOnly = true;
#endif
		Batch->SetupAttachment(RootComponent);
		Batch->SetStaticMesh(Frac);
		if (GoldMat) Batch->SetMaterial(0, GoldMat);
		Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Batch->SetCanEverAffectNavigation(false);
		Batch->SetCastShadow(true);
		Batch->AddInstance(T, false);
		Batch->RegisterComponent();
		PreviewBatches.Add(Batch);
	}
}
