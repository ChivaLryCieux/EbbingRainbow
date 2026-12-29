#include "Campaign/Catalogs/ERDialogueCatalog.h"
#include "Core/ERLog.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

void FERDialogueNodeRow::ParseOptions(TArray<FERDialogueOption>& OutOptions) const
{
	OutOptions.Reset();
	if (OptionsSpec.IsEmpty())
	{
		return;
	}

	TArray<FString> Entries;
	OptionsSpec.ParseIntoArray(Entries, TEXT("|"), true);
	for (const FString& Entry : Entries)
	{
		const FString TrimmedEntry = Entry.TrimStartAndEnd();
		if (TrimmedEntry.IsEmpty())
		{
			continue;
		}
		TArray<FString> Parts;
		TrimmedEntry.ParseIntoArray(Parts, TEXT("=>"), false);
		const FString Label = Parts.IsValidIndex(0) ? Parts[0].TrimStartAndEnd() : FString();
		if (Label.IsEmpty())
		{
			continue;
		}
		FERDialogueOption Option;
		Option.Label = Label;
		if (Parts.IsValidIndex(1))
		{
			const FString NextStr = Parts[1].TrimStartAndEnd();
			if (!NextStr.IsEmpty())
			{
				Option.NextNodeId = FName(*NextStr);
			}
		}
		if (Parts.IsValidIndex(2))
		{
			const FString TagStr = Parts[2].TrimStartAndEnd();
			if (!TagStr.IsEmpty())
			{
				Option.ActionTag = FName(*TagStr);
			}
		}
		OutOptions.Add(MoveTemp(Option));
	}
}

