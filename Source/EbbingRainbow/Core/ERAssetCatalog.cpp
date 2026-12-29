// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/ERAssetCatalog.h"
#include "Core/ERLog.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "UObject/UObjectGlobals.h"

UERAssetCatalog* UERAssetCatalog::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World)
	{
		return nullptr;
	}
	return World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UERAssetCatalog>() : nullptr;
}

void UERAssetCatalog::Deinitialize()
{
	Cache.Reset();
	FailedPaths.Reset();
	Super::Deinitialize();
}

UObject* UERAssetCatalog::LoadAsset(const TCHAR* Path)
{
	if (!Path || !*Path)
	{
		return nullptr;
	}
	return LoadAsset(FSoftObjectPath(Path));
}

UObject* UERAssetCatalog::LoadAsset(const FSoftObjectPath& Path)
{
	if (!Path.IsValid())
	{
		return nullptr;
	}

	if (const TWeakObjectPtr<UObject>* Found = Cache.Find(Path))
	{
		if (UObject* Obj = Found->Get())
		{
			return Obj;
		}
	}
	if (FailedPaths.Contains(Path))
	{
		return nullptr;
	}

	UObject* Obj = Path.TryLoad();
	if (Obj)
	{
		Cache.Add(Path, Obj);
	}
	else
	{
		// 只告警一次, 失败路径记入 FailedPaths 避免反复 TryLoad
		FailedPaths.Add(Path);
		UE_LOG(LogEbbingRainbow, Warning, TEXT("[AssetCatalog] 加载失败: %s"), *Path.ToString());
	}
	return Obj;
}
