// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/HorizontalBoxSlot.h"

namespace ERStockPanelInternal
{
	inline const FLinearColor StockUpCol(0.84f, 0.06f, 0.05f, 1.0f);
	inline const FLinearColor StockDownCol(0.02f, 0.52f, 0.24f, 1.0f);
	inline const FLinearColor StockFlatCol(0.95f, 0.95f, 0.93f, 0.90f);
	inline const FLinearColor StockGoldCol(0.96f, 0.56f, 0.04f, 1.0f);
	inline const FLinearColor StockBoneCol(0.95f, 0.95f, 0.93f, 1.0f);
	inline const FLinearColor StockDimCol(0.92f, 0.92f, 0.90f, 0.58f);

	inline FLinearColor GetQuoteColor(double Change)
	{
		if (Change > 1e-4) { return StockUpCol; }
		if (Change < -1e-4) { return StockDownCol; }
		return StockFlatCol;
	}

	inline void SetFillWeight(UHorizontalBoxSlot* Slot, float Weight)
	{
		if (!Slot) { return; }
		FSlateChildSize SizeRule(ESlateSizeRule::Fill);
		SizeRule.Value = FMath::Max(0.001f, Weight);
		Slot->SetSize(SizeRule);
	}
}
