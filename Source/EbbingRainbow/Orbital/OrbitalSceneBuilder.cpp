#include "Orbital/OrbitalSceneBuilder.h"
#include "Orbital/OrbitalGameMode.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Sanctum/SanctumAudio.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyLightComponent.h"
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
	UTexture2D* CreateTransientRGBA8Texture(UObject* Outer, int32 Width, int32 Height, const TArray<FColor>& Pixels, bool bClampY)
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

	float Hash3D(int32 X, int32 Y, int32 Z)
	{
		uint32 N = uint32(X) * 73856093u ^ uint32(Y) * 19349663u ^ uint32(Z) * 83492791u;
		N = (N << 13u) ^ N;
		const uint32 M = (N * (N * N * 15731u + 789221u) + 1376312589u) & 0x7fffffffu;
		return float(M) / float(0x7fffffffu);
	}

	float ValueNoise3D(const FVector& P)
	{
		const int32 IX = FMath::FloorToInt(P.X);
		const int32 IY = FMath::FloorToInt(P.Y);
		const int32 IZ = FMath::FloorToInt(P.Z);
		const float FX = P.X - float(IX);
		const float FY = P.Y - float(IY);
		const float FZ = P.Z - float(IZ);
		const float UX = FX * FX * (3.f - 2.f * FX);
		const float UY = FY * FY * (3.f - 2.f * FY);
		const float UZ = FZ * FZ * (3.f - 2.f * FZ);

		auto Sample = [&](int32 DX, int32 DY, int32 DZ) { return Hash3D(IX + DX, IY + DY, IZ + DZ); };
		const float X00 = FMath::Lerp(Sample(0, 0, 0), Sample(1, 0, 0), UX);
		const float X10 = FMath::Lerp(Sample(0, 1, 0), Sample(1, 1, 0), UX);
		const float X01 = FMath::Lerp(Sample(0, 0, 1), Sample(1, 0, 1), UX);
		const float X11 = FMath::Lerp(Sample(0, 1, 1), Sample(1, 1, 1), UX);
		const float Y0 = FMath::Lerp(X00, X10, UY);
		const float Y1 = FMath::Lerp(X01, X11, UY);
		return FMath::Lerp(Y0, Y1, UZ);
	}

	float Fbm3D(const FVector& P, int32 Octaves)
	{
		float Sum = 0.f;
		float Amp = 0.5f;
		FVector Q = P;
		for (int32 I = 0; I < Octaves; ++I)
		{
			Sum += Amp * ValueNoise3D(Q);
			Q *= 2.07f;
			Amp *= 0.5f;
		}
		return Sum;
	}

	void BuildAnnulusMesh(UProceduralMeshComponent* Proc, float InnerRadius, float OuterRadius, int32 Segments, bool bPlanarUV)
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

			if (bPlanarUV)
			{
				const float Ratio = InnerRadius / OuterRadius;
				UVs.Emplace(0.5f + 0.5f * CosA * Ratio, 0.5f + 0.5f * SinA * Ratio);
				UVs.Emplace(0.5f + 0.5f * CosA, 0.5f + 0.5f * SinA);
			}
			else
			{
				UVs.Emplace(0.02f, T);
				UVs.Emplace(0.98f, T);
			}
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
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
}

void AOrbitalStageActor::BuildOrbitalDemo()
{
	CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	CylinderMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));

	UnlitTexBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_OrbitalUnlitTex.M_OrbitalUnlitTex"));
	RingTexBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_OrbitalRing.M_OrbitalRing"));
	PlanetSurfaceBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_OrbitalPlanetSurface.M_OrbitalPlanetSurface"));
	AtmosphereBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_OrbitalAtmosphere.M_OrbitalAtmosphere"));
	SkyboxBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_OrbitalSkybox.M_OrbitalSkybox"));
	GlowBaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/Materials/M_Voxel_Glow.M_Voxel_Glow"));

	UMaterialInterface* PrecastMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/WFC/Temple/M_TemplePrecast.M_TemplePrecast"));
	UMaterialInterface* AshlarMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sanctum/Art/M_SanctumAshlar.M_SanctumAshlar"));
	UMaterialInterface* InlayMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/WFC/Temple/M_TempleInlay.M_TempleInlay"));

	if (PrecastMat)
	{
		UMaterialInstanceDynamic* DarkMID = UMaterialInstanceDynamic::Create(PrecastMat, this);
		DarkMID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.055f, 0.065f, 0.085f));
		HullDarkMat = DarkMID;

		UMaterialInstanceDynamic* SteelMID = UMaterialInstanceDynamic::Create(InlayMat ? InlayMat : PrecastMat, this);
		SteelMID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.18f, 0.21f, 0.25f));
		SteelMID->SetScalarParameterValue(TEXT("Metal"), 0.72f);
		SteelMID->SetScalarParameterValue(TEXT("Roughness"), 0.34f);
		HullSteelMat = SteelMID;
	}
	if (AshlarMat || PrecastMat)
	{
		UMaterialInstanceDynamic* FloorMID = UMaterialInstanceDynamic::Create(AshlarMat ? AshlarMat : PrecastMat, this);
		FloorMID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.13f, 0.15f, 0.18f));
		FloorMID->SetScalarParameterValue(TEXT("Roughness"), 0.38f);
		FloorDeckMat = FloorMID;
	}

	CreateCosmicTextures();
	BuildSkyAndPlanetVista();
	BuildDistantShips();

	// Segment A: Normal (-Z) gravity bay; open breach on +X leading into Zero-G
	BuildStationRoom(
		FTransform(FQuat::Identity, FVector(0.f, 0.f, 270.f)),
		FVector(0.f, 0.f, -1.f),
		1.25f,
		0,
		TEXT("舱段 A · 离心主舱 [1.25G ↓]"),
		FLinearColor(0.18f, 0.85f, 1.0f),
		false,
		true);

	// Segment B: 90-degree sideways (+Y) gravity ring segment across the Zero-G spine
	const FQuat Rot90Y = FQuat::FindBetweenNormals(FVector(0.f, 0.f, -1.f), FVector(0.f, 1.f, 0.f));
	BuildStationRoom(
		FTransform(Rot90Y, FVector(3600.f, 1100.f, 520.f)),
		FVector(0.f, 0.f, -1.f),
		1.25f,
		1,
		TEXT("舱段 B · 倾覆环舱 [1.25G →]"),
		FLinearColor(1.0f, 0.62f, 0.14f),
		true,
		true);

	// Segment C: 180-degree inverted (+Z) upper observation deck
	const FQuat Rot180 = FQuat(FVector::ForwardVector, PI);
	BuildStationRoom(
		FTransform(Rot180, FVector(2000.f, -1000.f, 1750.f)),
		FVector(0.f, 0.f, -1.f),
		1.25f,
		2,
		TEXT("舱段 C · 倒悬观测舱 [1.25G ↑]"),
		FLinearColor(0.62f, 0.48f, 1.0f),
		true,
		true);

	BuildBrokenRingSpine();

	// Two landable Cube-Sphere mini-planets with spherical point-source gravity & Fresnel atmospheres
	BuildMiniPlanet(
		FVector(5200.f, -3400.f, 2200.f),
		1650.f,
		3200.f,
		95.f,
		1.15f,
		3,
		TEXT("苍穹微星 [1.15G 球面重力]"),
		FLinearColor(0.22f, 0.90f, 1.0f),
		FLinearColor(0.05f, 0.24f, 0.48f),
		FLinearColor(0.76f, 0.44f, 0.18f),
		FLinearColor(0.28f, 0.80f, 1.0f),
		17,
		true);

	BuildMiniPlanet(
		FVector(6600.f, 2600.f, 2900.f),
		980.f,
		2150.f,
		110.f,
		0.48f,
		4,
		TEXT("碎岩低重星 [0.48G 低重力]"),
		FLinearColor(0.84f, 0.56f, 1.0f),
		FLinearColor(0.09f, 0.10f, 0.14f),
		FLinearColor(0.56f, 0.38f, 0.24f),
		FLinearColor(0.76f, 0.48f, 1.0f),
		53,
		false);

	SpawnTargets();
}

