#include "Orbital/World/OrbitalBuilder.h"
#include "Orbital/Framework/OrbitalLocalISM.h"
#include "Orbital/Framework/OrbitalDetailGrid.h"
#include "Orbital/World/OrbitalEditableActors.h"
#include "Orbital/Framework/OrbitalGravityZone.h"
#include "Orbital/Structures/OrbitalMonolithCube.h"
#include "Orbital/World/OrbitalSceneBuilder.h"
#include "Orbital/World/OrbitalSolarSystem.h"
#include "Orbital/World/OrbitalTerrainMesh.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Core/ERAssetCatalog.h"
#include "Core/ERLog.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	FQuat OrbitalFaceQuat(FVector Normal, FVector UpHint)
	{
		const FVector N = Normal.GetSafeNormal();
		FVector Up = UpHint.GetSafeNormal();
		if (FMath::Abs(N | Up) > 0.98)
		{
			Up = FMath::Abs(N.X) < 0.9 ? FVector::ForwardVector : FVector::RightVector;
		}
		return FRotationMatrix::MakeFromZY(N, Up).ToQuat();
	}

	struct FOrbitalPanelField
	{
		TFunctionRef<void(FVector, FVector, FQuat)> Emit;
		FVector Origin;
		FQuat Rotation;
		FRandomStream& Random;
		FVector2D Phase;
		double MaxDepth;
		double Span;

		FOrbitalPanelField(
			TFunctionRef<void(FVector, FVector, FQuat)> InEmit,
			FVector InOrigin, FQuat InRot, FRandomStream& InStream, double InDepth, double InSpan)
			: Emit(InEmit), Origin(InOrigin), Rotation(InRot), Random(InStream), MaxDepth(InDepth), Span(InSpan)
		{
			Phase.X = Random.FRandRange(-90.f, 90.f);
			Phase.Y = Random.FRandRange(-90.f, 90.f);
		}

		void Plate(double U, double V, double W, double H, double Base, double Top)
		{
			if (W < 3. || H < 3. || Top - Base < 1.5) return;
			Base -= 0.8;
			const FVector P = Origin + Rotation.RotateVector({U, V, (Base + Top) * 0.5});
			Emit(P, FVector(W, H, Top - Base), Rotation);
		}

		void Branch(FVector2D Corner, FVector2D Across, FVector2D Along, double W, double H,
			double Z, double Rise, int32 Levels, bool bFine)
		{
			const bool bHorizontal = Across.Y != 0;
			auto Block = [&](double X, double Y, double A, double B, double Base, double Top)
			{
				const FVector2D Center = Corner + Across * (X + A * 0.5) + Along * (Y + B * 0.5);
				Plate(Center.X, Center.Y, bHorizontal ? B : A, bHorizontal ? A : B, Base, Top);
			};

			const double Wide = W * Random.FRandRange(0.44f, 0.61f);
			const double Long = H * Random.FRandRange(0.64f, 0.94f);
			const double Rear = W - Wide - FMath::Min(W * 0.07, 6.);
			const double Short = H * Random.FRandRange(0.31f, 0.65f);
			const double Offset = Random.FRand() < 0.33f ? H * 0.07 : H - Short;
			const double Top = Z + Rise * 0.52;
			const double Shoulder = Z + Rise * Random.FRandRange(0.25f, 0.40f);
			Block(0, 0, Wide, Long, Z, Top);
			Block(W - Rear, Offset, Rear, Short, Z, Shoulder);

			if (Levels > 1 && Wide > 38 && Long > 70)
			{
				Branch(Corner + Across * (Wide * 0.95) + Along * (Long * 0.97), -Across, -Along,
					Wide * 0.90, Long * 0.91, Top, Rise * 0.48, Levels - 1, false);
			}
			else if (Wide > 24 && Random.FRand() < 0.43f)
			{
				const double Line = FMath::Min(Wide * 0.18, 15.);
				const double Bend = Long * Random.FRandRange(0.32f, 0.64f);
				Block(Wide * 0.08, Long * 0.04, Line, Bend - Long * 0.04, Top, Top + Rise * 0.45);
				Block(Wide * 0.08, Bend, Wide * 0.80, Long * 0.09, Top, Top + Rise * 0.30);
				Block(Wide * 0.88 - Line, Bend + Long * 0.09, Line, Long * 0.85 - Bend, Top, Top + Rise * 0.39);
			}
			else
			{
				const int32 Ribs = Wide > 44 ? 3 : 2;
				const double Stride = Wide * 0.80 / Ribs;
				const double Start = Long * Random.FRandRange(0.04f, 0.21f);
				for (int32 I = 0; I < Ribs; ++I)
				{
					const double Length = Long * (0.76 - I * 0.14);
					Block(Wide * 0.09 + Stride * I, Start, Stride * 0.74, Length,
						Top, Top + Rise * (0.45 - 0.09 * I));
				}
			}

			if (Rear > 16.)
			{
				const double Cap = Short * Random.FRandRange(0.23f, 0.52f);
				Block(W - Rear * 0.92, Offset + Short - Cap, Rear * 0.84, Cap, Shoulder, Z + Rise * 0.76);
				if (bFine)
				{
					const double Unit = FMath::Min3(18., Rear * 0.19, (Short - Cap) * 0.39);
					const int32 N = Random.RandRange(2, 4);
					for (int32 I = 0; I < N; ++I)
					{
						const double Edge = Unit * Random.FRandRange(0.68f, 0.94f);
						Block(W - Rear * 0.92 + Unit * I, Offset + Short - Cap - Unit * 1.2,
							Edge, Edge, Shoulder, Shoulder + Rise * (0.49 - 0.07 * I));
					}
				}
			}
		}

		void Flutes(double U, double V, double W, double H)
		{
			const int32 Bays = FMath::Clamp(FMath::RoundToInt(H / Span), 1, 6);
			const double Bay = H / Bays;
			for (int32 I = 0; I < Bays; ++I)
			{
				const double Center = V - H * 0.5 + (I + 0.5) * Bay;
				const double S = Random.RandRange(0, 1) ? 1. : -1.;
				const double L = Bay * Random.FRandRange(0.66f, 0.93f);
				const double D = MaxDepth * Random.FRandRange(0.49f, 0.72f);
				Plate(U - S * W * 0.16, Center, W * 0.63, L, 0, D);
				Plate(U + S * W * 0.34, Center - L * 0.18, W * 0.25, L * 0.64, 0, D * 0.58);
				Plate(U - S * W * 0.16, Center + L * 0.28, W * 0.51, L * 0.35, D, MaxDepth);
				if (W > 60.)
				{
					Plate(U - S * W * 0.32, Center - L * 0.21, W * 0.16, L * 0.51, D, D * 1.24);
				}
			}
		}

		void Tile(double U, double V, double W, double H)
		{
			const FVector2D UV(U / (Span * 1.8), V / (Span * 1.8));
			const double Broad = FMath::PerlinNoise2D(Phase + UV);
			const double Cut = FMath::PerlinNoise2D(Phase + UV * 2.73 + FVector2D(17.3, -8.6));
			const double Depth = MaxDepth * FMath::Clamp(0.32 + Broad * 0.42 + Cut * 0.22, 0.12, 0.56);
			W -= 3.5;
			H -= 3.5;
			if (W < 12. || H < 12.) return;
			Plate(U, V, W, H, 0, Depth);
			if (Random.FRand() > 0.72 + Cut * 0.16) return;
			const double SX = Random.RandRange(0, 1) ? 1. : -1.;
			const double SY = Random.RandRange(0, 1) ? 1. : -1.;
			const bool bAcross = W > H * 1.35 || (W > H * 0.75 && Random.FRand() < 0.32f);
			const FVector2D X(SX, 0), Y(0, SY);
			const double Width = (bAcross ? H : W) * 0.92;
			const double Length = (bAcross ? W : H) * 0.94;
			const int32 Levels = Width > 140 && Length > 200 ? 2 : 1;
			Branch({U - SX * W * 0.47, V - SY * H * 0.47}, bAcross ? Y : X, bAcross ? X : Y,
				Width, Length, Depth, MaxDepth - Depth, Levels, true);
		}

		void Fill(double X, double Y, double W, double H)
		{
			if (W < 18. || H < 18.) return;
			const double Target = Span * Random.FRandRange(0.78f, 1.22f);
			if (FMath::Max(W, H) <= Target)
			{
				Tile(X + W * 0.5, Y + H * 0.5, W, H);
				return;
			}
			const double Fraction = Random.FRandRange(0.32f, 0.68f);
			if (W > H)
			{
				const double Split = W * Fraction;
				Fill(X, Y, Split, H);
				Fill(X + Split, Y, W - Split, H);
			}
			else
			{
				const double Split = H * Fraction;
				Fill(X, Y, W, Split);
				Fill(X, Y + Split, W, H - Split);
			}
		}
	};
}

