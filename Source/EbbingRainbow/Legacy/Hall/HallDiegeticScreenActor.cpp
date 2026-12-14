// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/Hall/HallDiegeticScreenActor.h"

#include "Camera/CameraComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Core/ERLog.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Legacy/Hall/HallPlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Legacy/Stock/StockMarketSubsystem.h"
#include "Legacy/UI/Hall/ERIrisTerminalPanel.h"
#include "Legacy/UI/Stock/ERStockMarketPanel.h"
#include "UObject/ConstructorHelpers.h"

AHallDiegeticScreenActor::AHallDiegeticScreenActor()
{
	PrimaryActorTick.bCanEverTick = false;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);

	HousingMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HousingMesh"));
	HousingMesh->SetupAttachment(RootScene);

	BezelTop = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BezelTop"));
	BezelTop->SetupAttachment(RootScene);

	BezelBottom = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BezelBottom"));
	BezelBottom->SetupAttachment(RootScene);

	BezelLeft = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BezelLeft"));
	BezelLeft->SetupAttachment(RootScene);

	BezelRight = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BezelRight"));
	BezelRight->SetupAttachment(RootScene);

	StandPillar = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StandPillar"));
	StandPillar->SetupAttachment(RootScene);

	StandBase = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StandBase"));
	StandBase->SetupAttachment(RootScene);

	ScreenWidgetComp = CreateDefaultSubobject<UWidgetComponent>(TEXT("ScreenWidgetComp"));
	ScreenWidgetComp->SetupAttachment(RootScene);
	ScreenWidgetComp->SetWidgetSpace(EWidgetSpace::World);
	ScreenWidgetComp->SetBlendMode(EWidgetBlendMode::Opaque);
	ScreenWidgetComp->SetTwoSided(false);
	ScreenWidgetComp->SetWindowFocusable(false);
	ScreenWidgetComp->SetDrawAtDesiredSize(false);
	ScreenWidgetComp->SetManuallyRedraw(true);
	ScreenWidgetComp->SetTickMode(ETickMode::Enabled);
	ScreenWidgetComp->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ScreenWidgetComp->SetCollisionObjectType(ECC_WorldDynamic);
	ScreenWidgetComp->SetCollisionResponseToAllChannels(ECR_Ignore);
	ScreenWidgetComp->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	ScreenWidgetComp->SetCastShadow(false);

	FocusCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FocusCamera"));
	FocusCamera->SetupAttachment(RootScene);
	FocusCamera->bUsePawnControlRotation = false;
	FocusCamera->SetAspectRatio(16.0f / 9.0f);
	FocusCamera->SetConstraintAspectRatio(false);

	ScreenGlowLight = CreateDefaultSubobject<URectLightComponent>(TEXT("ScreenGlowLight"));
	ScreenGlowLight->SetupAttachment(RootScene);
	ScreenGlowLight->SetCastShadows(false);
	ScreenGlowLight->SetIntensityUnits(ELightUnits::Candelas);
	ScreenGlowLight->SetAttenuationRadius(520.0f);
	ScreenGlowLight->SetBarnDoorAngle(68.0f);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cube = CubeFinder.Succeeded() ? CubeFinder.Object : nullptr;

	UMaterialInterface* FrameMat = nullptr;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> DarkMatFinder(TEXT("/Game/WFCKit/Materials/MI_WFC_Dark.MI_WFC_Dark"));
	if (DarkMatFinder.Succeeded())
	{
		FrameMat = DarkMatFinder.Object;
	}
	else
	{
		static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicMatFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (BasicMatFinder.Succeeded())
		{
			FrameMat = BasicMatFinder.Object;
		}
	}

	for (UStaticMeshComponent* Part : { HousingMesh, BezelTop, BezelBottom, BezelLeft, BezelRight, StandPillar, StandBase })
	{
		SetupFrameMesh(Part, Cube, FrameMat);
	}

	RebuildGeometry();
}

