#include "Orbital/Structures/OrbitalReliquary.h"
#include "Environment/ERLightFilaments.h"
#include "Orbital/World/OrbitalBuilder.h"
#include "Orbital/Framework/OrbitalGravityZone.h"
#include "Orbital/Framework/OrbitalLocalISM.h"
#include "Orbital/Oasis/OrbitalOasisGameplay.h"
#include "Orbital/Structures/OrbitalPillarLinks.h"
#include "Orbital/World/OrbitalSceneBuilder.h"
#include "Orbital/Combat/OrbitalSpiderBoss.h"
#include "Sanctum/Architecture/SanctumRoomRegistry.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/ERAssetCatalog.h"
#include "Core/ERCollisionChannels.h"
#include "Core/ERLog.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/Package.h"

namespace
{
	enum ERelFinish : uint8 { RelIvory = 0, RelLimestone, RelMistAshlar, RelConcrete, RelBasalt, RelGold, RelCyan, RelViolet, RelMint, RelAmber, RelFinishCount };

	constexpr EObjectFlags GEditorPreviewFlags = RF_Transient | RF_DuplicateTransient | RF_TextExportTransient;
	constexpr int32 GReliefFaceSectors = 9; // 3x3 macro-sectors per face
	constexpr int32 GReliefFinishCount = 5; // maps finishes 0..4: RelIvory, RelLimestone, RelMistAshlar, RelConcrete, RelBasalt
	constexpr int32 GTotalReliefSectors = 6 * GReliefFaceSectors;

	struct FRelLightSpec
	{
		FVector Pos = FVector::ZeroVector;
		FLinearColor Color = FLinearColor::White;
		float Intensity = 6.f;
		float Radius = 20000.f;
	};

	struct FRelReliefBatch
	{
		TArray<FTransform> Transforms;
		FBox LocalBounds = FBox(ForceInit);
	};

	struct FRelGeometryBuffer
	{
		TArray<FTransform> Solids[RelFinishCount];
		TArray<FTransform> Details[RelFinishCount];
		FRelReliefBatch ReliefSectors[GReliefFinishCount][GTotalReliefSectors];
		TArray<FRelLightSpec> Lights;

		static FTransform MakeBoxTransform(const FTransform& Frame, const FVector& Local, const FVector& Size, const FQuat& Rot = FQuat::Identity)
		{
			check(Size.GetMin() > 0.);
			return FTransform(Rot, Local, Size * .01) * Frame;
		}

		void AddBox(const FTransform& Frame, ERelFinish Finish, const FVector& Local, const FVector& Size, bool bSolid = false, const FQuat& Rot = FQuat::Identity)
		{
			(bSolid ? Solids[Finish] : Details[Finish]).Add(MakeBoxTransform(Frame, Local, Size, Rot));
		}

		void AddRelief(const FTransform& Frame, int32 Face, ERelFinish Finish, const FVector& Local, const FVector& Size, const FQuat& Rot = FQuat::Identity)
		{
			const FTransform T = MakeBoxTransform(Frame, Local, Size, Rot);
			const FBox WorldLocalBox = FBox(FVector(-50.), FVector(50.)).TransformBy(T);
			const int32 FinishIdx = FMath::Clamp(int32(Finish), 0, GReliefFinishCount - 1);
			const int32 SU = FMath::Clamp(FMath::FloorToInt((Local.Y + FOrbitalReliquary::Half) / (FOrbitalReliquary::Half * 2. / 3.)), 0, 2);
			const int32 SV = FMath::Clamp(FMath::FloorToInt((Local.Z + FOrbitalReliquary::Half) / (FOrbitalReliquary::Half * 2. / 3.)), 0, 2);
			FRelReliefBatch& Batch = ReliefSectors[FinishIdx][Face * GReliefFaceSectors + SV * 3 + SU];
			Batch.Transforms.Add(T);
			Batch.LocalBounds += WorldLocalBox;
		}

		void AddLight(const FVector& Pos, const FLinearColor& Color, float Intensity, float Radius)
		{
			Lights.Add({Pos, Color, Intensity, Radius});
		}
	};

	UMaterialInterface* GetMaterialByFinish(const FOrbitalReliquary::FMaterials& RelMats, ERelFinish Finish)
	{
		switch (Finish)
		{
		case RelIvory:      return RelMats.Ivory.Get();
		case RelLimestone:  return RelMats.Limestone.Get();
		case RelMistAshlar: return RelMats.MistAshlar.Get();
		case RelConcrete:   return RelMats.Concrete.Get();
		case RelBasalt:     return RelMats.Basalt.Get();
		case RelGold:       return RelMats.Gold.Get();
		case RelCyan:       return RelMats.Cyan.Get();
		case RelViolet:     return RelMats.Violet.Get();
		case RelMint:       return RelMats.Mint.Get();
		case RelAmber:      return RelMats.Amber.Get();
		default:            return nullptr;
		}
	}

	bool IsSolidShadowFinish(ERelFinish Finish)
	{
		return Finish <= RelGold;
	}

