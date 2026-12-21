#include "Orbital/OrbitalBuilder.h"
#include "Orbital/OrbitalEditableActors.h"
#include "Orbital/OrbitalGravityZone.h"
#include "Orbital/OrbitalSceneBuilder.h"
#include "Components/PointLightComponent.h"
#include "Core/ERLog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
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

	// The lighting and post-process rig is authored in Lvl_Cosmos (Editor Actors).
	// BuildSky only binds them; it deliberately never spawns replacements in PIE.
	if (SkyboxCount == 0)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Lvl_Cosmos is missing its editor-authored OrbitalSkyboxActor."));
	}
	if (SunCount == 0)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Lvl_Cosmos is missing its editor-authored Languen V (阑宿五) OrbitalSunActor."));
	}
	if (SolarLightCount == 0)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Lvl_Cosmos is missing its editor-authored OrbitalSolarPointLight."));
	}
	if (SkyLightCount == 0)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Lvl_Cosmos is missing its editor-authored SkyLight."));
	}
	if (UnboundPPCount == 0)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Lvl_Cosmos is missing its editor-authored unbound PostProcessVolume."));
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
				TEXT("阑宿五 | 恒星"),
				FoundSun->SunColor);
			SunZone->SetKeepSixDofOnFoot(true);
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
