// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/RelicDeck/RelicPillarActor.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

ARelicPillarActor::ARelicPillarActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);

	BasePedestalMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BasePedestalMesh"));
	BasePedestalMesh->SetupAttachment(RootScene);

	VisualPivot = CreateDefaultSubobject<USceneComponent>(TEXT("VisualPivot"));
	VisualPivot->SetupAttachment(RootScene);

	PillarCubeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PillarCubeMesh"));
	PillarCubeMesh->SetupAttachment(VisualPivot);

	GlowBandMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GlowBandMesh"));
	GlowBandMesh->SetupAttachment(VisualPivot);

	RubbleMeshISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RubbleMeshISM"));
	RubbleMeshISM->SetupAttachment(RootScene);

	ShatterFlashLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("ShatterFlashLight"));
	ShatterFlashLight->SetupAttachment(RootScene);
	ShatterFlashLight->SetCastShadows(false);
	ShatterFlashLight->SetIntensityUnits(ELightUnits::Candelas);
	ShatterFlashLight->SetAttenuationRadius(110.0f);
	ShatterFlashLight->SetIntensity(0.0f);
	ShatterFlashLight->SetVisibility(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeFinder.Succeeded()) { CubeMesh = CubeFinder.Object; }
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylFinder.Succeeded()) { CylinderMesh = CylFinder.Object; }

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (BasicFinder.Succeeded()) { SolidPBRBaseMat = BasicFinder.Object; }

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> EmitFinder(TEXT("/Game/WFCKit/Materials/M_WFC_Emissive.M_WFC_Emissive"));
	if (EmitFinder.Succeeded()) { EmissiveBaseMat = EmitFinder.Object; }

	for (UStaticMeshComponent* Comp : { BasePedestalMesh, PillarCubeMesh, GlowBandMesh })
	{
		if (!Comp) { continue; }
		if (CubeMesh) { Comp->SetStaticMesh(CubeMesh); }
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCollisionResponseToAllChannels(ECR_Ignore);
		Comp->SetGenerateOverlapEvents(false);
	}
	if (GlowBandMesh)
	{
		GlowBandMesh->SetCastShadow(false);
	}
	if (RubbleMeshISM)
	{
		if (CubeMesh) { RubbleMeshISM->SetStaticMesh(CubeMesh); }
		RubbleMeshISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		RubbleMeshISM->SetCollisionResponseToAllChannels(ECR_Ignore);
		RubbleMeshISM->SetGenerateOverlapEvents(false);
		RubbleMeshISM->SetVisibility(false);
	}

	RebuildVisuals(1.0f);
}

void ARelicPillarActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RebuildVisuals(DisplayedHeightAlpha);
}

void ARelicPillarActor::BeginPlay()
{
	Super::BeginPlay();
	RebuildVisuals(DisplayedHeightAlpha);
}

void ARelicPillarActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CleanupShatterShards();
	Super::EndPlay(EndPlayReason);
}

