#include "Orbital/Caldera/OrbitalCalderaShifter.h"
#include "Orbital/Caldera/OrbitalCalderaRift.h"
#include "Orbital/Framework/OrbitalLocalISM.h"
#include "Core/ERLog.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	double QuinticSmooth(double U)
	{
		U = FMath::Clamp(U, 0.0, 1.0);
		return U * U * U * (10.0 + U * (-15.0 + 6.0 * U));
	}
}

UOrbitalCalderaShiftComponent::FShiftState UOrbitalCalderaShiftComponent::EvaluateState(double SimTimeSeconds)
{
	const double Period = OrbitalCalderaRift::ShiftCycleSeconds;
	double T = FMath::Fmod(SimTimeSeconds, Period);
	if (T < 0.0) T += Period;

	FShiftState S;
	S.CycleTime = T;

	if (T < 45.0)
	{
		S.Phase = 0;
		S.TravelAlpha = 0.0;
		S.WarningProgress = 0.f;
		S.DockAlignAlpha = 0.f;
		S.DustAlpha = 0.f;
	}
	else if (T < 55.0)
	{
		const double U = (T - 45.0) / 10.0;
		S.Phase = 1;
		S.TravelAlpha = 0.0;
		S.WarningProgress = float(U);
		S.DockAlignAlpha = 0.f;
		S.DustAlpha = float(FMath::Sin(UE_DOUBLE_PI * U));
	}
	else if (T < 75.0)
	{
		const double U = (T - 55.0) / 20.0;
		S.Phase = 2;
		S.TravelAlpha = QuinticSmooth(U);
		S.WarningProgress = 1.f;
		S.DockAlignAlpha = float(FMath::SmoothStep(73.5, 75.0, T));
		S.DustAlpha = float(0.28 * FMath::Sin(UE_DOUBLE_PI * U));
	}
	else if (T < 105.0)
	{
		S.Phase = 3;
		S.TravelAlpha = 1.0;
		S.WarningProgress = 1.f;
		S.DockAlignAlpha = 1.f;
		S.DustAlpha = 0.f;
	}
	else
	{
		const double U = (T - 105.0) / 15.0;
		S.Phase = 4;
		S.TravelAlpha = 1.0 - QuinticSmooth(U);
		S.WarningProgress = float(1.0 - U);
		S.DockAlignAlpha = float(1.0 - FMath::SmoothStep(105.0, 106.5, T));
		S.DustAlpha = float(0.22 * FMath::Sin(UE_DOUBLE_PI * U));
	}

	return S;
}

FTransform UOrbitalCalderaShiftComponent::EvaluateSlabLocal(double SimTimeSeconds, float InRadiusCm)
{
	using namespace OrbitalCalderaRift;
	const FShiftState S = EvaluateState(SimTimeSeconds);
	const FVector Pos = FMath::Lerp(ShiftTopCenter, ShiftBottomCenter, S.TravelAlpha);
	const double Yaw = ShiftBottomYawDeg * S.TravelAlpha;
	const double RockPitch = 2.0 * FMath::Sin(UE_DOUBLE_PI * S.TravelAlpha);
	const FQuat SiteLocalRot = FRotator(RockPitch, Yaw, 0.0).Quaternion();
	const FTransform Site = Frame(InRadiusCm);
	// Keep unit scale on the moving component so physics collision shapes remain exact.
	return FTransform((Site.GetRotation() * SiteLocalRot).GetNormalized(), Site.TransformPosition(Pos), FVector::OneVector);
}

