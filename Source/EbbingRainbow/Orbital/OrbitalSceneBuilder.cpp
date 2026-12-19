#include "Orbital/OrbitalSceneBuilder.h"
#include "Orbital/OrbitalBuilder.h"
#include "Orbital/OrbitalDetailGrid.h"
#include "Orbital/OrbitalGravitySubsystem.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Orbital/OrbitalEditableActors.h"
#include "Orbital/OrbitalGameMode.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Orbital/OrbitalHabitat.h"
#include "Orbital/OrbitalSolarSystem.h"
#include "Sanctum/SanctumAudio.h"
#include "Core/ERLog.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "Rendering/Texture2DResource.h"

#if !UE_BUILD_SHIPPING
static FAutoConsoleCommandWithWorldAndArgs CmdReliquarySeed(
	TEXT("Orbital.ReliquarySeed"),
	TEXT("Orbital.ReliquarySeed <positive seed> - rebuild the interior from the dock or outside."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const auto* Mode = World ? World->GetAuthGameMode<AOrbitalGameMode>() : nullptr;
		auto* Stage = Mode ? Mode->GetStageActor() : nullptr;
		int32 Seed = 0;
		if (!Stage || Args.Num() != 1 || !LexTryParseString(Seed, *Args[0]) || !Stage->RequestReliquaryLayout(Seed))
		{
			UE_LOG(LogERWFC, Warning, TEXT("[Orbital] Use a new positive seed outside or at least 10 m back from the dock door. Wait for any pending reset."));
		}
	}),
	ECVF_Cheat);

static TAutoConsoleVariable<int32> CVarOrbitalFreezeOrbits(
	TEXT("Orbital.FreezeOrbits"),
	0,
	TEXT("Freeze solar system orbital motion when nonzero."),
	ECVF_Cheat);

static TAutoConsoleVariable<float> CVarOrbitalTimeScale(
	TEXT("Orbital.TimeScale"),
	1.0f,
	TEXT("Time scale multiplier for orbital revolution and axial spin."),
	ECVF_Cheat);
#endif

namespace
{
	UTexture2D* CreateTransientRGBA8Texture(int32 Width, int32 Height, const TArray<FColor>& Pixels, bool bClampY)
	{
		UTexture2D* Tex = UTexture2D::CreateTransient(Width, Height, PF_B8G8R8A8);
		if (!Tex)
		{
			return nullptr;
		}
		Tex->SRGB = true;
		Tex->Filter = TF_Bilinear;
		Tex->AddressX = TA_Wrap;
		Tex->AddressY = bClampY ? TA_Clamp : TA_Wrap;
		Tex->LODGroup = TEXTUREGROUP_Effects;

		if (FTexturePlatformData* PlatformData = Tex->GetPlatformData())
		{
			if (PlatformData->Mips.Num() > 0)
			{
				void* Data = PlatformData->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
				if (Data)
				{
					FMemory::Memcpy(Data, Pixels.GetData(), Pixels.Num() * sizeof(FColor));
					PlatformData->Mips[0].BulkData.Unlock();
				}
			}
		}
		Tex->UpdateResource();
		return Tex;
	}

	void BuildAnnulusMesh(UProceduralMeshComponent* Proc, float InnerRadius, float OuterRadius, int32 Segments)
	{
		if (!Proc)
		{
			return;
		}
		TArray<FVector> Verts;
		TArray<int32> Tris;
		TArray<FVector> Normals;
		TArray<FVector2D> UVs;

		Verts.Reserve((Segments + 1) * 2);
		Normals.Reserve((Segments + 1) * 2);
		UVs.Reserve((Segments + 1) * 2);
		Tris.Reserve(Segments * 6);

		for (int32 I = 0; I <= Segments; ++I)
		{
			const float T = float(I) / float(Segments);
			const float Angle = T * 2.f * PI;
			const float CosA = FMath::Cos(Angle);
			const float SinA = FMath::Sin(Angle);

			Verts.Emplace(CosA * InnerRadius, SinA * InnerRadius, 0.f);
			Verts.Emplace(CosA * OuterRadius, SinA * OuterRadius, 0.f);
			Normals.Emplace(0.f, 0.f, 1.f);
			Normals.Emplace(0.f, 0.f, 1.f);

			UVs.Emplace(0.02f, T);
			UVs.Emplace(0.98f, T);
		}

		for (int32 I = 0; I < Segments; ++I)
		{
			const int32 B = I * 2;
			Tris.Add(B);
			Tris.Add(B + 1);
			Tris.Add(B + 3);
			Tris.Add(B);
			Tris.Add(B + 3);
			Tris.Add(B + 2);
		}

		Proc->CreateMeshSection_LinearColor(0, Verts, Tris, Normals, UVs, {}, {}, false);
	}
}