	UOrbitalLocalISM* AddBoxBatch(
		AActor* Owner,
		USceneComponent* Parent,
		UStaticMesh* Cube,
		UMaterialInterface* Mat,
		const TArray<FTransform>& Transforms,
		bool bSolid,
		bool bCastShadow,
		bool bEditorPreview = false,
		bool bStartCollisionDisabled = false,
		const FBox* OptionalLocalBounds = nullptr)
	{
		if (!Owner || !Parent || !Cube || !Mat || Transforms.IsEmpty()) return nullptr;
		auto* Batch = bEditorPreview
			? NewObject<UOrbitalLocalISM>(Owner, NAME_None, GEditorPreviewFlags)
			: NewObject<UOrbitalLocalISM>(Owner);
#if WITH_EDITORONLY_DATA
		if (bEditorPreview) Batch->bIsEditorOnly = true;
#endif
		Batch->SetMobility(EComponentMobility::Movable);
		Batch->SetupAttachment(Parent);
		Batch->SetStaticMesh(Cube);
		Batch->SetMaterial(0, Mat);
		Batch->SetCanEverAffectNavigation(false);
		Batch->SetGenerateOverlapEvents(false);
		Batch->SetCollisionProfileName(bSolid ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
		if (bSolid && bStartCollisionDisabled)
		{
			Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		Batch->SetCastShadow(bCastShadow);
		if (!bCastShadow)
		{
			Batch->SetAffectDistanceFieldLighting(false);
			Batch->SetVisibleInRayTracing(false);
		}
		if (OptionalLocalBounds && OptionalLocalBounds->IsValid)
		{
			Batch->SetTileBounds(*OptionalLocalBounds);
		}
		Batch->AddInstances(Transforms, false, false, false);
		Batch->RegisterComponent();
		return Batch;
	}

	UPointLightComponent* AddLocalLight(
		AActor* Owner,
		USceneComponent* Parent,
		const FVector& LocalPos,
		const FLinearColor& Color,
		float Intensity,
		float Radius,
		bool bEditorPreview = false)
	{
		auto* Light = bEditorPreview
			? NewObject<UPointLightComponent>(Owner, NAME_None, GEditorPreviewFlags)
			: NewObject<UPointLightComponent>(Owner);
#if WITH_EDITORONLY_DATA
		if (bEditorPreview) Light->bIsEditorOnly = true;
#endif
		Light->SetupAttachment(Parent);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetRelativeLocation(LocalPos);
		Light->SetCastShadows(false);
		Light->SetUseInverseSquaredFalloff(false);
		Light->SetIntensity(Intensity);
		Light->SetAttenuationRadius(Radius);
		Light->SetLightColor(Color);
		Light->SetMaxDrawDistance(120000.f);
		Light->RegisterComponent();
		return Light;
	}

	void AppendReliquaryShell(FRelGeometryBuffer& Out)
	{
		// Each face uses X outward, Y across and Z up. Backing slabs, rails, sills, lip trims
		// and all brutalist megastructure relief blocks carry collision (relief streamed by sector at runtime).
		constexpr double H = FOrbitalReliquary::Half;
		constexpr double B = FOrbitalReliquary::BayHalf;
		constexpr double TH = FOrbitalReliquary::RingHalfHeight;
		constexpr double LipOuterZ = TH + 700.;
		constexpr double FieldMax = H - 400.;   // 39600 cm inside the 400 cm perimeter rail
		constexpr double BedrockMin = 37300.;
		constexpr double BedrockTop = 37600.;
		const FVector Normals[] = {-FVector::ForwardVector, FVector::ForwardVector,
			FVector::RightVector, -FVector::RightVector, FVector::UpVector, -FVector::UpVector};

		struct FGlobalRiftPlane
		{
			FVector Normal;     // Unit normal in Pivot space
			double Offset;      // Signed plane offset D in N . P = D (cm)
			double HalfWidth3D; // 3D slab half-width (cm)
		};
		const FGlobalRiftPlane GlobalRifts[2] = {
			// Belt A: closed 6-face primary grand canyon loop (clears Face 0 Boss Dais by 88 m and smoke sector by 160 m)
			{ FVector(0.38, -0.68, -0.62).GetSafeNormal(), -7000., 1850. },
			// Belt B: closed 5-face counter-diagonal canyon loop (clears Boss Dais by 174 m and smoke sector by 282 m)
			{ FVector(-0.44, 0.56, -0.70).GetSafeNormal(), -15500., 1300. }
		};

		struct FFaceRift
		{
			int32 GlobalIndex = 0;
			double NY = 0., NZ = 0.;     // 2D unit perpendicular normal in face (Y, Z)
			double TY = 0., TZ = 0.;     // 2D unit tangent direction along canyon (NZ, -NY)
			double AngleRad = 0.;        // atan2(TZ, TY)
			double C = 0.;               // Signed distance at origin: Across(Y, Z) = NY*Y + NZ*Z + C
			double HalfWidth = 0.;       // Projected face half-width = HalfWidth3D / L
			double P0Y = 0., P0Z = 0.;   // Clipped entry point on [-H, +H]^2
			double P1Y = 0., P1Z = 0.;   // Clipped exit point on [-H, +H]^2
			double TotalLen = 0.;        // Distance between P0 and P1
			double SignedAcross(double Y, double Z) const { return NY * Y + NZ * Z + C; }
		};

		struct FRingSpec
		{
			double CY, CZ;       // Ring center in face (Y, Z)
			double Radius;       // Mean radius (cm)
			double RadialThick;  // Radial band thickness (cm)
			double StartDeg;     // Arc start angle (deg)
			double SweepDeg;     // Arc sweep (deg)
			bool bGoldTrim;      // Fine inner gold arc highlight
		};
		static constexpr FRingSpec FaceRings[6][2] = {
			{ {     0.,  12500., 14800., 1650., -35., 250., true  }, { 16500., -21500., 19200., 1900.,  70., 155., true  } },
			{ {-11000.,  14500., 18500., 1850.,  15., 235., true  }, { 18000., -16500., 13200., 1500., 140., 175., false } },
			{ { 14000.,  -4000., 21000., 2000., -75., 225., true  }, {-17000.,  19500., 12500., 1450., 110., 190., true  } },
			{ {-13500.,  -8500., 19800., 1900.,  35., 240., true  }, { 16000.,  18000., 11800., 1400., 195., 165., false } },
			{ {  7500.,   6500., 20500., 2100., -20., 255., true  }, {-15500., -13500., 13800., 1550., 130., 180., true  } },
			{ { -9500.,  -5500., 19500., 1950.,  60., 245., true  }, { 14500.,  14500., 12800., 1450., 210., 170., false } }
		};

		static constexpr double ButtressY[4][3] = {
			{ -24500.,  -7400., 17800. },
			{ -18200.,   4600., 26200. },
			{ -25800.,   9200., 21400. },
			{ -21600.,  -3800., 24800. }
		};

		for (int32 Face = 0; Face < 6; ++Face)
		{
			const FVector N = Normals[Face];
			const FQuat Q = FRotationMatrix::MakeFromXZ(N, Face < 4 ? FVector::UpVector : FVector::ForwardVector).ToQuat();
			const FTransform Frame(Q);

			// Project global 3D rift planes onto this face so canyons wrap seamlessly across 90-degree edges.
			TArray<FFaceRift> ActiveRifts;
			for (int32 GI = 0; GI < 2; ++GI)
			{
				const FGlobalRiftPlane& GR = GlobalRifts[GI];
				const FVector NF = Frame.InverseTransformVectorNoScale(GR.Normal);
				const double L = FMath::Sqrt(NF.Y * NF.Y + NF.Z * NF.Z);
				if (L < 0.25) continue;

				FFaceRift R;
				R.GlobalIndex = GI;
				R.NY = NF.Y / L;
				R.NZ = NF.Z / L;
				R.TY = R.NZ;
				R.TZ = -R.NY;
				R.AngleRad = FMath::Atan2(R.TZ, R.TY);
				R.C = (NF.X * H - GR.Offset) / L;
				R.HalfWidth = GR.HalfWidth3D / L;

				TArray<FVector2D> Hits;
				auto AddHit = [&](double Y, double Z)
				{
					const FVector2D Cand(Y, Z);
					for (const FVector2D& Existing : Hits)
					{
						if (FVector2D::DistSquared(Existing, Cand) <= 1.0) return;
					}
					Hits.Add(Cand);
				};
				for (double Edge : {-H, H})
				{
					if (FMath::Abs(R.NZ) > 1e-6)
					{
						const double Z = (-R.C - R.NY * Edge) / R.NZ;
						if (FMath::Abs(Z) <= H + 1.) AddHit(Edge, FMath::Clamp(Z, -H, H));
					}
					if (FMath::Abs(R.NY) > 1e-6)
					{
						const double Y = (-R.C - R.NZ * Edge) / R.NY;
						if (FMath::Abs(Y) <= H + 1.) AddHit(FMath::Clamp(Y, -H, H), Edge);
					}
				}
				if (Hits.Num() < 2) continue;
				const FVector2D TDir(R.TY, R.TZ);
				Hits.Sort([&](const FVector2D& A, const FVector2D& BVec)
				{
					return FVector2D::DotProduct(A, TDir) < FVector2D::DotProduct(BVec, TDir);
				});
				R.P0Y = Hits[0].X;
				R.P0Z = Hits[0].Y;
				R.P1Y = Hits.Last().X;
				R.P1Z = Hits.Last().Y;
				R.TotalLen = FMath::Sqrt(FMath::Square(R.P1Y - R.P0Y) + FMath::Square(R.P1Z - R.P0Z));
				if (R.TotalLen < 4000.) continue;
				ActiveRifts.Add(R);
			}

			auto CarveIntervalsByRifts = [&](double Start, double End, bool bAlongZ, double FixedCoord, double ExtraPad)
			{
				TArray<TPair<double, double>> Spans;
				if (End > Start) Spans.Emplace(Start, End);
				for (const FFaceRift& R : ActiveRifts)
				{
					const double Slope = bAlongZ ? R.NZ : R.NY;
					const double ConstTerm = (bAlongZ ? R.NY : R.NZ) * FixedCoord + R.C;
					const double CutHalf = R.HalfWidth + ExtraPad;
					if (FMath::Abs(Slope) > 1e-4)
					{
						const double Center = -ConstTerm / Slope;
						const double HalfSpan = CutHalf / FMath::Abs(Slope);
						const double CutA = Center - HalfSpan;
						const double CutB = Center + HalfSpan;
						TArray<TPair<double, double>> Next;
						for (const auto& Sp : Spans)
						{
							if (CutB <= Sp.Key || CutA >= Sp.Value)
							{
								Next.Add(Sp);
							}
							else
							{
								if (CutA > Sp.Key) Next.Emplace(Sp.Key, CutA);
								if (CutB < Sp.Value) Next.Emplace(CutB, Sp.Value);
							}
						}
						Spans = MoveTemp(Next);
					}
					else if (FMath::Abs(ConstTerm) <= CutHalf)
					{
						Spans.Reset();
						break;
					}
				}
				return Spans;
			};

			// Four perimeter rails spanning 37600..40000 flush against bedrock, carved open at every cross-face rift crossing.
			// On the four vertical faces (Face < 4), split vertical corner rails
			// across [-RingHalfHeight, +RingHalfHeight] so the 15 m equatorial trench wraps unbroken.
			for (int32 S : {-1, 1})
			{
				if (Face < 4)
				{
					for (double SZ : {-1., 1.})
					{
						const double Z0 = SZ > 0. ? TH : -H;
						const double Z1 = SZ > 0. ? H : -TH;
						for (const auto& Sp : CarveIntervalsByRifts(Z0, Z1, true, S * H, 120.))
						{
							const double Len = Sp.Value - Sp.Key;
							if (Len > 80.)
							{
								Out.AddBox(Frame, RelMistAshlar, {H - 1200., S * (H - 200.), (Sp.Key + Sp.Value) * .5}, {2400., 400., Len}, true);
							}
						}
					}
				}
				else
				{
					for (const auto& Sp : CarveIntervalsByRifts(-H, H, true, S * H, 120.))
					{
						const double Len = Sp.Value - Sp.Key;
						if (Len > 80.)
						{
							Out.AddBox(Frame, RelMistAshlar, {H - 1200., S * (H - 200.), (Sp.Key + Sp.Value) * .5}, {2400., 400., Len}, true);
						}
					}
				}
				for (const auto& Sp : CarveIntervalsByRifts(-(H - 400.), H - 400., false, S * H, 120.))
				{
					const double Len = Sp.Value - Sp.Key;
					if (Len > 80.)
					{
						Out.AddBox(Frame, RelMistAshlar, {H - 1200., (Sp.Key + Sp.Value) * .5, S * (H - 200.)}, {2400., Len, 400.}, true);
					}
				}
			}

			// Seal the upper/lower walls of the outer equatorial mouth (37600..39720)
			// right behind the solid gold lip trims (39720..40000), meeting bedrock flush at 37600.
			if (Face < 4)
			{
				for (int32 SZ : {-1, 1})
				{
					Out.AddBox(Frame, RelLimestone, {(BedrockTop + 39720.) * .5, 0., SZ * (TH + 350.)}, {39720. - BedrockTop, 2. * H - 800., 700.}, true);
				}
			}

			// Layer 0 — Watertight inner canyon bedrock cube ([-37600, +37600]^3) meeting cleanly at 90-degree corners.
			if (Face < 4)
			{
				const double HalfSpanZ = BedrockTop - LipOuterZ;
				const double MidZ = (BedrockTop + LipOuterZ) * .5;
				for (double SZ : {-1., 1.})
				{
					Out.AddBox(Frame, RelBasalt, {(BedrockMin + BedrockTop) * .5, 0., SZ * MidZ},
						{BedrockTop - BedrockMin, BedrockTop * 2., HalfSpanZ}, true);
				}
			}
			else
			{
				Out.AddBox(Frame, RelBasalt, {(BedrockMin + BedrockTop) * .5, 0., 0.},
					{BedrockTop - BedrockMin, BedrockTop * 2., BedrockTop * 2.}, true);
			}

			auto IsInsideRift = [](const FFaceRift& R, double Y, double Z, double Margin)
			{
				return FMath::Abs(R.SignedAcross(Y, Z)) <= R.HalfWidth + Margin;
			};
			auto IsInsideAnyRift = [&](double Y, double Z, double Margin)
			{
				for (const FFaceRift& R : ActiveRifts)
				{
					if (IsInsideRift(R, Y, Z, Margin)) return true;
				}
				return false;
			};
			auto IsInsideOtherRift = [&](int32 SkipIdx, double Y, double Z, double Margin)
			{
				for (int32 OtherIdx = 0; OtherIdx < ActiveRifts.Num(); ++OtherIdx)
				{
					if (OtherIdx != SkipIdx && IsInsideRift(ActiveRifts[OtherIdx], Y, Z, Margin)) return true;
				}
				return false;
			};

			// Layer 1 — Diagonal deep rifts with smooth rotated canyon rims, rib bridges, and deep inlay spines.
			FRandomStream FaceRng(0x71B300 + Face * 1307); // exterior never consumes floor RNG
			constexpr double MaxShellX = 39960.;
			const FVector2D FacePhase(FaceRng.FRandRange(-90.f, 90.f), FaceRng.FRandRange(-90.f, 90.f));
			auto SampleFaceRelief = [&](double Y, double Z, double ScaleCm) -> double
			{
				const FVector2D UV(Y / ScaleCm, Z / ScaleCm);
				const double Broad = FMath::PerlinNoise2D(FacePhase + UV);
				const double Cut = FMath::PerlinNoise2D(FacePhase + UV * 2.73 + FVector2D(17.3, -8.6));
				return FMath::Clamp(0.50 + Broad * 0.46 + Cut * 0.24, 0.0, 1.0);
			};

			// Faithful port of SanctumPaneling.cpp::FPanelField::Branch into arbitrary rotated face space.
			auto EmitSanctumBranch = [&](
				double CenterY, double CenterZ,
				double W, double H,
				double BaseX, double Rise,
				const FQuat& Rot,
				ERelFinish MassFinish,
				ERelFinish RibFinish,
				ERelFinish ChipFinish,
				int32 Levels,
				bool bFineChips)
			{
				if (W < 240. || H < 240. || Rise < 30.) return;
				const double TopLimit = FMath::Min(BaseX + Rise, MaxShellX);
				const double Budget = TopLimit - BaseX;
				if (Budget < 30.) return;

				auto PlaceRotated = [&](double LocalU, double LocalV, double SizeU, double SizeV,
					double X0, double X1, ERelFinish Fin, bool bSolidBlock)
				{
					X1 = FMath::Min(X1, MaxShellX);
					X0 -= 6.; // seat slightly into supporting parent slab
					if (X1 - X0 < 12. || SizeU < 30. || SizeV < 30.) return;
					const FVector Off = Rot.RotateVector(FVector(0., LocalU, LocalV));
					const double WorldY = CenterY + Off.Y;
					const double WorldZ = CenterZ + Off.Z;
					if (FMath::Abs(WorldY) > FieldMax - 120. || FMath::Abs(WorldZ) > FieldMax - 120.) return;
					if (Face < 4 && FMath::Abs(WorldZ) < LipOuterZ + 120.) return;
					if (bSolidBlock)
					{
						Out.AddRelief(Frame, Face, Fin, {(X0 + X1) * .5, WorldY, WorldZ}, {X1 - X0, SizeU, SizeV}, Rot);
					}
					else
					{
						Out.AddBox(Frame, Fin, {(X0 + X1) * .5, WorldY, WorldZ}, {X1 - X0, SizeU, SizeV}, false, Rot);
					}
				};

				auto BranchRec = [&](auto&& Self, FVector2D Corner, FVector2D Across, FVector2D Along,
					double BW, double BH, double ZBase, double BRise, int32 CurLevels, bool bAllowChips) -> void
				{
					const bool bHorizontal = Across.Y != 0.;
					auto Block = [&](double X, double Y, double A, double B, double X0, double X1, ERelFinish Fin, bool bSolid)
					{
						const FVector2D Center = Corner + Across * (X + A * .5) + Along * (Y + B * .5);
						PlaceRotated(Center.X, Center.Y, bHorizontal ? B : A, bHorizontal ? A : B, X0, X1, Fin, bSolid);
					};

					const double Wide = BW * FaceRng.FRandRange(0.44f, 0.61f);
					const double Long = BH * FaceRng.FRandRange(0.64f, 0.94f);
					const double Rear = BW - Wide - FMath::Min(BW * 0.07, 45.);
					const double Short = BH * FaceRng.FRandRange(0.31f, 0.65f);
					const double Offset = FaceRng.FRand() < 0.33f ? BH * 0.07 : BH - Short;
					const double Top = ZBase + BRise * 0.52;
					const double Shoulder = ZBase + BRise * FaceRng.FRandRange(0.25f, 0.40f);
					Block(0., 0., Wide, Long, ZBase, Top, MassFinish, true);
					Block(BW - Rear, Offset, Rear, Short, ZBase, Shoulder, MassFinish, true);

					if (CurLevels > 1 && Wide > 1600. && Long > 2600.)
					{
						Self(Self, Corner + Across * (Wide * 0.95) + Along * (Long * 0.97), -Across, -Along,
							Wide * 0.90, Long * 0.91, Top, BRise * 0.48, CurLevels - 1, false);
					}
					else if (Wide > 360. && FaceRng.FRand() < 0.43f)
					{
						const double Line = FMath::Min(Wide * 0.18, 260.);
						const double Bend = Long * FaceRng.FRandRange(0.32f, 0.64f);
						Block(Wide * 0.08, Long * 0.04, Line, Bend - Long * 0.04, Top, Top + BRise * 0.45, RibFinish, true);
						Block(Wide * 0.08, Bend, Wide * 0.80, Long * 0.09, Top, Top + BRise * 0.30, RibFinish, true);
						Block(Wide * 0.88 - Line, Bend + Long * 0.09, Line, Long * 0.85 - Bend, Top, Top + BRise * 0.39, RibFinish, true);
					}
					else
					{
						const int32 Ribs = Wide > 1100. ? 3 : 2;
						const double Stride = Wide * 0.80 / Ribs;
						const double Start = Long * FaceRng.FRandRange(0.04f, 0.21f);
						for (int32 I = 0; I < Ribs; ++I)
						{
							const double Length = Long * (0.76 - 0.14 * I);
							Block(Wide * 0.09 + Stride * I, Start, Stride * 0.74, Length,
								Top, Top + BRise * (0.45 - 0.09 * I), RibFinish, true);
						}
					}

					if (Rear > 420.)
					{
						const double Cap = Short * FaceRng.FRandRange(0.23f, 0.52f);
						Block(BW - Rear * 0.92, Offset + Short - Cap, Rear * 0.84, Cap,
							Shoulder, ZBase + BRise * 0.76, RibFinish, true);
						if (bAllowChips)
						{
							const double Unit = FMath::Min3(280., Rear * 0.19, (Short - Cap) * 0.39);
							if (Unit >= 34.)
							{
								const int32 N = FaceRng.RandRange(2, 4);
								for (int32 I = 0; I < N; ++I)
								{
									const double Edge = Unit * FaceRng.FRandRange(0.68f, 0.94f);
									Block(BW - Rear * 0.92 + Unit * I, Offset + Short - Cap - Unit * 1.2,
										Edge, Edge, Shoulder, Shoulder + BRise * (0.49 - 0.07 * I), ChipFinish, false);
								}
							}
						}
					}
				};

				const double SX = FaceRng.RandRange(0, 1) ? 1. : -1.;
				const double SY = FaceRng.RandRange(0, 1) ? 1. : -1.;
				const bool bAcross = W > H * 1.35 || (W > H * 0.75 && FaceRng.FRand() < 0.32f);
				const FVector2D AxX(SX, 0.), AxY(0., SY);
				BranchRec(BranchRec,
					FVector2D(-SX * W * 0.47, -SY * H * 0.47),
					bAcross ? AxY : AxX,
					bAcross ? AxX : AxY,
					(bAcross ? H : W) * 0.92,
					(bAcross ? W : H) * 0.94,
					BaseX, Budget, Levels, bFineChips);
			};

			for (int32 RI = 0; RI < ActiveRifts.Num(); ++RI)
			{
				const FFaceRift& R = ActiveRifts[RI];
				const FQuat RiftRot = FQuat(FVector::ForwardVector, R.AngleRad);
				const int32 NumSteps = FMath::Max(4, FMath::CeilToInt(R.TotalLen / 4600.));
				const double StepLen = R.TotalLen / NumSteps;
				const ERelFinish GlowAccent = ((Face + R.GlobalIndex) & 1) ? RelCyan : RelViolet;

				for (int32 SI = 0; SI < NumSteps; ++SI)
				{
					const double Alpha = (SI + .5) / NumSteps;
					const double CY = FMath::Lerp(R.P0Y, R.P1Y, Alpha);
					const double CZ = FMath::Lerp(R.P0Z, R.P1Z, Alpha);
					if (Face < 4 && FMath::Abs(CZ) < LipOuterZ + 1100.) continue;

					// Clamp segment length cleanly near equatorial trench border
					double MaxSegLen = StepLen + 90.;
					if (Face < 4)
					{
						const double DistToTrench = FMath::Abs(CZ) - LipOuterZ;
						if (DistToTrench < 1100.) continue;
						MaxSegLen = FMath::Min(MaxSegLen, FMath::Max(1600., DistToTrench * 1.4));
					}

					// Rotated dark terraced inner canyon wall & beveled pale outer rim with Perlin undulation and fractal sub-blocks.
					for (double Side : {-1., 1.})
					{
						const double InnerOff = Side * (R.HalfWidth + 450.);
						const double OuterOff = Side * (R.HalfWidth + 1650.);
						const double IY = CY + R.NY * InnerOff, IZ = CZ + R.NZ * InnerOff;
						const double OY = CY + R.NY * OuterOff, OZ = CZ + R.NZ * OuterOff;
						if (FMath::Abs(IY) <= 38400. && FMath::Abs(IZ) <= 38400.
							&& (Face >= 4 || FMath::Abs(IZ) >= LipOuterZ + 550.)
							&& !IsInsideOtherRift(RI, IY, IZ, 150.))
						{
							const double InnerTop = 38180. + 540. * SampleFaceRelief(IY, IZ, 8000.);
							Out.AddRelief(Frame, Face, RelConcrete,
								{(BedrockTop + InnerTop) * .5, IY, IZ}, {InnerTop - BedrockTop, MaxSegLen, 900.}, RiftRot);
							if (FaceRng.FRand() < 0.75f)
							{
								EmitSanctumBranch(IY, IZ, MaxSegLen * 0.82, 740., InnerTop,
									150. + 130. * FaceRng.FRand(), RiftRot,
									RelConcrete, RelLimestone, RelMistAshlar, 1, true);
							}
						}
						if (FMath::Abs(OY) <= FieldMax - 120. && FMath::Abs(OZ) <= FieldMax - 120.
							&& (Face >= 4 || FMath::Abs(OZ) >= LipOuterZ + 1150.)
							&& !IsInsideOtherRift(RI, OY, OZ, 250.))
						{
							const ERelFinish RimFinish = (R.GlobalIndex == 0) ? RelLimestone : RelMistAshlar;
							const double RimTop = 39240. + 420. * SampleFaceRelief(OY, OZ, 9500.);
							Out.AddRelief(Frame, Face, RimFinish,
								{(38450. + RimTop) * .5, OY, OZ}, {RimTop - 38450., MaxSegLen + 40., 2200.}, RiftRot);
							EmitSanctumBranch(OY, OZ, MaxSegLen * 0.88, 1850., RimTop,
								180. + 110. * FaceRng.FRand(), RiftRot,
								RimFinish, RelIvory, RelConcrete, 1, true);
						}
					}

					// Deep canyon floor rib, fine gold/light spine, and small fractal engineering nodes clipped to inner bedrock cube.
					if (FMath::Abs(CY) <= BedrockTop - 200. && FMath::Abs(CZ) <= BedrockTop - 200.)
					{
						const double FloorRibTop = 37800. + 80. * SampleFaceRelief(CY, CZ, 7000.);
						Out.AddRelief(Frame, Face, RelConcrete,
							{(BedrockTop + FloorRibTop) * .5, CY, CZ}, {FloorRibTop - BedrockTop, MaxSegLen, 420.}, RiftRot);
						Out.AddBox(Frame, RelGold, {FloorRibTop + 10., CY, CZ}, {16., MaxSegLen, 64.}, false, RiftRot);
						if ((SI + R.GlobalIndex) % 2 == 0)
						{
							Out.AddBox(Frame, GlowAccent, {FloorRibTop + 25., CY, CZ}, {14., MaxSegLen * .78, 28.}, false, RiftRot);
						}
						if (FaceRng.FRand() < 0.7f)
						{
							const int32 Nodes = FaceRng.RandRange(2, 3);
							for (int32 NI = 0; NI < Nodes; ++NI)
							{
								const double NOffU = FaceRng.FRandRange(-MaxSegLen * 0.36f, MaxSegLen * 0.36f);
								const double NOffV = (FaceRng.RandRange(0, 1) ? 1. : -1.) * FaceRng.FRandRange(320.f, float(R.HalfWidth * 0.72));
								const FVector Off = RiftRot.RotateVector(FVector(0., NOffU, NOffV));
								const double NY = CY + Off.Y, NZ = CZ + Off.Z;
								if (FMath::Abs(NY) > BedrockTop - 240. || FMath::Abs(NZ) > BedrockTop - 240.) continue;
								if (Face < 4 && FMath::Abs(NZ) < LipOuterZ + 450.) continue;
								if (IsInsideOtherRift(RI, NY, NZ, 150.)) continue;
								const double NH = 120. + 220. * FaceRng.FRand();
								const double NW = 360. + 640. * FaceRng.FRand();
								const double ND = 280. + 480. * FaceRng.FRand();
								Out.AddBox(Frame, FaceRng.RandRange(0, 1) ? RelConcrete : RelLimestone,
									{BedrockTop + NH * .5, NY, NZ}, {NH, NW, ND}, false, RiftRot);
							}
						}
					}
				}

				// Cross-rift monumental rib bridges spanning across the deep canyon every ~130 m (skip crossroads).
				const double BridgeStart = 6500. + (R.GlobalIndex * 3200.);
				for (double Dist = BridgeStart; Dist <= R.TotalLen - 5500.; Dist += 13000.)
				{
					const double Alpha = Dist / R.TotalLen;
					const double BY = FMath::Lerp(R.P0Y, R.P1Y, Alpha);
					const double BZ = FMath::Lerp(R.P0Z, R.P1Z, Alpha);
					if (FMath::Abs(BY) > FieldMax - 4200. || FMath::Abs(BZ) > FieldMax - 4200.) continue;
					if (Face < 4 && FMath::Abs(BZ) < LipOuterZ + R.HalfWidth + 900.) continue;
					if (IsInsideOtherRift(RI, BY, BZ, R.HalfWidth)) continue;
					const double BeamLen = 1150. + 500. * FaceRng.FRand();
					const double SpanW = R.HalfWidth * 2. + 1800.;
					const double BridgeTop = 39340. + 280. * SampleFaceRelief(BY, BZ, 11000.);
					Out.AddRelief(Frame, Face, RelMistAshlar, {(38900. + BridgeTop) * .5, BY, BZ}, {BridgeTop - 38900., BeamLen, SpanW}, RiftRot);
					EmitSanctumBranch(BY, BZ, BeamLen * 0.86, SpanW * 0.84, BridgeTop,
						170. + 90. * FaceRng.FRand(), RiftRot,
						RelIvory, RelMistAshlar, RelConcrete, 1, true);
				}
			}

			// Layer 2 — Non-uniform monumental BSP mega-slabs with continuous Perlin outward relief & Sanctum fractal paneling.
			auto EmitMegaSlab = [&](double Y0, double Z0, double W, double D)
			{
				if (W < 600. || D < 600.) return;
				const double CY = Y0 + W * .5;
				const double CZ = Z0 + D * .5;
				if (IsInsideAnyRift(CY, CZ, 450.)) return;

				const double BroadRelief = SampleFaceRelief(CY, CZ, 13500.);
				const double LocalRelief = SampleFaceRelief(CY + 4100., CZ - 2900., 5200.);
				const double ReliefAlpha = FMath::Clamp(BroadRelief * 0.68 + LocalRelief * 0.32, 0.0, 1.0);
				// Continuous stepped topography from 38080 cm (deep sunken courtyards) up to 39640 cm (sunlit monoliths)
				const double Top = 38080. + 1560. * ReliefAlpha + FaceRng.FRandRange(-70.f, 70.f);
				const double SlabW = W - 110.;
				const double SlabD = D - 110.;

				ERelFinish SlabFin = RelConcrete;
				ERelFinish MassFin = RelLimestone;
				ERelFinish RibFin = RelMistAshlar;
				ERelFinish ChipFin = RelIvory;
				if (Top >= 39120.)
				{
					SlabFin = RelIvory;
					MassFin = RelMistAshlar;
					RibFin = RelIvory;
					ChipFin = RelLimestone;
				}
				else if (Top >= 38800.)
				{
					SlabFin = RelMistAshlar;
					MassFin = RelIvory;
					RibFin = RelLimestone;
					ChipFin = RelConcrete;
				}
				else if (Top >= 38480.)
				{
					SlabFin = RelLimestone;
					MassFin = RelMistAshlar;
					RibFin = RelConcrete;
					ChipFin = RelIvory;
				}

				Out.AddRelief(Frame, Face, SlabFin,
					{(BedrockTop + Top) * .5, CY, CZ}, {Top - BedrockTop, SlabW, SlabD});

				const double Rise = FMath::Min(MaxShellX - Top, 180. + 190. * LocalRelief);
				if (FaceRng.FRand() < 0.68f)
				{
					const int32 Levels = (SlabW > 9500. && SlabD > 9500.) ? 2 : 1;
					EmitSanctumBranch(CY, CZ, SlabW * 0.92, SlabD * 0.92, Top, Rise,
						FQuat::Identity, MassFin, RibFin, ChipFin, Levels, true);
				}
				else if (Top >= 38480. && Top < 39120. && FaceRng.FRand() < 0.55f)
				{
					const bool bAlongY = SlabW >= SlabD;
					const int32 NumBars = FaceRng.RandRange(6, 10);
					const double Span = bAlongY ? (SlabW * .84) : (SlabD * .84);
					const double Stride = Span / NumBars;
					const double BarThick = Stride * 0.42;
					const double BarH = FMath::Min(140., MaxShellX - Top);
					if (BarH >= 20.)
					{
						for (int32 BI = 0; BI < NumBars; ++BI)
						{
							const double Off = -Span * .5 + (BI + .5) * Stride;
							Out.AddRelief(Frame, Face, RelConcrete,
								{Top + BarH * .5, bAlongY ? (CY + Off) : CY, bAlongY ? CZ : (CZ + Off)},
								{BarH, bAlongY ? BarThick : (SlabW * .86), bAlongY ? (SlabD * .86) : BarThick});
						}
					}
				}
				else if (Top >= 39120. && (W > 9000. || D > 9000.))
				{
					const bool bAlongY = SlabW >= SlabD;
					Out.AddBox(Frame, RelGold, {Top + 8., CY, CZ},
						{12., bAlongY ? SlabW * .82 : 26., bAlongY ? 26. : SlabD * .82});
				}
			};

			auto SplitBSP = [&](auto&& Self, double Y0, double Z0, double W, double D) -> void
			{
				const double MaxDim = FMath::Max(W, D);
				const double MinDim = FMath::Min(W, D);
				const bool bHitsRift =
					IsInsideAnyRift(Y0 + W * .5, Z0 + D * .5, 1400.) ||
					IsInsideAnyRift(Y0, Z0, 1400.) ||
					IsInsideAnyRift(Y0 + W, Z0, 1400.) ||
					IsInsideAnyRift(Y0, Z0 + D, 1400.) ||
					IsInsideAnyRift(Y0 + W, Z0 + D, 1400.);

				if (bHitsRift)
				{
					if (MaxDim <= 4200.)
					{
						EmitMegaSlab(Y0, Z0, W, D);
						return;
					}
				}
				else if ((MaxDim <= 18500. && MinDim <= 11500.) || MaxDim <= 5200.)
				{
					EmitMegaSlab(Y0, Z0, W, D);
					return;
				}

				const bool bSplitY = (W >= D * 1.15) ? true : ((D >= W * 1.15) ? false : (FaceRng.RandRange(0, 1) == 0));
				const double Frac = FaceRng.FRandRange(0.36f, 0.64f);
				if (bSplitY)
				{
					const double LeftW = W * Frac;
					Self(Self, Y0, Z0, LeftW, D);
					Self(Self, Y0 + LeftW, Z0, W - LeftW, D);
				}
				else
				{
					const double LowD = D * Frac;
					Self(Self, Y0, Z0, W, LowD);
					Self(Self, Y0, Z0 + LowD, W, D - LowD);
				}
			};

			if (Face == 0)
			{
				// Reserve undulating 3x3 ivory dais behind the dormant Spider Boss perch (below FootPlane = 39800).
				constexpr double DaisY = 5800., DaisZ0 = 7200., DaisZ1 = 17800.;
				const double CellW = (DaisY * 2.) / 3.;
				const double CellD = (DaisZ1 - DaisZ0) / 3.;
				for (int32 DY = 0; DY < 3; ++DY)
				for (int32 DZ = 0; DZ < 3; ++DZ)
				{
					const double PY = -DaisY + (DY + .5) * CellW;
					const double PZ = DaisZ0 + (DZ + .5) * CellD;
					const double DaisTop = 39600. + 140. * SampleFaceRelief(PY, PZ, 6500.);
					Out.AddRelief(Frame, Face, (DY == 1 && DZ == 1) ? RelIvory : ((DY + DZ) % 2 ? RelMistAshlar : RelIvory),
						{(BedrockTop + DaisTop) * .5, PY, PZ},
						{DaisTop - BedrockTop, CellW - 70., CellD - 70.});
				}
				// Light perimeter trim framing the Boss dais
				Out.AddBox(Frame, RelGold, {39746., 0., DaisZ0 + 35.}, {12., DaisY * 2. - 120., 48.});
				Out.AddBox(Frame, RelGold, {39746., 0., DaisZ1 - 35.}, {12., DaisY * 2. - 120., 48.});
				Out.AddBox(Frame, RelGold, {39746., -DaisY + 35., (DaisZ0 + DaisZ1) * .5}, {12., 48., DaisZ1 - DaisZ0 - 120.});
				Out.AddBox(Frame, RelGold, {39746.,  DaisY - 35., (DaisZ0 + DaisZ1) * .5}, {12., 48., DaisZ1 - DaisZ0 - 120.});
				// Partition Face 0 upper half around the Boss Dais with zero overlap.
				SplitBSP(SplitBSP, -FieldMax, LipOuterZ, FieldMax - DaisY, FieldMax - LipOuterZ);
				SplitBSP(SplitBSP,  DaisY,    LipOuterZ, FieldMax - DaisY, FieldMax - LipOuterZ);
				SplitBSP(SplitBSP, -DaisY,    LipOuterZ, DaisY * 2., DaisZ0 - LipOuterZ);
				SplitBSP(SplitBSP, -DaisY,    DaisZ1,    DaisY * 2., FieldMax - DaisZ1);
				// Lower half
				SplitBSP(SplitBSP, -FieldMax, -FieldMax, FieldMax * 2., FieldMax - LipOuterZ);
			}
			else if (Face < 4)
			{
				SplitBSP(SplitBSP, -FieldMax, LipOuterZ, FieldMax * 2., FieldMax - LipOuterZ);
				SplitBSP(SplitBSP, -FieldMax, -FieldMax, FieldMax * 2., FieldMax - LipOuterZ);
			}
			else
			{
				SplitBSP(SplitBSP, -FieldMax, -FieldMax, FieldMax * 2., FieldMax * 2.);
			}

			// Layer 3 — Eccentric giant broken rings & concentric arcs (smooth tangent chords with Perlin undulation).
			for (int32 RingIdx = 0; RingIdx < 2; ++RingIdx)
			{
				const FRingSpec& Ring = FaceRings[Face][RingIdx];
				const int32 NumSegs = FMath::Clamp(FMath::RoundToInt(Ring.SweepDeg / 7.5), 14, 38);
				const double StepRad = FMath::DegreesToRadians(Ring.SweepDeg / NumSegs);
				const double StartRad = FMath::DegreesToRadians(Ring.StartDeg);
				const double SegLen = 2. * Ring.Radius * FMath::Sin(StepRad * .5) * 1.06;
				const double InnerRimR = Ring.Radius - Ring.RadialThick * 0.44;
				const double RimLen = 2. * InnerRimR * FMath::Sin(StepRad * .5) * 1.06;
				const ERelFinish CrownFinish = (RingIdx == 0) ? RelIvory : RelMistAshlar;

				for (int32 SI = 0; SI < NumSegs; ++SI)
				{
					const double A = StartRad + (SI + .5) * StepRad;
					const double CA = FMath::Cos(A), SA = FMath::Sin(A);
					const double PY = Ring.CY + CA * Ring.Radius;
					const double PZ = Ring.CZ + SA * Ring.Radius;
					if (FMath::Abs(PY) > H - 900. || FMath::Abs(PZ) > H - 900.) continue;
					if (Face < 4 && FMath::Abs(PZ) < LipOuterZ + Ring.RadialThick * 0.55 + 120.) continue;
					const FQuat SegRot = FQuat(FVector::ForwardVector, A + UE_DOUBLE_HALF_PI);
					const double CrownTop = 39640. + 260. * SampleFaceRelief(PY, PZ, 11000.);

					Out.AddRelief(Frame, Face, RelConcrete,
						{(38400. + 39480.) * .5, PY, PZ}, {39480. - 38400., SegLen, Ring.RadialThick + 520.}, SegRot);
					Out.AddRelief(Frame, Face, CrownFinish,
						{(39480. + CrownTop) * .5, PY, PZ}, {CrownTop - 39480., SegLen, Ring.RadialThick}, SegRot);
					if (SI % 3 == 0)
					{
						EmitSanctumBranch(PY, PZ, SegLen * 0.78, Ring.RadialThick * 0.78, CrownTop,
							FMath::Min(MaxShellX - CrownTop, 110.), SegRot,
							(RingIdx == 0) ? RelMistAshlar : RelLimestone, CrownFinish, RelConcrete, 1, true);
					}
					if (Ring.bGoldTrim)
					{
						const double GY = Ring.CY + CA * InnerRimR;
						const double GZ = Ring.CZ + SA * InnerRimR;
						if (FMath::Abs(GY) <= H - 900. && FMath::Abs(GZ) <= H - 900.
							&& (Face >= 4 || FMath::Abs(GZ) >= LipOuterZ + 220.))
						{
							Out.AddBox(Frame, RelGold, {CrownTop + 15., GY, GZ}, {24., RimLen, 140.}, false, SegRot);
						}
					}
				}
			}

			// Layer 4 — Cross-trench monolithic buttresses with Perlin relief and stepped vertical flute plates.
			if (Face < 4)
			{
				for (int32 BI = 0; BI < 3; ++BI)
				{
					const double BY = ButtressY[Face][BI];
					if (IsInsideAnyRift(BY, LipOuterZ + 550., 600.) || IsInsideAnyRift(BY, -(LipOuterZ + 550.), 600.))
					{
						continue;
					}
					const double PierW = 1500. + 600. * FaceRng.FRand();
					const double TopZ = 7800. + 5700. * FaceRng.FRand();
					const double SpanZ = TopZ - LipOuterZ;
					const double MidZ = (TopZ + LipOuterZ) * .5;
					for (double SZ : {-1., 1.})
					{
						const double PierTop = 39660. + 260. * SampleFaceRelief(BY, SZ * MidZ, 12000.);
						Out.AddRelief(Frame, Face, RelMistAshlar,
							{(38800. + PierTop) * .5, BY, SZ * MidZ}, {PierTop - 38800., PierW, SpanZ});
						// Asymmetric Sanctum-style vertical flute plates along the buttress length
						const int32 Bays = 2;
						const double BayH = SpanZ / Bays;
						for (int32 K = 0; K < Bays; ++K)
						{
							const double S = FaceRng.RandRange(0, 1) ? 1. : -1.;
							const double BCZ = SZ * (LipOuterZ + (K + .5) * BayH);
							const double L = BayH * FaceRng.FRandRange(0.66f, 0.90f);
							const double FluteTop = FMath::Min(MaxShellX, PierTop + 130. * FaceRng.FRandRange(0.5f, 1.f));
							if (FluteTop - PierTop >= 20.)
							{
								Out.AddRelief(Frame, Face, RelIvory,
									{(PierTop + FluteTop) * .5, BY - S * PierW * 0.16, BCZ},
									{FluteTop - PierTop, PierW * 0.56, L});
								Out.AddRelief(Frame, Face, RelLimestone,
									{(PierTop + FMath::Lerp(PierTop, FluteTop, 0.62)) * .5, BY + S * PierW * 0.30, BCZ - SZ * L * 0.16},
									{FMath::Max(16., (FluteTop - PierTop) * 0.62), PierW * 0.24, L * 0.62});
							}
						}
						Out.AddBox(Frame, RelGold, {FMath::Min(MaxShellX + 12., PierTop + 140.), BY, SZ * MidZ}, {14., 56., SpanZ - 400.});
					}
				}
			}

			// Interrupted edge inlays converge on the docking face, broken cleanly across cross-face rift mouths.
			for (int32 S : {-1, 1})
			{
				if (Face < 4)
				{
					for (double SZ : {-1., 1.})
					{
						const double Z0 = SZ > 0. ? LipOuterZ : -(H - 400.);
						const double Z1 = SZ > 0. ? (H - 400.) : -LipOuterZ;
						for (const auto& Sp : CarveIntervalsByRifts(Z0, Z1, true, S * 39780., 240.))
						{
							const double Len = Sp.Value - Sp.Key;
							if (Len > 120.)
							{
								Out.AddBox(Frame, RelGold, {H + 2, S * 39780., (Sp.Key + Sp.Value) * .5}, {5, 65, Len});
							}
						}
					}
					// Crisp continuous solid lip trims outline the 15 m equatorial ring trench from space.
					Out.AddBox(Frame, RelGold, {H - 140, 0, S * (TH + 350.)}, {280, 2 * H - 800, 700}, true);
					Out.AddBox(Frame, RelGold, {H + 4, 0, S * (TH + 48.)}, {20, 2 * H - 800, 76});
				}
				else
				{
					for (const auto& Sp : CarveIntervalsByRifts(-39000., 39000., true, S * 39780., 240.))
					{
						const double Len = Sp.Value - Sp.Key;
						if (Len > 120.)
						{
							Out.AddBox(Frame, RelGold, {H + 2, S * 39780., (Sp.Key + Sp.Value) * .5}, {5, 65, Len});
						}
					}
				}
				if (Face >= 2)
				{
					for (const auto& Sp : CarveIntervalsByRifts(-36500., 36500., false, S * 39780., 240.))
					{
						const double Len = Sp.Value - Sp.Key;
						if (Len > 120.)
						{
							Out.AddBox(Frame, RelViolet, {H + 6, (Sp.Key + Sp.Value) * .5, S * 39780.}, {12, Len, 38});
						}
					}
				}
				if (!Face)
				{
					const double Z0 = S > 0 ? LipOuterZ : -(H - 400.);
					const double Z1 = S > 0 ? (H - 400.) : -LipOuterZ;
					for (const auto& Sp : CarveIntervalsByRifts(Z0, Z1, true, 0., 240.))
					{
						const double Len = Sp.Value - Sp.Key;
						if (Len > 120.)
						{
							Out.AddBox(Frame, RelViolet, {H - 12, 0, (Sp.Key + Sp.Value) * .5}, {24, 94, Len});
						}
					}
					// Mark the 88 m wide entrance bay above/below the 15 m trench without blocking the walkway.
					Out.AddBox(Frame, RelCyan, {H + 6, 0, S * (TH + 58.)}, {36, B * 2., 108});
				}
			}
		}
	}

	void AppendReliquaryRing(FRelGeometryBuffer& Out)
	{
		// Continuous 15 m tall square ring trench wrapping the inner core [-CoreHalf, +CoreHalf]
		// between Z = -RingHalfHeight (-750) and Z = +RingHalfHeight (+750).
		constexpr double C = FOrbitalReliquary::CoreHalf;
		constexpr double O = FOrbitalReliquary::RingDeckOuter;
		constexpr double B = FOrbitalReliquary::BayHalf;
		constexpr double TH = FOrbitalReliquary::RingHalfHeight;
		constexpr double DeckZ = FOrbitalReliquary::RingDeckZ;
		constexpr double CeilZ = FOrbitalReliquary::RingCeilZ;
		constexpr double TrackR = FOrbitalReliquary::RingCenterLine;
		constexpr double Mid = (C + O) * .5;
		constexpr double Span = O - C;
		constexpr double WallT = FOrbitalReliquary::CoreWallThick;
		const FTransform Id = FTransform::Identity;

		struct FSlabRect { FVector Center; double SX; double SY; };
		const FSlabRect Slabs[4] = {
			{ {-Mid, 0., 0.}, Span, C * 2. },
			{ { Mid, 0., 0.}, Span, C * 2. },
			{ { 0.,  Mid, 0.}, O * 2., Span },
			{ { 0., -Mid, 0.}, O * 2., Span }
		};
		for (const FSlabRect& R : Slabs)
		{
			Out.AddBox(Id, RelIvory, {R.Center.X, R.Center.Y, DeckZ - 90.}, {R.SX, R.SY, 180.}, true);
			Out.AddBox(Id, RelConcrete, {R.Center.X, R.Center.Y, CeilZ + 90.}, {R.SX, R.SY, 180.}, true);
		}

		// Non-overlapping square guiding strips around the ring centerline lead from any exit back to the entrance.
		for (double Offset : {-1120., 1120.})
		{
			const double R = TrackR + Offset;
			for (int32 S : {-1, 1})
			{
				Out.AddBox(Id, RelGold, {S * R, 0., DeckZ + 1.}, {28., (R - 14.) * 2., 2.});
				Out.AddBox(Id, RelGold, {0., S * R, DeckZ + 1.}, {(R + 14.) * 2., 28., 2.});
			}
		}
		for (int32 S : {-1, 1})
		{
			Out.AddBox(Id, RelCyan, {S * TrackR, 0., DeckZ + 1.2}, {12., (TrackR - 6.) * 2., 2.4});
			Out.AddBox(Id, RelCyan, {0., S * TrackR, DeckZ + 1.2}, {(TrackR + 6.) * 2., 12., 2.4});
		}

		// Permanent -X inner core walls flanking the central 88 m entrance bay (|Y| in [B, C]).
		for (int32 S : {-1, 1})
		{
			Out.AddBox(Id, RelLimestone, {-C + WallT * .5, S * (B + C) * .5, 0.}, {WallT, C - B, TH * 2.}, true);
			for (double PY : {13200., 22000.})
			{
				Out.AddBox(Id, RelIvory, {-C - 110., S * PY, 0.}, {220., 480., TH * 2.}, true);
				Out.AddBox(Id, RelViolet, {-C - 230., S * PY, 0.}, {25., 82., TH * 2. - 90.});
			}
		}

		// Corner and mid-side non-shadowing lights placed inside the 15 m ring canyon (11 m above floor).
		const FLinearColor RingTint(.64f, .78f, 1.f);
		for (int32 SX : {-1, 1})
		for (int32 SY : {-1, 1})
		{
			Out.AddLight({SX * TrackR, SY * TrackR, DeckZ + 1100.}, RingTint, 6.f, 22000.f);
		}
		const FVector MidLights[] = {
			{ TrackR, 0., DeckZ + 1100.},
			{ 0.,  TrackR, DeckZ + 1100.},
			{ 0., -TrackR, DeckZ + 1100.},
			{-TrackR,  16000., DeckZ + 1100.},
			{-TrackR, -16000., DeckZ + 1100.}
		};
		for (const FVector& Pos : MidLights)
		{
			Out.AddLight(Pos, RingTint, 6.f, 20000.f);
		}
	}

	void AppendReliquaryDock(FRelGeometryBuffer& Out)
	{
		constexpr double B = FOrbitalReliquary::BayHalf;
		constexpr double TH = FOrbitalReliquary::RingHalfHeight;
		constexpr double End = FOrbitalReliquary::BulkheadX;
		constexpr double W = ER::Sanctum::DoorHalf, D = ER::Sanctum::DoorHeight;
		constexpr double DeckZ = FOrbitalReliquary::RingDeckZ;
		constexpr double TrackR = FOrbitalReliquary::RingCenterLine;
		const double Stop = FOrbitalReliquary::Arrival().X - 3000.; // fixed Arrival half-width
		const FTransform Id = FTransform::Identity;

		// Entrance bulkhead stands 1.6 m proud of the flanking -X trench walls.
		Out.AddBox(Id, RelLimestone, {End - 80, 0, D * .5}, {160, B * 2, 2 * TH - D}, true);
		for (int32 S : {-1, 1})
		{
			Out.AddBox(Id, RelLimestone, {End - 80, S * (B + W) * .5, DeckZ + D * .5}, {160, B - W, D}, true);
			// Monumental bay boundary piers flush against the bulkhead face.
			Out.AddBox(Id, RelIvory, {End - 220, S * (B - 140), 0}, {280, 280, 2 * TH}, true);
			Out.AddBox(Id, RelViolet, {End - 370, S * (B - 140), 0}, {24, 82, TH * 2. - 90.});
			// Inner doorway framing sized cleanly to the 6 m trench height.
			Out.AddBox(Id, RelIvory, {End - 200, S * 565., 0.}, {80, 380, 2 * TH});
			Out.AddBox(Id, RelCyan, {End - 245, S * 388., 0.}, {12, 32, 2 * TH - 40.});
			// T-junction guide strips linking the ring centerline directly into the entrance door.
			Out.AddBox(Id, RelGold, {(-TrackR + End) * .5, S * 1120., DeckZ + 1.}, {TrackR + End, 28, 2});
			Out.AddBox(Id, RelCyan, {(-TrackR + End) * .5, S * 248., DeckZ + 1.2}, {TrackR + End, 7, 2.4});
		}
		// Overhead ceiling ribs flush with the 15 m ceiling (80 cm deep, leaving 14.2 m headroom).
		for (int32 I = 0; I < 6; ++I)
		{
			const double X = -FOrbitalReliquary::RingDeckOuter + 900. + I * 1450.;
			Out.AddBox(Id, RelIvory, {X, 0., TH - 40.}, {232., (B - 280.) * 2., 80.}, true);
		}
		// Reuse the exact door cross-section all the way to the first room.
		const double C = (End + Stop) * .5;
		Out.AddBox(Id, RelIvory, {C, 0, DeckZ - 50}, {Stop - End, 2 * W + 200, 100}, true);
		Out.AddBox(Id, RelConcrete, {C, 0, DeckZ + D + 50}, {Stop - End, 2 * W + 200, 100}, true);
		for (int32 S : {-1, 1})
		{
			Out.AddBox(Id, RelLimestone, {C, S * (W + 50), DeckZ + D * .5}, {Stop - End, 100, D}, true);
			Out.AddBox(Id, RelCyan, {C, S * (W - 6), DeckZ + 35}, {Stop - End, 12, 6});
		}
		for (int32 I = 0; I < 6; ++I)
		{
			Out.AddBox(Id, RelIvory, {End + 250 + 500 * I, 0, DeckZ + D - 12}, {35, W * 2., 24});
		}

		for (double X : {-36500., -31400., -27500.})
		{
			const bool bHall = X > End;
			Out.AddLight({X, 0., DeckZ + (bHall ? 360. : 1100.)}, FLinearColor(.66f, .79f, 1.f),
				bHall ? 3.f : 6.f, bHall ? 2100.f : 4900.f);
		}
		// Minimalist plinth anchoring the entrance Boss-wake cube (no collision so walking/docking never snags).
		const FVector WakeBase = FOrbitalReliquary::WakeCubePos();
		Out.AddBox(Id, RelIvory, {WakeBase.X, WakeBase.Y, DeckZ + 8.}, {180., 180., 16.}, false);
		Out.AddBox(Id, RelBasalt, {WakeBase.X, WakeBase.Y, DeckZ + 20.}, {120., 120., 8.}, false);
	}

	void AppendInnerCoreWalls(
		int32 ExitFace,
		double ExitCoord,
		TArray<FTransform>& OutSolidBasalt,
		TArray<FTransform>& OutSolidIvory,
		TArray<FTransform>& OutVioletDetails)
	{
		constexpr double C = FOrbitalReliquary::CoreHalf;
		constexpr double TH = FOrbitalReliquary::RingHalfHeight;
		constexpr double T = FOrbitalReliquary::CoreWallThick;
		constexpr double W = ER::Sanctum::DoorHalf;
		constexpr double D = ER::Sanctum::DoorHeight;
		auto AddWallBox = [](TArray<FTransform>& Arr, const FVector& Center, const FVector& Size, const FQuat& Rot = FQuat::Identity)
		{
			Arr.Emplace(Rot, Center, Size * .01);
		};

		// Build +X (Face 1), +Y (Face 2), and -Y (Face 3) inner core walls.
		for (int32 Face : {1, 2, 3})
		{
			const bool bIsX = (Face == 1);
			const double Sign = (Face == 3) ? -1. : 1.;
			const double MaxAlong = bIsX ? C : (C - T);
			const double WallCoord = Sign * (C - T * .5);
			const FQuat Rot = bIsX ? FQuat::Identity : FRotator(0., 90., 0.).Quaternion();

			auto EmitWallSegment = [&](double A0, double A1, double Z0, double Z1)
			{
				if (A1 <= A0 || Z1 <= Z0) return;
				const double AlongMid = (A0 + A1) * .5;
				const double ZMid = (Z0 + Z1) * .5;
				const FVector Center = bIsX ? FVector(WallCoord, AlongMid, ZMid) : FVector(AlongMid, WallCoord, ZMid);
				AddWallBox(OutSolidBasalt, Center, {T, A1 - A0, Z1 - Z0}, Rot);
			};

			if (Face == ExitFace)
			{
				EmitWallSegment(-MaxAlong, ExitCoord - W, -TH, TH);
				EmitWallSegment(ExitCoord + W, MaxAlong, -TH, TH);
				EmitWallSegment(ExitCoord - W, ExitCoord + W, -TH + D, TH);
			}
			else
			{
				EmitWallSegment(-MaxAlong, MaxAlong, -TH, TH);
			}

			for (double Along : {-22000., -13200., -4400., 4400., 13200., 22000.})
			{
				const FVector PilCenter = bIsX
					? FVector(Sign * (C + 110.), Along, 0.)
					: FVector(Along, Sign * (C + 110.), 0.);
				const FVector StripCenter = bIsX
					? FVector(Sign * (C + 230.), Along, 0.)
					: FVector(Along, Sign * (C + 230.), 0.);
				AddWallBox(OutSolidIvory, PilCenter, {220., 480., TH * 2.}, Rot);
				AddWallBox(OutVioletDetails, StripCenter, {25., 82., TH * 2. - 90.}, Rot);
			}
		}
	}

	void EmitReliquaryGeometry(
		AActor* Owner,
		USceneComponent* Parent,
		UStaticMesh* Cube,
		const FOrbitalReliquary::FMaterials& RelMats,
		const FRelGeometryBuffer& Geom,
		bool bEditorPreview,
		TArray<TObjectPtr<USceneComponent>>* OutPreviewComponents,
		TArray<FOrbitalReliquary::FShellReliefSector>* OutReliefSectors)
	{
		if (!Owner || !Parent || !Cube) return;
		auto TrackPreview = [&](USceneComponent* Comp)
		{
			if (OutPreviewComponents && Comp) OutPreviewComponents->Add(Comp);
		};

		int32 Batches = 0, Instances = 0, Blocking = 0, ReliefInstances = 0;
		for (int32 I = 0; I < RelFinishCount; ++I)
		{
			UMaterialInterface* Mat = GetMaterialByFinish(RelMats, static_cast<ERelFinish>(I));
			const bool bCastShadow = IsSolidShadowFinish(static_cast<ERelFinish>(I));
			for (bool bSolid : {false, true})
			{
				const TArray<FTransform>& Parts = bSolid ? Geom.Solids[I] : Geom.Details[I];
				if (Parts.IsEmpty()) continue;
				const bool bActualSolid = bSolid && !bEditorPreview;
				TrackPreview(AddBoxBatch(Owner, Parent, Cube, Mat, Parts, bActualSolid, bCastShadow, bEditorPreview));
				++Batches;
				Instances += Parts.Num();
				if (bActualSolid) Blocking += Parts.Num();
			}
		}

		// Emit Brutalist fractal relief sectors across the 4 gray-white architectural finishes.
		// At runtime they stay collision-capable and stream their Chaos bodies active within 240 m of LocalViewer.
		auto EmitReliefArray = [&](const FRelReliefBatch* Arr, int32 Count, ERelFinish Finish)
		{
			UMaterialInterface* Mat = GetMaterialByFinish(RelMats, Finish);
			for (int32 I = 0; I < Count; ++I)
			{
				const FRelReliefBatch& Sector = Arr[I];
				if (Sector.Transforms.IsEmpty()) continue;
				UOrbitalLocalISM* Batch = AddBoxBatch(
					Owner, Parent, Cube, Mat, Sector.Transforms,
					!bEditorPreview, true, bEditorPreview,
					!bEditorPreview, &Sector.LocalBounds);
				TrackPreview(Batch);
				if (OutReliefSectors && Batch)
				{
					OutReliefSectors->Add({Batch, Sector.LocalBounds, false});
				}
				++Batches;
				Instances += Sector.Transforms.Num();
				ReliefInstances += Sector.Transforms.Num();
			}
		};
		for (int32 F = 0; F < GReliefFinishCount; ++F)
		{
			EmitReliefArray(Geom.ReliefSectors[F], GTotalReliefSectors, static_cast<ERelFinish>(F));
		}

		for (const FRelLightSpec& L : Geom.Lights)
		{
			TrackPreview(AddLocalLight(Owner, Parent, L.Pos, L.Color, L.Intensity, L.Radius, bEditorPreview));
		}

		if (!bEditorPreview)
		{
			UE_LOG(LogERWFC, Log, TEXT("[Orbital] Body=%s ISM batches=%d instances=%d solid=%d relief=%d"),
				*GetNameSafe(Owner), Batches, Instances, Blocking, ReliefInstances);
		}
	}

	void BuildReliquaryMaterials(FOrbitalReliquary::FMaterials& OutMats, UObject* Outer, const FOrbitalReliquary::FMaterials* SharedAccents = nullptr)
	{
		auto MakeTintMID = [Outer](const TCHAR* Path, const FLinearColor& Tint, float Roughness = -1.f) -> UMaterialInterface*
		{
			UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, Path);
			if (!Base) return nullptr;
			UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base, Outer);
			MID->SetVectorParameterValue(TEXT("Tint"), Tint);
			if (Roughness >= 0.f) MID->SetScalarParameterValue(TEXT("Roughness"), Roughness);
			return MID;
		};
		auto MakeGlowMID = [Outer](const FLinearColor& Hue, float Strength = 2.65f) -> UMaterialInterface*
		{
			UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow"));
			if (!Base) return nullptr;
			UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base, Outer);
			MID->SetVectorParameterValue(TEXT("ColorA"), Hue);
			MID->SetVectorParameterValue(TEXT("ColorB"), Hue * .65f);
			MID->SetScalarParameterValue(TEXT("EmissiveStrength"), Strength);
			MID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
			return MID;
		};
		OutMats.Ivory      = MakeTintMID(TEXT("/Game/Orbital/Materials/M_OrbitalPrecast.M_OrbitalPrecast"), {0.77f, 0.765f, 0.745f});
		OutMats.Limestone  = MakeTintMID(TEXT("/Game/Orbital/Materials/M_OrbitalPrecast.M_OrbitalPrecast"), {0.58f, 0.59f, 0.605f});
		OutMats.MistAshlar = MakeTintMID(TEXT("/Game/Orbital/Materials/M_OrbitalAshlar.M_OrbitalAshlar"),   {0.66f, 0.68f, 0.71f}, 0.42f);
		OutMats.Concrete   = MakeTintMID(TEXT("/Game/Orbital/Materials/M_OrbitalAshlar.M_OrbitalAshlar"),   {0.39f, 0.41f, 0.44f}, 0.50f);
		OutMats.Basalt     = MakeTintMID(TEXT("/Game/Orbital/Materials/M_OrbitalAshlar.M_OrbitalAshlar"),   {0.14f, 0.16f, 0.19f}, 0.36f);
		if (SharedAccents)
		{
			OutMats.Gold   = SharedAccents->Gold;
			OutMats.Cyan   = SharedAccents->Cyan;
			OutMats.Violet = SharedAccents->Violet;
			OutMats.Mint   = SharedAccents->Mint;
			OutMats.Amber  = SharedAccents->Amber;
		}
		else
		{
			OutMats.Gold   = MakeTintMID(TEXT("/Game/Orbital/Materials/M_OrbitalInlay.M_OrbitalInlay"), {.56f, .37f, .16f});
			OutMats.Cyan   = MakeGlowMID({.14f, .8f, 1.f});
			OutMats.Violet = MakeGlowMID({.64f, .42f, 1.f});
			OutMats.Mint   = MakeGlowMID({.19f, .96f, .67f});
			OutMats.Amber  = MakeGlowMID({1.f, .48f, .09f});
		}
	}

	AActor* SpawnPivotChildActor(AOrbitalOrbitPivot* Host)
	{
		if (!Host || !Host->GetWorld()) return nullptr;
		FActorSpawnParameters Params;
		Params.Owner = Host;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* Actor = Host->GetWorld()->SpawnActor<AActor>(Params);
		if (!Actor) return nullptr;
		auto* Root = NewObject<USceneComponent>(Actor);
		Actor->SetRootComponent(Root);
		Root->SetMobility(EComponentMobility::Movable);
		Root->SetupAttachment(Host->GetRootComponent());
		Root->SetRelativeTransform(FTransform::Identity);
		Root->RegisterComponent();
		return Actor;
	}

	UStaticMeshComponent* SpawnShutterComponent(
		AOrbitalOrbitPivot* Host,
		UStaticMesh* Cube,
		UMaterialInterface* Mat)
	{
		auto* Comp = NewObject<UStaticMeshComponent>(Host);
		Comp->SetupAttachment(Host->GetRootComponent());
		Comp->SetMobility(EComponentMobility::Movable);
		Comp->SetStaticMesh(Cube);
		Comp->SetMaterial(0, Mat);
		Comp->SetCanEverAffectNavigation(false);
		Comp->SetGenerateOverlapEvents(false);
		Comp->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Comp->RegisterComponent();
		return Comp;
	}

	void SetShutterState(UStaticMeshComponent* Comp, bool bClosed)
	{
		if (!Comp) return;
		Comp->SetVisibility(bClosed);
		Comp->SetCollisionEnabled(bClosed ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	}
}

