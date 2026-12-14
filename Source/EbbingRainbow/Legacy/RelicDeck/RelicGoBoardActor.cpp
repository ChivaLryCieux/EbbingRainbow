// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/RelicDeck/RelicGoBoardActor.h"

#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Core/ERLog.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Legacy/Hall/HallPlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Legacy/RelicDeck/RelicDeckMatch.h"
#include "Legacy/RelicDeck/RelicPillarActor.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	void GatherSnapshotGroup(
		const FRelicGoBoardSnapshot& Snap,
		const FIntPoint& Start,
		TArray<FIntPoint>& OutGroupCells,
		TArray<FIntPoint>& OutLiberties)
	{
		OutGroupCells.Reset();
		OutLiberties.Reset();
		if (!FRelicGoBoard::IsInBounds(Start)) { return; }

		const ERelicGoCell StartCell = Snap.Cells[FRelicGoBoard::ToIndex(Start.X, Start.Y)];
		const ERelicGoTeam Team = FRelicGoBoard::GetTeam(StartCell);
		if (Team == ERelicGoTeam::None) { return; }

		constexpr int32 DX[4] = { 1, -1, 0, 0 };
		constexpr int32 DY[4] = { 0, 0, 1, -1 };

		TSet<int32> Visited;
		TSet<int32> LibSet;
		TArray<FIntPoint> Queue;
		Queue.Add(Start);
		Visited.Add(FRelicGoBoard::ToIndex(Start.X, Start.Y));

		for (int32 Head = 0; Head < Queue.Num(); ++Head)
		{
			const FIntPoint P = Queue[Head];
			OutGroupCells.Add(P);
			for (int32 d = 0; d < 4; ++d)
			{
				const int32 NX = P.X + DX[d];
				const int32 NY = P.Y + DY[d];
				if (!FRelicGoBoard::IsInBounds(NX, NY)) { continue; }
				const int32 NIdx = FRelicGoBoard::ToIndex(NX, NY);
				const ERelicGoCell NC = Snap.Cells[NIdx];
				if (NC == ERelicGoCell::Empty)
				{
					if (!LibSet.Contains(NIdx))
					{
						LibSet.Add(NIdx);
						OutLiberties.Add(FIntPoint(NX, NY));
					}
				}
				else if (!Visited.Contains(NIdx) && FRelicGoBoard::GetTeam(NC) == Team)
				{
					Visited.Add(NIdx);
					Queue.Add(FIntPoint(NX, NY));
				}
			}
		}
	}

	void AddRingBarInstances(
		UInstancedStaticMeshComponent* ISM,
		const FVector& CenterPos,
		float HalfExtent,
		float BarWidth,
		float BarHeight)
	{
		if (!ISM) { return; }
		const float Span = HalfExtent * 2.0f + BarWidth;
		ISM->AddInstance(FTransform(
			FRotator::ZeroRotator,
			CenterPos + FVector(HalfExtent, 0.0f, 0.0f),
			FVector(BarWidth / 100.0f, Span / 100.0f, BarHeight / 100.0f)));
		ISM->AddInstance(FTransform(
			FRotator::ZeroRotator,
			CenterPos + FVector(-HalfExtent, 0.0f, 0.0f),
			FVector(BarWidth / 100.0f, Span / 100.0f, BarHeight / 100.0f)));
		ISM->AddInstance(FTransform(
			FRotator::ZeroRotator,
			CenterPos + FVector(0.0f, -HalfExtent, 0.0f),
			FVector(Span / 100.0f, BarWidth / 100.0f, BarHeight / 100.0f)));
		ISM->AddInstance(FTransform(
			FRotator::ZeroRotator,
			CenterPos + FVector(0.0f, HalfExtent, 0.0f),
			FVector(Span / 100.0f, BarWidth / 100.0f, BarHeight / 100.0f)));
	}
}

ARelicGoBoardActor::ARelicGoBoardActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);

	BoardPivot = CreateDefaultSubobject<USceneComponent>(TEXT("BoardPivot"));
	BoardPivot->SetupAttachment(RootScene);

	PedestalBaseMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PedestalBaseMesh"));
	PedestalBaseMesh->SetupAttachment(RootScene);

	PedestalColumnMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PedestalColumnMesh"));
	PedestalColumnMesh->SetupAttachment(RootScene);

	BoardSlabMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BoardSlabMesh"));
	BoardSlabMesh->SetupAttachment(BoardPivot);

	BezelNorth = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BezelNorth"));
	BezelNorth->SetupAttachment(BoardPivot);
	BezelSouth = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BezelSouth"));
	BezelSouth->SetupAttachment(BoardPivot);
	BezelEast = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BezelEast"));
	BezelEast->SetupAttachment(BoardPivot);
	BezelWest = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BezelWest"));
	BezelWest->SetupAttachment(BoardPivot);

	BoardHitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("BoardHitBox"));
	BoardHitBox->SetupAttachment(BoardPivot);
	BoardHitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	BoardHitBox->SetCollisionObjectType(ECC_WorldDynamic);
	BoardHitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	BoardHitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	BoardHitBox->SetGenerateOverlapEvents(false);

	QuadrantPlatesISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("QuadrantPlatesISM"));
	GridLinesISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("GridLinesISM"));
	AxisLinesISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("AxisLinesISM"));
	StarPointsISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("StarPointsISM"));
	HoverCursorISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("HoverCursorISM"));
	LibertyMarkersISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("LibertyMarkersISM"));
	AtariRingsISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("AtariRingsISM"));
	AtariEyesISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("AtariEyesISM"));
	EnemyIntentISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("EnemyIntentISM"));
	PillarCapsISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("PillarCapsISM"));
	GhostWhiteStonesISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("GhostWhiteStonesISM"));
	GhostBlackStonesISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("GhostBlackStonesISM"));
	GhostPillarsISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("GhostPillarsISM"));
	GhostDiffRingsISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("GhostDiffRingsISM"));

	FocusCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FocusCamera"));
	FocusCamera->SetupAttachment(BoardPivot);
	FocusCamera->bUsePawnControlRotation = false;
	FocusCamera->SetAspectRatio(16.0f / 9.0f);
	FocusCamera->SetConstraintAspectRatio(false);

	TableLight = CreateDefaultSubobject<URectLightComponent>(TEXT("TableLight"));
	TableLight->SetupAttachment(BoardPivot);
	TableLight->SetCastShadows(true);
	TableLight->SetIntensityUnits(ELightUnits::Candelas);
	TableLight->SetAttenuationRadius(380.0f);
	TableLight->SetBarnDoorAngle(68.0f);

	SpawnFlashLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("SpawnFlashLight"));
	SpawnFlashLight->SetupAttachment(BoardPivot);
	SpawnFlashLight->SetCastShadows(false);
	SpawnFlashLight->SetIntensityUnits(ELightUnits::Candelas);
	SpawnFlashLight->SetAttenuationRadius(95.0f);
	SpawnFlashLight->SetIntensity(0.0f);
	SpawnFlashLight->SetVisibility(false);

	RimReadoutText = CreateDefaultSubobject<UTextRenderComponent>(TEXT("RimReadoutText"));
	RimReadoutText->SetupAttachment(BoardPivot);
	RimReadoutText->SetHorizontalAlignment(EHTA_Center);
	RimReadoutText->SetVerticalAlignment(EVRTA_TextCenter);
	RimReadoutText->SetWorldSize(2.2f);
	RimReadoutText->SetTextRenderColor(FColor(235, 220, 190));
	RimReadoutText->SetText(INVTEXT("9×9 · READY"));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeFinder.Succeeded()) { CubeMesh = CubeFinder.Object; }
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereFinder.Succeeded()) { SphereMesh = SphereFinder.Object; }
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylFinder.Succeeded()) { CylinderMesh = CylFinder.Object; }

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (BasicFinder.Succeeded()) { SolidPBRBaseMat = BasicFinder.Object; }

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> EmitMatFinder(TEXT("/Game/WFCKit/Materials/M_WFC_Emissive.M_WFC_Emissive"));
	if (EmitMatFinder.Succeeded()) { EmissiveBaseMat = EmitMatFinder.Object; }

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> GlassMatFinder(TEXT("/Game/Voxel/Materials/M_Voxel_Glass.M_Voxel_Glass"));
	if (GlassMatFinder.Succeeded()) { GlassBaseMat = GlassMatFinder.Object; }

	InitStaticMeshComp(PedestalBaseMesh, CubeMesh, SolidPBRBaseMat, true);
	InitStaticMeshComp(PedestalColumnMesh, CubeMesh, SolidPBRBaseMat, true);
	InitStaticMeshComp(BoardSlabMesh, CubeMesh, SolidPBRBaseMat, true);
	InitStaticMeshComp(BezelNorth, CubeMesh, SolidPBRBaseMat, true);
	InitStaticMeshComp(BezelSouth, CubeMesh, SolidPBRBaseMat, true);
	InitStaticMeshComp(BezelEast, CubeMesh, SolidPBRBaseMat, true);
	InitStaticMeshComp(BezelWest, CubeMesh, SolidPBRBaseMat, true);

	for (UInstancedStaticMeshComponent* ISM : {
		QuadrantPlatesISM, GridLinesISM, AxisLinesISM, StarPointsISM,
		HoverCursorISM, LibertyMarkersISM, AtariRingsISM, AtariEyesISM, EnemyIntentISM, PillarCapsISM,
		GhostDiffRingsISM, GhostPillarsISM })
	{
		InitIndicatorISM(ISM, (ISM == StarPointsISM) ? CylinderMesh : CubeMesh);
	}
	InitIndicatorISM(GhostWhiteStonesISM, SphereMesh);
	InitIndicatorISM(GhostBlackStonesISM, SphereMesh);

	if (QuadrantPlatesISM) { QuadrantPlatesISM->SetVisibility(false); }
	if (AxisLinesISM) { AxisLinesISM->SetVisibility(false); }

	StonePool.SetNum(FRelicGoBoard::CellCount);
	StoneAnims.SetNum(FRelicGoBoard::CellCount);

	RebuildGeometry();
}