FOrbitalBuilder::FOrbitalBuilder(AOrbitalStageActor& InStage)
	: Stage(InStage)
	, CurrentAttachmentOwner(&InStage)
{
	Hues[Ivory] = {.73f, .735f, .705f};
	Hues[Basalt] = {.039f, .047f, .067f};
	Hues[Gold] = {.56f, .37f, .16f};
	Hues[Glass] = {.56f, .84f, .96f};
	Hues[Cyan] = {.14f, .8f, 1.f};
	Hues[Amber] = {1.f, .48f, .09f};
	Hues[Violet] = {.64f, .42f, 1.f};
	Hues[Mint] = {.19f, .96f, .67f};

	const TCHAR* Paths[] = {
		TEXT("/Game/Orbital/Materials/M_OrbitalPrecast.M_OrbitalPrecast"),
		TEXT("/Game/Orbital/Materials/M_OrbitalAshlar.M_OrbitalAshlar"),
		TEXT("/Game/Orbital/Materials/M_OrbitalInlay.M_OrbitalInlay"),
		TEXT("/Game/AdvancedRealisticGlass/Materials/MI_GlassClean_NoCaustic.MI_GlassClean_NoCaustic"),
		TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow")
	};
	for (int32 I = 0; I < Count; ++I)
	{
		const TCHAR* Path = Paths[FMath::Min(I, int32(Cyan))];
		auto* Base = UERAssetCatalog::Load<UMaterialInterface>(&Stage, Path);
		if (!Base && I == Glass)
		{
			Base = UERAssetCatalog::Load<UMaterialInterface>(&Stage, TEXT("/Game/Voxel/Materials/M_Voxel_Glass.M_Voxel_Glass"));
		}
		if (!Base)
		{
			UE_LOG(LogERWFC, Error, TEXT("[Orbital] Missing finish %s"), Path);
			continue;
		}
		auto* MID = UMaterialInstanceDynamic::Create(Base, &Stage);
		if (!MID)
		{
			continue;
		}
		Stage.RegisterRootedMaterial(MID);
		Materials[I] = MID;
		if (I < Glass)
		{
			MID->SetVectorParameterValue(TEXT("Tint"), Hues[I]);
			if (I == Basalt) MID->SetScalarParameterValue(TEXT("Roughness"), .34f);
		}
		else if (I == Glass)
		{
			if (MID->GetMaterial() && MID->GetMaterial()->GetFName() == TEXT("M_AdvancedGlass"))
			{
				MID->SetVectorParameterValue(TEXT("Color"), Hues[Glass]);
				MID->SetScalarParameterValue(TEXT("Opacity"), 0.22f);
				MID->SetScalarParameterValue(TEXT("Roughness"), 0.045f);
				MID->SetScalarParameterValue(TEXT("Specular"), 0.85f);
				MID->SetScalarParameterValue(TEXT("IOR"), 1.06f);
				MID->SetScalarParameterValue(TEXT("Fresnel Exp"), 3.2f);
				MID->SetScalarParameterValue(TEXT("Fresnel Base Reflection"), 0.08f);
				MID->SetScalarParameterValue(TEXT("Opacity Fresnel"), 0.52f);
				MID->SetScalarParameterValue(TEXT("Shadow Opacity"), 0.08f);
			}
			else
			{
				MID->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(.075f, .21f, .26f));
				MID->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(.05f, .14f, .17f));
				MID->SetScalarParameterValue(TEXT("EmissiveStrength"), .18f);
				MID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
			}
		}
		else
		{
			MID->SetVectorParameterValue(TEXT("ColorA"), Hues[I]);
			MID->SetVectorParameterValue(TEXT("ColorB"), Hues[I] * .65f);
			MID->SetScalarParameterValue(TEXT("EmissiveStrength"), 2.65f);
			MID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
		}
	}
}