void AOrbitalStageActor::CreateCosmicTextures()
{
	// 1. Starfield (1024x512)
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
		StarfieldTex = CreateTransientRGBA8Texture(this, W, H, Pixels, true);
	}

	// 2. Blue & Orange Planet (512x256)
	{
		const int32 W = 512, H = 256;
		TArray<FColor> Pixels;
		Pixels.SetNumUninitialized(W * H);
		const FVector SunDir = FVector(-0.45f, 0.35f, 0.82f).GetSafeNormal();
		for (int32 Y = 0; Y < H; ++Y)
		{
			const float V = float(Y) / float(H - 1);
			const float Theta = V * PI;
			const float SinT = FMath::Sin(Theta);
			const float CosT = FMath::Cos(Theta);
			for (int32 X = 0; X < W; ++X)
			{
				const float U = float(X) / float(W);
				const float Phi = U * 2.f * PI;
				const FVector N(SinT * FMath::Cos(Phi), SinT * FMath::Sin(Phi), CosT);

				const float Continent = Fbm3D(N * 2.8f + FVector(3.1f, -1.7f, 2.4f), 4);
				const float Detail = Fbm3D(N * 7.5f + FVector(-2.2f, 4.1f, 0.8f), 3);
				const float Clouds = Fbm3D(N * 4.4f + FVector(Detail * 1.4f, 6.2f, -3.1f), 4);

				const FLinearColor DeepSea(0.018f, 0.14f, 0.38f);
				const FLinearColor ShallowSea(0.04f, 0.34f, 0.62f);
				const FLinearColor DesertOchre(0.76f, 0.38f, 0.12f);
				const FLinearColor DesertPale(0.88f, 0.54f, 0.24f);

				const float LandMask = FMath::SmoothStep(0.51f, 0.59f, Continent + (Detail - 0.5f) * 0.24f);
				const FLinearColor Sea = FMath::Lerp(DeepSea, ShallowSea, FMath::Clamp(Continent * 1.6f, 0.f, 1.f));
				const FLinearColor Land = FMath::Lerp(DesertOchre, DesertPale, FMath::Clamp(Detail * 1.4f, 0.f, 1.f));
				FLinearColor Surf = FMath::Lerp(Sea, Land, LandMask);

				const float CloudMask = FMath::SmoothStep(0.52f, 0.72f, Clouds);
				Surf = FMath::Lerp(Surf, FLinearColor(0.94f, 0.96f, 0.99f), CloudMask * 0.78f);

				const float NdotL = FMath::Clamp(FVector::DotProduct(N, SunDir) * 0.85f + 0.35f, 0.10f, 1.15f);
				Surf *= NdotL;
				Pixels[Y * W + X] = Surf.ToFColor(true);
			}
		}
		PlanetTex = CreateTransientRGBA8Texture(this, W, H, Pixels, true);
	}

	// 3. Concentric Planetary Rings (512x32)
	{
		const int32 W = 512, H = 32;
		TArray<FColor> Pixels;
		Pixels.SetNumUninitialized(W * H);
		for (int32 X = 0; X < W; ++X)
		{
			const float R = float(X) / float(W - 1);
			const float EdgeFade = FMath::SmoothStep(0.0f, 0.08f, R) * FMath::SmoothStep(1.0f, 0.90f, R);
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
		RingTex = CreateTransientRGBA8Texture(this, W, H, Pixels, false);
	}

	// 4. Atmosphere Rim Halo (256x256 planar radial)
	{
		const int32 S = 256;
		TArray<FColor> Pixels;
		Pixels.SetNumUninitialized(S * S);
		for (int32 Y = 0; Y < S; ++Y)
		{
			const float NY = (float(Y) / float(S - 1)) * 2.f - 1.f;
			for (int32 X = 0; X < S; ++X)
			{
				const float NX = (float(X) / float(S - 1)) * 2.f - 1.f;
				const float R = FMath::Sqrt(NX * NX + NY * NY);
				const float Rim = FMath::Exp(-FMath::Square((R - 0.79f) * 14.f));
				const float OuterGlow = FMath::Exp(-FMath::Max(0.f, R - 0.79f) * 11.f) * FMath::SmoothStep(0.72f, 0.79f, R);
				const float TopBias = FMath::Clamp(0.5f - 0.5f * NY + 0.25f, 0.2f, 1.2f);
				const FLinearColor RimCol = FMath::Lerp(FLinearColor(0.28f, 0.78f, 1.0f), FLinearColor(1.0f, 0.90f, 0.62f), FMath::Clamp(TopBias * 0.75f, 0.f, 1.f));
				const float Alpha = FMath::Clamp((Rim * 0.92f + OuterGlow * 0.45f) * (R < 1.0f ? 1.f : 0.f), 0.f, 1.f);
				FColor C = RimCol.ToFColor(true);
				C.A = uint8(FMath::Clamp(FMath::RoundToInt(Alpha * 255.f), 0, 255));
				Pixels[Y * S + X] = C;
			}
		}
		AtmosphereTex = CreateTransientRGBA8Texture(this, S, S, Pixels, true);
	}

	// 5. Moon (256x128)
	{
		const int32 W = 256, H = 128;
		TArray<FColor> Pixels;
		Pixels.SetNumUninitialized(W * H);
		const FVector SunDir = FVector(-0.45f, 0.35f, 0.82f).GetSafeNormal();
		for (int32 Y = 0; Y < H; ++Y)
		{
			const float Theta = (float(Y) / float(H - 1)) * PI;
			for (int32 X = 0; X < W; ++X)
			{
				const float Phi = (float(X) / float(W)) * 2.f * PI;
				const FVector N(FMath::Sin(Theta) * FMath::Cos(Phi), FMath::Sin(Theta) * FMath::Sin(Phi), FMath::Cos(Theta));
				const float Maria = Fbm3D(N * 3.8f + FVector(1.5f, 2.2f, -1.8f), 3);
				const FLinearColor IceCol = FMath::Lerp(FLinearColor(0.22f, 0.38f, 0.56f), FLinearColor(0.68f, 0.82f, 0.94f), Maria);
				const float Light = FMath::Clamp(FVector::DotProduct(N, SunDir) * 0.85f + 0.32f, 0.08f, 1.1f);
				Pixels[Y * W + X] = (IceCol * Light).ToFColor(true);
			}
		}
		MoonTex = CreateTransientRGBA8Texture(this, W, H, Pixels, true);
	}
}

