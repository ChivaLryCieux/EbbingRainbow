#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "ERRelicCatalog.generated.h"

/** 遗物与道具元信息行 (对应 Content/Sanctum/Data/DT_SanctumRelics.csv) */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FSanctumRelicRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	int32 OptionIndex = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	FString DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	FString ShortEffect;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	FString DetailedEffect;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	FString IconKind = TEXT("Diamond");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	int32 PowerDelta = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	int32 HasteDelta = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	int32 VitalityDelta = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	int32 MaxVigorDelta = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	int32 HealAmount = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	FString SourceTags;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	FString DesignerNotes;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	float DamageBonus = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	float FireRateMultBonus = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	float ReloadSpeedMultBonus = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	float MoveSpeedMultBonus = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	float JetpackFuelMultBonus = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	int32 MagazineBonus = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	FString AllowedLayers;
};

namespace ER::Campaign
{
	/**
	 * 跨关公共遗物数据目录（位于 Campaign/ 底座，消除对 Sanctum/ 目录的反向依赖）。
	 * 非 Shipping 下优先热读 Content/Sanctum/Data/DT_SanctumRelics.csv，
	 * 其次读取已烹饪的 /Game/Sanctum/Data/DT_SanctumRelics DataTable，
	 * 并保留 C++ 内置默认表作零空指针兜底。
	 */
	class EBBINGRAINBOW_API FERRelicCatalog
	{
	public:
		static const FERRelicCatalog& Get();
		static void Reload();
		static FSimpleMulticastDelegate OnCatalogReloaded;

		const FSanctumRelicRow& GetRelic(int32 OptionIndex) const;
		const FSanctumRelicRow* FindRelic(FName RelicId) const;
		const FSanctumRelicRow* FindRelicByOption(int32 OptionIndex) const;
		const TArray<FSanctumRelicRow>& GetRelics() const { return Relics; }
		const TArray<FName>& GetRelicIds() const { return RelicIds; }
		int32 GetRelicCount() const { return Relics.Num(); }

		bool Validate(FString& OutError) const;
		const FString& GetSource() const { return RelicSource; }

	private:
		FERRelicCatalog();
		static FERRelicCatalog& Mutable();
		void Load();
		void InitDefaults();

		TArray<FName> RelicIds;
		TArray<FSanctumRelicRow> Relics;
		TMap<FName, int32> RelicIndexById;
		TMap<int32, int32> RelicIndexByOption;
		FString RelicSource;
	};
}
