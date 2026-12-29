#include "Campaign/Catalogs/ERItemCatalog.h"
#include "Core/ERLog.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

namespace ER::Campaign
{
	FSimpleMulticastDelegate FERItemCatalog::OnCatalogReloaded;

	namespace
	{
		const UDataTable* LoadItemTableSource(
			TArray<FString>& OutProblems,
			FString& OutSourceTag,
			TStrongObjectPtr<UDataTable>& OutTransientHold)
		{
#if !UE_BUILD_SHIPPING
			const FString CsvPath = FPaths::ProjectContentDir() / TEXT("Items/Data/DT_Items.csv");
			FString CsvText;
			if (FPaths::FileExists(CsvPath) && FFileHelper::LoadFileToString(CsvText, *CsvPath))
			{
				UDataTable* Table = NewObject<UDataTable>(GetTransientPackage());
				Table->RowStruct = FERItemRow::StaticStruct();
				OutProblems = Table->CreateTableFromCSVString(CsvText);
				if (OutProblems.IsEmpty() && !Table->GetRowNames().IsEmpty())
				{
					OutSourceTag = TEXT("CSV");
					OutTransientHold.Reset(Table);
					return Table;
				}
				UE_LOG(LogERWFC, Warning, TEXT("[Inventory] CSV parse issues in %s: %d problems"),
					*CsvPath, OutProblems.Num());
				for (const FString& P : OutProblems)
				{
					UE_LOG(LogERWFC, Warning, TEXT("[Inventory] CSV: %s"), *P);
				}
			}
#endif
			constexpr TCHAR AssetPath[] = TEXT("/Game/Items/Data/DT_Items.DT_Items");
			if (const UDataTable* Asset = LoadObject<UDataTable>(nullptr, AssetPath))
			{
				if (Asset->GetRowStruct() == FERItemRow::StaticStruct() && !Asset->GetRowNames().IsEmpty())
				{
					OutSourceTag = TEXT("DataTable");
					return Asset;
				}
			}
			OutSourceTag = TEXT("BuiltIn");
			return nullptr;
		}
	}

	FERItemCatalog::FERItemCatalog()
	{
		Load();
	}

	FERItemCatalog& FERItemCatalog::Mutable()
	{
		static FERItemCatalog Instance;
		return Instance;
	}

	const FERItemCatalog& FERItemCatalog::Get()
	{
		return Mutable();
	}

	void FERItemCatalog::Reload()
	{
		Mutable().Load();
		OnCatalogReloaded.Broadcast();
	}

	void FERItemCatalog::InitDefaults()
	{
		ItemIds.Reset();
		Items.Reset();
		auto Add = [&](FName Id, const TCHAR* Name, const TCHAR* Cat, const TCHAR* Icon,
			float R, float G, float B, int32 Order, const TCHAR* Tag,
			bool bUsable = false, int32 MaxHPBonus = 0, int32 MaxHPCap = 0)
		{
			FERItemRow Row;
			Row.DisplayName = Name;
			Row.Category = Cat;
			Row.IconKind = Icon;
			Row.TintR = R;
			Row.TintG = G;
			Row.TintB = B;
			Row.MaxStack = GlobalMaxStack;
			Row.SortOrder = Order;
			Row.ShortTag = Tag;
			Row.bUsable = bUsable;
			Row.MaxHealthBonus = MaxHPBonus;
			Row.MaxHealthCap = MaxHPCap;
			ItemIds.Add(Id);
			Items.Add(MoveTemp(Row));
		};

		Add(TEXT("FerriteShard"), TEXT("铁质碎屑"), TEXT("Material"), TEXT("Hex"), 0.72f, 0.76f, 0.82f, 0, TEXT("材料"));
		Add(TEXT("PrismFragment"), TEXT("棱镜碎片"), TEXT("Shard"), TEXT("Crystal"), 0.48f, 0.82f, 1.00f, 1, TEXT("晶体"));
		Add(TEXT("FluxCell"), TEXT("通量电池"), TEXT("Tech"), TEXT("Cell"), 0.96f, 0.68f, 0.22f, 2, TEXT("能源"));
		Add(TEXT("TitaniumPlate"), TEXT("钛合板材"), TEXT("Material"), TEXT("Plate"), 0.88f, 0.90f, 0.94f, 3, TEXT("合金"));
		Add(TEXT("CryoGel"), TEXT("冷凝凝胶"), TEXT("Material"), TEXT("Ring"), 0.34f, 0.88f, 0.78f, 4, TEXT("介质"));
		Add(TEXT("ReliquaryRemnant"), TEXT("圣匣残片"), TEXT("Core"), TEXT("Diamond"), 0.96f, 0.56f, 0.04f, 5, TEXT("核心"));
		Add(TEXT("UraniumCell"), TEXT("铀电池"), TEXT("Consumable"), TEXT("Cell"), 0.36f, 0.98f, 0.28f, 6, TEXT("上限+20"), true, 20, 400);
		Add(TEXT("MechanicalPart"), TEXT("机械零件"), TEXT("Material"), TEXT("Gear"), 0.92f, 0.74f, 0.34f, 7, TEXT("修理"));
	}