void ARelicGoBoardActor::InitStaticMeshComp(UStaticMeshComponent* Comp, UStaticMesh* Mesh, UMaterialInterface* Mat, bool bBlockPawn) const
{
	if (!Comp) { return; }
	if (Mesh) { Comp->SetStaticMesh(Mesh); }
	if (Mat) { Comp->SetMaterial(0, Mat); }
	Comp->SetCollisionEnabled(bBlockPawn ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	Comp->SetCollisionObjectType(ECC_WorldStatic);
	Comp->SetCollisionResponseToAllChannels(bBlockPawn ? ECR_Block : ECR_Ignore);
	Comp->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	Comp->SetGenerateOverlapEvents(false);
}

void ARelicGoBoardActor::InitIndicatorISM(UInstancedStaticMeshComponent* ISM, UStaticMesh* Mesh) const
{
	if (!ISM) { return; }
	ISM->SetupAttachment(BoardPivot);
	if (Mesh) { ISM->SetStaticMesh(Mesh); }
	ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ISM->SetCollisionResponseToAllChannels(ECR_Ignore);
	ISM->SetGenerateOverlapEvents(false);
	ISM->SetCastShadow(false);
}

void ARelicGoBoardActor::EnsureDynamicMaterials()
{
	if (IsTemplate()) { return; }

	auto MakeSolid = [this](TObjectPtr<UMaterialInstanceDynamic>& OutMID, const FLinearColor& Col)
	{
		if (!OutMID && SolidPBRBaseMat)
		{
			OutMID = UMaterialInstanceDynamic::Create(SolidPBRBaseMat, this);
		}
		if (OutMID)
		{
			OutMID->SetVectorParameterValue(TEXT("Color"), Col);
		}
	};

	MakeSolid(BoardWoodMID, BoardWoodColor);
	MakeSolid(BoardBezelMID, BoardBezelColor);
	MakeSolid(GridInkMID, GridInkColor);
	MakeSolid(WhiteStoneMID, WhiteStoneColor);
	MakeSolid(BlackStoneMID, BlackStoneColor);
	MakeSolid(BoardPillarMID, FLinearColor::FromSRGBColor(FColor(54, 22, 24)));

	auto MakeEmit = [this](TObjectPtr<UMaterialInstanceDynamic>& OutMID, const FLinearColor& Col, float Strength)
	{
		if (!OutMID && EmissiveBaseMat)
		{
			OutMID = UMaterialInstanceDynamic::Create(EmissiveBaseMat, this);
		}
		if (OutMID)
		{
			OutMID->SetVectorParameterValue(TEXT("EmissiveColor"), Col);
			OutMID->SetScalarParameterValue(TEXT("EmissiveStrength"), Strength);
		}
	};

	MakeEmit(GoldGlowMat,    FLinearColor(0.98f, 0.68f, 0.12f, 1.0f), 3.60f);
	MakeEmit(CyanGlowMat,    FLinearColor(0.12f, 0.72f, 1.00f, 1.0f), 3.80f);
	MakeEmit(AmberGlowMat,   FLinearColor(1.00f, 0.44f, 0.06f, 1.0f), 4.20f);
	MakeEmit(CrimsonGlowMat, FLinearColor(0.96f, 0.14f, 0.12f, 1.0f), 4.80f);

	auto MakeGhost = [this](TObjectPtr<UMaterialInstanceDynamic>& OutMID, const FLinearColor& Col, float Strength)
	{
		UMaterialInterface* BaseMat = GlassBaseMat ? GlassBaseMat.Get() : EmissiveBaseMat.Get();
		if (!OutMID && BaseMat)
		{
			OutMID = UMaterialInstanceDynamic::Create(BaseMat, this);
		}
		if (OutMID)
		{
			if (GlassBaseMat)
			{
				OutMID->SetVectorParameterValue(TEXT("ColorA"), Col);
				OutMID->SetVectorParameterValue(TEXT("ColorB"), Col);
				OutMID->SetScalarParameterValue(TEXT("EmissiveStrength"), Strength);
			}
			else
			{
				OutMID->SetVectorParameterValue(TEXT("EmissiveColor"), Col);
				OutMID->SetScalarParameterValue(TEXT("EmissiveStrength"), Strength);
			}
		}
	};

	MakeGhost(GhostWhiteMID,  FLinearColor(0.76f, 0.92f, 1.00f, 1.0f), 1.6f);
	MakeGhost(GhostBlackMID,  FLinearColor(0.20f, 0.26f, 0.48f, 1.0f), 1.0f);
	MakeGhost(GhostPillarMID, FLinearColor(0.96f, 0.22f, 0.20f, 1.0f), 1.8f);

	UMaterialInterface* SlabMat = BoardSlabMaterialOverride ? BoardSlabMaterialOverride.Get() : Cast<UMaterialInterface>(BoardWoodMID);
	if (BoardSlabMesh && SlabMat) { BoardSlabMesh->SetMaterial(0, SlabMat); }

	for (UStaticMeshComponent* BezelPart : { BezelNorth, BezelSouth, BezelEast, BezelWest, PedestalBaseMesh, PedestalColumnMesh })
	{
		if (BezelPart && BoardBezelMID) { BezelPart->SetMaterial(0, BoardBezelMID); }
	}

	if (GridLinesISM && GridInkMID)       { GridLinesISM->SetMaterial(0, GridInkMID); }
	if (StarPointsISM && GridInkMID)      { StarPointsISM->SetMaterial(0, GridInkMID); }
	if (HoverCursorISM && GoldGlowMat)    { HoverCursorISM->SetMaterial(0, GoldGlowMat); }
	if (LibertyMarkersISM && CyanGlowMat) { LibertyMarkersISM->SetMaterial(0, CyanGlowMat); }
	if (AtariRingsISM && AmberGlowMat)    { AtariRingsISM->SetMaterial(0, AmberGlowMat); }
	if (AtariEyesISM && CrimsonGlowMat)   { AtariEyesISM->SetMaterial(0, CrimsonGlowMat); }
	if (EnemyIntentISM && CrimsonGlowMat) { EnemyIntentISM->SetMaterial(0, CrimsonGlowMat); }
	if (PillarCapsISM && CrimsonGlowMat)  { PillarCapsISM->SetMaterial(0, CrimsonGlowMat); }
	if (GhostWhiteStonesISM && GhostWhiteMID) { GhostWhiteStonesISM->SetMaterial(0, GhostWhiteMID); }
	if (GhostBlackStonesISM && GhostBlackMID) { GhostBlackStonesISM->SetMaterial(0, GhostBlackMID); }
	if (GhostPillarsISM && GhostPillarMID)    { GhostPillarsISM->SetMaterial(0, GhostPillarMID); }
	if (GhostDiffRingsISM && CyanGlowMat)     { GhostDiffRingsISM->SetMaterial(0, CyanGlowMat); }
}

void ARelicGoBoardActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RebuildGeometry();
}

void ARelicGoBoardActor::BeginPlay()
{
	Super::BeginPlay();
	RebuildGeometry();
	DiscoverOrSpawnPeripheralPillars();
	LoadPresetIndex(CurrentPresetIdx);
}

void ARelicGoBoardActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CleanupTransientVisuals();
	Super::EndPlay(EndPlayReason);
}

void ARelicGoBoardActor::CleanupTransientVisuals()
{
	for (FGhostCaptureAnim& G : GhostAnims)
	{
		if (G.MeshComp)
		{
			G.MeshComp->DestroyComponent();
		}
	}
	GhostAnims.Empty();

	for (FSpawnPulseVFX& V : SpawnVFXList)
	{
		if (V.RingMeshComp)
		{
			V.RingMeshComp->DestroyComponent();
		}
		if (V.BeamMeshComp)
		{
			V.BeamMeshComp->DestroyComponent();
		}
	}
	SpawnVFXList.Empty();

	for (FBoardShardAnim& S : BoardShards)
	{
		if (S.MeshComp)
		{
			S.MeshComp->DestroyComponent();
		}
	}
	BoardShards.Empty();

	if (SpawnFlashLight)
	{
		SpawnFlashLight->SetIntensity(0.0f);
		SpawnFlashLight->SetVisibility(false);
	}
	SpawnFlashTimer = 0.0f;
}

void ARelicGoBoardActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	PulseAccumTime += DeltaSeconds;

	if (IsPlayingAnimSteps())
	{
		AnimStepTimer += DeltaSeconds;
		const FRelicBoardAnimStep& Step = PendingAnimSteps[AnimStepIdx];
		if (AnimStepTimer >= Step.Duration)
		{
			++AnimStepIdx;
			AnimStepTimer = 0.0f;
			if (PendingAnimSteps.IsValidIndex(AnimStepIdx))
			{
				const FRelicBoardAnimStep& Next = PendingAnimSteps[AnimStepIdx];
				AnimHighlightCells = Next.HighlightCells;
				AnimHighlightQuadrant = Next.HighlightQuadrant;
				ApplyBoardSnapshotInternal(Next.BoardSnapshot, Next.EnemyPillars, true);
			}
			else
			{
				PendingAnimSteps.Empty();
				AnimStepIdx = 0;
				AnimHighlightCells.Empty();
				AnimHighlightQuadrant = -1;
				RefreshDynamicIndicators();
			}
		}
	}

	UpdateStoneAnimations(DeltaSeconds);

	if (AmberGlowMat)
	{
		const float Pulse = 0.5f + 0.5f * FMath::Sin(PulseAccumTime * 5.0f);
		AmberGlowMat->SetScalarParameterValue(TEXT("EmissiveStrength"), 2.4f + 3.4f * Pulse);
	}
	if (CrimsonGlowMat)
	{
		const float Pulse = 0.5f + 0.5f * FMath::Sin(PulseAccumTime * 5.6f + 0.8f);
		CrimsonGlowMat->SetScalarParameterValue(TEXT("EmissiveStrength"), 2.8f + 4.0f * Pulse);
	}
}

float ARelicGoBoardActor::GetCellStep() const
{
	const float SafeW = FMath::Max(40.0f, BoardWidthCm);
	return (SafeW * 0.78f) / 8.0f;
}

FVector ARelicGoBoardActor::GetBoardLocalCellPos(int32 X, int32 Y, float ExtraZ) const
{
	const float Step = GetCellStep();
	const float LocalX = (4.0f - static_cast<float>(Y)) * Step;
	const float LocalY = (static_cast<float>(X) - 4.0f) * Step;
	return FVector(LocalX, LocalY, FMath::Max(2.0f, BoardThicknessCm) + ExtraZ);
}

float ARelicGoBoardActor::GetOnBoardPillarHeightCm(int32 X, int32 Y) const
{
	const FIntPoint Pos(X, Y);
	for (const FRelicPillarState& P : DisplayedEnemyPillars)
	{
		if (P.bOnBoard && P.BoardPos == Pos)
		{
			const float Frac = (P.MaxHP > 0)
				? FMath::Clamp(static_cast<float>(P.HP) / static_cast<float>(P.MaxHP), 0.0f, 1.0f)
				: 0.0f;
			return 12.0f * FMath::Lerp(0.35f, 1.0f, Frac);
		}
	}
	return 12.0f;
}

FVector ARelicGoBoardActor::GetRestingStoneScale(ERelicGoCell CellType, int32 X, int32 Y) const
{
	const float Step = GetCellStep();
	if (CellType == ERelicGoCell::EnemyPillar)
	{
		const float Side = (Step * 0.62f) / 100.0f;
		const float HeightCm = (X >= 0 && Y >= 0) ? GetOnBoardPillarHeightCm(X, Y) : 12.0f;
		return FVector(Side, Side, HeightCm / 100.0f);
	}
	const float Diam = (Step * 0.82f) / 100.0f;
	return FVector(Diam, Diam, Diam * 0.42f);
}