FOrbitalKeplerOrbit FOrbitalReliquary::MakeDefaultOrbit()
{
	FOrbitalKeplerOrbit Fifth;
	Fifth.OrbitIndex = 5;
	Fifth.SemiMajorAxis = 4450000.;
	Fifth.OrbitalPeriodSeconds = 6600.f;
	Fifth.Eccentricity = .025f;
	Fifth.InclinationDeg = 4.f;
	Fifth.InitialMeanAnomalyDeg = 242.f;
	Fifth.AttitudeOffset = FRotator(0.f, 245.f, 0.f);
	Fifth.AxialSpinDegPerSec = 0.f;
	return Fifth;
}

void FOrbitalBuilder::BuildReliquary(int32 Seed, const FOrbitalKeplerOrbit& Orbit, const FTransform& InitialPose, AOrbitalReliquaryActor* PlacedActor)
{
	AOrbitalOrbitPivot* Pivot = SpawnPivot(InitialPose);
	if (!Pivot) return;
	BeginBodyBuild(Pivot);

	float GravityScale = FOrbitalReliquary::DefaultGravityScale;
	float GravityFalloffStartHalf = FOrbitalReliquary::DefaultGravityFalloffStartHalf;
	float GravityOuterHalf = FOrbitalReliquary::DefaultGravityOuterHalf;
	if (PlacedActor)
	{
		PlacedActor->ConsumeForRuntime();
		GravityScale = FMath::Max(0.1f, PlacedActor->GravityScale);
		GravityOuterHalf = FMath::Max(float(FOrbitalReliquary::Half) + 1000.f, PlacedActor->GravityOuterHalf);
		GravityFalloffStartHalf = FMath::Clamp(PlacedActor->GravityFalloffStartHalf,
			float(FOrbitalReliquary::Half), GravityOuterHalf - 100.f);
		PlacedActor->SetActorLocationAndRotation(
			InitialPose.GetLocation(), InitialPose.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
		PlacedActor->AttachToActor(Pivot, FAttachmentTransformRules::KeepWorldTransform);
	}

	FOrbitalReliquary::FMaterials SharedAccents;
	SharedAccents.Gold = Materials[Gold];
	SharedAccents.Cyan = Materials[Cyan];
	SharedAccents.Violet = Materials[Violet];
	SharedAccents.Mint = Materials[Mint];
	SharedAccents.Amber = Materials[Amber];
	FOrbitalReliquary::FMaterials RelMats;
	BuildReliquaryMaterials(RelMats, Pivot, &SharedAccents);

	auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	FRelGeometryBuffer Geom;
	AppendReliquaryShell(Geom);
	AppendReliquaryRing(Geom);
	AppendReliquaryDock(Geom);
	TArray<FOrbitalReliquary::FShellReliefSector> ReliefSectors;
	EmitReliquaryGeometry(Pivot, Pivot->GetRootComponent(), Cube, RelMats, Geom, false, nullptr, &ReliefSectors);

	FOrbitalBodyRuntime Body;
	Body.BodyIndex = Stage.Bodies.Num();
	Body.BodyKind = EOrbitalBodyKind::Reliquary;
	Body.Label = TEXT("圣匣");
	Body.AccentColor = FLinearColor(.82f, .72f, 1.f);
	Body.Orbit = Orbit;
	Body.Pivot = Pivot;
	Body.PrimaryActor = PlacedActor ? static_cast<AActor*>(PlacedActor) : static_cast<AActor*>(Pivot);
	Body.FrameCaptureRadius = FOrbitalReliquary::ComputeFrameCaptureRadius(GravityOuterHalf);

	// PrimaryZone covers strictly the inner core ([-CoreHalf, +CoreHalf] across X/Y,
	// including all rooms, pits and the post-clear exit tunnel). The -X entrance bay
	// inside the 15 m trench is served seamlessly by RingZones[0] (100 cm overlap).
	constexpr double C = FOrbitalReliquary::CoreHalf;
	constexpr double GravOuter = FOrbitalReliquary::RingGravOuter;
	Frame = FTransform(FVector(0., 0., 1500.));
	if (AOrbitalGravityZone* Field = Zone())
	{
		Field->ConfigureZone({C, C, 10500.}, -FVector::UpVector, GravityScale, 40, Body.Label, Body.AccentColor);
		Body.PrimaryZone = Field;
		Body.Zones.Add(Field);
	}

	// Four overlapping directional slabs carry full -Z gravity across 100% of the
	// 15 m square ring trench floor and outer sill (28900..40000), strictly within
	// the open vertical interior (Z=-749.5..749.5) and stopping flush at the outer
	// facade so exterior walls and the lower gold lip only ever feel CubeSurface gravity.
	constexpr double Inner = C - 100.;
	constexpr double Mid = (Inner + GravOuter) * .5;
	constexpr double ThickHalf = (GravOuter - Inner) * .5;
	constexpr double RingZ = 0.;
	constexpr double RingHalfZ = FOrbitalReliquary::RingHalfHeight - 0.5;
	const struct { FVector Center; FVector Extent; } RingZones[4] = {
		{ {-Mid, 0., RingZ}, {ThickHalf, GravOuter, RingHalfZ} },
		{ { Mid, 0., RingZ}, {ThickHalf, GravOuter, RingHalfZ} },
		{ { 0.,  Mid, RingZ}, {GravOuter, ThickHalf, RingHalfZ} },
		{ { 0., -Mid, RingZ}, {GravOuter, ThickHalf, RingHalfZ} }
	};
	for (const auto& Spec : RingZones)
	{
		Frame = FTransform(Spec.Center);
		if (AOrbitalGravityZone* RingZone = Zone())
		{
			RingZone->ConfigureZone(Spec.Extent, -FVector::UpVector, GravityScale, 35, Body.Label, Body.AccentColor);
			Body.Zones.Add(RingZone);
		}
	}

	// Six-face exterior cube gravity (Priority 20 < Ring 35 < Primary 40).
	// Leaves the open 15 m equatorial trench mouth to the ring deck slabs,
	// maintains full strength up to GravityFalloffStartHalf, then fades smoothly to 0 at GravityOuterHalf.
	Frame = FTransform::Identity;
	if (AOrbitalGravityZone* CubeZone = Zone())
	{
		CubeZone->ConfigureCubeSurfaceZone(
			36500.f,
			float(FOrbitalReliquary::Half),
			GravityOuterHalf,
			float(FOrbitalReliquary::RingHalfHeight),
			GravityScale,
			20,
			Body.Label,
			Body.AccentColor,
			GravityFalloffStartHalf);
		Body.Zones.Add(CubeZone);
	}
	Stage.Bodies.Add(MoveTemp(Body));
	Frame = FTransform::Identity;

	// Only used while staging geometry. Its collision and visibility change together.
	auto* Door = SpawnShutterComponent(Pivot, Cube, Materials[Gold]);
	Door->SetRelativeLocation({FOrbitalReliquary::BulkheadX, 0., FOrbitalReliquary::RingDeckZ + ER::Sanctum::DoorHeight * .5});
	Door->SetRelativeScale3D({.8, ER::Sanctum::DoorHalf * .02, ER::Sanctum::DoorHeight * .01});

	Stage.Reliquary.SetShellReliefSectors(MoveTemp(ReliefSectors));
	Stage.Reliquary.Initialize(*Pivot, *Door, Seed, RelMats, PlacedActor);
	if (AOrbitalSpiderBoss* Boss = Stage.Reliquary.GetSpiderBoss())
	{
		Boss->AddTickPrerequisiteActor(&Stage);
	}
}

FOrbitalReliquary::FExitPlan FOrbitalReliquary::PlanExit(const ER::Sanctum::FFloor& Plan)
{
	FExitPlan Result;
	if (!Plan.Rooms.IsValidIndex(Plan.Exit)) return Result;
	const auto& Gate = Plan.Rooms[Plan.Exit];
	const FVector GateCenter = Arrival() + Gate.Center();
	const double GateHalf = Gate.Half;

	// Independent RNG stream so the floor graph and exterior relief stay untouched.
	FRandomStream Rng(Plan.Seed ^ 0x5E71C3B);
	static constexpr double BayCenters[5] = {-17600., -8800., 0., 8800., 17600.};

	Result.Face = 1 + Rng.RandRange(0, 2); // +X (1), +Y (2), or -Y (3)
	Result.TrenchCoord = BayCenters[Rng.RandRange(0, 4)];

	// Leave Gate's monumental +X Eclipse altar intact by opening a side wall (+Y or -Y).
	if (Result.Face == 2) Result.GateWallDir = 1;
	else if (Result.Face == 3) Result.GateWallDir = 3;
	else Result.GateWallDir = Rng.RandRange(0, 1) ? 1 : 3;

	const double SY = (Result.GateWallDir == 1) ? 1. : -1.;
	const FVector Start(GateCenter.X, GateCenter.Y + SY * GateHalf, RingDeckZ);
	Result.Waypoints.Add(Start);

	if (Result.Face == 2 || Result.Face == 3)
	{
		// |Y| = 25600 clears every possible room (max |Y| <= 22520) by > 30 m
		// and the trench inner wall (28840) by > 32 m. Every bay center is >= 38 m
		// away from GateCenter.X (4600 or 13800), so all three legs stay generous.
		const double TurnY = SY * 25600.;
		Result.Waypoints.Emplace(Start.X, TurnY, RingDeckZ);
		Result.Waypoints.Emplace(Result.TrenchCoord, TurnY, RingDeckZ);
		Result.Waypoints.Emplace(Result.TrenchCoord, SY * CoreHalf, RingDeckZ);
	}
	else
	{
		// Gate is always at the maximum X cell, and TurnX = 23400 clears Gate's
		// east outer wall (<= 17920) by > 54 m and the +X trench wall (28840) by > 54 m.
		constexpr double TurnX = 23400.;
		const double StepY = Start.Y + SY * 1800.;
		Result.Waypoints.Emplace(Start.X, StepY, RingDeckZ);
		Result.Waypoints.Emplace(TurnX, StepY, RingDeckZ);
		Result.Waypoints.Emplace(TurnX, Result.TrenchCoord, RingDeckZ);
		Result.Waypoints.Emplace(CoreHalf, Result.TrenchCoord, RingDeckZ);
	}
	return Result;
}

void FOrbitalReliquary::Initialize(AOrbitalOrbitPivot& Host, UStaticMeshComponent& Door, int32 Seed, const FMaterials& InMaterials, AOrbitalReliquaryActor* PlacedActor)
{
	Pivot = &Host;
	Shutter = &Door;
	Mats = InMaterials;
	Layout = ER::Sanctum::Generate(Seed);
	check(Layout.Check());
	check(Layout.Rooms[0].Hall == ER::Sanctum::EHall::Arrival && Layout.Rooms[0].Half == 3000);
	ExitPlan = PlanExit(Layout);
	check(ExitPlan.IsValid());
	bExitOpen = false;
	RebuildWallHost();

	// Simple floating wake cube at the entrance deck (press [F] to awaken the guardian Spider Boss).
	if (auto* Cube = UERAssetCatalog::Load<UStaticMesh>(&Host, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		auto* WakeCube = NewObject<UStaticMeshComponent>(&Host);
		WakeCube->SetupAttachment(Host.GetRootComponent());
		WakeCube->SetMobility(EComponentMobility::Movable);
		WakeCube->SetStaticMesh(Cube);
		WakeCube->SetRelativeLocation(WakeCubePos());
		WakeCube->SetRelativeScale3D(FVector(1.05));
		WakeCube->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		WakeCube->SetCanEverAffectNavigation(false);
		WakeCube->SetGenerateOverlapEvents(false);
		WakeCube->SetCastShadow(false);
		if (UMaterialInterface* GlowBase = UERAssetCatalog::Load<UMaterialInterface>(&Host, TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow")))
		{
			WakeCubeMID = UMaterialInstanceDynamic::Create(GlowBase, &Host);
			WakeCube->SetMaterial(0, WakeCubeMID.Get());
		}
		else if (Mats.Amber.IsValid())
		{
			WakeCube->SetMaterial(0, Mats.Amber.Get());
		}
		WakeCube->RegisterComponent();
		UERLightFilaments::Halo(WakeCube);
		WakeCubeMesh = WakeCube;

		WakeCubeLight = AddLocalLight(&Host, Host.GetRootComponent(), WakeCubePos() + FVector(0., 0., 45.),
			FLinearColor(1.f, .52f, .14f), 6.f, 1200.f);
	}

	// Spawn the colossal 6-legged Spider Boss dormant on the -X face directly above the entrance.
	if (UWorld* World = Host.GetWorld())
	{
		FActorSpawnParameters Params;
		Params.Owner = &Host;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AOrbitalSpiderBoss* Boss = World->SpawnActor<AOrbitalSpiderBoss>(Params))
		{
			AOrbitalSpiderBoss::FMaterials BossMats;
			BossMats.Ivory = Mats.Ivory.Get();
			BossMats.Basalt = Mats.Basalt.Get();
			BossMats.Gold = Mats.Gold.Get();
			BossMats.Cyan = Mats.Cyan.Get();
			BossMats.Violet = Mats.Violet.Get();
			BossMats.Amber = Mats.Amber.Get();
			Boss->InitializeBoss(Host, BossMats);
			Boss->OnDefeated.BindLambda([this]()
			{
				if (Pivot.IsValid())
				{
					SyncEntranceDoor();
					SyncWakeCubeVisual();
				}
			});
			SpiderBoss = Boss;
		}
	}

	InitializePillars(Host, PlacedActor);
	SyncWakeCubeVisual();
	SetOpen(false);
}

void FOrbitalReliquary::ClearPillars()
{
	if (UOrbitalPillarLinks* Links = PillarLinks.Get())
	{
		Links->DestroyComponent();
	}
	PillarLinks.Reset();
	if (!bUsingPlacedPillars)
	{
		for (const TWeakObjectPtr<AOrbitalReliquaryPillar>& WeakP : Pillars)
		{
			if (AOrbitalReliquaryPillar* P = WeakP.Get())
			{
				P->Destroy();
			}
		}
	}
	Pillars.Reset();
	bUsingPlacedPillars = false;
}

void FOrbitalReliquary::Shutdown()
{
	ClearPillars();
	if (AOrbitalSpiderBoss* Boss = SpiderBoss.Get())
	{
		Boss->OnDefeated.Unbind();
		Boss->Destroy();
	}
	SpiderBoss.Reset();
	DestroyExitTunnel();
	if (AActor* OldWall = WallHost.Get())
	{
		OldWall->Destroy();
	}
	WallHost.Reset();
	for (const TWeakObjectPtr<AActor>& WeakSec : Sections)
	{
		if (AActor* Sec = WeakSec.Get())
		{
			Sec->Destroy();
		}
	}
	Sections.Reset();
	CachedStructure.Reset();
	CachedStructureSeed = INDEX_NONE;
	PendingLayout.Reset();
	ShellReliefSectors.Reset();
	WakeCubeMesh.Reset();
	WakeCubeLight.Reset();
	WakeCubeMID.Reset();
	Shutter.Reset();
	ExitInnerShutter.Reset();
	ExitOuterShutter.Reset();
	Pivot.Reset();
	bLoading = false;
	bOpen = false;
	bExitOpen = false;
	CachedDoorClosed = -1;
	CachedWakeVisualMode = -1;
}

void FOrbitalReliquary::InitializePillars(AOrbitalOrbitPivot& Host, AOrbitalReliquaryActor* PlacedActor)
{
	using namespace OrbitalReliquaryLayout;
	ClearPillars();
	UWorld* World = Host.GetWorld();
	if (!World) return;

	const FOasisMaterials OasisMats = OrbitalOasisLayout::LoadMaterials(&Host);
	TArray<AOrbitalReliquaryPillar*> FoundPlaced;
	for (TActorIterator<AOrbitalReliquaryPillar> It(World); It; ++It)
	{
		AOrbitalReliquaryPillar* P = *It;
		if (!IsValid(P)) continue;
		const AActor* Parent = P->GetAttachParentActor();
		if (Parent == PlacedActor || Parent == &Host)
		{
			FoundPlaced.Add(P);
		}
	}

	TArray<FReliquaryPillarLinkNode> LinkNodes;
	LinkNodes.Reserve(PillarCount);
	Pillars.Reserve(PillarCount);

	int32 PerFace[NumFaces] = {};
	const FTransform HostT = Host.GetActorTransform();
	if (FoundPlaced.Num() == PillarCount)
	{
		for (AOrbitalReliquaryPillar* P : FoundPlaced)
		{
			const int32 F = DetectNearestFace(HostT.InverseTransformPosition(P->GetActorLocation()));
			++PerFace[F];
		}
	}
	bool bPlacedValid = (FoundPlaced.Num() == PillarCount);
	for (int32 F = 0; F < NumFaces; ++F)
	{
		if (PerFace[F] != PillarsPerFace) { bPlacedValid = false; break; }
	}

	if (bPlacedValid)
	{
		bUsingPlacedPillars = true;
		FoundPlaced.Sort([&HostT](const AOrbitalReliquaryPillar& A, const AOrbitalReliquaryPillar& B)
		{
			const int32 FaceA = DetectNearestFace(HostT.InverseTransformPosition(A.GetActorLocation()));
			const int32 FaceB = DetectNearestFace(HostT.InverseTransformPosition(B.GetActorLocation()));
			if (FaceA != FaceB) return FaceA < FaceB;
			return A.GetPillarIndex() < B.GetPillarIndex();
		});
		for (int32 I = 0; I < FoundPlaced.Num(); ++I)
		{
			AOrbitalReliquaryPillar* Pillar = FoundPlaced[I];
			Pillar->InitializePlacedPillar(Host, I, OasisMats);
			Pillars.Add(Pillar);
			LinkNodes.Add({ Pillar->GetFaceIndex(), Pillar->GetEmitterTetra() });
		}
	}
	else
	{
		bUsingPlacedPillars = false;
		FActorSpawnParameters Params;
		Params.Owner = &Host;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		for (int32 I = 0; I < PillarCount; ++I)
		{
			int32 FaceIdx = 0;
			int32 SlotIdx = 0;
			const FTransform LocalPose = ComputeDefaultPillarLocalTransform(I, FaceIdx, SlotIdx);
			if (AOrbitalReliquaryPillar* Pillar = World->SpawnActor<AOrbitalReliquaryPillar>(FVector::ZeroVector, FRotator::ZeroRotator, Params))
			{
				Pillar->InitializePillar(Host, I, FaceIdx, SlotIdx, LocalPose, OasisMats);
				Pillars.Add(Pillar);
				LinkNodes.Add({ FaceIdx, Pillar->GetEmitterTetra() });
			}
		}
	}

	if (LinkNodes.Num() == PillarCount)
	{
		PillarLinks = UOrbitalPillarLinks::CreateForReliquary(Host.GetRootComponent(), PlacedActor, LinkNodes, false);
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary pillars initialized count=%d placed=%d edges=%d overhead=%d"),
			Pillars.Num(), bUsingPlacedPillars ? 1 : 0,
			PillarLinks.IsValid() ? PillarLinks->GetTotalEdgeCount() : 0,
			PillarLinks.IsValid() ? PillarLinks->GetOverheadEdgeCount() : 0);
	}
}

void FOrbitalReliquary::SetShellReliefSectors(TArray<FShellReliefSector>&& InSectors)
{
	ShellReliefSectors = MoveTemp(InSectors);
}

int32 FOrbitalReliquary::GetActiveShellReliefSectorCount() const
{
	int32 Count = 0;
	for (const FShellReliefSector& Sector : ShellReliefSectors)
	{
		if (Sector.bCollisionActive && Sector.Batch.IsValid())
		{
			++Count;
		}
	}
	return Count;
}

void FOrbitalReliquary::UpdateShellReliefCollision(const FVector& LocalViewer, bool bForceSync)
{
	const double ActivateSq = FMath::Square(double(ShellColActivateDist));
	const double ReleaseSq = FMath::Square(double(ShellColReleaseDist));
	for (FShellReliefSector& Sector : ShellReliefSectors)
	{
		UOrbitalLocalISM* Batch = Sector.Batch.Get();
		if (!Batch || !Sector.LocalBounds.IsValid) continue;
		const double DistSq = Sector.LocalBounds.ComputeSquaredDistanceToPoint(LocalViewer);
		const bool bWant = Sector.bCollisionActive ? (DistSq <= ReleaseSq) : (DistSq <= ActivateSq);
		if (!bForceSync && bWant == Sector.bCollisionActive) continue;
		Sector.bCollisionActive = bWant;
		Batch->SetCollisionEnabled(bWant ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		Batch->RecreatePhysicsState();
	}
}

void FOrbitalReliquary::RebuildWallHost()
{
	if (AActor* Old = WallHost.Get()) Old->Destroy();
	WallHost.Reset();
	if (UStaticMeshComponent* OldInner = ExitInnerShutter.Get()) OldInner->DestroyComponent();
	ExitInnerShutter.Reset();
	if (UStaticMeshComponent* OldOuter = ExitOuterShutter.Get()) OldOuter->DestroyComponent();
	ExitOuterShutter.Reset();

	AOrbitalOrbitPivot* Host = Pivot.Get();
	if (!Host || !ExitPlan.IsValid()) return;
	auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube) return;

	AActor* Walls = SpawnPivotChildActor(Host);
	if (!Walls) return;
	WallHost = Walls;
	USceneComponent* Root = Walls->GetRootComponent();

	constexpr double T = CoreWallThick;
	constexpr double W = ER::Sanctum::DoorHalf;
	constexpr double D = ER::Sanctum::DoorHeight;

	TArray<FTransform> SolidBasalt, SolidIvory, VioletDetails;
	AppendInnerCoreWalls(ExitPlan.Face, ExitPlan.TrenchCoord, SolidBasalt, SolidIvory, VioletDetails);

	UMaterialInterface* WallMat = Mats.Limestone.IsValid() ? Mats.Limestone.Get() : Mats.Basalt.Get();
	AddBoxBatch(Walls, Root, Cube, WallMat, SolidBasalt, true, true);
	AddBoxBatch(Walls, Root, Cube, Mats.Ivory.Get(), SolidIvory, true, true);
	AddBoxBatch(Walls, Root, Cube, Mats.Violet.Get(), VioletDetails, false, false);

	// Inner shutter plugs Gate's side doorway (thickness 120 cm, flush with Gate wall).
	auto* Inner = SpawnShutterComponent(Host, Cube, Mats.Gold.Get());
	const FVector GateOut = ExitPlan.GateOutward();
	Inner->SetRelativeLocation(ExitPlan.GateDoorPoint() + GateOut * 60. + FVector(0., 0., D * .5));
	Inner->SetRelativeScale3D({W * .02, 1.2, D * .01});
	ExitInnerShutter = Inner;

	// Outer shutter plugs the trench bay aperture flush with the light-gray inner core wall.
	auto* Outer = SpawnShutterComponent(Host, Cube, WallMat);
	const FVector TrenchOut = ExitPlan.TrenchOutward();
	const bool bExitX = (ExitPlan.Face == 1);
	Outer->SetRelativeLocation(ExitPlan.TrenchMouth() - TrenchOut * (T * .5) + FVector(0., 0., D * .5));
	Outer->SetRelativeScale3D(bExitX ? FVector(T * .01, W * .02, D * .01) : FVector(W * .02, T * .01, D * .01));
	ExitOuterShutter = Outer;

	SyncExitShutters();
}

void FOrbitalReliquary::EnsureExitTunnel()
{
	if (ExitTunnelActor.IsValid() || !bOpen || !bExitOpen || !ExitPlan.IsValid()) return;
	AOrbitalOrbitPivot* Host = Pivot.Get();
	auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Host || !Cube) return;

	AActor* Tunnel = SpawnPivotChildActor(Host);
	if (!Tunnel) return;
	ExitTunnelActor = Tunnel;
	USceneComponent* Root = Tunnel->GetRootComponent();

	constexpr double W = ER::Sanctum::DoorHalf;
	constexpr double D = ER::Sanctum::DoorHeight;
	constexpr double WallT = 100.;
	constexpr double HW = W + WallT;
	constexpr double DeckZ = RingDeckZ;
	constexpr double GateWallT = 120.;

	TArray<FTransform> SolidIvory, SolidBasalt, GoldDetails, CyanDetails, MintDetails;
	auto AddBox = [](TArray<FTransform>& Arr, const FVector& Center, const FVector& Size, const FQuat& Rot)
	{
		Arr.Emplace(Rot, Center, Size * .01);
	};

	const auto& Pts = ExitPlan.Waypoints;
	const int32 NumSegs = Pts.Num() - 1;
	for (int32 I = 0; I < NumSegs; ++I)
	{
		const FVector A = Pts[I];
		const FVector B = Pts[I + 1];
		const FVector Delta = B - A;
		const double TotalLen = Delta.Size();
		if (TotalLen <= KINDA_SMALL_NUMBER) continue;
		const FVector Dir = Delta / TotalLen;
		const FQuat Rot = Dir.Rotation().Quaternion();

		// Doorway thresholds flush inside Gate's 120 cm wall (start) and the 160 cm trench wall (end)
		// get floor/ceiling slabs matched exactly to DoorHalf so they never overlap the wall jambs.
		const double StartTrim = (I == 0) ? GateWallT : HW;
		const double EndTrim = (I == NumSegs - 1) ? CoreWallThick : HW;

		if (I == 0)
		{
			const FVector TCenter = A + Dir * (GateWallT * .5);
			AddBox(SolidIvory, TCenter + FVector(0., 0., -50.), {GateWallT, W * 2., 100.}, Rot);
			AddBox(SolidBasalt, TCenter + FVector(0., 0., D + 50.), {GateWallT, W * 2., 100.}, Rot);
		}
		if (I == NumSegs - 1)
		{
			const FVector TCenter = B - Dir * (CoreWallThick * .5);
			AddBox(SolidIvory, TCenter + FVector(0., 0., -50.), {CoreWallThick, W * 2., 100.}, Rot);
			AddBox(SolidBasalt, TCenter + FVector(0., 0., D + 50.), {CoreWallThick, W * 2., 100.}, Rot);
		}

		const double Span = TotalLen - StartTrim - EndTrim;
		if (Span > 1.)
		{
			const FVector Mid = A + Dir * (StartTrim + Span * .5);
			AddBox(SolidIvory, Mid + FVector(0., 0., -50.), {Span, HW * 2., 100.}, Rot);
			AddBox(SolidBasalt, Mid + FVector(0., 0., D + 50.), {Span, HW * 2., 100.}, Rot);
			for (double S : {-1., 1.})
			{
				const FVector Perp(-Dir.Y, Dir.X, 0.);
				AddBox(SolidBasalt, Mid + Perp * (S * (W + WallT * .5)) + FVector(0., 0., D * .5), {Span, WallT, D}, Rot);
				AddBox(CyanDetails, Mid + Perp * (S * (W - 6.)) + FVector(0., 0., 35.), {Span, 12., 6.}, Rot);
			}
			const int32 Ribs = FMath::Max(1, FMath::FloorToInt(Span / 500.));
			for (int32 K = 0; K < Ribs; ++K)
			{
				const double Offset = StartTrim + (K + .5) * (Span / Ribs);
				AddBox(GoldDetails, A + Dir * Offset + FVector(0., 0., D - 12.), {35., W * 2., 24.}, Rot);
			}
			const int32 Lights = FMath::Max(1, FMath::FloorToInt(Span / 3600.));
			for (int32 K = 0; K < Lights; ++K)
			{
				const double Offset = StartTrim + (K + .5) * (Span / Lights);
				AddLocalLight(Tunnel, Root, A + Dir * Offset + FVector(0., 0., 360.),
					FLinearColor(.72f, .96f, .86f), 3.4f, 2400.f);
			}
		}
	}

	// Watertight 90-degree corner nodes connecting adjacent orthogonal segments.
	for (int32 I = 1; I < NumSegs; ++I)
	{
		const FVector P = Pts[I];
		const FVector DIn = (Pts[I] - Pts[I - 1]).GetSafeNormal();
		const FVector DOut = (Pts[I + 1] - Pts[I]).GetSafeNormal();
		AddBox(SolidIvory, P + FVector(0., 0., -50.), {HW * 2., HW * 2., 100.}, FQuat::Identity);
		AddBox(SolidBasalt, P + FVector(0., 0., D + 50.), {HW * 2., HW * 2., 100.}, FQuat::Identity);
		const FQuat InRot = DIn.Rotation().Quaternion();
		const FQuat OutRot = DOut.Rotation().Quaternion();
		// Closed outer wall facing +DIn (full width), closed outer wall facing -DOut (trimmed to avoid corner overlap),
		// and the inner corner post between -DIn and +DOut.
		AddBox(SolidBasalt, P + DIn * (W + WallT * .5) + FVector(0., 0., D * .5), {WallT, HW * 2., D}, InRot);
		AddBox(SolidBasalt, P - DOut * (W + WallT * .5) - DIn * (WallT * .5) + FVector(0., 0., D * .5), {WallT, HW + W, D}, OutRot);
		AddBox(SolidBasalt, P - DIn * (W + WallT * .5) + DOut * (W + WallT * .5) + FVector(0., 0., D * .5), {WallT, WallT, D}, InRot);
		AddBox(MintDetails, P + FVector(0., 0., D - 10.), {280., 280., 16.}, FQuat::Identity);
		AddLocalLight(Tunnel, Root, P + FVector(0., 0., 360.), FLinearColor(1.f, .86f, .58f), 3.6f, 2200.f);
	}

	// Monumental exit portal arch protruding into the ring trench + floor guide runner out to the ring centerline.
	const FVector Mouth = ExitPlan.TrenchMouth();
	const FVector Out = ExitPlan.TrenchOutward();
	const FVector Side(-Out.Y, Out.X, 0.);
	const FQuat OutRot = Out.Rotation().Quaternion();
	for (double S : {-1., 1.})
	{
		AddBox(SolidIvory, Mouth + Out * 120. + Side * (S * (W + 160.)) + FVector(0., 0., D * .5), {240., 320., D}, OutRot);
		AddBox(MintDetails, Mouth + Out * 246. + Side * (S * (W + 24.)) + FVector(0., 0., D * .5), {18., 38., D}, OutRot);
		AddBox(GoldDetails, Mouth + Out * 2200. + Side * (S * 340.) + FVector(0., 0., 1.5), {4400., 28., 3.}, OutRot);
	}
	AddBox(GoldDetails, Mouth + Out * 140. + FVector(0., 0., D + 60.), {280., (W + 320.) * 2., 120.}, OutRot);
	AddBox(CyanDetails, Mouth + Out * 246. + FVector(0., 0., D + 8.), {18., (W + 48.) * 2., 28.}, OutRot);
	// Link the exit mouth straight onto the ring centerline track (length 4400 cm = 33400 - 29000).
	AddBox(MintDetails, Mouth + Out * 2200. + FVector(0., 0., 1.8), {4400., 26., 3.6}, OutRot);
	AddLocalLight(Tunnel, Root, Mouth + Out * 520. + FVector(0., 0., 360.),
		FLinearColor(.52f, 1.f, .86f), 6.f, 3600.f);

	UMaterialInterface* TunnelWallMat = Mats.Limestone.IsValid() ? Mats.Limestone.Get() : Mats.Basalt.Get();
	AddBoxBatch(Tunnel, Root, Cube, Mats.Ivory.Get(), SolidIvory, true, true);
	AddBoxBatch(Tunnel, Root, Cube, TunnelWallMat, SolidBasalt, true, true);
	AddBoxBatch(Tunnel, Root, Cube, Mats.Gold.Get(), GoldDetails, false, false);
	AddBoxBatch(Tunnel, Root, Cube, Mats.Cyan.Get(), CyanDetails, false, false);
	AddBoxBatch(Tunnel, Root, Cube, Mats.Mint.Get(), MintDetails, false, false);

	UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary exit tunnel opened seed=%d face=%d coord=%.0f gateWall=%d legs=%d"),
		Layout.Seed, ExitPlan.Face, ExitPlan.TrenchCoord, ExitPlan.GateWallDir, NumSegs);
}