void ARelicPillarActor::EnsureDynamicMaterials()
{
	if (IsTemplate()) { return; }

	if (!BaseMID && SolidPBRBaseMat)
	{
		BaseMID = UMaterialInstanceDynamic::Create(SolidPBRBaseMat, this);
	}
	if (!BodyMID && SolidPBRBaseMat)
	{
		BodyMID = UMaterialInstanceDynamic::Create(SolidPBRBaseMat, this);
	}
	if (!RubbleMID && SolidPBRBaseMat)
	{
		RubbleMID = UMaterialInstanceDynamic::Create(SolidPBRBaseMat, this);
	}
	if (!GlowMID && EmissiveBaseMat)
	{
		GlowMID = UMaterialInstanceDynamic::Create(EmissiveBaseMat, this);
	}

	const bool bIntact = CurrentHP > 0;
	const FLinearColor TeamBodyCol = (OwnerTeam == ERelicGoTeam::Player) ? PlayerBodyColor : EnemyBodyColor;
	const FLinearColor TeamGlowCol = (OwnerTeam == ERelicGoTeam::Player) ? PlayerGlowColor : EnemyGlowColor;

	if (BaseMID)
	{
		BaseMID->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor(24, 24, 28)));
	}
	if (BodyMID)
	{
		const FLinearColor FlashCol = (HitFlashTimer > 0.0f)
			? FMath::Lerp(TeamBodyCol, FLinearColor(0.95f, 0.72f, 0.25f, 1.0f), FMath::Clamp(HitFlashTimer / 0.30f, 0.0f, 1.0f))
			: (bIntact ? TeamBodyCol : BrokenBodyColor);
		BodyMID->SetVectorParameterValue(TEXT("Color"), FlashCol);
	}
	if (RubbleMID)
	{
		RubbleMID->SetVectorParameterValue(TEXT("Color"), BrokenBodyColor);
	}
	if (GlowMID)
	{
		const float Frac = (CurrentMaxHP > 0) ? FMath::Clamp(static_cast<float>(CurrentHP) / static_cast<float>(CurrentMaxHP), 0.0f, 1.0f) : 0.0f;
		const float Pulse = 0.85f + 0.15f * FMath::Sin(PulseAccum * 3.4f + static_cast<float>(PillarSlotIndex));
		const float Strength = bIntact
			? (FMath::Lerp(1.5f, 4.8f, Frac) * Pulse + (HitFlashTimer > 0.0f ? 6.0f * (HitFlashTimer / 0.30f) : 0.0f))
			: 0.0f;
		const FLinearColor UseGlow = (HitFlashTimer > 0.0f)
			? FMath::Lerp(TeamGlowCol, FLinearColor(1.0f, 0.92f, 0.65f, 1.0f), FMath::Clamp(HitFlashTimer / 0.30f, 0.0f, 1.0f))
			: TeamGlowCol;
		GlowMID->SetVectorParameterValue(TEXT("EmissiveColor"), UseGlow);
		GlowMID->SetScalarParameterValue(TEXT("EmissiveStrength"), Strength);
	}

	if (BasePedestalMesh && BaseMID)
	{
		BasePedestalMesh->SetMaterial(0, BaseMID);
	}
	if (PillarCubeMesh)
	{
		UStaticMesh* Mesh = PillarMeshOverride ? PillarMeshOverride.Get() : CubeMesh.Get();
		UMaterialInterface* Mat = PillarMaterialOverride
			? PillarMaterialOverride.Get()
			: (BodyMID ? Cast<UMaterialInterface>(BodyMID) : SolidPBRBaseMat.Get());
		if (Mesh) { PillarCubeMesh->SetStaticMesh(Mesh); }
		if (Mat) { PillarCubeMesh->SetMaterial(0, Mat); }
	}
	if (GlowBandMesh && GlowMID)
	{
		GlowBandMesh->SetMaterial(0, GlowMID);
	}
	if (RubbleMeshISM && RubbleMID)
	{
		RubbleMeshISM->SetMaterial(0, RubbleMID);
	}
}

void ARelicPillarActor::RebuildVisuals(float AlphaHeight)
{
	EnsureDynamicMaterials();

	const float Side = FMath::Max(4.0f, CubeSizeCm);
	constexpr float BaseH = 1.2f;
	const float MaxHeight = Side * 1.35f;
	const float ClampedAlpha = FMath::Clamp(AlphaHeight, 0.14f, 1.0f);
	const float CurHeight = MaxHeight * ClampedAlpha;
	const bool bIntact = (CurrentHP > 0);

	if (BasePedestalMesh)
	{
		BasePedestalMesh->SetRelativeLocation(FVector(0.0f, 0.0f, BaseH * 0.5f));
		BasePedestalMesh->SetRelativeScale3D(FVector((Side * 1.18f) / 100.0f, (Side * 1.18f) / 100.0f, BaseH / 100.0f));
	}

	if (VisualPivot)
	{
		FVector ShakeOffset = FVector::ZeroVector;
		if (HitFlashTimer > 0.0f)
		{
			const float Amp = 0.75f * (HitFlashTimer / 0.30f);
			ShakeOffset = FVector(
				FMath::Sin(HitShakePhase * 42.0f) * Amp,
				FMath::Cos(HitShakePhase * 37.0f) * Amp,
				0.0f);
		}
		VisualPivot->SetRelativeLocation(FVector(0.0f, 0.0f, BaseH) + ShakeOffset);
		VisualPivot->SetRelativeRotation(FRotator::ZeroRotator);
	}

	if (PillarCubeMesh)
	{
		PillarCubeMesh->SetVisibility(bIntact);
		if (bIntact)
		{
			PillarCubeMesh->SetRelativeLocation(FVector(0.0f, 0.0f, CurHeight * 0.5f));
			PillarCubeMesh->SetRelativeScale3D(FVector(Side / 100.0f, Side / 100.0f, CurHeight / 100.0f));
		}
	}

	if (GlowBandMesh)
	{
		GlowBandMesh->SetVisibility(bIntact);
		if (bIntact)
		{
			constexpr float CapH = 1.1f;
			GlowBandMesh->SetRelativeLocation(FVector(0.0f, 0.0f, CurHeight + CapH * 0.45f));
			GlowBandMesh->SetRelativeScale3D(FVector((Side * 0.84f) / 100.0f, (Side * 0.84f) / 100.0f, CapH / 100.0f));
		}
	}

	if (RubbleMeshISM)
	{
		RubbleMeshISM->SetVisibility(!bIntact);
		RubbleMeshISM->ClearInstances();
		if (!bIntact)
		{
			struct FRubbleSpec { FVector Offset; FRotator Rot; FVector ScaleCm; };
			const FRubbleSpec Specs[4] = {
				{ FVector(-Side * 0.22f, -Side * 0.16f, BaseH + 1.0f), FRotator(14.0f, 22.0f, -18.0f), FVector(Side * 0.44f, Side * 0.36f, 2.2f) },
				{ FVector( Side * 0.20f, -Side * 0.14f, BaseH + 0.9f), FRotator(-18.0f, -35.0f, 12.0f), FVector(Side * 0.38f, Side * 0.42f, 1.9f) },
				{ FVector(-Side * 0.12f,  Side * 0.22f, BaseH + 1.1f), FRotator(24.0f, 58.0f, 8.0f),   FVector(Side * 0.34f, Side * 0.34f, 2.4f) },
				{ FVector( Side * 0.16f,  Side * 0.18f, BaseH + 0.8f), FRotator(-9.0f, 140.0f, -22.0f), FVector(Side * 0.30f, Side * 0.28f, 1.6f) }
			};
			for (const FRubbleSpec& R : Specs)
			{
				RubbleMeshISM->AddInstance(FTransform(R.Rot, R.Offset, R.ScaleCm / 100.0f));
			}
		}
	}
}