void UOrbitalCalderaShiftComponent::Initialize(USceneComponent& PlanetRoot, float InRadiusCm)
{
	using namespace OrbitalCalderaRift;
	RadiusCm = InRadiusCm;
	SiteTransform = Frame(RadiusCm);
	const double Unit = double(RadiusCm) / ReferenceRadius;
	AActor* Owner = PlanetRoot.GetOwner();

	SlabRoot = NewObject<USceneComponent>(Owner, TEXT("CalderaSlabRoot"), RF_Transient);
	SlabRoot->SetMobility(EComponentMobility::Movable);
	SlabRoot->SetupAttachment(&PlanetRoot);
	SlabRoot->RegisterComponent();

	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* RockMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/RockEnv_Pack/Meshes/Cliff_Rocks/SM_Cliff_Rock_3.SM_Cliff_Rock_3"));
	auto MakeMID = [Owner](const TCHAR* Path) -> UMaterialInstanceDynamic*
	{
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, Path);
		if (!Base)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Missing Caldera shifter finish %s"), Path);
			return nullptr;
		}
		return UMaterialInstanceDynamic::Create(Base, Owner);
	};

	auto* Stone = MakeMID(TEXT("/Game/Orbital/Materials/M_OrbitalAshlar.M_OrbitalAshlar"));
	if (Stone) Stone->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.055f, .047f, .046f));
	auto* Marble = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/Architecture/MI_Marble_1.MI_Marble_1"));
	auto* RockMat = MakeMID(TEXT("/Game/RockEnv_Pack/Instancials/Rock/MI_Rock_2.MI_Rock_2"));
	if (RockMat) RockMat->SetScalarParameterValue(TEXT("Texture UV"), 5.f);

	DockLampMID = MakeMID(TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow"));
	if (DockLampMID)
	{
		DockLampMID->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(1.f, .48f, .08f));
		DockLampMID->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(.55f, .19f, .02f));
		DockLampMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 2.0f);
		DockLampMID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
	}

	auto AddScaledBox = [&](UOrbitalLocalISM* ISM, UStaticMesh* Mesh, FVector CentreM, FVector SizeM)
	{
		if (!ISM || !Mesh) return;
		const FBox Bounds = Mesh->GetBoundingBox();
		const FVector Scale = (SizeM * Unit) / Bounds.GetSize();
		const FVector Loc = (CentreM * Unit) - (Bounds.GetCenter() * Scale);
		ISM->AddInstance(FTransform(FQuat::Identity, Loc, Scale), false);
	};

	// Blocking moving deck + attached bridge leaf.
	SlabCollider = NewObject<UOrbitalLocalISM>(Owner, TEXT("CalderaMovingSlab"), RF_Transient);
	SlabCollider->ComponentTags.Add(TEXT("CalderaRift"));
	SlabCollider->ComponentTags.Add(TEXT("CalderaMovingSlab"));
	SlabCollider->SetMobility(EComponentMobility::Movable);
	SlabCollider->SetupAttachment(SlabRoot);
	SlabCollider->SetStaticMesh(Cube);
	if (Stone) SlabCollider->SetMaterial(0, Stone);
	SlabCollider->SetCanEverAffectNavigation(false);
	SlabCollider->SetGenerateOverlapEvents(false);
	SlabCollider->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	SlabCollider->SetAffectDistanceFieldLighting(false);
	SlabCollider->SetVisibleInRayTracing(false);
	SlabCollider->SetCastShadow(true);
	AddScaledBox(SlabCollider, Cube, {0., 0., -1.5}, {2. * ShiftDeckHalf, 2. * ShiftDeckHalf, 3.});
	AddScaledBox(SlabCollider, Cube, {ShiftDeckHalf + ShiftBridgeLength * .5, 0., -.6}, {ShiftBridgeLength, 5.2, 1.2});
	SlabCollider->RegisterComponent();

	// Heavy basalt keel hanging beneath the deck (non-blocking).
	if (RockMesh)
	{
		auto* Keel = NewObject<UOrbitalLocalISM>(Owner, NAME_None, RF_Transient);
		Keel->ComponentTags.Add(TEXT("CalderaRift"));
		Keel->SetMobility(EComponentMobility::Movable);
		Keel->SetupAttachment(SlabRoot);
		Keel->SetStaticMesh(RockMesh);
		if (RockMat) Keel->SetMaterial(0, RockMat);
		Keel->SetCanEverAffectNavigation(false);
		Keel->SetGenerateOverlapEvents(false);
		Keel->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		Keel->SetCastShadow(false);
		AddScaledBox(Keel, RockMesh, {-.2, 0., -5.2}, {10.5, 9.8, 5.2});
		Keel->RegisterComponent();
	}

	// Marble trim inlay along deck & bridge leaf.
	auto* Trim = NewObject<UOrbitalLocalISM>(Owner, NAME_None, RF_Transient);
	Trim->ComponentTags.Add(TEXT("CalderaRift"));
	Trim->SetMobility(EComponentMobility::Movable);
	Trim->SetupAttachment(SlabRoot);
	Trim->SetStaticMesh(Cube);
	if (Marble) Trim->SetMaterial(0, Marble);
	Trim->SetCanEverAffectNavigation(false);
	Trim->SetGenerateOverlapEvents(false);
	Trim->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Trim->SetCastShadow(false);
	AddScaledBox(Trim, Cube, {0., 0., .02}, {9.6, .35, .04});
	AddScaledBox(Trim, Cube, {ShiftDeckHalf + ShiftBridgeLength * .5, 2.25, .02}, {ShiftBridgeLength - .3, .28, .04});
	AddScaledBox(Trim, Cube, {ShiftDeckHalf + ShiftBridgeLength * .5, -2.25, .02}, {ShiftBridgeLength - .3, .28, .04});
	Trim->RegisterComponent();

	// Alignment lamps on the moving slab & docking bridge tip.
	auto* DockLamps = NewObject<UOrbitalLocalISM>(Owner, NAME_None, RF_Transient);
	DockLamps->ComponentTags.Add(TEXT("CalderaRift"));
	DockLamps->SetMobility(EComponentMobility::Movable);
	DockLamps->SetupAttachment(SlabRoot);
	DockLamps->SetStaticMesh(Cube);
	if (DockLampMID) DockLamps->SetMaterial(0, DockLampMID);
	DockLamps->SetCanEverAffectNavigation(false);
	DockLamps->SetGenerateOverlapEvents(false);
	DockLamps->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	DockLamps->SetCastShadow(false);
	AddScaledBox(DockLamps, Cube, {ShiftDeckHalf + ShiftBridgeLength - .1, 0., .035}, {.14, 5.0, .07});
	AddScaledBox(DockLamps, Cube, {0., ShiftDeckHalf - .12, .035}, {9.4, .12, .07});
	AddScaledBox(DockLamps, Cube, {ShiftDeckHalf + ShiftBridgeLength * .5, 2.52, .035}, {ShiftBridgeLength, .09, .06});
	AddScaledBox(DockLamps, Cube, {ShiftDeckHalf + ShiftBridgeLength * .5, -2.52, .035}, {ShiftBridgeLength, .09, .06});
	DockLamps->RegisterComponent();

	// Six sequential warning lamps mounted along the fixed -X guide rail.
	WarningLampMIDs.Reset();
	for (int32 I = 0; I < 6; ++I)
	{
		UMaterialInstanceDynamic* MID = MakeMID(TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow"));
		if (MID)
		{
			MID->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(1.f, .43f, .07f));
			MID->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(.52f, .17f, .015f));
			MID->SetScalarParameterValue(TEXT("EmissiveStrength"), .25f);
			MID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
		}
		WarningLampMIDs.Add(MID);

		auto* Seg = NewObject<UOrbitalLocalISM>(Owner, NAME_None, RF_Transient);
		Seg->ComponentTags.Add(TEXT("CalderaRift"));
		Seg->SetMobility(EComponentMobility::Movable);
		Seg->SetupAttachment(&PlanetRoot);
		Seg->SetStaticMesh(Cube);
		if (MID) Seg->SetMaterial(0, MID);
		Seg->SetCanEverAffectNavigation(false);
		Seg->SetGenerateOverlapEvents(false);
		Seg->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		Seg->SetCastShadow(false);
		const double Z = FMath::Lerp(-13., -27.5, double(I) / 5.0);
		const FVector LocalPos = SiteTransform.TransformPosition({20.15, -22.1, Z});
		const FBox CubeBounds = Cube ? Cube->GetBoundingBox() : FBox(FVector(-50.), FVector(50.));
		const FVector Scale = (FVector(.22, .45, 1.8) * Unit) / CubeBounds.GetSize();
		Seg->AddInstance(FTransform(SiteTransform.GetRotation(), LocalPos, Scale), false);
		Seg->RegisterComponent();
	}

	// Seam dust plumes rising along the upper boarding joint during warning/motion.
	DustRoot = NewObject<USceneComponent>(Owner, TEXT("CalderaDustRoot"), RF_Transient);
	DustRoot->SetMobility(EComponentMobility::Movable);
	DustRoot->SetupAttachment(&PlanetRoot);
	DustRoot->SetRelativeTransform(FTransform(SiteTransform.GetRotation(), SiteTransform.TransformPosition({26., -16.7, -12.6}), FVector::OneVector));
	DustRoot->RegisterComponent();

	DustMID = MakeMID(TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow"));
	if (DustMID)
	{
		DustMID->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(.75f, .52f, .34f));
		DustMID->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(.38f, .24f, .14f));
		DustMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 0.f);
		DustMID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.35f);
	}
	auto* DustBatch = NewObject<UOrbitalLocalISM>(Owner, NAME_None, RF_Transient);
	DustBatch->ComponentTags.Add(TEXT("CalderaRift"));
	DustBatch->SetMobility(EComponentMobility::Movable);
	DustBatch->SetupAttachment(DustRoot);
	DustBatch->SetStaticMesh(Cube);
	if (DustMID) DustBatch->SetMaterial(0, DustMID);
	DustBatch->SetCanEverAffectNavigation(false);
	DustBatch->SetGenerateOverlapEvents(false);
	DustBatch->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	DustBatch->SetCastShadow(false);
	for (int32 I = -2; I <= 2; ++I)
	{
		const FVector Scale = FVector(.55, .28, 1.4) * Unit / 100.;
		DustBatch->AddInstance(FTransform(FQuat::Identity, FVector(I * 1.45 * Unit, 0., 0.), Scale), false);
	}
	DustBatch->RegisterComponent();

	SnapToTime(0.0);
}