void FOrbitalReliquary::DestroyExitTunnel()
{
	if (AActor* Tunnel = ExitTunnelActor.Get()) Tunnel->Destroy();
	ExitTunnelActor.Reset();
}

void FOrbitalReliquary::SyncExitShutters()
{
	const bool bShut = !(bOpen && bExitOpen);
	SetShutterState(ExitInnerShutter.Get(), bShut);
	SetShutterState(ExitOuterShutter.Get(), bShut);
}

void FOrbitalReliquary::SetExitOpen(bool bShouldOpen)
{
	if (bExitOpen == bShouldOpen)
	{
		if (bExitOpen && bOpen && !ExitTunnelActor.IsValid())
		{
			EnsureExitTunnel();
			SyncExitShutters();
		}
		return;
	}
	bExitOpen = bShouldOpen;
	if (bExitOpen) EnsureExitTunnel();
	else DestroyExitTunnel();
	SyncExitShutters();
}

bool FOrbitalReliquary::RequestLayout(int32 Seed, const FVector& LocalViewer)
{
	if (!Pivot.IsValid() || !Shutter.IsValid() || Seed <= 0 || Seed == Layout.Seed || PendingLayout.IsSet())
		return false;
	// Refuse rebuilds while inside the core (or within 10 m of any core portal)
	// so the floor never vanishes beneath the player inside rooms or the exit tunnel.
	if (IsInsideCore(LocalViewer, 1000.))
		return false;
	auto Next = ER::Sanctum::Generate(Seed);
	if (!Next.Check() || Next.Rooms[0].Hall != ER::Sanctum::EHall::Arrival || Next.Rooms[0].Half != 3000)
		return false;
	PendingLayout.Emplace(MoveTemp(Next));
	bExitOpen = false;
	DestroyExitTunnel();
	SetOpen(false);
	SyncExitShutters();
	return true;
}