void AOrbitalStageActor::BuildSkyAndPlanetVista()
{
	auto MakeUnlit = [&](UTexture2D* Tex, float Emissive) -> UMaterialInterface*
	{
		if (UnlitTexBase && Tex)
		{
			UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(UnlitTexBase, this);
			MID->SetTextureParameterValue(TEXT("Tex"), Tex);
			MID->SetScalarParameterValue(TEXT("EmissiveScale"), Emissive);
			return MID;
		}
		return HullDarkMat;
	};

	auto MakeRing = [&](UTexture2D* Tex, float Emissive, float Opacity) -> UMaterialInterface*
	{
		if (RingTexBase && Tex)
		{
			UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(RingTexBase, this);
			MID->SetTextureParameterValue(TEXT("Tex"), Tex);
			MID->SetScalarParameterValue(TEXT("EmissiveScale"), Emissive);
			MID->SetScalarParameterValue(TEXT("OpacityScale"), Opacity);
			return MID;
		}
		return HullSteelMat;
	};

	// Sky Sphere (uses imported /Game/space texture via M_OrbitalSkybox; falls back to procedural starfield)
	UMaterialInterface* SkyMat = nullptr;
	if (SkyboxBase)
	{
		UMaterialInstanceDynamic* SkyMID = UMaterialInstanceDynamic::Create(SkyboxBase, this);
		SkyMID->SetScalarParameterValue(TEXT("EmissiveScale"), 1.0f);
		SkyMat = SkyMID;
	}
	else
	{
		SkyMat = MakeUnlit(StarfieldTex, 1.15f);
	}
	if (UStaticMeshComponent* SkyComp = AddPart(SphereMesh, SkyMat, FTransform(FVector(0.f, 0.f, 0.f)), FVector(4600.f), false, false))
	{
		SkyComp->SetBoundsScale(10.f);
	}

	// Giant Planet below & ahead of the broken station
	const FVector PlanetPos(28000.f, -9000.f, -47000.f);
	PlanetComp = AddPart(SphereMesh, MakeUnlit(PlanetTex, 1.1f), FTransform(FRotator(10.f, -25.f, 14.f), PlanetPos), FVector(840.f), false, false);
	if (AtmosphereBase)
	{
		UMaterialInstanceDynamic* BigAtmoMID = UMaterialInstanceDynamic::Create(AtmosphereBase, this);
		BigAtmoMID->SetVectorParameterValue(TEXT("AtmosphereColor"), FLinearColor(0.35f, 0.82f, 1.0f));
		BigAtmoMID->SetScalarParameterValue(TEXT("EmissiveScale"), 2.1f);
		BigAtmoMID->SetScalarParameterValue(TEXT("OpacityScale"), 0.82f);
		AddPart(SphereMesh, BigAtmoMID, FTransform(PlanetPos), FVector(890.f), false, false);
	}

	// Atmospheric Sunlit Rim Disc oriented toward the station
	AtmosphereHaloComp = NewObject<UProceduralMeshComponent>(this);
	AtmosphereHaloComp->RegisterComponent();
	AtmosphereHaloComp->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
	AtmosphereHaloComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AtmosphereHaloComp->SetCastShadow(false);
	BuildAnnulusMesh(AtmosphereHaloComp, 34000.f, 52000.f, 96, true);
	if (UMaterialInterface* AtmoMat = MakeRing(AtmosphereTex, 2.2f, 0.95f))
	{
		AtmosphereHaloComp->SetMaterial(0, AtmoMat);
	}
	const FVector ToStation = (FVector(1500.f, 0.f, 500.f) - PlanetPos).GetSafeNormal();
	const FQuat HaloRot = FQuat::FindBetweenNormals(FVector::UpVector, ToStation);
	AtmosphereHaloComp->SetWorldLocationAndRotation(PlanetPos, HaloRot);

	// Sweeping Planetary Rings
	PlanetRingsComp = NewObject<UProceduralMeshComponent>(this);
	PlanetRingsComp->RegisterComponent();
	PlanetRingsComp->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
	PlanetRingsComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PlanetRingsComp->SetCastShadow(false);
	BuildAnnulusMesh(PlanetRingsComp, 53000.f, 108000.f, 110, false);
	if (UMaterialInterface* RingMat = MakeRing(RingTex, 0.95f, 0.88f))
	{
		PlanetRingsComp->SetMaterial(0, RingMat);
	}
	PlanetRingsComp->SetWorldLocationAndRotation(PlanetPos, FRotator(22.f, -18.f, 14.f));

	// Pale Blue Moon
	AddPart(SphereMesh, MakeUnlit(MoonTex, 1.0f), FTransform(FVector(58000.f, -34000.f, 17000.f)), FVector(64.f), false, false);

	// Crisp Space Directional Sun Light + Cool Rim SkyLight + Clean Exposure PostProcess
	UDirectionalLightComponent* Sun = NewObject<UDirectionalLightComponent>(this);
	Sun->RegisterComponent();
	Sun->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
	Sun->SetWorldRotation(FRotator(-34.f, 142.f, 0.f));
	Sun->SetIntensity(5.8f);
	Sun->SetLightColor(FLinearColor(1.0f, 0.95f, 0.86f));
	Sun->SetAtmosphereSunLight(false);

	USkyLightComponent* Sky = NewObject<USkyLightComponent>(this);
	Sky->RegisterComponent();
	Sky->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
	Sky->bRealTimeCapture = false;
	Sky->SourceType = ESkyLightSourceType::SLS_SpecifiedCubemap;
	Sky->SetIntensity(0.28f);
	Sky->SetLightColor(FLinearColor(0.32f, 0.48f, 0.72f));

	UPostProcessComponent* PP = NewObject<UPostProcessComponent>(this);
	PP->RegisterComponent();
	PP->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
	PP->bUnbound = true;
	PP->Settings.bOverride_AutoExposureMinBrightness = true;
	PP->Settings.AutoExposureMinBrightness = 0.25f;
	PP->Settings.bOverride_AutoExposureMaxBrightness = true;
	PP->Settings.AutoExposureMaxBrightness = 1.4f;
	PP->Settings.bOverride_BloomIntensity = true;
	PP->Settings.BloomIntensity = 0.55f;
}

