// Copyright Epic Games, Inc. All Rights Reserved.

#include "Environment/Architecture/ERMonumentBaker.h"

#include "Core/ERLog.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "Engine/StaticMesh.h"
#include "Environment/Architecture/ERMonumentActor.h"
#include "Environment/Architecture/ERMonumentGeometryOps.h"
#include "GeometryScript/CollisionFunctions.h"
#include "GeometryScript/MeshAssetFunctions.h"
#include "Materials/MaterialInterface.h"
#include "PhysicsEngine/BodySetup.h"
#include "UDynamicMesh.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Blueprint.h"
#include "Engine/Engine.h"
#include "GeometryScript/CreateNewAssetUtilityFunctions.h"
#include "HAL/ConsoleManager.h"
#include "HAL/PlatformFileManager.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "PackageTools.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#endif

namespace
{
#if WITH_EDITOR
	FString SanitizeFolderPath(const FString& RawFolder)
	{
		FString Folder = RawFolder.TrimStartAndEnd();
		Folder.ReplaceInline(TEXT("\\"), TEXT("/"));
		while (Folder.EndsWith(TEXT("/")))
		{
			Folder.LeftChopInline(1);
		}
		if (Folder.IsEmpty())
		{
			Folder = TEXT("/Game/Architecture/Generated");
		}
		if (!Folder.StartsWith(TEXT("/Game")))
		{
			Folder = TEXT("/Game/") + Folder.TrimChar(TEXT('/'));
		}
		return Folder;
	}

	FString SanitizeAssetToken(const FString& RawToken, const TCHAR* Fallback)
	{
		FString Clean;
		Clean.Reserve(RawToken.Len());
		for (TCHAR Ch : RawToken)
		{
			if (FChar::IsAlnum(Ch) || Ch == TEXT('_'))
			{
				Clean.AppendChar(Ch);
			}
			else if (Ch == TEXT(' ') || Ch == TEXT('-'))
			{
				Clean.AppendChar(TEXT('_'));
			}
		}
		return Clean.IsEmpty() ? FString(Fallback) : Clean;
	}

