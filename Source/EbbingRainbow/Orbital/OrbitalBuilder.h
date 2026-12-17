#pragma once

#include "CoreMinimal.h"

class AOrbitalStageActor;
class AOrbitalGravityZone;
class UMaterialInterface;

/** Single-use local construction context. All distances in cm, +Z is the local deck normal. */
class FOrbitalBuilder
{
public:
	explicit FOrbitalBuilder(AOrbitalStageActor& InStage);
	void BuildSky();
	void BuildStation(int32 Seed);
	void BuildPlanets();
	void Flush();

private:
	enum EFinish : uint8 { Ivory, Basalt, Gold, Glass, Cyan, Amber, Violet, Mint, Count };
	enum EKit : uint8 { Arch, Tetra, Fractal, KitCount };
	AOrbitalStageActor& Stage;
	FTransform Frame = FTransform::Identity;
	UMaterialInterface* Materials[Count] = {};
	FLinearColor Hues[Count] = {};
	TArray<FTransform> Solids[Count], Details[Count];
	TArray<FTransform> Kits[KitCount];

	AOrbitalGravityZone* Zone();
	void Target(FVector Local, EFinish Light);
	void Box(EFinish Finish, FVector Local, FVector Size, bool bSolid = false, FQuat Rotation = FQuat::Identity);
	void Kit(EKit Kind, FVector Local, FVector Scale, FQuat Rotation = FQuat::Identity);
	void PanelFace(EFinish Finish, FVector LocalOrigin, FVector LocalNormal, FVector LocalUp,
		double U0, double V0, double W, double H, double MaxDepth, double Span, FRandomStream& Stream);
	void PanelFlutes(EFinish Finish, FVector LocalOrigin, FVector LocalNormal, FVector LocalUp,
		double W, double H, double MaxDepth, double Span, FRandomStream& Stream);
	void Lamp(FVector Local, EFinish Light);
	void Shell(FVector Center, float Radius, UMaterialInterface* Mat);
	void DustRing(FVector Center, float InnerRadius = 6330.f, float OuterRadius = 8550.f, FRotator Rotation = FRotator(17, -15, 32));
	void Bay(int32 Index, EFinish Light, FRandomStream Stream);
	void Rib(FVector Base, double Height, double Width, int32 Depth);
	void Centrifuge(FRandomStream Stream);
	void Satellite(FRandomStream Stream, bool bObjective, int32 Index);
	void Observatory(EFinish Light, FRandomStream Stream);
	void PlanetMonolith(FVector Center, const AOrbitalGravityZone& Field, FVector UnitDir, EFinish Light, FRandomStream Stream);
};