void AOrbitalStageActor::BuildDistantShips()
{
	UMaterialInstanceDynamic* EngineGlow = nullptr;
	if (GlowBaseMat)
	{
		EngineGlow = UMaterialInstanceDynamic::Create(GlowBaseMat, this);
		EngineGlow->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(0.25f, 0.78f, 1.0f));
		EngineGlow->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(0.7f, 0.95f, 1.0f));
		EngineGlow->SetScalarParameterValue(TEXT("EmissiveStrength"), 7.0f);
		EngineGlow->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
	}

	auto BuildCruiser = [&](const FVector& Pos, const FRotator& Rot, float Scale, bool bDualRings)
	{
		const FTransform Base(Rot, Pos);
		AddPart(CylinderMesh, HullSteelMat, Base, FVector(3.5f, 3.5f, 36.f) * Scale, false, false);
		AddPart(CubeMesh, HullDarkMat, Base, FVector(2.8f, 9.5f, 16.f) * Scale, false, false);

		const FVector EnginePos = Base.TransformPosition(FVector(0.f, 0.f, -2000.f * Scale));
		AddPart(SphereMesh, EngineGlow ? static_cast<UMaterialInterface*>(EngineGlow) : HullSteelMat.Get(),
			FTransform(Rot, EnginePos), FVector(3.2f) * Scale, false, false);

		if (bDualRings)
		{
			for (float ZOff : {-650.f, 650.f})
			{
				const FVector RingCenter = Base.TransformPosition(FVector(0.f, 0.f, ZOff * Scale));
				UStaticMeshComponent* RingRoot = AddPart(CubeMesh, HullSteelMat,
					FTransform(Rot, RingCenter), FVector(12.f, 12.f, 0.4f) * Scale, false, false);
				if (RingRoot)
				{
					RotatingShipRings.Add(RingRoot);
				}
			}
		}
	};

	BuildCruiser(FVector(32000.f, -15000.f, -7000.f), FRotator(85.f, 20.f, 15.f), 1.0f, true);
	BuildCruiser(FVector(48000.f, -26000.f, 23000.f), FRotator(72.f, -35.f, -10.f), 0.72f, false);
}