AOrbitalTargetCore::AOrbitalTargetCore()
{
	PrimaryActorTick.bCanEverTick = true;

	HitSphere = CreateDefaultSubobject<USphereComponent>(TEXT("HitSphere"));
	HitSphere->SetMobility(EComponentMobility::Movable);
	RootComponent = HitSphere;
	HitSphere->InitSphereRadius(68.f);
	HitSphere->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	HitSphere->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitSphere->SetCanEverAffectNavigation(false);

	UStaticMesh* SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));

	CoreMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CoreMesh"));
	CoreMesh->SetupAttachment(RootComponent);
	CoreMesh->SetMobility(EComponentMobility::Movable);
	CoreMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	CoreMesh->SetCastShadow(false);
	CoreMesh->SetRelativeScale3D(FVector(0.62f));
	if (SphereMesh)
	{
		CoreMesh->SetStaticMesh(SphereMesh);
	}

	FrameMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FrameMesh"));
	FrameMesh->SetupAttachment(RootComponent);
	FrameMesh->SetMobility(EComponentMobility::Movable);
	FrameMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	FrameMesh->SetCastShadow(false);
	FrameMesh->SetRelativeScale3D(FVector(0.88f, 0.88f, 0.14f));
	if (CubeMesh)
	{
		FrameMesh->SetStaticMesh(CubeMesh);
	}

	GlowLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("GlowLight"));
	GlowLight->SetupAttachment(RootComponent);
	GlowLight->SetMobility(EComponentMobility::Movable);
	GlowLight->bUseInverseSquaredFalloff = true;
	GlowLight->SetIntensityUnits(ELightUnits::Candelas);
	GlowLight->SetIntensity(OrbitalLighting::TargetGlowCandelas);
	GlowLight->SetAttenuationRadius(680.f);
	GlowLight->SetSourceRadius(18.f);
	GlowLight->SetCastShadows(false);
}

void AOrbitalTargetCore::InitTarget(const FLinearColor& InColor, int32 InIndex)
{
	BaseColor = InColor;
	TargetIndex = InIndex;
	SpinPhase = float(InIndex) * 1.15f;

	if (UMaterialInterface* GlowBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow")))
	{
		CoreMID = UMaterialInstanceDynamic::Create(GlowBase, this);
		CoreMID->SetVectorParameterValue(TEXT("ColorA"), BaseColor);
		CoreMID->SetVectorParameterValue(TEXT("ColorB"), BaseColor * 0.7f);
		CoreMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 5.5f);
		CoreMID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.5f);
		CoreMesh->SetMaterial(0, CoreMID);
	}
	if (UMaterialInterface* DarkMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_OrbitalPrecast.M_OrbitalPrecast")))
	{
		UMaterialInstanceDynamic* FrameMID = UMaterialInstanceDynamic::Create(DarkMat, this);
		FrameMID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.08f, 0.09f, 0.12f));
		FrameMesh->SetMaterial(0, FrameMID);
	}
	if (GlowLight)
	{
		GlowLight->SetLightColor(BaseColor);
	}
}