bool FOrbitalReliquary::IsBossDefeated() const
{
	return !SpiderBoss.IsValid() || SpiderBoss->IsDefeated();
}

bool FOrbitalReliquary::CanWakeBoss(const FVector& LocalViewer) const
{
	return SpiderBoss.IsValid() && SpiderBoss->IsDormant()
		&& FVector::DistSquared(LocalViewer, WakeCubePos()) <= FMath::Square(420.);
}

bool FOrbitalReliquary::TryWakeBoss(const FVector& LocalViewer)
{
	if (!CanWakeBoss(LocalViewer)) return false;
	const bool bWoke = SpiderBoss->WakeUp();
	if (bWoke)
	{
		SyncEntranceDoor();
		SyncWakeCubeVisual();
	}
	return bWoke;
}

void FOrbitalReliquary::SyncEntranceDoor()
{
	// Both floor geometry AND the guardian Spider Boss must be cleared to enter the sanctum.
	const int32 WantClosed = !(bOpen && IsBossDefeated()) ? 1 : 0;
	if (WantClosed != CachedDoorClosed)
	{
		CachedDoorClosed = WantClosed;
		SetShutterState(Shutter.Get(), WantClosed != 0);
	}
}

void FOrbitalReliquary::SyncWakeCubeVisual()
{
	const bool bDormant = SpiderBoss.IsValid() && SpiderBoss->IsDormant();
	const bool bDefeated = IsBossDefeated();
	const int32 Mode = bDefeated ? 2 : (bDormant ? 0 : 1);
	if (Mode == CachedWakeVisualMode)
	{
		return;
	}
	CachedWakeVisualMode = Mode;
	const FLinearColor Hue = bDefeated
		? FLinearColor(.19f, .96f, .67f)
		: (bDormant ? FLinearColor(1.f, .52f, .10f) : FLinearColor(1.f, .22f, .16f));
	const float Strength = bDefeated ? 1.8f : (bDormant ? 4.8f : 6.5f);
	if (UMaterialInstanceDynamic* MID = WakeCubeMID.Get())
	{
		MID->SetVectorParameterValue(TEXT("ColorA"), Hue);
		MID->SetVectorParameterValue(TEXT("ColorB"), Hue * .65f);
		MID->SetScalarParameterValue(TEXT("EmissiveStrength"), Strength);
		MID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
	}
	if (UPointLightComponent* Light = WakeCubeLight.Get())
	{
		Light->SetLightColor(Hue);
		Light->SetIntensity(bDefeated ? 2.5f : 6.f);
	}
}