namespace ER::Campaign
{
	FSimpleMulticastDelegate FERDialogueCatalog::OnCatalogReloaded;

namespace
{
	const UDataTable* LoadDialogueTableSource(
		TArray<FString>& OutProblems,
		FString& OutSourceTag,
		TStrongObjectPtr<UDataTable>& OutTransientHold)
	{
#if !UE_BUILD_SHIPPING
		const FString CsvPath = FPaths::ProjectContentDir() / TEXT("Dialogue/Data/DT_Dialogue.csv");
		FString CsvText;
		if (FPaths::FileExists(CsvPath) && FFileHelper::LoadFileToString(CsvText, *CsvPath))
		{
			UDataTable* Table = NewObject<UDataTable>(GetTransientPackage());
			Table->RowStruct = FERDialogueNodeRow::StaticStruct();
			OutProblems = Table->CreateTableFromCSVString(CsvText);
			if (OutProblems.IsEmpty() && !Table->GetRowNames().IsEmpty())
			{
				OutSourceTag = TEXT("CSV");
				OutTransientHold.Reset(Table);
				return Table;
			}
			UE_LOG(LogERWFC, Warning, TEXT("[Dialogue] CSV parse issues in %s: %d problems"),
				*CsvPath, OutProblems.Num());
			for (const FString& P : OutProblems)
			{
				UE_LOG(LogERWFC, Warning, TEXT("[Dialogue] CSV: %s"), *P);
			}
		}
#endif
		constexpr TCHAR AssetPath[] = TEXT("/Game/Dialogue/Data/DT_Dialogue.DT_Dialogue");
		if (const UDataTable* Asset = LoadObject<UDataTable>(nullptr, AssetPath))
		{
			if (Asset->GetRowStruct() == FERDialogueNodeRow::StaticStruct() && !Asset->GetRowNames().IsEmpty())
			{
				OutSourceTag = TEXT("DataTable");
				return Asset;
			}
		}
		OutSourceTag = TEXT("BuiltIn");
		return nullptr;
	}
}

FERDialogueCatalog::FERDialogueCatalog()
{
	Load();
}

FERDialogueCatalog& FERDialogueCatalog::Mutable()
{
	static FERDialogueCatalog Instance;
	return Instance;
}

const FERDialogueCatalog& FERDialogueCatalog::Get()
{
	return Mutable();
}

void FERDialogueCatalog::Reload()
{
	Mutable().Load();
	OnCatalogReloaded.Broadcast();
}

void FERDialogueCatalog::InitDefaults()
{
	Nodes.Reset();

	FERDialogueNodeRow WakeUp;
	WakeUp.DialogueId = TEXT("GuideBot_Intro");
	WakeUp.NodeId = TEXT("WakeUp");
	WakeUp.SpeakerName = TEXT("配送机器人");
	WakeUp.LineText = TEXT("您终于醒了，我最敬爱的用户。");
	WakeUp.OptionsSpec = TEXT("是的=>|你好=>");
	WakeUp.bIsEntryNode = true;
	WakeUp.SortOrder = 0;
	Nodes.Add(MoveTemp(WakeUp));
}

void FERDialogueCatalog::Load()
{
	InitDefaults();

	TArray<FString> Problems;
	TStrongObjectPtr<UDataTable> Hold;
	if (const UDataTable* Table = LoadDialogueTableSource(Problems, DialogueSource, Hold))
	{
		TArray<FERDialogueNodeRow> Parsed;
		for (const FName& RowName : Table->GetRowNames())
		{
			if (const FERDialogueNodeRow* Row = Table->FindRow<FERDialogueNodeRow>(RowName, TEXT("ERDialogueCatalog")))
			{
				if (!Row->DialogueId.IsNone() && !Row->NodeId.IsNone() && !Row->LineText.IsEmpty())
				{
					Parsed.Add(*Row);
				}
				else
				{
					UE_LOG(LogERWFC, Warning, TEXT("[Dialogue] Row '%s' has invalid fields"), *RowName.ToString());
				}
			}
		}
		if (!Parsed.IsEmpty())
		{
			Nodes = MoveTemp(Parsed);
		}
	}

	Nodes.Sort([](const FERDialogueNodeRow& A, const FERDialogueNodeRow& B)
	{
		if (A.DialogueId != B.DialogueId)
		{
			return A.DialogueId.LexicalLess(B.DialogueId);
		}
		if (A.SortOrder != B.SortOrder)
		{
			return A.SortOrder < B.SortOrder;
		}
		return A.NodeId.LexicalLess(B.NodeId);
	});

	EntryIndexByDialogue.Reset();
	NodeIndexByKey.Reset();
	NodeIndexByKey.Reserve(Nodes.Num());
	for (int32 I = 0; I < Nodes.Num(); ++I)
	{
		const FERDialogueNodeRow& Row = Nodes[I];
		NodeIndexByKey.Add(TPair<FName, FName>(Row.DialogueId, Row.NodeId), I);
		if (Row.bIsEntryNode || !EntryIndexByDialogue.Contains(Row.DialogueId))
		{
			if (Row.bIsEntryNode)
			{
				EntryIndexByDialogue.Add(Row.DialogueId, I);
			}
			else
			{
				EntryIndexByDialogue.FindOrAdd(Row.DialogueId, I);
			}
		}
	}
}

const FERDialogueNodeRow* FERDialogueCatalog::FindEntryNode(FName DialogueId) const
{
	if (DialogueId.IsNone())
	{
		return nullptr;
	}
	if (const int32* Idx = EntryIndexByDialogue.Find(DialogueId))
	{
		return Nodes.IsValidIndex(*Idx) ? &Nodes[*Idx] : nullptr;
	}
	return nullptr;
}

const FERDialogueNodeRow* FERDialogueCatalog::FindNode(FName DialogueId, FName NodeId) const
{
	if (DialogueId.IsNone() || NodeId.IsNone())
	{
		return nullptr;
	}
	if (const int32* Idx = NodeIndexByKey.Find(TPair<FName, FName>(DialogueId, NodeId)))
	{
		return Nodes.IsValidIndex(*Idx) ? &Nodes[*Idx] : nullptr;
	}
	return nullptr;
}

bool FERDialogueCatalog::Validate(FString& OutError) const
{
	if (Nodes.IsEmpty())
	{
		OutError = TEXT("Dialogue table is empty");
		return false;
	}
	TSet<FString> SeenKeys;
	for (int32 I = 0; I < Nodes.Num(); ++I)
	{
		const FERDialogueNodeRow& Row = Nodes[I];
		if (Row.DialogueId.IsNone() || Row.NodeId.IsNone() || Row.LineText.IsEmpty())
		{
			OutError = FString::Printf(TEXT("Dialogue[%d] missing required field"), I);
			return false;
		}
		const FString Key = FString::Printf(TEXT("%s.%s"), *Row.DialogueId.ToString(), *Row.NodeId.ToString());
		if (SeenKeys.Contains(Key))
		{
			OutError = FString::Printf(TEXT("Duplicate dialogue node key: %s"), *Key);
			return false;
		}
		SeenKeys.Add(Key);
	}
	OutError.Reset();
	return true;
}
}