void AOrbitalTargetCore::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bShattered)
	{
		return;
	}

	SpinPhase += DeltaSeconds;
	if (CoreMesh)
	{
		CoreMesh->SetRelativeRotation(FRotator(SpinPhase * 34.f, SpinPhase * 52.f, 0.f));
	}
	if (FrameMesh)
	{
		FrameMesh->SetRelativeRotation(FRotator(SpinPhase * 24.f, -SpinPhase * 68.f, 45.f));
	}
	if (FlashTimer > 0.f)
	{
		FlashTimer = FMath::Max(0.f, FlashTimer - DeltaSeconds);
		if (CoreMID)
		{
			const float T = FlashTimer / 0.14f;
			CoreMID->SetVectorParameterValue(TEXT("ColorA"), FMath::Lerp(BaseColor, FLinearColor::White, T));
			CoreMID->SetScalarParameterValue(TEXT("EmissiveStrength"), FMath::Lerp(5.5f, 16.f, T));
		}
	}
}

float AOrbitalTargetCore::GetHitRadius() const
{
	return HitSphere ? HitSphere->GetScaledSphereRadius() : 68.f;
}

float AOrbitalTargetCore::TakeDamage(
	float DamageAmount,
	FDamageEvent const& DamageEvent,
	AController* EventInstigator,
	AActor* DamageCauser)
{
	if (bShattered || DamageAmount <= 0.f)
	{
		return 0.f;
	}

	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	HP -= DamageAmount;
	FlashTimer = 0.14f;

	if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
	{
		Audio->PlaySFX2D(ESanctumSFX::HitMarker, 0.72f);
	}

	AOrbitalGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AOrbitalGameMode>() : nullptr;
	if (GM)
	{
		GM->NotifyHitFeedback();
	}

	if (HP <= 0.f)
	{
		bShattered = true;
		SetActorHiddenInGame(true);
		SetActorEnableCollision(false);
		SetActorTickEnabled(false);

		if (USanctumAudioSubsystem* Audio = USanctumAudioSubsystem::Get(this))
		{
			Audio->PlaySFXAtLocation(ESanctumSFX::CubeShatter, GetActorLocation(), 0.9f);
		}
		if (GM)
		{
			GM->NotifyTargetShattered(this);
		}
	}
	return FMath::Max(Applied, DamageAmount);
}

AOrbitalStageActor::AOrbitalStageActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;
}

