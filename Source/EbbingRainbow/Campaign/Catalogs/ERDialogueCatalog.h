#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "ERDialogueCatalog.generated.h"

/**
 * 单个对话选项：
 * - Label: 按钮展示文案
 * - NextNodeId: 跳转目标节点 ID（NAME_None 表示结束对话并交还控制器）
 * - ActionTag: 预留事件钩子（后续可接任务、商店、奖励、状态标记等）
 */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FERDialogueOption
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dialogue")
	FString Label;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dialogue")
	FName NextNodeId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dialogue")
	FName ActionTag = NAME_None;
};

/**
 * 对话节点数据行（对应 Content/Dialogue/Data/DT_Dialogue.csv）。
 * OptionsSpec 格式："选项A=>下一节点ID=>ActionTag|选项B=>"（下一节点与 ActionTag 均可省略）。
 */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FERDialogueNodeRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dialogue")
	FName DialogueId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dialogue")
	FName NodeId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dialogue")
	FString SpeakerName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dialogue")
	FString LineText;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dialogue")
	FString OptionsSpec;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dialogue")
	bool bIsEntryNode = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dialogue")
	int32 SortOrder = 0;

	void ParseOptions(TArray<FERDialogueOption>& OutOptions) const;
};

namespace ER::Campaign
{
	/**
	 * 跨关公共对话目录（与 ERRelicCatalog / ERWeaponCatalog / ERItemCatalog 同款三级加载）：
	 * 1. 非 Shipping 下优先热读 Content/Dialogue/Data/DT_Dialogue.csv；
	 * 2. 其次读取已烹饪的 /Game/Dialogue/Data/DT_Dialogue DataTable；
	 * 3. C++ 内置默认表兜底，确保零空指针与打包可用。
	 */
	class EBBINGRAINBOW_API FERDialogueCatalog
	{
	public:
		static const FERDialogueCatalog& Get();
		static void Reload();
		static FSimpleMulticastDelegate OnCatalogReloaded;

		const FERDialogueNodeRow* FindEntryNode(FName DialogueId) const;
		const FERDialogueNodeRow* FindNode(FName DialogueId, FName NodeId) const;
		const TArray<FERDialogueNodeRow>& GetNodes() const { return Nodes; }
		int32 GetNodeCount() const { return Nodes.Num(); }

		bool Validate(FString& OutError) const;
		const FString& GetSource() const { return DialogueSource; }

	private:
		FERDialogueCatalog();
		static FERDialogueCatalog& Mutable();
		void Load();
		void InitDefaults();

		TArray<FERDialogueNodeRow> Nodes;
		TMap<FName, int32> EntryIndexByDialogue;
		TMap<TPair<FName, FName>, int32> NodeIndexByKey;
		FString DialogueSource;
	};
}
