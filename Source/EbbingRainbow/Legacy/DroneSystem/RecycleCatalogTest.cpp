// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Core/ERAssetCatalog.h"
#include "Legacy/DroneSystem/RecycleStashSubsystem.h"
#include "Legacy/DroneSystem/RecycleTypes.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FERecycleDay1CatalogTest,
	"EbbingRainbow.Recycle.Day1Catalog",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FERecycleDay1CatalogTest::RunTest(const FString& Parameters)
{
	const TArray<ERecycleJunkType> Types = ERecycleJunkCatalog::GetAllTypes();
	TestEqual(TEXT("Day1 has fourteen catalog types"), Types.Num(), ERecycleJunkCatalog::ExpectedTypeCount);

	FString ValidationError;
	const bool bCatalogValid = ERecycleJunkCatalog::ValidateCatalog(ValidationError);
	TestTrue(*FString::Printf(TEXT("catalog self validation: %s"), *ValidationError), bCatalogValid);

	const ERecycleJunkType LegacyTypes[] = {
		ERecycleJunkType::ScrapTin, ERecycleJunkType::CardboardBox,
		ERecycleJunkType::Barrel, ERecycleJunkType::FishingGear,
		ERecycleJunkType::MachinePart, ERecycleJunkType::ClockworkRelic,
		ERecycleJunkType::DroneCore
	};
	for (int32 Index = 0; Index < ERecycleJunkCatalog::LegacyTypeCount; ++Index)
	{
		TestEqual(*FString::Printf(TEXT("legacy enum ID %d is immutable"), Index),
			static_cast<int32>(LegacyTypes[Index]), Index);
		TestEqual(TEXT("catalog lookup never silently remaps an old ID"),
			static_cast<int32>(ERecycleJunkCatalog::GetInfo(LegacyTypes[Index]).Type), Index);
	}
	TestEqual(TEXT("old machine part retains serialization ID four and becomes radiator"),
		ERecycleJunkCatalog::GetInfo(ERecycleJunkType::MachinePart).DisplayName, TEXT("受损散热器"));

	int32 TierCounts[] = { 0, 0, 0, 0 };
	int32 MinValue = MAX_int32;
	int32 MaxValue = 0;
	float MaxRegularLoad = 0.0f;
	float MinHeavyLoad = 2.0f;
	for (const ERecycleJunkType Type : Types)
	{
		const FRecycleJunkTypeInfo& Info = ERecycleJunkCatalog::GetInfo(Type);
		TestTrue(TEXT("every type has a valid stable ID"), ERecycleJunkCatalog::IsValidType(Type));
		++TierCounts[static_cast<uint8>(Info.Tier)];
		MinValue = FMath::Min(MinValue, Info.BaseValue);
		MaxValue = FMath::Max(MaxValue, Info.BaseValue);

		TestFalse(*FString::Printf(TEXT("%s has display text"), *Info.DisplayName), Info.DisplayName.IsEmpty());
		const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Info.MeshPath);
		TestNotNull(*FString::Printf(TEXT("%s mesh exists"), *Info.DisplayName), Mesh);
		if (Mesh && (Type == ERecycleJunkType::IndustrialBattery || Type == ERecycleJunkType::MachinePart ||
			Type == ERecycleJunkType::EncryptedBlackBox))
		{
			const FVector Size = Mesh->GetBoundingBox().GetSize()*Info.GetEffectiveMeshScale();
			TestTrue(TEXT("case fits the winch and exceeds the minimum physics box"),
				Size.GetMin() > 12.0 && Size.GetMax() >= 50.0 && Size.GetMax() < 75.0);
		}
		if (!Info.MaterialPath.IsEmpty())
		{
			TestTrue(*FString::Printf(TEXT("%s override material exists"), *Info.DisplayName),
				LoadObject<UMaterialInterface>(nullptr, *Info.MaterialPath) != nullptr);
		}
		TestTrue(TEXT("catalog mass is positive"), Info.MassKg > 0.0f && Info.PickupRadius > 0.0f);
		TestTrue(TEXT("resource conversion is nonnegative"), Info.OxygenDays >= 0.0f && Info.PowerDays >= 0.0f);
		TestTrue(TEXT("winch load is normalized"), Info.GetWinchLoadFactor() >= 0.0f && Info.GetWinchLoadFactor() <= 1.0f);
		TestEqual(TEXT("intact value equals catalog base"), Info.GetValueAtIntegrity(1.0f, false), Info.BaseValue);
		TestTrue(TEXT("damage strictly reduces value"), Info.GetValueAtIntegrity(0.45f, false) < Info.BaseValue);
		TestTrue(TEXT("shattered object remains recoverable salvage"), Info.GetValueAtIntegrity(0.0f, true) > 0);
		TestTrue(TEXT("shattered object is worth less than damaged intact object"),
			Info.GetValueAtIntegrity(0.0f, true) < Info.GetValueAtIntegrity(0.45f, false));

		if (Info.Tier >= ERecycleJunkTier::T3Precision)
		{
			TestTrue(TEXT("T3/T4 has local emissive identity"), Info.GlowStrength > 0.0f);
			TestTrue(TEXT("T3/T4 has near-field low frequency signature"), Info.RadiationVolume > 0.0f);
		}
		if (Info.IsExtremelyHeavy())
		{
			TestTrue(TEXT("extremely heavy marker is backed by actual mass"), Info.MassKg >= 70.0f);
			MinHeavyLoad = FMath::Min(MinHeavyLoad, Info.GetWinchLoadFactor());
		}
		else
		{
			MaxRegularLoad = FMath::Max(MaxRegularLoad, Info.GetWinchLoadFactor());
		}
	}
	// 目录按业务梯队排序而非质量排序，极重物之间不保证单调；只要求极重档整体压过普通档。
	TestTrue(TEXT("extremely heavy cargo always loads the winch harder than regular cargo"),
		MinHeavyLoad > MaxRegularLoad);
	TestEqual(TEXT("minimum intact price"), MinValue, 15);
	TestEqual(TEXT("maximum intact price"), MaxValue, 600);
	const int32 ExpectedTiers[] = { 3, 4, 4, 3 };
	for (int32 Index = 0; Index < 4; ++Index)
	{
		TestEqual(*FString::Printf(TEXT("T%d count"), Index + 1), TierCounts[Index], ExpectedTiers[Index]);
	}

	// 任何被抽中的类型在当前区域必须有非零目录权重，防止手写白名单再次漏掉新条目。
	FRandomStream Rng(20261210);
	for (const float Distance : { 0.12f, 0.52f, 0.92f })
	{
		for (int32 Sample = 0; Sample < 512; ++Sample)
		{
			const ERecycleJunkType Picked = ERecycleJunkCatalog::PickNaturalType(Rng, Distance);
			TestTrue(TEXT("picked type belongs to requested region"),
				ERecycleJunkCatalog::GetInfo(Picked).GetSpawnWeight(Distance) > 0.0f);
			if (Distance < 0.35f)
			{
				TestTrue(TEXT("T4 never leaks into the starting outskirts"),
					ERecycleJunkCatalog::GetInfo(Picked).Tier < ERecycleJunkTier::T4Anomaly);
			}
		}
	}

	// 内存沙盘验证旧库存累计估值：即使 MachinePart 当前调价，也不应按新 BaseValue 扣旧库存。
	// UGameInstanceSubsystem 声明为 Within=GameInstance，裸 NewObject 会触发 ClassWithin 断言，
	// 因此用临时 GameInstance 作 Outer；不调用 Initialize，保持 bVolatile=true 不写真实存档。
	UGameInstance* ScratchGameInstance = NewObject<UGameInstance>(GetTransientPackage());
	ScratchGameInstance->AddToRoot();
	URecycleStashSubsystem* Stash = NewObject<URecycleStashSubsystem>(ScratchGameInstance);
	FRecycleMissionResult LegacyResult;
	LegacyResult.bValid = true;
	LegacyResult.RecoveredCount = 2;
	LegacyResult.RecoveredValue = 70;
	FRecycleJunkStock LegacyStock;
	LegacyStock.Type = ERecycleJunkType::MachinePart;
	LegacyStock.Count = 2;
	LegacyStock.TotalValue = 70;
	LegacyResult.Items.Add(LegacyStock);
	Stash->AddRecoveredItems(LegacyResult);
	TestTrue(TEXT("historically valued old item can be consumed"), Stash->ConsumeStashItem(ERecycleJunkType::MachinePart));
	TestEqual(TEXT("one legacy item remains"), Stash->GetCount(ERecycleJunkType::MachinePart), 1);
	TestEqual(TEXT("legacy total uses average historical unit value"), Stash->GetTotalValue(), 35);
	TestTrue(TEXT("final legacy item can be consumed"), Stash->ConsumeStashItem(ERecycleJunkType::MachinePart));
	TestEqual(TEXT("empty legacy slot retains no phantom value"), Stash->GetTotalValue(), 0);

	const int32 StockBeforeReject = Stash->GetTotalCount();
	const float PowerBeforeReject = Stash->GetResourceDays(ERecycleResourceKind::Power);
	TestEqual(TEXT("missing stash item produces no resource"),
		Stash->InsertItemForResource(ERecycleJunkType::DroneCore, ERecycleResourceKind::Power, true), 0.0f);
	TestEqual(TEXT("missing stash item cannot mint stock"), Stash->GetTotalCount(), StockBeforeReject);
	TestEqual(TEXT("missing stash item cannot mint power"),
		Stash->GetResourceDays(ERecycleResourceKind::Power), PowerBeforeReject);
	TestEqual(TEXT("unknown future item is quarantined"),
		Stash->InsertItemForResource(static_cast<ERecycleJunkType>(250), ERecycleResourceKind::Power, false), 0.0f);

	ScratchGameInstance->RemoveFromRoot();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FERecycleLegacyLayoutTest,
	"EbbingRainbow.Recycle.LegacyLayout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FERecycleLegacyLayoutTest::RunTest(const FString& Parameters)
{
	// 旧布局内存夹具，不声称替代由旧可执行文件写出的真实 .sav 验收。
	URecycleStashSaveGame* LegacySave = NewObject<URecycleStashSaveGame>();
	LegacySave->CompletedMissions = 6;
	LegacySave->OxygenDays = 2.5f;
	LegacySave->PowerDays = 1.75f;
	LegacySave->Coins = 345;
	for (int32 Index = ERecycleJunkCatalog::LegacyTypeCount - 1; Index >= 0; --Index)
	{
		FRecycleJunkStock Item;
		Item.Type = static_cast<ERecycleJunkType>(Index);
		Item.Count = 1;
		Item.TotalValue = 20 + Index;
		LegacySave->Items.Add(Item);
	}

	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes, true);
	FObjectAndNameAsStringProxyArchive WriteArchive(Writer, true);
	LegacySave->Serialize(WriteArchive);
	TestTrue(TEXT("legacy layout serializes"), Bytes.Num() > 0);

	URecycleStashSaveGame* Loaded = NewObject<URecycleStashSaveGame>();
	FMemoryReader Reader(Bytes, true);
	FObjectAndNameAsStringProxyArchive ReadArchive(Reader, true);
	Loaded->Serialize(ReadArchive);
	TestEqual(TEXT("seven legacy items preserve type/count/value through archive"), Loaded->Items.Num(), 7);
	TestEqual(TEXT("mission counter survives archive"), Loaded->CompletedMissions, 6);
	TestEqual(TEXT("historic coins survive archive"), Loaded->Coins, 345);
	for (const FRecycleJunkStock& Item : Loaded->Items)
	{
		const int32 Index = static_cast<int32>(Item.Type);
		TestTrue(TEXT("legacy type remains in stable range"), Index >= 0 && Index < 7);
		TestEqual(TEXT("legacy count survives archive"), Item.Count, 1);
		TestEqual(TEXT("legacy value survives archive"), Item.TotalValue, 20 + Index);
	}
	return true;
}

#endif