void AOrbitalStageActor::BuildStage(int32 Seed)
{
	const double Start = FPlatformTime::Seconds();
	SolarSimTime = 0.0;
	Bodies.Reset();
	Zones.Reset();
	Targets.Reset();

	FOrbitalBuilder Builder(*this);
	Builder.BuildSky();
	Builder.BuildSolarSystem(Seed);
	if (SolarKey.IsValid() && FindBodyByKind(EOrbitalBodyKind::BarrelStation))
	{
		if (UMaterialInterface* Mask = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Game/Orbital/Oasis/M_OasisSunWindows.M_OasisSunWindows")))
		{
			OasisWindows = UMaterialInstanceDynamic::Create(Mask, this);
			// One tight shadow frustum from Sol instead of six solar-system-sized
			// point-light faces. The two light functions partition the same flux.
			CanopyWindows = UMaterialInstanceDynamic::Create(Mask, this);
			CanopyWindows->SetScalarParameterValue(TEXT("SunPass"), 1.f);
			CanopySun = NewObject<USpotLightComponent>(this, TEXT("OasisCanopySun"));
			CanopySun->SetupAttachment(GetRootComponent());
			CanopySun->SetMobility(EComponentMobility::Movable);
			CanopySun->SetIntensityUnits(ELightUnits::Candelas);
			CanopySun->SetIntensity(SolarKey->Intensity);
			CanopySun->SetUseTemperature(true);
			CanopySun->SetTemperature(SolarKey->Temperature);
			CanopySun->SetAttenuationRadius(SolarKey->AttenuationRadius);
			CanopySun->SetOuterConeAngle(5.f);
			CanopySun->SetInnerConeAngle(4.2f);
			// Narrow effective emitter for leaf penumbrae. The glass boundary
			// still uses the full apparent radius of the stellar disc.
			CanopySun->SetSourceRadius(7600.f);
			CanopySun->SetCastShadows(true);
			CanopySun->SetIndirectLightingIntensity(0.f);
			CanopySun->SetVolumetricScatteringIntensity(0.f);
			CanopySun->SetLightFunctionMaterial(CanopyWindows);
			CanopySun->SetLightFunctionFadeDistance(400000.f);
			CanopySun->SetLightFunctionDisabledBrightness(0.f);
			CanopySun->SetVisibility(false);
			CanopySun->RegisterComponent();
			UpdateOasisSunlight();
		}
	}
	for (FOrbitalBodyRuntime& Body : Bodies)
	{
		Body.Pivot->BodyIndex = Body.BodyIndex;
		if (AActor* Source = Body.PrimaryActor.Get())
		{
			TInlineComponentArray<UOrbitalDetailSource*> Sources(Source);
			for (const UOrbitalDetailSource* Details : Sources)
			{
				for (const FOrbitalDetailPlacement& Placement : Details->Placements)
				{
					Body.Pivot->DetailGrid->RegisterDetail(Placement);
				}
			}
		}
	}

	UE_LOG(LogERWFC, Log, TEXT("[Orbital] SolarStage seed=%d bodies=%d zones=%d cores=%d build=%.1fms"),
		Seed, Bodies.Num(), Zones.Num(), Targets.Num(), 1000. * (FPlatformTime::Seconds() - Start));
}

void AOrbitalStageActor::UpdateOasisSunlight()
{
	UPointLightComponent* Key = SolarKey.Get();
	if (!Key || !OasisWindows) return;
	const FOrbitalBodyRuntime* Body = FindBodyByKind(EOrbitalBodyKind::BarrelStation);
	AOrbitalHabitat* Oasis = Body ? Cast<AOrbitalHabitat>(Body->PrimaryActor.Get()) : nullptr;
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const APawn* Viewer = PC ? PC->GetPawn() : nullptr;
	// Avoid the additional deferred light-function pass on distant planets.
	constexpr float FadeCm = 400000.f;
	if (!Oasis || (Viewer && FVector::DistSquared(Viewer->GetActorLocation(), Oasis->GetActorLocation())
		> FMath::Square(double(FadeCm) + 110000.)))
	{
		if (Key->LightFunctionMaterial == OasisWindows) Key->SetLightFunctionMaterial(nullptr);
		CanopySun->SetVisibility(false);
		return;
	}

	const FTransform& T = Oasis->GetActorTransform();
	const FVector Offset = Key->GetComponentLocation() - T.GetLocation();
	const FVector Scale = T.GetScale3D().GetAbs().ComponentMax(FVector(.001));
	const double ViewerDistance = Viewer ? FVector::Dist(Viewer->GetActorLocation(), T.GetLocation()) : 0.;
	const bool bProject = ViewerDistance < (CanopySun->IsVisible() ? 200000. : 180000.);
	CanopySun->SetVisibility(bProject);
	if (bProject)
	{
		CanopySun->SetWorldLocationAndRotation(Key->GetComponentLocation(), (-Offset).Rotation());
	}
	const FVector SunLocal = T.InverseTransformPosition(Key->GetComponentLocation()) * .01;
	Oasis->SetLocalSun(SunLocal);
	OasisWindows->SetScalarParameterValue(TEXT("SunPass"), bProject ? -1.f : 0.f);
	for (UMaterialInstanceDynamic* Window : {OasisWindows.Get(), CanopyWindows.Get()})
	{
		if (!bProject && Window == CanopyWindows) continue;
		auto Upload = [Window](FName Name, FVector Value)
		{
			Window->SetVectorParameterValue(Name, FLinearColor(Value.X, Value.Y, Value.Z, 1.f));
		};
		Upload(TEXT("Centre"), T.GetLocation());
		Upload(TEXT("RowX"), T.GetUnitAxis(EAxis::X) * (.01 / Scale.X));
		Upload(TEXT("RowY"), T.GetUnitAxis(EAxis::Y) * (.01 / Scale.Y));
		Upload(TEXT("RowZ"), T.GetUnitAxis(EAxis::Z) * (.01 / Scale.Z));
		Upload(TEXT("SunLocal"), SunLocal);
		Window->SetScalarParameterValue(TEXT("SunlitGain"), Oasis->SunlitGain);
		Window->SetScalarParameterValue(TEXT("Transmission"), Oasis->WindowTransmission);
		Window->SetScalarParameterValue(TEXT("SunSlope"), Key->SourceRadius / FMath::Max(1., Offset.Length()));
	}
	if (Key->LightFunctionMaterial != OasisWindows)
	{
		Key->SetLightFunctionFadeDistance(FadeCm);
		Key->SetLightFunctionDisabledBrightness(1.f);
		Key->SetLightFunctionMaterial(OasisWindows);
	}
}

void AOrbitalStageActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	float EffectiveScale = 1.f;
#if !UE_BUILD_SHIPPING
	if (CVarOrbitalFreezeOrbits.GetValueOnGameThread() != 0)
	{
		EffectiveScale = 0.f;
	}
	else
	{
		EffectiveScale = FMath::Max(0.f, CVarOrbitalTimeScale.GetValueOnGameThread());
	}
#endif

	const double EffectiveDt = bOrbitsPaused ? 0.0 : (double(DeltaSeconds) * double(EffectiveScale));
	if (EffectiveDt <= 1e-6)
	{
		for (FOrbitalBodyRuntime& Body : Bodies)
		{
			Body.PrevTransform = Body.CurrTransform;
			Body.LinearVelocity = FVector::ZeroVector;
			Body.AngularVelocityWorld = FVector::ZeroVector;
		}
		UpdateOasisSunlight();
		StreamDetails();
		return;
	}

	SolarSimTime += EffectiveDt;
	const FVector SunLoc = GetSunLocation();

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Orbital_EvaluateBodies);
		for (FOrbitalBodyRuntime& Body : Bodies)
		{
			Body.AdvanceKinematics(SolarSimTime, SunLoc, EffectiveScale);
		}
	}

	// Publish all ephemerides before any component transform or overlap callbacks run.
	for (FOrbitalBodyRuntime& Body : Bodies)
	{
		if (!IsValid(Body.Pivot)) continue;
		TRACE_CPUPROFILER_EVENT_SCOPE(Orbital_MoveHierarchy);
		const FTransform& NextTransform = Body.CurrTransform;
		// Use ETeleportType::None during continuous orbital revolution so UE5 preserves PreviousLocalToWorld
		// for TSR and Motion Blur velocity buffers (making co-moving trees/structures stationary in the pilot's view).
		Body.Pivot->SetActorLocationAndRotation(
			NextTransform.GetLocation(),
			NextTransform.GetRotation(),
			false,
			nullptr,
			ETeleportType::None);
	}
	UpdateOasisSunlight();
	StreamDetails();
}

