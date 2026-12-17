#include "Orbital/OrbitalSceneBuilder.h"
#include "Orbital/OrbitalGameMode.h"
#include "Orbital/OrbitalBuilder.h"
#include "Core/ERLog.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Sanctum/SanctumAudio.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "Rendering/Texture2DResource.h"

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
	RootComponent = HitSphere;
	HitSphere->InitSphereRadius(68.f);
	HitSphere->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	HitSphere->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitSphere->SetCanEverAffectNavigation(false);

	UStaticMesh* SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));

	CoreMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CoreMesh"));
	CoreMesh->SetupAttachment(RootComponent);
	CoreMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	CoreMesh->SetCastShadow(false);
	CoreMesh->SetRelativeScale3D(FVector(0.62f));
	if (SphereMesh)
	{
		CoreMesh->SetStaticMesh(SphereMesh);
	}

	FrameMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FrameMesh"));
	FrameMesh->SetupAttachment(RootComponent);
	FrameMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	FrameMesh->SetCastShadow(false);
	FrameMesh->SetRelativeScale3D(FVector(0.88f, 0.88f, 0.14f));
	if (CubeMesh)
	{
		FrameMesh->SetStaticMesh(CubeMesh);
	}

	GlowLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("GlowLight"));
	GlowLight->SetupAttachment(RootComponent);
	GlowLight->SetIntensity(3600.f);
	GlowLight->SetAttenuationRadius(680.f);
	GlowLight->SetCastShadows(false);
}