void ARelicGoBoardActor::ApplyStoneAppearance(UStaticMeshComponent* Comp, ERelicGoCell CellType) const
{
	if (!Comp) { return; }

	if (CellType == ERelicGoCell::EnemyPillar)
	{
		UStaticMesh* Mesh = BoardPillarMeshOverride ? BoardPillarMeshOverride.Get() : CubeMesh.Get();
		UMaterialInterface* Mat = BoardPillarMaterialOverride
			? BoardPillarMaterialOverride.Get()
			: (BoardPillarMID ? Cast<UMaterialInterface>(BoardPillarMID) : SolidPBRBaseMat.Get());
		if (Mesh) { Comp->SetStaticMesh(Mesh); }
		if (Mat) { Comp->SetMaterial(0, Mat); }
	}
	else if (CellType == ERelicGoCell::White)
	{
		UStaticMesh* Mesh = WhiteStoneMeshOverride ? WhiteStoneMeshOverride.Get() : SphereMesh.Get();
		UMaterialInterface* Mat = WhiteStoneMaterialOverride
			? WhiteStoneMaterialOverride.Get()
			: (WhiteStoneMID ? Cast<UMaterialInterface>(WhiteStoneMID) : SolidPBRBaseMat.Get());
		if (Mesh) { Comp->SetStaticMesh(Mesh); }
		if (Mat) { Comp->SetMaterial(0, Mat); }
	}
	else if (CellType == ERelicGoCell::Black)
	{
		UStaticMesh* Mesh = BlackStoneMeshOverride ? BlackStoneMeshOverride.Get() : SphereMesh.Get();
		UMaterialInterface* Mat = BlackStoneMaterialOverride
			? BlackStoneMaterialOverride.Get()
			: (BlackStoneMID ? Cast<UMaterialInterface>(BlackStoneMID) : SolidPBRBaseMat.Get());
		if (Mesh) { Comp->SetStaticMesh(Mesh); }
		if (Mat) { Comp->SetMaterial(0, Mat); }
	}
}

UStaticMeshComponent* ARelicGoBoardActor::GetOrCreateStoneSlot(int32 Index)
{
	if (!StonePool.IsValidIndex(Index)) { return nullptr; }
	if (StonePool[Index]) { return StonePool[Index]; }

	const FName CompName(*FString::Printf(TEXT("GoStone_%02d"), Index));
	UStaticMeshComponent* NewComp = NewObject<UStaticMeshComponent>(this, CompName);
	NewComp->SetupAttachment(BoardPivot);
	NewComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NewComp->SetCollisionResponseToAllChannels(ECR_Ignore);
	NewComp->SetGenerateOverlapEvents(false);
	NewComp->SetCastShadow(true);
	NewComp->SetVisibility(false);
	NewComp->RegisterComponent();
	StonePool[Index] = NewComp;
	return NewComp;
}

