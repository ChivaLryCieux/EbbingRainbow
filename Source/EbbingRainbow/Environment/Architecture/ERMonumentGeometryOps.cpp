// Copyright Epic Games, Inc. All Rights Reserved.

#include "Environment/Architecture/ERMonumentGeometryOps.h"

#include "Core/ERLog.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "GeometryScript/MeshBasicEditFunctions.h"
#include "GeometryScript/MeshBooleanFunctions.h"
#include "GeometryScript/MeshMaterialFunctions.h"
#include "GeometryScript/MeshModelingFunctions.h"
#include "GeometryScript/MeshNormalsFunctions.h"
#include "GeometryScript/MeshPolygroupFunctions.h"
#include "GeometryScript/MeshPrimitiveFunctions.h"
#include "GeometryScript/MeshRepairFunctions.h"
#include "GeometryScript/MeshUVFunctions.h"
#include "UDynamicMesh.h"

namespace
{
	void EnsureMeshAttributesEnabled(UDynamicMesh* Mesh)
	{
		if (!Mesh)
		{
			return;
		}
		UGeometryScriptLibrary_MeshPolygroupFunctions::EnablePolygroups(Mesh);
		UGeometryScriptLibrary_MeshMaterialFunctions::EnableMaterialIDs(Mesh);
	}
}