	bool SavePackageAssetToDisk(UPackage* Package, UObject* Asset, FString& OutError)
	{
		if (!Package || !Asset)
		{
			OutError = TEXT("Null package or asset");
			return false;
		}

		const FString PackageName = Package->GetName();
		const FString Filename = FPackageName::LongPackageNameToFilename(
			PackageName,
			FPackageName::GetAssetPackageExtension());

		IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
		if (PlatformFile.FileExists(*Filename))
		{
			PlatformFile.SetReadOnly(*Filename, false);
		}

		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		SaveArgs.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Asset, *Filename, SaveArgs);
		if (!bSaved)
		{
			OutError = FString::Printf(TEXT("Failed to save %s"), *Filename);
		}
		return bSaved;
	}

	void ApplyMonumentStaticMeshSettings(
		UStaticMesh* StaticMesh,
		const FERMonumentPartSpec& Part,
		const FERMonumentBakeSettings& Settings)
	{
		if (!StaticMesh)
		{
			return;
		}

		const bool bUseNanite = Settings.bEnableNanite && Part.bEnableNanite;
		FMeshNaniteSettings Nanite = StaticMesh->GetNaniteSettings();
		Nanite.bEnabled = bUseNanite;
		Nanite.bExplicitTangents = true;
		Nanite.bLerpUVs = true;
		Nanite.KeepPercentTriangles = 1.0f;
		Nanite.FallbackTarget = ENaniteFallbackTarget::PercentTriangles;
		Nanite.FallbackPercentTriangles = FMath::Clamp(Part.FallbackPercentTriangles * 0.01f, 0.05f, 1.0f);
		StaticMesh->SetNaniteSettings(Nanite);

		StaticMesh->bSupportRayTracing = Part.bVisibleInRayTracing;

		if (StaticMesh->GetNumSourceModels() > 0)
		{
			FStaticMeshSourceModel& SrcModel = StaticMesh->GetSourceModel(0);
			SrcModel.BuildSettings.bRecomputeNormals = false;
			SrcModel.BuildSettings.bRecomputeTangents = false;
			SrcModel.BuildSettings.bGenerateLightmapUVs = Settings.bGenerateLightmapUVs;
			SrcModel.BuildSettings.bUseMikkTSpace = true;
			SrcModel.BuildSettings.DistanceFieldResolutionScale = FMath::Clamp(
				Part.DistanceFieldResolutionScale > 0.f ? Part.DistanceFieldResolutionScale : Settings.DefaultDistanceFieldScale,
				0.5f, 4.0f);
		}

		// Assign named material slots (matching DynamicMesh MaterialIDs 0..N)
		if (!Part.Materials.IsEmpty())
		{
			TArray<FStaticMaterial> StaticMaterials;
			StaticMaterials.Reserve(Part.Materials.Num());
			for (int32 SlotIdx = 0; SlotIdx < Part.Materials.Num(); ++SlotIdx)
			{
				const FERMonumentMaterialSlot& Slot = Part.Materials[SlotIdx];
				const FName SlotName = Slot.SlotName.IsNone()
					? FName(*FString::Printf(TEXT("Slot_%d"), SlotIdx))
					: Slot.SlotName;
				FStaticMaterial Mat(Slot.Material.Get(), SlotName, SlotName);
				StaticMaterials.Add(Mat);
			}
			StaticMesh->SetStaticMaterials(StaticMaterials);
		}

		// Configure Chaos collision cleanly according to Part.CollisionMode
		StaticMesh->CreateBodySetup();
		UBodySetup* BodySetup = StaticMesh->GetBodySetup();
		if (BodySetup)
		{
			FGeometryScriptSetStaticMeshCollisionOptions StaticColOpts;
			StaticColOpts.bMarkAsCustomized = true;

			if (Part.CollisionMode == EERMonumentCollisionMode::NoCollision)
			{
				BodySetup->AggGeom.EmptyElements();
				BodySetup->CollisionTraceFlag = CTF_UseDefault;
			}
			else if (Part.CollisionMode == EERMonumentCollisionMode::ComplexAsSimple)
			{
				BodySetup->AggGeom.EmptyElements();
				BodySetup->CollisionTraceFlag = CTF_UseComplexAsSimple;
			}
			else if (Part.CollisionMode == EERMonumentCollisionMode::AutoConvexHulls)
			{
				BodySetup->CollisionTraceFlag = CTF_UseDefault;
				FGeometryScriptCollisionFromMeshOptions HullOpts;
				HullOpts.bEmitTransaction = false;
				HullOpts.Method = EGeometryScriptCollisionGenerationMethod::ConvexHulls;
				HullOpts.bSimplifyHulls = true;
				HullOpts.MaxConvexHullsPerMesh = FMath::Clamp(Part.MaxConvexHulls, 1, 64);
				HullOpts.ConvexHullTargetFaceCount = FMath::Clamp(Part.ConvexHullTargetFaceCount, 8, 64);
				UGeometryScriptLibrary_CollisionFunctions::SetStaticMeshCollisionFromMesh(
					Part.VisualMesh.Get(),
					StaticMesh,
					HullOpts,
					StaticColOpts);
			}
			else if (Part.CollisionMode == EERMonumentCollisionMode::CustomCollisionMesh)
			{
				UDynamicMesh* SourceColMesh = Part.CollisionMesh ? Part.CollisionMesh.Get() : Part.VisualMesh.Get();
				BodySetup->CollisionTraceFlag = CTF_UseDefault;
				FGeometryScriptCollisionFromMeshOptions HullOpts;
				HullOpts.bEmitTransaction = false;
				HullOpts.Method = EGeometryScriptCollisionGenerationMethod::ConvexHulls;
				HullOpts.bSimplifyHulls = true;
				HullOpts.MaxConvexHullsPerMesh = FMath::Clamp(Part.MaxConvexHulls, 1, 64);
				HullOpts.ConvexHullTargetFaceCount = FMath::Clamp(Part.ConvexHullTargetFaceCount, 8, 64);
				UGeometryScriptLibrary_CollisionFunctions::SetStaticMeshCollisionFromMesh(
					SourceColMesh,
					StaticMesh,
					HullOpts,
					StaticColOpts);
			}
			BodySetup->InvalidatePhysicsData();
			BodySetup->CreatePhysicsMeshes();
		}

		StaticMesh->Build(false);
		StaticMesh->PostEditChange();
		StaticMesh->MarkPackageDirty();
	}
