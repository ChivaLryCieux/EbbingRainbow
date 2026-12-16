// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Campaign/ERFirstPersonCharacter.h"
#include "HallFirstPersonCharacter.generated.h"

/**
 * 大厅第一人称备战化身：
 * 直接继承共通第一人称底座 AERFirstPersonCharacter（零战斗、零 Legacy 武器依赖），
 * 仅收紧室内步行尺度并按 Hall 标题菜单/终端面板状态控制输入封锁。
 */
UCLASS(Blueprintable)
class EBBINGRAINBOW_API AHallFirstPersonCharacter : public AERFirstPersonCharacter
{
	GENERATED_BODY()

public:
	AHallFirstPersonCharacter();

protected:
	virtual bool IsFirstPersonInputBlocked() const override;
};