void UOrbitalCalderaShiftComponent::ApplyVisuals(const FShiftState& State)
{
	if (DockLampMID)
	{
		DockLampMID->SetScalarParameterValue(TEXT("EmissiveStrength"), FMath::Lerp(2.0f, 6.5f, State.DockAlignAlpha));
	}
	const int32 Count = WarningLampMIDs.Num();
	for (int32 I = 0; I < Count; ++I)
	{
		if (UMaterialInstanceDynamic* MID = WarningLampMIDs[I])
		{
			const float Thresh = float(I + 1) / float(FMath::Max(1, Count));
			const float Lit = FMath::Clamp((State.WarningProgress - (Thresh - 1.f / Count)) * Count, 0.f, 1.f);
			MID->SetScalarParameterValue(TEXT("EmissiveStrength"), FMath::Lerp(0.25f, 5.2f, Lit));
		}
	}
	if (DustRoot && DustMID)
	{
		const double Unit = double(RadiusCm) / OrbitalCalderaRift::ReferenceRadius;
		DustRoot->SetVisibility(State.DustAlpha > 0.02f, true);
		DustMID->SetScalarParameterValue(TEXT("EmissiveStrength"), State.DustAlpha * 2.2f);
		const double Lift = -12.6 + double(State.DustAlpha) * 2.8;
		DustRoot->SetRelativeLocation(SiteTransform.TransformPosition({26., -16.7, Lift}));
	}
}