void AOrbitalStageActor::BuildStationRoom(
	const FTransform& RoomTransform,
	const FVector& LocalGravityDir,
	float GravityScale,
	int32 Priority,
	const FString& Label,
	const FLinearColor& Accent,
	bool bOpenNegX,
	bool bOpenPosX)
{
	const FVector Extent(900.f, 550.f, 270.f);
	if (UWorld* World = GetWorld())
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AOrbitalGravityZone* Zone = World->SpawnActor<AOrbitalGravityZone>(RoomTransform.GetLocation(), RoomTransform.Rotator(), Params))
		{
			Zone->ConfigureZone(Extent, LocalGravityDir, GravityScale, Priority, Label, Accent);
			Zones.Add(Zone);
		}
	}

	UMaterialInstanceDynamic* AccentGlow = nullptr;
	if (GlowBaseMat)
	{
		AccentGlow = UMaterialInstanceDynamic::Create(GlowBaseMat, this);
		AccentGlow->SetVectorParameterValue(TEXT("ColorA"), Accent);
		AccentGlow->SetVectorParameterValue(TEXT("ColorB"), Accent * 0.8f);
		AccentGlow->SetScalarParameterValue(TEXT("EmissiveStrength"), 4.2f);
		AccentGlow->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
	}
	UMaterialInterface* TrimMat = AccentGlow ? static_cast<UMaterialInterface*>(AccentGlow) : HullSteelMat.Get();

	auto RoomPart = [&](UMaterialInterface* Mat, const FVector& LocalPos, const FVector& SizeCm, const FRotator& LocalRot = FRotator::ZeroRotator)
	{
		const FTransform WorldT = FTransform(LocalRot, LocalPos) * RoomTransform;
		AddPart(CubeMesh, Mat, WorldT, SizeCm * 0.01f, true, true);
	};

	// Floor & Ceiling (1800 x 1100)
	RoomPart(FloorDeckMat, FVector(0.f, 0.f, -300.f), FVector(1800.f, 1200.f, 60.f));
	RoomPart(HullDarkMat, FVector(0.f, 0.f, 295.f), FVector(1800.f, 1200.f, 50.f));

	// Glowing floor directional rails so the player immediately reads "down" inside any rotated segment
	RoomPart(TrimMat, FVector(0.f, -410.f, -267.f), FVector(1680.f, 18.f, 8.f));
	RoomPart(TrimMat, FVector(0.f, 410.f, -267.f), FVector(1680.f, 18.f, 8.f));

	// Side walls with wide observation viewport cutouts (X in [-520, +520], Z in [-110, +155])
	for (float SideSign : {-1.f, 1.f})
	{
		const float Y = SideSign * 575.f;
		// Lower sill & upper header
		RoomPart(HullSteelMat, FVector(0.f, Y, -190.f), FVector(1800.f, 50.f, 160.f));
		RoomPart(HullSteelMat, FVector(0.f, Y, 212.f), FVector(1800.f, 50.f, 115.f));
		// Fore & aft wall piers
		RoomPart(HullDarkMat, FVector(-710.f, Y, 22.f), FVector(380.f, 50.f, 265.f));
		RoomPart(HullDarkMat, FVector(710.f, Y, 22.f), FVector(380.f, 50.f, 265.f));
		// Center mullion strut
		RoomPart(HullSteelMat, FVector(0.f, Y, 22.f), FVector(50.f, 40.f, 265.f));
	}

	// End bulkheads or glowing gravity-field threshold frames
	auto BuildEnd = [&](float XSign, bool bOpen)
	{
		const float X = XSign * 925.f;
		if (!bOpen)
		{
			RoomPart(HullDarkMat, FVector(X, 0.f, 0.f), FVector(50.f, 1200.f, 590.f));
		}
		else
		{
			const float FrameX = XSign * 892.f;
			RoomPart(TrimMat, FVector(FrameX, -532.f, 0.f), FVector(22.f, 22.f, 540.f));
			RoomPart(TrimMat, FVector(FrameX, 532.f, 0.f), FVector(22.f, 22.f, 540.f));
			RoomPart(TrimMat, FVector(FrameX, 0.f, 258.f), FVector(22.f, 1086.f, 22.f));
			RoomPart(TrimMat, FVector(FrameX, 0.f, -258.f), FVector(22.f, 1086.f, 22.f));
		}
	};
	BuildEnd(-1.f, bOpenNegX);
	BuildEnd(1.f, bOpenPosX);

	// Interior structural ribs
	for (float RibX : {-550.f, 0.f, 550.f})
	{
		RoomPart(HullDarkMat, FVector(RibX, 0.f, 252.f), FVector(45.f, 1100.f, 40.f));
	}

	// Anchored interior cover/console props
	RoomPart(HullSteelMat, FVector(-220.f, -260.f, -210.f), FVector(160.f, 120.f, 120.f));
	RoomPart(HullSteelMat, FVector(340.f, 250.f, -215.f), FVector(190.f, 110.f, 110.f));

	// Interior point lights
	for (float LX : {-480.f, 480.f})
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(this);
		Light->RegisterComponent();
		Light->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
		Light->SetWorldLocation(RoomTransform.TransformPosition(FVector(LX, 0.f, 210.f)));
		Light->SetLightColor(FMath::Lerp(FLinearColor::White, Accent, 0.35f));
		Light->SetIntensity(7500.f);
		Light->SetAttenuationRadius(1500.f);
		Light->SetCastShadows(false);
	}
}

