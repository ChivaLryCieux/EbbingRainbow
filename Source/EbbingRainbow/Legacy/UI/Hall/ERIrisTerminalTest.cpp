// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Legacy/DroneSystem/RecycleTypes.h"
#include "Legacy/DroneSystem/RecycleUpgradeTypes.h"
#include "Blueprint/UserWidget.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Legacy/UI/Hall/ERIrisTerminalPanel.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FERIrisTerminalLayoutTest,
	"EbbingRainbow.Recycle.Day3Terminal",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FERIrisTerminalLayoutTest::RunTest(const FString& Parameters)
{
	// 1) 四个页签恰好覆盖 10 项升级与 14 类物资, 无遗漏无重复
	FString LayoutError;
	const bool bLayoutValid = ERIrisTerminalLayout::ValidateLayout(LayoutError);
	TestTrue(*FString::Printf(TEXT("terminal layout self validation: %s"), *LayoutError), bLayoutValid);

	TestEqual(TEXT("terminal tab count"), ERIrisTerminalLayout::TabCount, 4);
	TestEqual(TEXT("gear tab holds 4 upgrades"),
		ERIrisTerminalLayout::GetUpgradeIdsForTab(EIrisTerminalTab::Gear).Num(), 4);
	TestEqual(TEXT("fleet tab holds 3 upgrades"),
		ERIrisTerminalLayout::GetUpgradeIdsForTab(EIrisTerminalTab::Fleet).Num(), 3);
	TestEqual(TEXT("market tab holds 3 finance privileges"),
		ERIrisTerminalLayout::GetUpgradeIdsForTab(EIrisTerminalTab::Market).Num(), 3);
	TestEqual(TEXT("codex tab holds no upgrades"),
		ERIrisTerminalLayout::GetUpgradeIdsForTab(EIrisTerminalTab::Codex).Num(), 0);
	TestEqual(TEXT("codex lists 14 junk types"),
		ERIrisTerminalLayout::GetCodexTypes().Num(), ERecycleJunkCatalog::ExpectedTypeCount);

	// 2) 页签归属与升级树一致 (装备改装 = 单兵 + 脉冲测向; 编队 = 编队与绞盘; 股市 = 经营与金融特权)
	for (const ERecycleUpgradeId Id : ERIrisTerminalLayout::GetUpgradeIdsForTab(EIrisTerminalTab::Gear))
	{
		const ERecycleUpgradeTree Tree = ERecycleUpgradeCatalog::GetInfo(Id).Tree;
		TestTrue(TEXT("gear tab only holds solo gear / pulse scan trees"),
			Tree == ERecycleUpgradeTree::SoloNightGear || Tree == ERecycleUpgradeTree::PulseScan);
	}
	for (const ERecycleUpgradeId Id : ERIrisTerminalLayout::GetUpgradeIdsForTab(EIrisTerminalTab::Fleet))
	{
		TestEqual(TEXT("fleet tab only holds drone fleet tree"),
			ERecycleUpgradeCatalog::GetInfo(Id).Tree, ERecycleUpgradeTree::DroneFleetWinch);
	}
	for (const ERecycleUpgradeId Id : ERIrisTerminalLayout::GetUpgradeIdsForTab(EIrisTerminalTab::Market))
	{
		TestEqual(TEXT("market tab only holds finance ops tree"),
			ERecycleUpgradeCatalog::GetInfo(Id).Tree, ERecycleUpgradeTree::FinanceOps);
	}

	// 3) 两条货币轨在页签中都必须可达 (公账与私房钱都能在终端里花掉)
	bool bHasCompanyTrack = false;
	bool bHasPrivateTrack = false;
	for (int32 TabIndex = 0; TabIndex < ERIrisTerminalLayout::TabCount; ++TabIndex)
	{
		for (const ERecycleUpgradeId Id : ERIrisTerminalLayout::GetUpgradeIdsForTab(static_cast<EIrisTerminalTab>(TabIndex)))
		{
			const ERecycleCurrencyTrack Track = ERecycleUpgradeCatalog::GetInfo(Id).Currency;
			bHasCompanyTrack |= Track == ERecycleCurrencyTrack::CompanyCoins;
			bHasPrivateTrack |= Track == ERecycleCurrencyTrack::PrivateFunds;
		}
	}
	TestTrue(TEXT("company coins track reachable from terminal"), bHasCompanyTrack);
	TestTrue(TEXT("private funds track reachable from terminal"), bHasPrivateTrack);

	// 4) 图鉴词条标签: T4 异象圣物必须带标签, 普通废料可以为空标签占位
	TestEqual(TEXT("scrap tin has no trait label"),
		ERIrisTerminalLayout::GetTraitLabel(ERecycleJunkType::ScrapTin), FString(TEXT("—")));
	const FString WarpLabel = ERIrisTerminalLayout::GetTraitLabel(ERecycleJunkType::UnknownWarpSample);
	TestTrue(TEXT("warp sample carries heavy/fragile traits"),
		WarpLabel.Contains(TEXT("极重")) && WarpLabel.Contains(TEXT("极脆")));

	// 5) 图鉴梯队分布与目录一致 (3/4/4/3)
	int32 TierCounts[4] = { 0, 0, 0, 0 };
	for (const ERecycleJunkType Type : ERIrisTerminalLayout::GetCodexTypes())
	{
		++TierCounts[static_cast<int32>(ERecycleJunkCatalog::GetInfo(Type).Tier)];
	}
	TestEqual(TEXT("T1 count"), TierCounts[0], 3);
	TestEqual(TEXT("T2 count"), TierCounts[1], 4);
	TestEqual(TEXT("T3 count"), TierCounts[2], 4);
	TestEqual(TEXT("T4 count"), TierCounts[3], 3);

	return true;
}