void ARelicGoBoardActor::RebuildGeometry()
{
	EnsureDynamicMaterials();

	const float W = FMath::Max(40.0f, BoardWidthCm);
	const float Thick = FMath::Max(2.0f, BoardThicknessCm);
	const float Step = GetCellStep();
	const float GridSpan = Step * 8.0f;
	const float PivotZ = bShowPedestalTable ? FMath::Max(40.0f, PedestalHeightCm) : 0.0f;

	if (BoardPivot)
	{
		BoardPivot->SetRelativeLocation(FVector(0.0f, 0.0f, PivotZ));
	}

	if (PedestalBaseMesh && PedestalColumnMesh)
	{
		PedestalBaseMesh->SetVisibility(bShowPedestalTable);
		PedestalColumnMesh->SetVisibility(bShowPedestalTable);
		PedestalBaseMesh->SetCollisionEnabled(bShowPedestalTable ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		PedestalColumnMesh->SetCollisionEnabled(bShowPedestalTable ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		if (bShowPedestalTable)
		{
			const float BaseH = 6.0f;
			const float ColH = FMath::Max(10.0f, PivotZ - BaseH);
			PedestalBaseMesh->SetRelativeLocation(FVector(0.0f, 0.0f, BaseH * 0.5f));
			PedestalBaseMesh->SetRelativeScale3D(FVector((W * 0.72f) / 100.0f, (W * 0.72f) / 100.0f, BaseH / 100.0f));
			PedestalColumnMesh->SetRelativeLocation(FVector(0.0f, 0.0f, BaseH + ColH * 0.5f));
			PedestalColumnMesh->SetRelativeScale3D(FVector((W * 0.34f) / 100.0f, (W * 0.34f) / 100.0f, ColH / 100.0f));
		}
	}

	if (BoardSlabMesh)
	{
		UStaticMesh* SlabMesh = BoardSlabMeshOverride ? BoardSlabMeshOverride.Get() : CubeMesh.Get();
		if (SlabMesh) { BoardSlabMesh->SetStaticMesh(SlabMesh); }
		BoardSlabMesh->SetRelativeLocation(FVector(0.0f, 0.0f, Thick * 0.5f));
		BoardSlabMesh->SetRelativeScale3D(FVector(W / 100.0f, W / 100.0f, Thick / 100.0f));
	}

	constexpr float RimW = 2.6f;
	const float RimH = Thick + 0.9f;
	const float HalfSlab = W * 0.5f;
	if (BezelNorth)
	{
		BezelNorth->SetRelativeLocation(FVector(HalfSlab + RimW * 0.5f, 0.0f, RimH * 0.5f));
		BezelNorth->SetRelativeScale3D(FVector(RimW / 100.0f, (W + RimW * 2.0f) / 100.0f, RimH / 100.0f));
	}
	if (BezelSouth)
	{
		BezelSouth->SetRelativeLocation(FVector(-HalfSlab - RimW * 0.5f, 0.0f, RimH * 0.5f));
		BezelSouth->SetRelativeScale3D(FVector(RimW / 100.0f, (W + RimW * 2.0f) / 100.0f, RimH / 100.0f));
	}
	if (BezelEast)
	{
		BezelEast->SetRelativeLocation(FVector(0.0f, HalfSlab + RimW * 0.5f, RimH * 0.5f));
		BezelEast->SetRelativeScale3D(FVector(W / 100.0f, RimW / 100.0f, RimH / 100.0f));
	}
	if (BezelWest)
	{
		BezelWest->SetRelativeLocation(FVector(0.0f, -HalfSlab - RimW * 0.5f, RimH * 0.5f));
		BezelWest->SetRelativeScale3D(FVector(W / 100.0f, RimW / 100.0f, RimH / 100.0f));
	}

	if (BoardHitBox)
	{
		BoardHitBox->SetRelativeLocation(FVector(0.0f, 0.0f, Thick + 0.6f));
		BoardHitBox->SetBoxExtent(FVector(HalfSlab, HalfSlab, 1.4f));
	}

	// 保持棋盘纯棕色整体质感：清空任何象限贴片与中轴异色线
	if (QuadrantPlatesISM)
	{
		QuadrantPlatesISM->ClearInstances();
		QuadrantPlatesISM->SetVisibility(false);
	}
	if (AxisLinesISM)
	{
		AxisLinesISM->ClearInstances();
		AxisLinesISM->SetVisibility(false);
	}

	// 统一深墨色 9×9 网格线
	if (GridLinesISM)
	{
		GridLinesISM->ClearInstances();
		const float LineW = 0.24f;
		const float LineH = 0.14f;
		const float Z = Thick + 0.07f;
		for (int32 i = 0; i < 9; ++i)
		{
			const float Offset = (static_cast<float>(i) - 4.0f) * Step;
			GridLinesISM->AddInstance(FTransform(
				FRotator::ZeroRotator,
				FVector(0.0f, Offset, Z),
				FVector(GridSpan / 100.0f, LineW / 100.0f, LineH / 100.0f)));
			GridLinesISM->AddInstance(FTransform(
				FRotator::ZeroRotator,
				FVector(-Offset, 0.0f, Z),
				FVector(LineW / 100.0f, GridSpan / 100.0f, LineH / 100.0f)));
		}
	}

	// 星位与天元深墨圆点
	if (StarPointsISM)
	{
		StarPointsISM->ClearInstances();
		const FIntPoint Stars[5] = { {2,2}, {6,2}, {2,6}, {6,6}, {4,4} };
		for (const FIntPoint& P : Stars)
		{
			const bool bTengen = (P.X == 4 && P.Y == 4);
			const float Diam = bTengen ? 1.45f : 1.05f;
			StarPointsISM->AddInstance(FTransform(
				FRotator::ZeroRotator,
				GetBoardLocalCellPos(P.X, P.Y, 0.11f),
				FVector(Diam / 100.0f, Diam / 100.0f, 0.14f / 100.0f)));
		}
	}

	if (FocusCamera)
	{
		const FVector CamPos = FVector(0.0f, 0.0f, Thick) + FocusCameraOffset;
		const FVector LookTarget = FVector(0.0f, 0.0f, Thick) + FocusCameraLookAtOffset;
		FocusCamera->SetFieldOfView(FocusCameraFOV);
		FocusCamera->SetRelativeLocation(CamPos);
		FocusCamera->SetRelativeRotation((LookTarget - CamPos).Rotation());
	}

	if (TableLight)
	{
		TableLight->SetVisibility(bEnableTableLight);
		TableLight->SetIntensity(bEnableTableLight ? TableLightIntensity : 0.0f);
		TableLight->SetRelativeLocation(FVector(-12.0f, 0.0f, Thick + 95.0f));
		TableLight->SetRelativeRotation(FRotator(-82.0f, 0.0f, 0.0f));
		TableLight->SetSourceWidth(W * 0.75f);
		TableLight->SetSourceHeight(W * 0.75f);
	}

	if (RimReadoutText)
	{
		RimReadoutText->SetRelativeLocation(FVector(-HalfSlab - RimW * 0.5f, 0.0f, RimH + 0.25f));
		RimReadoutText->SetRelativeRotation(FRotator(72.0f, 180.0f, 0.0f));
	}

	RefreshDynamicIndicators();
}

bool ARelicGoBoardActor::IsInteractionCandidate(const FVector& ViewLocation, const FVector& ViewForward, float& OutDistanceSq) const
{
	const FVector BoardCenter = BoardPivot ? BoardPivot->GetComponentLocation() : GetActorLocation();
	OutDistanceSq = FVector::DistSquared(ViewLocation, BoardCenter);
	const float Radius = FMath::Max(60.0f, InteractionRadius);
	if (OutDistanceSq > FMath::Square(Radius))
	{
		return false;
	}
	if (OutDistanceSq <= FMath::Square(FMath::Max(0.0f, CloseRangeOverride)))
	{
		return true;
	}

	FVector ToBoard2D = BoardCenter - ViewLocation;
	ToBoard2D.Z = 0.0f;
	FVector View2D = ViewForward;
	View2D.Z = 0.0f;
	if (!ToBoard2D.Normalize() || !View2D.Normalize())
	{
		return true;
	}
	return FVector::DotProduct(View2D, ToBoard2D) >= MinViewDot;
}

void ARelicGoBoardActor::SetFocused(bool bInFocused, AHallPlayerController* InController)
{
	bFocused = bInFocused;
	FocusedController = InController;
	if (!bFocused)
	{
		ClearCursorHover();
	}
}

void ARelicGoBoardActor::SetHUDTargetingState(ERelicTargetMode Mode, const TSet<int32>& ValidCellIndices, bool bCanClick)
{
	bHUDControlled = true;
	HUDTargetMode = Mode;
	HUDValidCellIndices = ValidCellIndices;
	bHUDCanClick = bCanClick;
	RefreshDynamicIndicators();
	UpdateRimReadout();
}

void ARelicGoBoardActor::ClearHUDTargetingState()
{
	bHUDControlled = false;
	HUDTargetMode = ERelicTargetMode::None;
	HUDValidCellIndices.Empty();
	bHUDCanClick = false;
	AnimHighlightCells.Empty();
	AnimHighlightQuadrant = -1;
	EnemyIntentCell = FIntPoint(-1, -1);
	EnemyIntentQuadrant = -1;
	On3DCellClicked.Unbind();
	On3DQuadrantClicked.Unbind();
	On3DSkipAnim.Unbind();
	SetGhostBoardPreview(nullptr);
	RefreshDynamicIndicators();
	UpdateRimReadout();
}

void ARelicGoBoardActor::SyncFromBoardSnapshot(
	const FRelicGoBoardSnapshot& InSnapshot,
	const TArray<FRelicPillarState>& InEnemyPillars,
	bool bAnimateDiff,
	const TArray<FIntPoint>* InAnimHighlightCells,
	int32 InAnimHighlightQuadrant)
{
	PendingAnimSteps.Empty();
	AnimStepIdx = 0;
	AnimStepTimer = 0.0f;
	AnimHighlightCells = InAnimHighlightCells ? *InAnimHighlightCells : TArray<FIntPoint>();
	AnimHighlightQuadrant = InAnimHighlightQuadrant;
	ApplyBoardSnapshotInternal(InSnapshot, InEnemyPillars, bAnimateDiff);
}

void ARelicGoBoardActor::PlayAnimSteps(const TArray<FRelicBoardAnimStep>& Steps)
{
	if (Steps.Num() == 0) { return; }
	PendingAnimSteps = Steps;
	AnimStepIdx = 0;
	AnimStepTimer = 0.0f;
	AnimHighlightCells = PendingAnimSteps[0].HighlightCells;
	AnimHighlightQuadrant = PendingAnimSteps[0].HighlightQuadrant;
	ApplyBoardSnapshotInternal(PendingAnimSteps[0].BoardSnapshot, PendingAnimSteps[0].EnemyPillars, true);
}

void ARelicGoBoardActor::SkipAnimSteps()
{
	if (!IsPlayingAnimSteps()) { return; }
	const FRelicBoardAnimStep Last = PendingAnimSteps.Last();
	PendingAnimSteps.Empty();
	AnimStepIdx = 0;
	AnimStepTimer = 0.0f;
	AnimHighlightCells.Empty();
	AnimHighlightQuadrant = -1;
	ApplyBoardSnapshotInternal(Last.BoardSnapshot, Last.EnemyPillars, false);
}

void ARelicGoBoardActor::SetEnemyIntentPreview(FIntPoint Cell, int32 Quadrant)
{
	EnemyIntentCell = Cell;
	EnemyIntentQuadrant = Quadrant;
	RefreshDynamicIndicators();
}

void ARelicGoBoardActor::ClearEnemyIntentPreview()
{
	EnemyIntentCell = FIntPoint(-1, -1);
	EnemyIntentQuadrant = -1;
	RefreshDynamicIndicators();
}

void ARelicGoBoardActor::SetGhostBoardPreview(const FRelicGoBoardSnapshot* InPrePlaySnapshot, const FRelicGoBoardSnapshot* InPostPlaySnapshot)
{
	EnsureDynamicMaterials();

	if (GhostWhiteStonesISM) { GhostWhiteStonesISM->ClearInstances(); }
	if (GhostBlackStonesISM) { GhostBlackStonesISM->ClearInstances(); }
	if (GhostPillarsISM)     { GhostPillarsISM->ClearInstances(); }
	if (GhostDiffRingsISM)   { GhostDiffRingsISM->ClearInstances(); }
	GhostDiffCells.Empty();

	if (!InPrePlaySnapshot)
	{
		if (bGhostPreviewActive)
		{
			bGhostPreviewActive = false;
			for (int32 i = 0; i < StonePool.Num(); ++i)
			{
				if (StonePool[i])
				{
					const bool bShouldShow = DisplayedSnapshot.Cells.IsValidIndex(i) && (DisplayedSnapshot.Cells[i] != ERelicGoCell::Empty);
					StonePool[i]->SetVisibility(bShouldShow);
				}
			}
			RefreshDynamicIndicators();
		}
		return;
	}

	bGhostPreviewActive = true;
	GhostPreviewSnapshot = *InPrePlaySnapshot;

	for (UStaticMeshComponent* Comp : StonePool)
	{
		if (Comp)
		{
			Comp->SetVisibility(false);
		}
	}

	const float Step = GetCellStep();
	for (int32 Y = 0; Y < 9; ++Y)
	{
		for (int32 X = 0; X < 9; ++X)
		{
			const int32 Idx = FRelicGoBoard::ToIndex(X, Y);
			const ERelicGoCell PreC = InPrePlaySnapshot->Cells.IsValidIndex(Idx) ? InPrePlaySnapshot->Cells[Idx] : ERelicGoCell::Empty;
			const ERelicGoCell PostC = (InPostPlaySnapshot && InPostPlaySnapshot->Cells.IsValidIndex(Idx))
				? InPostPlaySnapshot->Cells[Idx]
				: PreC;

			if (InPostPlaySnapshot && PreC != PostC)
			{
				GhostDiffCells.Add(FIntPoint(X, Y));
				if (GhostDiffRingsISM)
				{
					AddRingBarInstances(GhostDiffRingsISM, GetBoardLocalCellPos(X, Y, 0.36f), Step * 0.48f, 0.48f, 0.34f);
				}
			}

			if (PreC == ERelicGoCell::Empty)
			{
				continue;
			}

			const FVector Scale = GetRestingStoneScale(PreC, X, Y);
			const float CenterZOffset = (PreC == ERelicGoCell::EnemyPillar)
				? (Scale.Z * 50.0f)
				: (Step * 0.82f * 0.42f * 0.5f);
			const FTransform InstanceTM(FRotator::ZeroRotator, GetBoardLocalCellPos(X, Y, CenterZOffset), Scale);

			if (PreC == ERelicGoCell::White && GhostWhiteStonesISM)
			{
				GhostWhiteStonesISM->AddInstance(InstanceTM);
			}
			else if (PreC == ERelicGoCell::Black && GhostBlackStonesISM)
			{
				GhostBlackStonesISM->AddInstance(InstanceTM);
			}
			else if (PreC == ERelicGoCell::EnemyPillar && GhostPillarsISM)
			{
				GhostPillarsISM->AddInstance(InstanceTM);
			}
		}
	}

	RefreshDynamicIndicators();
}

void ARelicGoBoardActor::DiscoverOrSpawnPeripheralPillars()
{
	if (bPillarsDiscovered || IsTemplate())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	bPillarsDiscovered = true;

	TArray<ARelicPillarActor*> UnassignedPlayer;
	TArray<ARelicPillarActor*> UnassignedEnemy;

	for (TActorIterator<ARelicPillarActor> It(World); It; ++It)
	{
		ARelicPillarActor* Pillar = *It;
		if (!Pillar || Pillar->TableId != TableId) { continue; }
		const int32 Slot = FMath::Clamp(Pillar->PillarSlotIndex, 0, 2);
		if (Pillar->OwnerTeam == ERelicGoTeam::Player)
		{
			if (!PlayerPillarActors[Slot].IsValid())
			{
				PlayerPillarActors[Slot] = Pillar;
			}
			else
			{
				UnassignedPlayer.Add(Pillar);
			}
		}
		else if (Pillar->OwnerTeam == ERelicGoTeam::Enemy)
		{
			if (!EnemyPillarActors[Slot].IsValid())
			{
				EnemyPillarActors[Slot] = Pillar;
			}
			else
			{
				UnassignedEnemy.Add(Pillar);
			}
		}
	}

	// 若用户在关卡中复制了同阵营命柱但未逐一改 PillarSlotIndex，自动顺延分配至空闲槽位
	for (ARelicPillarActor* Extra : UnassignedPlayer)
	{
		for (int32 i = 0; i < 3; ++i)
		{
			if (!PlayerPillarActors[i].IsValid())
			{
				Extra->PillarSlotIndex = i;
				PlayerPillarActors[i] = Extra;
				break;
			}
		}
	}
	for (ARelicPillarActor* Extra : UnassignedEnemy)
	{
		for (int32 i = 0; i < 3; ++i)
		{
			if (!EnemyPillarActors[i].IsValid())
			{
				Extra->PillarSlotIndex = i;
				EnemyPillarActors[i] = Extra;
				break;
			}
		}
	}

	if (!bAutoSpawnMissingPillars || !BoardPivot)
	{
		return;
	}

	const FTransform PivotXform = BoardPivot->GetComponentTransform();
	auto SpawnDefaultSlot = [this, World, &PivotXform](ERelicGoTeam Team, int32 SlotIdx, const FVector& LocalOffset) -> ARelicPillarActor*
	{
		FVector WorldPos = PivotXform.TransformPosition(LocalOffset);
		FHitResult Hit;
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RelicPillarPlace), false, this);
		if (World->LineTraceSingleByChannel(Hit, WorldPos + FVector(0.0f, 0.0f, 20.0f), WorldPos - FVector(0.0f, 0.0f, 24.0f), ECC_WorldStatic, QueryParams))
		{
			WorldPos.Z = Hit.ImpactPoint.Z;
		}

		const FTransform SpawnTM(GetActorRotation(), WorldPos);
		if (ARelicPillarActor* Spawned = World->SpawnActorDeferred<ARelicPillarActor>(
			ARelicPillarActor::StaticClass(), SpawnTM, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Spawned->TableId = TableId;
			Spawned->OwnerTeam = Team;
			Spawned->PillarSlotIndex = SlotIdx;
			Spawned->FinishSpawning(SpawnTM);
			return Spawned;
		}
		return nullptr;
	};

	for (int32 i = 0; i < 3; ++i)
	{
		if (!PlayerPillarActors[i].IsValid())
		{
			PlayerPillarActors[i] = SpawnDefaultSlot(ERelicGoTeam::Player, i, FVector(-8.0f - i * 16.0f, -54.0f, 0.0f));
		}
		if (!EnemyPillarActors[i].IsValid())
		{
			EnemyPillarActors[i] = SpawnDefaultSlot(ERelicGoTeam::Enemy, i, FVector(36.0f - i * 16.0f, 54.0f, 0.0f));
		}
	}
}

void ARelicGoBoardActor::SyncPillarActors(
	const TArray<FRelicPillarState>& PlayerPillars,
	const TArray<FRelicPillarState>& EnemyPillars,
	bool bAnimateHit)
{
	DiscoverOrSpawnPeripheralPillars();

	for (int32 i = 0; i < 3; ++i)
	{
		if (ARelicPillarActor* PActor = PlayerPillarActors[i].Get())
		{
			const FRelicPillarState State = PlayerPillars.IsValidIndex(i)
				? PlayerPillars[i]
				: FRelicPillarState{ i, 1, 1, false, FIntPoint(-1, -1) };
			PActor->ApplyPillarState(State, bAnimateHit);
		}
	}

	// 敌方有盘内柱时（第 2/3 关共 4~5 根），优先把 3 根外围柱（!bOnBoard）映射到 3 根外围 Cube Actor
	TArray<FRelicPillarState> OuterEnemyStates;
	if (EnemyPillars.Num() > 3)
	{
		for (const FRelicPillarState& S : EnemyPillars)
		{
			if (!S.bOnBoard)
			{
				OuterEnemyStates.Add(S);
			}
		}
	}
	const TArray<FRelicPillarState>& SourceEnemy = (OuterEnemyStates.Num() > 0) ? OuterEnemyStates : EnemyPillars;

	for (int32 i = 0; i < 3; ++i)
	{
		if (ARelicPillarActor* EActor = EnemyPillarActors[i].Get())
		{
			const FRelicPillarState State = SourceEnemy.IsValidIndex(i)
				? SourceEnemy[i]
				: FRelicPillarState{ i, 0, 1, true, FIntPoint(-1, -1) };
			EActor->ApplyPillarState(State, bAnimateHit);
		}
	}
}

int32 ARelicGoBoardActor::GetBoundPillarCount() const
{
	int32 Count = 0;
	for (int32 i = 0; i < 3; ++i)
	{
		if (PlayerPillarActors[i].IsValid()) { ++Count; }
		if (EnemyPillarActors[i].IsValid()) { ++Count; }
	}
	return Count;
}

void ARelicGoBoardActor::ApplyBoardSnapshotInternal(
	const FRelicGoBoardSnapshot& NewSnap,
	const TArray<FRelicPillarState>& NewEnemyPillars,
	bool bAnimateDiff,
	const TMap<int32, FIntPoint>* SlideFromMap)
{
	EnsureDynamicMaterials();

	if (bGhostPreviewActive)
	{
		bGhostPreviewActive = false;
		if (GhostWhiteStonesISM) { GhostWhiteStonesISM->ClearInstances(); }
		if (GhostBlackStonesISM) { GhostBlackStonesISM->ClearInstances(); }
		if (GhostPillarsISM)     { GhostPillarsISM->ClearInstances(); }
		if (GhostDiffRingsISM)   { GhostDiffRingsISM->ClearInstances(); }
		GhostDiffCells.Empty();
	}

	const FRelicGoBoardSnapshot OldSnap = DisplayedSnapshot;
	DisplayedSnapshot = NewSnap;
	DisplayedEnemyPillars = NewEnemyPillars;

	for (int32 Y = 0; Y < 9; ++Y)
	{
		for (int32 X = 0; X < 9; ++X)
		{
			const int32 Idx = FRelicGoBoard::ToIndex(X, Y);
			const ERelicGoCell OldC = OldSnap.Cells.IsValidIndex(Idx) ? OldSnap.Cells[Idx] : ERelicGoCell::Empty;
			const ERelicGoCell NewC = NewSnap.Cells.IsValidIndex(Idx) ? NewSnap.Cells[Idx] : ERelicGoCell::Empty;

			const float TargetZOffset = (NewC == ERelicGoCell::EnemyPillar)
				? (GetOnBoardPillarHeightCm(X, Y) * 0.5f)
				: (GetCellStep() * 0.82f * 0.42f * 0.5f);
			const FVector TargetPos = GetBoardLocalCellPos(X, Y, 0.0f) + FVector(0.0f, 0.0f, TargetZOffset);

			if (NewC == ERelicGoCell::Empty)
			{
				if (OldC != ERelicGoCell::Empty && bAnimateDiff && !SlideFromMap)
				{
					const FVector OldPos = GetBoardLocalCellPos(X, Y, 0.0f) + FVector(0.0f, 0.0f,
						OldC == ERelicGoCell::EnemyPillar ? 6.0f : (GetCellStep() * 0.82f * 0.42f * 0.5f));
					SpawnCaptureGhost(OldPos, OldC);
				}
				if (StonePool.IsValidIndex(Idx) && StonePool[Idx])
				{
					StonePool[Idx]->SetVisibility(false);
				}
				StoneAnims[Idx] = FStoneSlotAnim();
				continue;
			}

			UStaticMeshComponent* Comp = GetOrCreateStoneSlot(Idx);
			if (!Comp) { continue; }
			Comp->SetVisibility(true);
			const FVector RestScale = GetRestingStoneScale(NewC, X, Y);

			if (SlideFromMap && SlideFromMap->Contains(Idx))
			{
				const FIntPoint FromP = (*SlideFromMap)[Idx];
				const FVector StartPos = GetBoardLocalCellPos(FromP.X, FromP.Y, 0.0f) + FVector(0.0f, 0.0f, TargetZOffset);
				ApplyStoneAppearance(Comp, NewC);
				Comp->SetRelativeLocation(StartPos);
				Comp->SetRelativeRotation(FRotator::ZeroRotator);
				Comp->SetRelativeScale3D(RestScale);

				FStoneSlotAnim Anim;
				Anim.Type = EStoneAnimType::SlideMove;
				Anim.Elapsed = 0.0f;
				Anim.Duration = 0.28f;
				Anim.StartRelPos = StartPos;
				Anim.TargetRelPos = TargetPos;
				Anim.StartVisualCell = NewC;
				Anim.TargetVisualCell = NewC;
				StoneAnims[Idx] = Anim;
			}
			else if (bAnimateDiff && OldC == ERelicGoCell::Empty)
			{
				ApplyStoneAppearance(Comp, NewC);
				const FVector DropStart = TargetPos + FVector(0.0f, 0.0f, 16.0f);
				Comp->SetRelativeLocation(DropStart);
				Comp->SetRelativeRotation(FRotator::ZeroRotator);
				Comp->SetRelativeScale3D(RestScale);

				FStoneSlotAnim Anim;
				Anim.Type = EStoneAnimType::DropIn;
				Anim.Elapsed = 0.0f;
				Anim.Duration = 0.24f;
				Anim.StartRelPos = DropStart;
				Anim.TargetRelPos = TargetPos;
				Anim.StartVisualCell = NewC;
				Anim.TargetVisualCell = NewC;
				StoneAnims[Idx] = Anim;

				SpawnStoneArrivalVFX(GetBoardLocalCellPos(X, Y, 0.0f), NewC, true, false);
			}
			else if (bAnimateDiff && FRelicGoBoard::IsRegularStone(OldC) && FRelicGoBoard::IsRegularStone(NewC) && OldC != NewC)
			{
				ApplyStoneAppearance(Comp, OldC);
				Comp->SetRelativeLocation(TargetPos);
				Comp->SetRelativeRotation(FRotator::ZeroRotator);
				Comp->SetRelativeScale3D(RestScale);

				FStoneSlotAnim Anim;
				Anim.Type = EStoneAnimType::FlipInAir;
				Anim.Elapsed = 0.0f;
				Anim.Duration = 0.32f;
				Anim.StartRelPos = TargetPos;
				Anim.TargetRelPos = TargetPos;
				Anim.StartVisualCell = OldC;
				Anim.TargetVisualCell = NewC;
				Anim.bSwappedMidFlip = false;
				StoneAnims[Idx] = Anim;

				SpawnStoneArrivalVFX(GetBoardLocalCellPos(X, Y, 0.0f), NewC, false, false);
			}
			else
			{
				ApplyStoneAppearance(Comp, NewC);
				Comp->SetRelativeLocation(TargetPos);
				Comp->SetRelativeRotation(FRotator::ZeroRotator);
				Comp->SetRelativeScale3D(RestScale);
				StoneAnims[Idx] = FStoneSlotAnim();
			}
		}
	}

	RefreshDynamicIndicators();
	UpdateRimReadout();
}

void ARelicGoBoardActor::SpawnStoneArrivalVFX(
	const FVector& CellTopRelPos,
	ERelicGoCell CellType,
	bool bWithDropBeam,
	bool bIsCaptureBurst)
{
	if (!BoardPivot || !EmissiveBaseMat || !CylinderMesh)
	{
		return;
	}

	FLinearColor VfxCol(1.0f, 0.86f, 0.50f, 1.0f);
	if (bIsCaptureBurst)
	{
		VfxCol = FLinearColor(1.0f, 0.20f, 0.14f, 1.0f);
	}
	else if (CellType == ERelicGoCell::Black)
	{
		VfxCol = FLinearColor(0.95f, 0.26f, 0.38f, 1.0f);
	}
	else if (CellType == ERelicGoCell::EnemyPillar)
	{
		VfxCol = FLinearColor(1.0f, 0.16f, 0.12f, 1.0f);
	}
	else if (!bWithDropBeam)
	{
		VfxCol = FLinearColor(0.98f, 0.68f, 0.16f, 1.0f);
	}

	const float Step = GetCellStep();
	FSpawnPulseVFX Vfx;
	Vfx.Elapsed = 0.0f;
	Vfx.Duration = bIsCaptureBurst ? 0.32f : 0.40f;
	Vfx.BeamDuration = 0.22f;
	Vfx.StartScaleXY = (Step * (bIsCaptureBurst ? 0.68f : 0.78f)) / 100.0f;
	Vfx.EndScaleXY = (Step * (bIsCaptureBurst ? 1.85f : 1.72f)) / 100.0f;
	Vfx.BeamBaseScaleXY = (Step * 0.28f) / 100.0f;
	Vfx.BeamHeightCm = 24.0f;
	Vfx.PeakStrength = bIsCaptureBurst ? 6.5f : 5.6f;
	Vfx.BaseRelPos = CellTopRelPos;

	Vfx.RingMID = UMaterialInstanceDynamic::Create(EmissiveBaseMat, this);
	if (Vfx.RingMID)
	{
		Vfx.RingMID->SetVectorParameterValue(TEXT("EmissiveColor"), VfxCol);
		Vfx.RingMID->SetScalarParameterValue(TEXT("EmissiveStrength"), Vfx.PeakStrength);
	}

	UStaticMeshComponent* RingComp = NewObject<UStaticMeshComponent>(this);
	RingComp->SetupAttachment(BoardPivot);
	RingComp->SetStaticMesh(CylinderMesh);
	if (Vfx.RingMID) { RingComp->SetMaterial(0, Vfx.RingMID); }
	RingComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RingComp->SetCollisionResponseToAllChannels(ECR_Ignore);
	RingComp->SetGenerateOverlapEvents(false);
	RingComp->SetCastShadow(false);
	RingComp->SetRelativeLocation(CellTopRelPos + FVector(0.0f, 0.0f, 0.14f));
	RingComp->SetRelativeScale3D(FVector(Vfx.StartScaleXY, Vfx.StartScaleXY, 0.24f / 100.0f));
	RingComp->RegisterComponent();
	Vfx.RingMeshComp = RingComp;

	if (bWithDropBeam)
	{
		Vfx.BeamMID = UMaterialInstanceDynamic::Create(EmissiveBaseMat, this);
		if (Vfx.BeamMID)
		{
			Vfx.BeamMID->SetVectorParameterValue(TEXT("EmissiveColor"), VfxCol);
			Vfx.BeamMID->SetScalarParameterValue(TEXT("EmissiveStrength"), Vfx.PeakStrength * 1.15f);
		}

		UStaticMeshComponent* BeamComp = NewObject<UStaticMeshComponent>(this);
		BeamComp->SetupAttachment(BoardPivot);
		BeamComp->SetStaticMesh(CylinderMesh);
		if (Vfx.BeamMID) { BeamComp->SetMaterial(0, Vfx.BeamMID); }
		BeamComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BeamComp->SetCollisionResponseToAllChannels(ECR_Ignore);
		BeamComp->SetGenerateOverlapEvents(false);
		BeamComp->SetCastShadow(false);
		BeamComp->SetRelativeLocation(CellTopRelPos + FVector(0.0f, 0.0f, Vfx.BeamHeightCm * 0.5f));
		BeamComp->SetRelativeScale3D(FVector(Vfx.BeamBaseScaleXY, Vfx.BeamBaseScaleXY, Vfx.BeamHeightCm / 100.0f));
		BeamComp->RegisterComponent();
		Vfx.BeamMeshComp = BeamComp;
	}

	SpawnVFXList.Add(Vfx);

	if (SpawnFlashLight)
	{
		SpawnFlashColor = VfxCol;
		SpawnFlashDuration = 0.24f;
		SpawnFlashTimer = SpawnFlashDuration;
		SpawnFlashLight->SetLightColor(VfxCol);
		SpawnFlashLight->SetRelativeLocation(CellTopRelPos + FVector(0.0f, 0.0f, 10.0f));
		SpawnFlashLight->SetIntensity(18.0f);
		SpawnFlashLight->SetVisibility(true);
	}
}

void ARelicGoBoardActor::SpawnCaptureGhost(const FVector& StartRelPos, ERelicGoCell OldCell)
{
	if (!BoardPivot) { return; }
	UStaticMeshComponent* GhostComp = NewObject<UStaticMeshComponent>(this);
	GhostComp->SetupAttachment(BoardPivot);
	GhostComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GhostComp->SetCollisionResponseToAllChannels(ECR_Ignore);
	GhostComp->SetGenerateOverlapEvents(false);
	GhostComp->SetCastShadow(false);
	ApplyStoneAppearance(GhostComp, OldCell);
	const FVector BaseScale = GetRestingStoneScale(OldCell);
	GhostComp->SetRelativeLocation(StartRelPos);
	GhostComp->SetRelativeScale3D(BaseScale);
	GhostComp->RegisterComponent();

	FGhostCaptureAnim G;
	G.MeshComp = GhostComp;
	G.Elapsed = 0.0f;
	G.Duration = 0.28f;
	G.StartRelPos = StartRelPos;
	G.BaseScale = BaseScale;
	GhostAnims.Add(G);

	SpawnStoneArrivalVFX(FVector(StartRelPos.X, StartRelPos.Y, FMath::Max(2.0f, BoardThicknessCm)), OldCell, false, true);

	if (OldCell == ERelicGoCell::EnemyPillar && CubeMesh)
	{
		const float Step = GetCellStep();
		constexpr int32 BurstCount = 10;
		for (int32 i = 0; i < BurstCount; ++i)
		{
			const float ShardCm = Step * (0.16f + 0.04f * (i % 3));
			const float AngleRad = FMath::DegreesToRadians(static_cast<float>(i) * 36.0f + 14.0f);
			const float SpeedXY = 38.0f + 14.0f * static_cast<float>(i % 4);
			const float SpeedZ = 85.0f + 18.0f * static_cast<float>((i * 2) % 4);
			const bool bGlow = (i >= BurstCount - 3);

			UStaticMeshComponent* SComp = NewObject<UStaticMeshComponent>(this);
			SComp->SetupAttachment(BoardPivot);
			SComp->SetStaticMesh(CubeMesh);
			UMaterialInterface* UseMat = (bGlow && CrimsonGlowMat)
				? Cast<UMaterialInterface>(CrimsonGlowMat)
				: (BoardPillarMID ? Cast<UMaterialInterface>(BoardPillarMID) : SolidPBRBaseMat.Get());
			if (UseMat) { SComp->SetMaterial(0, UseMat); }
			SComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			SComp->SetCollisionResponseToAllChannels(ECR_Ignore);
			SComp->SetGenerateOverlapEvents(false);
			SComp->SetCastShadow(false);

			const FVector ShardScale(ShardCm / 100.0f, ShardCm / 100.0f, (ShardCm * 0.8f) / 100.0f);
			const FVector StartP = FVector(StartRelPos.X, StartRelPos.Y, FMath::Max(2.0f, BoardThicknessCm) + 5.0f);
			SComp->SetRelativeLocation(StartP);
			SComp->SetRelativeScale3D(ShardScale);
			SComp->RegisterComponent();

			FBoardShardAnim BS;
			BS.MeshComp = SComp;
			BS.RelPos = StartP;
			BS.Velocity = FVector(FMath::Cos(AngleRad) * SpeedXY, FMath::Sin(AngleRad) * SpeedXY, SpeedZ);
			BS.Rot = FRotator(12.0f * i, 28.0f * i, -16.0f * i);
			BS.AngVel = FRotator(310.0f, ((i % 2 == 0) ? 1.0f : -1.0f) * 260.0f, 360.0f);
			BS.BaseScale = ShardScale;
			BS.HalfExtentZ = ShardCm * 0.4f;
			BS.Elapsed = 0.0f;
			BS.Duration = 0.85f;
			BoardShards.Add(BS);
		}
	}
}

void ARelicGoBoardActor::UpdateStoneAnimations(float DeltaSeconds)
{
	for (int32 i = 0; i < StoneAnims.Num(); ++i)
	{
		FStoneSlotAnim& A = StoneAnims[i];
		if (A.Type == EStoneAnimType::None) { continue; }
		UStaticMeshComponent* Comp = StonePool.IsValidIndex(i) ? StonePool[i] : nullptr;
		if (!Comp)
		{
			A.Type = EStoneAnimType::None;
			continue;
		}

		A.Elapsed += DeltaSeconds;
		const float Alpha = FMath::Clamp(A.Elapsed / FMath::Max(0.01f, A.Duration), 0.0f, 1.0f);

		if (A.Type == EStoneAnimType::DropIn)
		{
			const float EaseOut = 1.0f - FMath::Pow(1.0f - Alpha, 3.0f);
			const float Bounce = FMath::Sin(Alpha * PI) * (1.0f - Alpha) * 1.4f;
			Comp->SetRelativeLocation(FMath::Lerp(A.StartRelPos, A.TargetRelPos, EaseOut) + FVector(0.0f, 0.0f, Bounce));
		}
		else if (A.Type == EStoneAnimType::FlipInAir)
		{
			const float ArcZ = FMath::Sin(Alpha * PI) * 10.0f;
			Comp->SetRelativeLocation(A.TargetRelPos + FVector(0.0f, 0.0f, ArcZ));
			Comp->SetRelativeRotation(FRotator(0.0f, 0.0f, Alpha * 180.0f));
			if (!A.bSwappedMidFlip && Alpha >= 0.5f)
			{
				A.bSwappedMidFlip = true;
				ApplyStoneAppearance(Comp, A.TargetVisualCell);
			}
		}
		else if (A.Type == EStoneAnimType::SlideMove)
		{
			const float Smooth = FMath::SmoothStep(0.0f, 1.0f, Alpha);
			const float HopZ = FMath::Sin(Alpha * PI) * 2.5f;
			Comp->SetRelativeLocation(FMath::Lerp(A.StartRelPos, A.TargetRelPos, Smooth) + FVector(0.0f, 0.0f, HopZ));
		}

		if (Alpha >= 1.0f)
		{
			Comp->SetRelativeLocation(A.TargetRelPos);
			Comp->SetRelativeRotation(FRotator::ZeroRotator);
			ApplyStoneAppearance(Comp, A.TargetVisualCell);
			A.Type = EStoneAnimType::None;
		}
	}

	for (int32 i = GhostAnims.Num() - 1; i >= 0; --i)
	{
		FGhostCaptureAnim& G = GhostAnims[i];
		G.Elapsed += DeltaSeconds;
		const float Alpha = FMath::Clamp(G.Elapsed / FMath::Max(0.01f, G.Duration), 0.0f, 1.0f);
		if (G.MeshComp)
		{
			const float Ease = FMath::Pow(Alpha, 1.5f);
			G.MeshComp->SetRelativeLocation(G.StartRelPos + FVector(0.0f, 0.0f, Ease * 11.0f));
			G.MeshComp->SetRelativeScale3D(G.BaseScale * FMath::Max(0.02f, 1.0f - Ease));
		}
		if (Alpha >= 1.0f)
		{
			if (G.MeshComp) { G.MeshComp->DestroyComponent(); }
			GhostAnims.RemoveAtSwap(i);
		}
	}

	for (int32 i = SpawnVFXList.Num() - 1; i >= 0; --i)
	{
		FSpawnPulseVFX& V = SpawnVFXList[i];
		V.Elapsed += DeltaSeconds;

		const float RingAlpha = FMath::Clamp(V.Elapsed / FMath::Max(0.01f, V.Duration), 0.0f, 1.0f);
		if (V.RingMeshComp)
		{
			const float EaseOut = 1.0f - FMath::Pow(1.0f - RingAlpha, 2.5f);
			const float XY = FMath::Lerp(V.StartScaleXY, V.EndScaleXY, EaseOut);
			const float HeightScaleZ = FMath::Lerp(0.28f, 0.04f, RingAlpha) / 100.0f;
			V.RingMeshComp->SetRelativeScale3D(FVector(XY, XY, HeightScaleZ));
		}
		if (V.RingMID)
		{
			V.RingMID->SetScalarParameterValue(TEXT("EmissiveStrength"), V.PeakStrength * FMath::Pow(1.0f - RingAlpha, 1.6f));
		}

		if (V.BeamMeshComp)
		{
			const float BeamAlpha = FMath::Clamp(V.Elapsed / FMath::Max(0.01f, V.BeamDuration), 0.0f, 1.0f);
			if (BeamAlpha >= 1.0f)
			{
				V.BeamMeshComp->DestroyComponent();
				V.BeamMeshComp = nullptr;
			}
			else
			{
				const float XY = FMath::Max(0.002f, V.BeamBaseScaleXY * (1.0f - BeamAlpha));
				const float CurH = V.BeamHeightCm * FMath::Lerp(1.0f, 0.25f, BeamAlpha);
				V.BeamMeshComp->SetRelativeLocation(V.BaseRelPos + FVector(0.0f, 0.0f, CurH * 0.5f));
				V.BeamMeshComp->SetRelativeScale3D(FVector(XY, XY, CurH / 100.0f));
				if (V.BeamMID)
				{
					V.BeamMID->SetScalarParameterValue(TEXT("EmissiveStrength"), (V.PeakStrength * 1.15f) * (1.0f - BeamAlpha));
				}
			}
		}

		if (RingAlpha >= 1.0f)
		{
			if (V.RingMeshComp) { V.RingMeshComp->DestroyComponent(); }
			if (V.BeamMeshComp) { V.BeamMeshComp->DestroyComponent(); }
			SpawnVFXList.RemoveAtSwap(i);
		}
	}

	if (SpawnFlashLight && SpawnFlashTimer > 0.0f)
	{
		SpawnFlashTimer = FMath::Max(0.0f, SpawnFlashTimer - DeltaSeconds);
		const float Alpha = (SpawnFlashDuration > 0.001f) ? (SpawnFlashTimer / SpawnFlashDuration) : 0.0f;
		SpawnFlashLight->SetIntensity(18.0f * Alpha * Alpha);
		if (SpawnFlashTimer <= 0.0f)
		{
			SpawnFlashLight->SetVisibility(false);
		}
	}

	const float SurfaceZ = FMath::Max(2.0f, BoardThicknessCm);
	for (int32 i = BoardShards.Num() - 1; i >= 0; --i)
	{
		FBoardShardAnim& S = BoardShards[i];
		S.Elapsed += DeltaSeconds;
		const float Alpha = FMath::Clamp(S.Elapsed / FMath::Max(0.01f, S.Duration), 0.0f, 1.0f);

		S.Velocity.Z -= 560.0f * DeltaSeconds;
		S.RelPos += S.Velocity * DeltaSeconds;
		S.Rot += S.AngVel * DeltaSeconds;

		const float MinZ = SurfaceZ + S.HalfExtentZ;
		if (S.RelPos.Z < MinZ)
		{
			S.RelPos.Z = MinZ;
			if (S.Velocity.Z < 0.0f)
			{
				S.Velocity.Z = -S.Velocity.Z * 0.35f;
				S.Velocity.X *= 0.65f;
				S.Velocity.Y *= 0.65f;
			}
		}

		if (S.MeshComp)
		{
			S.MeshComp->SetRelativeLocation(S.RelPos);
			S.MeshComp->SetRelativeRotation(S.Rot);
			const float FadeScale = (Alpha > 0.65f)
				? FMath::Max(0.02f, 1.0f - (Alpha - 0.65f) / 0.35f)
				: 1.0f;
			S.MeshComp->SetRelativeScale3D(S.BaseScale * FadeScale);
		}

		if (Alpha >= 1.0f)
		{
			if (S.MeshComp) { S.MeshComp->DestroyComponent(); }
			BoardShards.RemoveAtSwap(i);
		}
	}
}

void ARelicGoBoardActor::RefreshDynamicIndicators()
{
	EnsureDynamicMaterials();
	const float Step = GetCellStep();
	const FRelicGoBoardSnapshot& ActiveSnap = bGhostPreviewActive ? GhostPreviewSnapshot : DisplayedSnapshot;

	if (PillarCapsISM)
	{
		PillarCapsISM->ClearInstances();
		if (!bGhostPreviewActive)
		{
			for (int32 Y = 0; Y < 9; ++Y)
			{
				for (int32 X = 0; X < 9; ++X)
				{
					const int32 Idx = FRelicGoBoard::ToIndex(X, Y);
					if (DisplayedSnapshot.Cells.IsValidIndex(Idx) && DisplayedSnapshot.Cells[Idx] == ERelicGoCell::EnemyPillar)
					{
						const float Side = (Step * 0.46f) / 100.0f;
						const float PillarH = GetOnBoardPillarHeightCm(X, Y);
						PillarCapsISM->AddInstance(FTransform(
							FRotator::ZeroRotator,
							GetBoardLocalCellPos(X, Y, PillarH + 0.15f),
							FVector(Side, Side, 0.4f / 100.0f)));
					}
				}
			}
		}
	}

	if (AtariRingsISM)
	{
		AtariRingsISM->ClearInstances();
		for (int32 Y = 0; Y < 9; ++Y)
		{
			for (int32 X = 0; X < 9; ++X)
			{
				const int32 Idx = FRelicGoBoard::ToIndex(X, Y);
				if (ActiveSnap.Cells.IsValidIndex(Idx)
					&& ActiveSnap.Cells[Idx] != ERelicGoCell::Empty
					&& ActiveSnap.CellLiberties.IsValidIndex(Idx)
					&& ActiveSnap.CellLiberties[Idx] == 1)
				{
					AddRingBarInstances(
						AtariRingsISM,
						GetBoardLocalCellPos(X, Y, 0.28f),
						Step * 0.44f,
						0.42f,
						0.28f);
				}
			}
		}
	}

	if (AtariEyesISM)
	{
		AtariEyesISM->ClearInstances();
		for (const FIntPoint& Eye : ActiveSnap.AtariEyes)
		{
			if (!FRelicGoBoard::IsInBounds(Eye)) { continue; }
			const float Sz = (Step * 0.34f) / 100.0f;
			AtariEyesISM->AddInstance(FTransform(
				FRotator(0.0f, 45.0f, 0.0f),
				GetBoardLocalCellPos(Eye.X, Eye.Y, 0.32f),
				FVector(Sz, Sz, 0.28f / 100.0f)));
		}
	}

	if (HoverCursorISM)
	{
		HoverCursorISM->ClearInstances();
		if (bHUDControlled)
		{
			if (bHUDCanClick && HUDTargetMode == ERelicTargetMode::Quadrant && HoveredQuadrant >= 0 && HoveredQuadrant <= 3)
			{
				int32 MinX = 0, MinY = 0;
				FRelicGoBoard::GetQuadrantBounds(HoveredQuadrant, MinX, MinY);
				const FVector Center = (GetBoardLocalCellPos(MinX, MinY, 0.36f) + GetBoardLocalCellPos(MinX + 3, MinY + 3, 0.36f)) * 0.5f;
				AddRingBarInstances(HoverCursorISM, Center, Step * 1.92f, 0.62f, 0.38f);
			}
			else if (bHUDCanClick && HUDTargetMode == ERelicTargetMode::Cell && FRelicGoBoard::IsInBounds(HoveredCell))
			{
				const int32 HIdx = FRelicGoBoard::ToIndex(HoveredCell.X, HoveredCell.Y);
				if (HUDValidCellIndices.Contains(HIdx))
				{
					AddRingBarInstances(
						HoverCursorISM,
						GetBoardLocalCellPos(HoveredCell.X, HoveredCell.Y, 0.36f),
						Step * 0.47f,
						0.48f,
						0.34f);
				}
			}
			if (AnimHighlightQuadrant >= 0 && AnimHighlightQuadrant <= 3)
			{
				int32 MinX = 0, MinY = 0;
				FRelicGoBoard::GetQuadrantBounds(AnimHighlightQuadrant, MinX, MinY);
				const FVector Center = (GetBoardLocalCellPos(MinX, MinY, 0.40f) + GetBoardLocalCellPos(MinX + 3, MinY + 3, 0.40f)) * 0.5f;
				AddRingBarInstances(HoverCursorISM, Center, Step * 1.90f, 0.56f, 0.36f);
			}
		}
		else if (FRelicGoBoard::IsInBounds(HoveredCell))
		{
			AddRingBarInstances(
				HoverCursorISM,
				GetBoardLocalCellPos(HoveredCell.X, HoveredCell.Y, 0.36f),
				Step * 0.47f,
				0.48f,
				0.34f);
		}
	}

	if (LibertyMarkersISM)
	{
		LibertyMarkersISM->ClearInstances();
		for (const FIntPoint& AP : AnimHighlightCells)
		{
			if (!FRelicGoBoard::IsInBounds(AP)) { continue; }
			AddRingBarInstances(
				LibertyMarkersISM,
				GetBoardLocalCellPos(AP.X, AP.Y, 0.38f),
				Step * 0.48f,
				0.46f,
				0.32f);
		}
		if (FRelicGoBoard::IsInBounds(HoveredCell))
		{
			const int32 HIdx = FRelicGoBoard::ToIndex(HoveredCell.X, HoveredCell.Y);
			if (ActiveSnap.Cells.IsValidIndex(HIdx) && ActiveSnap.Cells[HIdx] != ERelicGoCell::Empty)
			{
				TArray<FIntPoint> GroupCells, Liberties;
				GatherSnapshotGroup(ActiveSnap, HoveredCell, GroupCells, Liberties);
				for (const FIntPoint& GP : GroupCells)
				{
					AddRingBarInstances(
						LibertyMarkersISM,
						GetBoardLocalCellPos(GP.X, GP.Y, 0.30f),
						Step * 0.42f,
						0.32f,
						0.24f);
				}
				for (const FIntPoint& LP : Liberties)
				{
					const float Sz = (Step * 0.24f) / 100.0f;
					LibertyMarkersISM->AddInstance(FTransform(
						FRotator::ZeroRotator,
						GetBoardLocalCellPos(LP.X, LP.Y, 0.28f),
						FVector(Sz, Sz, 0.24f / 100.0f)));
				}
			}
		}
	}

	if (EnemyIntentISM)
	{
		EnemyIntentISM->ClearInstances();
		if (FRelicGoBoard::IsInBounds(EnemyIntentCell))
		{
			AddRingBarInstances(
				EnemyIntentISM,
				GetBoardLocalCellPos(EnemyIntentCell.X, EnemyIntentCell.Y, 0.42f),
				Step * 0.49f,
				0.50f,
				0.36f);
		}
		else if (EnemyIntentQuadrant >= 0 && EnemyIntentQuadrant <= 3)
		{
			int32 MinX = 0, MinY = 0;
			FRelicGoBoard::GetQuadrantBounds(EnemyIntentQuadrant, MinX, MinY);
			const FVector Center = (GetBoardLocalCellPos(MinX, MinY, 0.42f) + GetBoardLocalCellPos(MinX + 3, MinY + 3, 0.42f)) * 0.5f;
			AddRingBarInstances(EnemyIntentISM, Center, Step * 1.92f, 0.55f, 0.36f);
		}
	}
}

void ARelicGoBoardActor::UpdateRimReadout()
{
	if (!RimReadoutText) { return; }
	RimReadoutText->SetVisibility(!bHUDControlled);
	if (bHUDControlled)
	{
		return;
	}

	if (FRelicGoBoard::IsInBounds(HoveredCell))
	{
		const int32 HIdx = FRelicGoBoard::ToIndex(HoveredCell.X, HoveredCell.Y);
		if (DisplayedSnapshot.Cells.IsValidIndex(HIdx) && DisplayedSnapshot.Cells[HIdx] != ERelicGoCell::Empty)
		{
			TArray<FIntPoint> GroupCells, Liberties;
			GatherSnapshotGroup(DisplayedSnapshot, HoveredCell, GroupCells, Liberties);
			RimReadoutText->SetText(FText::FromString(FString::Printf(
				TEXT("%s · %d STONES · %d LIB"),
				*RelicDeckCatalog::FormatCoord(HoveredCell), GroupCells.Num(), Liberties.Num())));
			return;
		}
		RimReadoutText->SetText(FText::FromString(FString::Printf(
			TEXT("%s · Q%d"),
			*RelicDeckCatalog::FormatCoord(HoveredCell), FMath::Max(0, HoveredQuadrant) + 1)));
		return;
	}

	RimReadoutText->SetText(FText::FromString(FString::Printf(
		TEXT("9×9 · STONES %d"), GetActiveStoneCount())));
}

void ARelicGoBoardActor::UpdateCursorHit(const FHitResult& Hit)
{
	if (!Hit.bBlockingHit || Hit.GetActor() != this || !BoardPivot)
	{
		if (FRelicGoBoard::IsInBounds(HoveredCell))
		{
			ClearCursorHover();
		}
		return;
	}

	const FVector Local = BoardPivot->GetComponentTransform().InverseTransformPosition(Hit.ImpactPoint);
	const float Step = GetCellStep();
	const float HalfLimit = Step * 4.55f;

	if (FMath::Abs(Local.X) > HalfLimit || FMath::Abs(Local.Y) > HalfLimit)
	{
		ClearCursorHover();
		return;
	}

	const int32 GX = FMath::Clamp(FMath::RoundToInt((Local.Y / Step) + 4.0f), 0, 8);
	const int32 GY = FMath::Clamp(FMath::RoundToInt(4.0f - (Local.X / Step)), 0, 8);
	const FIntPoint NewCell(GX, GY);

	const int32 QX = (Local.Y >= 0.0f) ? 1 : 0;
	const int32 QY = (Local.X < 0.0f) ? 2 : 0;
	const int32 NewQuad = QX + QY;

	if (NewCell != HoveredCell || NewQuad != HoveredQuadrant)
	{
		HoveredCell = NewCell;
		HoveredQuadrant = NewQuad;
		RefreshDynamicIndicators();
		UpdateRimReadout();
	}
}

void ARelicGoBoardActor::ClearCursorHover()
{
	if (HoveredCell == FIntPoint(-1, -1) && HoveredQuadrant == -1) { return; }
	HoveredCell = FIntPoint(-1, -1);
	HoveredQuadrant = -1;
	RefreshDynamicIndicators();
	UpdateRimReadout();
}

bool ARelicGoBoardActor::HandleLeftClick()
{
	if (bHUDControlled)
	{
		if (IsPlayingAnimSteps())
		{
			SkipAnimSteps();
		}
		if (On3DSkipAnim.IsBound())
		{
			On3DSkipAnim.Execute();
			return true;
		}
		return false;
	}

	if (IsPlayingAnimSteps())
	{
		SkipAnimSteps();
		return true;
	}
	if (!FRelicGoBoard::IsInBounds(HoveredCell) || Board.GetCell(HoveredCell) != ERelicGoCell::Empty)
	{
		return false;
	}

	Board.SetCell(HoveredCell, ERelicGoCell::White);
	Board.ResolveCaptures(ERelicGoTeam::Player);
	ApplyBoardSnapshotInternal(Board.MakeSnapshot(), DisplayedEnemyPillars, true);
	return true;
}

bool ARelicGoBoardActor::HandleRightClick()
{
	if (bHUDControlled) { return false; }
	if (IsPlayingAnimSteps())
	{
		SkipAnimSteps();
		return true;
	}
	if (!FRelicGoBoard::IsInBounds(HoveredCell) || Board.GetCell(HoveredCell) != ERelicGoCell::Empty)
	{
		return false;
	}

	Board.SetCell(HoveredCell, ERelicGoCell::Black);
	Board.ResolveCaptures(ERelicGoTeam::Enemy);
	ApplyBoardSnapshotInternal(Board.MakeSnapshot(), DisplayedEnemyPillars, true);
	return true;
}

bool ARelicGoBoardActor::SandboxQuadrantFlip(int32 QuadrantIdx)
{
	const int32 UseQ = (QuadrantIdx >= 0 && QuadrantIdx <= 3) ? QuadrantIdx : HoveredQuadrant;
	if (UseQ < 0 || UseQ > 3) { return false; }

	TArray<FIntPoint> QCells;
	FRelicGoBoard::GetQuadrantCells(UseQ, QCells);
	bool bAnyChanged = false;
	for (const FIntPoint& P : QCells)
	{
		const ERelicGoCell C = Board.GetCell(P);
		if (C == ERelicGoCell::White)
		{
			Board.SetCell(P, ERelicGoCell::Black);
			bAnyChanged = true;
		}
		else if (C == ERelicGoCell::Black)
		{
			Board.SetCell(P, ERelicGoCell::White);
			bAnyChanged = true;
		}
	}
	if (!bAnyChanged) { return false; }

	Board.ResolveCaptures(ERelicGoTeam::Player);
	ApplyBoardSnapshotInternal(Board.MakeSnapshot(), DisplayedEnemyPillars, true);
	return true;
}

bool ARelicGoBoardActor::SandboxQuadrantRotate(int32 QuadrantIdx)
{
	const int32 UseQ = (QuadrantIdx >= 0 && QuadrantIdx <= 3) ? QuadrantIdx : HoveredQuadrant;
	if (UseQ < 0 || UseQ > 3) { return false; }

	int32 MinX = 0, MinY = 0;
	FRelicGoBoard::GetQuadrantBounds(UseQ, MinX, MinY);

	ERelicGoCell Local[4][4];
	for (int32 ly = 0; ly < 4; ++ly)
	{
		for (int32 lx = 0; lx < 4; ++lx)
		{
			Local[ly][lx] = Board.GetCell(MinX + lx, MinY + ly);
		}
	}

	TMap<int32, FIntPoint> SlideFromMap;
	bool bAnyMoved = false;
	for (int32 ly = 0; ly < 4; ++ly)
	{
		for (int32 lx = 0; lx < 4; ++lx)
		{
			const ERelicGoCell SrcCell = Local[ly][lx];
			if (SrcCell == ERelicGoCell::EnemyPillar) { continue; }
			const int32 DestX = MinX + (3 - ly);
			const int32 DestY = MinY + lx;
			if (Board.GetCell(DestX, DestY) == ERelicGoCell::EnemyPillar) { continue; }
			Board.SetCell(DestX, DestY, SrcCell);
			if (SrcCell != ERelicGoCell::Empty)
			{
				SlideFromMap.Add(FRelicGoBoard::ToIndex(DestX, DestY), FIntPoint(MinX + lx, MinY + ly));
				bAnyMoved = true;
			}
		}
	}
	if (!bAnyMoved) { return false; }

	Board.ResolveCaptures(ERelicGoTeam::Player);
	ApplyBoardSnapshotInternal(Board.MakeSnapshot(), DisplayedEnemyPillars, true, &SlideFromMap);
	return true;
}

void ARelicGoBoardActor::SandboxCyclePreset()
{
	if (bHUDControlled) { return; }
	CurrentPresetIdx = (CurrentPresetIdx + 1) % 4;
	LoadPresetIndex(CurrentPresetIdx);
}

void ARelicGoBoardActor::SandboxClearBoard()
{
	if (bHUDControlled) { return; }
	Board.Reset();
	DisplayedEnemyPillars.Empty();
	ApplyBoardSnapshotInternal(Board.MakeSnapshot(), DisplayedEnemyPillars, false);
	const TArray<FRelicPillarState> DefaultPlayerPillars = {
		{ 0, 1, 1, false, FIntPoint(-1, -1) },
		{ 1, 1, 1, false, FIntPoint(-1, -1) },
		{ 2, 1, 1, false, FIntPoint(-1, -1) }
	};
	SyncPillarActors(DefaultPlayerPillars, DisplayedEnemyPillars, false);
}

void ARelicGoBoardActor::LoadPresetIndex(int32 PresetIdx)
{
	Board.Reset();
	DisplayedEnemyPillars.Empty();

	if (PresetIdx > 0)
	{
		const TArray<FRelicEncounterConfig>& Encounters = FRelicDeckMatch::GetEncounters();
		const int32 EncIdx = FMath::Clamp(PresetIdx - 1, 0, Encounters.Num() - 1);
		const FRelicEncounterConfig& Cfg = Encounters[EncIdx];
		DisplayedEnemyPillars = Cfg.InitialEnemyPillars;
		for (const FRelicPillarState& P : Cfg.InitialEnemyPillars)
		{
			if (P.bOnBoard && FRelicGoBoard::IsInBounds(P.BoardPos))
			{
				Board.SetCell(P.BoardPos, ERelicGoCell::EnemyPillar);
			}
		}
		for (const FIntPoint& P : Cfg.InitialBlackStones)
		{
			if (Board.GetCell(P) == ERelicGoCell::Empty) { Board.SetCell(P, ERelicGoCell::Black); }
		}
		for (const FIntPoint& P : Cfg.InitialWhiteStones)
		{
			if (Board.GetCell(P) == ERelicGoCell::Empty) { Board.SetCell(P, ERelicGoCell::White); }
		}
	}

	ApplyBoardSnapshotInternal(Board.MakeSnapshot(), DisplayedEnemyPillars, false);
	const TArray<FRelicPillarState> DefaultPlayerPillars = {
		{ 0, 1, 1, false, FIntPoint(-1, -1) },
		{ 1, 1, 1, false, FIntPoint(-1, -1) },
		{ 2, 1, 1, false, FIntPoint(-1, -1) }
	};
	SyncPillarActors(DefaultPlayerPillars, DisplayedEnemyPillars, false);
}

int32 ARelicGoBoardActor::GetActiveStoneCount() const
{
	int32 Count = 0;
	for (const ERelicGoCell C : DisplayedSnapshot.Cells)
	{
		if (C != ERelicGoCell::Empty)
		{
			++Count;
		}
	}
	return Count;
}