void ARelicPillarActor::CleanupShatterShards()
{
	for (FPillarShard& S : ActiveShards)
	{
		if (S.MeshComp)
		{
			S.MeshComp->DestroyComponent();
		}
	}
	ActiveShards.Empty();

	if (ShatterRingMesh)
	{
		ShatterRingMesh->DestroyComponent();
		ShatterRingMesh = nullptr;
	}
	if (ShatterFlashLight)
	{
		ShatterFlashLight->SetIntensity(0.0f);
		ShatterFlashLight->SetVisibility(false);
	}
	ShatterFlashTimer = 0.0f;
}

void ARelicPillarActor::TriggerShatterBurst()
{
	CleanupShatterShards();
	if (!RootScene || !CubeMesh || IsTemplate())
	{
		return;
	}

	EnsureDynamicMaterials();
	const float Side = FMath::Max(4.0f, CubeSizeCm);
	const float FullH = Side * 1.35f;
	const FLinearColor TeamGlowCol = (OwnerTeam == ERelicGoTeam::Player) ? PlayerGlowColor : EnemyGlowColor;

	// 1. 生成 14 块体积破碎飞片（前 3 块使用发光材质，其余 11 块使用本体碎石材质）
	constexpr int32 TotalShards = 14;
	for (int32 i = 0; i < TotalShards; ++i)
	{
		const int32 Layer = i / 4; // 0..3
		const int32 Corner = i % 4;
		const float SignX = (Corner == 0 || Corner == 2) ? -1.0f : 1.0f;
		const float SignY = (Corner < 2) ? -1.0f : 1.0f;

		const float ShardCm = Side * (0.28f + 0.08f * ((i * 3) % 4));
		const float BaseZ = 2.0f + (FullH * 0.24f) * static_cast<float>(FMath::Min(Layer, 3));
		const FVector StartPos(SignX * Side * 0.24f, SignY * Side * 0.24f, BaseZ);

		const float AngleRad = FMath::DegreesToRadians(static_cast<float>(i) * 25.7f + static_cast<float>(Corner) * 45.0f + static_cast<float>(PillarSlotIndex) * 30.0f);
		const float SpeedXY = 48.0f + 16.0f * static_cast<float>(i % 5);
		const float SpeedZ = 98.0f + 22.0f * static_cast<float>((i + Layer) % 5);
		const FVector Vel(FMath::Cos(AngleRad) * SpeedXY, FMath::Sin(AngleRad) * SpeedXY, SpeedZ);

		UStaticMeshComponent* SComp = NewObject<UStaticMeshComponent>(this);
		SComp->SetupAttachment(RootScene);
		SComp->SetStaticMesh(CubeMesh);
		const bool bIsGlowShard = (i >= TotalShards - 3);
		UMaterialInterface* UseMat = (bIsGlowShard && GlowMID)
			? Cast<UMaterialInterface>(GlowMID)
			: (RubbleMID ? Cast<UMaterialInterface>(RubbleMID) : SolidPBRBaseMat.Get());
		if (UseMat) { SComp->SetMaterial(0, UseMat); }
		SComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SComp->SetCollisionResponseToAllChannels(ECR_Ignore);
		SComp->SetGenerateOverlapEvents(false);
		SComp->SetCastShadow(!bIsGlowShard);

		const FVector BaseScale(ShardCm / 100.0f, ShardCm / 100.0f, (ShardCm * 0.78f) / 100.0f);
		SComp->SetRelativeLocation(StartPos);
		SComp->SetRelativeScale3D(BaseScale);
		SComp->RegisterComponent();

		FPillarShard Shard;
		Shard.MeshComp = SComp;
		Shard.RelPos = StartPos;
		Shard.Velocity = Vel;
		Shard.Rot = FRotator(15.0f * static_cast<float>(i % 6), 37.0f * static_cast<float>(i), -18.0f * static_cast<float>(i % 4));
		Shard.AngVel = FRotator(340.0f * SignX, 280.0f * ((i % 2 == 0) ? 1.0f : -1.0f), 410.0f * SignY);
		Shard.BaseScale = BaseScale;
		Shard.HalfExtentZ = ShardCm * 0.39f;
		Shard.Elapsed = 0.0f;
		Shard.Duration = 1.05f;
		ActiveShards.Add(Shard);
	}

	// 2. 底座扩散发光冲击环
	if (CylinderMesh && EmissiveBaseMat)
	{
		ShatterRingMID = UMaterialInstanceDynamic::Create(EmissiveBaseMat, this);
		if (ShatterRingMID)
		{
			ShatterRingMID->SetVectorParameterValue(TEXT("EmissiveColor"), TeamGlowCol);
			ShatterRingMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 7.5f);
		}
		ShatterRingMesh = NewObject<UStaticMeshComponent>(this);
		ShatterRingMesh->SetupAttachment(RootScene);
		ShatterRingMesh->SetStaticMesh(CylinderMesh);
		if (ShatterRingMID) { ShatterRingMesh->SetMaterial(0, ShatterRingMID); }
		ShatterRingMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ShatterRingMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
		ShatterRingMesh->SetGenerateOverlapEvents(false);
		ShatterRingMesh->SetCastShadow(false);
		ShatterRingMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 1.4f));
		const float InitXY = (Side * 1.1f) / 100.0f;
		ShatterRingMesh->SetRelativeScale3D(FVector(InitXY, InitXY, 0.4f / 100.0f));
		ShatterRingMesh->RegisterComponent();
		ShatterRingElapsed = 0.0f;
		ShatterRingDuration = 0.38f;
	}

	// 3. 破碎点光闪光
	if (ShatterFlashLight)
	{
		ShatterFlashDuration = 0.28f;
		ShatterFlashTimer = ShatterFlashDuration;
		ShatterFlashLight->SetLightColor(TeamGlowCol);
		ShatterFlashLight->SetRelativeLocation(FVector(0.0f, 0.0f, FullH * 0.55f));
		ShatterFlashLight->SetIntensity(28.0f);
		ShatterFlashLight->SetVisibility(true);
	}
}

