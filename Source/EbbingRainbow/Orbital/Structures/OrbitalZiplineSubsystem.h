#pragma once

#include "CoreMinimal.h"
#include "Orbital/Structures/OrbitalPillarLinks.h"
#include "Subsystems/WorldSubsystem.h"
#include "OrbitalZiplineSubsystem.generated.h"

class AOrbitalCharacter;
class UOrbitalPillarLinks;

/**
 * 轨道滑索网络注册与瞄准查询子系统（UWorldSubsystem）：
 * - 统一管理 Oasis 生态筒、Meridian 子午环站与 Reliquary 圣匣的运行期滑索网络自注册
 * - 消除 AOrbitalStageActor 中硬编码的逐天体滑索分发逻辑
 * - 提供单帧结果缓存，使 AOrbitalHUD 与 AOrbitalGameMode::HandleLayerInteract 共享一次射线查询
 */
UCLASS()
class EBBINGRAINBOW_API UOrbitalZiplineSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UOrbitalZiplineSubsystem* Get(const UObject* WorldContextObject);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	void RegisterNetwork(UOrbitalPillarLinks* Network);
	void UnregisterNetwork(UOrbitalPillarLinks* Network);
	const TArray<TWeakObjectPtr<UOrbitalPillarLinks>>& GetRegisteredNetworks() const { return Networks; }

	/** 查询角色当前准星命中的可搭乘滑索；同帧复用缓存结果，按 F 交互可传 bForceRefresh=true。 */
	bool FindAimedZipline(const AOrbitalCharacter& Hero, FOrbitalZiplineHit& OutHit, bool bForceRefresh = false);
	bool TryBoardZipline(AOrbitalCharacter& Hero);
	void InvalidateCache();

private:
	static bool IsHeroInNetworkBounds(const UOrbitalPillarLinks& Links, const AOrbitalCharacter& Hero);

	TArray<TWeakObjectPtr<UOrbitalPillarLinks>> Networks;

	uint64 CachedFrame = MAX_uint64;
	TWeakObjectPtr<const AOrbitalCharacter> CachedHero;
	bool bCachedHitValid = false;
	FOrbitalZiplineHit CachedHit;
};
