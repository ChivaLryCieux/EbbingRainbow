#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "OrbitalTargetingComponent.generated.h"

class AOrbitalStageActor;
class UCameraComponent;

/**
 * 轨道天体目标锁定组件：负责从 AOrbitalCharacter 拆出的锁定目标选择与遥测查询。
 */
UCLASS(ClassGroup = (Orbital), meta = (BlueprintSpawnableComponent))
class EBBINGRAINBOW_API UOrbitalTargetingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UOrbitalTargetingComponent();

	void ToggleTargetLock(const AOrbitalStageActor* Stage, const UCameraComponent* Cam, int32 ReferenceBodyIndex);
	void SetLockedTargetIndex(const AOrbitalStageActor* Stage, int32 InTargetIndex);
	void ClearIfMatching(int32 BodyIndex);

	int32 GetLockedTargetIndex() const { return LockedTargetIndex; }
	FVector GetLockedTargetWorldLocation(const AOrbitalStageActor* Stage) const;
	FVector GetLockedTargetVelocity(const AOrbitalStageActor* Stage) const;
	FLinearColor GetLockedTargetAccent(const AOrbitalStageActor* Stage) const;
	FString GetLockedTargetLabel(const AOrbitalStageActor* Stage) const;

private:
	int32 LockedTargetIndex = INDEX_NONE; // Body index, or Bodies.Num() for Languen V (阑宿五)
};