void FOrbitalReliquary::SetOpen(bool bReady)
{
	bOpen = bReady;
	SyncEntranceDoor();
	SyncWakeCubeVisual();
	SyncExitShutters();
}

void FOrbitalReliquary::Update(const FVector& LocalViewer)
{
	AOrbitalOrbitPivot* Host = Pivot.Get();
	if (!Host) return;
	// Hysteresis and a single section per tick also cover reversals mid-load.
	const double RangeSq = LocalViewer.SizeSquared();
	const bool bNearReliquary = RangeSq <= FMath::Square(350000.0);
	// Stream Brutalist facade relief collision sectors near the viewer (skip distant deep-space probes once released).
	if (bNearReliquary || GetActiveShellReliefSectorCount() > 0)
	{
		UpdateShellReliefCollision(LocalViewer);
	}
	if (bNearReliquary)
	{
		if (UStaticMeshComponent* Cube = WakeCubeMesh.Get())
		{
			const float Time = Host->GetWorld() ? float(Host->GetWorld()->GetTimeSeconds()) : 0.f;
			const bool bDefeated = IsBossDefeated();
			const float Bob = bDefeated ? -28.f : (FMath::Sin(Time * 2.1f) * 14.f);
			Cube->SetRelativeLocationAndRotation(
				WakeCubePos() + FVector(0., 0., Bob),
				bDefeated ? FRotator(0., 45., 0.) : FRotator(22.f * FMath::Sin(Time * 0.9f), Time * 36.f, 35.f));
		}
		SyncEntranceDoor();
		SyncWakeCubeVisual();
	}
	if (RangeSq < FMath::Square(250000.)) bLoading = true;
	if (RangeSq > FMath::Square(310000.)) bLoading = false;
	if (!bLoading || PendingLayout.IsSet())
	{
		if (bOpen) SetOpen(false);
		DestroyExitTunnel();
		if (!Sections.IsEmpty())
		{
			if (AActor* Last = Sections.Pop().Get()) Last->Destroy();
		}
		if (Sections.IsEmpty() && PendingLayout.IsSet())
		{
			Layout = MoveTemp(PendingLayout.GetValue());
			PendingLayout.Reset();
			CachedStructure.Reset();
			CachedStructureSeed = INDEX_NONE;
			ExitPlan = PlanExit(Layout);
			bExitOpen = false;
			RebuildWallHost();
		}
		return;
	}
	// ISM physics moves a separate rigid body for every blocking instance.
	// Retain the visible architecture, but only carry the nearby room bodies.
	// The dock, ring trench, exit tunnel and connecting tunnels always have collision while traversable.
	const FVector FloorPoint = LocalViewer - Arrival();
	auto NeedsCollision = [&](int32 Index, bool bResident)
	{
		if (!Layout.Rooms.IsValidIndex(Index)) return true; // corridor section
		const FVector Delta = FloorPoint - Layout.Rooms[Index].Center();
		return Delta.GetAbsMax() <= (bResident ? 11500. : 9600.);
	};
	for (int32 I = 0; I < Sections.Num(); ++I)
	{
		AActor* Room = Sections[I].Get();
		if (!Room) continue;
		const bool bActive = Room->GetActorEnableCollision();
		if (NeedsCollision(I, bActive) == bActive) continue;
		Room->SetActorEnableCollision(!bActive);
		// The owner flag alone only changes filters. Release/restore actual
		// physics bodies so distant tiles pay no per-instance transform cost.
		TInlineComponentArray<UOrbitalLocalISM*> Batches(Room);
		for (UOrbitalLocalISM* Batch : Batches)
			if (Batch->IsPhysicsStateCreated() || Batch->IsCollisionEnabled())
				Batch->RecreatePhysicsState();
	}
	if (bOpen)
	{
		if (bExitOpen && !ExitTunnelActor.IsValid()) EnsureExitTunnel();
		return;
	}

	// Cache FSanctumStructure + its backing FFloor across multi-frame section streaming.
	if (!CachedStructure.IsValid() || CachedStructureSeed != Layout.Seed)
	{
		CachedStructure.Reset();
		CachedBuildPlan = Layout;
		CachedBuildPlan.Rooms[0].Doors |= 1 << 2;
		if (ExitPlan.IsValid() && CachedBuildPlan.Rooms.IsValidIndex(CachedBuildPlan.Exit))
			CachedBuildPlan.Rooms[CachedBuildPlan.Exit].Doors |= 1 << ExitPlan.GateWallDir;
		CachedStructure = MakeUnique<ER::Sanctum::FSanctumStructure>(CachedBuildPlan);
		CachedStructureSeed = Layout.Seed;
	}
	UWorld* World = Host->GetWorld();
	if (!World) return;
	AActor* Section = World->SpawnActor<AActor>();
	if (!Section) return;
	Section->SetActorEnableCollision(NeedsCollision(Sections.Num(), false));
	auto* Root = NewObject<USceneComponent>(Section);
	Section->SetRootComponent(Root);
	Root->SetMobility(EComponentMobility::Movable);
	Root->SetupAttachment(Host->GetRootComponent());
	Root->SetRelativeLocation(Arrival());
	Root->RegisterComponent();

	ER::Sanctum::FSanctumBuilder Builder(Section, UOrbitalLocalISM::StaticClass(), true);
	CachedStructure->BuildSection(Builder, Sections.Num());
	Builder.Flush();
	// The streaming builder is discarded after this section. Keep the
	// monolith records here so the shared encounter can spawn the same
	// landmarks as the standalone test scene once the floor is ready.
	if (Sections.IsEmpty()) MonolithSpawns.Reset();
	MonolithSpawns.Append(Builder.MonolithSpawns);
	Sections.Add(Section);
	if (Sections.Num() == CachedStructure->NumSections())
	{
		CachedStructure.Reset();
		SetOpen(true);
		if (bExitOpen) EnsureExitTunnel();
		UE_LOG(LogERWFC, Log, TEXT("[Orbital] Reliquary ready seed=%d rooms=%d links=%d exitFace=%d exitCoord=%.0f"),
			Layout.Seed, Layout.Rooms.Num(), Layout.Links.Num(), ExitPlan.Face, ExitPlan.TrenchCoord);
	}
}

