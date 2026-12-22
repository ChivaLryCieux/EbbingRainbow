#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "ArenaEffects.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

namespace ArenaFX
{
	EBBINGRAINBOW_API UStaticMesh* LoadBasicShape(const TCHAR* ShapeName);
	EBBINGRAINBOW_API UStaticMesh* LoadQueenMesh(const TCHAR* MeshName);
	EBBINGRAINBOW_API UMaterialInstanceDynamic* MakeAdditiveMID(UObject* Outer);
	EBBINGRAINBOW_API void ApplyAdditive(UMaterialInstanceDynamic* MID, const FLinearColor& Color, float Intensity, float Opacity);
}

/** Flat additive ground marker (telegraph circle for stomp and missile impacts). */
UCLASS()
class EBBINGRAINBOW_API AArenaMarkerRing : public AActor
{
	GENERATED_BODY()

public:
	AArenaMarkerRing();

	void InitMarker(float InRadius, const FLinearColor& InColor, float InDuration);
	void DeactivateToPool();
	virtual void Tick(float DeltaSeconds) override;

	float GetMarkerRadius() const { return Radius; }
	bool IsMarkerActive() const { return bMarkerActive; }

private:
	void EnsureVisualResources();

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> RingMesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> RingMID;

	float Radius = 600.f;
	float Duration = 1.f;
	float Elapsed = 0.f;
	bool bMarkerActive = false;
	FLinearColor Color = FLinearColor(1.f, 0.24f, 0.04f, 1.f);
};

/** Expanding shock ring used by stomp, missile detonation and boss collapse. */
UCLASS()
class EBBINGRAINBOW_API AArenaShockRing : public AActor
{
	GENERATED_BODY()

public:
	AArenaShockRing();

	void InitShock(float InStartRadius, float InEndRadius, float InDuration, const FLinearColor& InColor);
	void DeactivateToPool();
	virtual void Tick(float DeltaSeconds) override;

private:
	void EnsureVisualResources();

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> RingMesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> RingMID;

	float StartRadius = 100.f;
	float EndRadius = 800.f;
	float Duration = 0.5f;
	float Elapsed = 0.f;
	bool bShockActive = false;
	FLinearColor Color = FLinearColor(1.f, 0.24f, 0.04f, 1.f);
};

/**
 * Ballistic sky-fire boss missile. It leaves a dorsal silo, climbs high above
 * the boss on a true ballistic parabola, and detonates at its painted target.
 */
UCLASS()
class EBBINGRAINBOW_API AArenaMissile : public AActor
{
	GENERATED_BODY()

public:
	AArenaMissile();

	void Launch(const FVector& InStart, const FVector& InGroundTarget, float InFlightTime, float InDamage, float InBlastRadius);
	void DeactivateToPool();
	virtual void Tick(float DeltaSeconds) override;

	bool IsDangerous() const { return bDangerous; }
	FVector GetGroundTarget() const { return TargetLoc; }
	float GetTimeToImpact() const { return FMath::Max(0.f, FlightTime - Age); }
	float GetBlastRadius() const { return BlastRadius; }

	static constexpr float Gravity = 1900.f;

private:
	void EnsureVisualResources();
	void Explode();

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> MissileMesh;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> FlameLight;

	UPROPERTY()
	TObjectPtr<AArenaMarkerRing> Marker;

	FVector StartLoc = FVector::ZeroVector;
	FVector TargetLoc = FVector::ZeroVector;
	FVector InitialVelocity = FVector::ZeroVector;
	float FlightTime = 2.5f;
	float Age = 0.f;
	float Damage = 24.f;
	float BlastRadius = 360.f;
	bool bDangerous = false;
	bool bExploded = false;
};

/**
 * Boss 战斗特效与导弹复用池（UWorldSubsystem）：
 * 消除女王导弹齐射期每轮 48 次 SpawnActor/Destroy、84 次同步 LoadObject 与 36 个瞬态 MID 分配，
 * 并维护 ActiveMissiles 数组取代每帧 TActorIterator<AArenaMissile>。
 */
UCLASS()
class EBBINGRAINBOW_API UArenaEffectsPoolSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UArenaEffectsPoolSubsystem* Get(const UObject* WorldContextObject);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	UStaticMesh* GetMarkerRingMesh();
	UStaticMesh* GetMissileMesh();
	UMaterialInterface* GetAdditiveBaseMaterial();

	AArenaMarkerRing* AcquireMarkerRing(const FVector& Location);
	void ReleaseMarkerRing(AArenaMarkerRing* Ring);

	AArenaShockRing* AcquireShockRing(const FVector& Location);
	void ReleaseShockRing(AArenaShockRing* Ring);

	AArenaMissile* AcquireMissile(const FVector& Location);
	void ReleaseMissile(AArenaMissile* Missile);

	const TArray<TWeakObjectPtr<AArenaMissile>>& GetActiveMissiles() const { return ActiveMissiles; }
	int32 GetActiveMissileCount() const;

private:
	static constexpr int32 MaxPooledMarkers = 24;
	static constexpr int32 MaxPooledShocks = 32;
	static constexpr int32 MaxPooledMissiles = 24;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CachedMarkerRingMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CachedMissileMesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> CachedAdditiveBaseMat;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AArenaMarkerRing>> AllMarkers;
	UPROPERTY(Transient)
	TArray<TObjectPtr<AArenaMarkerRing>> FreeMarkers;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AArenaShockRing>> AllShocks;
	UPROPERTY(Transient)
	TArray<TObjectPtr<AArenaShockRing>> FreeShocks;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AArenaMissile>> AllMissiles;
	UPROPERTY(Transient)
	TArray<TObjectPtr<AArenaMissile>> FreeMissiles;

	TArray<TWeakObjectPtr<AArenaMissile>> ActiveMissiles;
};