void ARelicPillarActor::UpdateShatterBurst(float DeltaSeconds)
{
	for (int32 i = ActiveShards.Num() - 1; i >= 0; --i)
	{
		FPillarShard& S = ActiveShards[i];
		S.Elapsed += DeltaSeconds;
		const float Alpha = FMath::Clamp(S.Elapsed / FMath::Max(0.01f, S.Duration), 0.0f, 1.0f);

		S.Velocity.Z -= 620.0f * DeltaSeconds;
		S.RelPos += S.Velocity * DeltaSeconds;
		S.Rot += S.AngVel * DeltaSeconds;

		const float FloorZ = 1.2f + S.HalfExtentZ;
		if (S.RelPos.Z < FloorZ)
		{
			S.RelPos.Z = FloorZ;
			if (S.Velocity.Z < 0.0f)
			{
				S.Velocity.Z = -S.Velocity.Z * 0.36f;
				S.Velocity.X *= 0.62f;
				S.Velocity.Y *= 0.62f;
				S.AngVel *= 0.55f;
			}
		}

		if (S.MeshComp)
		{
			S.MeshComp->SetRelativeLocation(S.RelPos);
			S.MeshComp->SetRelativeRotation(S.Rot);
			const float FadeScale = (Alpha > 0.70f)
				? FMath::Max(0.02f, 1.0f - (Alpha - 0.70f) / 0.30f)
				: 1.0f;
			S.MeshComp->SetRelativeScale3D(S.BaseScale * FadeScale);
		}

		if (Alpha >= 1.0f)
		{
			if (S.MeshComp) { S.MeshComp->DestroyComponent(); }
			ActiveShards.RemoveAtSwap(i);
		}
	}

	if (ShatterRingMesh)
	{
		ShatterRingElapsed += DeltaSeconds;
		const float RingAlpha = FMath::Clamp(ShatterRingElapsed / FMath::Max(0.01f, ShatterRingDuration), 0.0f, 1.0f);
		const float Side = FMath::Max(4.0f, CubeSizeCm);
		const float EaseOut = 1.0f - FMath::Pow(1.0f - RingAlpha, 2.4f);
		const float XY = (Side * FMath::Lerp(1.1f, 3.1f, EaseOut)) / 100.0f;
		const float HeightScaleZ = FMath::Lerp(0.42f, 0.05f, RingAlpha) / 100.0f;
		ShatterRingMesh->SetRelativeScale3D(FVector(XY, XY, HeightScaleZ));
		if (ShatterRingMID)
		{
			ShatterRingMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 7.5f * FMath::Pow(1.0f - RingAlpha, 1.6f));
		}
		if (RingAlpha >= 1.0f)
		{
			ShatterRingMesh->DestroyComponent();
			ShatterRingMesh = nullptr;
		}
	}

	if (ShatterFlashLight && ShatterFlashTimer > 0.0f)
	{
		ShatterFlashTimer = FMath::Max(0.0f, ShatterFlashTimer - DeltaSeconds);
		const float Alpha = (ShatterFlashDuration > 0.001f) ? (ShatterFlashTimer / ShatterFlashDuration) : 0.0f;
		ShatterFlashLight->SetIntensity(28.0f * Alpha * Alpha);
		if (ShatterFlashTimer <= 0.0f)
		{
			ShatterFlashLight->SetVisibility(false);
		}
	}
}

