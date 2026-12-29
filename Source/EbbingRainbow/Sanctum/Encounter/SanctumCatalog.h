#pragma once

#include "CoreMinimal.h"
#include "Campaign/Catalogs/ERRelicCatalog.h"
#include "Engine/DataTable.h"
#include "Sanctum/Architecture/SanctumPlan.h"
#include "SanctumCatalog.generated.h"

/** 箱庭房间元信息行 (对应 Content/Sanctum/Data/DT_SanctumRooms.csv) */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FSanctumRoomRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	FString DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	int32 HeightCm = 4000;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	int32 MinHalfCm = 3400;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	int32 MaxHalfCm = 4000;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	bool bHasSideAisleWFC = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	bool bHasReliquary = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	bool bHasSideChapel = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	FString AllowedRoles;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	FString ArchitectureSummary;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	FString VisualAssets;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	FString RelicPool;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	FString EnemyPool;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	int32 EncounterBudgetBase = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	FString DesignerNotes;
};

/** 遭遇体与怪物池元信息行 (对应 Content/Sanctum/Data/DT_SanctumEnemies.csv) */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FSanctumEnemyRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	FString DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	FString Archetype;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	int32 ThreatCost = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	int32 BaseIntegrity = 3;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	int32 BaseDamage = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	float CadenceSeconds = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	FString AllowedHalls;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	FString ImplementationState;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sanctum")
	FString BehaviorNotes;
};

namespace ER::Sanctum
{
	/**
	 * 「无天穹」唯一真相源数据目录。
	 * 非 Shipping 下优先热读 Content/Sanctum/Data/DT_Sanctum*.csv，
	 * 其次读取已烹饪的 /Game/Sanctum/Data/DT_Sanctum* DataTable，
	 * 并保留 C++ 内置默认表作零空指针兜底。
	 */
	class EBBINGRAINBOW_API FSanctumCatalog
	{
	public:
		static const FSanctumCatalog& Get();
		static void Reload();

		const FSanctumRoomRow& GetRoom(EHall Hall) const;
		const FSanctumRelicRow& GetRelic(int32 OptionIndex) const { return ER::Campaign::FERRelicCatalog::Get().GetRelic(OptionIndex); }
		const FSanctumRelicRow* FindRelic(FName RelicId) const { return ER::Campaign::FERRelicCatalog::Get().FindRelic(RelicId); }
		const FSanctumRelicRow* FindRelicByOption(int32 OptionIndex) const { return ER::Campaign::FERRelicCatalog::Get().FindRelicByOption(OptionIndex); }
		const TArray<FSanctumRelicRow>& GetRelics() const { return ER::Campaign::FERRelicCatalog::Get().GetRelics(); }
		const TArray<FName>& GetRelicIds() const { return ER::Campaign::FERRelicCatalog::Get().GetRelicIds(); }
		int32 GetRelicCount() const { return ER::Campaign::FERRelicCatalog::Get().GetRelicCount(); }
		const FSanctumEnemyRow* FindEnemy(FName EnemyId) const;
		const TArray<FSanctumEnemyRow>& GetEnemies() const { return Enemies; }
		const TArray<FName>& GetEnemyIds() const { return EnemyIds; }

		bool Validate(FString& OutError) const;
		FString GetSourceSummary() const;

	private:
		FSanctumCatalog();
		static FSanctumCatalog& Mutable();
		void Load();
		void InitDefaults();

		TStaticArray<FSanctumRoomRow, int32(EHall::Count)> Rooms;
		TArray<FName> EnemyIds;
		TArray<FSanctumEnemyRow> Enemies;

		FString RoomSource;
		FString EnemySource;
	};
}