UDynamicMesh* UERMonumentGeometryOps::CreateTransientMesh(UObject* Outer)
{
	UObject* EffectiveOuter = Outer ? Outer : GetTransientPackage();
	UDynamicMesh* Mesh = NewObject<UDynamicMesh>(
		EffectiveOuter,
		NAME_None,
		RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
	EnsureMeshAttributesEnabled(Mesh);
	return Mesh;
}

UDynamicMesh* UERMonumentGeometryOps::AppendCurvedLoft(
	UDynamicMesh* TargetMesh,
	const TArray<TArray<FVector>>& CrossSectionRings,
	int32 MaterialID,
	bool bClosedRing,
	bool bCapEnds)
{
	if (!TargetMesh || CrossSectionRings.Num() < 2)
	{
		return TargetMesh;
	}

	const int32 RingCount = CrossSectionRings.Num();
	const int32 PointsPerRing = CrossSectionRings[0].Num();
	if (PointsPerRing < (bClosedRing ? 3 : 2))
	{
		return TargetMesh;
	}

	for (int32 RingIdx = 1; RingIdx < RingCount; ++RingIdx)
	{
		if (CrossSectionRings[RingIdx].Num() != PointsPerRing)
		{
			UE_LOG(LogEbbingRainbow, Warning,
				TEXT("[Monument] AppendCurvedLoft: ring %d has %d vertices (expected %d), skipping."),
				RingIdx, CrossSectionRings[RingIdx].Num(), PointsPerRing);
			return TargetMesh;
		}
	}

	EnsureMeshAttributesEnabled(TargetMesh);

	TargetMesh->EditMesh([&](UE::Geometry::FDynamicMesh3& Mesh)
	{
		Mesh.EnableTriangleGroups();
		Mesh.EnableAttributes();
		Mesh.Attributes()->EnableMaterialID();
		UE::Geometry::FDynamicMeshMaterialAttribute* MatAttr = Mesh.Attributes()->GetMaterialID();

		const int32 SideGroupID = Mesh.AllocateTriangleGroup();
		TArray<int32> VertexIds;
		VertexIds.Reserve(RingCount * PointsPerRing);

		for (int32 R = 0; R < RingCount; ++R)
		{
			for (int32 P = 0; P < PointsPerRing; ++P)
			{
				VertexIds.Add(Mesh.AppendVertex(FVector3d(CrossSectionRings[R][P])));
			}
		}

		auto AddTri = [&](int32 A, int32 B, int32 C, int32 GroupID)
		{
			if (A == B || B == C || C == A)
			{
				return;
			}
			const int32 Tid = Mesh.AppendTriangle(A, B, C, GroupID);
			if (Tid >= 0 && MatAttr)
			{
				MatAttr->SetValue(Tid, MaterialID);
			}
		};

		const int32 SegmentCount = bClosedRing ? PointsPerRing : (PointsPerRing - 1);
		for (int32 R = 0; R < RingCount - 1; ++R)
		{
			const int32 BaseA = R * PointsPerRing;
			const int32 BaseB = (R + 1) * PointsPerRing;
			for (int32 S = 0; S < SegmentCount; ++S)
			{
				const int32 NextS = (S + 1) % PointsPerRing;
				const int32 V00 = VertexIds[BaseA + S];
				const int32 V01 = VertexIds[BaseA + NextS];
				const int32 V10 = VertexIds[BaseB + S];
				const int32 V11 = VertexIds[BaseB + NextS];

				AddTri(V00, V10, V11, SideGroupID);
				AddTri(V00, V11, V01, SideGroupID);
			}
		}

		if (bClosedRing && bCapEnds)
		{
			auto CapRing = [&](int32 RingIdx, bool bFlipWinding)
			{
				const int32 CapGroupID = Mesh.AllocateTriangleGroup();
				FVector3d Center = FVector3d::ZeroVector;
				for (int32 P = 0; P < PointsPerRing; ++P)
				{
					Center += FVector3d(CrossSectionRings[RingIdx][P]);
				}
				Center /= static_cast<double>(PointsPerRing);
				const int32 CenterVid = Mesh.AppendVertex(Center);
				const int32 Base = RingIdx * PointsPerRing;

				for (int32 P = 0; P < PointsPerRing; ++P)
				{
					const int32 NextP = (P + 1) % PointsPerRing;
					const int32 VA = VertexIds[Base + P];
					const int32 VB = VertexIds[Base + NextP];
					if (bFlipWinding)
					{
						AddTri(CenterVid, VB, VA, CapGroupID);
					}
					else
					{
						AddTri(CenterVid, VA, VB, CapGroupID);
					}
				}
			};

			CapRing(0, false);
			CapRing(RingCount - 1, true);
		}
	}, EDynamicMeshChangeType::GeneralEdit, EDynamicMeshAttributeChangeFlags::Unknown);

	return TargetMesh;
}

UDynamicMesh* UERMonumentGeometryOps::AppendSweptProfile(
	UDynamicMesh* TargetMesh,
	const TArray<FVector2D>& Profile2D,
	const TArray<FTransform>& PathFrames,
	int32 MaterialID,
	bool bCapped,
	bool bLoop,
	float StartScale,
	float EndScale)
{
	if (!TargetMesh || Profile2D.Num() < 3 || PathFrames.Num() < 2)
	{
		return TargetMesh;
	}

	UDynamicMesh* Scratch = CreateTransientMesh(TargetMesh);
	FGeometryScriptPrimitiveOptions PrimOpts;
	PrimOpts.PolygroupMode = EGeometryScriptPrimitivePolygroupMode::PerFace;
	UGeometryScriptLibrary_MeshPrimitiveFunctions::AppendSweepPolygon(
		Scratch,
		PrimOpts,
		FTransform::Identity,
		Profile2D,
		PathFrames,
		bLoop,
		bCapped,
		StartScale,
		EndScale);
	UGeometryScriptLibrary_MeshMaterialFunctions::ClearMaterialIDs(Scratch, MaterialID);

	EnsureMeshAttributesEnabled(TargetMesh);
	UGeometryScriptLibrary_MeshBasicEditFunctions::AppendMesh(TargetMesh, Scratch, FTransform::Identity);
	return TargetMesh;
}

UDynamicMesh* UERMonumentGeometryOps::AppendSolidBox(
	UDynamicMesh* TargetMesh,
	const FTransform& Transform,
	const FVector& DimensionsCm,
	int32 MaterialID,
	int32 StepsX,
	int32 StepsY,
	int32 StepsZ,
	bool bOriginAtCenter)
{
	if (!TargetMesh)
	{
		return nullptr;
	}

	UDynamicMesh* Scratch = CreateTransientMesh(TargetMesh);
	FGeometryScriptPrimitiveOptions PrimOpts;
	PrimOpts.PolygroupMode = EGeometryScriptPrimitivePolygroupMode::PerFace;
	UGeometryScriptLibrary_MeshPrimitiveFunctions::AppendBox(
		Scratch,
		PrimOpts,
		FTransform::Identity,
		static_cast<float>(FMath::Max(1.0, DimensionsCm.X)),
		static_cast<float>(FMath::Max(1.0, DimensionsCm.Y)),
		static_cast<float>(FMath::Max(1.0, DimensionsCm.Z)),
		FMath::Max(0, StepsX),
		FMath::Max(0, StepsY),
		FMath::Max(0, StepsZ),
		bOriginAtCenter ? EGeometryScriptPrimitiveOriginMode::Center : EGeometryScriptPrimitiveOriginMode::Base);
	UGeometryScriptLibrary_MeshMaterialFunctions::ClearMaterialIDs(Scratch, MaterialID);

	EnsureMeshAttributesEnabled(TargetMesh);
	UGeometryScriptLibrary_MeshBasicEditFunctions::AppendMesh(TargetMesh, Scratch, Transform);
	return TargetMesh;
}

UDynamicMesh* UERMonumentGeometryOps::AppendSolidCylinder(
	UDynamicMesh* TargetMesh,
	const FTransform& Transform,
	float RadiusCm,
	float HeightCm,
	int32 RadialSteps,
	int32 HeightSteps,
	int32 MaterialID,
	bool bOriginAtCenter)
{
	if (!TargetMesh)
	{
		return nullptr;
	}

	UDynamicMesh* Scratch = CreateTransientMesh(TargetMesh);
	FGeometryScriptPrimitiveOptions PrimOpts;
	PrimOpts.PolygroupMode = EGeometryScriptPrimitivePolygroupMode::PerFace;
	UGeometryScriptLibrary_MeshPrimitiveFunctions::AppendCylinder(
		Scratch,
		PrimOpts,
		FTransform::Identity,
		FMath::Max(1.f, RadiusCm),
		FMath::Max(1.f, HeightCm),
		FMath::Max(6, RadialSteps),
		FMath::Max(0, HeightSteps),
		true,
		bOriginAtCenter ? EGeometryScriptPrimitiveOriginMode::Center : EGeometryScriptPrimitiveOriginMode::Base);
	UGeometryScriptLibrary_MeshMaterialFunctions::ClearMaterialIDs(Scratch, MaterialID);

	EnsureMeshAttributesEnabled(TargetMesh);
	UGeometryScriptLibrary_MeshBasicEditFunctions::AppendMesh(TargetMesh, Scratch, Transform);
	return TargetMesh;
}

UDynamicMesh* UERMonumentGeometryOps::ThickenShell(
	UDynamicMesh* TargetMesh,
	float ThicknessCm,
	bool bInward,
	int32 SolveSteps)
{
	if (!TargetMesh || FMath::IsNearlyZero(ThicknessCm))
	{
		return TargetMesh;
	}

	EnsureMeshAttributesEnabled(TargetMesh);
	FGeometryScriptMeshOffsetOptions Opts;
	Opts.OffsetDistance = bInward ? -FMath::Abs(ThicknessCm) : FMath::Abs(ThicknessCm);
	Opts.bFixedBoundary = false;
	Opts.SolveSteps = FMath::Clamp(SolveSteps, 1, 16);
	Opts.SmoothAlpha = 0.05f;
	Opts.BoundaryAlpha = 0.1f;

	UGeometryScriptLibrary_MeshModelingFunctions::ApplyMeshShell(TargetMesh, Opts);
	return TargetMesh;
}

UDynamicMesh* UERMonumentGeometryOps::CutAperture(
	UDynamicMesh* TargetMesh,
	UDynamicMesh* CutterMesh,
	const FTransform& CutterTransform,
	int32 RevealMaterialID,
	bool bSimplifyPlanar)
{
	if (!TargetMesh || !CutterMesh || TargetMesh->GetTriangleCount() == 0 || CutterMesh->GetTriangleCount() == 0)
	{
		return TargetMesh;
	}

	EnsureMeshAttributesEnabled(TargetMesh);
	EnsureMeshAttributesEnabled(CutterMesh);
	if (RevealMaterialID >= 0)
	{
		UGeometryScriptLibrary_MeshMaterialFunctions::ClearMaterialIDs(CutterMesh, RevealMaterialID);
	}

	FGeometryScriptMeshBooleanOptions BoolOpts;
	BoolOpts.bFillHoles = true;
	BoolOpts.bSimplifyOutput = bSimplifyPlanar;
	BoolOpts.SimplifyPlanarTolerance = 0.02f;
	BoolOpts.bAllowEmptyResult = false;
	BoolOpts.OutputTransformSpace = EGeometryScriptBooleanOutputSpace::TargetTransformSpace;

	UGeometryScriptLibrary_MeshBooleanFunctions::ApplyMeshBoolean(
		TargetMesh,
		FTransform::Identity,
		CutterMesh,
		CutterTransform,
		EGeometryScriptBooleanOperation::Subtract,
		BoolOpts);
	return TargetMesh;
}

UDynamicMesh* UERMonumentGeometryOps::UnionSolid(
	UDynamicMesh* TargetMesh,
	UDynamicMesh* ToolMesh,
	const FTransform& ToolTransform,
	int32 ToolMaterialID,
	bool bSimplifyPlanar)
{
	if (!TargetMesh || !ToolMesh || ToolMesh->GetTriangleCount() == 0)
	{
		return TargetMesh;
	}

	EnsureMeshAttributesEnabled(TargetMesh);
	EnsureMeshAttributesEnabled(ToolMesh);
	if (ToolMaterialID >= 0)
	{
		UGeometryScriptLibrary_MeshMaterialFunctions::ClearMaterialIDs(ToolMesh, ToolMaterialID);
	}

	if (TargetMesh->GetTriangleCount() == 0)
	{
		UGeometryScriptLibrary_MeshBasicEditFunctions::AppendMesh(TargetMesh, ToolMesh, ToolTransform);
		return TargetMesh;
	}

	FGeometryScriptMeshBooleanOptions BoolOpts;
	BoolOpts.bFillHoles = true;
	BoolOpts.bSimplifyOutput = bSimplifyPlanar;
	BoolOpts.SimplifyPlanarTolerance = 0.02f;
	BoolOpts.bAllowEmptyResult = false;
	BoolOpts.OutputTransformSpace = EGeometryScriptBooleanOutputSpace::TargetTransformSpace;

	UGeometryScriptLibrary_MeshBooleanFunctions::ApplyMeshBoolean(
		TargetMesh,
		FTransform::Identity,
		ToolMesh,
		ToolTransform,
		EGeometryScriptBooleanOperation::Union,
		BoolOpts);
	return TargetMesh;
}

UDynamicMesh* UERMonumentGeometryOps::CutFormworkGrooves(
	UDynamicMesh* TargetMesh,
	const FBox& RegionLocal,
	const FVector& StepAxis,
	float SpacingCm,
	float GrooveWidthCm,
	int32 GrooveMaterialID)
{
	if (!TargetMesh || !RegionLocal.IsValid || SpacingCm < 20.f || GrooveWidthCm <= 0.5f)
	{
		return TargetMesh;
	}

	const FVector Axis = StepAxis.GetSafeNormal();
	if (Axis.IsNearlyZero())
	{
		return TargetMesh;
	}

	const FVector Size = RegionLocal.GetSize();
	const FVector Center = RegionLocal.GetCenter();
	const FQuat Rot = FRotationMatrix::MakeFromZ(Axis).ToQuat();

	// Project region extent along StepAxis
	const double HalfExtentAlong = FMath::Abs(Axis.X) * (Size.X * 0.5)
		+ FMath::Abs(Axis.Y) * (Size.Y * 0.5)
		+ FMath::Abs(Axis.Z) * (Size.Z * 0.5);
	const double SpanAlong = HalfExtentAlong * 2.0;
	const int32 NumGrooves = FMath::FloorToInt(SpanAlong / static_cast<double>(SpacingCm));
	if (NumGrooves <= 0)
	{
		return TargetMesh;
	}

	const double CrossExtent = FMath::Max3(Size.X, Size.Y, Size.Z) + 40.0;
	UDynamicMesh* GrooveCutter = CreateTransientMesh(TargetMesh);
	const double StartOffset = -HalfExtentAlong + static_cast<double>(SpacingCm);
	for (int32 Idx = 0; Idx < NumGrooves; ++Idx)
	{
		const double Offset = StartOffset + static_cast<double>(Idx) * static_cast<double>(SpacingCm);
		if (Offset >= HalfExtentAlong - static_cast<double>(GrooveWidthCm))
		{
			break;
		}
		const FTransform BoxTransform(Rot, Center + Axis * Offset);
		AppendSolidBox(
			GrooveCutter,
			BoxTransform,
			FVector(CrossExtent, CrossExtent, static_cast<double>(GrooveWidthCm)),
			GrooveMaterialID,
			0, 0, 0,
			true);
	}

	return CutAperture(TargetMesh, GrooveCutter, FTransform::Identity, GrooveMaterialID, true);
}

UDynamicMesh* UERMonumentGeometryOps::ApplyBrutalistBevel(
	UDynamicMesh* TargetMesh,
	float BevelDistanceCm,
	int32 Subdivisions,
	float CreaseAngleDeg,
	bool bInferMaterialID)
{
	if (!TargetMesh || TargetMesh->GetTriangleCount() == 0 || BevelDistanceCm <= 0.1f)
	{
		return TargetMesh;
	}

	EnsureMeshAttributesEnabled(TargetMesh);
	FGeometryScriptGroupLayer DefaultLayer;
	UGeometryScriptLibrary_MeshPolygroupFunctions::ComputePolygroupsFromAngleThreshold(
		TargetMesh,
		DefaultLayer,
		FMath::Clamp(CreaseAngleDeg, 5.f, 89.f),
		1);

	FGeometryScriptMeshBevelOptions BevelOpts;
	BevelOpts.BevelDistance = BevelDistanceCm;
	BevelOpts.bInferMaterialID = bInferMaterialID;
	BevelOpts.SetMaterialID = 0;
	BevelOpts.Subdivisions = FMath::Clamp(Subdivisions, 0, 4);
	BevelOpts.RoundWeight = Subdivisions > 0 ? 0.65f : 1.0f;

	UGeometryScriptLibrary_MeshModelingFunctions::ApplyMeshPolygroupBevel(TargetMesh, BevelOpts);
	return TargetMesh;
}

UDynamicMesh* UERMonumentGeometryOps::MirrorSymmetry(
	UDynamicMesh* TargetMesh,
	bool bMirrorAcrossY,
	bool bFlipSide)
{
	if (!TargetMesh || TargetMesh->GetTriangleCount() == 0)
	{
		return TargetMesh;
	}

	const FVector PlaneNormal = bMirrorAcrossY ? FVector::RightVector : FVector::ForwardVector;
	const FTransform MirrorFrame(FRotationMatrix::MakeFromZ(PlaneNormal).ToQuat(), FVector::ZeroVector);

	FGeometryScriptMeshMirrorOptions MirrorOpts;
	MirrorOpts.bApplyPlaneCut = true;
	MirrorOpts.bFlipCutSide = bFlipSide;
	MirrorOpts.bWeldAlongPlane = true;

	UGeometryScriptLibrary_MeshBooleanFunctions::ApplyMeshMirror(TargetMesh, MirrorFrame, MirrorOpts);
	return TargetMesh;
}

UDynamicMesh* UERMonumentGeometryOps::RepairAndClean(
	UDynamicMesh* TargetMesh,
	float WeldToleranceCm)
{
	if (!TargetMesh || TargetMesh->GetTriangleCount() == 0)
	{
		return TargetMesh;
	}

	FGeometryScriptWeldEdgesOptions WeldOpts;
	WeldOpts.Tolerance = FMath::Max(1e-4f, WeldToleranceCm);
	WeldOpts.bOnlyUniquePairs = true;
	UGeometryScriptLibrary_MeshRepairFunctions::WeldMeshEdges(TargetMesh, WeldOpts);

	FGeometryScriptRemoveSmallComponentOptions SmallOpts;
	SmallOpts.MinVolume = 1.0f;
	SmallOpts.MinArea = 1.0f;
	SmallOpts.MinTriangleCount = 4;
	UGeometryScriptLibrary_MeshRepairFunctions::RemoveSmallComponents(TargetMesh, SmallOpts);

	UGeometryScriptLibrary_MeshNormalsFunctions::AutoRepairNormals(TargetMesh);
	UGeometryScriptLibrary_MeshRepairFunctions::CompactMesh(TargetMesh);
	return TargetMesh;
}

UDynamicMesh* UERMonumentGeometryOps::FinalizeBrutalistSurface(
	UDynamicMesh* TargetMesh,
	float LocalUVTileSizeCm,
	float SplitNormalAngleDeg,
	bool bComputeTangents)
{
	if (!TargetMesh || TargetMesh->GetTriangleCount() == 0)
	{
		return TargetMesh;
	}

	EnsureMeshAttributesEnabled(TargetMesh);

	// 1. Angle-weighted split normals: smooth curved concrete vaults + crisp architectural arrises.
	FGeometryScriptSplitNormalsOptions SplitOpts;
	SplitOpts.bSplitByOpeningAngle = true;
	SplitOpts.OpeningAngleDeg = FMath::Clamp(SplitNormalAngleDeg, 5.f, 89.f);
	SplitOpts.bSplitByFaceGroup = false;

	FGeometryScriptCalculateNormalsOptions CalcOpts;
	CalcOpts.bAngleWeighted = true;
	CalcOpts.bAreaWeighted = true;

	UGeometryScriptLibrary_MeshNormalsFunctions::ComputeSplitNormals(TargetMesh, SplitOpts, CalcOpts);

	// 2. Local-space Box UV projection: guarantees zero WorldPosition texture sliding on orbiting worlds.
	const float Tile = FMath::Max(10.f, LocalUVTileSizeCm);
	const FTransform BoxTransform(FRotator::ZeroRotator, FVector::ZeroVector, FVector(Tile, Tile, Tile));
	const FGeometryScriptMeshSelection EmptySelection;
	UGeometryScriptLibrary_MeshUVFunctions::SetMeshUVsFromBoxProjection(
		TargetMesh,
		0,
		BoxTransform,
		EmptySelection,
		2);

	// 3. MikkT tangents for Substrate / concrete normal maps & grazing micro-roughness.
	if (bComputeTangents)
	{
		FGeometryScriptTangentsOptions TanOpts;
		TanOpts.Type = EGeometryScriptTangentTypes::FastMikkT;
		TanOpts.UVLayer = 0;
		UGeometryScriptLibrary_MeshNormalsFunctions::ComputeTangents(TargetMesh, TanOpts);
	}

	return TargetMesh;
}