AOrbitalOrbitPivot* FOrbitalBuilder::SpawnPivot(const FTransform& InitialWorldTransform)
{
	UWorld* World = Stage.GetWorld();
	if (!World)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return World->SpawnActor<AOrbitalOrbitPivot>(
		InitialWorldTransform.GetLocation(),
		InitialWorldTransform.Rotator(),
		Params);
}

void FOrbitalBuilder::BeginBodyBuild(AOrbitalOrbitPivot* Pivot)
{
	CurrentAttachmentOwner = Pivot ? static_cast<AActor*>(Pivot) : static_cast<AActor*>(&Stage);
	BodyWorldTransform = Pivot ? Pivot->GetActorTransform() : FTransform::Identity;
	Frame = FTransform::Identity;
}

void FOrbitalBuilder::Box(EFinish Finish, FVector Local, FVector Size, bool bSolid, FQuat Rotation)
{
	check(Size.GetMin() > 0.);
	(bSolid ? Solids[Finish] : Details[Finish]).Add(FTransform(Rotation, Local, Size * .01) * Frame);
}

void FOrbitalBuilder::Kit(EKit Kind, FVector Local, FVector Scale, FQuat Rotation)
{
	check(Scale.GetMin() > 0.);
	Kits[Kind].Add(FTransform(Rotation, Local, Scale) * Frame);
}