void AOrbitalTargetCore::InitTarget(const FLinearColor& InColor, int32 InIndex)
{
	BaseColor = InColor;
	TargetIndex = InIndex;
	SpinPhase = float(InIndex) * 1.15f;

	if (UMaterialInterface* GlowBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/Materials/M_Voxel_Glow.M_Voxel_Glow")))
	{
		CoreMID = UMaterialInstanceDynamic::Create(GlowBase, this);
		CoreMID->SetVectorParameterValue(TEXT("ColorA"), BaseColor);
		CoreMID->SetVectorParameterValue(TEXT("ColorB"), BaseColor * 0.7f);
		CoreMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 5.5f);
		CoreMID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.5f);
		CoreMesh->SetMaterial(0, CoreMID);
	}
	if (UMaterialInterface* DarkMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/WFC/Temple/M_TemplePrecast.M_TemplePrecast")))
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
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AOrbitalStageActor::BuildStage(int32 Seed)
{
	const double Start = FPlatformTime::Seconds();
	FOrbitalBuilder Builder(*this);
	Builder.BuildSky();
	Builder.BuildStation(Seed);
	Builder.BuildPlanets();
	Builder.Flush();
	UE_LOG(LogERWFC, Log, TEXT("[Orbital] Stage seed=%d zones=%d cores=%d build=%.1fms"),
		Seed, Zones.Num(), Targets.Num(), 1000. * (FPlatformTime::Seconds() - Start));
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

void FOrbitalBuilder::Shell(FVector Center, float Radius, UMaterialInterface* Mat)
{
	auto* Comp = NewObject<UStaticMeshComponent>(&Stage);
	Comp->SetupAttachment(Stage.GetRootComponent());
	Comp->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	Comp->SetMaterial(0, Mat);
	Comp->SetRelativeLocation(Center);
	Comp->SetRelativeScale3D(FVector(Radius / 50.f));
	Comp->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Comp->SetCastShadow(false);
	Comp->SetCanEverAffectNavigation(false);
	Comp->RegisterComponent();
}

void FOrbitalBuilder::BuildSky()
{
	auto* Sky = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_OrbitalSkybox.M_OrbitalSkybox"));
	if (Sky)
	{
		auto* MID = UMaterialInstanceDynamic::Create(Sky, &Stage);
		MID->SetScalarParameterValue(TEXT("EmissiveScale"), 1.f);
		Shell(FVector::ZeroVector, 230000.f, MID);
	}
	else if (auto* Fallback = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_OrbitalUnlitTex.M_OrbitalUnlitTex")))
	{
		const int32 W = 1024, H = 512;
		TArray<FColor> Pixels;
		Pixels.SetNumUninitialized(W * H);
		FRandomStream Rng(4207);
		for (int32 Y = 0; Y < H; ++Y)
		{
			const float V = float(Y) / float(H - 1);
			for (int32 X = 0; X < W; ++X)
			{
				const float U = float(X) / float(W - 1);
				const float Band = FMath::Exp(-FMath::Square((V - 0.48f - 0.16f * FMath::Sin(U * 2.f * PI)) * 7.5f));
				const uint8 BaseR = uint8(2 + Band * 8);
				const uint8 BaseG = uint8(3 + Band * 10);
				const uint8 BaseB = uint8(6 + Band * 18);
				Pixels[Y * W + X] = FColor(BaseR, BaseG, BaseB, 255);
			}
		}
		for (int32 I = 0; I < 2600; ++I)
		{
			const int32 SX = Rng.RandRange(0, W - 1);
			const int32 SY = Rng.RandRange(0, H - 1);
			const float Bright = FMath::Pow(Rng.FRandRange(0.25f, 1.0f), 2.2f);
			const float Temp = Rng.FRand();
			const FLinearColor StarCol = (Temp < 0.25f)
				? FLinearColor(0.75f, 0.88f, 1.0f)
				: (Temp > 0.82f ? FLinearColor(1.0f, 0.86f, 0.65f) : FLinearColor(0.98f, 0.98f, 1.0f));
			const FColor C = (StarCol * Bright).ToFColor(true);
			Pixels[SY * W + SX] = C;
			if (Bright > 0.72f && SX > 0 && SX < W - 1 && SY > 0 && SY < H - 1)
			{
				const FColor Soft = (StarCol * (Bright * 0.4f)).ToFColor(true);
				Pixels[SY * W + (SX - 1)] = Soft;
				Pixels[SY * W + (SX + 1)] = Soft;
				Pixels[(SY - 1) * W + SX] = Soft;
				Pixels[(SY + 1) * W + SX] = Soft;
			}
		}
		UTexture2D* StarfieldTex = CreateTransientRGBA8Texture(W, H, Pixels, true);
		auto* MID = UMaterialInstanceDynamic::Create(Fallback, &Stage);
		MID->SetTextureParameterValue(TEXT("Tex"), StarfieldTex);
		Shell(FVector::ZeroVector, 230000.f, MID);
	}

	auto Sun = [&](FRotator Direction, float Intensity, FLinearColor Color, bool Shadows)
	{
		auto* Light = NewObject<UDirectionalLightComponent>(&Stage);
		Light->SetupAttachment(Stage.GetRootComponent());
		Light->SetRelativeRotation(Direction);
		Light->SetIntensity(Intensity);
		Light->SetLightColor(Color);
		Light->SetAtmosphereSunLight(false);
		Light->SetForwardShadingPriority(Shadows ? 1 : 0);
		Light->SetCastShadows(Shadows);
		Light->RegisterComponent();
	};
	Sun({-31, -36, 0}, 6.4f, {1.f, .92f, .78f}, true);
	Sun({28, 155, 0}, 1.85f, {.4f, .64f, 1.f}, false);

	UPostProcessComponent* PP = NewObject<UPostProcessComponent>(&Stage);
	PP->RegisterComponent();
	PP->AttachToComponent(Stage.GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
	PP->bUnbound = true;
	PP->Settings.bOverride_AutoExposureMinBrightness = true;
	PP->Settings.AutoExposureMinBrightness = 0.25f;
	PP->Settings.bOverride_AutoExposureMaxBrightness = true;
	PP->Settings.AutoExposureMaxBrightness = 1.4f;
	PP->Settings.bOverride_BloomIntensity = true;
	PP->Settings.BloomIntensity = 0.55f;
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
	Dust->SetupAttachment(Parent);
	Dust->SetRelativeLocationAndRotation(LocalPos, LocalRot);
	Dust->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Dust->SetCastShadow(false);
	BuildAnnulusMesh(Dust, InnerRadius, OuterRadius, FMath::Clamp(Segments, 32, 256));
	Dust->SetMaterial(0, MID);
	Dust->RegisterComponent();
	return Dust;
}

void FOrbitalBuilder::DustRing(FVector Center, float InnerRadius, float OuterRadius, FRotator Rotation)
{
	CreateOrbitalDustRingMesh(&Stage, Stage.GetRootComponent(), Center, Rotation, InnerRadius, OuterRadius, 192, false);
}