void AOrbitalStageActor::BuildMiniPlanet(
	const FVector& Center,
	float SurfaceRadius,
	float OuterRadius,
	float ReliefAmplitude,
	float GravityScale,
	int32 Priority,
	const FString& Label,
	const FLinearColor& Accent,
	const FLinearColor& LowColor,
	const FLinearColor& HighColor,
	const FLinearColor& AtmosphereColor,
	int32 SeedOffset,
	bool bNorthSouthMonuments)
{
	if (UWorld* World = GetWorld())
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AOrbitalGravityZone* Zone = World->SpawnActor<AOrbitalGravityZone>(Center, FRotator::ZeroRotator, Params))
		{
			Zone->ConfigureSphereZone(SurfaceRadius, OuterRadius, GravityScale, Priority, Label, Accent, false);
			Zones.Add(Zone);
		}
	}

	const FVector Offset(float(SeedOffset) * 1.37f, float(SeedOffset) * -0.91f, float(SeedOffset) * 0.63f);
	auto EvalHeight = [&](const FVector& Dir, float& OutNorm01) -> float
	{
		const float Broad = Fbm3D(Dir * 2.6f + Offset, 4);
		const float Ridge = FMath::Abs(Fbm3D(Dir * 6.2f - Offset, 3) - 0.5f) * 2.f;
		const float Combined = FMath::Clamp(Broad * 0.78f + (1.f - Ridge) * 0.22f, 0.f, 1.f);
		OutNorm01 = Combined;
		return SurfaceRadius + (Combined - 0.48f) * 2.f * ReliefAmplitude;
	};

	UProceduralMeshComponent* PlanetMesh = NewObject<UProceduralMeshComponent>(this);
	PlanetMesh->RegisterComponent();
	PlanetMesh->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
	PlanetMesh->SetWorldLocation(Center);
	PlanetMesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	PlanetMesh->SetCanEverAffectNavigation(false);
	PlanetMesh->bUseAsyncCooking = false;

	const int32 N = 26;
	const int32 GridCount = N + 1;
	TArray<FVector> Verts;
	TArray<int32> Tris;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FLinearColor> Colors;

	Verts.Reserve(6 * GridCount * GridCount);
	Normals.Reserve(6 * GridCount * GridCount);
	UVs.Reserve(6 * GridCount * GridCount);
	Colors.Reserve(6 * GridCount * GridCount);
	Tris.Reserve(6 * N * N * 6);

	struct FFaceBasis
	{
		FVector Normal;
		FVector AxisU;
		FVector AxisV;
	};
	const FFaceBasis Faces[6] = {
		{ FVector(1, 0, 0),  FVector(0, 1, 0),  FVector(0, 0, 1) },
		{ FVector(-1, 0, 0), FVector(0, -1, 0), FVector(0, 0, 1) },
		{ FVector(0, 1, 0),  FVector(-1, 0, 0), FVector(0, 0, 1) },
		{ FVector(0, -1, 0), FVector(1, 0, 0),  FVector(0, 0, 1) },
		{ FVector(0, 0, 1),  FVector(0, 1, 0),  FVector(-1, 0, 0) },
		{ FVector(0, 0, -1), FVector(0, 1, 0),  FVector(1, 0, 0) }
	};

	for (int32 F = 0; F < 6; ++F)
	{
		const int32 BaseIdx = Verts.Num();
		const FFaceBasis& Face = Faces[F];

		for (int32 IV = 0; IV <= N; ++IV)
		{
			const float VFrac = float(IV) / float(N);
			const float V = VFrac * 2.f - 1.f;
			for (int32 IU = 0; IU <= N; ++IU)
			{
				const float UFrac = float(IU) / float(N);
				const float U = UFrac * 2.f - 1.f;
				const FVector Dir = (Face.Normal + Face.AxisU * U + Face.AxisV * V).GetSafeNormal();

				float NormH = 0.5f;
				const float R = EvalHeight(Dir, NormH);
				const FVector Pos = Dir * R;

				FVector T1, T2;
				Dir.FindBestAxisVectors(T1, T2);
				const float Eps = 0.025f;
				float DummyH = 0.f;
				const FVector D1 = (Dir + T1 * Eps).GetSafeNormal();
				const FVector D2 = (Dir + T2 * Eps).GetSafeNormal();
				const FVector P1 = D1 * EvalHeight(D1, DummyH);
				const FVector P2 = D2 * EvalHeight(D2, DummyH);
				FVector SurfNorm = FVector::CrossProduct(P2 - Pos, P1 - Pos).GetSafeNormal();
				if (FVector::DotProduct(SurfNorm, Dir) < 0.f)
				{
					SurfNorm = -SurfNorm;
				}

				const float PolarFrost = FMath::SmoothStep(0.78f, 0.96f, float(FMath::Abs(Dir.Z)));
				FLinearColor Col = FMath::Lerp(LowColor, HighColor, FMath::SmoothStep(0.28f, 0.72f, NormH));
				Col = FMath::Lerp(Col, FLinearColor(0.84f, 0.90f, 0.96f), PolarFrost * 0.55f);

				Verts.Add(Pos);
				Normals.Add(SurfNorm);
				UVs.Emplace(UFrac, VFrac);
				Colors.Add(Col);
			}
		}

		for (int32 IV = 0; IV < N; ++IV)
		{
			for (int32 IU = 0; IU < N; ++IU)
			{
				const int32 I00 = BaseIdx + IV * GridCount + IU;
				const int32 I10 = I00 + 1;
				const int32 I01 = I00 + GridCount;
				const int32 I11 = I01 + 1;

				auto EmitTri = [&](int32 A, int32 B, int32 C)
				{
					const FVector CenterDir = (Verts[A] + Verts[B] + Verts[C]).GetSafeNormal();
					const FVector WindingNorm = FVector::CrossProduct(Verts[C] - Verts[A], Verts[B] - Verts[A]);
					if (FVector::DotProduct(WindingNorm, CenterDir) < 0.f)
					{
						Swap(B, C);
					}
					Tris.Add(A);
					Tris.Add(B);
					Tris.Add(C);
				};
				EmitTri(I00, I10, I11);
				EmitTri(I00, I11, I01);
			}
		}
	}

	PlanetMesh->CreateMeshSection_LinearColor(0, Verts, Tris, Normals, UVs, Colors, {}, true);
	if (PlanetSurfaceBase)
	{
		UMaterialInstanceDynamic* SurfMID = UMaterialInstanceDynamic::Create(PlanetSurfaceBase, this);
		SurfMID->SetScalarParameterValue(TEXT("Roughness"), 0.80f);
		SurfMID->SetScalarParameterValue(TEXT("Metallic"), 0.08f);
		SurfMID->SetScalarParameterValue(TEXT("EmissiveBoost"), 0.06f);
		PlanetMesh->SetMaterial(0, SurfMID);
	}
	else if (FloorDeckMat)
	{
		PlanetMesh->SetMaterial(0, FloorDeckMat);
	}

	// Spherical Fresnel Atmosphere Shell (radius = SurfaceRadius * 1.18; SphereMesh base radius = 50 cm)
	if (AtmosphereBase)
	{
		UMaterialInstanceDynamic* AtmoMID = UMaterialInstanceDynamic::Create(AtmosphereBase, this);
		AtmoMID->SetVectorParameterValue(TEXT("AtmosphereColor"), AtmosphereColor);
		AtmoMID->SetScalarParameterValue(TEXT("EmissiveScale"), 2.5f);
		AtmoMID->SetScalarParameterValue(TEXT("OpacityScale"), 0.85f);
		AddPart(SphereMesh, AtmoMID, FTransform(Center), FVector((SurfaceRadius * 1.18f) / 50.f), false, false);
	}

	// Radial surface landmarks & navigation beacons
	UMaterialInstanceDynamic* BeaconMID = nullptr;
	if (GlowBaseMat)
	{
		BeaconMID = UMaterialInstanceDynamic::Create(GlowBaseMat, this);
		BeaconMID->SetVectorParameterValue(TEXT("ColorA"), Accent);
		BeaconMID->SetVectorParameterValue(TEXT("ColorB"), Accent * 0.7f);
		BeaconMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 4.6f);
		BeaconMID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
	}
	UMaterialInterface* TrimMat = BeaconMID ? static_cast<UMaterialInterface*>(BeaconMID) : HullSteelMat.Get();

	auto PlaceSurfacePylon = [&](const FVector& RadialDir, float HeightCm, float WidthCm)
	{
		float DummyH = 0.f;
		const float R = EvalHeight(RadialDir.GetSafeNormal(), DummyH);
		const FVector Up = RadialDir.GetSafeNormal();
		const FQuat AlignRot = FQuat::FindBetweenNormals(FVector::UpVector, Up);
		const FVector BaseLoc = Center + Up * (R + HeightCm * 0.42f);
		AddPart(CubeMesh, HullSteelMat, FTransform(AlignRot, BaseLoc), FVector(WidthCm, WidthCm, HeightCm) * 0.01f, true);
		AddPart(SphereMesh, TrimMat, FTransform(AlignRot, Center + Up * (R + HeightCm + 30.f)), FVector(0.45f), false, false);
	};

	if (bNorthSouthMonuments)
	{
		PlaceSurfacePylon(FVector(0.f, 0.f, 1.f), 260.f, 70.f);
		PlaceSurfacePylon(FVector(0.f, 0.f, -1.f), 260.f, 70.f);
		PlaceSurfacePylon(FVector(-1.f, 0.f, 0.f), 200.f, 65.f);
	}
	else
	{
		PlaceSurfacePylon(FVector(-0.7f, -0.7f, 0.2f), 210.f, 65.f);
		PlaceSurfacePylon(FVector(0.f, 0.f, 1.f), 180.f, 60.f);
	}

	UPointLightComponent* PlanetLight = NewObject<UPointLightComponent>(this);
	PlanetLight->RegisterComponent();
	PlanetLight->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
	PlanetLight->SetWorldLocation(Center + FVector(-SurfaceRadius * 1.4f, 0.f, SurfaceRadius * 1.1f));
	PlanetLight->SetLightColor(FMath::Lerp(FLinearColor::White, AtmosphereColor, 0.45f));
	PlanetLight->SetIntensity(12000.f);
	PlanetLight->SetAttenuationRadius(OuterRadius * 1.6f);
	PlanetLight->SetCastShadows(false);
}