void FOrbitalBuilder::PanelFace(EFinish Finish, FVector LocalOrigin, FVector LocalNormal, FVector LocalUp,
	double U0, double V0, double W, double H, double MaxDepth, double Span, FRandomStream& Stream)
{
	auto Emit = [this, Finish](FVector P, FVector Size, FQuat Rot)
	{
		Box(Finish, P, Size, false, Rot);
	};
	FOrbitalPanelField Field(Emit, LocalOrigin, OrbitalFaceQuat(LocalNormal, LocalUp), Stream, MaxDepth, Span);
	Field.Fill(U0, V0, W, H);
}

void FOrbitalBuilder::PanelFlutes(EFinish Finish, FVector LocalOrigin, FVector LocalNormal, FVector LocalUp,
	double W, double H, double MaxDepth, double Span, FRandomStream& Stream)
{
	auto Emit = [this, Finish](FVector P, FVector Size, FQuat Rot)
	{
		Box(Finish, P, Size, false, Rot);
	};
	FOrbitalPanelField Field(Emit, LocalOrigin, OrbitalFaceQuat(LocalNormal, LocalUp), Stream, MaxDepth, Span);
	Field.Flutes(0., 0., W, H);
}

void FOrbitalBuilder::FlushBody(AActor* BodyOwner)
{
	AActor* TargetOwner = BodyOwner ? BodyOwner : static_cast<AActor*>(&Stage);
	USceneComponent* ParentComp = TargetOwner->GetRootComponent();
	auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	int32 Batches = 0, Instances = 0, Blocking = 0;
	for (int32 I = 0; I < Count; ++I)
	for (bool bSolid : {false, true})
	{
		TArray<FTransform>& Parts = bSolid ? Solids[I] : Details[I];
		if (Parts.IsEmpty()) continue;
		auto* Batch = NewObject<UOrbitalLocalISM>(TargetOwner);
		Batch->SetMobility(EComponentMobility::Movable);
		Batch->SetupAttachment(ParentComp);
		Batch->SetStaticMesh(Cube);
		Batch->SetMaterial(0, Materials[I]);
		Batch->SetCanEverAffectNavigation(false);
		Batch->SetGenerateOverlapEvents(false);
		Batch->SetCollisionProfileName(bSolid ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
		Batch->SetCastShadow(I < Glass);
		if (I >= Glass)
		{
			Batch->SetAffectDistanceFieldLighting(false);
			Batch->SetVisibleInRayTracing(false);
		}
		Batch->AddInstances(Parts, false, false, false);
		Batch->RegisterComponent();
		++Batches;
		Instances += Parts.Num();
		if (bSolid) Blocking += Parts.Num();
		Parts.Reset();
	}

	const TCHAR* KitPaths[KitCount] = {
		TEXT("/Game/Sanctum/Art/SM_SanctumArch/StaticMeshes/SM_SanctumArch.SM_SanctumArch"),
		TEXT("/Game/Sanctum/Art/SM_SanctumTetra/StaticMeshes/SM_SanctumTetra.SM_SanctumTetra"),
		TEXT("/Game/Sanctum/Art/frac_03/StaticMeshes/frac_03.frac_03")
	};
	for (int32 K = 0; K < KitCount; ++K)
	{
		if (Kits[K].IsEmpty()) continue;
		UStaticMesh* KitMesh = LoadObject<UStaticMesh>(nullptr, KitPaths[K]);
		if (KitMesh)
		{
			if (K == Fractal)
			{
				const FBox Bounds = KitMesh->GetBoundingBox();
				const double Inv = 100. / FMath::Max(1., Bounds.GetSize().GetMax());
				for (FTransform& T : Kits[K])
				{
					const FVector DesiredScale = T.GetScale3D() * Inv;
					const FVector CenterOffset = T.GetRotation().RotateVector(Bounds.GetCenter() * DesiredScale);
					T.SetLocation(T.GetLocation() - CenterOffset);
					T.SetScale3D(DesiredScale);
				}
			}
			auto* Batch = NewObject<UOrbitalLocalISM>(TargetOwner);
			Batch->SetMobility(EComponentMobility::Movable);
			Batch->SetupAttachment(ParentComp);
			Batch->SetStaticMesh(KitMesh);
			// Arch stone and the tetra's second slot otherwise inherit world projections.
			if ((K == Arch || K == Tetra) && Materials[Ivory])
			{
				Batch->SetMaterial(K == Arch ? 0 : 1, Materials[Ivory]);
			}
			if (K != Arch && Materials[Gold])
			{
				Batch->SetMaterial(0, Materials[Gold]);
			}
			Batch->SetCanEverAffectNavigation(false);
			Batch->SetGenerateOverlapEvents(false);
			Batch->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
			Batch->SetCastShadow(true);
			Batch->AddInstances(Kits[K], false, false, false);
			Batch->RegisterComponent();
			++Batches;
			Instances += Kits[K].Num();
		}
		Kits[K].Reset();
	}

	if (Batches > 0)
	{
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Body=%s ISM batches=%d instances=%d solid=%d"),
			*GetNameSafe(TargetOwner), Batches, Instances, Blocking);
	}
}