#endif // WITH_EDITOR
}

FERMonumentBakeResult UERMonumentBakeLibrary::BakeMonumentParts(
	const TArray<FERMonumentPartSpec>& Parts,
	const FERMonumentBakeSettings& Settings)
{
	FERMonumentBakeResult Result;

#if !WITH_EDITOR
	Result.Summary = TEXT("BakeMonumentParts is editor-only.");
	UE_LOG(LogEbbingRainbow, Warning, TEXT("[Monument] %s"), *Result.Summary);
	return Result;
#else
	if (Parts.IsEmpty())
	{
		Result.Summary = TEXT("No monument parts generated to bake.");
		UE_LOG(LogEbbingRainbow, Warning, TEXT("[Monument] %s"), *Result.Summary);
		return Result;
	}

	const FString Folder = SanitizeFolderPath(Settings.OutputFolder);
	const FString Prefix = SanitizeAssetToken(Settings.AssetPrefix, TEXT("Monument"));

	int32 TotalTris = 0;
	int32 SavedCount = 0;

	for (int32 PartIdx = 0; PartIdx < Parts.Num(); ++PartIdx)
	{
		const FERMonumentPartSpec& Part = Parts[PartIdx];
		if (!Part.VisualMesh || Part.VisualMesh->GetTriangleCount() == 0)
		{
			UE_LOG(LogEbbingRainbow, Warning,
				TEXT("[Monument] Skipping empty part '%s' during bake."),
				*Part.PartName.ToString());
			continue;
		}

		const FString PartToken = SanitizeAssetToken(
			Part.PartName.IsNone() ? FString::Printf(TEXT("Part%d"), PartIdx) : Part.PartName.ToString(),
			TEXT("Part"));
		const FString AssetName = FString::Printf(TEXT("SM_%s_%s"), *Prefix, *PartToken);
		const FString PackagePath = FString::Printf(TEXT("%s/%s"), *Folder, *AssetName);
		const FString ObjectPath = FString::Printf(TEXT("%s.%s"), *PackagePath, *AssetName);

		UStaticMesh* TargetMesh = LoadObject<UStaticMesh>(nullptr, *ObjectPath);
		EGeometryScriptOutcomePins Outcome = EGeometryScriptOutcomePins::Failure;

		if (TargetMesh)
		{
			FGeometryScriptCopyMeshToAssetOptions CopyOpts;
			CopyOpts.bEnableRecomputeNormals = false;
			CopyOpts.bEnableRecomputeTangents = false;
			CopyOpts.bEnableRemoveDegenerates = false;
			CopyOpts.bReplaceMaterials = !Part.Materials.IsEmpty();
			CopyOpts.NewMaterialUsage = ECopyMeshToAssetUseNewMaterialsOptions::ReplaceAssetMaterials;
			for (int32 MatIdx = 0; MatIdx < Part.Materials.Num(); ++MatIdx)
			{
				CopyOpts.NewMaterials.Add(Part.Materials[MatIdx].Material);
				CopyOpts.NewMaterialSlotNames.Add(Part.Materials[MatIdx].SlotName);
			}
			CopyOpts.GenerateLightmapUVs = Settings.bGenerateLightmapUVs
				? EGeometryScriptGenerateLightmapUVOptions::GenerateLightmapUVs
				: EGeometryScriptGenerateLightmapUVOptions::DoNotGenerateLightmapUVs;
			CopyOpts.bApplyNaniteSettings = false; // Configured explicitly below for full UE 5.9 fidelity
			CopyOpts.bEmitTransaction = false;
			CopyOpts.bDeferMeshPostEditChange = true;

			FGeometryScriptMeshWriteLOD WriteLOD;
			WriteLOD.LODIndex = 0;
			UGeometryScriptLibrary_StaticMeshFunctions::CopyMeshToStaticMesh(
				Part.VisualMesh.Get(),
				TargetMesh,
				CopyOpts,
				WriteLOD,
				Outcome,
				true);
		}
		else
		{
			FGeometryScriptCreateNewStaticMeshAssetOptions CreateOpts;
			CreateOpts.bEnableRecomputeNormals = false;
			CreateOpts.bEnableRecomputeTangents = false;
			CreateOpts.bEnableNanite = Settings.bEnableNanite && Part.bEnableNanite;
			CreateOpts.NaniteSettings.bEnabled = CreateOpts.bEnableNanite;
			CreateOpts.bEnableCollision = (Part.CollisionMode != EERMonumentCollisionMode::NoCollision);
			CreateOpts.CollisionMode = (Part.CollisionMode == EERMonumentCollisionMode::ComplexAsSimple)
				? ECollisionTraceFlag::CTF_UseComplexAsSimple
				: ECollisionTraceFlag::CTF_UseDefault;

			TargetMesh = UGeometryScriptLibrary_CreateNewAssetFunctions::CreateNewStaticMeshAssetFromMesh(
				Part.VisualMesh.Get(),
				PackagePath,
				CreateOpts,
				Outcome);
		}

		if (Outcome != EGeometryScriptOutcomePins::Success || !TargetMesh)
		{
			Result.Summary = FString::Printf(TEXT("Failed baking part '%s' to %s"), *Part.PartName.ToString(), *PackagePath);
			UE_LOG(LogEbbingRainbow, Error, TEXT("[Monument] %s"), *Result.Summary);
			return Result;
		}

		ApplyMonumentStaticMeshSettings(TargetMesh, Part, Settings);

		if (Settings.bAutoSaveBakedAssets)
		{
			FString SaveErr;
			if (SavePackageAssetToDisk(TargetMesh->GetOutermost(), TargetMesh, SaveErr))
			{
				++SavedCount;
			}
			else
			{
				UE_LOG(LogEbbingRainbow, Warning, TEXT("[Monument] %s"), *SaveErr);
			}
		}

		FERMonumentBakedPart Baked;
		Baked.PartName = Part.PartName;
		Baked.StaticMesh = TargetMesh;
		Baked.RelativeTransform = Part.RelativeTransform;
		Baked.CollisionMode = Part.CollisionMode;
		Baked.bCastShadow = Part.bCastShadow;
		Baked.bAffectDistanceFieldLighting = Part.bAffectDistanceFieldLighting;
		Baked.bVisibleInRayTracing = Part.bVisibleInRayTracing;
		Baked.BakedTriangleCount = Part.VisualMesh->GetTriangleCount();
		TotalTris += Baked.BakedTriangleCount;
		Result.BakedParts.Add(Baked);
	}

	Result.bSuccess = !Result.BakedParts.IsEmpty();
	Result.TotalTriangles = TotalTris;
	Result.Summary = FString::Printf(
		TEXT("Baked %d part(s), %d tris (Nanite=%s, DF=%.1fx, Saved=%d) -> %s/SM_%s_*"),
		Result.BakedParts.Num(),
		TotalTris,
		Settings.bEnableNanite ? TEXT("ON") : TEXT("OFF"),
		Settings.DefaultDistanceFieldScale,
		SavedCount,
		*Folder,
		*Prefix);

	UE_LOG(LogEbbingRainbow, Display, TEXT("[Monument] %s"), *Result.Summary);
	return Result;
#endif
}