void AOrbitalStageActor::BuildBrokenRingSpine()
{
	UMaterialInstanceDynamic* BeaconGlow = nullptr;
	if (GlowBaseMat)
	{
		BeaconGlow = UMaterialInstanceDynamic::Create(GlowBaseMat, this);
		BeaconGlow->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(1.0f, 0.22f, 0.08f));
		BeaconGlow->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(1.0f, 0.45f, 0.1f));
		BeaconGlow->SetScalarParameterValue(TEXT("EmissiveStrength"), 5.5f);
		BeaconGlow->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
	}
	UMaterialInstanceDynamic* GuideGlow = nullptr;
	if (GlowBaseMat)
	{
		GuideGlow = UMaterialInstanceDynamic::Create(GlowBaseMat, this);
		GuideGlow->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(0.24f, 0.88f, 1.0f));
		GuideGlow->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(0.4f, 0.95f, 1.0f));
		GuideGlow->SetScalarParameterValue(TEXT("EmissiveStrength"), 4.2f);
		GuideGlow->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
	}

	// Torn girders & dangling cables at Segment A breach (X = +900..+1450)
	AddPart(CubeMesh, HullSteelMat, FTransform(FRotator(12.f, 18.f, 0.f), FVector(1140.f, -490.f, 50.f)), FVector(5.2f, 0.35f, 0.35f), true);
	AddPart(CubeMesh, HullSteelMat, FTransform(FRotator(-16.f, -22.f, 8.f), FVector(1180.f, 470.f, 490.f)), FVector(5.8f, 0.32f, 0.32f), true);
	AddPart(CubeMesh, HullDarkMat, FTransform(FRotator(38.f, -15.f, 25.f), FVector(1080.f, 420.f, 180.f)), FVector(3.4f, 0.12f, 0.12f), false);
	AddPart(CubeMesh, HullDarkMat, FTransform(FRotator(-44.f, 28.f, -12.f), FVector(1040.f, -380.f, 380.f)), FVector(3.0f, 0.10f, 0.10f), false);

	// Sweeping curved outer ring trusses bridging Segment A -> Segment B -> Segment C
	for (int32 I = 0; I < 9; ++I)
	{
		const float T = float(I) / 8.f;
		const FVector SpinePos = FMath::Lerp(FVector(1200.f, -680.f, -180.f), FVector(3200.f, 1850.f, 920.f), T)
			+ FVector(0.f, -FMath::Sin(T * PI) * 480.f, FMath::Sin(T * PI) * 260.f);
		const FRotator SpineRot(12.f + T * 24.f, 28.f + T * 18.f, T * 50.f);
		AddPart(CubeMesh, HullDarkMat, FTransform(SpineRot, SpinePos), FVector(4.2f, 1.1f, 0.7f), true);
		AddPart(CubeMesh, HullSteelMat, FTransform(SpineRot + FRotator(0.f, 0.f, 45.f), SpinePos + FVector(0.f, 0.f, 160.f)), FVector(3.6f, 0.25f, 0.25f), true);

		if (I % 2 == 1)
		{
			const FVector GuidePos = SpinePos + FVector(0.f, 180.f, 240.f);
			AddPart(SphereMesh, GuideGlow ? static_cast<UMaterialInterface*>(GuideGlow) : HullSteelMat.Get(),
				FTransform(GuidePos), FVector(0.32f), false, false);
		}
	}

	// Blinking red warning beacon near Segment A breach
	const FVector BeaconLoc(1280.f, 480.f, 520.f);
	AddPart(SphereMesh, BeaconGlow ? static_cast<UMaterialInterface*>(BeaconGlow) : HullSteelMat.Get(),
		FTransform(BeaconLoc), FVector(0.38f), false, false);
	UPointLightComponent* BeaconLight = NewObject<UPointLightComponent>(this);
	BeaconLight->RegisterComponent();
	BeaconLight->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
	BeaconLight->SetWorldLocation(BeaconLoc);
	BeaconLight->SetLightColor(FLinearColor(1.0f, 0.2f, 0.06f));
	BeaconLight->SetIntensity(4500.f);
	BeaconLight->SetAttenuationRadius(1100.f);
	BeaconLight->SetCastShadows(false);
	WarningBeacons.Add(BeaconLight);

	// Floating Zero-G debris blocks for spatial scale & push-off
	const FVector DebrisLocs[] = {
		FVector(1580.f, 120.f, 340.f),
		FVector(1980.f, 460.f, 680.f),
		FVector(2350.f, -220.f, 890.f),
		FVector(2720.f, 680.f, 420.f),
		FVector(1850.f, -640.f, 1180.f),
		FVector(2480.f, -860.f, 1340.f),
		FVector(3120.f, 240.f, 1220.f),
		FVector(4750.f, 980.f, 640.f)
	};
	for (int32 I = 0; I < int32(UE_ARRAY_COUNT(DebrisLocs)); ++I)
	{
		const FRotator Rot(I * 23.f, I * 41.f, I * 17.f);
		const FVector Scale(1.4f + (I % 3) * 0.45f, 0.9f + (I % 2) * 0.4f, 0.75f);
		AddPart(CubeMesh, (I % 2 == 0) ? HullSteelMat : HullDarkMat, FTransform(Rot, DebrisLocs[I]), Scale, true);
	}
}