bool AOrbitalStageActor::RequestReliquaryLayout(int32 Seed)
{
	const auto* Cube = FindBodyByKind(EOrbitalBodyKind::Reliquary);
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const APawn* Viewer = PC ? PC->GetPawn() : nullptr;
	return Cube && Viewer && Reliquary.RequestLayout(Seed,
		Cube->CurrTransform.InverseTransformPositionNoScale(Viewer->GetActorLocation()));
}

void AOrbitalStageActor::StreamDetails()
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const APawn* Viewer = PC ? PC->GetPawn() : nullptr;
	if (!Viewer || Bodies.IsEmpty()) return;

	int32 RemainingOps = 24;
	const FVector Location = Viewer->GetActorLocation();
	if (const FOrbitalBodyRuntime* Cube = FindBodyByKind(EOrbitalBodyKind::Reliquary))
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Orbital_StreamReliquary);
		Reliquary.Update(Cube->CurrTransform.InverseTransformPositionNoScale(Location));
	}
	for (int32 I = 0; I < Bodies.Num() && RemainingOps > 0; ++I)
	{
		const FOrbitalBodyRuntime& Body = Bodies[(FirstStreamBody + I) % Bodies.Num()];
		if (!IsValid(Body.Pivot)) continue;
		Body.Pivot->DetailGrid->UpdateViewer(Body.CurrTransform.InverseTransformPositionNoScale(Location), RemainingOps);
	}
	FirstStreamBody = (FirstStreamBody + 1) % Bodies.Num();
}