	void FERItemCatalog::Load()
	{
		InitDefaults();

		TArray<FString> Problems;
		TStrongObjectPtr<UDataTable> Hold;
		if (const UDataTable* Table = LoadItemTableSource(Problems, ItemSource, Hold))
		{
			TArray<FName> ParsedIds;
			TArray<FERItemRow> ParsedRows;
			for (const FName& RowName : Table->GetRowNames())
			{
				if (const FERItemRow* Row = Table->FindRow<FERItemRow>(RowName, TEXT("ERItemCatalog")))
				{
					if (!Row->DisplayName.IsEmpty() && Row->MaxStack >= 1)
					{
						FERItemRow Copy = *Row;
						Copy.MaxStack = Copy.GetClampedMaxStack();
						ParsedIds.Add(RowName);
						ParsedRows.Add(MoveTemp(Copy));
					}
					else
					{
						UE_LOG(LogERWFC, Warning, TEXT("[Inventory] Item '%s' has invalid row data"),
							*RowName.ToString());
					}
				}
			}
			if (!ParsedRows.IsEmpty())
			{
				ItemIds = MoveTemp(ParsedIds);
				Items = MoveTemp(ParsedRows);
			}
		}

		TArray<int32> Order;
		Order.Reserve(Items.Num());
		for (int32 I = 0; I < Items.Num(); ++I)
		{
			Order.Add(I);
		}
		Order.Sort([this](int32 A, int32 B)
		{
			if (Items[A].SortOrder != Items[B].SortOrder)
			{
				return Items[A].SortOrder < Items[B].SortOrder;
			}
			return ItemIds[A].LexicalLess(ItemIds[B]);
		});

		TArray<FName> SortedIds;
		TArray<FERItemRow> SortedRows;
		SortedIds.Reserve(Items.Num());
		SortedRows.Reserve(Items.Num());
		for (int32 Idx : Order)
		{
			SortedIds.Add(ItemIds[Idx]);
			SortedRows.Add(Items[Idx]);
		}
		ItemIds = MoveTemp(SortedIds);
		Items = MoveTemp(SortedRows);
		ItemIndexById.Reset();
		ItemIndexById.Reserve(ItemIds.Num());
		for (int32 I = 0; I < ItemIds.Num(); ++I)
		{
			ItemIndexById.Add(ItemIds[I], I);
		}
	}

	const FERItemRow* FERItemCatalog::FindItem(FName ItemId) const
	{
		if (ItemId.IsNone())
		{
			return nullptr;
		}
		if (const int32* Idx = ItemIndexById.Find(ItemId))
		{
			return Items.IsValidIndex(*Idx) ? &Items[*Idx] : nullptr;
		}
		return nullptr;
	}

	bool FERItemCatalog::Validate(FString& OutError) const
	{
		if (Items.IsEmpty())
		{
			OutError = TEXT("Item table is empty");
			return false;
		}
		TSet<FName> SeenIds;
		for (int32 I = 0; I < Items.Num(); ++I)
		{
			const FERItemRow& Row = Items[I];
			if (ItemIds[I].IsNone() || SeenIds.Contains(ItemIds[I]) || Row.DisplayName.IsEmpty() ||
				Row.MaxStack < 1 || Row.MaxStack > GlobalMaxStack)
			{
				OutError = FString::Printf(TEXT("Item[%d] invalid metadata"), I);
				return false;
			}
			SeenIds.Add(ItemIds[I]);
		}
		OutError.Reset();
		return true;
	}
}