void AHallDiegeticScreenActor::SetupFrameMesh(UStaticMeshComponent* MeshComp, UStaticMesh* CubeMesh, UMaterialInterface* FrameMat) const
{
	if (!MeshComp) { return; }
	if (CubeMesh) { MeshComp->SetStaticMesh(CubeMesh); }
	if (FrameMat) { MeshComp->SetMaterial(0, FrameMat); }
	MeshComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	MeshComp->SetCollisionObjectType(ECC_WorldStatic);
	MeshComp->SetCollisionResponseToAllChannels(ECR_Block);
	MeshComp->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	MeshComp->SetGenerateOverlapEvents(false);
}

void AHallDiegeticScreenActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RebuildGeometry();
}

void AHallDiegeticScreenActor::RebuildGeometry()
{
	const float SafeDrawX = static_cast<float>(FMath::Max(320, DrawSize.X));
	const float SafeDrawY = static_cast<float>(FMath::Max(180, DrawSize.Y));
	const float ScreenW = FMath::Max(80.0f, ScreenWidthCm);
	const float ScreenH = ScreenW * (SafeDrawY / SafeDrawX);
	const float HalfW = ScreenW * 0.5f;
	const float HalfH = ScreenH * 0.5f;
	const float CenterZ = ScreenCenterHeightCm;

	constexpr float BezelWidth = 7.0f;
	constexpr float BezelDepth = 5.0f;

	if (HousingMesh)
	{
		HousingMesh->SetRelativeLocation(FVector(-6.0f, 0.0f, CenterZ));
		HousingMesh->SetRelativeScale3D(FVector(0.12f, (ScreenW + BezelWidth * 2.0f) / 100.0f, (ScreenH + BezelWidth * 2.0f) / 100.0f));
	}

	if (BezelTop)
	{
		BezelTop->SetRelativeLocation(FVector(1.5f, 0.0f, CenterZ + HalfH + BezelWidth * 0.5f));
		BezelTop->SetRelativeScale3D(FVector(BezelDepth / 100.0f, (ScreenW + BezelWidth * 2.0f) / 100.0f, BezelWidth / 100.0f));
	}
	if (BezelBottom)
	{
		BezelBottom->SetRelativeLocation(FVector(1.5f, 0.0f, CenterZ - HalfH - BezelWidth * 0.5f));
		BezelBottom->SetRelativeScale3D(FVector(BezelDepth / 100.0f, (ScreenW + BezelWidth * 2.0f) / 100.0f, BezelWidth / 100.0f));
	}
	if (BezelLeft)
	{
		BezelLeft->SetRelativeLocation(FVector(1.5f, -HalfW - BezelWidth * 0.5f, CenterZ));
		BezelLeft->SetRelativeScale3D(FVector(BezelDepth / 100.0f, BezelWidth / 100.0f, ScreenH / 100.0f));
	}
	if (BezelRight)
	{
		BezelRight->SetRelativeLocation(FVector(1.5f, HalfW + BezelWidth * 0.5f, CenterZ));
		BezelRight->SetRelativeScale3D(FVector(BezelDepth / 100.0f, BezelWidth / 100.0f, ScreenH / 100.0f));
	}

	const float BottomBezelZ = CenterZ - HalfH - BezelWidth;
	const bool bHasStandSpace = bShowStand && BottomBezelZ > 12.0f;
	if (StandPillar)
	{
		StandPillar->SetVisibility(bHasStandSpace);
		StandPillar->SetCollisionEnabled(bHasStandSpace ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		if (bHasStandSpace)
		{
			const float BaseH = 8.0f;
			const float PillarH = FMath::Max(10.0f, BottomBezelZ - BaseH);
			StandPillar->SetRelativeLocation(FVector(-6.0f, 0.0f, BaseH + PillarH * 0.5f));
			StandPillar->SetRelativeScale3D(FVector(0.18f, 0.34f, PillarH / 100.0f));
		}
	}
	if (StandBase)
	{
		StandBase->SetVisibility(bShowStand);
		StandBase->SetCollisionEnabled(bShowStand ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		if (bShowStand)
		{
			StandBase->SetRelativeLocation(FVector(0.0f, 0.0f, 4.0f));
			StandBase->SetRelativeScale3D(FVector(0.66f, FMath::Max(0.9f, (ScreenW * 0.55f) / 100.0f), 0.08f));
		}
	}

	if (ScreenWidgetComp)
	{
		const float ScaleFactor = ScreenW / SafeDrawX;
		ScreenWidgetComp->SetDrawSize(FVector2D(SafeDrawX, SafeDrawY));
		ScreenWidgetComp->SetRelativeLocation(FVector(0.8f, 0.0f, CenterZ));
		ScreenWidgetComp->SetRelativeRotation(FRotator::ZeroRotator);
		ScreenWidgetComp->SetRelativeScale3D(FVector(1.0f, ScaleFactor, ScaleFactor));
		ScreenWidgetComp->SetTintColorAndOpacity(FLinearColor(ScreenTintBrightness, ScreenTintBrightness, ScreenTintBrightness, 1.0f));
	}

	if (FocusCamera)
	{
		const float HalfFovRad = FMath::DegreesToRadians(FMath::Clamp(FocusCameraFOV, 35.0f, 80.0f) * 0.5f);
		const float SafeFill = FMath::Clamp(FocusFillRatio, 0.5f, 0.98f);
		const float FocusDistance = HalfW / (SafeFill * FMath::Max(0.1f, FMath::Tan(HalfFovRad)));
		FocusCamera->SetFieldOfView(FocusCameraFOV);
		FocusCamera->SetRelativeLocation(FVector(0.8f + FocusDistance, 0.0f, CenterZ));
		FocusCamera->SetRelativeRotation(FRotator(0.0f, 180.0f, 0.0f));
	}

	if (ScreenGlowLight)
	{
		ScreenGlowLight->SetVisibility(bEnableMoodLight);
		ScreenGlowLight->SetIntensity(bEnableMoodLight ? MoodLightIntensity : 0.0f);
		ScreenGlowLight->SetRelativeLocation(FVector(6.0f, 0.0f, CenterZ));
		ScreenGlowLight->SetRelativeRotation(FRotator::ZeroRotator);
		ScreenGlowLight->SetSourceWidth(ScreenW * 0.85f);
		ScreenGlowLight->SetSourceHeight(ScreenH * 0.85f);
	}
}

void AHallDiegeticScreenActor::BeginPlay()
{
	Super::BeginPlay();
	RebuildGeometry();

	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (ScreenWidgetComp)
	{
		if (PC && PC->GetLocalPlayer())
		{
			ScreenWidgetComp->SetOwnerPlayer(PC->GetLocalPlayer());
		}

		HostedPanel = CreateHostedPanel(PC);
		if (HostedPanel)
		{
			ScreenWidgetComp->SetWidget(HostedPanel);

			if (UERStockMarketPanel* Stock = Cast<UERStockMarketPanel>(HostedPanel))
			{
				StockPanel = Stock;
				Stock->OnPanelClosed.AddUniqueDynamic(this, &AHallDiegeticScreenActor::HandleEmbeddedPanelClosed);
			}
			else if (UERIrisTerminalPanel* Terminal = Cast<UERIrisTerminalPanel>(HostedPanel))
			{
				Terminal->OnPanelClosed.AddUniqueDynamic(this, &AHallDiegeticScreenActor::HandleEmbeddedPanelClosed);
			}

			ScreenWidgetComp->RequestRedraw();
			UE_LOG(LogERHall, Log, TEXT("[HallScreen] Initialized hosted panel %s on %s"),
				*HostedPanel->GetClass()->GetName(), *GetName());
		}
	}

	if (UStockMarketSubsystem* Market = UStockMarketSubsystem::Get(this))
	{
		MarketUpdateHandle = Market->OnMarketUpdated.AddUObject(this, &AHallDiegeticScreenActor::HandleMarketUpdated);
	}
	UpdateMoodLightColor();
}

void AHallDiegeticScreenActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UStockMarketSubsystem* Market = UStockMarketSubsystem::Get(this))
	{
		if (MarketUpdateHandle.IsValid())
		{
			Market->OnMarketUpdated.Remove(MarketUpdateHandle);
		}
	}
	MarketUpdateHandle.Reset();
	Super::EndPlay(EndPlayReason);
}

