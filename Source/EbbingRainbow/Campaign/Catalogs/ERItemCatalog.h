#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "ERItemCatalog.generated.h"

/**
 * 可堆叠背包物品元信息行（对应 Content/Items/Data/DT_Items.csv）。
 * 默认堆叠上限为 999，可在表格中配置（运行时统一钳制在 [1, 999]）。
 */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FERItemRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	FString DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	FString Category = TEXT("Material");

	/** HUD 与拾取物使用的几何图元标识：Hex / Crystal / Cell / Plate / Ring / Diamond */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	FString IconKind = TEXT("Hex");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	float TintR = 0.85f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	float TintG = 0.88f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	float TintB = 0.92f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	int32 MaxStack = 999;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	int32 SortOrder = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	FString ShortTag;

	/** 是否可在背包右键菜单中「使用」 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	bool bUsable = false;

	/** 使用后永久增加的生命上限（0 表示不增加上限） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	int32 MaxHealthBonus = 0;

	/** 该物品可提升生命上限的目标上限（如铀电池为 400） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	int32 MaxHealthCap = 400;

	FLinearColor GetTintColor() const
	{
		return FLinearColor(
			FMath::Clamp(TintR, 0.f, 1.f),
			FMath::Clamp(TintG, 0.f, 1.f),
			FMath::Clamp(TintB, 0.f, 1.f),
			1.f);
	}

	int32 GetClampedMaxStack() const
	{
		return FMath::Clamp(MaxStack, 1, 999);
	}
};

namespace ER::Campaign
{
	/**
	 * 跨关公共背包物品目录（位于 Campaign/ 底座，与 ERRelicCatalog / ERWeaponCatalog 同款三级加载）：
	 * 1. 非 Shipping 下优先热读 Content/Items/Data/DT_Items.csv；
	 * 2. 其次读取已烹饪的 /Game/Items/Data/DT_Items DataTable；
	 * 3. C++ 内置默认表兜底，保证零空指针与打包可用。
	 */
	class EBBINGRAINBOW_API FERItemCatalog
	{
	public:
		static constexpr int32 GlobalMaxStack = 999;

		static const FERItemCatalog& Get();
		static void Reload();
		static FSimpleMulticastDelegate OnCatalogReloaded;

		const FERItemRow* FindItem(FName ItemId) const;
		const TArray<FERItemRow>& GetItems() const { return Items; }
		const TArray<FName>& GetItemIds() const { return ItemIds; }
		int32 GetItemCount() const { return Items.Num(); }

		bool Validate(FString& OutError) const;
		const FString& GetSource() const { return ItemSource; }

	private:
		FERItemCatalog();
		static FERItemCatalog& Mutable();
		void Load();
		void InitDefaults();

		TArray<FName> ItemIds;
		TArray<FERItemRow> Items;
		TMap<FName, int32> ItemIndexById;
		FString ItemSource;
	};
}