void FOrbitalBuilder::Lamp(FVector Local, EFinish Light)
{
	if (AOrbitalOrbitPivot* Pivot = Cast<AOrbitalOrbitPivot>(CurrentAttachmentOwner))
	{
		FOrbitalDetailPlacement Detail;
		Detail.ActorClass = AOrbitalLocalLamp::StaticClass();
		Detail.LocalTransform = FTransform(Frame.TransformPosition(Local));
		Detail.Tint = FMath::Lerp(FLinearColor::White, Hues[Light], .43f);
		Pivot->DetailGrid->RegisterDetail(Detail);
	}
}

AOrbitalGravityZone* FOrbitalBuilder::Zone()
{
	UWorld* World = Stage.GetWorld();
	if (!World)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FTransform WorldT = Frame * BodyWorldTransform;
	auto* Field = World->SpawnActor<AOrbitalGravityZone>(WorldT.GetLocation(), WorldT.Rotator(), Params);
	if (Field)
	{
		if (CurrentAttachmentOwner && CurrentAttachmentOwner != &Stage)
		{
			Field->AttachToActor(CurrentAttachmentOwner, FAttachmentTransformRules::KeepWorldTransform);
		}
		Stage.Zones.Add(Field);
	}
	return Field;
}

void FOrbitalBuilder::Target(FVector Local, EFinish Light)
{
	UWorld* World = Stage.GetWorld();
	if (!World)
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector WorldPos = BodyWorldTransform.TransformPosition(Frame.TransformPosition(Local));
	auto* Core = World->SpawnActor<AOrbitalTargetCore>(WorldPos, FRotator::ZeroRotator, Params);
	if (Core)
	{
		if (CurrentAttachmentOwner && CurrentAttachmentOwner != &Stage)
		{
			Core->AttachToActor(CurrentAttachmentOwner, FAttachmentTransformRules::KeepWorldTransform);
		}
		Core->InitTarget(Hues[Light], Stage.Targets.Num());
		Stage.Targets.Add(Core);
	}
}