FVector AOrbitalStageActor::GetSunLocation() const
{
	return IsValid(SunActor) ? SunActor->GetActorLocation() : FVector::ZeroVector;
}

float AOrbitalStageActor::GetSunHeatAlpha(const FVector& WorldPoint) const
{
	return IsValid(SunActor) ? SunActor->GetHeatAlphaAtLocation(WorldPoint) : 0.f;
}

const FOrbitalBodyRuntime* AOrbitalStageActor::FindBodyByKind(EOrbitalBodyKind Kind) const
{
	for (const FOrbitalBodyRuntime& Body : Bodies)
	{
		if (Body.BodyKind == Kind)
		{
			return &Body;
		}
	}
	return nullptr;
}

int32 AOrbitalStageActor::FindReferenceBody(const FVector& WorldPoint, int32 CurrentBodyIndex, bool& bOutCoRotate,
	FOrbitalGravitySample* OutGravity) const
{
	bOutCoRotate = false;
	FOrbitalGravitySample Scratch;
	FOrbitalGravitySample& Sample = OutGravity ? *OutGravity : Scratch;
	const UOrbitalGravitySubsystem* Gravity = UOrbitalGravitySubsystem::Get(this);
	if (Gravity && Gravity->SampleGravity(WorldPoint, Sample))
	{
		// The winning field owns the frame, even inside another body's retention band.
		if (const auto* Host = FindBodyForActor(Sample.SourceZone.Get()))
		{
			bOutCoRotate = true;
			return Host->BodyIndex;
		}
		return INDEX_NONE; // Solar or independent world-space field.
	}
	if (Bodies.IsValidIndex(CurrentBodyIndex) && Bodies[CurrentBodyIndex].ContainsReferencePoint(WorldPoint, 4500.f))
	{
		return CurrentBodyIndex;
	}
	for (const FOrbitalBodyRuntime& Body : Bodies)
	{
		if (Body.ContainsReferencePoint(WorldPoint, 0.f)) return Body.BodyIndex;
	}
	return INDEX_NONE;
}

FVector AOrbitalStageActor::GetBodyVelocityAt(int32 BodyIndex, const FVector& WorldPoint, bool bIncludeSpin) const
{
	if (!Bodies.IsValidIndex(BodyIndex))
	{
		return FVector::ZeroVector;
	}
	return Bodies[BodyIndex].GetVelocityAtPoint(WorldPoint, bIncludeSpin);
}

const FOrbitalBodyRuntime* AOrbitalStageActor::FindBodyForActor(const AActor* QueryActor) const
{
	if (!QueryActor)
	{
		return nullptr;
	}
	const AActor* RootAttach = QueryActor;
	while (RootAttach->GetAttachParentActor())
	{
		RootAttach = RootAttach->GetAttachParentActor();
	}
	if (const auto* Pivot = Cast<AOrbitalOrbitPivot>(RootAttach))
	{
		const auto* Body = GetBody(Pivot->BodyIndex);
		return Body && Body->Pivot == Pivot ? Body : nullptr;
	}
	for (const FOrbitalBodyRuntime& Body : Bodies)
	{
		if (Body.Pivot == RootAttach || Body.PrimaryActor.Get() == RootAttach)
		{
			return &Body;
		}
	}
	return nullptr;
}

