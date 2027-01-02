#pragma once

#include "CoreMinimal.h"

class UOrbitalTerrainMesh;

/** Fixed equirectangular, unsigned little-endian height data shared by physics and rendering. */
struct FOrbitalTerrain
{
	bool Load(const TCHAR* FileName, float InRelief, float InRiftRadius = 0.f);
	// Grade only the in-memory Glacier height samples, before both collision and rendering.
	void PrepareGlacierSite(float Radius);
	float Offset(const FVector& Unit) const;
	bool HasRift() const { return RiftRadius > 0.f; }
	void Build(UOrbitalTerrainMesh& Mesh, float Radius, int32 Steps, bool bIce, bool bCreateCollision = true) const;

private:
	static constexpr int32 Width = 512, Height = 257;
	float Relief = 0.f;
	float RiftRadius = 0.f;
	float GlacierUnit = 0.f;
	TArray<uint8> Data;
};