void AOrbitalStageActor::SpawnTargets()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	struct FTargetSpec
	{
		FVector Pos;
		FLinearColor Color;
	};
	const FTargetSpec Specs[] = {
		{ FVector(780.f, 0.f, 290.f), FLinearColor(0.18f, 0.85f, 1.0f) },
		{ FVector(1650.f, 260.f, 460.f), FLinearColor(0.28f, 0.95f, 0.72f) },
		{ FVector(2300.f, 560.f, 620.f), FLinearColor(0.28f, 0.95f, 0.72f) },
		{ FVector(2150.f, -340.f, 1080.f), FLinearColor(0.28f, 0.95f, 0.72f) },
		{ FVector(3600.f, 1100.f, 520.f), FLinearColor(1.0f, 0.62f, 0.14f) },
		{ FVector(2000.f, -1000.f, 1750.f), FLinearColor(0.62f, 0.48f, 1.0f) },
		{ FVector(5200.f, -3400.f, 2200.f + 1900.f), FLinearColor(0.22f, 0.90f, 1.0f) },
		{ FVector(5200.f, -3400.f, 2200.f - 1900.f), FLinearColor(0.22f, 0.90f, 1.0f) },
		{ FVector(6600.f - 1220.f, 2600.f, 2900.f), FLinearColor(0.84f, 0.56f, 1.0f) }
	};

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Specs)); ++I)
	{
		if (AOrbitalTargetCore* Target = World->SpawnActor<AOrbitalTargetCore>(Specs[I].Pos, FRotator::ZeroRotator, Params))
		{
			Target->InitTarget(Specs[I].Color, I);
			Targets.Add(Target);
		}
	}
}

UStaticMeshComponent* AOrbitalStageActor::AddPart(
	UStaticMesh* Mesh,
	UMaterialInterface* Mat,
	const FTransform& WorldTransform,
	const FVector& Scale,
	bool bCollision,
	bool bCastShadow)
{
	if (!Mesh)
	{
		return nullptr;
	}
	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this);
	Comp->RegisterComponent();
	Comp->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
	Comp->SetStaticMesh(Mesh);
	if (Mat)
	{
		Comp->SetMaterial(0, Mat);
	}
	Comp->SetWorldLocationAndRotation(WorldTransform.GetLocation(), WorldTransform.GetRotation());
	Comp->SetWorldScale3D(Scale);
	Comp->SetCastShadow(bCastShadow);
	Comp->SetCanEverAffectNavigation(false);
	Comp->SetCollisionProfileName(bCollision ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
	return Comp;
}

void AOrbitalStageActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AnimClock += DeltaSeconds;

	if (PlanetComp)
	{
		PlanetComp->AddWorldRotation(FRotator(0.f, DeltaSeconds * 0.35f, 0.f));
	}
	for (int32 I = 0; I < RotatingShipRings.Num(); ++I)
	{
		if (UStaticMeshComponent* Ring = RotatingShipRings[I])
		{
			const float Dir = (I % 2 == 0) ? 1.f : -1.f;
			Ring->AddLocalRotation(FRotator(0.f, Dir * DeltaSeconds * 18.f, 0.f));
		}
	}
	for (int32 I = 0; I < WarningBeacons.Num(); ++I)
	{
		if (UPointLightComponent* Beacon = WarningBeacons[I])
		{
			const float Pulse = 0.25f + 0.75f * (0.5f + 0.5f * FMath::Sin(AnimClock * 3.4f + float(I)));
			Beacon->SetIntensity(4500.f * Pulse);
		}
	}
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