bool AHallDiegeticScreenActor::IsInteractionCandidate(const FVector& ViewLocation, const FVector& ViewForward, float& OutDistanceSq) const
{
	const FVector ScreenCenter = GetActorTransform().TransformPosition(FVector(0.8f, 0.0f, ScreenCenterHeightCm));
	OutDistanceSq = FVector::DistSquared(ViewLocation, ScreenCenter);
	const float Radius = FMath::Max(60.0f, InteractionRadius);
	if (OutDistanceSq > FMath::Square(Radius))
	{
		return false;
	}

	// 只从屏幕正面交互, 避免从机背穿墙触发
	const FVector ToPlayer = (ViewLocation - ScreenCenter).GetSafeNormal();
	if (FVector::DotProduct(GetActorForwardVector(), ToPlayer) < 0.05f)
	{
		return false;
	}

	if (OutDistanceSq <= FMath::Square(FMath::Max(0.0f, CloseRangeOverride)))
	{
		return true;
	}

	FVector ToScreen2D = ScreenCenter - ViewLocation;
	ToScreen2D.Z = 0.0f;
	FVector View2D = ViewForward;
	View2D.Z = 0.0f;
	if (!ToScreen2D.Normalize() || !View2D.Normalize())
	{
		return true;
	}
	return FVector::DotProduct(View2D, ToScreen2D) >= MinViewDot;
}

