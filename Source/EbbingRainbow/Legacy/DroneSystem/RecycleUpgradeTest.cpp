// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Legacy/DroneSystem/RecycleStashSubsystem.h"
#include "Legacy/DroneSystem/RecycleTypes.h"
#include "Legacy/DroneSystem/RecycleUpgradeSubsystem.h"
#include "Legacy/DroneSystem/RecycleUpgradeTypes.h"
#include "Engine/GameInstance.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "Legacy/Stock/StockMarketSubsystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FERecycleDay2UpgradesTest,
	"EbbingRainbow.Recycle.Day2Upgrades",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FERecycleDay2UpgradesTest::RunTest(const FString& Parameters)
{
	FString ValidationError;
	const bool bCatalogValid = ERecycleUpgradeCatalog::ValidateCatalog(ValidationError);
	TestTrue(*FString::Printf(TEXT("upgrade catalog self validation: %s"), *ValidationError), bCatalogValid);

	const TArray<ERecycleUpgradeId> AllIds = ERecycleUpgradeCatalog::GetAllIds();
	TestEqual(TEXT("Day2 catalog has 10 entries"), AllIds.Num(), ERecycleUpgradeCatalog::ExpectedUpgradeCount);
	TestEqual(TEXT("SoloNightGear tree has 3 entries"), ERecycleUpgradeCatalog::GetIdsInTree(ERecycleUpgradeTree::SoloNightGear).Num(), 3);
	TestEqual(TEXT("DroneFleetWinch tree has 3 entries"), ERecycleUpgradeCatalog::GetIdsInTree(ERecycleUpgradeTree::DroneFleetWinch).Num(), 3);
	TestEqual(TEXT("PulseScan tree has 1 entry"), ERecycleUpgradeCatalog::GetIdsInTree(ERecycleUpgradeTree::PulseScan).Num(), 1);
	TestEqual(TEXT("FinanceOps tree has 3 entries"), ERecycleUpgradeCatalog::GetIdsInTree(ERecycleUpgradeTree::FinanceOps).Num(), 3);

	UGameInstance* ScratchGI = NewObject<UGameInstance>(GetTransientPackage());
	ScratchGI->AddToRoot();
	URecycleStashSubsystem* Stash = NewObject<URecycleStashSubsystem>(ScratchGI);
	UStockMarketSubsystem* Market = NewObject<UStockMarketSubsystem>(ScratchGI);
	URecycleUpgradeSubsystem* Upgrades = NewObject<URecycleUpgradeSubsystem>(ScratchGI);

	// 初始默认值检查
	TestEqual(TEXT("base drone fleet cap starts at 2"), Upgrades->GetDroneFleetCap(), 2);
	TestEqual(TEXT("base crouch speed starts at 310"), Upgrades->GetCrouchMoveSpeed(), 310.0f);
	TestEqual(TEXT("base scan cooldown starts at 10s"), Upgrades->GetScanCooldownDuration(), 10.0f);
	TestEqual(TEXT("base hall efficiency starts at 1.0x"), Upgrades->GetHallMachineEfficiencyMultiplier(), 1.0f);
	TestEqual(TEXT("base stock stake cap starts at 500"), Upgrades->GetStockPositionStakeCap(), 500);
	TestEqual(TEXT("base stock leverage starts at 2.0x"), Upgrades->GetStockLeverage(), 2.0f);
	TestFalse(TEXT("sonic decoy locked at lv0"), Upgrades->IsSonicDecoyUnlocked());

	// 1) 公账轨扣费：余额不足拒绝 -> 充钱升级 -> 满级拦截
	FString Reason;
	TestFalse(TEXT("fleet upgrade rejected with 0 coins"),
		Upgrades->TryPurchaseUpgradeWithProviders(ERecycleUpgradeId::DroneFleetCap, Stash, Market, &Reason));
	TestEqual(TEXT("fleet remains lv0 after reject"), Upgrades->GetLevel(ERecycleUpgradeId::DroneFleetCap), 0);

	Stash->AddCoins(1000);
	TestTrue(TEXT("fleet lv0->1 succeeds"),
		Upgrades->TryPurchaseUpgradeWithProviders(ERecycleUpgradeId::DroneFleetCap, Stash, Market, &Reason));
	TestEqual(TEXT("coins deducted for lv1 (1000-260=740)"), Stash->GetCoins(), 740);
	TestEqual(TEXT("fleet cap becomes 3"), Upgrades->GetDroneFleetCap(), 3);

	TestTrue(TEXT("fleet lv1->2 succeeds"),
		Upgrades->TryPurchaseUpgradeWithProviders(ERecycleUpgradeId::DroneFleetCap, Stash, Market, &Reason));
	TestEqual(TEXT("coins deducted for lv2 (740-560=180)"), Stash->GetCoins(), 180);
	TestEqual(TEXT("fleet cap becomes 4"), Upgrades->GetDroneFleetCap(), 4);

	TestFalse(TEXT("fleet lv2->3 rejected with insufficient coins"),
		Upgrades->TryPurchaseUpgradeWithProviders(ERecycleUpgradeId::DroneFleetCap, Stash, Market, &Reason));
	TestEqual(TEXT("coins untouched on reject"), Stash->GetCoins(), 180);

	Stash->AddCoins(1000); // 1180
	TestTrue(TEXT("fleet lv2->3 succeeds"),
		Upgrades->TryPurchaseUpgradeWithProviders(ERecycleUpgradeId::DroneFleetCap, Stash, Market, &Reason));
	TestEqual(TEXT("coins deducted for lv3 (1180-980=200)"), Stash->GetCoins(), 200);
	TestEqual(TEXT("fleet cap becomes 5"), Upgrades->GetDroneFleetCap(), 5);
	TestTrue(TEXT("fleet is max level"), Upgrades->IsMaxLevel(ERecycleUpgradeId::DroneFleetCap));

	TestFalse(TEXT("fleet lv3->4 blocked at max level"),
		Upgrades->TryPurchaseUpgradeWithProviders(ERecycleUpgradeId::DroneFleetCap, Stash, Market, &Reason));
	TestEqual(TEXT("coins untouched at max level"), Stash->GetCoins(), 200);

	// 2) 私房钱轨扣费：黑市消音旋翼
	TestEqual(TEXT("initial private funds is 1000"), Market->GetPrivateFunds(), 1000);
	TestTrue(TEXT("silent rotors lv0->1 succeeds"),
		Upgrades->TryPurchaseUpgradeWithProviders(ERecycleUpgradeId::SilentRotors, Stash, Market, &Reason));
	TestEqual(TEXT("private funds deducted (1000-500=500)"), Market->GetPrivateFunds(), 500);
	TestTrue(TEXT("noise mult reduced at lv1"), Upgrades->GetDroneNoiseDetectMultiplier() < 0.80f);

	TestFalse(TEXT("silent rotors lv1->2 rejected with 500 private funds"),
		Upgrades->TryPurchaseUpgradeWithProviders(ERecycleUpgradeId::SilentRotors, Stash, Market, &Reason));
	Market->AddPrivateFunds(600); // 1100
	TestTrue(TEXT("silent rotors lv1->2 succeeds"),
		Upgrades->TryPurchaseUpgradeWithProviders(ERecycleUpgradeId::SilentRotors, Stash, Market, &Reason));
	TestEqual(TEXT("private funds deducted (1100-1050=50)"), Market->GetPrivateFunds(), 50);
	TestTrue(TEXT("noise mult further reduced at lv2"), Upgrades->GetDroneNoiseDetectMultiplier() < 0.60f);

	// 3) 公关压审服务：无怀疑度拒绝，有怀疑度扣 350 降 35 点
	Market->AddPrivateFunds(500); // 550
	TestFalse(TEXT("audit PR rejected when suspicion is 0"),
		Upgrades->TryPurchaseUpgradeWithProviders(ERecycleUpgradeId::AuditPR, Stash, Market, &Reason));
	TestEqual(TEXT("private funds untouched when audit PR rejected"), Market->GetPrivateFunds(), 550);

	Market->SetAuditSuspicionForTest(62.0f);
	TestTrue(TEXT("audit PR succeeds when suspicion > 0"),
		Upgrades->TryPurchaseUpgradeWithProviders(ERecycleUpgradeId::AuditPR, Stash, Market, &Reason));
	TestEqual(TEXT("private funds deducted 350 (550-350=200)"), Market->GetPrivateFunds(), 200);
	TestTrue(TEXT("audit suspicion reduced by 35 (62->27)"), FMath::IsNearlyEqual(Market->GetAuditSuspicion(), 27.0f, 0.01f));
	TestEqual(TEXT("audit PR count incremented"), Upgrades->GetAuditPRCount(), 1);

	// 4) 全部 4 条升级树派生数值单调性验证
	Upgrades->SetLevelForDebug(ERecycleUpgradeId::TacticalFlashlight, 2);
	TestEqual(TEXT("flashlight lv2"), Upgrades->GetFlashlightLevel(), 2);

	Upgrades->SetLevelForDebug(ERecycleUpgradeId::StealthSuit, 3);
	TestEqual(TEXT("crouch speed lv3 = 440"), Upgrades->GetCrouchMoveSpeed(), 440.0f);
	TestTrue(TEXT("armor DR lv3 > 0.30"), Upgrades->GetArmorDamageReduction() > 0.30f);
	TestTrue(TEXT("stealth detect mult lv3 < 0.70"), Upgrades->GetStealthDetectionMultiplier() < 0.70f);

	Upgrades->SetLevelForDebug(ERecycleUpgradeId::SonicDecoy, 2);
	TestTrue(TEXT("sonic decoy unlocked"), Upgrades->IsSonicDecoyUnlocked());
	TestEqual(TEXT("sonic decoy lv2 max charges = 2"), Upgrades->GetSonicDecoyMaxCharges(), 2);
	TestEqual(TEXT("sonic decoy lv2 duration = 12s"), Upgrades->GetSonicDecoyDurationSec(), 12.0f);
	TestEqual(TEXT("sonic decoy lv2 radius = 5500"), Upgrades->GetSonicDecoyAttractRadius(), 5500.0f);

	Upgrades->SetLevelForDebug(ERecycleUpgradeId::GyroWinch, 3);
	TestTrue(TEXT("gyro winch lv3 reduces wind scale"), Upgrades->GetWinchWindScale() < 0.35f);
	TestTrue(TEXT("gyro winch lv3 increases damping"), Upgrades->GetWinchDampingScale() > 2.0f);
	TestTrue(TEXT("gyro winch lv3 raises impact threshold"), Upgrades->GetWinchImpactThresholdScale() > 1.5f);
	TestTrue(TEXT("gyro winch lv3 reduces fragile damage"), Upgrades->GetWinchFragileDamageScale() < 0.6f);

	Upgrades->SetLevelForDebug(ERecycleUpgradeId::NarrowBeamScan, 3);
	TestEqual(TEXT("scan cooldown lv3 = 6.0s"), Upgrades->GetScanCooldownDuration(), 6.0f);
	TestEqual(TEXT("scan alert radius lv3 = 3000"), Upgrades->GetScanAlertRadius(), 3000.0f);
	TestEqual(TEXT("scan radius lv3 = 11000"), Upgrades->GetScanRadius(), 11000.0f);

	Upgrades->SetLevelForDebug(ERecycleUpgradeId::HallEfficiency, 3);
	TestEqual(TEXT("hall efficiency lv3 = 1.8x"), Upgrades->GetHallMachineEfficiencyMultiplier(), 1.80f);

	Upgrades->SetLevelForDebug(ERecycleUpgradeId::HighLeverage, 2);
	TestEqual(TEXT("stock stake cap lv2 = 1500"), Upgrades->GetStockPositionStakeCap(), 1500);
	TestEqual(TEXT("stock leverage lv2 = 3.5x"), Upgrades->GetStockLeverage(), 3.5f);

	ScratchGI->RemoveFromRoot();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FERecycleDay2PersistenceTest,
	"EbbingRainbow.Recycle.Day2Persistence",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FERecycleDay2PersistenceTest::RunTest(const FString& Parameters)
{
	// 1) 升级存档往返序列化
	URecycleUpgradeSaveGame* UpgradeSave = NewObject<URecycleUpgradeSaveGame>();
	UpgradeSave->Levels.Add(ERecycleUpgradeId::TacticalFlashlight, 2);
	UpgradeSave->Levels.Add(ERecycleUpgradeId::DroneFleetCap, 3);
	UpgradeSave->Levels.Add(ERecycleUpgradeId::HighLeverage, 2);
	UpgradeSave->AuditPRCount = 4;

	TArray<uint8> UpgradeBytes;
	{
		FMemoryWriter Writer(UpgradeBytes, true);
		FObjectAndNameAsStringProxyArchive Archive(Writer, true);
		UpgradeSave->Serialize(Archive);
	}
	TestTrue(TEXT("upgrade save serializes"), UpgradeBytes.Num() > 0);

	URecycleUpgradeSaveGame* UpgradeLoaded = NewObject<URecycleUpgradeSaveGame>();
	{
		FMemoryReader Reader(UpgradeBytes, true);
		FObjectAndNameAsStringProxyArchive Archive(Reader, true);
		UpgradeLoaded->Serialize(Archive);
	}
	TestEqual(TEXT("loaded upgrade entry count"), UpgradeLoaded->Levels.Num(), 3);
	TestEqual(TEXT("loaded TacticalFlashlight lv"), UpgradeLoaded->Levels.FindRef(ERecycleUpgradeId::TacticalFlashlight), 2);
	TestEqual(TEXT("loaded DroneFleetCap lv"), UpgradeLoaded->Levels.FindRef(ERecycleUpgradeId::DroneFleetCap), 3);
	TestEqual(TEXT("loaded HighLeverage lv"), UpgradeLoaded->Levels.FindRef(ERecycleUpgradeId::HighLeverage), 2);
	TestEqual(TEXT("loaded AuditPRCount"), UpgradeLoaded->AuditPRCount, 4);

	// 2) 股市私房钱与稽查风险存档往返序列化
	UStockMarketSaveGame* StockSave = NewObject<UStockMarketSaveGame>();
	StockSave->PrivateFunds = 2750;
	StockSave->AuditSuspicion = 48.5f;
	StockSave->ExpectedMissionRevenue = 410;
	StockSave->EarningsMissionCounter = 7;

	TArray<uint8> StockBytes;
	{
		FMemoryWriter Writer(StockBytes, true);
		FObjectAndNameAsStringProxyArchive Archive(Writer, true);
		StockSave->Serialize(Archive);
	}
	TestTrue(TEXT("stock save serializes"), StockBytes.Num() > 0);

	UStockMarketSaveGame* StockLoaded = NewObject<UStockMarketSaveGame>();
	{
		FMemoryReader Reader(StockBytes, true);
		FObjectAndNameAsStringProxyArchive Archive(Reader, true);
		StockLoaded->Serialize(Archive);
	}
	TestEqual(TEXT("loaded PrivateFunds"), StockLoaded->PrivateFunds, 2750);
	TestTrue(TEXT("loaded AuditSuspicion"), FMath::IsNearlyEqual(StockLoaded->AuditSuspicion, 48.5f, 0.01f));
	TestEqual(TEXT("loaded ExpectedMissionRevenue"), StockLoaded->ExpectedMissionRevenue, 410);
	TestEqual(TEXT("loaded EarningsMissionCounter"), StockLoaded->EarningsMissionCounter, 7);

	return true;
}

#endif