AOrbitalReliquaryActor::AOrbitalReliquaryActor()
{
	PrimaryActorTick.bCanEverTick = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;

	Orbit = FOrbitalReliquary::MakeDefaultOrbit();

#if WITH_EDITORONLY_DATA
	FalloffStartPreviewBox = CreateDefaultSubobject<UBoxComponent>(TEXT("FalloffStartPreviewBox"));
	FalloffStartPreviewBox->SetupAttachment(RootComponent);
	FalloffStartPreviewBox->SetMobility(EComponentMobility::Movable);
	FalloffStartPreviewBox->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	FalloffStartPreviewBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FalloffStartPreviewBox->SetGenerateOverlapEvents(false);
	FalloffStartPreviewBox->SetCanEverAffectNavigation(false);
	FalloffStartPreviewBox->SetHiddenInGame(true);
	FalloffStartPreviewBox->bIsEditorOnly = true;
	FalloffStartPreviewBox->bDrawOnlyIfSelected = true;
	FalloffStartPreviewBox->ShapeColor = FColor(255, 190, 64);
	FalloffStartPreviewBox->InitBoxExtent(FVector(GravityFalloffStartHalf));

	OuterGravityPreviewBox = CreateDefaultSubobject<UBoxComponent>(TEXT("OuterGravityPreviewBox"));
	OuterGravityPreviewBox->SetupAttachment(RootComponent);
	OuterGravityPreviewBox->SetMobility(EComponentMobility::Movable);
	OuterGravityPreviewBox->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	OuterGravityPreviewBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	OuterGravityPreviewBox->SetGenerateOverlapEvents(false);
	OuterGravityPreviewBox->SetCanEverAffectNavigation(false);
	OuterGravityPreviewBox->SetHiddenInGame(true);
	OuterGravityPreviewBox->bIsEditorOnly = true;
	OuterGravityPreviewBox->bDrawOnlyIfSelected = true;
	OuterGravityPreviewBox->ShapeColor = FColor(168, 128, 255);
	OuterGravityPreviewBox->InitBoxExtent(FVector(GravityOuterHalf));
#endif
}

void AOrbitalReliquaryActor::UpdateGravityPreviewBoxes()
{
#if WITH_EDITORONLY_DATA
	const float Outer = FMath::Max(float(FOrbitalReliquary::Half) + 1000.f, GravityOuterHalf);
	const float Falloff = FMath::Clamp(GravityFalloffStartHalf, float(FOrbitalReliquary::Half), Outer - 100.f);
	if (FalloffStartPreviewBox)
	{
		FalloffStartPreviewBox->SetBoxExtent(FVector(Falloff), false);
	}
	if (OuterGravityPreviewBox)
	{
		OuterGravityPreviewBox->SetBoxExtent(FVector(Outer), false);
	}
#endif
}

void AOrbitalReliquaryActor::ConsumeForRuntime()
{
#if WITH_EDITORONLY_DATA
	for (TObjectPtr<USceneComponent>& Comp : PillarLinksPreviewComponents)
	{
		if (IsValid(Comp)) Comp->DestroyComponent();
	}
	PillarLinksPreviewComponents.Reset();
	for (TObjectPtr<USceneComponent>& Comp : FallbackPillarPreviewComponents)
	{
		if (IsValid(Comp)) Comp->DestroyComponent();
	}
	FallbackPillarPreviewComponents.Reset();
#endif
	for (TObjectPtr<USceneComponent>& Comp : PreviewComponents)
	{
		if (IsValid(Comp))
		{
			Comp->DestroyComponent();
		}
	}
	PreviewComponents.Reset();
	bBuiltPreview = false;
}

#if WITH_EDITOR
void AOrbitalReliquaryActor::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	UpdateGravityPreviewBoxes();
	RefreshPillarLinksPreview();
}

void AOrbitalReliquaryActor::RefreshPillarLinksPreview()
{
	for (TObjectPtr<USceneComponent>& Comp : PillarLinksPreviewComponents)
	{
		if (IsValid(Comp)) Comp->DestroyComponent();
	}
	PillarLinksPreviewComponents.Reset();
	for (TObjectPtr<USceneComponent>& Comp : FallbackPillarPreviewComponents)
	{
		if (IsValid(Comp)) Comp->DestroyComponent();
	}
	FallbackPillarPreviewComponents.Reset();

	const UWorld* World = GetWorld();
	if (!World || World->IsGameWorld() || IsTemplate() || !GetRootComponent())
	{
		return;
	}

	TArray<AActor*> AttachedActors;
	GetAttachedActors(AttachedActors);
	TArray<AOrbitalReliquaryPillar*> PlacedPillars;
	for (AActor* Child : AttachedActors)
	{
		if (AOrbitalReliquaryPillar* P = Cast<AOrbitalReliquaryPillar>(Child))
		{
			PlacedPillars.Add(P);
		}
	}

	if (PlacedPillars.Num() == OrbitalReliquaryLayout::PillarCount)
	{
		const FTransform RelT = GetActorTransform();
		TArray<FReliquaryPillarLinkNode> LinkNodes;
		LinkNodes.Reserve(PlacedPillars.Num());
		for (AOrbitalReliquaryPillar* P : PlacedPillars)
		{
			P->EnsureEditorPreview();
			const int32 Face = OrbitalReliquaryLayout::DetectNearestFace(RelT.InverseTransformPosition(P->GetActorLocation()));
			LinkNodes.Add({ Face, P->GetEmitterTetra() });
		}
		if (UOrbitalPillarLinks* Links = UOrbitalPillarLinks::CreateForReliquary(GetRootComponent(), this, LinkNodes, true))
		{
			PillarLinksPreviewComponents.Add(Links);
		}
		return;
	}

	if (!PlacedPillars.IsEmpty())
	{
		return;
	}

	const FOasisMaterials OasisMats = OrbitalOasisLayout::LoadMaterials(GetTransientPackage());
	UMaterialInstanceDynamic* CoolWhiteMID = nullptr;
	if (OasisMats.GlowBase)
	{
		CoolWhiteMID = UMaterialInstanceDynamic::Create(OasisMats.GlowBase, GetTransientPackage());
		CoolWhiteMID->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(0.92f, 0.97f, 1.00f));
		CoolWhiteMID->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(0.66f, 0.84f, 1.00f));
		CoolWhiteMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 5.2f);
		CoolWhiteMID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	TArray<FReliquaryPillarLinkNode> LinkNodes;
	LinkNodes.Reserve(OrbitalReliquaryLayout::PillarCount);
	for (int32 I = 0; I < OrbitalReliquaryLayout::PillarCount; ++I)
	{
		int32 FaceIdx = 0;
		int32 SlotIdx = 0;
		const FTransform LocalPose = OrbitalReliquaryLayout::ComputeDefaultPillarLocalTransform(I, FaceIdx, SlotIdx);
		auto* PillarGroup = NewObject<USceneComponent>(this, NAME_None, GEditorPreviewFlags);
		PillarGroup->SetupAttachment(GetRootComponent());
		PillarGroup->SetMobility(EComponentMobility::Movable);
		PillarGroup->SetRelativeTransform(LocalPose);
		PillarGroup->bIsEditorOnly = true;
		PillarGroup->RegisterComponent();
		FallbackPillarPreviewComponents.Add(PillarGroup);

		if (Cube && OasisMats.Basalt)
		{
			if (auto* Skirt = OrbitalOasisLayout::SpawnOasisMeshPart(
				this, PillarGroup, Cube, OasisMats.Basalt,
				FVector(0., 0., -1225.), FVector(5.0, 5.0, 20.5), FQuat::Identity, false, true, true))
			{
				FallbackPillarPreviewComponents.Add(Skirt);
			}
		}

		UStaticMeshComponent* Tetra = nullptr;
		UStaticMeshComponent* Ring = nullptr;
		TArray<UStaticMeshComponent*> Glows;
		TArray<USceneComponent*> AllParts;
		OrbitalOasisLayout::BuildPillarVisuals(this, PillarGroup, I, OasisMats, true, Tetra, Ring, Glows, CoolWhiteMID, &AllParts);
		for (USceneComponent* Part : AllParts) FallbackPillarPreviewComponents.Add(Part);
		LinkNodes.Add({ FaceIdx, Tetra });
	}
	if (UOrbitalPillarLinks* Links = UOrbitalPillarLinks::CreateForReliquary(GetRootComponent(), this, LinkNodes, true))
	{
		PillarLinksPreviewComponents.Add(Links);
	}
}
#endif

void AOrbitalReliquaryActor::BeginPlay()
{
	Super::BeginPlay();
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		ConsumeForRuntime();
	}
}

void AOrbitalReliquaryActor::OnConstruction(const FTransform& Transform)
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
	UpdateGravityPreviewBoxes();
	if (!bBuiltPreview)
	{
		RebuildEditorPreview();
	}
}

void AOrbitalReliquaryActor::RebuildEditorPreview()
{
	ConsumeForRuntime();
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube || !GetRootComponent())
	{
		return;
	}

	FOrbitalReliquary::FMaterials RelMats;
	BuildReliquaryMaterials(RelMats, GetTransientPackage());

	FRelGeometryBuffer Geom;
	AppendReliquaryShell(Geom);
	AppendReliquaryRing(Geom);
	AppendReliquaryDock(Geom);
	EmitReliquaryGeometry(this, GetRootComponent(), Cube, RelMats, Geom, true, &PreviewComponents, nullptr);

	// Close all three inner core walls (+X, +Y, -Y) in editor preview to match the sealed pre-clear state.
	TArray<FTransform> WallBasalt, WallIvory, WallViolet;
	AppendInnerCoreWalls(INDEX_NONE, 0., WallBasalt, WallIvory, WallViolet);
	UMaterialInterface* WallMat = RelMats.Limestone.IsValid() ? RelMats.Limestone.Get() : RelMats.Basalt.Get();
	if (auto* B = AddBoxBatch(this, GetRootComponent(), Cube, WallMat, WallBasalt, false, true, true))
		PreviewComponents.Add(B);
	if (auto* Iv = AddBoxBatch(this, GetRootComponent(), Cube, RelMats.Ivory.Get(), WallIvory, false, true, true))
		PreviewComponents.Add(Iv);
	if (auto* Vi = AddBoxBatch(this, GetRootComponent(), Cube, RelMats.Violet.Get(), WallViolet, false, false, true))
		PreviewComponents.Add(Vi);

	// Entrance shutter + dormant wake cube preview.
	auto* Door = NewObject<UStaticMeshComponent>(this, NAME_None, GEditorPreviewFlags);
#if WITH_EDITORONLY_DATA
	Door->bIsEditorOnly = true;
#endif
	Door->SetupAttachment(GetRootComponent());
	Door->SetMobility(EComponentMobility::Movable);
	Door->SetStaticMesh(Cube);
	if (RelMats.Gold.IsValid()) Door->SetMaterial(0, RelMats.Gold.Get());
	Door->SetRelativeLocation({FOrbitalReliquary::BulkheadX, 0., FOrbitalReliquary::RingDeckZ + ER::Sanctum::DoorHeight * .5});
	Door->SetRelativeScale3D({.8, ER::Sanctum::DoorHalf * .02, ER::Sanctum::DoorHeight * .01});
	Door->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Door->SetCanEverAffectNavigation(false);
	Door->RegisterComponent();
	PreviewComponents.Add(Door);

	auto* WakeCube = NewObject<UStaticMeshComponent>(this, NAME_None, GEditorPreviewFlags);
#if WITH_EDITORONLY_DATA
	WakeCube->bIsEditorOnly = true;