void AHallDiegeticScreenActor::SetFocused(bool bInFocused, AHallPlayerController* InController)
{
	bFocused = bInFocused;
	FocusedController = InController;
	if (ScreenWidgetComp)
	{
		ScreenWidgetComp->SetManuallyRedraw(!bFocused);
		ScreenWidgetComp->RequestRedraw();
	}
}

void AHallDiegeticScreenActor::HandleMarketUpdated()
{
	UpdateMoodLightColor();
	if (ScreenWidgetComp && !bFocused)
	{
		ScreenWidgetComp->RequestRedraw();
	}
}

void AHallDiegeticScreenActor::UpdateMoodLightColor()
{
	if (!ScreenGlowLight || !bEnableMoodLight) { return; }
	FLinearColor LightCol(0.18f, 0.42f, 0.62f, 1.0f);
	if (const UStockMarketSubsystem* Market = UStockMarketSubsystem::Get(this))
	{
		if (const FERStockCompanyData* Iris = Market->GetCompany(2))
		{
			const bool bIrisUp = Iris->GetChangeAmount() >= 0.0;
			LightCol = bIrisUp
				? FLinearColor(0.85f, 0.22f, 0.14f, 1.0f)
				: FLinearColor(0.10f, 0.56f, 0.34f, 1.0f);
		}
	}
	ScreenGlowLight->SetLightColor(LightCol);
}

void AHallDiegeticScreenActor::HandleEmbeddedPanelClosed()
{
	if (bFocused && FocusedController.IsValid())
	{
		FocusedController->ExitDiegeticScreen();
	}
}

UUserWidget* AHallDiegeticScreenActor::CreateHostedPanel(APlayerController* PC)
{
	UERStockMarketPanel* Panel = nullptr;
	if (PC)
	{
		Panel = CreateWidget<UERStockMarketPanel>(PC, UERStockMarketPanel::StaticClass());
	}
	else if (UWorld* World = GetWorld())
	{
		Panel = CreateWidget<UERStockMarketPanel>(World, UERStockMarketPanel::StaticClass());
	}

	if (Panel)
	{
		Panel->SetEmbeddedScreenMode(true);
		Panel->OpenPanel();
	}
	return Panel;
}

bool AHallDiegeticScreenActor::TryHandleBackAction()
{
	if (StockPanel && StockPanel->IsShowingDetail())
	{
		StockPanel->ShowOverview();
		return true;
	}
	if (UERIrisTerminalPanel* Terminal = Cast<UERIrisTerminalPanel>(HostedPanel))
	{
		return Terminal->HandleBackAction();
	}
	return false;
}