bool AOrbitalStageActor::TryGetBodyTransformsForActor(const AActor* QueryActor, FTransform& OutPrev, FTransform& OutCurr) const
{
	if (const FOrbitalBodyRuntime* Body = FindBodyForActor(QueryActor))
	{
		OutPrev = Body->PrevTransform;
		OutCurr = Body->CurrTransform;
		return true;
	}
	return false;
}

FVector AOrbitalStageActor::GetBodyVelocityForActor(const AActor* QueryActor) const
{
	if (const FOrbitalBodyRuntime* Body = FindBodyForActor(QueryActor))
	{
		return Body->GetVelocityAtPoint(QueryActor->GetActorLocation(), true);
	}
	return FVector::ZeroVector;
}

AActor* AOrbitalStageActor::GetBodyHostActor(int32 BodyIndex) const
{
	return Bodies.IsValidIndex(BodyIndex) ? Bodies[BodyIndex].Pivot.Get() : nullptr;
}

int32 AOrbitalStageActor::GetShatteredCount() const
{
	int32 Count = 0;
	for (const TObjectPtr<AOrbitalTargetCore>& Target : Targets)
	{
		if (Target && Target->IsShattered())
		{
			++Count;
		}
	}
	return Count;
}

void FOrbitalBuilder::BuildSky()
{
	UWorld* World = Stage.GetWorld();
	if (!World)
	{
		return;
	}

	int32 SkyboxCount = 0;
	int32 SunCount = 0;
	int32 SolarLightCount = 0;
	int32 SkyLightCount = 0;
	int32 UnboundPPCount = 0;
	AOrbitalSunActor* FoundSun = nullptr;

	for (TActorIterator<AOrbitalSkyboxActor> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			(*It)->EnsureRuntimeSky();
			++SkyboxCount;
		}
	}
	for (TActorIterator<AOrbitalSunActor> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			(*It)->EnsureRuntimeSun();
			if (!FoundSun)
			{
				FoundSun = *It;
			}
			++SunCount;
		}
	}
	for (TActorIterator<AOrbitalSolarPointLight> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			Stage.SolarKey = It->PointLightComponent.Get();
			++SolarLightCount;
		}
	}
	for (TActorIterator<ASkyLight> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			++SkyLightCount;
		}
	}
	for (TActorIterator<APostProcessVolume> It(World); It; ++It)
	{
		if (IsValid(*It) && It->bUnbound)
		{
			++UnboundPPCount;
		}
	}

	// The lighting and post-process rig is authored in Lvl_Orbital (Editor Actors).
	// BuildSky only binds them; it deliberately never spawns replacements in PIE.
	if (SkyboxCount == 0)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Lvl_Orbital is missing its editor-authored OrbitalSkyboxActor."));
	}
	if (SunCount == 0)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Lvl_Orbital is missing its editor-authored Sol OrbitalSunActor."));
	}
	if (SolarLightCount == 0)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Lvl_Orbital is missing its editor-authored OrbitalSolarPointLight."));
	}
	if (SkyLightCount == 0)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Lvl_Orbital is missing its editor-authored SkyLight."));
	}
	if (UnboundPPCount == 0)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Lvl_Orbital is missing its editor-authored unbound PostProcessVolume."));
	}

	Stage.SunActor = FoundSun;

	if (FoundSun)
	{
		FActorSpawnParameters ZoneParams;
		ZoneParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AOrbitalGravityZone* SunZone = World->SpawnActor<AOrbitalGravityZone>(
			FoundSun->GetActorLocation(), FRotator::ZeroRotator, ZoneParams))
		{
			SunZone->AttachToActor(FoundSun, FAttachmentTransformRules::KeepWorldTransform);
			SunZone->ConfigureSphereZone(
				FoundSun->SunRadius,
				FoundSun->GravityOuterRadius,
				FoundSun->GravityScale,
				1,
				TEXT("Sol | 恒星"),
				FoundSun->SunColor);
			Stage.SunGravityZone = SunZone;
			Stage.Zones.Add(SunZone);
		}
	}
}