void UOrbitalCalderaShiftComponent::Update(double SimTimeSeconds)
{
	if (!SlabRoot) return;
	const FShiftState NextState = EvaluateState(SimTimeSeconds);
	const FTransform NextLocal = EvaluateSlabLocal(SimTimeSeconds, RadiusCm);
	PrevLocalTransform = CurrLocalTransform;

	const bool bTransformChanged = !CurrLocalTransform.Equals(NextLocal, 1e-3f);
	const bool bVisualsChanged =
		!FMath::IsNearlyEqual(LastState.DockAlignAlpha, NextState.DockAlignAlpha, 1e-3f)
		|| !FMath::IsNearlyEqual(LastState.WarningProgress, NextState.WarningProgress, 1e-3f)
		|| !FMath::IsNearlyEqual(LastState.DustAlpha, NextState.DustAlpha, 1e-3f);

	CurrLocalTransform = NextLocal;
	LastState = NextState;
	if (bTransformChanged)
	{
		SlabRoot->SetRelativeTransform(CurrLocalTransform, false, nullptr, ETeleportType::None);
	}
	if (bVisualsChanged)
	{
		ApplyVisuals(LastState);
	}
}

void UOrbitalCalderaShiftComponent::SnapToTime(double SimTimeSeconds)
{
	if (!SlabRoot) return;
	CurrLocalTransform = EvaluateSlabLocal(SimTimeSeconds, RadiusCm);
	PrevLocalTransform = CurrLocalTransform;
	LastState = EvaluateState(SimTimeSeconds);
	SlabRoot->SetRelativeTransform(CurrLocalTransform, false, nullptr, ETeleportType::TeleportPhysics);
	ApplyVisuals(LastState);
}

bool UOrbitalCalderaShiftComponent::IsMovingSlabComponent(const UPrimitiveComponent* Comp) const
{
	return Comp && Comp == SlabCollider;
}