void ARelicPillarActor::ApplyPillarState(const FRelicPillarState& State, bool bAnimateHit)
{
	const int32 PrevHP = CurrentHP;
	const bool bWasHidden = bOnBoardHidden;
	CurrentHP = FMath::Max(0, State.HP);
	CurrentMaxHP = FMath::Max(1, State.MaxHP);
	bOnBoardHidden = State.bOnBoard;

	SetActorHiddenInGame(bOnBoardHidden);

	const float Frac = FMath::Clamp(static_cast<float>(CurrentHP) / static_cast<float>(CurrentMaxHP), 0.0f, 1.0f);
	TargetHeightAlpha = (CurrentHP > 0) ? FMath::Lerp(0.32f, 1.0f, Frac) : 0.16f;

	if (!bAnimateHit)
	{
		CleanupShatterShards();
	}

	if (bAnimateHit && bHasAppliedStateOnce && CurrentHP < PrevHP && !bOnBoardHidden)
	{
		if (PrevHP > 0 && CurrentHP <= 0)
		{
			TriggerShatterBurst();
		}
		else
		{
			HitFlashTimer = 0.30f;
			HitShakePhase = 0.0f;
		}
	}
	else if (!bHasAppliedStateOnce || !bAnimateHit || (PrevHP <= 0 && CurrentHP > 0) || bWasHidden != bOnBoardHidden)
	{
		DisplayedHeightAlpha = TargetHeightAlpha;
	}

	bHasAppliedStateOnce = true;
	RebuildVisuals(DisplayedHeightAlpha);
}

void ARelicPillarActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	PulseAccum += DeltaSeconds;

	if (ActiveShards.Num() > 0 || ShatterRingMesh != nullptr || ShatterFlashTimer > 0.0f)
	{
		UpdateShatterBurst(DeltaSeconds);
	}

	if (bOnBoardHidden)
	{
		return;
	}

	bool bNeedsVisualUpdate = false;
	if (!FMath::IsNearlyEqual(DisplayedHeightAlpha, TargetHeightAlpha, 0.002f))
	{
		DisplayedHeightAlpha = FMath::FInterpTo(DisplayedHeightAlpha, TargetHeightAlpha, DeltaSeconds, 12.0f);
		bNeedsVisualUpdate = true;
	}
	if (HitFlashTimer > 0.0f)
	{
		HitFlashTimer = FMath::Max(0.0f, HitFlashTimer - DeltaSeconds);
		HitShakePhase += DeltaSeconds;
		bNeedsVisualUpdate = true;
	}

	// 保持完好命柱顶部发光带轻微呼吸脉动
	if (CurrentHP > 0 && GlowMID)
	{
		bNeedsVisualUpdate = true;
	}

	if (bNeedsVisualUpdate)
	{
		RebuildVisuals(DisplayedHeightAlpha);
	}
}