#endif
	WakeCube->SetupAttachment(GetRootComponent());
	WakeCube->SetMobility(EComponentMobility::Movable);
	WakeCube->SetStaticMesh(Cube);
	if (RelMats.Amber.IsValid()) WakeCube->SetMaterial(0, RelMats.Amber.Get());
	WakeCube->SetRelativeLocation(FOrbitalReliquary::WakeCubePos());
	WakeCube->SetRelativeRotation(FRotator(0., 45., 35.));
	WakeCube->SetRelativeScale3D(FVector(1.05));
	WakeCube->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	WakeCube->SetCastShadow(false);
	WakeCube->SetCanEverAffectNavigation(false);
	WakeCube->RegisterComponent();
	PreviewComponents.Add(WakeCube);
	if (auto* Halo = UERLightFilaments::Halo(WakeCube)) PreviewComponents.Add(Halo);

#if WITH_EDITOR
	RefreshPillarLinksPreview();
#endif

	bBuiltPreview = true;
}

// =====================================================================
// OrbitalReliquaryLayout
// =====================================================================
namespace OrbitalReliquaryLayout
{
	FVector GetFaceOutwardNormal(int32 FaceIndex)
	{
		static const FVector Normals[NumFaces] = {
			-FVector::ForwardVector, // 0: -X (Front)
			 FVector::ForwardVector, // 1: +X (Back)
			 FVector::RightVector,   // 2: +Y (Right)
			-FVector::RightVector,   // 3: -Y (Left)
			 FVector::UpVector,      // 4: +Z (Top)
			-FVector::UpVector       // 5: -Z (Bottom)
		};
		return Normals[FMath::Clamp(FaceIndex, 0, NumFaces - 1)];
	}

	FVector GetFaceDefaultTangentX(int32 FaceIndex)
	{
		switch (FMath::Clamp(FaceIndex, 0, NumFaces - 1))
		{
		case 0:
		case 1:
			return FVector::RightVector;   // Y axis
		case 2:
		case 3:
			return FVector::ForwardVector; // X axis
		case 4:
		case 5:
		default:
			return FVector::ForwardVector; // X axis
		}
	}

	int32 DetectNearestFace(const FVector& LocalPosCm)
	{
		const double AX = FMath::Abs(LocalPosCm.X);
		const double AY = FMath::Abs(LocalPosCm.Y);
		const double AZ = FMath::Abs(LocalPosCm.Z);
		if (AX >= AY && AX >= AZ)
		{
			return (LocalPosCm.X < 0.0) ? 0 : 1;
		}
		if (AY >= AZ)
		{
			return (LocalPosCm.Y >= 0.0) ? 2 : 3;
		}
		return (LocalPosCm.Z >= 0.0) ? 4 : 5;
	}

	FTransform SnapLocalTransformToFace(
		const FVector& LocalPosCm,
		const FQuat& CurrentLocalRot,
		int32& InOutFaceIndex,
		bool bUpdateFaceFromPos,
		bool bSnapPosToSurface)
	{
		if (bUpdateFaceFromPos)
		{
			InOutFaceIndex = DetectNearestFace(LocalPosCm);
		}
		else
		{
			InOutFaceIndex = FMath::Clamp(InOutFaceIndex, 0, NumFaces - 1);
		}

		const FVector N = GetFaceOutwardNormal(InOutFaceIndex);
		FVector RawX = CurrentLocalRot.GetAxisX();
		RawX -= N * FVector::DotProduct(RawX, N);

		// Snap projected tangent X strictly to the nearest orthogonal cube axis in the face plane.
		static const FVector Axes[6] = {
			 FVector::ForwardVector, -FVector::ForwardVector,
			 FVector::RightVector,   -FVector::RightVector,
			 FVector::UpVector,      -FVector::UpVector
		};
		FVector SnappedX = GetFaceDefaultTangentX(InOutFaceIndex);
		if (!RawX.IsNearlyZero(1e-3))
		{
			const FVector Dir = RawX.GetSafeNormal();
			double BestDot = -2.0;
			for (const FVector& Cand : Axes)
			{
				if (FMath::Abs(FVector::DotProduct(Cand, N)) > 0.1) continue;
				const double D = FVector::DotProduct(Dir, Cand);
				if (D > BestDot)
				{
					BestDot = D;
					SnappedX = Cand;
				}
			}
		}

		FVector OutPos = LocalPosCm;
		if (bSnapPosToSurface)
		{
			OutPos.X = (InOutFaceIndex == 0) ? -PillarSurfaceHalf : ((InOutFaceIndex == 1) ? PillarSurfaceHalf : FMath::Clamp(OutPos.X, -PillarMaxTangent, PillarMaxTangent));
			OutPos.Y = (InOutFaceIndex == 3) ? -PillarSurfaceHalf : ((InOutFaceIndex == 2) ? PillarSurfaceHalf : FMath::Clamp(OutPos.Y, -PillarMaxTangent, PillarMaxTangent));
			OutPos.Z = (InOutFaceIndex == 5) ? -PillarSurfaceHalf : ((InOutFaceIndex == 4) ? PillarSurfaceHalf : FMath::Clamp(OutPos.Z, -PillarMaxTangent, PillarMaxTangent));
		}

		const FQuat Rot = FRotationMatrix::MakeFromZX(N, SnappedX).ToQuat();
		return FTransform(Rot, OutPos, FVector::OneVector);
	}

	FTransform ComputeDefaultPillarLocalTransform(int32 PillarIndex, int32& OutFaceIndex, int32& OutSlotIndex)
	{
		static const FVector DefaultPositions[NumFaces][PillarsPerFace] = {
			// Face 0 (-X Front): monumental arch flanking Boss Dais & entrance bay (no cross-face links)
			{ {-39800., -26000., -15000.}, {-39800., -18000.,  16000.}, {-39800.,  18000.,  16000.}, {-39800.,  26000., -15000.} },
			// Face 1 (+X Back): symmetric arch clear of Rift A (no cross-face links)
			{ { 39800., -26000., -16000.}, { 39800., -18000.,  22000.}, { 39800.,  18000.,  22000.}, { 39800.,  26000., -16000.} },
			// Face 2 (+Y Right): loop +Z -> -Z
			{ { -7000.,  39800.,  34500.}, {  8000.,  39800.,  11500.}, { -8000.,  39800., -11500.}, {  9000.,  39800., -34500.} },
			// Face 3 (-Y Left): loop -Z -> +Z (Slot 1 shifted to X=10000 for rift clearance)
			{ { -7000., -39800., -34500.}, { 10000., -39800., -11500.}, { -8000., -39800.,  11500.}, {  7000., -39800.,  34500.} },
			// Face 4 (+Z Top): loop -Y -> +Y
			{ {  7000., -34500.,  39800.}, { -8000., -11500.,  39800.}, {  8000.,  11500.,  39800.}, { -7000.,  34500.,  39800.} },
			// Face 5 (-Z Bottom): loop +Y -> -Y
			{ {  9000.,  34500., -39800.}, { -8000.,  11500., -39800.}, {  8000., -11500., -39800.}, { -7000., -34500., -39800.} }
		};

		const int32 ClampedIdx = FMath::Clamp(PillarIndex, 0, PillarCount - 1);
		OutFaceIndex = ClampedIdx / PillarsPerFace;
		OutSlotIndex = ClampedIdx % PillarsPerFace;
		const FVector N = GetFaceOutwardNormal(OutFaceIndex);
		const FVector X = GetFaceDefaultTangentX(OutFaceIndex);
		return FTransform(FRotationMatrix::MakeFromZX(N, X).ToQuat(), DefaultPositions[OutFaceIndex][OutSlotIndex], FVector::OneVector);
	}
}

// =====================================================================
// AOrbitalReliquaryPillar
// =====================================================================
AOrbitalReliquaryPillar::AOrbitalReliquaryPillar()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	PillarRoot = CreateDefaultSubobject<USceneComponent>(TEXT("PillarRoot"));
	PillarRoot->SetMobility(EComponentMobility::Movable);
	RootComponent = PillarRoot;

	HitColumn = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HitColumn"));
	HitColumn->SetupAttachment(PillarRoot);
	HitColumn->SetMobility(EComponentMobility::Movable);
	HitColumn->SetRelativeLocation(FVector(0.0, 0.0, 920.0));
	HitColumn->SetRelativeScale3D(FVector(3.4, 3.4, 18.4));
	HitColumn->SetHiddenInGame(true);
	HitColumn->SetVisibility(false);
	HitColumn->SetCastShadow(false);
	HitColumn->SetCanEverAffectNavigation(false);
	HitColumn->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	HitColumn->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitColumn->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	HitColumn->SetCollisionResponseToChannel(ER_TRACE_BATTLELOS, ECR_Block);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeFinder.Succeeded())
	{
		HitColumn->SetStaticMesh(CubeFinder.Object);
	}
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> AshlarFinder(TEXT("/Game/Orbital/Materials/M_OrbitalAshlar.M_OrbitalAshlar"));
	if (AshlarFinder.Succeeded())
	{
		HitColumn->SetMaterial(0, AshlarFinder.Object);
	}

	BeaconLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("BeaconLight"));
	BeaconLight->SetupAttachment(PillarRoot);
	BeaconLight->SetMobility(EComponentMobility::Movable);
	BeaconLight->SetRelativeLocation(FVector(0.0, 0.0, 2060.0));
	BeaconLight->SetCastShadows(false);
	BeaconLight->SetUseInverseSquaredFalloff(false);
	BeaconLight->SetLightFalloffExponent(2.0f);
	BeaconLight->SetIntensity(36.0f);
	BeaconLight->SetAttenuationRadius(2600.0f);
	BeaconLight->SetLightColor(FLinearColor(0.92f, 0.97f, 1.00f));
	BeaconLight->SetMaxDrawDistance(160000.0f);
}

void AOrbitalReliquaryPillar::ClearVisuals()
{
	for (USceneComponent* Comp : VisualComponents)
	{
		if (IsValid(Comp))
		{
			Comp->DestroyComponent();
		}
	}
	VisualComponents.Reset();
	TetraMesh = nullptr;
}

void AOrbitalReliquaryPillar::BuildVisualsInternal(const FOasisMaterials& Mats, bool bEditorPreview)
{
	ClearVisuals();
	if (Mats.GlowBase)
	{
		UObject* Outer = bEditorPreview ? static_cast<UObject*>(GetTransientPackage()) : static_cast<UObject*>(this);
		GlowMID = UMaterialInstanceDynamic::Create(Mats.GlowBase, Outer);
		GlowMID->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(0.92f, 0.97f, 1.00f));
		GlowMID->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(0.66f, 0.84f, 1.00f));
		GlowMID->SetScalarParameterValue(TEXT("EmissiveStrength"), bEditorPreview ? 5.2f : 5.6f);
		GlowMID->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
	}
	if (UStaticMesh* Cube = UERAssetCatalog::Load<UStaticMesh>(this, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		if (auto* Skirt = OrbitalOasisLayout::SpawnOasisMeshPart(
			this, PillarRoot, Cube, Mats.Basalt,
			FVector(0., 0., -1225.), FVector(5.0, 5.0, 20.5), FQuat::Identity, false, true, bEditorPreview))
		{
			VisualComponents.Add(Skirt);
		}
	}
	UStaticMeshComponent* RawTetra = nullptr;
	UStaticMeshComponent* RawRing = nullptr;
	TArray<UStaticMeshComponent*> RawGlows;
	TArray<USceneComponent*> AllParts;
	OrbitalOasisLayout::BuildPillarVisuals(this, PillarRoot, PillarIndex, Mats, bEditorPreview, RawTetra, RawRing, RawGlows, GlowMID, &AllParts);
	TetraMesh = RawTetra;
	for (USceneComponent* Part : AllParts)
	{
		VisualComponents.Add(Part);
	}
	if (HitColumn && Mats.Basalt)
	{
		HitColumn->SetMaterial(0, Mats.Basalt);
	}
}

void AOrbitalReliquaryPillar::RebuildEditorPreview()
{
#if WITH_EDITOR
	const UWorld* World = GetWorld();
	if (!World || World->IsGameWorld() || IsTemplate() || !PillarRoot)
	{
		return;
	}
	const FOasisMaterials Mats = OrbitalOasisLayout::LoadMaterials(GetTransientPackage());
	BuildVisualsInternal(Mats, true);
#endif
}

void AOrbitalReliquaryPillar::NotifyReliquaryPreviewChanged() const
{
#if WITH_EDITOR
	if (AOrbitalReliquaryActor* Rel = Cast<AOrbitalReliquaryActor>(GetAttachParentActor()))
	{
		Rel->RefreshPillarLinksPreview();
	}
#endif
}

void AOrbitalReliquaryPillar::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	RebuildEditorPreview();
}

void AOrbitalReliquaryPillar::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
#if WITH_EDITOR
	if (GetWorld() && !GetWorld()->IsGameWorld())
	{
		AlignAndSnapToReliquary(false);
	}
#endif
	RebuildEditorPreview();
	NotifyReliquaryPreviewChanged();
}

void AOrbitalReliquaryPillar::BeginPlay()
{
	Super::BeginPlay();
	if (!bRuntimeInitialized)
	{
		ClearVisuals();
	}
}

#if WITH_EDITOR
void AOrbitalReliquaryPillar::AlignAndSnapToReliquary(bool bSnapPosToSurface)
{
	if (!bAutoSnapOrthogonal || !RootComponent)
	{
		return;
	}
	if (!Cast<AOrbitalReliquaryActor>(GetAttachParentActor()))
	{
		return;
	}
	const FVector RelLoc = RootComponent->GetRelativeLocation();
	const FQuat RelRot = RootComponent->GetRelativeRotation().Quaternion();
	int32 NewFace = FaceIndex;
	const FTransform Snapped = OrbitalReliquaryLayout::SnapLocalTransformToFace(RelLoc, RelRot, NewFace, true, bSnapPosToSurface);
	FaceIndex = NewFace;
	if (!RelRot.Equals(Snapped.GetRotation(), 1e-4f))
	{
		RootComponent->SetRelativeRotation(Snapped.GetRotation());
	}
	if (bSnapPosToSurface && !RelLoc.Equals(Snapped.GetLocation(), 0.5))
	{
		RootComponent->SetRelativeLocation(Snapped.GetLocation());
	}
}

void AOrbitalReliquaryPillar::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	AlignAndSnapToReliquary(false);
	RebuildEditorPreview();
	NotifyReliquaryPreviewChanged();
}

void AOrbitalReliquaryPillar::PostEditMove(bool bFinished)
{
	Super::PostEditMove(bFinished);
	AlignAndSnapToReliquary(bFinished);
	if (bFinished)
	{
		NotifyReliquaryPreviewChanged();
	}
}

void AOrbitalReliquaryPillar::EnsureEditorPreview()
{
	if (!TetraMesh)
	{
		RebuildEditorPreview();
	}
}

void AOrbitalReliquaryPillar::SnapToReliquaryFace()
{
	if (!RootComponent) return;
	Modify();
	int32 NewFace = FaceIndex;
	const FTransform Snapped = OrbitalReliquaryLayout::SnapLocalTransformToFace(
		RootComponent->GetRelativeLocation(),
		RootComponent->GetRelativeRotation().Quaternion(),
		NewFace, true, true);
	FaceIndex = NewFace;
	SetActorRelativeTransform(Snapped);
	NotifyReliquaryPreviewChanged();
}
#endif

FTransform AOrbitalReliquaryPillar::GetDefaultPillarLocalTransform(int32 InPillarIndex, int32& OutFaceIndex, int32& OutSlotIndex)
{
	return OrbitalReliquaryLayout::ComputeDefaultPillarLocalTransform(InPillarIndex, OutFaceIndex, OutSlotIndex);
}

void AOrbitalReliquaryPillar::InitializePillar(
	AOrbitalOrbitPivot& HostPivot,
	int32 InPillarIndex,
	int32 InFaceIndex,
	int32 InSlotIndex,
	const FTransform& LocalPose,
	const FOasisMaterials& Mats)
{
	Pivot = &HostPivot;
	PillarIndex = InPillarIndex;
	FaceIndex = InFaceIndex;
	SlotIndex = InSlotIndex;
	BobPhase = float(InPillarIndex) * 0.73f;
	bRuntimeInitialized = true;

	AttachToActor(&HostPivot, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	SetActorRelativeTransform(LocalPose);
	BuildVisualsInternal(Mats, false);
}

void AOrbitalReliquaryPillar::InitializePlacedPillar(
	AOrbitalOrbitPivot& HostPivot,
	int32 InPillarIndex,
	const FOasisMaterials& Mats)
{
	Pivot = &HostPivot;
	PillarIndex = InPillarIndex;
	BobPhase = float(InPillarIndex) * 0.73f;
	bRuntimeInitialized = true;

	AttachToActor(&HostPivot, FAttachmentTransformRules::KeepWorldTransform);
	FaceIndex = OrbitalReliquaryLayout::DetectNearestFace(HostPivot.GetActorTransform().InverseTransformPosition(GetActorLocation()));
	BuildVisualsInternal(Mats, false);
}

void AOrbitalReliquaryPillar::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bRuntimeInitialized || !TetraMesh) return;
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Viewer = PC ? PC->GetPawn() : nullptr;
	if (Viewer && FVector::DistSquared(Viewer->GetActorLocation(), GetActorLocation()) > FMath::Square(260000.0))
	{
		return;
	}
	SpinAngle = FMath::Fmod(SpinAngle + 24.f * DeltaSeconds, 360.f);
	BobPhase += DeltaSeconds * 1.35f;
	const float BobCm = FMath::Sin(BobPhase) * 24.f;
	TetraMesh->SetRelativeLocationAndRotation(FVector(0.0, 0.0, 2080.0 + BobCm), FRotator(0.f, SpinAngle, 0.f));
}