void FOrbitalBuilder::Observatory(EFinish Light, FRandomStream Stream, bool bSpawnTarget)
{
	// Keep the landing axis empty. Stepped brutalist meridians, glass screens and arches bracket the core.
	for (double Side : {-1., 1.})
	{
		Box(Basalt, {0, Side * 282, 12}, {210, 158, 156}, true);
		Box(Gold, {0, Side * 282, 92}, {182, 134, 8});
		PanelFace(Basalt, {0, Side * 203, 18}, {0, -Side, 0}, FVector::UpVector, -92, -62, 184, 124, 14, 92, Stream);
		for (int32 I = 0; I < 3; ++I)
		{
			const double Height = 324 - I * 76;
			const double Y = Side * (234 + 48 * I);
			Box(Ivory, {0, Y, 92 + Height * 0.5}, {116, 42, Height}, true);
			Box(Light, {-59, Y, 92 + Height * 0.5}, {4, 9, Height - 22});
			Box(Gold, {0, Y, 97 + Height}, {118, 43, 10});
			PanelFlutes(Ivory, {59, Y, 92 + Height * 0.5}, FVector::ForwardVector, FVector::UpVector, 34, Height - 24, 11, 140, Stream);
		}
		// Glass observation screen & framing mullions outside the landing pole.
		Box(Glass, {0, Side * 208, 224}, {154, 8, 118}, true);
		Box(Gold, {0, Side * 208, 286}, {164, 14, 8});
		Box(Gold, {0, Side * 208, 162}, {164, 14, 8});
		for (double End : {-1., 1.})
		{
			Box(Ivory, {End * 82, Side * 208, 224}, {16, 22, 132}, true);
		}
		Kit(Arch, {0, Side * 316, -24}, FVector(0.36, 0.28, 0.42), FRotator(0, 90, 0).Quaternion());
		Kit(Tetra, {Side * 138, Side * 262, 412}, FVector(0.52), FRotator(15, Side * 35, 22).Quaternion());
	}
	Lamp({0, 0, 290}, Light);
	if (bSpawnTarget)
	{
		Target({0, 0, 325}, Light);
	}
}

void FOrbitalBuilder::PlanetMonolith(const AOrbitalGravityZone& Field, FVector UnitDir, EFinish Light, FRandomStream Stream)
{
	const FQuat Align = FQuat::FindBetweenNormals(FVector::UpVector, UnitDir);
	const double SurfaceR = Field.GetSurfaceRadiusAt(UnitDir);
	Frame = FTransform(Align, UnitDir * (SurfaceR - 45.));
	const double SpireH = Stream.FRandRange(220.f, 340.f);
	const double SpireW = Stream.FRandRange(64.f, 88.f);
	Box(Basalt, {0, 0, 48}, {SpireW * 1.55, SpireW * 1.55, 96}, true);
	Box(Ivory, {0, 0, 96 + SpireH * 0.5}, {SpireW, SpireW, SpireH}, true);
	Box(Gold, {0, 0, 96 + SpireH + 6}, {SpireW * 1.12, SpireW * 1.12, 12});
	for (int32 D = 0; D < 4; ++D)
	{
		const FVector N = D % 2 ? FVector(0, D == 1 ? 1 : -1, 0) : FVector(D == 0 ? 1 : -1, 0, 0);
		PanelFlutes(Ivory, N * (SpireW * 0.5) + FVector(0, 0, 96 + SpireH * 0.5), N, FVector::UpVector,
			SpireW * 0.82, SpireH - 28, 12., 130., Stream);
	}
	Kit(Tetra, {0, 0, 96 + SpireH + 92}, FVector(0.45), FRotator(0, Stream.FRandRange(0.f, 180.f), 18).Quaternion());

	// 顶部发光方块改为可射击独立 Actor（击碎后熄灭光源并掉落一颗「铀电池」）
	UWorld* World = Stage.GetWorld();
	if (!World)
	{
		return;
	}
	const FTransform CubeWorld = FTransform(FVector(0, 0, 96 + SpireH + 26)) * Frame * BodyWorldTransform;
	FActorSpawnParameters CubeParams;
	CubeParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AOrbitalMonolithCube* TopCube = World->SpawnActor<AOrbitalMonolithCube>(
		CubeWorld.GetLocation(), CubeWorld.Rotator(), CubeParams))
	{
		if (CurrentAttachmentOwner && CurrentAttachmentOwner != &Stage)
		{
			TopCube->AttachToActor(CurrentAttachmentOwner, FAttachmentTransformRules::KeepWorldTransform);
		}
		TopCube->InitMonolithCube(Hues[Light], FVector(SpireW * 0.42, SpireW * 0.42, 28.f));
		Stage.MonolithCubes.Add(TopCube);
	}
}