FERMonumentBakeResult UERMonumentBakeLibrary::BakeMonumentActor(AERMonumentActor* MonumentActor)
{
	FERMonumentBakeResult Result;
	if (!MonumentActor)
	{
		Result.Summary = TEXT("BakeMonumentActor: MonumentActor is null.");
		return Result;
	}

	TArray<FERMonumentPartSpec> Parts;
	MonumentActor->BuildMonumentParts(EERMonumentQualityTier::Bake, Parts);
	Result = BakeMonumentParts(Parts, MonumentActor->BakeSettings);

#if WITH_EDITOR
	if (Result.bSuccess)
	{
		MonumentActor->Modify();
		MonumentActor->BakedParts = Result.BakedParts;
		MonumentActor->LastBakeSummary = Result.Summary;
		MonumentActor->DisplayMode = EERMonumentDisplayMode::BakedStaticMesh;
		MonumentActor->RebuildMonumentVisuals();
		MonumentActor->MarkPackageDirty();
	}
#endif
	return Result;
}

bool UERMonumentBakeLibrary::ExportMonumentActorBlueprint(
	AERMonumentActor* MonumentActor,
	FString& OutBlueprintAssetPath,
	FString& OutError)
{
#if !WITH_EDITOR
	OutError = TEXT("ExportMonumentActorBlueprint is editor-only.");
	return false;
#else
	if (!MonumentActor)
	{
		OutError = TEXT("MonumentActor is null.");
		return false;
	}

	const FString Folder = SanitizeFolderPath(MonumentActor->BakeSettings.OutputFolder);
	const FString Prefix = SanitizeAssetToken(MonumentActor->BakeSettings.AssetPrefix, TEXT("Monument"));
	const FString BpName = FString::Printf(TEXT("BP_%s"), *Prefix);
	const FString BpPackagePath = FString::Printf(TEXT("%s/%s"), *Folder, *BpName);
	const FString BpObjectPath = FString::Printf(TEXT("%s.%s"), *BpPackagePath, *BpName);
	OutBlueprintAssetPath = BpPackagePath;

	UBlueprint* Blueprint = LoadObject<UBlueprint>(nullptr, *BpObjectPath);
	if (!Blueprint)
	{
		FKismetEditorUtilities::FCreateBlueprintFromActorParams Params;
		Params.bReplaceActor = false;
		Params.bKeepMobility = true;
		Params.bDeferCompilation = false;
		Params.bOpenBlueprint = false;
		Blueprint = FKismetEditorUtilities::CreateBlueprintFromActor(BpPackagePath, MonumentActor, Params);
		if (!Blueprint)
		{
			OutError = FString::Printf(TEXT("CreateBlueprintFromActor failed for %s"), *BpPackagePath);
			return false;
		}
		FAssetRegistryModule::AssetCreated(Blueprint);
	}
	else if (Blueprint->GeneratedClass)
	{
		AERMonumentActor* CDO = Cast<AERMonumentActor>(Blueprint->GeneratedClass->GetDefaultObject());
		if (CDO)
		{
			UEngine::FCopyPropertiesForUnrelatedObjectsParams CopyParams;
			CopyParams.bNotifyObjectReplacement = false;
			CopyParams.bClearReferences = false;
			UEngine::CopyPropertiesForUnrelatedObjects(MonumentActor, CDO, CopyParams);
			CDO->BakedParts = MonumentActor->BakedParts;
			CDO->BakeSettings = MonumentActor->BakeSettings;
			CDO->DisplayMode = EERMonumentDisplayMode::BakedStaticMesh;
			CDO->LastBakeSummary = MonumentActor->LastBakeSummary;
			FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
			FKismetEditorUtilities::CompileBlueprint(Blueprint);
		}
	}

	if (MonumentActor->BakeSettings.bAutoSaveBakedAssets)
	{
		if (!SavePackageAssetToDisk(Blueprint->GetOutermost(), Blueprint, OutError))
		{
			return false;
		}
	}

	UE_LOG(LogEbbingRainbow, Display, TEXT("[Monument] Exported reusable Blueprint Actor: %s"), *BpPackagePath);
	return true;
#endif
}