/**
 * 真实建树冒烟: 在 -game 世界里把四合一终端的控件树真正搭起来, 逐页切换并走一遍打开/关闭,
 * 用来捕获纯逻辑测试覆盖不到的控件构建期崩溃 (空指针 / 非法槽位 / 托管面板嵌套)。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FERIrisTerminalWidgetSmokeTest,
	"EbbingRainbow.Recycle.Day3TerminalWidget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FERIrisTerminalWidgetSmokeTest::RunTest(const FString& Parameters)
{
	UWorld* GameWorld = nullptr;
	if (GEngine)
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.World() && (Context.WorldType == EWorldType::Game || Context.WorldType == EWorldType::PIE))
			{
				GameWorld = Context.World();
				break;
			}
		}
	}
	if (!TestNotNull(TEXT("game world available for widget smoke"), GameWorld))
	{
		return false;
	}

	UERIrisTerminalPanel* Panel = CreateWidget<UERIrisTerminalPanel>(GameWorld, UERIrisTerminalPanel::StaticClass());
	if (!TestNotNull(TEXT("terminal panel created"), Panel))
	{
		return false;
	}

	Panel->SetEmbeddedScreenMode(true);
	TSharedRef<SWidget> SlateWidget = Panel->TakeWidget(); // 强制构建控件树
	Panel->OpenPanel();

	TestTrue(TEXT("panel is open after OpenPanel"), Panel->IsPanelOpen());
	TestNotNull(TEXT("hosted stock panel created"), Panel->GetHostedStockPanel());

	for (int32 TabIndex = 0; TabIndex < ERIrisTerminalLayout::TabCount; ++TabIndex)
	{
		Panel->ShowTab(static_cast<EIrisTerminalTab>(TabIndex));
		TestEqual(TEXT("active tab follows ShowTab"),
			static_cast<int32>(Panel->GetActiveTab()), TabIndex);
	}

	// 停在股市页: 未进入公司详情时返回键不应被消费
	TestFalse(TEXT("back action is no-op without company detail"), Panel->HandleBackAction());

	// 嵌入式 3D 屏幕模式下点「离开终端」只请求退出推镜(广播 OnPanelClosed),
	// 面板须常驻屏幕继续显示(与 Esc 键路径一致),不得折叠自身导致黑屏。
	Panel->ClosePanel();
	TestTrue(TEXT("embedded panel stays open after close request"), Panel->IsPanelOpen());
	TestEqual(TEXT("embedded panel stays visible after close request"),
		static_cast<int32>(Panel->GetVisibility()), static_cast<int32>(ESlateVisibility::Visible));

	// 切回独立全屏模式后,关闭才真正收起面板。
	Panel->SetEmbeddedScreenMode(false);
	Panel->ClosePanel();
	TestFalse(TEXT("panel closed"), Panel->IsPanelOpen());
	TestEqual(TEXT("panel collapsed after standalone close"),
		static_cast<int32>(Panel->GetVisibility()), static_cast<int32>(ESlateVisibility::Collapsed));

	return true;
}

#endif
