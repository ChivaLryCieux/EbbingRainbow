// Copyright Epic Games, Inc. All Rights Reserved.

#include "Legacy/Hall/HallFirstPersonCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Legacy/Hall/HallPlayerController.h"

AHallFirstPersonCharacter::AHallFirstPersonCharacter()
{
	// 备战大厅空间小于战斗关卡：保留同一控制器/手感曲线，仅将速度压到室内步行尺度。
	WalkSpeed = 560.0f;
	SprintSpeed = 1050.0f;
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->MaxWalkSpeed = WalkSpeed;
	}
}

bool AHallFirstPersonCharacter::IsFirstPersonInputBlocked() const
{
	const AHallPlayerController* PC = GetController<AHallPlayerController>();
	if (!PC)
	{
		return Super::IsFirstPersonInputBlocked();
	}
	return !PC->IsFirstPersonActive() || PC->bShowMouseCursor || PC->IsAnyHallPanelOpen() || PC->IsMoveInputIgnored();
}