bool UERMonumentBakeLibrary::RunMonumentPipelineSelfTest(FString& OutReport)
{
	// 1. Construct a Dune-style curvilinear brutalist monolith arch using all core ops:
	//    AppendCurvedLoft -> ThickenShell -> CutAperture (lancet skylight) -> ApplyBrutalistBevel -> FinalizeBrutalistSurface
	UDynamicMesh* ShellMesh = UERMonumentGeometryOps::CreateTransientMesh(GetTransientPackage());
	if (!ShellMesh)
	{
		OutReport = TEXT("FAIL: CreateTransientMesh returned null.");
		return false;
	}

	TArray<TArray<FVector>> Rings;
	constexpr int32 NumRings = 8;
	constexpr int32 RingSides = 12;
	Rings.Reserve(NumRings);
	for (int32 R = 0; R < NumRings; ++R)
	{
		const double T = static_cast<double>(R) / static_cast<double>(NumRings - 1);
		const double Z = T * 2400.0; // 24 m tall test spire
		const double RadiusX = FMath::Lerp(900.0, 320.0, FMath::Pow(T, 1.8));
		const double RadiusY = FMath::Lerp(750.0, 260.0, FMath::Pow(T, 1.4));
		TArray<FVector> Ring;
		Ring.Reserve(RingSides);
		for (int32 S = 0; S < RingSides; ++S)
		{
			const double Angle = (UE_TWO_PI * static_cast<double>(S)) / static_cast<double>(RingSides);
			Ring.Emplace(RadiusX * FMath::Cos(Angle), RadiusY * FMath::Sin(Angle), Z);
		}
		Rings.Add(MoveTemp(Ring));
	}

	UERMonumentGeometryOps::AppendCurvedLoft(ShellMesh, Rings, 0, true, true);
	const int32 LoftTris = ShellMesh->GetTriangleCount();

	// Cut a monumental vertical shadow slit through the curved shell (overshoot avoids coplanar artifacts)
	UDynamicMesh* SlitCutter = UERMonumentGeometryOps::CreateTransientMesh(GetTransientPackage());
	UERMonumentGeometryOps::AppendSolidBox(
		SlitCutter,
		FTransform(FVector(0.0, 0.0, 1200.0)),
		FVector(2400.0, 220.0, 1800.0),
		1);
	UERMonumentGeometryOps::CutAperture(ShellMesh, SlitCutter, FTransform::Identity, 1, true);
	const int32 CutTris = ShellMesh->GetTriangleCount();

	// Brutalist edge bevel + local-space Box UV + split normals + MikkT tangents
	UERMonumentGeometryOps::ApplyBrutalistBevel(ShellMesh, 8.f, 1, 35.f, true);
	UERMonumentGeometryOps::FinalizeBrutalistSurface(ShellMesh, 400.f, 32.f, true);

	int32 FinalTris = 0;
	bool bHasNormals = false;
	bool bHasUV0 = false;
	bool bHasTangents = false;
	bool bHasMatIds = false;
	bool bFoundRevealMat = false;
	FBox Bounds(EForceInit::ForceInit);

	ShellMesh->ProcessMesh([&](const UE::Geometry::FDynamicMesh3& M)
	{
		FinalTris = M.TriangleCount();
		if (M.HasAttributes())
		{
			bHasNormals = (M.Attributes()->PrimaryNormals() != nullptr && M.Attributes()->PrimaryNormals()->ElementCount() > 0);
			bHasUV0 = (M.Attributes()->PrimaryUV() != nullptr && M.Attributes()->PrimaryUV()->ElementCount() > 0);
			bHasTangents = (M.Attributes()->PrimaryTangents() != nullptr && M.Attributes()->PrimaryTangents()->ElementCount() > 0);
			if (const UE::Geometry::FDynamicMeshMaterialAttribute* MatAttr = M.Attributes()->GetMaterialID())
			{
				bHasMatIds = true;
				for (int32 Tid : M.TriangleIndicesItr())
				{
					if (MatAttr->GetValue(Tid) == 1)
					{
						bFoundRevealMat = true;
						break;
					}
				}
			}
		}
		for (int32 Vid : M.VertexIndicesItr())
		{
			Bounds += FVector(M.GetVertex(Vid));
		}
	});

	const bool bGeomOk = (LoftTris > 100) && (CutTris > 100) && (FinalTris > CutTris)
		&& bHasNormals && bHasUV0 && bHasTangents && bHasMatIds && bFoundRevealMat
		&& Bounds.IsValid && Bounds.GetSize().Z > 2000.0;

	if (!bGeomOk)
	{
		OutReport = FString::Printf(
			TEXT("FAIL: Monument GeometryOps check failed (Loft=%d Cut=%d Final=%d N=%d UV=%d Tan=%d Mat=%d Reveal=%d SizeZ=%.1f)"),
			LoftTris, CutTris, FinalTris,
			bHasNormals ? 1 : 0, bHasUV0 ? 1 : 0, bHasTangents ? 1 : 0,
			bHasMatIds ? 1 : 0, bFoundRevealMat ? 1 : 0,
			Bounds.IsValid ? Bounds.GetSize().Z : 0.0);
		UE_LOG(LogEbbingRainbow, Error, TEXT("[Monument] %s"), *OutReport);
		return false;
	}

#if WITH_EDITOR
	// 2. Editor-only in-memory StaticMesh bake verification (Nanite + Lumen DF + Chaos, no disk write)
	UStaticMesh* TempSM = NewObject<UStaticMesh>(GetTransientPackage(), NAME_None, RF_Transient);
	EGeometryScriptOutcomePins CopyOutcome = EGeometryScriptOutcomePins::Failure;
	FGeometryScriptCopyMeshToAssetOptions CopyOpts;
	CopyOpts.bEnableRecomputeNormals = false;
	CopyOpts.bEnableRecomputeTangents = false;
	CopyOpts.bEmitTransaction = false;
	CopyOpts.bDeferMeshPostEditChange = true;
	FGeometryScriptMeshWriteLOD WriteLOD;
	WriteLOD.LODIndex = 0;

	UGeometryScriptLibrary_StaticMeshFunctions::CopyMeshToStaticMesh(
		ShellMesh,
		TempSM,
		CopyOpts,
		WriteLOD,
		CopyOutcome,
		true);

	FERMonumentPartSpec TestPart;
	TestPart.PartName = TEXT("SelfTestShell");
	TestPart.VisualMesh = ShellMesh;
	TestPart.CollisionMode = EERMonumentCollisionMode::AutoConvexHulls;
	TestPart.bEnableNanite = true;
	TestPart.DistanceFieldResolutionScale = 2.0f;
	TestPart.MaxConvexHulls = 8;

	FERMonumentBakeSettings TestSettings;
	TestSettings.bEnableNanite = true;
	TestSettings.bAutoSaveBakedAssets = false;
	ApplyMonumentStaticMeshSettings(TempSM, TestPart, TestSettings);

	const bool bNaniteOk = TempSM->GetNaniteSettings().bEnabled != 0;
	const bool bDFOk = (TempSM->GetNumSourceModels() > 0)
		&& FMath::IsNearlyEqual(TempSM->GetSourceModel(0).BuildSettings.DistanceFieldResolutionScale, 2.0f, 0.01f);
	const int32 ConvexCount = TempSM->GetBodySetup() ? TempSM->GetBodySetup()->AggGeom.ConvexElems.Num() : 0;
	const bool bBakeOk = (CopyOutcome == EGeometryScriptOutcomePins::Success) && bNaniteOk && bDFOk && (ConvexCount > 0);

	if (!bBakeOk)
	{
		OutReport = FString::Printf(
			TEXT("FAIL: Monument StaticMesh bake check failed (Copy=%d Nanite=%d DF=%d ChaosConvex=%d)"),
			CopyOutcome == EGeometryScriptOutcomePins::Success ? 1 : 0,
			bNaniteOk ? 1 : 0, bDFOk ? 1 : 0, ConvexCount);
		UE_LOG(LogEbbingRainbow, Error, TEXT("[Monument] %s"), *OutReport);
		return false;
	}

	OutReport = FString::Printf(
		TEXT("Monument Pipeline PASS (Loft=%d -> Cut=%d -> Bevel=%d tris | UV0+MikkT+RevealMat OK | Nanite=ON LumenDF=2.0x ChaosHulls=%d)"),
		LoftTris, CutTris, FinalTris, ConvexCount);
#else
	OutReport = FString::Printf(
		TEXT("Monument Pipeline PASS (Loft=%d -> Cut=%d -> Bevel=%d tris | UV0+MikkT+RevealMat OK)"),
		LoftTris, CutTris, FinalTris);
#endif

	UE_LOG(LogEbbingRainbow, Display, TEXT("[Monument] %s"), *OutReport);
	return true;
}

#if !UE_BUILD_SHIPPING && WITH_EDITOR
static FAutoConsoleCommand GMonumentSelfTestCmd(
	TEXT("ER.MonumentSelfTest"),
	TEXT("Verify the Geometry Script monumental architecture pipeline (Loft, Boolean, Bevel, Local UV, Nanite/Lumen/Chaos bake)."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		FString Report;
		UERMonumentBakeLibrary::RunMonumentPipelineSelfTest(Report);
	}));
#endif
