#pragma once

#include "CoreMinimal.h"
#include "Orbital/World/OrbitalSolarSystem.h"

class AOrbitalStageActor;
class AOrbitalGravityZone;
class UMaterialInterface;

/** Single-use local construction context. All distances in cm, +Z is the local deck normal. */
class FOrbitalBuilder
{
public:
	explicit FOrbitalBuilder(AOrbitalStageActor& InStage);
	void BuildSky();
	void BuildSolarSystem(int32 Seed);
	void FlushBody(AActor* BodyOwner);

private:
	enum EFinish : uint8 { Ivory, Basalt, Gold, Glass, Cyan, Amber, Violet, Mint, Count };
	enum EKit : uint8 { Arch, Tetra, Fractal, KitCount };

	AOrbitalStageActor& Stage;
	AActor* CurrentAttachmentOwner = nullptr;
	FTransform BodyWorldTransform = FTransform::Identity;
	FTransform Frame = FTransform::Identity;

	UMaterialInterface* Materials[Count] = {};
	FLinearColor Hues[Count] = {};
	TArray<FTransform> Solids[Count], Details[Count];
	TArray<FTransform> Kits[KitCount];

	AOrbitalOrbitPivot* SpawnPivot(const FTransform& InitialWorldTransform);
	void BeginBodyBuild(AOrbitalOrbitPivot* Pivot);
	AOrbitalGravityZone* Zone();
	void Target(FVector Local, EFinish Light);
	void Box(EFinish Finish, FVector Local, FVector Size, bool bSolid = false, FQuat Rotation = FQuat::Identity);
	void Kit(EKit Kind, FVector Local, FVector Scale, FQuat Rotation = FQuat::Identity);
	void PanelFace(EFinish Finish, FVector LocalOrigin, FVector LocalNormal, FVector LocalUp,
		double U0, double V0, double W, double H, double MaxDepth, double Span, FRandomStream& Stream);
	void PanelFlutes(EFinish Finish, FVector LocalOrigin, FVector LocalNormal, FVector LocalUp,
		double W, double H, double MaxDepth, double Span, FRandomStream& Stream);
	void Lamp(FVector Local, EFinish Light);
	void DustRing(AActor* Owner, FVector LocalCenter, float InnerRadius, float OuterRadius, float SurfaceRadius, FRotator Rotation);
	void Rib(FVector Base, double Height, double Width, int32 Depth);
	void Satellite(FRandomStream Stream, bool bObjective, int32 Index);
	void Observatory(EFinish Light, FRandomStream Stream, bool bSpawnTarget = true);
	void PlanetMonolith(const AOrbitalGravityZone& Field, FVector UnitDir, EFinish Light, FRandomStream Stream);

	void BuildOrbit1Caldera(int32 Seed);
	void BuildOrbit2Oasis(int32 Seed);
	void BuildOasisRuins(const class UOrbitalMeadowStreamer& Meadow, FVector HullScale);
	void BuildOrbit3Glacier(int32 Seed);
	void BuildOrbit4Meridian(int32 Seed);
	void BuildReliquary(int32 Seed, const FOrbitalKeplerOrbit& Orbit, const FTransform& InitialPose, class AOrbitalReliquaryActor* PlacedActor = nullptr);
};
