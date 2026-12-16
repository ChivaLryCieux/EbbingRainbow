#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrbitalSceneBuilder.generated.h"

class AOrbitalGravityZone;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UProceduralMeshComponent;
class USphereComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;

/**
 * Shootable floating orbital target core placed inside gravity segments and Zero-G space.
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalTargetCore : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalTargetCore();

	void InitTarget(const FLinearColor& InColor, int32 InIndex);
	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(
		float DamageAmount,
		struct FDamageEvent const& DamageEvent,
		AController* EventInstigator,
		AActor* DamageCauser) override;

	bool IsShattered() const { return bShattered; }
	int32 GetTargetIndex() const { return TargetIndex; }

private:
	UPROPERTY()
	TObjectPtr<USphereComponent> HitSphere;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> CoreMesh;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> FrameMesh;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> GlowLight;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> CoreMID;

	FLinearColor BaseColor = FLinearColor(0.25f, 0.90f, 1.0f);
	float HP = 48.f;
	float FlashTimer = 0.f;
	float SpinPhase = 0.f;
	int32 TargetIndex = 0;
	bool bShattered = false;
};

/**
 * Procedural space vista & broken orbital ring station builder.
 * Generates transient cosmic textures (planet, rings, atmosphere, moon, starfield),
 * three directional-gravity station segments, the curved Zero-G ring spine, and target cores.
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalStageActor : public AActor
{
	GENERATED_BODY()

public:
	AOrbitalStageActor();

	void BuildOrbitalDemo();
	virtual void Tick(float DeltaSeconds) override;

	const TArray<TObjectPtr<AOrbitalGravityZone>>& GetZones() const { return Zones; }
	const TArray<TObjectPtr<AOrbitalTargetCore>>& GetTargets() const { return Targets; }
	int32 GetShatteredCount() const;
	int32 GetTotalTargetCount() const { return Targets.Num(); }

private:
	void CreateCosmicTextures();
	void BuildSkyAndPlanetVista();
	void BuildDistantShips();
	void BuildStationRoom(
		const FTransform& RoomTransform,
		const FVector& LocalGravityDir,
		float GravityScale,
		int32 Priority,
		const FString& Label,
		const FLinearColor& Accent,
		bool bOpenNegX,
		bool bOpenPosX);
	void BuildMiniPlanet(
		const FVector& Center,
		float SurfaceRadius,
		float OuterRadius,
		float ReliefAmplitude,
		float GravityScale,
		int32 Priority,
		const FString& Label,
		const FLinearColor& Accent,
		const FLinearColor& LowColor,
		const FLinearColor& HighColor,
		const FLinearColor& AtmosphereColor,
		int32 SeedOffset,
		bool bNorthSouthMonuments);
	void BuildBrokenRingSpine();
	void SpawnTargets();

	UStaticMeshComponent* AddPart(
		UStaticMesh* Mesh,
		UMaterialInterface* Mat,
		const FTransform& WorldTransform,
		const FVector& Scale,
		bool bCollision,
		bool bCastShadow = true);

	UPROPERTY() TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> SphereMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> CylinderMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> PlaneMesh;

	UPROPERTY() TObjectPtr<UMaterialInterface> UnlitTexBase;
	UPROPERTY() TObjectPtr<UMaterialInterface> RingTexBase;
	UPROPERTY() TObjectPtr<UMaterialInterface> PlanetSurfaceBase;
	UPROPERTY() TObjectPtr<UMaterialInterface> AtmosphereBase;
	UPROPERTY() TObjectPtr<UMaterialInterface> SkyboxBase;
	UPROPERTY() TObjectPtr<UMaterialInterface> HullDarkMat;
	UPROPERTY() TObjectPtr<UMaterialInterface> HullSteelMat;
	UPROPERTY() TObjectPtr<UMaterialInterface> FloorDeckMat;
	UPROPERTY() TObjectPtr<UMaterialInterface> GlowBaseMat;

	UPROPERTY() TObjectPtr<UTexture2D> StarfieldTex;
	UPROPERTY() TObjectPtr<UTexture2D> PlanetTex;
	UPROPERTY() TObjectPtr<UTexture2D> RingTex;
	UPROPERTY() TObjectPtr<UTexture2D> AtmosphereTex;
	UPROPERTY() TObjectPtr<UTexture2D> MoonTex;

	UPROPERTY() TObjectPtr<UStaticMeshComponent> PlanetComp;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> PlanetRingsComp;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> AtmosphereHaloComp;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> RotatingShipRings;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> WarningBeacons;

	UPROPERTY() TArray<TObjectPtr<AOrbitalGravityZone>> Zones;
	UPROPERTY() TArray<TObjectPtr<AOrbitalTargetCore>> Targets;

	float AnimClock = 0.f;
};
