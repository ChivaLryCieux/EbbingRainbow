// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Legacy/DroneSystem/RecyclePoiActor.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "Sound/SoundWave.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FERecycleDay4PoiTest,
	"EbbingRainbow.Recycle.Day4Poi",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FERecycleDay4PoiTest::RunTest(const FString& Parameters)
{
	const ERecyclePoiKind Kinds[] = {
		ERecyclePoiKind::ObservationCabin,
		ERecyclePoiKind::Bunker07,
		ERecyclePoiKind::WreckageField,
	};
	TSet<UStaticMesh*> StationMeshes;
	TSet<USoundWave*> Sounds;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		USoundWave* Sound = ARecyclePoiActor::LoadStationSound(Index);
		if (TestNotNull(TEXT("station audio loads"), Sound))
		{
			Sounds.Add(Sound);
			TestTrue(TEXT("station audio is a short spatial one-shot"),
				Sound->NumChannels == 1 && !Sound->IsLooping() && Sound->GetDuration() > .5f && Sound->GetDuration() < 4.f);
		}
		UStaticMesh* Mesh = ARecyclePoiActor::LoadStationMesh(Index);
		if (!TestNotNull(TEXT("station mesh loads"), Mesh)) { continue; }
		StationMeshes.Add(Mesh);
		TestTrue(TEXT("station has a dedicated flicker slot"), Mesh->GetMaterialIndex(TEXT("Signal")) != INDEX_NONE);
		TestTrue(TEXT("station uses full scale geometry"), Mesh->GetBoundingBox().GetSize().X > 600);
		TestTrue(TEXT("openings use per-triangle collision"), Mesh->GetBodySetup() &&
			Mesh->GetBodySetup()->GetCollisionTraceFlag() == CTF_UseComplexAsSimple);
		for (const FStaticMaterial& Slot : Mesh->GetStaticMaterials())
		{
			TestTrue(TEXT("station material is bound"), Slot.MaterialInterface != nullptr);
		}
	}
	TestEqual(TEXT("four distinct stations"), StationMeshes.Num(), 4);
	TestEqual(TEXT("four distinct sounds"), Sounds.Num(), 4);
	for (const ERecyclePoiKind Kind : Kinds)
	{
		const FString KindLabel = FString::Printf(TEXT("kind %d"), static_cast<int32>(Kind));
		TestTrue(*FString::Printf(TEXT("%s light intensity is sane"), *KindLabel),
			ARecyclePoiActor::GetLightBaseIntensity(Kind) > 0.0f);
		const float Attenuation = ARecyclePoiActor::GetLightAttenuationRadius(Kind);
		TestTrue(*FString::Printf(TEXT("%s light stays local"), *KindLabel),
			Attenuation >= 1000.0f && Attenuation <= 2500.0f);
		TestTrue(*FString::Printf(TEXT("%s exclusion radius is sane"), *KindLabel),
			ARecyclePoiActor::GetExclusionRadiusForKind(Kind) >= 600.0f);
	}

	TestEqual(TEXT("cabins and bunker use emergency flicker"),
		static_cast<int32>(ARecyclePoiActor::GetLightModeForKind(ERecyclePoiKind::ObservationCabin)),
		static_cast<int32>(ERecyclePoiLightMode::EmergencyCold));
	TestEqual(TEXT("bunker uses emergency flicker"),
		static_cast<int32>(ARecyclePoiActor::GetLightModeForKind(ERecyclePoiKind::Bunker07)),
		static_cast<int32>(ERecyclePoiLightMode::EmergencyCold));
	TestEqual(TEXT("wreckage uses spark flicker"),
		static_cast<int32>(ARecyclePoiActor::GetLightModeForKind(ERecyclePoiKind::WreckageField)),
		static_cast<int32>(ERecyclePoiLightMode::SparkBurst));

	// 闪烁纯函数：全部落入 0..1；应急灯大体常亮但有掉电熄灭，电火花大体熄灭但有爆闪。
	for (const ERecyclePoiLightMode Mode : { ERecyclePoiLightMode::EmergencyCold, ERecyclePoiLightMode::SparkBurst })
	{
		float MinLevel = 1.0f;
		float MaxLevel = 0.0f;
		float Sum = 0.0f;
		int32 Samples = 0;
		for (float Time = 0.0f; Time < 20.0f; Time += 0.05f)
		{
			const float Level = ARecyclePoiActor::EvaluateFlickerLevel(Mode, Time, 7.3f);
			TestTrue(TEXT("flicker level stays in range"), Level >= 0.0f && Level <= 1.0f);
			MinLevel = FMath::Min(MinLevel, Level);
			MaxLevel = FMath::Max(MaxLevel, Level);
			Sum += Level;
			++Samples;
		}
		const float Mean = Sum / FMath::Max(1, Samples);
		if (Mode == ERecyclePoiLightMode::EmergencyCold)
		{
			TestTrue(TEXT("emergency lamp reaches full brightness"), MaxLevel > 0.8f);
			TestTrue(TEXT("emergency lamp drops out"), MinLevel < 0.2f);
			TestTrue(TEXT("emergency lamp is mostly on"), Mean > 0.5f);
		}
		else
		{
			TestTrue(TEXT("spark burst reaches full brightness"), MaxLevel > 0.8f);
			TestTrue(TEXT("spark rests dark between bursts"), MinLevel < 0.1f);
			TestTrue(TEXT("spark is mostly dark"), Mean < 0.35f);
		}
	}

	return true;
}

#endif