UProceduralMeshComponent* CreateOrbitalDustRingMesh(
	AActor* Owner,
	USceneComponent* Parent,
	const FVector& LocalPos,
	const FRotator& LocalRot,
	float InnerRadius,
	float OuterRadius,
	int32 Segments,
	bool bTransientPreview)
{
	if (!Owner || !Parent || OuterRadius <= InnerRadius + 10.f)
	{
		return nullptr;
	}
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_OrbitalRing.M_OrbitalRing"));
	if (!Base)
	{
		return nullptr;
	}

	const int32 W = 512, H = 32;
	TArray<FColor> Pixels;
	Pixels.SetNumUninitialized(W * H);
	for (int32 X = 0; X < W; ++X)
	{
		const float R = float(X) / float(W - 1);
		const float EdgeFade = FMath::SmoothStep(0.0f, 0.08f, R) * (1.f - FMath::SmoothStep(0.90f, 1.f, R));
		const float Fine = 0.65f + 0.35f * FMath::Sin(R * 115.f) * FMath::Cos(R * 47.f);
		const float Gap1 = 1.f - 0.88f * FMath::Exp(-FMath::Square((R - 0.38f) * 32.f));
		const float Gap2 = 1.f - 0.92f * FMath::Exp(-FMath::Square((R - 0.68f) * 44.f));
		const float Alpha = FMath::Clamp(EdgeFade * Fine * Gap1 * Gap2 * 0.90f, 0.f, 1.f);

		const FLinearColor WarmRing(0.84f, 0.74f, 0.58f);
		const FLinearColor CoolRing(0.56f, 0.62f, 0.70f);
		FLinearColor Col = FMath::Lerp(CoolRing, WarmRing, 0.5f + 0.5f * FMath::Sin(R * 19.f));
		FColor Pixel = Col.ToFColor(true);
		Pixel.A = uint8(FMath::Clamp(FMath::RoundToInt(Alpha * 255.f), 0, 255));
		for (int32 Y = 0; Y < H; ++Y)
		{
			Pixels[Y * W + X] = Pixel;
		}
	}
	UTexture2D* RingTex = CreateTransientRGBA8Texture(W, H, Pixels, false);
	auto* MID = UMaterialInstanceDynamic::Create(Base, Owner);
	MID->SetTextureParameterValue(TEXT("Tex"), RingTex);
	MID->SetScalarParameterValue(TEXT("EmissiveScale"), .86f);
	MID->SetScalarParameterValue(TEXT("OpacityScale"), .62f);

	const EObjectFlags Flags = bTransientPreview ? (RF_Transient | RF_DuplicateTransient | RF_TextExportTransient) : RF_NoFlags;
	auto* Dust = NewObject<UProceduralMeshComponent>(Owner, NAME_None, Flags);
#if WITH_EDITORONLY_DATA
	if (bTransientPreview)
	{
		Dust->bIsEditorOnly = true;
	}
#endif
	Dust->SetMobility(EComponentMobility::Movable);
	Dust->SetupAttachment(Parent);
	Dust->SetRelativeLocationAndRotation(LocalPos, LocalRot);
	Dust->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Dust->SetCastShadow(false);
	BuildAnnulusMesh(Dust, InnerRadius, OuterRadius, FMath::Clamp(Segments, 32, 256));
	Dust->SetMaterial(0, MID);
	Dust->RegisterComponent();
	return Dust;
}

void FOrbitalBuilder::DustRing(AActor* Owner, FVector LocalCenter, float InnerRadius, float OuterRadius, FRotator Rotation)
{
	AActor* TargetOwner = Owner ? Owner : static_cast<AActor*>(&Stage);
	CreateOrbitalDustRingMesh(TargetOwner, TargetOwner->GetRootComponent(), LocalCenter, Rotation, InnerRadius, OuterRadius, 192, false);
}
